/* SPDX-License-Identifier: GPL-3.0-or-later
 * See ovroute.h. Every bound is checked as `offset <= size && length <= size - offset`; a matching CRC is never
 * taken as proof of valid content. Fields are decoded byte by byte. */
#include <string.h>
#include "ovroute.h"
#include "ovutil.h"

enum { S_POINTS = 1, S_BLOCKS, S_TURNS, S_CLIMBS, S_STRINGS, S_BREAKS, S_WAYPOINTS, S_KNOWN };

static const uint16_t REC[S_KNOWN] = { 0, 16, 24, 24, 40, 1, 4, 32 };
static const uint32_t MAXC[S_KNOWN] = { 0, OVR_MAX_POINTS, OVR_MAX_BLOCKS, OVR_MAX_TURNS, OVR_MAX_CLIMBS,
                                        OVR_MAX_STRINGS, OVR_MAX_BREAKS, OV_MAX_WAYPOINTS };

static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t u32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static int32_t i32(const uint8_t *p)
{
    uint32_t v = u32(p);
    return v <= INT32_MAX ? (int32_t)v : -(int32_t)(UINT32_MAX - v) - 1;
}
static int16_t i16(const uint8_t *p)
{
    uint16_t v = u16(p);
    return (int16_t)(v <= INT16_MAX ? v : (int)v - 65536);
}

static ovr_error_t fail(ovr_t *r, ovr_error_t e)
{
    if (r->failed == OVR_OK) r->failed = e;
    return e;
}

#define TRY(x) do { ovr_error_t e_ = (x); if (e_ != OVR_OK) return e_; } while (0)

static ovr_error_t get(ovr_t *r, uint32_t off, void *buf, uint32_t len)
{
    if (off > r->size || len > r->size - off) return fail(r, OVR_ERR_CONTENT);
    if (len && r->read(r->ctx, off, buf, len) != 0) return fail(r, OVR_ERR_IO);
    return OVR_OK;
}

/* record i of a validated section */
static ovr_error_t record(ovr_t *r, int type, uint32_t i, void *buf)
{
    if (i >= r->section[type].count) return OVR_ERR_ARG;
    return get(r, r->section[type].offset + i * REC[type], buf, REC[type]);
}

static ovr_error_t crc_range(ovr_t *r, uint32_t off, uint32_t len, uint32_t *crc, bool *all_zero)
{
    while (len) {
        uint32_t n = len < sizeof r->scratch ? len : (uint32_t)sizeof r->scratch;
        TRY(get(r, off, r->scratch, n));
        if (crc) *crc = ov_crc32(*crc, r->scratch, n);
        if (all_zero)
            for (uint32_t i = 0; i < n; i++) if (r->scratch[i]) *all_zero = false;
        off += n;
        len -= n;
    }
    return OVR_OK;
}

static bool coord_ok(int32_t lat, int32_t lon)
{
    return lat >= -OV_LAT_MAX && lat <= OV_LAT_MAX && lon >= -OV_LON_MAX && lon <= OV_LON_MAX;
}
static bool ele_ok(int32_t e) { return e == OV_ELE_UNKNOWN || (e >= -50000 && e <= 900000); }

static ovr_error_t load_string(ovr_t *r, uint32_t ref, bool description, char *out)
{
    if (out) out[0] = 0;
    if (ref == OV_NO_STRING) return OVR_OK;
    const ovr_section_t *s = &r->section[S_STRINGS];
    uint32_t max = description ? OV_DESC_MAX : OV_TEXT_MAX;
    if (!s->present || s->length < 2 || ref > s->length - 2) return fail(r, OVR_ERR_CONTENT);
    uint8_t head[2];
    TRY(get(r, s->offset + ref, head, 2));
    uint32_t n = u16(head);
    if (n < 1 || n > max || n > s->length - ref - 2) return fail(r, OVR_ERR_CONTENT);
    TRY(get(r, s->offset + ref + 2, r->scratch, n));
    if (!ov_utf8_valid(r->scratch, n)) return fail(r, OVR_ERR_CONTENT);
    for (uint32_t i = 0; i < n; i++) {
        uint8_t c = r->scratch[i];
        if ((c < 32 && !(description && c == '\n')) || c == 127 ||
            (c == 0xC2 && i + 1 < n && r->scratch[i + 1] <= 0x9F))   /* U+0080..U+009F */
            return fail(r, OVR_ERR_CONTENT);
    }
    if (out) { memcpy(out, r->scratch, n); out[n] = 0; }
    return OVR_OK;
}

