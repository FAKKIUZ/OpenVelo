/* SPDX-License-Identifier: GPL-3.0-or-later
 * Day/night colour tokens and the automatic choice from the sun. Plain C, no LVGL: testable on its own.
 * Colours are 0xRRGGBB; both themes use the same roles, so screens never name a colour. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { OV_THEME_AUTO, OV_THEME_DAY, OV_THEME_NIGHT, OV_THEME_MODE_COUNT } ov_theme_mode_t;

typedef struct {
    uint32_t bg, surface, line, text, muted;
    uint32_t speed, nav, sensor, warn;   /* functional accents */
    uint32_t on_accent;                  /* text on an accent background */
    uint32_t grade[5];                   /* climb profile: < 3 %, < 6 %, < 9 %, < 12 %, steeper */
} ov_palette_t;

extern const ov_palette_t ov_palette_day, ov_palette_night;

/* Colour band (index into grade[]) of a gradient given as a ratio: 0.06 is 6 %. Uphill only; below 3 % is band 0. */
int ov_grade_band(double ratio);

/* Sun elevation in degrees (low precision, about 0.1 degree) for a place and a UTC time. */
double ov_sun_elevation(double lat_deg, double lon_deg, int64_t unix_utc);

/* Whether to show the night theme. In AUTO, without a known elevation, the current theme is kept. Sunrise and sunset
 * are at -0.833 degrees; a +-0.2 degree dead band stops repeated switching. */
bool ov_theme_is_night(ov_theme_mode_t mode, bool night_now, bool elevation_known, double elevation_deg);
