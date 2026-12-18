/* openvelo: see ov_towns.h. SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <string.h>
#include "ov_towns.h"

#define HEADER   8
#define RECORD   (16 + OV_TOWN_NAME + 2)

static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static int32_t i32(const uint8_t *p)
{
    return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24);
}

#define WINDOW_LAT 100000   /* microdegrees: 11 km north and south, 11 km east and west at 45 degrees */
#define WINDOW_LON 140000

#define MOVED_LAT  50000    /* half the window, so the rider is always well inside it */
#define MOVED_LON  70000

bool ov_towns_stale(int32_t from_lat, int32_t from_lon, int32_t lat_ud, int32_t lon_ud)
{
    int64_t dy = (int64_t)lat_ud - from_lat, dx = (int64_t)lon_ud - from_lon;
    return dy > MOVED_LAT || dy < -MOVED_LAT || dx > MOVED_LON || dx < -MOVED_LON;
}

size_t ov_towns_window(FILE *f, int32_t lat_ud, int32_t lon_ud, void *buf, size_t cap)
{
    uint8_t *out = buf, rec[RECORD];
    if (fseek(f, 0, SEEK_END) != 0) return 0;
    long size = ftell(f);
    if (size < HEADER || fseek(f, 0, SEEK_SET) != 0 || cap < HEADER || fread(out, 1, HEADER, f) != HEADER) return 0;
    if (memcmp(out, "OVTN", 4) != 0 || u16(out + 4) != 1) return 0;
    int count = u16(out + 6), kept = 0;
    size_t n = HEADER;
    long at = HEADER;
    for (int i = 0; i < count; i++) {
        if (size - at < RECORD || fread(rec, 1, RECORD, f) != RECORD) return 0;
        at += RECORD;
        bool keep = (int64_t)i32(rec) <= (int64_t)lat_ud + WINDOW_LAT && (int64_t)i32(rec + 8) >= (int64_t)lat_ud - WINDOW_LAT &&
                    (int64_t)i32(rec + 4) <= (int64_t)lon_ud + WINDOW_LON && (int64_t)i32(rec + 12) >= (int64_t)lon_ud - WINDOW_LON;
        if (keep) {
            if (cap - n < RECORD) return 0;
            memcpy(out + n, rec, RECORD);
            n += RECORD;
            kept++;
        }
        for (int r = u16(rec + RECORD - 2); r > 0; r--) {
            uint8_t head[2];
            if (size - at < 2 || fread(head, 1, 2, f) != 2) return 0;
            at += 2;
            long bytes = (long)u16(head) * 8;
            if (size - at < bytes) return 0;
            at += bytes;
            if (keep) {
                if (cap - n < 2 + (size_t)bytes) return 0;
                memcpy(out + n, head, 2);
                if (fread(out + n + 2, 1, (size_t)bytes, f) != (size_t)bytes) return 0;
                n += 2 + (size_t)bytes;
            } else {   /* read past it: a seek per border would throw away the read buffer */
                uint8_t skip[512];
                for (long left = bytes; left > 0; left -= (long)sizeof skip) {
                    size_t part = left < (long)sizeof skip ? (size_t)left : sizeof skip;
                    if (fread(skip, 1, part, f) != part) return 0;
                }
            }
        }
    }
    out[6] = (uint8_t)kept;
    out[7] = (uint8_t)(kept >> 8);
    return n;
}

bool ov_towns_open(ov_towns_t *t, const void *data, size_t len)
{
    const uint8_t *d = data;
    memset(t, 0, sizeof *t);
    if (len < HEADER || memcmp(d, "OVTN", 4) != 0 || u16(d + 4) != 1) return false;
    size_t at = HEADER;
    int count = u16(d + 6);
    for (int i = 0; i < count; i++) {
        if (len - at < RECORD || d[at + 16 + OV_TOWN_NAME - 1] != 0) return false;
        int rings = u16(d + at + RECORD - 2);
        at += RECORD;
        for (int r = 0; r < rings; r++) {
            if (len - at < 2) return false;
            size_t bytes = (size_t)u16(d + at) * 8;
            at += 2;
            if (len - at < bytes) return false;
            at += bytes;
        }
    }
    t->data = d;
    t->len = len;
    t->count = count;
    return true;
}

/* Even-odd containment over all rings and distance to the nearest edge, in one pass. */
static bool inside(const uint8_t *p, int rings, int32_t lat, int32_t lon, double *edge_m)
{
    const double ky = 0.11132, kx = ky * cos(lat / 1e6 * 3.14159265358979323846 / 180);
    bool in = false;
    double best = 1e18;
    for (int r = 0; r < rings; r++) {
        int n = u16(p);
        p += 2;
        for (int i = 0; i + 1 < n; i++) {
            int32_t ay = i32(p + 8 * i), ax = i32(p + 8 * i + 4);
            int32_t by = i32(p + 8 * i + 8), bx = i32(p + 8 * i + 12);
            if ((ay > lat) != (by > lat) && lon < ax + (double)(lat - ay) * (bx - ax) / (by - ay)) in = !in;
            double x0 = (ax - lon) * kx, y0 = (ay - lat) * ky;
            double dx = (bx - ax) * kx, dy = (by - ay) * ky, l = dx * dx + dy * dy;
            double s = l > 0 ? -(x0 * dx + y0 * dy) / l : 0;
            s = s < 0 ? 0 : s > 1 ? 1 : s;
            double d = (x0 + s * dx) * (x0 + s * dx) + (y0 + s * dy) * (y0 + s * dy);
            if (d < best) best = d;
        }
        p += 8 * (size_t)n;
    }
    if (edge_m) *edge_m = sqrt(best);
    return in;
}

const char *ov_towns_at(const ov_towns_t *t, int32_t lat_ud, int32_t lon_ud, double *edge_m)
{
    const uint8_t *p = t->data + HEADER;
    for (int i = 0; i < t->count; i++) {
        const uint8_t *rec = p;
        int rings = u16(rec + RECORD - 2);
        p += RECORD;
        const uint8_t *first = p;
        for (int r = 0; r < rings; r++) p += 2 + 8 * (size_t)u16(p);
        if (lat_ud < i32(rec) || lon_ud < i32(rec + 4) || lat_ud > i32(rec + 8) || lon_ud > i32(rec + 12)) continue;
        if (inside(first, rings, lat_ud, lon_ud, edge_m)) return (const char *)rec + 16;
    }
    return NULL;
}

const char *ov_towns_update(const ov_towns_t *t, ov_town_state_t *s, int32_t lat_ud, int32_t lon_ud)
{
    double edge = 0;
    const char *name = ov_towns_at(t, lat_ud, lon_ud, &edge);
    if (!name || strcmp(name, s->current) == 0) return NULL;
    bool first = !s->current[0];
    if (!first && edge < OV_TOWN_MARGIN_M) return NULL;
    strncpy(s->current, name, sizeof s->current - 1);
    return first ? NULL : name;
}

int ov_towns_find(int have, bool stale, ov_towns_t *out, int n, bool (*want)(void *ctx, int i),
                  bool (*load)(void *ctx, int i, ov_towns_t *t), void *ctx,
                  int32_t lat_ud, int32_t lon_ud)
{
    bool again = have >= 0 && stale;
    if (again && load(ctx, have, out) && ov_towns_at(out, lat_ud, lon_ud, NULL)) return have;
    for (int i = 0; i < n; i++) {
        if (i == have || !want(ctx, i)) continue;
        if (load(ctx, i, out) && ov_towns_at(out, lat_ud, lon_ud, NULL)) return i;
    }
    return again && load(ctx, have, out) ? have : -1;
}
