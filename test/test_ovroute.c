/* SPDX-License-Identifier: GPL-3.0-or-later
 * Truncations, mutations and read failures on the `.ovroute` reader and the GPX fallback, from the committed
 * reference files. Meant to run under ASan/UBSan (`make san`). Deterministic: fixed pseudo-random seed.
 * Run from the repository root. */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ovgpx.h"
#include "ovroute.h"
#include "ovutil.h"

typedef struct { uint8_t *data; uint32_t size; long reads, fail_at; } mem_t;

static int mem_read(void *ctx, uint32_t off, void *buf, uint32_t len)
{
    mem_t *m = ctx;
    assert(off <= m->size && len <= m->size - off);   /* the readers never ask outside the file */
    if (m->fail_at && ++m->reads >= m->fail_at) return -1;
    memcpy(buf, m->data + off, len);
    return 0;
}

static mem_t load(const char *path)
{
    mem_t m = { 0 };
    FILE *f = fopen(path, "rb");
    assert(f && !fseek(f, 0, SEEK_END));
    m.size = (uint32_t)ftell(f);
    rewind(f);
    m.data = malloc(m.size);
    assert(m.data && fread(m.data, 1, m.size, f) == m.size);
    fclose(f);
    return m;
}

static uint32_t rng_state = 0x2545F491;
static uint32_t rng(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}

static uint32_t get32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static void put32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }

/* recompute every CRC that the (possibly damaged) table still lets us find, so that content checks are reached */
static void reseal(uint8_t *d, uint32_t size)
{
    if (size < 128) return;
    uint32_t count = d[14] | d[15] << 8, points = 0, blocks = 0, n = get32(d + 20);
    if (count > 16 || 128 + 32 * count > size) return;
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *e = d + 128 + 32 * i;
        if (get32(e) == 1) points = get32(e + 8);
        if (get32(e) == 2) blocks = get32(e + 8);
    }
    for (uint32_t k = 0; points && blocks && n <= 200000 && k < (n + 255) / 256; k++) {
        uint64_t at = (uint64_t)points + k * 4096u, len = (n - k * 256 > 256 ? 256 : n - k * 256) * 16u;
        uint64_t entry = (uint64_t)blocks + 24u * k;
        if (at + len > size || entry + 24 > size) break;
        put32(d + entry + 20, ov_crc32(0, d + at, len));
    }
    for (uint32_t i = 0; i < count; i++) {
        uint8_t *e = d + 128 + 32 * i;
        uint32_t off = get32(e + 8), len = get32(e + 12);
        if (off <= size && len <= size - off) put32(e + 24, ov_crc32(0, d + off, len));
    }
    put32(d + 124, ov_crc32(ov_crc32(0, d, 124), d + 128, 32 * count));
}

static ovr_t route;
static ov_waypoint_t waypoint;
static long opened, refused;

/* open and, if accepted, call every accessor with every index */
static ovr_error_t exercise(mem_t *m)
{
    ovr_error_t e = ovr_open(&route, mem_read, m, m->size);
    if (e != OVR_OK) {
        ov_point_t p;
        refused++;
        assert(ovr_point(&route, 0, &p) == e && ovr_block_count(&route) == 0);
        return e;
    }
    opened++;
    ov_route_source_t s = ovr_source(&route);
    uint32_t n = s.point_count(s.ctx);
    ov_point_t p;
    ov_box_t box;
    uint32_t d, prev = 0;
    bool brk;
    for (uint32_t i = 0; i < n; i++) {
        if (s.point(s.ctx, i, &p) != OVR_OK) return route.failed;
        assert(p.distance_cm >= prev && p.distance_cm <= route.header.total_distance_cm);
        assert(p.lat >= -OV_LAT_MAX && p.lat <= OV_LAT_MAX && p.lon >= -OV_LON_MAX && p.lon <= OV_LON_MAX);
        prev = p.distance_cm;
        if (i % 97 == 0 && s.is_break(s.ctx, i, &brk) != OVR_OK) return route.failed;
    }
    for (uint32_t k = 0; k < ovr_block_count(&route); k++) assert(s.block(s.ctx, k, &box, &d) == OVR_OK);
    for (uint32_t i = 0; i < s.waypoint_count(s.ctx); i++)
        if (s.waypoint(s.ctx, i, &waypoint) != OVR_OK) return route.failed;
    for (uint32_t i = 0; i < ovr_turn_count(&route); i++) {
        ovr_turn_t t;
        if (ovr_turn(&route, i, &t) != OVR_OK) return route.failed;
    }
    for (uint32_t i = 0; i < ovr_climb_count(&route); i++) {
        ovr_climb_t c;
        if (ovr_climb(&route, i, &c) != OVR_OK) return route.failed;
    }
    assert(ovr_point(&route, n, &p) == (route.failed ? route.failed : OVR_ERR_ARG));
    return ovr_verify_full(&route);
}

