/* SPDX-License-Identifier: GPL-3.0-or-later
 * Decoder of the sensor frames of the nRF co-processor and the barometric ride values. Pure code, no driver.
 * Layout as documented by HighwayStar/c606-oss @ ec9f1ee6, docs/HARDWARE.md (measured there on a Magene C606; that
 * document reports battery and temperature/pressure on a CC700 Pro too, without offsets). NOT verified on our unit.
 * The frame CRC is checked by the link (nrf_link.c), not here. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum { NRF_SENSOR_NONE, NRF_SENSOR_BATTERY, NRF_SENSOR_BARO } nrf_sensor_kind_t;

typedef struct {
    nrf_sensor_kind_t kind;
    uint16_t battery_mv;
    uint8_t battery_percent;
    double temperature_c, pressure_pa;
} nrf_sensor_t;

/* `frame` starts at the 0xA5 byte, `len` includes the CRC. False for any other or implausible frame. */
bool nrf_decode_sensor(const uint8_t *frame, size_t len, nrf_sensor_t *out);

/* Altitude for the standard sea-level pressure: not calibrated, only differences are meaningful. */
double baro_altitude_m(double pressure_pa);

typedef struct {
    bool started, grade_known;
    double base_m, ascent_m;             /* ascent counted with a 2 m hysteresis */
    double from_alt_m, from_dist_m, grade;
} baro_ride_t;

/* `count` false (paused): the altitude is followed but nothing is added to the ascent. The gradient is updated every
 * 50 m of distance. */
void baro_ride_step(baro_ride_t *r, double alt_m, double distance_m, bool count);
