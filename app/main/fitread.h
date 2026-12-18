/* Origin: HighwayStar/c606-oss @ ec9f1ee6ef88bda847091ef94180399831e63f87, main/fitread.h
 * Copyright (C) Vitalii Tomin (HighwayStar) and contributors. GPL-3.0-or-later.
 * Modified by openvelo (sport name read, read in slices); see UPSTREAM.md. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

/* Minimal FIT activity reader for the ride history: streams a file once,
 * hands every `record` with its position to a callback (the route loader
 * turns them into a track for the map) and collects a summary from the
 * `session` message — or, when the file has none (power lost mid-ride),
 * from the records themselves.
 *
 * Tolerant by design: the vendor's files have a zero data size in the
 * header and no trailing CRC, so the reader goes by the file size, stops
 * quietly at the first byte it cannot make sense of and keeps what it has.
 * Big-endian definitions, developer fields and compressed-timestamp
 * headers are handled; only the fields listed in fitread.c are decoded. */

typedef struct {
    uint32_t timestamp;      /* FIT seconds, 0 = none */
    double lat, lon;         /* degrees, valid when has_pos */
    float alt_m;             /* valid when has_alt */
    float speed_ms;          /* < 0 = none */
    float distance_m;        /* < 0 = none */
    int hr, cadence, power, temp_c;   /* -1 / INT_MIN (temp) = none */
    bool has_pos, has_alt;
} fit_rec_t;

typedef struct {
    bool has_session;        /* summary from the session message (else derived from the records) */
    uint32_t start_time;     /* FIT seconds (unix = + FIT_EPOCH_UNIX) */
    uint32_t end_time;
    uint32_t elapsed_ms, timer_ms;
    float distance_m;        /* < 0 = unknown */
    float avg_speed_ms, max_speed_ms;
    int avg_hr, max_hr, avg_cad, max_cad, avg_power, max_power;   /* -1 = unknown */
    int ascent_m, descent_m, calories;
    float max_alt_m, min_alt_m;
    bool has_alt;
    int laps;                /* lap messages seen */
    uint32_t records;
    uint16_t manufacturer, product;
    char product_name[17];
    char sport_name[17];     /* name of the sport message: openvelo writes the activity there */
} fit_summary_t;

typedef void (*fitread_record_cb)(const fit_rec_t *r, void *ctx);

/* Reads `path`. `cb` (optional) gets every record; `sum` (optional) the
 * summary. Fails only when the file cannot be opened or is not a FIT file. */
esp_err_t fitread_file(const char *path, fitread_record_cb cb, void *ctx, fit_summary_t *sum);

/* The same read in slices, so the interface task can give a few KB per tick instead of the whole file at once
 * (fitread_file is fitread_begin + one unlimited fitread_step: the result is the same). fitread_begin opens the
 * file and checks its header (same errors as fitread_file); fitread_step reads about `max_bytes` and returns
 * FITREAD_MORE (call again) or ESP_OK (done: the summary is complete and the read is released, the pointer is dead).
 * Stop early with fitread_cancel. A vendor ".ZIP" file is unpacked whole in fitread_begin. */
#define FITREAD_MORE 1
typedef struct fitread fitread_t;
esp_err_t fitread_begin(const char *path, fitread_record_cb cb, void *ctx, fit_summary_t *sum, fitread_t **out);
int fitread_step(fitread_t *s, size_t max_bytes);
void fitread_cancel(fitread_t *s);

/* Summary of one of the vendor's compressed files without reading all of it (see fitread.c). ESP_ERR_NOT_SUPPORTED:
 * not such a file or no session at its end: use fitread_file(). The record callback is not available. */
esp_err_t fitread_vendor_summary(const char *path, fit_summary_t *sum);
