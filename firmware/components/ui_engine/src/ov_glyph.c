/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "ov_glyph.h"
#include <stdint.h>

#define P -1   /* pen up */
#define E -2   /* end */

/* icons on a 16 x 16 grid */
static const int8_t i_heart[] = { 8,14,2,8,1,6,1,4,3,2,5,2,8,5,11,2,13,2,15,4,15,6,14,8,8,14,E };
static const int8_t i_clock[] = { 5,1,11,1,15,5,15,11,11,15,5,15,1,11,1,5,5,1,P,8,4,8,8,11,10,E };
static const int8_t i_route[] = { 3,14,3,10,6,8,10,8,13,6,13,2,P,2,14,4,14,P,12,2,14,2,E };
static const int8_t i_slope[] = { 1,14,6,4,9,10,11,7,15,14,1,14,E };
static const int8_t i_gps[]   = { 8,1,14,15,8,11,2,15,8,1,E };
static const int8_t i_batt[]  = { 1,4,13,4,13,12,1,12,1,4,P,15,7,15,9,E };
static const int8_t i_sun[]   = { 7,5,9,5,11,7,11,9,9,11,7,11,5,9,5,7,7,5,P,8,0,8,2,P,8,14,8,16,P,0,8,2,8,P,
                                  14,8,16,8,P,2,2,3,3,P,13,13,14,14,P,14,2,13,3,P,3,13,2,14,E };
static const int8_t i_moon[]  = { 10,1,5,3,3,7,3,10,5,13,8,15,12,14,14,12,10,12,7,9,7,5,10,1,E };
static const int8_t i_menu[]  = { 2,3,14,3,P,2,8,14,8,P,2,13,14,13,E };
static const int8_t i_flag[]  = { 3,15,3,2,13,2,10,5,13,8,3,8,E };
static const int8_t i_warn[]  = { 8,1,15,14,1,14,8,1,P,8,6,8,9,P,8,11,8,12,E };
static const int8_t *const k_icon[OV_ICON_COUNT] =
    { i_heart, i_clock, i_route, i_slope, i_gps, i_batt, i_sun, i_moon, i_menu, i_flag, i_warn };

static void strokes(lv_layer_t *layer, const int8_t *g, int x, int y, int32_t scale_q8, lv_draw_line_dsc_t *dsc)
{
    bool down = false;
    lv_point_precise_t last = { 0, 0 };
    while (*g != E) {
        if (*g == P) { down = false; g++; continue; }
        lv_point_precise_t p = { x + (g[0] * scale_q8 + 128) / 256, y + (g[1] * scale_q8 + 128) / 256 };
        if (down) {
            dsc->p1 = last;
            dsc->p2 = p;
            lv_draw_line(layer, dsc);
        }
        last = p;
        down = true;
        g += 2;
    }
}

static lv_obj_t *plain(lv_obj_t *parent, int x, int y, int w, int h)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return o;
}

static void icon_draw_cb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_current_target(e);
    ov_icon_t icon = (ov_icon_t)(intptr_t)lv_obj_get_user_data(obj);
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    int size = lv_area_get_width(&a);
    lv_draw_line_dsc_t dsc;
    lv_draw_line_dsc_init(&dsc);
    dsc.color = lv_obj_get_style_text_color(obj, LV_PART_MAIN);
    dsc.width = size >= 20 ? 3 : 2;
    dsc.round_start = dsc.round_end = 1;
    strokes(lv_event_get_layer(e), k_icon[icon], a.x1 + 1, a.y1 + 1, (size - 2) * 256 / 16, &dsc);
}

lv_obj_t *ov_icon_create(lv_obj_t *parent, int x, int y, int size, ov_icon_t icon)
{
    lv_obj_t *o = plain(parent, x, y, size, size);
    lv_obj_set_user_data(o, (void *)(intptr_t)icon);
    lv_obj_add_event_cb(o, icon_draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    return o;
}

void ov_icon_set(lv_obj_t *obj, ov_icon_t icon)
{
    if ((ov_icon_t)(intptr_t)lv_obj_get_user_data(obj) == icon) return;
    lv_obj_set_user_data(obj, (void *)(intptr_t)icon);
    lv_obj_invalidate(obj);
}
