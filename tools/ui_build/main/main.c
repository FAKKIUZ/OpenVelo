/* SPDX-License-Identifier: GPL-3.0-or-later
 * Bring-up application: ui_engine on the CC700 Pro drivers (display, backlight, keys, GNSS, barometer, battery). It has NEVER run on a
 * device. Do not flash it without a verified backup, a written procedure and the owner's authorisation for that
 * operation. It never touches the internal flash (no NVS) and does not mount the eMMC, so there is no route, no saved
 * pages and no recorded activity. Not connected yet: touch, light sensor, accelerometer, ANT+/BLE sensors.
 * The nRF is reported to start the sensor stream only after the power key was held (c606-oss notes). */
#include <math.h>
#include <string.h>
#include "backlight.h"
#include "board.h"
#include "datasource.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "gps.h"
#include "lcd.h"
#include "lvgl.h"
#include "nrf_decode.h"
#include "nrf_link.h"
#include "ov_ui.h"

#define UI_STACK 16384
#define DRAW_BYTES LCD_MAX_TRANSFER
#define MOVING_MS 0.8              /* below this the GNSS speed is treated as standing still */
#define TZ_MIN 60                  /* fixed CET; summer time is not handled yet */

static const char *TAG = "openvelo";
static QueueHandle_t s_keys;
static volatile bool s_nrf_answered;

static uint32_t now_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

/* ---------------------------------------------------------------- display */
static bool flushed(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *ev, void *ctx)
{
    (void)io, (void)ev;
    lv_display_flush_ready(ctx);
    return false;
}

static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
    (void)d;
    lcd_draw_bitmap(a->x1, a->y1, a->x2 + 1, a->y2 + 1, px);
}

