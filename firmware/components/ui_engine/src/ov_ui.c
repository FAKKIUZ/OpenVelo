/* SPDX-License-Identifier: GPL-3.0-or-later
 * Prototype screens for the 240x320 panel: ride, sensors, route map, climb page, menu. See ov_ui.h.
 * Data pages are built from JSON (ov_screen.c) each time they are shown; climb page and menu follow the colours.
 * Text is ASCII: the built-in LVGL fonts have no accented letters. */
#include "ov_ui.h"
#include <math.h>
#include <stdio.h>
#include "datasource.h"
#include "lvgl.h"
#include "ov_ui_priv.h"

#define W 240
#define BAR_H 26
/* screens 0..OV_MAX_PAGES-1 are the data pages, only the first s_data of them in use */
enum { PAGE_CLIMB = OV_MAX_PAGES, PAGE_MENU, SCREEN_COUNT };

static lv_obj_t *s_screen[SCREEN_COUNT], *s_title[SCREEN_COUNT];
static int s_page, s_back_page, s_menu_sel, s_data;
static ov_ui_action_t s_action;
static ovr_t *s_route;
static ov_track_t s_track;                   /* the same route as the data pages see it */
static bool track_at(void *ctx, uint32_t d, ov_point_t *out) { return ov_route_at(ctx, d, out); }
static bool track_climb(void *ctx, uint32_t i, ovr_climb_t *out) { return ovr_climb(ctx, i, out) == OVR_OK; }
static const ov_track_t *track(void) { return s_route ? &s_track : NULL; }
static uint32_t s_progress;
static bool s_paused;
static void show(int page);

/* ---------------------------------------------------------------- theme */
static ov_theme_mode_t s_mode = OV_THEME_AUTO;
static bool s_night, s_have_pos, s_clock_known, s_built;
static double s_sun_lat, s_sun_lon;
static int64_t s_utc;
static int s_tz_min;
static lv_obj_t *s_veil;                     /* covers the screen while the colours change */

ov_theme_mode_t ov_ui_theme_mode_now(void) { return s_mode; }

static void veil_opa(void *obj, int32_t v) { lv_obj_set_style_bg_opa(obj, (lv_opa_t)v, 0); }
static void veil_gone(lv_anim_t *a) { lv_obj_delete(a->var); s_veil = NULL; }

static void veil_swap(lv_anim_t *a)
{
    ov_style_set_night(s_night);
    lv_anim_t out = *a;
    lv_anim_set_values(&out, LV_OPA_COVER, LV_OPA_TRANSP);
    lv_anim_set_completed_cb(&out, veil_gone);
    lv_anim_start(&out);
}

/* The veil takes the new background colour, so brightness moves one way only: no flash. The colours are replaced
 * while it is opaque. */
static void theme_check(void)
{
    double elevation = 0;
    bool known = s_have_pos && s_clock_known;
    if (known) elevation = ov_sun_elevation(s_sun_lat, s_sun_lon, s_utc);
    bool night = ov_theme_is_night(s_mode, s_night, known, elevation);
    if (night == s_night || s_veil) return;
    s_night = night;
    if (!s_built) { ov_style_set_night(s_night); return; }
    s_veil = ov_box(lv_layer_top(), 0, 0, W, 320);
    lv_obj_set_style_bg_color(s_veil, lv_color_hex((s_night ? ov_palette_night : ov_palette_day).bg), 0);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_veil);
    lv_anim_set_exec_cb(&a, veil_opa);
    lv_anim_set_values(&a, LV_OPA_TRANSP, LV_OPA_COVER);
    lv_anim_set_duration(&a, 450);
    lv_anim_set_completed_cb(&a, veil_swap);
    lv_anim_start(&a);
}

static void read_position(void)
{
    ds_sample_t lat, lon;
    ds_read(DS_POSITION_LATITUDE, &lat);
    ds_read(DS_POSITION_LONGITUDE, &lon);
    if (lat.state != DS_VALID || lon.state != DS_VALID) return;
    s_sun_lat = lat.value.number * 180 / 3.14159265358979323846;
    s_sun_lon = lon.value.number * 180 / 3.14159265358979323846;
    s_have_pos = true;
}

void ov_ui_set_clock(bool known, int64_t unix_utc, int tz_offset_min)
{
    s_clock_known = known;
    s_utc = unix_utc;
    s_tz_min = tz_offset_min;
}

