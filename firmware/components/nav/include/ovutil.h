/* SPDX-License-Identifier: GPL-3.0-or-later
 * CRC32, UTF-8 and the integer geometry of the `.ovroute` specification (section 7.3).
 * Same results as tools/ovroute.py, bit for bit. No floating point. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define OV_LAT_MAX    900000000
#define OV_LON_MAX    1800000000
#define OV_SUBDIVIDE  1000000

/* zlib-compatible: start with 0 and feed the previous result back */
uint32_t ov_crc32(uint32_t crc, const void *data, size_t len);
bool ov_utf8_valid(const uint8_t *s, size_t len);

int64_t ov_round_div(int64_t a, int64_t b);   /* b > 0, half away from zero */
uint32_t ov_cos_q30(int32_t lat);
uint32_t ov_piece_cm(int32_t lat1, int32_t lon1, int32_t lat2, int32_t lon2);
/* number of pieces of a gap: points 1..n-1 are inserted */
uint32_t ov_gap_pieces(int32_t lat1, int32_t lon1, int32_t lat2, int32_t lon2);
void ov_gap_point(int32_t lat1, int32_t lon1, int32_t lat2, int32_t lon2, uint32_t n, uint32_t i,
                  int32_t *lat, int32_t *lon);
