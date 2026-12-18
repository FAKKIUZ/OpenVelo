/* SPDX-License-Identifier: GPL-3.0-or-later
 * See nrf_decode.h. */
#include "nrf_decode.h"
#include <math.h>
#include <string.h>

static unsigned u16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }

bool nrf_decode_sensor(const uint8_t *f, size_t len, nrf_sensor_t *out)
{
    memset(out, 0, sizeof *out);
    if (len < 16 || len != (size_t)f[1] + 4 || f[0] != 0xA5) return false;
    const uint8_t *p = f + 6;                    /* payload, at least 8 bytes */
    if (f[5] == 0x00 && p[0] == 'R') {
        if (p[6] > 100) return false;
        out->kind = NRF_SENSOR_BATTERY;
        out->battery_mv = (uint16_t)u16(p + 4);
        out->battery_percent = p[6];
        return true;
    }
    if (f[5] == 0x10 && p[0] == 0xF1 && p[1] == 0x03) {
        double t = (int16_t)u16(p + 2) / 100.0;
        double pa = (u16(p + 4) | (uint32_t)u16(p + 6) << 16) / 100.0;
        if (t < -40 || t > 85 || pa < 30000 || pa > 110000) return false;
        out->kind = NRF_SENSOR_BARO;
        out->temperature_c = t;
        out->pressure_pa = pa;
        return true;
    }
    return false;
}

double baro_altitude_m(double pressure_pa) { return 44330 * (1 - pow(pressure_pa / 101325, 0.1903)); }

void baro_ride_step(baro_ride_t *r, double alt_m, double distance_m, bool count)
{
    if (!r->started || distance_m < r->from_dist_m) {
        r->started = true;
        r->grade_known = false;
        r->base_m = r->from_alt_m = alt_m;
        r->from_dist_m = distance_m;
    }
    if (!count) {
        r->base_m = alt_m;
    } else if (alt_m - r->base_m >= 2) {
        r->ascent_m += alt_m - r->base_m;
        r->base_m = alt_m;
    } else if (r->base_m - alt_m >= 2) {
        r->base_m = alt_m;
    }
    if (distance_m - r->from_dist_m >= 50) {
        r->grade = (alt_m - r->from_alt_m) / (distance_m - r->from_dist_m);
        r->grade_known = true;
        r->from_alt_m = alt_m;
        r->from_dist_m = distance_m;
    }
}
