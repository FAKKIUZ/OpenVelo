/* SPDX-License-Identifier: GPL-3.0-or-later
 * LVGL heap probe. The "widgets" are a MODEL of the six types in caps.json; no product widget exists yet.
 * Variant lvgl: link-size only. Variant qemu: runs under qemu-system-xtensa and prints "PROBE ..." lines.
 * Heap sizes are meaningful (same 32-bit ABI and allocator); times under QEMU are not and are never printed. */
#include <stdio.h>
#include <stdlib.h>
#include "datasource.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"

#define W 240
#define H 320
#define LINES 60
enum { NUMBER, TEXT, BAR, GRAPH, ICON, SHAPE, MIXED, KINDS };
static const char *const k_name[KINDS] = { "number", "text", "bar", "graph", "icon", "shape", "mixed" };

static uint32_t tick_cb(void) { return xTaskGetTickCount() * portTICK_PERIOD_MS; }
static void flush_cb(lv_display_t *d, const lv_area_t *a, uint8_t *px) { (void)a; (void)px; lv_display_flush_ready(d); }

static void widget(lv_obj_t *scr, int kind, int i, int points)
{
    lv_obj_t *box = lv_obj_create(scr);
    lv_obj_set_size(box, 120, 52);
    lv_obj_set_pos(box, (i % 2) * 120, (i / 2 % 6) * 53);
    lv_obj_set_style_pad_all(box, 2, 0);
    lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    if (kind == SHAPE) return;
    if (kind == ICON) { lv_label_set_text(lv_label_create(box), LV_SYMBOL_GPS); return; }
    lv_obj_t *l = lv_label_create(box);
    lv_label_set_text(l, "speed");
    if (kind == NUMBER) {
        lv_obj_t *v = lv_label_create(box);
        lv_label_set_text(v, "88.8");
        lv_obj_set_style_text_font(v, &lv_font_montserrat_28, 0);
        lv_obj_align(v, LV_ALIGN_BOTTOM_MID, 0, 0);
    } else if (kind == BAR) {
        lv_obj_t *b = lv_bar_create(box);
        lv_obj_set_size(b, 100, 10);
        lv_obj_align(b, LV_ALIGN_BOTTOM_MID, 0, 0);
        lv_bar_set_value(b, 60, LV_ANIM_OFF);
    } else if (kind == GRAPH) {
        lv_obj_t *c = lv_chart_create(box);
        lv_obj_set_size(c, 114, 36);
        lv_obj_align(c, LV_ALIGN_BOTTOM_MID, 0, 0);
        lv_chart_set_point_count(c, points);
        lv_chart_series_t *s = lv_chart_add_series(c, lv_color_black(), LV_CHART_AXIS_PRIMARY_Y);
        for (int p = 0; p < points; p++) lv_chart_set_next_value(c, s, p % 90);
    }
}

static lv_obj_t *screen(int kind, int n, int points)
{
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    for (int i = 0; i < n; i++) widget(scr, kind == MIXED ? i % MIXED : kind, i, points);
    return scr;
}

static size_t freeb(void) { return heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT); }

void probe_ui(void)
{
    size_t f0 = freeb();
    lv_init();
    lv_tick_set_cb(tick_cb);
    size_t f1 = freeb();
    lv_display_t *d = lv_display_create(W, H);
    lv_display_set_color_format(d, LV_COLOR_FORMAT_RGB565);
    size_t f2 = freeb();
    void *buf = heap_caps_malloc(W * LINES * 2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    lv_display_set_buffers(d, buf, NULL, W * LINES * 2, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d, flush_cb);
    lv_obj_t *blank = lv_screen_active();
    lv_refr_now(d);
    printf("PROBE init lv_init=%u display=%u draw_buffer=%u\n", (unsigned)(f0 - f1), (unsigned)(f1 - f2), W * LINES * 2);
    printf("PROBE sizeof ds_sample_t=%u ds_count=%u\n", (unsigned)sizeof(ds_sample_t), (unsigned)DS_COUNT);

    static const struct { int kind, n, points; } cases[] = {
        { NUMBER, 1, 0 }, { NUMBER, 12, 0 }, { TEXT, 12, 0 }, { BAR, 12, 0 }, { ICON, 12, 0 }, { SHAPE, 12, 0 },
        { GRAPH, 1, 60 }, { GRAPH, 1, 240 }, { GRAPH, 12, 60 }, { GRAPH, 12, 240 },
        { MIXED, 6, 60 }, { MIXED, 12, 60 }, { MIXED, 32, 60 },
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        size_t before = freeb();
        heap_caps_monitor_local_minimum_free_size_start();
        lv_obj_t *s = screen(cases[i].kind, cases[i].n, cases[i].points);
        lv_screen_load(s);
        lv_refr_now(d);
        size_t after = freeb(), low = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        heap_caps_monitor_local_minimum_free_size_stop();
        printf("PROBE screen kind=%s n=%d points=%d held=%u peak=%u\n", k_name[cases[i].kind], cases[i].n,
               cases[i].points, (unsigned)(before - after), (unsigned)(before - low));
        lv_screen_load(blank);
        lv_obj_delete(s);
        lv_refr_now(d);
    }

    size_t start = freeb(), big0 = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    for (int i = 0; i < 200; i++) {
        lv_obj_t *s = screen(MIXED, 6 + (i % 2) * 6, 60);
        lv_screen_load(s);
        lv_refr_now(d);
        lv_screen_load(blank);
        lv_obj_delete(s);
    }
    printf("PROBE switch cycles=200 leaked=%d largest_before=%u largest_after=%u\n", (int)(start - freeb()), (unsigned)big0,
           (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
}

#if PROBE_QEMU
#define STACK 16384
static void ui_task(void *arg)
{
    (void)arg;
    probe_ui();
    printf("PROBE stack ui_task_used=%u\n", (unsigned)(STACK - uxTaskGetStackHighWaterMark(NULL)));
    printf("PROBE done\n");
    vTaskDelete(NULL);
}
void app_main(void) { xTaskCreate(ui_task, "ui", STACK, NULL, 5, NULL); }
#endif
