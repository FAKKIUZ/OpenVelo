/* SPDX-License-Identifier: GPL-3.0-or-later
 * Climb detection (docs/architecture/climb-detection.md): C port of detect_climbs() of tools/ovroute.py with the
 * default parameters, integer arithmetic, same results (test/nav/test_climb_c.py). Plain C. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "ovroute.h"          /* ovr_climb_t, OV_ELE_UNKNOWN */

/* Longest piece between two points with elevation; a longer one is searched as a break. */
#define OVC_MAX_PIECE_CM 1500000u

/* Smallest climb kept: length in cm and average gradient in basis points (1 % = 100). Defaults 500 m and 3 %
 * (climb-detection.md). Not thread safe: call before ovclimb_detect() from the same thread. */
void ovclimb_set_min(uint32_t length_cm, uint32_t gradient_bp);

/* Fills missing elevations between two known ones, by distance (format section 7.4, step 1). */
void ovclimb_interpolate(const uint32_t *dist_cm, int32_t *ele_cm, size_t n);

/* Bytes of work memory ovclimb_detect() needs for this route. The library allocates nothing. */
size_t ovclimb_work_size(const uint32_t *dist_cm, size_t n);

/* `dist_cm` never decreases; `ele_cm` is interpolated, OV_ELE_UNKNOWN where unknown. Writes up to `max` climbs
 * (start_index / end_index / name_ref unused) and returns their number, or -1 if `work_size` is too small or the route too long.
 * `work` must be aligned as for int64_t (what malloc() returns). */
int ovclimb_detect(const uint32_t *dist_cm, const int32_t *ele_cm, size_t n, void *work, size_t work_size,
                   ovr_climb_t *out, int max);
