/* SPDX-License-Identifier: GPL-3.0-or-later
 * Interactive simulator process: runs ui_engine on a memory framebuffer and obeys commands on stdin.
 * Every value shown is SIMULATED here from the route and fixed formulas; none comes from a sensor.
 *
 *   sim_live ROUTE.ovroute [SCREEN_DIR]     SCREEN_DIR: page1.json ... page10.json
 *   s MS RATE      advance: UI clock MS, ride clock MS*RATE
 *   p X Y DOWN     pointer
 *   k N            hardware key 0..2
 *   n DELTA        page step (PC shortcut)
 *   z DELTA        map zoom (PC shortcut)
 *   t MODE         theme: 0 automatic, 1 day, 2 night
 *   h MINUTES      set the simulated local time of day
 *   w FLAGS        simulated faults: 1 low battery, 2 GPS lost
 *   r              reload the screen files
 *   g PAGE         show data page 0..9
 *   f              reply: screen name line, then 240*320*2 bytes of RGB565 little endian */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "datasource.h"
#include "esp_timer.h"
#include "lvgl.h"
#include "ov_ui.h"

#define W 240
#define H 320

static uint16_t s_fb[W * H], s_buf[W * H];
static uint32_t s_tick;
static int s_px, s_py, s_down;

static void flush_cb(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
    int w = a->x2 - a->x1 + 1;
    for (int y = a->y1; y <= a->y2; y++, px += w * 2) memcpy(&s_fb[y * W + a->x1], px, (size_t)w * 2);
    lv_display_flush_ready(d);
}
static uint32_t tick_cb(void) { return s_tick; }
static void pointer_cb(lv_indev_t *i, lv_indev_data_t *data)
{
    (void)i;
    data->point.x = s_px;
    data->point.y = s_py;
    data->state = s_down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

/* ---------------------------------------------------------------- simulated ride */
static ovr_t s_route;
static double s_dist_m, s_moving_s, s_ascent_m, s_max_ms;
static bool s_paused;
static int s_faults;
#define TZ_MIN 60                                          /* the simulated place and date: 45 N 11 E, UTC+1 */
#define DAY_UTC 1796601600LL                               /* 2026-12-07 00:00 UTC */
static double s_utc = DAY_UTC + 10 * 3600 - TZ_MIN * 60;   /* 10:00 local */

static void set_clock(void) { ov_ui_set_clock(true, (int64_t)s_utc, TZ_MIN); }

static double ele_at(double d_m)
{
    double total = s_route.header.total_distance_cm / 100.0;
    if (d_m < 0) d_m = 0;
    if (d_m > total) d_m = total;
    ov_point_t p;
    if (!ov_route_at(&s_route, (uint32_t)(d_m * 100), &p) || p.elevation_cm == OV_ELE_UNKNOWN) return 0;
    return p.elevation_cm / 100.0;
}

static uint32_t progress_cm(void) { return (uint32_t)(s_dist_m * 100); }

static void ride_step(double dt)
{
    double total = s_route.header.total_distance_cm / 100.0;
    s_utc += dt;
    set_clock();
    double grad = (ele_at(s_dist_m + 50) - ele_at(s_dist_m - 50)) / 100.0;
    double speed = 7.5 - 70 * grad + 0.4 * sin(s_moving_s / 7);
    speed = speed < 2.5 ? 2.5 : speed > 15 ? 15 : speed;
    if (s_paused) speed = 0;
    double before = ele_at(s_dist_m);
    s_dist_m += speed * dt;
    if (s_dist_m >= total) s_dist_m = total, speed = 0;
    double up = ele_at(s_dist_m) - before;
    if (up > 0) s_ascent_m += up;
    if (speed > 0) s_moving_s += dt;
    if (speed > s_max_ms) s_max_ms = speed;

    ov_point_t p;
    if (!ov_route_at(&s_route, progress_cm(), &p)) return;
    double power = speed > 0 ? 130 + 1800 * (grad > 0 ? grad : grad / 3) + 8 * sin(s_moving_s / 3) : 0;
    if (power < 0) power = 0;
    ds_publish_number(DS_SPEED_CURRENT, speed);
    ds_publish_number(DS_SPEED_AVERAGE, s_moving_s > 0 ? s_dist_m / s_moving_s : 0);
    ds_publish_number(DS_SPEED_MAX, s_max_ms);
    ds_publish_number(DS_DISTANCE_TOTAL, s_dist_m);
    ds_publish_number(DS_TIME_MOVING, s_moving_s);
    ds_publish_number(DS_ALTITUDE_CURRENT, ele_at(s_dist_m));
    ds_publish_number(DS_ASCENT_TOTAL, s_ascent_m);
    ds_publish_number(DS_ASCENT_RATE, speed * grad);
    ds_publish_number(DS_GRADIENT_CURRENT, grad);
    ds_publish_number(DS_POSITION_LATITUDE, p.lat / 1e7 * M_PI / 180);
    ds_publish_number(DS_POSITION_LONGITUDE, p.lon / 1e7 * M_PI / 180);
    ds_publish_number(DS_HEART_RATE_CURRENT, (115 + power / 6) / 60);
    ds_publish_number(DS_CADENCE_CURRENT, speed > 0 ? (85 - 120 * (grad > 0 ? grad : 0)) / 60 : 0);
    ds_publish_number(DS_POWER_CURRENT, power);
    ds_publish_number(DS_TEMPERATURE, 273.15 + 21 - ele_at(s_dist_m) * 0.0065);
    ds_publish_number(DS_BATTERY_LEVEL, s_faults & 1 ? 0.12 : fmax(0, 0.92 - s_moving_s / 72000));
    ds_publish_number(DS_NAV_DEST_DISTANCE, total - s_dist_m);
    ds_publish_enum(DS_GNSS_FIX, s_faults & 2 ? 0 : 2);

    bool active = false;
    for (uint32_t i = 0; i < ovr_climb_count(&s_route); i++) {
        ovr_climb_t c;
        if (ovr_climb(&s_route, i, &c) != OVR_OK) continue;
        if (progress_cm() >= c.start_distance_cm && progress_cm() < c.end_distance_cm) {
            active = true;
            ds_publish_number(DS_CLIMB_DISTANCE_REM, (c.end_distance_cm - progress_cm()) / 100.0);
            ds_publish_number(DS_CLIMB_ASCENT_REM, fmax(0, ele_at(c.end_distance_cm / 100.0) - ele_at(s_dist_m)));
        }
    }
    ds_publish_bool(DS_CLIMB_ACTIVE, active);
    if (s_faults & 2) {          /* what would come from GNSS is unknown */
        const ds_id_t gone[] = { DS_SPEED_CURRENT, DS_POSITION_LATITUDE, DS_POSITION_LONGITUDE, DS_GRADIENT_CURRENT,
                                 DS_NAV_DEST_DISTANCE };
        for (size_t i = 0; i < sizeof gone / sizeof *gone; i++) ds_invalidate(gone[i]);
        active = false;
    }
    if (!active) { ds_invalidate(DS_CLIMB_DISTANCE_REM); ds_invalidate(DS_CLIMB_ASCENT_REM); }
}

static void apply_action(void)
{
    switch (ov_ui_take_action()) {
    case OV_UI_ACT_TOGGLE_PAUSE: s_paused = !s_paused; break;
    case OV_UI_ACT_RESTART: s_dist_m = s_moving_s = s_ascent_m = s_max_ms = 0; s_paused = false; break;
    case OV_UI_ACT_STOP: s_dist_m = s_moving_s = s_ascent_m = s_max_ms = 0; s_paused = true; break;
    default: return;
    }
    ride_step(0);
}

static void run_ui(uint32_t ms)
{
    s_tick += ms;
    lv_timer_handler();
}

/* ---------------------------------------------------------------- main */
static void load_screens(const char *dir)
{
    ov_ui_clear_screens();
    for (int i = 0; i < OV_MAX_PAGES; i++) {
        char path[1024], json[16384];
        snprintf(path, sizeof path, "%s/page%d.json", dir, i + 1);
        FILE *f = fopen(path, "rb");
        if (!f) break;
        size_t n = fread(json, 1, sizeof json, f);
        fclose(f);
        if (!ov_ui_set_screen(i, json, n)) fprintf(stderr, "screen refused: %s\n", path);
    }
}

static FILE *s_file;
static int file_read(void *ctx, uint32_t off, void *buf, uint32_t len)
{
    (void)ctx;
    return fseek(s_file, off, SEEK_SET) || fread(buf, 1, len, s_file) != len;
}

int main(int argc, char **argv)
{
    if (argc < 2 || argc > 3) { fprintf(stderr, "usage: %s ROUTE.ovroute [SCREEN_DIR]\n", argv[0]); return 2; }
    s_file = fopen(argv[1], "rb");
    long size = -1;
    if (s_file && !fseek(s_file, 0, SEEK_END)) size = ftell(s_file);
    if (size < 0 || ovr_open(&s_route, file_read, NULL, (uint32_t)size) != OVR_OK || ovr_verify_full(&s_route) != OVR_OK) {
        fprintf(stderr, "cannot open route %s\n", argv[1]);
        return 1;
    }
    lv_init();
    lv_tick_set_cb(tick_cb);
    lv_display_t *d = lv_display_create(W, H);
    lv_display_set_color_format(d, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(d, s_buf, NULL, sizeof s_buf, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d, flush_cb);
    lv_indev_t *in = lv_indev_create();
    lv_indev_set_type(in, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(in, pointer_cb);
    lv_indev_set_mode(in, LV_INDEV_MODE_EVENT);
    ride_step(0);
    if (argc == 3) load_screens(argv[2]);
    ov_ui_init(&s_route);

    char line[64];
    int since_update = 0;
    while (fgets(line, sizeof line, stdin)) {
        int a = 0, b = 0, c = 0;
        int n = sscanf(line + 1, "%d %d %d", &a, &b, &c);
        if (line[0] == 's' && n == 2 && a >= 0 && a <= 1000 && b >= 1 && b <= 100) {
            for (int left = a * b; left > 0; left -= 500) ride_step((left < 500 ? left : 500) / 1000.0);
            sim_clock_advance_ms(a);
            if (!a) ride_step(0);
            run_ui((uint32_t)a);
            if ((since_update += a) >= 250) { since_update = 0; ov_ui_update(progress_cm(), s_paused); }
        } else if (line[0] == 'p' && n == 3) {
            s_px = a; s_py = b; s_down = c != 0;
            lv_obj_update_layout(lv_screen_active());   /* hit testing needs it before the first redraw */
            s_tick += 40;
            lv_indev_read(in);
            /* LVGL resumes the read timer while pressed; a repeated read of the same point would cancel a swipe */
            lv_timer_pause(lv_indev_get_read_timer(in));
            run_ui(0);
        } else if (line[0] == 'k' && n == 1 && a >= 0 && a <= 2) {
            ov_ui_key((uint8_t)a);
        } else if (line[0] == 'n' && n == 1) {
            ov_ui_step_page(a < 0 ? -1 : 1);
        } else if (line[0] == 'z' && n == 1) {
            ov_ui_zoom(a < 0 ? -1 : 1);
        } else if (line[0] == 't' && n == 1 && a >= 0 && a < OV_THEME_MODE_COUNT) {
            ov_ui_set_theme_mode((ov_theme_mode_t)a);
        } else if (line[0] == 'h' && n == 1 && a >= 0 && a < 1440) {
            s_utc = DAY_UTC + (a - TZ_MIN) * 60;
            ride_step(0);
        } else if (line[0] == 'w' && n == 1 && a >= 0 && a <= 3) {
            s_faults = a;
            ride_step(0);
        } else if (line[0] == 'r' && argc == 3) {
            load_screens(argv[2]);
            ov_ui_reload();
        } else if (line[0] == 'g' && n == 1) {
            ov_ui_goto(a);
        } else if (line[0] == 'f') {
            run_ui(40);
            lv_refr_now(d);
            printf("%s\n", ov_ui_screen_name());
            if (fwrite(s_fb, 1, sizeof s_fb, stdout) != sizeof s_fb || fflush(stdout)) return 1;
        }
        apply_action();
        if (line[0] != 's' && line[0] != 'f') ov_ui_update(progress_cm(), s_paused);
    }
    return 0;
}
