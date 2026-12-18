/* openvelo: see ov_update_flash.h.
 *
 * The application executes from the flash it is about to erase. From the first erase to the reset, only code in internal
 * RAM or ROM may run and only data in internal RAM may be read, except the image in PSRAM between two flash operations:
 * the other core is stalled, interrupts are masked, and the flash driver is put in the mode ESP-IDF uses to write a core
 * dump from the panic handler. ov_update_write.c is linked into RAM by linker.lf. No logging in there.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "esp_attr.h"
#include "esp_cpu.h"
#include "esp_flash.h"
#include "esp_flash_internal.h"
#include "esp_heap_caps.h"
#include "esp_ota_ops.h"
#include "esp_private/spi_flash_os.h"
#include "esp_rom_sys.h"
#include "esp32s3/rom/cache.h"
#include "hal/cache_hal.h"
#include "hal/cache_ll.h"
#include "soc/rtc_cntl_reg.h"
#include "soc/soc.h"
#include "soc/system_reg.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hal/wdt_hal.h"
#include "ov_update_flash.h"
#include "ov_update_write.h"

static struct {
    uint32_t base, slot, len;
    const uint8_t *image;
    uint8_t *buf, *check;
} s_job;

static bool IRAM_ATTR flash_read(uint32_t addr, void *buf, uint32_t len)
{
    return esp_flash_read(esp_flash_default_chip, buf, addr, len) == ESP_OK;
}

static bool IRAM_ATTR flash_erase(uint32_t addr, uint32_t len)
{
    return esp_flash_erase_region(esp_flash_default_chip, addr, len) == ESP_OK;
}

static bool IRAM_ATTR flash_write(uint32_t addr, const void *buf, uint32_t len)
{
    return esp_flash_write(esp_flash_default_chip, buf, addr, len) == ESP_OK;
}

static DRAM_ATTR ov_update_flash_t s_flash = { flash_read, flash_erase, flash_write };

static void IRAM_ATTR __attribute__((noreturn)) install(void *arg)
{
    (void)arg;
    portDISABLE_INTERRUPTS();
    esp_cpu_stall(1);   /* this task is pinned to core 0 */

    /* nobody feeds the watchdogs from here on. The RTC one stays, far away: if anything hangs, it resets the chip. */
    wdt_hal_context_t wdt = { .inst = WDT_MWDT0, .mwdt_dev = &TIMERG0 };
    wdt_hal_write_protect_disable(&wdt);
    wdt_hal_disable(&wdt);
    wdt = (wdt_hal_context_t){ .inst = WDT_MWDT1, .mwdt_dev = &TIMERG1 };
    wdt_hal_write_protect_disable(&wdt);
    wdt_hal_disable(&wdt);
    wdt = (wdt_hal_context_t)RWDT_HAL_CONTEXT_DEFAULT();
    wdt_hal_init(&wdt, WDT_RWDT, 0, false);
    wdt_hal_write_protect_disable(&wdt);
    wdt_hal_config_stage(&wdt, WDT_STAGE0, 300u * 150000u, WDT_STAGE_ACTION_RESET_RTC);   /* about 5 minutes */
    wdt_hal_enable(&wdt);
    wdt_hal_write_protect_enable(&wdt);

    spi_flash_guard_set(&g_flash_guard_no_os_ops);
    esp_flash_app_disable_protect(true);
    esp_flash_app_disable_os_functions(esp_flash_default_chip);

    ov_update_write(&s_flash, s_job.base, s_job.slot, s_job.image, s_job.len, s_job.buf, s_job.check);
    /* whatever the outcome there is no way back into the application: restart */
    /* A reset of the whole digital system, cache included: the same addresses now hold another application. The stall of
     * the other core is kept in the RTC domain and would survive it, so it is lifted first, with that core held in reset
     * so that it cannot run another instruction of the old application. */
    REG_SET_BIT(SYSTEM_CORE_1_CONTROL_0_REG, SYSTEM_CONTROL_CORE_1_RESETING);
    esp_cpu_unstall(1);
    REG_SET_BIT(RTC_CNTL_OPTIONS0_REG, RTC_CNTL_SW_SYS_RST);
    esp_rom_delay_us(1000000);
    /* still here (QEMU does not implement the reset above): drop mappings and caches, reset this core only */
    cache_hal_suspend(CACHE_LL_LEVEL_EXT_MEM, CACHE_TYPE_ALL);
    Cache_MMU_Init();
    cache_hal_resume(CACHE_LL_LEVEL_EXT_MEM, CACHE_TYPE_ALL);
    Cache_Invalidate_ICache_All();
    Cache_Invalidate_DCache_All();
    REG_CLR_BIT(SYSTEM_CORE_1_CONTROL_0_REG, SYSTEM_CONTROL_CORE_1_RESETING);
    REG_SET_BIT(RTC_CNTL_OPTIONS0_REG, RTC_CNTL_SW_APPCPU_RST);
    REG_SET_BIT(RTC_CNTL_OPTIONS0_REG, RTC_CNTL_SW_PROCPU_RST);
    for (;;) {}
}

bool ov_update_flash_ready(uint32_t len)
{
    const esp_partition_t *run = esp_ota_get_running_partition(), *boot = esp_ota_get_boot_partition();
    return esp_flash_default_chip && run && boot && run->address == boot->address &&
           run->type == ESP_PARTITION_TYPE_APP && run->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_0 &&
           run->flash_chip == esp_flash_default_chip && !run->encrypted && len >= OV_UPDATE_SECTOR && len <= run->size;
}

bool ov_update_flash_start(const void *image, uint32_t len)
{
    if (!ov_update_flash_ready(len)) return false;
    const esp_partition_t *run = esp_ota_get_running_partition();   /* address and size from the table of the device */
    s_job.base = run->address;
    s_job.slot = run->size;
    s_job.len = len;
    s_job.image = image;
    s_job.buf = heap_caps_malloc(OV_UPDATE_SECTOR, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    s_job.check = heap_caps_malloc(OV_UPDATE_SECTOR, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    /* its stack must be internal RAM, which is what FreeRTOS gives by default */
    if (s_job.buf && s_job.check &&
        xTaskCreatePinnedToCore(install, "install", 8192, NULL, configMAX_PRIORITIES - 1, NULL, 0) == pdPASS) return true;
    heap_caps_free(s_job.buf);
    heap_caps_free(s_job.check);
    return false;
}
