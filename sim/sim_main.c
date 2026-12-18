/* SPDX-License-Identifier: GPL-3.0-or-later
 * Headless simulator (Phase 0): runs LVGL against a software framebuffer, builds a placeholder screen
 * and writes PNG screenshots. The placeholder is NOT the product UI; it proves the host rendering pipeline.
 *
 *   sim_main <outdir>                 render, print "<name> crc32=<hex>"
 *   sim_main <outdir> --check <file>  also compare the CRC list with a golden file (exit 1 on mismatch)
 *   sim_main <outdir> --update <file> write the golden file */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lvgl.h"
#include "hal_display.h"
#include "png.h"

#define W 240
#define H 320

static uint16_t s_fb[W * H];
static uint16_t s_buf[W * H];
static uint32_t s_tick;

static void sim_flush(void *ctx, const hal_rect_t *a, const uint16_t *px)
{
    (void)ctx;
    int w = a->x2 - a->x1 + 1;
    for (int y = a->y1; y <= a->y2; y++) memcpy(&s_fb[y * W + a->x1], px + (y - a->y1) * w, (size_t)w * 2);
}
static const hal_display_t s_hal = { W, H, sim_flush, NULL };

static void lv_flush_cb(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
    hal_rect_t r = { a->x1, a->y1, a->x2, a->y2 };
    s_hal.flush(s_hal.ctx, &r, (const uint16_t *)px);
    lv_display_flush_ready(d);
}
static uint32_t tick_cb(void) { return s_tick; }

static void settle(void) { for (int i = 0; i < 10; i++) { s_tick += 20; lv_timer_handler(); } }

static void screen_placeholder(bool dark)
{
    lv_obj_t *scr = lv_obj_create(NULL); lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(scr, dark ? lv_color_hex(0x101418) : lv_color_hex(0xF4F6F8), 0);
    lv_obj_set_style_text_color(scr, dark ? lv_color_hex(0xF4F6F8) : lv_color_hex(0x101418), 0);
    lv_obj_t *t = lv_label_create(scr); lv_label_set_text(t, "openvelo");
    lv_obj_set_style_text_font(t, &lv_font_montserrat_28, 0); lv_obj_align(t, LV_ALIGN_CENTER, 0, -30);
    lv_obj_t *s = lv_label_create(scr); lv_label_set_text(s, "Phase 0 - simulator");
    lv_obj_set_style_text_font(s, &lv_font_montserrat_20, 0); lv_obj_align(s, LV_ALIGN_CENTER, 0, 10);
    lv_obj_t *n = lv_label_create(scr); lv_label_set_text(n, "placeholder - not the product UI");
    lv_obj_set_style_text_font(n, &lv_font_montserrat_14, 0); lv_obj_align(n, LV_ALIGN_BOTTOM_MID, 0, -12);
    lv_obj_t *bar = lv_bar_create(scr); lv_obj_set_size(bar, 160, 10); lv_obj_align(bar, LV_ALIGN_CENTER, 0, 50);
    lv_bar_set_value(bar, 65, LV_ANIM_OFF);
    lv_screen_load(scr);
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s <outdir> [--check|--update <golden>]\n", argv[0]); return 2; }
    const char *out = argv[1], *mode = argc > 3 ? argv[2] : NULL, *golden = argc > 3 ? argv[3] : NULL;

    lv_init(); lv_tick_set_cb(tick_cb);
    lv_display_t *d = lv_display_create(W, H);
    lv_display_set_color_format(d, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(d, s_buf, NULL, sizeof s_buf, LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_flush_cb(d, lv_flush_cb);

    static const struct { const char *name; bool dark; } shots[] = { { "placeholder_light", false }, { "placeholder_dark", true } };
    char report[512] = ""; int rc = 0;
    for (size_t i = 0; i < sizeof shots / sizeof *shots; i++) {
        memset(s_fb, 0, sizeof s_fb);
        screen_placeholder(shots[i].dark); settle();
        char path[512]; snprintf(path, sizeof path, "%s/%s.png", out, shots[i].name);
        if (sim_write_png_rgb565(path, s_fb, W, H) != 0) { fprintf(stderr, "cannot write %s\n", path); rc = 1; }
        char line[96]; snprintf(line, sizeof line, "%s crc32=%08x\n", shots[i].name, sim_crc32(0, s_fb, sizeof s_fb));
        fputs(line, stdout); strncat(report, line, sizeof report - strlen(report) - 1);
    }
    if (mode && !strcmp(mode, "--update")) {
        FILE *f = fopen(golden, "w"); if (!f || fputs(report, f) < 0) { fprintf(stderr, "cannot write %s\n", golden); return 1; } fclose(f);
    } else if (mode && !strcmp(mode, "--check")) {
        char want[512] = ""; FILE *f = fopen(golden, "r");
        if (!f) { fprintf(stderr, "missing golden file %s (run with --update)\n", golden); return 1; }
        size_t n = fread(want, 1, sizeof want - 1, f); want[n] = 0; fclose(f);
        if (strcmp(want, report)) { fprintf(stderr, "GOLDEN MISMATCH\n--- expected\n%s--- got\n%s", want, report); return 1; }
        puts("PASS: screenshots match golden CRCs");
    }
    return rc;
}
