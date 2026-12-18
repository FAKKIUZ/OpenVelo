/* SPDX-License-Identifier: GPL-3.0-or-later
 * Windowed reader of `.ovroute` v1 (docs/architecture/ovroute-format.md).
 * Plain C: no ESP-IDF, no allocation, no file access of its own. The caller supplies a read callback and the
 * storage (ovr_t); the file is untrusted input and is never held as a whole in memory. Not thread safe. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "ovroute_types.h"

#define OVR_MAX_FILE      4194304u
#define OVR_MAX_POINTS    200000u
#define OVR_MAX_BLOCKS    782u
#define OVR_MAX_TURNS     8192u
#define OVR_MAX_CLIMBS    512u
#define OVR_MAX_STRINGS   524288u
#define OVR_MAX_BREAKS    4096u
#define OVR_MAX_SECTIONS  16u
#define OVR_CACHE_BLOCKS  4

typedef struct { uint32_t offset, length, count, crc; bool present; } ovr_section_t;

typedef struct {
    uint32_t point_count, total_distance_cm, total_ascent_cm, total_descent_cm, flags, name_ref;
    uint32_t simplify_h_cm, simplify_v_cm, smooth_window_cm, ascent_hysteresis_cm;
    uint16_t minor, generator[3];
    int32_t min_lat, min_lon, max_lat, max_lon;
    uint8_t source_sha256[32];
} ovr_header_t;

typedef struct {
    uint32_t point_index, distance_cm;
    uint8_t type, roundabout_exit, source, confidence;  /* type may be unknown (>= 10): show a generic cue */
    uint32_t street_ref, text_ref;
} ovr_turn_t;

typedef struct {
    uint32_t start_index, end_index, start_distance_cm, end_distance_cm, ascent_cm, score, name_ref;
    int16_t average_gradient, maximum_gradient;
    uint8_t category;
} ovr_climb_t;

typedef struct {
    ovr_read_fn read;
    void *ctx;
    uint32_t size;
    ovr_error_t failed;                     /* sticky: any failure invalidates the whole route */
    ovr_header_t header;
    ovr_section_t section[8];               /* indexed by section type 1..7 */
    uint32_t table_end;
    uint8_t blocks[OVR_MAX_BLOCKS * 24];
    uint8_t cache[OVR_CACHE_BLOCKS][OVR_BLOCK_POINTS * 16];
    int32_t cached[OVR_CACHE_BLOCKS];
    uint32_t used[OVR_CACHE_BLOCKS], tick;
    uint8_t scratch[1026];
} ovr_t;

ovr_error_t ovr_open(ovr_t *r, ovr_read_fn read, void *ctx, uint32_t size);
ovr_error_t ovr_verify_full(ovr_t *r);      /* every block, the POINTS CRC, padding, turn and climb distances */

ovr_error_t ovr_point(ovr_t *r, uint32_t index, ov_point_t *out);
ovr_error_t ovr_is_break(ovr_t *r, uint32_t index, bool *out);
uint32_t ovr_block_count(const ovr_t *r);
ovr_error_t ovr_block(const ovr_t *r, uint32_t k, ov_box_t *box, uint32_t *start_distance_cm);

/* "not computed" (absent section) is has == false; "none found" is has == true with count 0 */
bool ovr_has_turns(const ovr_t *r);
bool ovr_has_climbs(const ovr_t *r);
uint32_t ovr_turn_count(const ovr_t *r);
uint32_t ovr_climb_count(const ovr_t *r);
uint32_t ovr_waypoint_count(const ovr_t *r);
uint32_t ovr_break_count(const ovr_t *r);
ovr_error_t ovr_turn(ovr_t *r, uint32_t i, ovr_turn_t *out);
ovr_error_t ovr_climb(ovr_t *r, uint32_t i, ovr_climb_t *out);
ovr_error_t ovr_waypoint(ovr_t *r, uint32_t i, ov_waypoint_t *out);
/* out must hold at least OV_DESC_MAX + 1 bytes when `description`, else OV_TEXT_MAX + 1; "" for no string */
ovr_error_t ovr_string(ovr_t *r, uint32_t ref, bool description, char *out);

ov_route_source_t ovr_source(ovr_t *r);
