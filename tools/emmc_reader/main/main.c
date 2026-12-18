/* SPDX-License-Identifier: GPL-3.0-or-later
 * eMMC dump program for the CC700 Pro. Built as a pure RAM application: loaded with `esptool load_ram`, it does not
 * initialise or touch the SPI flash, and nothing of it survives a power cycle. It reads eMMC sectors and sends them
 * over USB Serial/JTAG. It never mounts the filesystem and calls no write or erase function of the card.
 * Card initialisation sets bus width and timing in the card's volatile registers.
 * Pins: third-party reverse engineering, matching the slot settings found in the vendor's mount function (V1.716 dump).
 * NEVER RUN ON A DEVICE YET. */
#include <string.h>
#include "driver/sdmmc_host.h"
#include "driver/usb_serial_jtag.h"
#include "esp_heap_caps.h"
#include "esp_private/esp_cache_private.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "proto.h"
#include "sdmmc_cmd.h"

/* The SDMMC driver asks esp_mm for the DMA alignment; a pure RAM app has no esp_mm. Internal RAM of the ESP32-S3 is
 * not behind the cache, so word alignment is what the DMA needs. */
esp_err_t esp_cache_get_alignment(uint32_t heap_caps, size_t *out_alignment)
{
    if (!out_alignment || (heap_caps & MALLOC_CAP_SPIRAM)) return ESP_ERR_INVALID_ARG;
    *out_alignment = 4;
    return ESP_OK;
}

static sdmmc_card_t s_card;
static const char *s_error;

static bool card_read(void *ctx, uint32_t start, uint32_t count, void *buf)
{
    return sdmmc_read_sectors(&s_card, buf, start, count) == ESP_OK;
}

static void usb_send(void *ctx, const void *data, size_t len)
{
    const uint8_t *p = data;
    while (len) {
        int n = usb_serial_jtag_write_bytes(p, len > 1024 ? 1024 : len, pdMS_TO_TICKS(2000));
        if (n <= 0) return;                     /* the PC stopped listening; it will ask again */
        p += n;
        len -= (size_t)n;
    }
}

static bool card_start(void)
{
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();   /* 20 MHz, the vendor's speed */
    host.flags = SDMMC_HOST_FLAG_1BIT | SDMMC_HOST_FLAG_4BIT;      /* no 8-bit, no DDR */
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.width = 4;
    slot.clk = 13;
    slot.cmd = 14;
    slot.d0 = 16;
    slot.d1 = 17;
    slot.d2 = 18;
    slot.d3 = 15;
    slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
    if (sdmmc_host_init() != ESP_OK) { s_error = "E host\n"; return false; }
    if (sdmmc_host_init_slot(host.slot, &slot) != ESP_OK) { s_error = "E slot\n"; return false; }
    if (sdmmc_card_init(&host, &s_card) != ESP_OK) { s_error = "E card\n"; return false; }
    if (s_card.csd.sector_size != DUMP_SECTOR) { s_error = "E sector size\n"; return false; }
    return true;
}

void app_main(void)
{
    usb_serial_jtag_driver_config_t usb = { .tx_buffer_size = 4096, .rx_buffer_size = 256 };
    if (usb_serial_jtag_driver_install(&usb) != ESP_OK) return;
    uint8_t *buf = heap_caps_malloc(DUMP_MAX_COUNT * DUMP_SECTOR, MALLOC_CAP_DMA);
    bool ready = buf && card_start();
    dump_io_t io = { .sectors = ready ? (uint32_t)s_card.csd.capacity : 0, .read = card_read, .send = usb_send };
    char line[48];
    size_t n = 0;
    for (;;) {
        char c;
        if (usb_serial_jtag_read_bytes(&c, 1, portMAX_DELAY) != 1) continue;
        if (c != '\n') {
            if (n < sizeof line - 1) line[n++] = c;
            continue;
        }
        line[n] = 0;
        n = 0;
        if (ready) dump_command(&io, line, buf);
        else usb_send(NULL, s_error ? s_error : "E memory\n", strlen(s_error ? s_error : "E memory\n"));
    }
}
