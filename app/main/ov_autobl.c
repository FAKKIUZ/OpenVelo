/* openvelo: automatic brightness, see ov_autobl.h. SPDX-License-Identifier: GPL-3.0-or-later */
#include "ov_autobl.h"
#include <math.h>

/* Calibrated on the device on 14/12 (5 points, one day, by eye): the sensor picks its own scale, so reading/range does not
 * follow the light, but the range does (0 dark, 50 evening lamp, 3000-6000 daylight indoors or in shade, 100000 full sun).
 * The curve is piecewise linear in log10(range): {log10(range), level}. Provisional: to be refined with more light. */
static const struct { float x; int level; } k_pt[] = { { 1.0f, 3 }, { 1.7f, 12 }, { 3.5f, 50 }, { 5.0f, 100 } };
#define X_FLOOR  0.0f    /* range 0 (the sensor sends it when dark or covered) */
#define X_CEIL   6.0f
#define SMOOTH   0.35f   /* weight of a new sample */
#define STEP_MAX 6       /* points per sample */

static bool s_have;
static float s_x;          /* smoothed log10(range) */
static int s_level;
static uint32_t s_range;
static uint16_t s_reading;

bool ov_autobl_decode(const uint8_t *f, size_t len, uint32_t *range, uint16_t *reading)
{
    /* A5 len 6F F1 type cmd | F1 04 range[4] reading[2] | crc[2]; cmd 0x10 = system */
    if (len < 6 + 8 + 2 || f[0] != 0xA5 || f[5] != 0x10 || f[6] != 0xF1 || f[7] != 0x04) return false;
    *range = (uint32_t)f[8] | ((uint32_t)f[9] << 8) | ((uint32_t)f[10] << 16) | ((uint32_t)f[11] << 24);
    *reading = (uint16_t)(f[12] | (f[13] << 8));
    return true;
}

static float log_range(float range)
{
    float x = range >= 1.0f ? log10f(range) : X_FLOOR;
    return x > X_CEIL ? X_CEIL : x;
}

static int curve_x(float x)
{
    const int n = (int)(sizeof k_pt / sizeof k_pt[0]);
    if (x <= k_pt[0].x) return k_pt[0].level;
    for (int i = 1; i < n; i++) {
        if (x <= k_pt[i].x) {
            float t = (x - k_pt[i - 1].x) / (k_pt[i].x - k_pt[i - 1].x);
            return k_pt[i - 1].level + (int)(t * (float)(k_pt[i].level - k_pt[i - 1].level) + 0.5f);
        }
    }
    return k_pt[n - 1].level;
}

int ov_autobl_curve(float range) { return curve_x(log_range(range)); }

void ov_autobl_reset(void)
{
    s_have = false;
    s_x = 0.0f;
    s_level = 0;
    s_range = 0;
    s_reading = 0;
}

void ov_autobl_feed(uint32_t range, uint16_t reading)
{
    float x = log_range((float)range);   /* the reading is kept for the diagnostics only */
    s_range = range;
    s_reading = reading;
    if (!s_have) {
        s_x = x;
    } else {
        s_x += SMOOTH * (x - s_x);
    }
    int target = curve_x(s_x);
    if (!s_have) {
        s_level = target;
        s_have = true;
    } else if (target > s_level) {
        s_level = target - s_level > STEP_MAX ? s_level + STEP_MAX : target;
    } else {
        s_level = s_level - target > STEP_MAX ? s_level - STEP_MAX : target;
    }
}

int ov_autobl_level(void) { return s_have ? s_level : 0; }

void ov_autobl_last(uint32_t *range, uint16_t *reading)
{
    *range = s_range;
    *reading = s_reading;
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

int ov_autobl_shown(bool on, int manual, int bias)
{
    if (!on || !s_have) return clampi(manual, OV_AUTOBL_MIN, OV_AUTOBL_MAX);
    return clampi(s_level + bias, OV_AUTOBL_MIN, OV_AUTOBL_MAX);
}

void ov_autobl_user_set(bool on, int pct, uint8_t *manual, int8_t *bias, int bias_max)
{
    pct = clampi(pct, OV_AUTOBL_MIN, OV_AUTOBL_MAX);
    if (on && s_have) *bias = (int8_t)clampi(pct - s_level, -bias_max, bias_max);
    else *manual = (uint8_t)pct;
}