static ovr_error_t parse_header(ovr_t *r, const uint8_t *h, uint32_t *section_count)
{
    static const uint8_t magic[8] = { 'O', 'V', 'R', 'O', 'U', 'T', 'E', 0 };
    ovr_header_t *o = &r->header;
    if (memcmp(h, magic, 8) || u16(h + 8) != 1 || u16(h + 12) != 128) return OVR_ERR_FORMAT;
    *section_count = u16(h + 14);
    o->minor = u16(h + 10);
    o->point_count = u32(h + 20);
    if (*section_count < 3 || *section_count > OVR_MAX_SECTIONS || o->point_count < 2 ||
        o->point_count > OVR_MAX_POINTS) return OVR_ERR_LIMIT;
    if (u32(h + 16) != r->size) return OVR_ERR_CONTENT;
    o->total_distance_cm = u32(h + 24);
    o->min_lat = i32(h + 28); o->min_lon = i32(h + 32); o->max_lat = i32(h + 36); o->max_lon = i32(h + 40);
    o->flags = u32(h + 44);
    memcpy(o->source_sha256, h + 48, 32);
    for (int i = 0; i < 3; i++) o->generator[i] = u16(h + 80 + 2 * i);
    o->total_ascent_cm = u32(h + 88); o->total_descent_cm = u32(h + 92);
    o->simplify_h_cm = u32(h + 96); o->simplify_v_cm = u32(h + 100);
    o->smooth_window_cm = u32(h + 104); o->ascent_hysteresis_cm = u32(h + 108);
    o->name_ref = u32(h + 112);
    if (!coord_ok(o->min_lat, o->min_lon) || !coord_ok(o->max_lat, o->max_lon) || o->min_lat > o->max_lat ||
        o->min_lon > o->max_lon) return OVR_ERR_CONTENT;
    return OVR_OK;
}

static ovr_error_t read_table(ovr_t *r, const uint8_t *h, uint32_t count)
{
    uint8_t table[OVR_MAX_SECTIONS * 32];
    r->table_end = 128 + 32 * count;
    if (r->table_end > r->size) return OVR_ERR_CONTENT;
    TRY(get(r, 128, table, 32 * count));
    if (ov_crc32(ov_crc32(0, h, 124), table, 32 * count) != u32(h + 124)) return OVR_ERR_CRC;
    uint32_t end = r->table_end;
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *e = table + 32 * i;
        uint32_t type = u32(e), flags = u32(e + 4), off = u32(e + 8), len = u32(e + 12), n = u32(e + 16);
        uint32_t align = type == S_POINTS ? 4096 : 4;
        if (off > r->size || len > r->size - off) return OVR_ERR_CONTENT;
        if (off != (end + align - 1) / align * align) return OVR_ERR_CONTENT;   /* end <= 4 MiB */
        end = off + len;
        for (uint32_t j = 0; j < i; j++)
            if (u32(table + 32 * j) == type) return OVR_ERR_CONTENT;
        if (type == 0 || type >= S_KNOWN) {
            if (flags & 1) return OVR_ERR_FORMAT;
            continue;
        }
        if (u16(e + 20) != REC[type]) return OVR_ERR_CONTENT;
        if (n > MAXC[type]) return OVR_ERR_LIMIT;
        if ((uint64_t)n * REC[type] != len) return OVR_ERR_CONTENT;
        if ((type == S_POINTS || type == S_BLOCKS || type == S_WAYPOINTS) && !(flags & 1)) return OVR_ERR_CONTENT;
        r->section[type] = (ovr_section_t){ .offset = off, .length = len, .count = n, .crc = u32(e + 24),
                                            .present = true };
    }
    if (end != r->size) return OVR_ERR_CONTENT;
    if (!r->section[S_POINTS].present || !r->section[S_BLOCKS].present || !r->section[S_WAYPOINTS].present ||
        r->section[S_POINTS].count != r->header.point_count) return OVR_ERR_CONTENT;
    return OVR_OK;
}

