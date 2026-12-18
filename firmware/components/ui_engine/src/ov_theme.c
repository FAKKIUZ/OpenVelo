/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "ov_theme.h"
#include <math.h>

const ov_palette_t ov_palette_day = {
    .bg = 0xF2F4F7, .surface = 0xFFFFFF, .line = 0xD3D9E1, .text = 0x14181D, .muted = 0x59646F,
    .speed = 0x1266F1, .nav = 0x2E9E57, .sensor = 0xA8006A, .warn = 0xB3261E, .on_accent = 0xFFFFFF,
    .grade = { 0x2E8B57, 0xD99A00, 0xE8650A, 0xC0261E, 0x6A1B6E },
};
const ov_palette_t ov_palette_night = {
    .bg = 0x101418, .surface = 0x1A1E24, .line = 0x2D343E, .text = 0xF2F5F8, .muted = 0x9AA5B1,
    .speed = 0x4D94FF, .nav = 0x45BD72, .sensor = 0xFF7AC2, .warn = 0xFF6F61, .on_accent = 0x000000,
    .grade = { 0x3FA968, 0xD9A520, 0xE8762B, 0xE0483E, 0xB05CC8 },
};

int ov_grade_band(double g)
{
    return g < 0.03 ? 0 : g < 0.06 ? 1 : g < 0.09 ? 2 : g < 0.12 ? 3 : 4;
}

#define RAD (3.14159265358979323846 / 180)

double ov_sun_elevation(double lat, double lon, int64_t unix_utc)
{
    double d = unix_utc / 86400.0 - 10957.5;                 /* days from J2000.0 */
    double g = (357.529 + 0.98560028 * d) * RAD;
    double l = (280.459 + 0.98564736 * d + 1.915 * sin(g) + 0.020 * sin(2 * g)) * RAD;
    double e = (23.439 - 0.00000036 * d) * RAD;
    double ra = atan2(cos(e) * sin(l), cos(l));
    double dec = asin(sin(e) * sin(l));
    double gmst_deg = fmod(18.697374558 + 24.06570982441908 * d, 24.0) * 15;
    double ha = (gmst_deg + lon) * RAD - ra;
    return asin(sin(lat * RAD) * sin(dec) + cos(lat * RAD) * cos(dec) * cos(ha)) / RAD;
}

bool ov_theme_is_night(ov_theme_mode_t mode, bool night_now, bool known, double elevation)
{
    if (mode == OV_THEME_DAY) return false;
    if (mode == OV_THEME_NIGHT) return true;
    if (!known) return night_now;
    return elevation < (night_now ? -0.633 : -1.033);
}
