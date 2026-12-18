/* SPDX-License-Identifier: GPL-3.0-or-later
 * Frames built from the examples in the c606-oss hardware notes (CRC bytes not checked by the decoder). */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "nrf_decode.h"

int main(void)
{
    nrf_sensor_t s;
    const uint8_t bat[] = { 0xA5, 0x0C, 0x6F, 0xF1, 4, 0x00, 'R', 0xFF, 0xFF, 0xFF, 0xF7, 0x10, 0x64, 0xFF, 0, 0 };
    assert(nrf_decode_sensor(bat, sizeof bat, &s) && s.kind == NRF_SENSOR_BATTERY);
    assert(s.battery_mv == 4343 && s.battery_percent == 100);
    uint8_t baro[] = { 0xA5, 0x0C, 0x6F, 0xF1, 4, 0x10, 0xF1, 0x03, 0xAD, 0x0B, 0xBC, 0x2B, 0x92, 0x00, 0, 0 };
    assert(nrf_decode_sensor(baro, sizeof baro, &s) && s.kind == NRF_SENSOR_BARO);
    assert(fabs(s.temperature_c - 29.89) < 1e-9 && fabs(s.pressure_pa - 95794.52) < 1e-9);
    assert(!nrf_decode_sensor(baro, sizeof baro - 1, &s) && s.kind == NRF_SENSOR_NONE);
    baro[12] = 0xFF;                                          /* pressure out of range */
    assert(!nrf_decode_sensor(baro, sizeof baro, &s));
    assert(fabs(baro_altitude_m(101325)) < 1e-9 && fabs(baro_altitude_m(95794.52) - 472) < 3);

    baro_ride_t r = { 0 };
    for (int i = 0; i <= 100; i++) baro_ride_step(&r, 100 + i * 0.5 + (i % 2) * 0.3, i * 10, true);   /* 5 % */
    assert(r.grade_known && fabs(r.grade - 0.05) < 0.007);
    assert(r.ascent_m > 47 && r.ascent_m < 51);
    double up = r.ascent_m;
    baro_ride_step(&r, 300, 1000, false);                     /* paused */
    baro_ride_step(&r, 300.5, 1000, true);
    assert(r.ascent_m == up);
    puts("PASS: nrf_decode");
    return 0;
}