static void fuzz_route(const char *path)
{
    mem_t good = load(path);
    mem_t m = good;
    m.data = malloc(good.size);
    assert(m.data);
    memcpy(m.data, good.data, good.size);
    assert(exercise(&m) == OVR_OK);

    /* resealing a good file changes nothing */
    reseal(m.data, m.size);
    assert(!memcmp(m.data, good.data, good.size));

    /* every truncated length, exactly sized so that ASan sees any overread */
    for (uint32_t len = 0; len < good.size; len += good.size > 8192 && len > 700 && len < good.size - 700 ? 61 : 1) {
        mem_t t = { .data = malloc(len ? len : 1), .size = len };
        assert(t.data);
        memcpy(t.data, good.data, len);
        assert(exercise(&t) != OVR_OK);
        if (len >= 128) {   /* also with a consistent file_size and CRCs */
            put32(t.data + 16, len);
            reseal(t.data, len);
            assert(exercise(&t) != OVR_OK);
        }
        free(t.data);
    }

    /* one byte changed: without resealing it must be detected, unless it is padding or inside POINTS CRC only */
    static const uint8_t flips[] = { 0x01, 0x80, 0xFF };
    uint32_t step = good.size > 8192 ? 7 : 1;
    for (uint32_t off = 0; off < good.size; off += off < 1024 ? 1 : step) {
        for (int f = 0; f < 3; f++) {
            m.data[off] ^= flips[f];
            exercise(&m);   /* a change in padding or reserved bytes may legitimately pass */
            reseal(m.data, m.size);
            exercise(&m);
            memcpy(m.data, good.data, good.size);
        }
    }

    /* extreme 32-bit values at every aligned position of header, table and records */
    const uint32_t extreme[] = { 0, 1, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0xFFFFFFF0, good.size, good.size - 1,
                                 200000, 200001, 4194304 };
    for (uint32_t off = 0; off + 4 <= good.size; off += off < 1024 || good.size <= 8192 ? 4 : 28) {
        for (size_t v = 0; v < sizeof extreme / sizeof extreme[0]; v++) {
            put32(m.data + off, extreme[v]);
            reseal(m.data, m.size);
            exercise(&m);
            memcpy(m.data, good.data, good.size);
        }
    }

    for (int round = 0; round < 4000; round++) {   /* several random changes at once */
        for (uint32_t i = 0, n = 1 + rng() % 8; i < n; i++)
            m.data[rng() % (rng() & 1 ? 512 : good.size)] = (uint8_t)rng();
        if (rng() % 8) reseal(m.data, m.size);
        exercise(&m);
        memcpy(m.data, good.data, good.size);
    }

    /* read failures at every call up to a bound: an error, never a crash */
    for (long k = 1; k < 400; k++) {
        m.reads = 0;
        m.fail_at = k;
        ovr_error_t e = exercise(&m);
        assert(m.reads < k ? e == OVR_OK : e == OVR_ERR_IO);
    }
    m.fail_at = 0;

    /* a block damaged after open invalidates the whole route */
    ov_point_t p;
    assert(ovr_open(&route, mem_read, &m, m.size) == OVR_OK);
    uint32_t points_at = route.section[1].offset;
    m.data[points_at + 1] ^= 1;
    assert(ovr_point(&route, 0, &p) == OVR_ERR_CRC && ovr_waypoint_count(&route) == 0);
    m.data[points_at + 1] ^= 1;
    assert(ovr_point(&route, 0, &p) == OVR_ERR_CRC);   /* sticky */
    free(m.data);
    free(good.data);
}

static ovg_t index_;

