/* SPDX-License-Identifier: GPL-3.0-or-later
 * Icons drawn as rounded strokes, any size. They use the object's text colour, so they follow the theme. Internal to ui_engine. */
#pragma once
#include "lvgl.h"

typedef enum {
    OV_ICON_HEART, OV_ICON_CLOCK, OV_ICON_ROUTE, OV_ICON_SLOPE, OV_ICON_GPS, OV_ICON_BATTERY, OV_ICON_SUN,
    OV_ICON_MOON, OV_ICON_MENU, OV_ICON_FLAG, OV_ICON_WARN, OV_ICON_COUNT
} ov_icon_t;

lv_obj_t *ov_icon_create(lv_obj_t *parent, int x, int y, int size, ov_icon_t icon);
void ov_icon_set(lv_obj_t *obj, ov_icon_t icon);
