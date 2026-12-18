/* openvelo: the one button of pages and popups. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "lvgl.h"
#include "ov_style.h"

/* B_MAIN: accent fill; B_SOFT: panel with a 1 px line; B_RED: state red (destructive) */
typedef enum { B_MAIN, B_SOFT, B_RED } btn_kind_t;

#define BTN_H_MAIN 54    /* the main action pinned at the bottom of a page */
#define BTN_H 46         /* a button inside a page */
#define BTN_H_SMALL 40   /* popups, confirmations, small steppers */

/* Full-width button with an optional icon and a text (font 18, 14 when the text is long).
 * Map overlay buttons are not made here (mapview.c). */
lv_obj_t *ov_button(lv_obj_t *parent, btn_kind_t kind, const lv_image_dsc_t *icon, const char *text, int h,
                    lv_event_cb_t cb, void *ud);
