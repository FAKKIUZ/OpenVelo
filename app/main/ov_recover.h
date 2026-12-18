/* openvelo: reads back a ride file left open by a power cut. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* One record message, with the FIT "invalid" value where the file has nothing. */
typedef struct {
    uint32_t timestamp, distance;   /* distance in cm */
    int32_t lat, lon;
    uint16_t altitude, speed, power, calories, grade;
    uint8_t heart_rate, cadence;
    int8_t temperature;
} ov_rec_t;

typedef void (*ov_rec_cb_t)(const ov_rec_t *r, void *ctx);
typedef void (*ov_lap_cb_t)(uint32_t timestamp, void *ctx);

/* True when the file was never closed: it has data but the header still says there is none. */
bool ov_recover_is_open(const char *path);

/* The newest (by name) unclosed .fit of `dir` into `out`; false when there is none. */
bool ov_recover_find(const char *dir, char *out, size_t size);

/* Walks the messages, calling `rec` for every record and `lap` for every lap closed during the ride.
 * Returns how many bytes from the start of the file hold whole messages (a half written tail, or the
 * closing messages of an earlier attempt, are left out); 0 when this is not a FIT file.
 * Only what fit.c writes is understood: no compressed timestamps, no developer fields, little endian. */
size_t ov_recover_scan(FILE *f, ov_rec_cb_t rec, ov_lap_cb_t lap, void *ctx);