static bool display_start(void)
{
    if (lcd_init() != ESP_OK || backlight_init() != ESP_OK) return false;
    lv_init();
    lv_tick_set_cb(now_ms);
    lv_display_t *d = lv_display_create(LCD_H_RES, LCD_V_RES);
    void *a = heap_caps_malloc(DRAW_BYTES, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    void *b = heap_caps_malloc(DRAW_BYTES, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!d || !a || !b) return false;
    lv_display_set_color_format(d, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(d, a, b, DRAW_BYTES, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d, flush);
    lcd_set_done_cb(flushed, d);
    return true;
}

/* ---------------------------------------------------------------- keys and power (nRF) */
static void on_frame(const uint8_t *f, size_t len, void *ctx)
{
    (void)ctx;
    nrf_key_event_t ev;
    nrf_sensor_t s;
    if (nrf_link_decode_key(f, len, &ev)) xQueueSend(s_keys, &ev, 0);
    else if (nrf_decode_sensor(f, len, &s) && s.kind == NRF_SENSOR_BATTERY)
        ds_publish_number(DS_BATTERY_LEVEL, s.battery_percent / 100.0);
    else if (s.kind == NRF_SENSOR_BARO) {
        ds_publish_number(DS_TEMPERATURE, s.temperature_c + 273.15);
        ds_publish_number(DS_ALTITUDE_CURRENT, baro_altitude_m(s.pressure_pa));
    }
    else if (len >= 10 && f[5] == NRF_CMD_SYS && f[6] == NRF_SYS_CTRL && f[7] == 0x02) s_nrf_answered = true;
}

/* Index 0 is the power key: a long press switches off. The press that switched the device on may still be held (the
 * nRF repeats the event every 250 ms), so only a long press that begins later counts. Which of 1 and 2 is left or right is not verified. */
static void keys_poll(void)
{
    nrf_key_event_t ev;
    static uint32_t held_at;
    while (xQueueReceive(s_keys, &ev, 0)) {
        if (ev.key == KEY_POWER && ev.event == KEY_EVT_LONG_START) {
            uint32_t now = now_ms();
            bool new_press = now > 6000 && now - held_at > 1000;
            held_at = now;
            if (!new_press) continue;
            backlight_set(0);
            nrf_link_send_power_off();
        } else if (ev.event == KEY_EVT_CLICK) {
            ov_ui_key(ev.key);
        }
    }
}

/* ---------------------------------------------------------------- GNSS and ride totals (RAM only) */
static double s_distance_m, s_moving_s, s_max_ms;
static bool s_paused;
static baro_ride_t s_baro;

/* days since 1970-01-01, proleptic Gregorian calendar */
static int64_t days_from_civil(int y, unsigned m, unsigned d)
{
    y -= m <= 2;
    int era = y / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (int64_t)era * 146097 + doe - 719468;
}

static void ride_step(double dt)
{
    gps_fix_t g;
    gps_get(&g);
    bool fresh = g.last_rx_ms && now_ms() - g.last_rx_ms < 2000;
    if (fresh && g.valid && g.mon >= 1 && g.mon <= 12 && g.day) {
        int64_t utc = days_from_civil(2000 + g.year, g.mon, g.day) * 86400 + g.hh * 3600 + g.mm * 60 + g.ss;
        ov_ui_set_clock(true, utc, TZ_MIN);
    }
    ds_publish_enum(DS_GNSS_FIX, !fresh || !g.valid ? 0 : g.sats_used >= 4 ? 2 : 1);
    if (fresh && g.valid) {
        double speed = g.speed_kmh / 3.6;
        if (speed < MOVING_MS) speed = 0;
        if (!s_paused && speed > 0) {
            s_distance_m += speed * dt;
            s_moving_s += dt;
            if (speed > s_max_ms) s_max_ms = speed;
        }
        ds_publish_number(DS_SPEED_CURRENT, speed);
        ds_publish_number(DS_POSITION_LATITUDE, g.lat * M_PI / 180);
        ds_publish_number(DS_POSITION_LONGITUDE, g.lon * M_PI / 180);
        ds_publish_number(DS_POSITION_HEADING, g.course_deg * M_PI / 180);
    }                              /* without a fix the sources go stale by themselves */
    /* altitude comes from the barometer only: GNSS altitude is too noisy for ascent and gradient */
    ds_sample_t alt;
    ds_read(DS_ALTITUDE_CURRENT, &alt);
    if (alt.state == DS_VALID) {
        baro_ride_step(&s_baro, alt.value.number, s_distance_m, !s_paused);
        ds_publish_number(DS_ASCENT_TOTAL, s_baro.ascent_m);
        if (s_baro.grade_known) ds_publish_number(DS_GRADIENT_CURRENT, s_baro.grade);
    }
    ds_publish_number(DS_DISTANCE_TOTAL, s_distance_m);
    ds_publish_number(DS_TIME_MOVING, s_moving_s);
    ds_publish_number(DS_SPEED_MAX, s_max_ms);
    ds_publish_number(DS_SPEED_AVERAGE, s_moving_s > 0 ? s_distance_m / s_moving_s : 0);
}

static void apply_action(void)
{
    switch (ov_ui_take_action()) {
    case OV_UI_ACT_TOGGLE_PAUSE: s_paused = !s_paused; break;
    case OV_UI_ACT_RESTART: s_baro = (baro_ride_t){ 0 }; s_distance_m = s_moving_s = s_max_ms = 0; s_paused = false; break;
    case OV_UI_ACT_STOP: s_baro = (baro_ride_t){ 0 }; s_distance_m = s_moving_s = s_max_ms = 0; s_paused = true; break;
    default: break;
    }
}

/* ---------------------------------------------------------------- the only task that calls LVGL */
static void ui_task(void *arg)
{
    (void)arg;
    ov_ui_init(NULL);
    uint32_t last = now_ms(), shown = 0;
    bool lit = false;
    for (;;) {
        keys_poll();
        apply_action();
        uint32_t now = now_ms();
        if (now - shown >= 250) {
            ride_step((now - last) / 1000.0);
            last = now;
            shown = now;
            ov_ui_update(0, s_paused);
        }
        lv_timer_handler();
        if (!lit) {                /* first frame drawn: now switch the light on */
            backlight_set(70);
            lit = true;
            ESP_LOGI(TAG, "ui up, free heap %u internal, %u PSRAM",
                     (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                     (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

void app_main(void)
{
    s_keys = xQueueCreate(8, sizeof(nrf_key_event_t));
    if (!s_keys || nrf_link_init(on_frame, NULL) != ESP_OK) {
        ESP_LOGE(TAG, "nRF link failed");
        return;
    }
    /* the original firmware repeats this until the nRF answers */
    for (int i = 0; i < 20 && !s_nrf_answered; i++) {
        nrf_link_send_power_on();
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    if (!display_start()) {
        ESP_LOGE(TAG, "display failed");
        return;
    }
    nrf_link_send_gps_power(NRF_GPS_ON);
    if (gps_init(NULL, NULL) != ESP_OK) ESP_LOGE(TAG, "GNSS failed");
    if (xTaskCreatePinnedToCore(ui_task, "ui", UI_STACK, NULL, 5, NULL, 1) != pdPASS) ESP_LOGE(TAG, "no ui task");
}
