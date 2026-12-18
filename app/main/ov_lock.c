/* openvelo: touch lock for the ride. SPDX-License-Identifier: GPL-3.0-or-later */
#include "lvgl.h"
#include "board.h"
#include "ov_home.h"
#include "ov_icons.h"
#include "ov_lock.h"
#include "theme.h"
#include "ov_style.h"
#include "ui_fonts.h"
#include "ov_tr.h"

#define HOLD_MS 1000
#define TOAST_MS 1500

static lv_obj_t *s_cover;     /* full screen, swallows touches */
static lv_obj_t *s_dim;       /* dimmed screen with the unlock ring, only while a finger is down */
static lv_obj_t *s_arc;
static lv_obj_t *s_toast;
static lv_timer_t *s_toast_timer;

bool ov_lock_active(void) { return s_cover != NULL; }

static lv_obj_t *plain(lv_obj_t *parent)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

static void toast_hide(lv_timer_t *t)
{
    (void)t;
    if (s_toast_timer) { lv_timer_delete(s_toast_timer); s_toast_timer = NULL; }
    if (s_toast) lv_obj_add_flag(s_toast, LV_OBJ_FLAG_HIDDEN);
}

static void arc_anim_cb(void *var, int32_t v) { lv_arc_set_value((lv_obj_t *)var, v); }

static void unlock_async(void *u) { (void)u; ov_lock_set(false); }
static void arc_done_cb(lv_anim_t *a) { (void)a; lv_async_call(unlock_async, NULL); }

static void hold_stop(void)
{
    if (!s_arc) return;
    lv_anim_delete(s_arc, arc_anim_cb);
    lv_arc_set_value(s_arc, 0);
    lv_obj_add_flag(s_dim, LV_OBJ_FLAG_HIDDEN);
}

static void cover_cb(lv_event_t *e)
{
    switch (lv_event_get_code(e)) {
    case LV_EVENT_PRESSED: {
        lv_obj_remove_flag(s_dim, LV_OBJ_FLAG_HIDDEN);
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, s_arc);
        lv_anim_set_exec_cb(&a, arc_anim_cb);
        lv_anim_set_values(&a, 0, 100);
        lv_anim_set_duration(&a, HOLD_MS);
        lv_anim_set_completed_cb(&a, arc_done_cb);
        lv_anim_start(&a);
        break;
    }
    case LV_EVENT_SHORT_CLICKED:   /* released before the ring filled */
        lv_obj_remove_flag(s_toast, LV_OBJ_FLAG_HIDDEN);
        if (s_toast_timer) lv_timer_reset(s_toast_timer);
        else s_toast_timer = lv_timer_create(toast_hide, TOAST_MS, NULL);
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        hold_stop();
        break;
    default: break;
    }
}

static void build(void)
{
    const theme_colors_t *c = theme_colors();
    s_cover = plain(lv_layer_top());
    lv_obj_set_size(s_cover, LCD_H_RES, LCD_V_RES);
    lv_obj_add_flag(s_cover, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_cover, cover_cb, LV_EVENT_ALL, NULL);

    s_dim = plain(s_cover);
    lv_obj_remove_flag(s_dim, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(s_dim, LCD_H_RES, LCD_V_RES);
    lv_obj_set_style_bg_color(s_dim, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_dim, LV_OPA_50, 0);
    lv_obj_add_flag(s_dim, LV_OBJ_FLAG_HIDDEN);
    lv_obj_t *disc = plain(s_dim);
    lv_obj_set_size(disc, 76, 76);
    lv_obj_align(disc, LV_ALIGN_CENTER, 0, -10);
    lv_obj_set_style_radius(disc, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(disc, c->panel, 0);
    lv_obj_set_style_bg_opa(disc, LV_OPA_COVER, 0);
    s_arc = lv_arc_create(s_dim);
    lv_obj_remove_flag(s_arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(s_arc, 88, 88);
    lv_obj_align(s_arc, LV_ALIGN_CENTER, 0, -10);
    lv_arc_set_rotation(s_arc, 270);
    lv_arc_set_bg_angles(s_arc, 0, 360);
    lv_arc_set_range(s_arc, 0, 100);
    lv_arc_set_value(s_arc, 0);
    lv_obj_remove_style(s_arc, NULL, LV_PART_KNOB);
    lv_obj_set_style_arc_width(s_arc, 6, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_arc, 6, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_arc, c->line, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_arc, c->accent, LV_PART_INDICATOR);
    lv_obj_t *ic = lv_image_create(s_dim);
    lv_image_set_src(ic, &ov_icon_unlock_30);
    lv_obj_set_style_image_recolor(ic, c->fg, 0);
    lv_obj_set_style_image_recolor_opa(ic, LV_OPA_COVER, 0);
    lv_obj_align(ic, LV_ALIGN_CENTER, 0, -10);
    lv_obj_t *t = lv_label_create(s_dim);
    lv_obj_set_style_text_font(t, ui_font(&lv_font_montserrat_14), 0);
    lv_obj_set_style_text_color(t, lv_color_white(), 0);
    lv_label_set_text(t, "Tieni premuto per sbloccare");
    lv_obj_align(t, LV_ALIGN_CENTER, 0, 52);

    s_toast = plain(s_cover);
    lv_obj_remove_flag(s_toast, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(s_toast, LV_SIZE_CONTENT, 36);
    lv_obj_set_style_pad_hor(s_toast, 16, 0);
    lv_obj_set_style_radius(s_toast, R_PANEL, 0);
    lv_obj_set_style_bg_color(s_toast, c->panel, 0);
    lv_obj_set_style_bg_opa(s_toast, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_toast, 1, 0);
    lv_obj_set_style_border_color(s_toast, c->line, 0);
    lv_obj_set_flex_flow(s_toast, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(s_toast, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(s_toast, 8, 0);
    lv_obj_t *ti = lv_image_create(s_toast);
    lv_image_set_src(ti, &ov_icon_lock_17);
    lv_obj_set_style_image_recolor(ti, c->fg, 0);
    lv_obj_set_style_image_recolor_opa(ti, LV_OPA_COVER, 0);
    lv_obj_t *tl = lv_label_create(s_toast);
    lv_obj_set_style_text_font(tl, ui_font(&lv_font_montserrat_14), 0);
    lv_obj_set_style_text_color(tl, c->fg, 0);
    lv_label_set_text(tl, "Touch bloccato");
    lv_obj_align(s_toast, LV_ALIGN_BOTTOM_MID, 0, -16);
    lv_obj_add_flag(s_toast, LV_OBJ_FLAG_HIDDEN);
}

void ov_lock_set(bool on)
{
    if (on == (s_cover != NULL)) return;
    if (on) {
        build();
    } else {
        toast_hide(NULL);
        if (s_arc) lv_anim_delete(s_arc, arc_anim_cb);
        lv_obj_delete(s_cover);
        s_cover = s_dim = s_arc = s_toast = NULL;
    }
    ov_bar_set_lock(on);
}
