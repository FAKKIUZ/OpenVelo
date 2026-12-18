/* openvelo: display units. Everything is stored and computed in metric; only the text shown converts.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>

/* `unit` is the metric one: "km", "km/h", "m" or "m/h". Anything else passes through unchanged. */
double units_conv(const char *unit, double v);
const char *units_label(const char *unit);
void units_far(char *out, size_t n, float metres, int decimals);   /* "12.3 km" / "7.6 mi" */
void units_near(char *out, size_t n, float metres);                /* "350 m" / "1148 ft" */
void units_clock(char *out, size_t n, int hour, int min);          /* "14:05" / "2:05" */
int units_hour(int hour);                                          /* 14 -> 2 with the 12 hour clock */