void ov_ui_set_theme_mode(ov_theme_mode_t mode)
{
    if ((unsigned)mode >= OV_THEME_MODE_COUNT) return;
    s_mode = mode;
    if (s_built) ov_ui_update(s_progress, s_paused);
}

/* ---------------------------------------------------------------- helpers */
static lv_obj_t *button(lv_obj_t *parent, int x, int y, int w, int h, const char *text, lv_event_cb_t cb, intptr_t arg)
{
    lv_obj_t *b = ov_box(parent, x, y, w, h);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(b, &ov_st.fill_accent, 0);
    lv_obj_center(ov_label(b, &lv_font_montserrat_14, &ov_st.on_accent, text));
    lv_obj_add_event_cb(b, cb, LV_EVENT_SHORT_CLICKED, (void *)arg);
    return b;
}

static void menu_cb(lv_event_t *e);

static void show(int page)
{
    int before = s_page;
    s_page = page;
    if (page < OV_MAX_PAGES) {                    /* build only the page on screen */
        if (before < OV_MAX_PAGES && before != page) lv_obj_clean(s_screen[before]);
        lv_obj_clean(s_screen[page]);
        ov_screen_build(page, s_screen[page], menu_cb, track());
    }
    lv_screen_load(s_screen[page]);
    ov_ui_update(s_progress, s_paused);
}

void ov_ui_zoom(int delta)
{
    if (s_page < s_data && ov_screen_zoom(s_page, delta)) ov_ui_update(s_progress, s_paused);
}

/* ---------------------------------------------------------------- climb page: records of the `.ovroute` CLIMBS section */
#define PROF_W 224
#define PROF_H 120
static lv_obj_t *s_prof, *s_climb_title, *s_climb_state, *s_climb_dist, *s_climb_up, *s_climb_grad;
static int32_t s_prof_ele[PROF_W + 1];
static int s_prof_climb = -1, s_prof_cursor = -1;
static ovr_climb_t s_climb;

static lv_color_t gradient_color(double g)
{
    return lv_color_hex(ov_palette()->grade[ov_grade_band(g)]);
}

static void prof_draw_cb(lv_event_t *e)
{
    if (s_prof_climb < 0) return;
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t a;
    lv_obj_get_coords(lv_event_get_current_target(e), &a);
    int32_t lo = s_prof_ele[0], hi = s_prof_ele[0];
    for (int i = 1; i <= PROF_W; i++) {
        if (s_prof_ele[i] < lo) lo = s_prof_ele[i];
        if (s_prof_ele[i] > hi) hi = s_prof_ele[i];
    }
    double span = hi > lo ? hi - lo : 1;
    double len = s_climb.end_distance_cm - s_climb.start_distance_cm;
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    for (int x = 0; x < PROF_W; x++) {
        int i0 = x < 6 ? 0 : x - 6, i1 = x + 6 > PROF_W ? PROF_W : x + 6;
        double g = (s_prof_ele[i1] - s_prof_ele[i0]) / (len * (i1 - i0) / PROF_W);
        int h = 8 + (int)((s_prof_ele[x] - lo) / span * (PROF_H - 12));
        dsc.bg_color = gradient_color(g);
        lv_area_t col = { a.x1 + x, a.y2 - h, a.x1 + x, a.y2 };
        lv_draw_rect(layer, &dsc, &col);
    }
    if (s_prof_cursor >= 0) {
        dsc.bg_color = lv_color_hex(ov_palette()->text);
        lv_area_t cur = { a.x1 + s_prof_cursor - 1, a.y1, a.x1 + s_prof_cursor + 1, a.y2 };
        lv_draw_rect(layer, &dsc, &cur);
    }
}

/* the first climb that has not ended; -1 if none */
static int next_climb(ovr_climb_t *out)
{
    if (!s_route || !ovr_has_climbs(s_route)) return -1;
    for (uint32_t i = 0; i < ovr_climb_count(s_route); i++)
        if (ovr_climb(s_route, i, out) == OVR_OK && out->end_distance_cm > s_progress) return (int)i;
    return -1;
}