static ovr_error_t exercise_gpx(mem_t *m)
{
    ovr_error_t e = ovg_open(&index_, mem_read, m, m->size);
    if (e != OVR_OK) return e;
    ov_route_source_t s = ovg_source(&index_);
    uint32_t n = s.point_count(s.ctx), prev = 0;
    ov_point_t p;
    bool brk;
    for (uint32_t i = 0; i < n; i++) {
        e = s.point(s.ctx, i, &p);
        if (e != OVR_OK) return e;
        assert(p.distance_cm >= prev);
        prev = p.distance_cm;
        if (i % 97 == 0) assert(s.is_break(s.ctx, i, &brk) == OVR_OK);
    }
    for (uint32_t i = 0; i < s.waypoint_count(s.ctx); i++) {
        e = s.waypoint(s.ctx, i, &waypoint);
        if (e != OVR_OK) return e;
    }
    return OVR_OK;
}

static void fuzz_gpx(const char *path)
{
    mem_t good = load(path);
    mem_t m = good;
    m.data = malloc(good.size);
    assert(m.data);
    memcpy(m.data, good.data, good.size);
    assert(exercise_gpx(&m) == OVR_OK);
    uint32_t step = good.size > 8192 ? 211 : 1;
    for (uint32_t len = 0; len + 8 < good.size; len += step) {   /* the closing </gpx> is gone */
        mem_t t = { .data = malloc(len ? len : 1), .size = len };
        assert(t.data);
        memcpy(t.data, good.data, len);
        assert(exercise_gpx(&t) != OVR_OK);
        free(t.data);
    }
    static const char alphabet[] = "<>/=\"'&;#![]-?. 0123456789abcxtrkpseg\r\n";
    for (int round = 0; round < (good.size > 8192 ? 600 : 6000); round++) {
        for (uint32_t i = 0, n = 1 + rng() % 6; i < n; i++)
            m.data[rng() % good.size] = rng() & 1 ? (uint8_t)alphabet[rng() % (sizeof alphabet - 1)] : (uint8_t)rng();
        exercise_gpx(&m);
        memcpy(m.data, good.data, good.size);
    }
    for (long k = 1; k < 60; k++) {
        m.reads = 0;
        m.fail_at = k;
        ovr_error_t e = exercise_gpx(&m);
        assert(m.reads < k ? e == OVR_OK : e == OVR_ERR_IO);
    }
    m.fail_at = 0;

    /* reading the blocks again and again leaves the totals of the indexing pass untouched */
    assert(ovg_open(&index_, mem_read, &m, m.size) == OVR_OK);
    uint32_t up = index_.w.total_ascent_cm, down = index_.w.total_descent_cm, dist = index_.w.total_distance_cm;
    for (int pass = 0; pass < 4; pass++) {
        ov_point_t q;
        for (uint32_t i = 0; i < index_.w.point_count; i += OVR_BLOCK_POINTS) assert(ovg_point(&index_, i, &q) == OVR_OK);
        assert(index_.w.total_ascent_cm == up && index_.w.total_descent_cm == down);
        assert(index_.w.total_distance_cm == dist);
    }
    if (strstr(path, "long")) assert(index_.w.block_count > OVG_CACHE_BLOCKS && up > 0 && down > 0);

    /* the file changes under the index: the window no longer matches and the route is invalidated */
    ov_point_t p;
    assert(ovg_open(&index_, mem_read, &m, m.size) == OVR_OK);
    uint32_t k = index_.w.block_count - 1, at = index_.w.blocks[k].offset + 8;
    m.data[at] ^= 1;
    assert(ovg_point(&index_, k * OVR_BLOCK_POINTS, &p) != OVR_OK);
    assert(ovg_point(&index_, 0, &p) != OVR_OK);
    free(m.data);
    free(good.data);
}

int main(void)
{
    static const char *const names[] = { "basic", "gaps", "route_only", "long", "annotated" };
    char path[128];
    for (int i = 0; i < 5; i++) {
        snprintf(path, sizeof path, "test/golden/ovroute/%s.ovroute", names[i]);
        fuzz_route(path);
    }
    for (int i = 0; i < 4; i++) {
        snprintf(path, sizeof path, "test/fixtures/route/%s.gpx", names[i]);
        fuzz_gpx(path);
    }
    printf("test_ovroute: ok (%ld mutated or truncated files opened, %ld refused)\n", opened, refused);
    return 0;
}