static ovr_error_t check_blocks(ovr_t *r)
{
    const ovr_header_t *h = &r->header;
    const ovr_section_t *s = &r->section[S_BLOCKS];
    if (s->count != (h->point_count + OVR_BLOCK_POINTS - 1) / OVR_BLOCK_POINTS) return OVR_ERR_CONTENT;
    TRY(get(r, s->offset, r->blocks, s->length));
    uint32_t prev = 0;
    for (uint32_t k = 0; k < s->count; k++) {
        const uint8_t *b = r->blocks + 24 * k;
        int32_t lat0 = i32(b), lon0 = i32(b + 4), lat1 = i32(b + 8), lon1 = i32(b + 12);
        uint32_t d = u32(b + 16);
        if (lat0 > lat1 || lon0 > lon1 || lat0 < h->min_lat || lat1 > h->max_lat || lon0 < h->min_lon ||
            lon1 > h->max_lon || d < prev || d > h->total_distance_cm || (k == 0 && d != 0))
            return OVR_ERR_CONTENT;
        prev = d;
    }
    return OVR_OK;
}

static ovr_error_t check_records(ovr_t *r)
{
    const ovr_header_t *h = &r->header;
    uint8_t b[40];
    uint32_t prev = 0;
    for (uint32_t i = 0; i < r->section[S_BREAKS].count; i++) {
        TRY(record(r, S_BREAKS, i, b));
        uint32_t v = u32(b);
        if (v <= prev || v >= h->point_count) return OVR_ERR_CONTENT;
        prev = v;
    }
    prev = 0;
    for (uint32_t i = 0; i < r->section[S_TURNS].count; i++) {
        TRY(record(r, S_TURNS, i, b));
        uint32_t idx = u32(b);
        if (idx < prev || idx >= h->point_count || u32(b + 4) > h->total_distance_cm) return OVR_ERR_CONTENT;
        prev = idx;
        TRY(load_string(r, u32(b + 12), false, NULL));
        TRY(load_string(r, u32(b + 16), false, NULL));
    }
    prev = 0;
    for (uint32_t i = 0; i < r->section[S_CLIMBS].count; i++) {
        TRY(record(r, S_CLIMBS, i, b));
        uint32_t s = u32(b), e = u32(b + 4), ds = u32(b + 8), de = u32(b + 12);
        if (s < prev || e <= s || e >= h->point_count || ds > de || de > h->total_distance_cm) return OVR_ERR_CONTENT;
        prev = e;
        TRY(load_string(r, u32(b + 24), false, NULL));
    }
    for (uint32_t i = 0; i < r->section[S_WAYPOINTS].count; i++) {
        TRY(record(r, S_WAYPOINTS, i, b));
        if (!coord_ok(i32(b), i32(b + 4)) || !ele_ok(i32(b + 8))) return OVR_ERR_CONTENT;
        TRY(load_string(r, u32(b + 12), false, NULL));
        TRY(load_string(r, u32(b + 16), true, NULL));
        TRY(load_string(r, u32(b + 20), false, NULL));
        TRY(load_string(r, u32(b + 24), false, NULL));
    }
    return load_string(r, h->name_ref, false, NULL);
}

static ovr_error_t open_checks(ovr_t *r)
{
    uint8_t h[128];
    uint32_t count = 0;
    if (r->size < 128) return OVR_ERR_FORMAT;
    if (r->size > OVR_MAX_FILE) return OVR_ERR_LIMIT;
    TRY(get(r, 0, h, 128));
    TRY(parse_header(r, h, &count));
    TRY(read_table(r, h, count));
    for (int t = S_BLOCKS; t < S_KNOWN; t++) {
        if (!r->section[t].present) continue;
        uint32_t crc = 0;
        TRY(crc_range(r, r->section[t].offset, r->section[t].length, &crc, NULL));
        if (crc != r->section[t].crc) return OVR_ERR_CRC;
    }
    TRY(check_blocks(r));
    return check_records(r);
}

