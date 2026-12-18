/* SPDX-License-Identifier: GPL-3.0-or-later
 * Degraded fallback of docs/architecture/ovroute-format.md, section 8: navigate on a raw GPX through an index
 * held in memory (PSRAM on the device), re-reading it in windows. Nothing is ever written: the only access to
 * storage is the read callback. UTF-8 only. No ESP-IDF, no allocation. Not thread safe. */
#pragma once
#include "ovroute_types.h"

#define OVG_MAX_SIZE     (64u * 1024 * 1024)
#define OVG_MAX_POINTS   2000000u          /* in total, inserted points included */
#define OVG_MAX_BLOCKS   7813u
#define OVG_MAX_BREAKS   4096u
#define OVG_MAX_DEPTH    32
#define OVG_MAX_VALUE    65536u
#define OVG_CACHE_BLOCKS 4
#define OVG_READ_BUFFER  16384u

typedef struct {
    uint32_t offset, sub;                   /* GPX offset of the raw point; sub > 0: inserted point of its gap */
    ov_box_t box;
    uint32_t start_distance_cm, crc;
} ovg_block_t;

typedef struct { int32_t lat, lon; uint32_t offset, crc; } ovg_waypoint_index_t;

typedef struct { uint32_t hash, length; uint8_t id; bool any; } ovg_frame_t;

#define OVG_MAX_ATTRIBUTES 64

/* decimal text read as a stream, so that its length is only bounded by OVG_MAX_VALUE, as in the generator */
typedef struct { int64_t whole; uint8_t state, frac_len; char frac[8]; bool negative; } ovg_number_t;

typedef struct {
    ovr_read_fn read;
    void *ctx;
    uint32_t size;
    ovr_error_t failed;                     /* sticky */

    uint32_t point_count, total_distance_cm, total_ascent_cm, total_descent_cm;
    uint32_t block_count, break_count, waypoint_count;
    bool from_route;                        /* points come from rtept: the GPX has no trkpt */
    char name[OV_TEXT_MAX + 1];

    ovg_block_t blocks[OVG_MAX_BLOCKS];
    uint32_t breaks[OVG_MAX_BREAKS];
    ovg_waypoint_index_t waypoints[OV_MAX_WAYPOINTS];

    ov_point_t cache[OVG_CACHE_BLOCKS][OVR_BLOCK_POINTS];
    int32_t cached[OVG_CACHE_BLOCKS];
    uint32_t used[OVG_CACHE_BLOCKS], tick;

    /* parser */
    uint8_t buffer[OVG_READ_BUFFER];
    uint32_t buf_start, buf_len, pos, tag_start;
    ovg_frame_t stack[OVG_MAX_DEPTH];
    uint32_t text_length[OVG_MAX_DEPTH];
    int depth;
    bool root_seen, stop;
    uint32_t crc_element, crc_anchor, crc_block;
    bool in_element, anchor_live, block_live;
    uint32_t u8_need, u8_cp, u8_min;        /* incremental UTF-8 check */
    uint32_t attr_hash[OVG_MAX_ATTRIBUTES], attr_length[OVG_MAX_ATTRIBUTES];
    uint32_t brackets;                      /* consecutive ']' in character data */
    bool bom, in_ele;
} ovg_working_t;

typedef struct {
    ovg_working_t w;
    /* state of the pass in progress */
    /* twice the longest field: cleaning shrinks a C1 control from 2 bytes to 1 */
    struct { char data[2 * OV_DESC_MAX + 8]; uint32_t len; bool full; } text;
    ovg_number_t num_lat, num_lon, num_ele;
    bool has_lat, has_lon;
    char name_trk[OV_TEXT_MAX + 1], name_rte[OV_TEXT_MAX + 1], cmt[OV_DESC_MAX + 1];
    bool seen_name_trk, seen_name_rte;
    uint8_t seen_wpt_fields;
    ov_waypoint_t *wpt_out;
    struct { int32_t lat, lon, ele; uint32_t offset; } point, last;
    uint32_t wpt_offset;
    int32_t wpt_lat, wpt_lon;
    bool have_last, new_segment, seen_trkpt, have_ref;
    int32_t ele_ref;
    int mode;
    /* window reload */
    uint32_t want, produced, skip, distance;
    ov_point_t *out;
} ovg_t;

ovr_error_t ovg_open(ovg_t *g, ovr_read_fn read, void *ctx, uint32_t size);
ovr_error_t ovg_point(ovg_t *g, uint32_t index, ov_point_t *out);
ovr_error_t ovg_is_break(ovg_t *g, uint32_t index, bool *out);
ovr_error_t ovg_block(const ovg_t *g, uint32_t k, ov_box_t *box, uint32_t *start_distance_cm);
ovr_error_t ovg_waypoint(ovg_t *g, uint32_t i, ov_waypoint_t *out);
/* turns and climbs are "not computed" for a GPX source */

ov_route_source_t ovg_source(ovg_t *g);
