/* openvelo: LVGL's heap, in PSRAM. With the C library's malloc everything up to CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL bytes
 * goes to internal RAM, and LVGL makes many allocations that small: the likely reason why the list of 20 map areas left
 * 6 KB of internal RAM free with the Wi-Fi on. Draw buffers are not allocated here (ui_port.c). SPDX-License-Identifier: GPL-3.0-or-later */
#include "lvgl.h"
#include "esp_heap_caps.h"

#if LV_USE_STDLIB_MALLOC == LV_STDLIB_CUSTOM
void lv_mem_init(void) {}
void lv_mem_deinit(void) {}

lv_mem_pool_t lv_mem_add_pool(void *mem, size_t bytes)
{
    (void)mem; (void)bytes;
    return NULL;
}

void lv_mem_remove_pool(lv_mem_pool_t pool) { (void)pool; }

/* internal RAM only if there is no PSRAM, or none left */
void *lv_malloc_core(size_t size)
{
    return heap_caps_malloc_prefer(size, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, MALLOC_CAP_DEFAULT);
}

void *lv_realloc_core(void *p, size_t new_size)
{
    return heap_caps_realloc_prefer(p, new_size, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, MALLOC_CAP_DEFAULT);
}

void lv_free_core(void *p) { heap_caps_free(p); }

void lv_mem_monitor_core(lv_mem_monitor_t *mon_p) { (void)mon_p; }

lv_result_t lv_mem_test_core(void) { return LV_RESULT_OK; }
#endif