ovr_error_t ovr_open(ovr_t *r, ovr_read_fn read, void *ctx, uint32_t size)
{
    if (!r || !read) return OVR_ERR_ARG;
    memset(r, 0, sizeof *r);
    r->read = read;
    r->ctx = ctx;
    r->size = size;
    for (int i = 0; i < OVR_CACHE_BLOCKS; i++) r->cached[i] = OV_BLOCK_UNUSED;
    ovr_error_t e = open_checks(r);
    if (e != OVR_OK) r->failed = e;
    return e;
}

/* first index in BREAKS whose value is >= v */
static ovr_error_t break_lower_bound(ovr_t *r, uint32_t v, uint32_t *pos)
{
    uint32_t lo = 0, hi = r->section[S_BREAKS].count;
    uint8_t b[4];
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        TRY(record(r, S_BREAKS, mid, b));
        if (u32(b) < v) lo = mid + 1;
        else hi = mid;
    }
    *pos = lo;
    return OVR_OK;
}

ovr_error_t ovr_is_break(ovr_t *r, uint32_t index, bool *out)
{
    if (r->failed) return r->failed;
    if (index >= r->header.point_count) return OVR_ERR_ARG;
    uint32_t pos;
    uint8_t b[4];
    TRY(break_lower_bound(r, index, &pos));
    *out = false;
    if (pos < r->section[S_BREAKS].count) {
        TRY(record(r, S_BREAKS, pos, b));
        *out = u32(b) == index;
    }
    return OVR_OK;
}

static bool in_box(const uint8_t *b, int32_t lat, int32_t lon)
{
    return lat >= i32(b) && lon >= i32(b + 4) && lat <= i32(b + 8) && lon <= i32(b + 12);
}

/* all checks of section 6.1 "at each block load" */
static ovr_error_t check_block(ovr_t *r, uint32_t k, const uint8_t *data, uint32_t n)
{
    const ovr_header_t *h = &r->header;
    const uint8_t *b = r->blocks + 24 * k;
    uint32_t first = k * OVR_BLOCK_POINTS, pos, next_break = UINT32_MAX, prev = u32(b + 16);
    uint8_t v[16];
    if (ov_crc32(0, data, n * 16) != u32(b + 20)) return fail(r, OVR_ERR_CRC);
    TRY(break_lower_bound(r, first, &pos));
    if (pos < r->section[S_BREAKS].count) {
        TRY(record(r, S_BREAKS, pos, v));
        next_break = u32(v);
    }
    bool has_next = first + n < h->point_count;
    for (uint32_t i = 0; i < n + (has_next ? 1u : 0u); i++) {
        const uint8_t *p = data + 16 * i;
        if (i == n) {   /* the first point of the next block closes the joining segment */
            TRY(get(r, r->section[S_POINTS].offset + 16 * (first + n), v, 16));
            p = v;
        }
        bool brk = first + i == next_break;
        if (brk && ++pos < r->section[S_BREAKS].count) {
            uint8_t w[4];
            TRY(record(r, S_BREAKS, pos, w));
            next_break = u32(w);
        }
        int32_t lat = i32(p), lon = i32(p + 4);
        uint32_t d = u32(p + 8);
        if (!coord_ok(lat, lon) || !ele_ok(i32(p + 12)) || d > h->total_distance_cm) return fail(r, OVR_ERR_CONTENT);
        if ((i < n || !brk) && !in_box(b, lat, lon)) return fail(r, OVR_ERR_CONTENT);
        if (i == 0 ? d != prev : (d < prev || (brk && d != prev))) return fail(r, OVR_ERR_CONTENT);
        if (i == n && d != u32(r->blocks + 24 * (k + 1) + 16)) return fail(r, OVR_ERR_CONTENT);
        prev = d;
    }
    if (!has_next && prev != h->total_distance_cm) return fail(r, OVR_ERR_CONTENT);
    return OVR_OK;
}

