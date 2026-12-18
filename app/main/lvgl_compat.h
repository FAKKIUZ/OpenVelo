/* SPDX-License-Identifier: GPL-3.0-or-later
 * openvelo: three LVGL setters that c606-oss uses and the local LVGL 9.2.2 does not have. */
#pragma once
#include "lvgl.h"

static inline void lv_obj_set_hidden(lv_obj_t *o, bool on)
{
    if (on) lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
}
static inline void lv_obj_set_clickable(lv_obj_t *o, bool on)
{
    if (on) lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    else lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
}
static inline bool lv_obj_is_hidden(const lv_obj_t *o) { return lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN); }
