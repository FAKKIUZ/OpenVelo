/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test tool: prints what the C reader and the GPX fallback return, for comparison with the Python side.
 *   ovdump route FILE      open + full verification
 *   ovdump gpx FILE        fallback index, every point and waypoint
 *   ovdump dist            "lat1 lon1 lat2 lon2" lines on stdin
 *   ovdump size            sizeof of the two state structures */
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ovgpx.h"
#include "ovroute.h"
#include "ovutil.h"

typedef struct { uint8_t *data; uint32_t size; } mem_t;

static int mem_read(void *ctx, uint32_t off, void *buf, uint32_t len)
{
    const mem_t *m = ctx;
    if (off > m->size || len > m->size - off) { fprintf(stderr, "read outside the file\n"); abort(); }
    memcpy(buf, m->data + off, len);
    return 0;
}

static uint8_t *loaded;   /* stays reachable on the error paths, so that LeakSanitizer reports real leaks only */

static mem_t load(const char *path)
{
    mem_t m = { 0 };
    FILE *f = fopen(path, "rb");
    if (!f || fseek(f, 0, SEEK_END)) { perror(path); exit(2); }
    long n = ftell(f);
    rewind(f);
    m.data = loaded = malloc((size_t)n + 1);
    m.size = (uint32_t)n;
    if (!m.data || fread(m.data, 1, (size_t)n, f) != (size_t)n) exit(2);
    fclose(f);
    return m;
}

static void hex(const char *s)
{
    putchar(' ');
    if (!*s) putchar('-');
    for (; *s; s++) printf("%02x", (unsigned char)*s);
}

#define CHECK(x) do { ovr_error_t e_ = (x); if (e_ != OVR_OK) { printf("error %d\n", e_); return 1; } } while (0)

static int dump_source(ov_route_source_t s)
{
    uint32_t n = s.point_count(s.ctx);
    for (uint32_t i = 0; i < n; i++) {
        ov_point_t p;
        bool brk;
        CHECK(s.point(s.ctx, i, &p));
        CHECK(s.is_break(s.ctx, i, &brk));
        printf("P %" PRId32 " %" PRId32 " %" PRIu32 " %" PRId32 " %d\n", p.lat, p.lon, p.distance_cm,
               p.elevation_cm, brk);
    }
    for (uint32_t k = 0; k < (n + OVR_BLOCK_POINTS - 1) / OVR_BLOCK_POINTS; k++) {
        ov_box_t b;
        uint32_t d;
        CHECK(s.block(s.ctx, k, &b, &d));
        printf("B %" PRId32 " %" PRId32 " %" PRId32 " %" PRId32 " %" PRIu32 "\n", b.min_lat, b.min_lon, b.max_lat,
               b.max_lon, d);
    }
    static ov_waypoint_t w;
    for (uint32_t i = 0; i < s.waypoint_count(s.ctx); i++) {
        CHECK(s.waypoint(s.ctx, i, &w));
        printf("W %" PRId32 " %" PRId32 " %" PRId32, w.lat, w.lon, w.elevation_cm);
        hex(w.name); hex(w.description); hex(w.type); hex(w.symbol);
        putchar('\n');
    }
    return 0;
}

static int dump_route(const char *path)
{
    static ovr_t r;
    static char a[OV_DESC_MAX + 1], b[OV_DESC_MAX + 1];
    mem_t m = load(path);
    CHECK(ovr_open(&r, mem_read, &m, m.size));
    CHECK(ovr_verify_full(&r));
    CHECK(ovr_string(&r, r.header.name_ref, false, a));
    printf("H %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32, r.header.point_count, r.header.total_distance_cm,
           r.header.total_ascent_cm, r.header.total_descent_cm);
    hex(a);
    printf(" %d %d\n", ovr_has_turns(&r) ? (int)ovr_turn_count(&r) : -1,
           ovr_has_climbs(&r) ? (int)ovr_climb_count(&r) : -1);
    if (dump_source(ovr_source(&r))) return 1;
    for (uint32_t i = 0; i < ovr_turn_count(&r); i++) {
        ovr_turn_t t;
        CHECK(ovr_turn(&r, i, &t));
        CHECK(ovr_string(&r, t.street_ref, false, a));
        CHECK(ovr_string(&r, t.text_ref, false, b));
        printf("T %" PRIu32 " %" PRIu32 " %d %d %d %d", t.point_index, t.distance_cm, t.type, t.roundabout_exit,
               t.source, t.confidence);
        hex(a); hex(b);
        putchar('\n');
    }
    for (uint32_t i = 0; i < ovr_climb_count(&r); i++) {
        ovr_climb_t c;
        CHECK(ovr_climb(&r, i, &c));
        CHECK(ovr_string(&r, c.name_ref, false, a));
        printf("C %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 " %d %d %d", c.start_index, c.end_index, c.ascent_cm,
               c.score, c.average_gradient, c.maximum_gradient, c.category);
        hex(a);
        putchar('\n');
    }
    free(loaded);
    return 0;
}

static int dump_gpx(const char *path)
{
    static ovg_t g;
    mem_t m = load(path);
    CHECK(ovg_open(&g, mem_read, &m, m.size));
    printf("H %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32, g.w.point_count, g.w.total_distance_cm,
           g.w.total_ascent_cm, g.w.total_descent_cm);
    hex(g.w.name);
    putchar('\n');
    int rc = dump_source(ovg_source(&g));
    free(loaded);
    return rc;
}

static int dist(void)
{
    long long a, b, c, d;
    while (scanf("%lld %lld %lld %lld", &a, &b, &c, &d) == 4) {
        uint32_t n = ov_gap_pieces((int32_t)a, (int32_t)b, (int32_t)c, (int32_t)d);
        printf("%" PRIu32 " %" PRIu32 " %" PRIu32, ov_cos_q30((int32_t)a),
               ov_piece_cm((int32_t)a, (int32_t)b, (int32_t)c, (int32_t)d), n);
        for (uint32_t i = 1; i < n; i++) {
            int32_t x, y;
            ov_gap_point((int32_t)a, (int32_t)b, (int32_t)c, (int32_t)d, n, i, &x, &y);
            printf(" %" PRId32 " %" PRId32, x, y);
        }
        putchar('\n');
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1], "route")) return dump_route(argv[2]);
    if (argc == 3 && !strcmp(argv[1], "gpx")) return dump_gpx(argv[2]);
    if (argc == 2 && !strcmp(argv[1], "dist")) return dist();
    if (argc == 2 && !strcmp(argv[1], "size")) {
        printf("ovr_t %zu\novg_t %zu\n", sizeof(ovr_t), sizeof(ovg_t));
        return 0;
    }
    return 2;
}