static ovr_error_t load_block(ovr_t *r, uint32_t k, const uint8_t **out)
{
    int slot = 0;
    for (int i = 0; i < OVR_CACHE_BLOCKS; i++) {
        if (r->cached[i] == (int32_t)k) {
            r->used[i] = ++r->tick;
            *out = r->cache[i];
            return OVR_OK;
        }
        if (r->used[i] < r->used[slot]) slot = i;
    }
    uint32_t first = k * OVR_BLOCK_POINTS, n = r->header.point_count - first;
    if (n > OVR_BLOCK_POINTS) n = OVR_BLOCK_POINTS;
    r->cached[slot] = OV_BLOCK_UNUSED;
    TRY(get(r, r->section[S_POINTS].offset + first * 16, r->cache[slot], n * 16));
    TRY(check_block(r, k, r->cache[slot], n));
    r->cached[slot] = (int32_t)k;
    r->used[slot] = ++r->tick;
    *out = r->cache[slot];
    return OVR_OK;
}

ovr_error_t ovr_point(ovr_t *r, uint32_t index, ov_point_t *out)
{
    if (r->failed) return r->failed;
    if (index >= r->header.point_count) return OVR_ERR_ARG;
    const uint8_t *data;
    TRY(load_block(r, index / OVR_BLOCK_POINTS, &data));
    const uint8_t *p = data + 16 * (index % OVR_BLOCK_POINTS);
    *out = (ov_point_t){ i32(p), i32(p + 4), u32(p + 8), i32(p + 12) };
    return OVR_OK;
}

uint32_t ovr_block_count(const ovr_t *r) { return r->failed ? 0 : r->section[S_BLOCKS].count; }

ovr_error_t ovr_block(const ovr_t *r, uint32_t k, ov_box_t *box, uint32_t *start_distance_cm)
{
    if (r->failed) return r->failed;
    if (k >= r->section[S_BLOCKS].count) return OVR_ERR_ARG;
    const uint8_t *b = r->blocks + 24 * k;
    *box = (ov_box_t){ i32(b), i32(b + 4), i32(b + 8), i32(b + 12) };
    if (start_distance_cm) *start_distance_cm = u32(b + 16);
    return OVR_OK;
}

static uint32_t count_of(const ovr_t *r, int t) { return r->failed ? 0 : r->section[t].count; }
bool ovr_has_turns(const ovr_t *r) { return !r->failed && r->section[S_TURNS].present; }
bool ovr_has_climbs(const ovr_t *r) { return !r->failed && r->section[S_CLIMBS].present; }
uint32_t ovr_turn_count(const ovr_t *r) { return count_of(r, S_TURNS); }
uint32_t ovr_climb_count(const ovr_t *r) { return count_of(r, S_CLIMBS); }
uint32_t ovr_waypoint_count(const ovr_t *r) { return count_of(r, S_WAYPOINTS); }
uint32_t ovr_break_count(const ovr_t *r) { return count_of(r, S_BREAKS); }

/* first use of a turn or climb: its distance equals the distance of the referenced point */
static ovr_error_t match_distance(ovr_t *r, uint32_t index, uint32_t distance)
{
    ov_point_t p;
    TRY(ovr_point(r, index, &p));
    return p.distance_cm == distance ? OVR_OK : fail(r, OVR_ERR_CONTENT);
}

ovr_error_t ovr_turn(ovr_t *r, uint32_t i, ovr_turn_t *out)
{
    uint8_t b[24];
    if (r->failed) return r->failed;
    TRY(record(r, S_TURNS, i, b));
    *out = (ovr_turn_t){ .point_index = u32(b), .distance_cm = u32(b + 4), .type = b[8],
                         .roundabout_exit = b[9] <= 15 ? b[9] : 0, .source = b[10],
                         .confidence = b[11] <= 100 ? b[11] : 255, .street_ref = u32(b + 12),
                         .text_ref = u32(b + 16) };
    if (out->point_index >= r->header.point_count) return fail(r, OVR_ERR_CONTENT);
    return match_distance(r, out->point_index, out->distance_cm);
}

