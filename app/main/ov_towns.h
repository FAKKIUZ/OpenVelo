/* openvelo: which municipality is this position in (.ovtowns, written by tools/ovtowns.py).
 * Plain C, no allocation: the caller keeps the towns around the rider in memory (ov_towns_window). SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define OV_TOWN_NAME    40
#define OV_TOWN_MARGIN_M 40.0   /* how far inside a new town before it is announced */

typedef struct {
    const uint8_t *data;
    size_t len;
    int count;
} ov_towns_t;

typedef struct {
    char current[OV_TOWN_NAME];   /* "" = not known yet */
} ov_town_state_t;

/* Reads from f, a whole .ovtowns file of any size, only the towns whose box is within about 11 km of the position,
 * into buf as a smaller file of the same format for ov_towns_open. Returns its length (a header alone if no town is near),
 * 0 if the file is broken or the towns do not fit in cap. */
size_t ov_towns_window(FILE *f, int32_t lat_ud, int32_t lon_ud, void *buf, size_t cap);
/* true when the towns read around (from_lat, from_lon) should be read again for this position (about 5 km away). */
bool ov_towns_stale(int32_t from_lat, int32_t from_lon, int32_t lat_ud, int32_t lon_ud);
bool ov_towns_open(ov_towns_t *t, const void *data, size_t len);   /* checks the whole file */
/* Name of the town containing the position, NULL if none; `edge_m` = distance to its border. */
const char *ov_towns_at(const ov_towns_t *t, int32_t lat_ud, int32_t lon_ud, double *edge_m);
/* Feed every position. Returns the name when a different town has been entered (by at least the margin),
 * else NULL. The first town found after start is remembered silently. */
const char *ov_towns_update(const ov_towns_t *t, ov_town_state_t *s, int32_t lat_ud, int32_t lon_ud);
/* One file per map area, one of them in use. Looks for towns to use instead of the ones of file `have` (-1: none), reading
 * into *out, which is not the set in use: that one can be asked about meanwhile. `stale`: `have` must be read again for this
 * position. want(ctx, i): is file i worth reading here? load(ctx, i, out) frees whatever *out holds and reads file i into it;
 * false (and *out empty) if it cannot. Returns the file whose towns are now in *out: one that contains the position, or
 * `have` read again. -1: nothing to take, *out may hold leftovers for the caller to free. */
int ov_towns_find(int have, bool stale, ov_towns_t *out, int n, bool (*want)(void *ctx, int i),
                  bool (*load)(void *ctx, int i, ov_towns_t *t), void *ctx,
                  int32_t lat_ud, int32_t lon_ud);
