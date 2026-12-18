/* SPDX-License-Identifier: GPL-3.0-or-later
 * Types shared by the two route sources: `.ovroute` (ovroute.h) and indexed GPX (ovgpx.h). */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define OV_BLOCK_UNUSED   (-1)
#define OVR_BLOCK_POINTS  256u
#define OV_MAX_WAYPOINTS  4096u
#define OV_TEXT_MAX       128
#define OV_DESC_MAX       1024
#define OV_ELE_UNKNOWN    INT32_MIN
#define OV_NO_STRING      0xFFFFFFFFu

typedef enum {
    OVR_OK = 0,
    OVR_ERR_IO,          /* the read callback failed */
    OVR_ERR_FORMAT,      /* not a file of this format or major */
    OVR_ERR_LIMIT,       /* a limit of the specification is exceeded */
    OVR_ERR_CRC,         /* damaged or changed bytes */
    OVR_ERR_CONTENT,     /* well formed but inconsistent content */
    OVR_ERR_ARG,         /* caller error; does not invalidate the route */
} ovr_error_t;

/* Read exactly len bytes at offset; return 0 on success. Called only inside 0..size. */
typedef int (*ovr_read_fn)(void *ctx, uint32_t offset, void *buf, uint32_t len);

typedef struct { int32_t lat, lon; uint32_t distance_cm; int32_t elevation_cm; } ov_point_t;
typedef struct { int32_t min_lat, min_lon, max_lat, max_lon; } ov_box_t;

typedef struct {
    int32_t lat, lon, elevation_cm;
    char name[OV_TEXT_MAX + 1], description[OV_DESC_MAX + 1], type[OV_TEXT_MAX + 1], symbol[OV_TEXT_MAX + 1];
} ov_waypoint_t;

/* One interface over both sources, for the route logic (specification, section 8). */
typedef struct {
    void *ctx;
    uint32_t (*point_count)(void *ctx);
    ovr_error_t (*point)(void *ctx, uint32_t i, ov_point_t *out);
    ovr_error_t (*is_break)(void *ctx, uint32_t i, bool *out);
    ovr_error_t (*block)(void *ctx, uint32_t k, ov_box_t *box, uint32_t *start_distance_cm);
    uint32_t (*waypoint_count)(void *ctx);
    ovr_error_t (*waypoint)(void *ctx, uint32_t i, ov_waypoint_t *out);
} ov_route_source_t;