static void climb_update(void)
{
    ovr_climb_t c;
    int i = next_climb(&c);
    if (i < 0) {
        s_prof_climb = -1;
        lv_label_set_text(s_climb_title, "Nessuna salita");
        lv_label_set_text(s_climb_state, "nel resto del percorso");
        lv_label_set_text(s_climb_dist, "--");
        lv_label_set_text(s_climb_up, "--");
        lv_label_set_text(s_climb_grad, "");
        lv_obj_invalidate(s_prof);
        return;
    }
    uint32_t len = c.end_distance_cm - c.start_distance_cm;
    if (i != s_prof_climb) {
        for (int x = 0; x <= PROF_W; x++) {
            ov_point_t p;
            bool ok = ov_route_at(s_route, c.start_distance_cm + (uint32_t)((uint64_t)len * x / PROF_W), &p);
            s_prof_ele[x] = ok && p.elevation_cm != OV_ELE_UNKNOWN ? p.elevation_cm : x ? s_prof_ele[x - 1] : 0;
        }
        s_prof_climb = i;
        s_climb = c;
    }
    bool on = s_progress >= c.start_distance_cm;
    s_prof_cursor = on ? (int)((uint64_t)(s_progress - c.start_distance_cm) * (PROF_W - 2) / len) + 1 : -1;
    lv_label_set_text_fmt(s_climb_title, "Salita %d di %u", i + 1, (unsigned)ovr_climb_count(s_route));
    char text[64];
    ds_sample_t dist, up, grad;
    ds_read(DS_CLIMB_DISTANCE_REM, &dist);
    ds_read(DS_CLIMB_ASCENT_REM, &up);
    ds_read(DS_GRADIENT_CURRENT, &grad);
    if (on) {
        snprintf(text, sizeof text, "IN CORSO - restano:");
    } else {
        snprintf(text, sizeof text, "tra %.1f km - totale:", (c.start_distance_cm - s_progress) / 1e5);
    }
    lv_label_set_text(s_climb_state, text);
    if (!on) snprintf(text, sizeof text, "%.2f km", len / 1e5);
    else if (dist.state == DS_VALID) snprintf(text, sizeof text, "%.2f km", dist.value.number / 1000);
    else snprintf(text, sizeof text, "--");
    lv_label_set_text(s_climb_dist, text);
    if (!on) snprintf(text, sizeof text, "%u m", (unsigned)(c.ascent_cm / 100));
    else if (up.state == DS_VALID) snprintf(text, sizeof text, "%.0f m", up.value.number);
    else snprintf(text, sizeof text, "--");
    lv_label_set_text(s_climb_up, text);
    int at = snprintf(text, sizeof text, "media %.1f%%   max %.1f%%", c.average_gradient / 100.0,
                      c.maximum_gradient / 100.0);
    if (grad.state == DS_VALID) snprintf(text + at, sizeof text - at, "\nora %.1f%%", grad.value.number * 100);
    lv_label_set_text(s_climb_grad, text);
    lv_obj_invalidate(s_prof);
}

