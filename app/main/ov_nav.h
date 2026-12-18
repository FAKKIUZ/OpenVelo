/* Turn directions along the loaded route. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

typedef enum { OV_NAV_OFF, OV_NAV_ARROW, OV_NAV_STREET } ov_nav_mode_t;

void ov_nav_start(void);                    /* under the LVGL lock */
ov_nav_mode_t ov_nav_mode(void);
void ov_nav_set_mode(ov_nav_mode_t mode);

#include "lvgl.h"
/* A turn card for the settings: mode OV_NAV_ARROW small, OV_NAV_STREET wide with `street`. */
void ov_nav_preview(lv_obj_t *parent, ov_nav_mode_t mode, const char *street, int width);