ovr_error_t ovr_climb(ovr_t *r, uint32_t i, ovr_climb_t *out)
{
    uint8_t b[40];
    if (r->failed) return r->failed;
    TRY(record(r, S_CLIMBS, i, b));
    *out = (ovr_climb_t){ .start_index = u32(b), .end_index = u32(b + 4), .start_distance_cm = u32(b + 8),
                          .end_distance_cm = u32(b + 12), .ascent_cm = u32(b + 16), .score = u32(b + 20),
                          .name_ref = u32(b + 24), .average_gradient = i16(b + 28),
                          .maximum_gradient = i16(b + 30), .category = b[32] };
    if (out->start_index >= r->header.point_count || out->end_index >= r->header.point_count)
        return fail(r, OVR_ERR_CONTENT);
    TRY(match_distance(r, out->start_index, out->start_distance_cm));
    return match_distance(r, out->end_index, out->end_distance_cm);
}

ovr_error_t ovr_string(ovr_t *r, uint32_t ref, bool description, char *out)
{
    if (r->failed) return r->failed;
    return load_string(r, ref, description, out);
}

ovr_error_t ovr_waypoint(ovr_t *r, uint32_t i, ov_waypoint_t *out)
{
    uint8_t b[32];
    if (r->failed) return r->failed;
    TRY(record(r, S_WAYPOINTS, i, b));
    out->lat = i32(b);
    out->lon = i32(b + 4);
    out->elevation_cm = i32(b + 8);
    if (!coord_ok(out->lat, out->lon) || !ele_ok(out->elevation_cm)) return fail(r, OVR_ERR_CONTENT);
    TRY(load_string(r, u32(b + 12), false, out->name));
    TRY(load_string(r, u32(b + 16), true, out->description));
    TRY(load_string(r, u32(b + 20), false, out->type));
    return load_string(r, u32(b + 24), false, out->symbol);
}

ovr_error_t ovr_verify_full(ovr_t *r)
{
    if (r->failed) return r->failed;
    uint32_t crc = 0, end = r->table_end;
    bool zero = true;
    TRY(crc_range(r, r->section[S_POINTS].offset, r->section[S_POINTS].length, &crc, NULL));
    if (crc != r->section[S_POINTS].crc) return fail(r, OVR_ERR_CRC);
    /* padding: the gaps between consecutive table entries */
    uint32_t count = (r->table_end - 128) / 32;
    for (uint32_t i = 0; i < count; i++) {
        uint8_t e[32];
        TRY(get(r, 128 + 32 * i, e, 32));
        uint32_t off = u32(e + 8), len = u32(e + 12);
        if (off < end || off > r->size || len > r->size - off) return fail(r, OVR_ERR_CONTENT);
        TRY(crc_range(r, end, off - end, NULL, &zero));
        end = off + len;
    }
    if (!zero) return fail(r, OVR_ERR_CONTENT);
    for (uint32_t i = 0; i < r->header.point_count; i += OVR_BLOCK_POINTS) {
        ov_point_t p;
        TRY(ovr_point(r, i, &p));
    }
    for (uint32_t i = 0; i < ovr_turn_count(r); i++) {
        ovr_turn_t t;
        TRY(ovr_turn(r, i, &t));
    }
    for (uint32_t i = 0; i < ovr_climb_count(r); i++) {
        ovr_climb_t c;
        TRY(ovr_climb(r, i, &c));
    }
    return r->failed;
}

static uint32_t src_count(void *c) { ovr_t *r = c; return r->failed ? 0 : r->header.point_count; }
static ovr_error_t src_point(void *c, uint32_t i, ov_point_t *o) { return ovr_point(c, i, o); }
static ovr_error_t src_break(void *c, uint32_t i, bool *o) { return ovr_is_break(c, i, o); }
static ovr_error_t src_block(void *c, uint32_t k, ov_box_t *b, uint32_t *d) { return ovr_block(c, k, b, d); }
static uint32_t src_wcount(void *c) { return ovr_waypoint_count(c); }
static ovr_error_t src_waypoint(void *c, uint32_t i, ov_waypoint_t *o) { return ovr_waypoint(c, i, o); }

ov_route_source_t ovr_source(ovr_t *r)
{
    return (ov_route_source_t){ r, src_count, src_point, src_break, src_block, src_wcount, src_waypoint };
}