static void climb_build(lv_obj_t *scr)
{
    s_climb_title = ov_label(scr, &lv_font_montserrat_20, &ov_st.text, "");
    lv_obj_set_pos(s_climb_title, 8, BAR_H + 4);
    s_climb_state = ov_label(scr, &lv_font_montserrat_14, &ov_st.muted, "");
    lv_obj_set_pos(s_climb_state, 8, BAR_H + 30);
    s_climb_dist = ov_label(scr, &lv_font_montserrat_28, &ov_st.text, "");
    lv_obj_set_pos(s_climb_dist, 8, BAR_H + 50);
    s_climb_up = ov_label(scr, &lv_font_montserrat_28, &ov_st.text, "");
    lv_obj_set_pos(s_climb_up, 140, BAR_H + 50);
    s_prof = ov_box(scr, (W - PROF_W) / 2, BAR_H + 94, PROF_W, PROF_H);
    lv_obj_add_flag(s_prof, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(s_prof, prof_draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    s_climb_grad = ov_label(scr, &lv_font_montserrat_14, &ov_st.text, "");
    lv_obj_set_pos(s_climb_grad, 8, BAR_H + 224);
}

/* ---------------------------------------------------------------- menu: the data pages, then the fixed entries */
enum { ITEM_CLIMB, ITEM_PAUSE, ITEM_RESTART, ITEM_THEME, ITEM_BACK, ITEM_FIXED };
static lv_obj_t *s_item[OV_MAX_PAGES + ITEM_FIXED];
static int s_items;

static void menu_refresh(void)
{
    static const char *const theme[OV_THEME_MODE_COUNT] = { "Tema: automatico", "Tema: giorno", "Tema: notte" };
    for (int i = 0; i < s_items; i++) {
        lv_obj_t *text = lv_obj_get_child(s_item[i], 0);
        lv_obj_remove_style(s_item[i], &ov_st.fill_accent, 0);
        lv_obj_remove_style(text, &ov_st.on_accent, 0);
        lv_obj_remove_style(text, &ov_st.text, 0);
        if (i == s_menu_sel) lv_obj_add_style(s_item[i], &ov_st.fill_accent, 0);
        lv_obj_add_style(text, i == s_menu_sel ? &ov_st.on_accent : &ov_st.text, 0);
    }
    lv_label_set_text(lv_obj_get_child(s_item[s_data + ITEM_PAUSE], 0), s_paused ? "Riprendi corsa" : "Pausa corsa");
    lv_label_set_text(lv_obj_get_child(s_item[s_data + ITEM_THEME], 0), theme[s_mode]);
    lv_obj_scroll_to_view(s_item[s_menu_sel], LV_ANIM_OFF);
}

static void menu_open(void)
{
    if (s_page != PAGE_MENU) s_back_page = s_page;
    s_menu_sel = s_back_page == PAGE_CLIMB ? s_data + ITEM_CLIMB : s_back_page;
    show(PAGE_MENU);
}

static void menu_activate(int item)
{
    s_menu_sel = item;
    if (item < s_data) { show(item); return; }
    item -= s_data;
    if (item == ITEM_CLIMB) { show(PAGE_CLIMB); return; }
    if (item == ITEM_THEME) { ov_ui_set_theme_mode((ov_theme_mode_t)((s_mode + 1) % OV_THEME_MODE_COUNT)); return; }
    if (item == ITEM_PAUSE) s_action = OV_UI_ACT_TOGGLE_PAUSE;
    if (item == ITEM_RESTART) s_action = OV_UI_ACT_RESTART;
    show(s_back_page);
}

static void item_cb(lv_event_t *e) { menu_activate((int)(intptr_t)lv_event_get_user_data(e)); }
static void menu_cb(lv_event_t *e) { (void)e; if (s_page == PAGE_MENU) show(s_back_page); else menu_open(); }

static lv_obj_t *s_list;

static void menu_build(void)
{
    static const char *const text[ITEM_FIXED] = { "Salita", "Pausa corsa", "Riavvia percorso", "Tema", "Indietro" };
    lv_obj_clean(s_list);
    s_items = s_data + ITEM_FIXED;
    for (int i = 0; i < s_items; i++) {
        s_item[i] = button(s_list, 6, 4 + i * 36, W - 12, 34, i < s_data ? ov_screen_name(i) : text[i - s_data],
                           item_cb, i);
        lv_obj_remove_style(s_item[i], &ov_st.fill_accent, 0);
        lv_obj_set_style_text_font(lv_obj_get_child(s_item[i], 0), &lv_font_montserrat_20, 0);
    }
}

/* ---------------------------------------------------------------- navigation: data pages, then the climb page */
void ov_ui_step_page(int delta)
{
    if (s_page == PAGE_MENU || ov_mini_is_open()) return;
    int n = s_data + 1, at = s_page == PAGE_CLIMB ? s_data : s_page;
    at = ((at + delta) % n + n) % n;
    show(at == s_data ? PAGE_CLIMB : at);
}

void ov_ui_goto(int page)
{
    if (page >= 0 && page < s_data) show(page);
}

void ov_ui_reload(void)
{
    ov_mini_close();
    int keep = s_page < OV_MAX_PAGES ? s_page : 0;
    for (int i = 0; i < OV_MAX_PAGES; i++) lv_obj_clean(s_screen[i]);
    s_data = ov_screen_count();
    menu_build();
    s_back_page = 0;
    show(keep < s_data ? keep : 0);
}

/* ---------------------------------------------------------------- mini menu: over the page, opened by pausing */
static void mini_action(ov_mini_item_t item)
{
    if (item == OV_MINI_ROUTES) { ov_mini_note("Percorsi: non ancora disponibili"); return; }
    ov_mini_close();
    if (item == OV_MINI_HOME) menu_open();
    if (item == OV_MINI_RESUME && s_paused) s_action = OV_UI_ACT_TOGGLE_PAUSE;
    if (item == OV_MINI_STOP) s_action = OV_UI_ACT_STOP;
}

static void mini_open(void)
{
    if (!s_paused) s_action = OV_UI_ACT_TOGGLE_PAUSE;
    ov_mini_open(mini_action);
}

/* As on the original: left changes page, right pauses and opens the mini menu. Inside a menu, left moves and right
 * selects. Which board key index is left and which is right is not verified. */
void ov_ui_key(uint8_t key)
{
    if (key != 1 && key != 2) return;
    if (ov_mini_is_open()) {
        if (key == 2) ov_mini_select();
        else ov_mini_next();
    } else if (s_page == PAGE_MENU) {
        if (key == 2) { menu_activate(s_menu_sel); return; }
        s_menu_sel = (s_menu_sel + 1) % s_items;
        menu_refresh();
    } else if (key == 1) {
        ov_ui_step_page(1);
    } else {
        mini_open();
    }
}

static void gesture_cb(lv_event_t *e)
{
    (void)e;
    lv_indev_t *in = lv_indev_active();
    if (!in) return;
    lv_dir_t dir = lv_indev_get_gesture_dir(in);
    if (dir != LV_DIR_LEFT && dir != LV_DIR_RIGHT) return;
    lv_indev_wait_release(in);
    ov_ui_step_page(dir == LV_DIR_LEFT ? 1 : -1);
}

ov_ui_action_t ov_ui_take_action(void)
{
    ov_ui_action_t a = s_action;
    s_action = OV_UI_ACT_NONE;
    return a;
}

const char *ov_ui_screen_name(void)
{
    return ov_mini_is_open() ? "Mini menu" : s_page == PAGE_CLIMB ? "Salita" : s_page == PAGE_MENU ? "Menu" : ov_screen_name(s_page);
}

/* ---------------------------------------------------------------- init and refresh */
void ov_ui_update(uint32_t route_distance_cm, bool paused)
{
    s_progress = route_distance_cm;
    s_paused = paused;
    read_position();
    theme_check();
    if (s_page < OV_MAX_PAGES) {
        int64_t local = s_utc + s_tz_min * 60;
        ov_screen_update(s_page, track(), s_progress, paused, s_clock_known,
                         (int)((local % 86400 + 86400) % 86400 / 60));
    } else {
        char title[32];
        if (s_page == PAGE_MENU) snprintf(title, sizeof title, "Menu");
        else snprintf(title, sizeof title, "Salita%s", paused ? "  PAUSA" : "");
        lv_label_set_text(s_title[s_page], title);
    }
    if (s_page == PAGE_CLIMB) climb_update();
    if (s_page == PAGE_MENU) menu_refresh();
}

void ov_ui_init(ovr_t *route)
{
    s_route = route;
    if (route) {
        const ovr_header_t *h = &route->header;
        s_track = (ov_track_t){ route, h->total_distance_cm, ovr_has_climbs(route) ? ovr_climb_count(route) : 0,
                                h->min_lat, h->min_lon, h->max_lat, h->max_lon, track_at, track_climb, NULL };
    }
    ov_style_init();
    ov_style_set_night(s_night);
    s_data = ov_screen_count();
    for (int i = 0; i < SCREEN_COUNT; i++) {
        lv_obj_t *scr = s_screen[i] = lv_obj_create(NULL);
        lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_style(scr, &ov_st.screen, 0);
        lv_obj_add_event_cb(scr, gesture_cb, LV_EVENT_GESTURE, NULL);
        if (i < OV_MAX_PAGES) continue;
        if (i == PAGE_CLIMB) climb_build(scr);
        if (i == PAGE_MENU) {
            s_list = ov_box(scr, 0, BAR_H, W, 320 - BAR_H);
            lv_obj_add_flag(s_list, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_GESTURE_BUBBLE);
            lv_obj_set_scroll_dir(s_list, LV_DIR_VER);
            menu_build();
        }
        lv_obj_t *bar = ov_box(scr, 0, 0, W, BAR_H);
        lv_obj_add_flag(bar, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_style(bar, &ov_st.surface, 0);
        s_title[i] = ov_label(bar, &lv_font_montserrat_14, &ov_st.text, "");
        lv_obj_set_pos(s_title[i], 6, 5);
        button(bar, W - 44, 1, 42, BAR_H - 2, i == PAGE_MENU ? LV_SYMBOL_CLOSE : LV_SYMBOL_LIST, menu_cb, 0);
    }
    show(0);              /* the first evaluation of the theme applies without a transition */
    s_built = true;
}

const lv_font_t *ov_ui_font(const lv_font_t *font) { return font; }   /* PC preview: LVGL fonts only */
const char *ov_ui_tr(const char *italian) { return italian; }
bool ov_ui_imperial(void) { return false; }
int ov_ui_hour(int hour) { return hour; }
