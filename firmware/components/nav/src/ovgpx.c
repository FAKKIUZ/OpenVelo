/* SPDX-License-Identifier: GPL-3.0-or-later
 * See ovgpx.h. A small strict XML reader (no DTD, no entities beyond the predefined and numeric ones, bounded
 * depth and values) and the block index over the GPX bytes.
 * Three CRCs run over the consumed bytes: of the point element being read, since the last kept point, and since
 * the start of the current block; a block's CRC covers exactly the bytes a reload of it consumes. */
#include <string.h>
#include "ovgpx.h"
#include "ovutil.h"

enum { MODE_INDEX, MODE_BLOCK, MODE_WAYPOINT };

/* element ids; 0 = anything else */
enum { E_OTHER, E_GPX, E_TRK, E_TRKSEG, E_TRKPT, E_RTE, E_RTEPT, E_WPT, E_ELE, E_NAME, E_DESC, E_CMT, E_TYPE, E_SYM };
static const char *const NAMES[] = { "", "gpx", "trk", "trkseg", "trkpt", "rte", "rtept", "wpt", "ele", "name",
                                     "desc", "cmt", "type", "sym" };

#define TRY(x) do { ovr_error_t e_ = (x); if (e_ != OVR_OK) return e_; } while (0)
#define BAD OVR_ERR_CONTENT
#define EOF_ (-1)

/* --------------------------------------------------------------------------------------------------- bytes */
static ovr_error_t peek(ovg_t *g, int *c)
{
    ovg_working_t *w = &g->w;
    if (w->pos >= w->size) { *c = EOF_; return OVR_OK; }
    if (w->pos < w->buf_start || w->pos >= w->buf_start + w->buf_len) {
        uint32_t n = w->size - w->pos;
        if (n > OVG_READ_BUFFER) n = OVG_READ_BUFFER;
        w->buf_len = 0;
        if (w->read(w->ctx, w->pos, w->buffer, n) != 0) return OVR_ERR_IO;
        w->buf_start = w->pos;
        w->buf_len = n;
    }
    *c = w->buffer[w->pos - w->buf_start];
    return OVR_OK;
}

static ovr_error_t next(ovg_t *g, int *c)
{
    TRY(peek(g, c));
    if (*c == EOF_) return OVR_OK;
    ovg_working_t *w = &g->w;
    uint8_t b = (uint8_t)*c;
    if (w->in_element) w->crc_element = ov_crc32(w->crc_element, &b, 1);
    if (w->anchor_live) w->crc_anchor = ov_crc32(w->crc_anchor, &b, 1);
    if (w->block_live) w->crc_block = ov_crc32(w->crc_block, &b, 1);
    w->pos++;
    if (b < 32 && b != '\t' && b != '\n' && b != '\r') return BAD;
    if (w->u8_need) {
        if ((b & 0xC0) != 0x80) return BAD;
        w->u8_cp = (w->u8_cp << 6) | (b & 0x3F);
        if (--w->u8_need == 0 && (w->u8_cp < w->u8_min || w->u8_cp > 0x10FFFF || (w->u8_cp & ~1u) == 0xFFFE ||
                                  (w->u8_cp >= 0xD800 && w->u8_cp <= 0xDFFF))) return BAD;
    } else if (b >= 0x80) {
        if ((b & 0xE0) == 0xC0) { w->u8_need = 1; w->u8_cp = b & 0x1F; w->u8_min = 0x80; }
        else if ((b & 0xF0) == 0xE0) { w->u8_need = 2; w->u8_cp = b & 0x0F; w->u8_min = 0x800; }
        else if ((b & 0xF8) == 0xF0) { w->u8_need = 3; w->u8_cp = b & 0x07; w->u8_min = 0x10000; }
        else return BAD;
    }
    return OVR_OK;
}

static ovr_error_t must(ovg_t *g, int *c)
{
    TRY(next(g, c));
    return *c == EOF_ ? BAD : OVR_OK;
}

static ovr_error_t expect(ovg_t *g, const char *s)
{
    for (; *s; s++) {
        int c;
        TRY(must(g, &c));
        if (c != (unsigned char)*s) return BAD;
    }
    return OVR_OK;
}

/* consume up to and including `end` (2 or 3 bytes) */
static ovr_error_t skip_until(ovg_t *g, const char *end)
{
    int n = (int)strlen(end), last[3] = { 0, 0, 0 };
    for (;;) {
        int c;
        TRY(must(g, &c));
        last[0] = last[1]; last[1] = last[2]; last[2] = c;
        bool match = true;
        for (int i = 0; i < n; i++) if (last[3 - n + i] != (unsigned char)end[i]) match = false;
        if (match) return OVR_OK;
    }
}

static bool is_space(int c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

/* XML 1.0 (5th edition) NameStartChar and NameChar */
static bool name_char(uint32_t c, bool first)
{
    static const uint32_t start[][2] = {
        { ':', ':' }, { 'A', 'Z' }, { '_', '_' }, { 'a', 'z' }, { 0xC0, 0xD6 }, { 0xD8, 0xF6 }, { 0xF8, 0x2FF },
        { 0x370, 0x37D }, { 0x37F, 0x1FFF }, { 0x200C, 0x200D }, { 0x2070, 0x218F }, { 0x2C00, 0x2FEF },
        { 0x3001, 0xD7FF }, { 0xF900, 0xFDCF }, { 0xFDF0, 0xFFFD }, { 0x10000, 0xEFFFF } };
    for (size_t i = 0; i < sizeof start / sizeof start[0]; i++)
        if (c >= start[i][0] && c <= start[i][1]) return true;
    if (first) return false;
    return c == '-' || c == '.' || (c >= '0' && c <= '9') || c == 0xB7 || (c >= 0x300 && c <= 0x36F) ||
           (c >= 0x203F && c <= 0x2040);
}

/* may this byte continue or start a name; non-ASCII characters are checked once decoded */
static bool is_name_byte(int c) { return c >= 0x80 || (c >= 0 && name_char((uint32_t)c, false)); }

static ovr_error_t skip_space(ovg_t *g)
{
    for (;;) {
        int c;
        TRY(peek(g, &c));
        if (!is_space(c)) return OVR_OK;
        TRY(next(g, &c));
    }
}

typedef struct { uint32_t hash, length; char local[16]; uint32_t local_len; } name_t;

static ovr_error_t read_name(ovg_t *g, name_t *n)
{
    int c;
    memset(n, 0, sizeof *n);
    n->hash = 2166136261u;
    TRY(peek(g, &c));
    while (is_name_byte(c)) {
        bool first = n->length == 0;
        uint32_t cp = (uint32_t)c;
        for (;;) {   /* one whole character */
            TRY(must(g, &c));
            n->hash = (n->hash ^ (uint32_t)c) * 16777619u;
            n->length++;
            if (c == ':') n->local_len = 0;
            else {
                if (n->local_len < sizeof n->local - 1) n->local[n->local_len] = (char)c;
                n->local_len++;
            }
            if (!g->w.u8_need) break;
        }
        if (cp >= 0x80) cp = g->w.u8_cp;
        if (!name_char(cp, first)) return BAD;
        TRY(peek(g, &c));
    }
    if (!n->length) return BAD;
    n->local[n->local_len < sizeof n->local - 1 ? n->local_len : sizeof n->local - 1] = 0;
    return OVR_OK;
}

static uint8_t element_id(const name_t *n)
{
    for (int i = E_GPX; i <= E_SYM; i++)
        if (n->local_len == strlen(NAMES[i]) && !strcmp(n->local, NAMES[i])) return (uint8_t)i;
    return E_OTHER;
}

/* ------------------------------------------------------------------------------------------ text and values */
static int utf8_put(uint32_t cp, uint8_t *o)
{
    if (cp < 0x80) { o[0] = (uint8_t)cp; return 1; }
    if (cp < 0x800) { o[0] = (uint8_t)(0xC0 | cp >> 6); o[1] = (uint8_t)(0x80 | (cp & 63)); return 2; }
    if (cp < 0x10000) {
        o[0] = (uint8_t)(0xE0 | cp >> 12); o[1] = (uint8_t)(0x80 | (cp >> 6 & 63)); o[2] = (uint8_t)(0x80 | (cp & 63));
        return 3;
    }
    o[0] = (uint8_t)(0xF0 | cp >> 18); o[1] = (uint8_t)(0x80 | (cp >> 12 & 63));
    o[2] = (uint8_t)(0x80 | (cp >> 6 & 63)); o[3] = (uint8_t)(0x80 | (cp & 63));
    return 4;
}

/* after '&' */
static ovr_error_t reference(ovg_t *g, uint8_t out[4], int *len)
{
    int c;
    uint32_t cp = 0;
    TRY(must(g, &c));
    if (c == '#') {
        uint32_t base = 10, digits = 0;
        TRY(must(g, &c));
        if (c == 'x') { base = 16; TRY(must(g, &c)); }
        for (; c != ';'; digits++) {
            uint32_t d = c >= '0' && c <= '9' ? (uint32_t)(c - '0') : c >= 'a' && c <= 'f' ? (uint32_t)(c - 'a' + 10)
                       : c >= 'A' && c <= 'F' ? (uint32_t)(c - 'A' + 10) : 99u;
            if (d >= base || digits >= OVG_MAX_VALUE) return BAD;
            cp = cp * base + d;
            if (cp > 0x10FFFF) return BAD;
            TRY(must(g, &c));
        }
        if (!digits || (cp < 32 && cp != 9 && cp != 10 && cp != 13) || (cp >= 0xD800 && cp <= 0xDFFF) ||
            cp == 0xFFFE || cp == 0xFFFF) return BAD;
    } else {
        char b[6];
        int n = 0;
        for (; c != ';'; ) {
            if (n >= (int)sizeof b - 1) return BAD;
            b[n++] = (char)c;
            TRY(must(g, &c));
        }
        b[n] = 0;
        if (!strcmp(b, "amp")) cp = '&';
        else if (!strcmp(b, "lt")) cp = '<';
        else if (!strcmp(b, "gt")) cp = '>';
        else if (!strcmp(b, "quot")) cp = '"';
        else if (!strcmp(b, "apos")) cp = '\'';
        else return BAD;
    }
    *len = utf8_put(cp, out);
    return OVR_OK;
}

/* ------------------------------------------------------------------------------------------------ numbers */
enum { N_LEAD, N_SIGN, N_WHOLE, N_DOT, N_FRAC, N_TRAIL, N_BAD };

static void number_reset(ovg_number_t *v) { memset(v, 0, sizeof *v); }

static void number_feed(ovg_number_t *v, uint8_t c)
{
    bool digit = c >= '0' && c <= '9';
    if (is_space(c)) {
        if (v->state == N_WHOLE || v->state == N_FRAC) v->state = N_TRAIL;
        else if (v->state != N_LEAD && v->state != N_TRAIL) v->state = N_BAD;
    } else if (digit && v->state <= N_WHOLE) {
        v->state = N_WHOLE;
        if (v->whole <= 10000000000ll) v->whole = v->whole * 10 + (c - '0');   /* saturates out of every range */
    } else if (digit && (v->state == N_DOT || v->state == N_FRAC)) {
        v->state = N_FRAC;
        if (v->frac_len < sizeof v->frac) v->frac[v->frac_len++] = (char)c;
    } else if ((c == '+' || c == '-') && v->state == N_LEAD) {
        v->state = N_SIGN;
        v->negative = c == '-';
    } else if (c == '.' && v->state == N_WHOLE) {
        v->state = N_DOT;
    } else {
        v->state = N_BAD;
    }
}

/* digits[.digits] with optional sign, scaled by 10^digits (< 8), half away from zero */
static ovr_error_t number_end(const ovg_number_t *v, int digits, int64_t low, int64_t high, int32_t *out)
{
    if (v->state != N_WHOLE && v->state != N_FRAC && v->state != N_TRAIL) return BAD;
    if (v->whole > 10000000000ll) return BAD;
    int64_t x = v->whole;
    for (int i = 0; i < digits; i++) x = x * 10 + (i < v->frac_len ? v->frac[i] - '0' : 0);   /* <= 1e18 */
    if (digits < v->frac_len && v->frac[digits] >= '5') x++;
    if (v->negative) x = -x;
    if (x < low || x > high) return BAD;
    *out = (int32_t)x;
    return OVR_OK;
}

/* character data of the current element */
static ovr_error_t add_text(ovg_t *g, const uint8_t *s, int n)
{
    ovg_working_t *w = &g->w;
    if (w->depth == 0) {
        for (int i = 0; i < n; i++) if (!is_space(s[i])) return BAD;
        return OVR_OK;
    }
    uint32_t *total = &w->text_length[w->depth - 1];
    *total += (uint32_t)n;
    if (*total > OVG_MAX_VALUE) return OVR_ERR_LIMIT;
    if (w->in_ele)
        for (int i = 0; i < n; i++) number_feed(&g->num_ele, s[i]);
    for (int i = 0; i < n; i++) {
        if (g->text.len < sizeof g->text.data) g->text.data[g->text.len++] = (char)s[i];
        else g->text.full = true;
    }
    return OVR_OK;
}

/* control characters become spaces; cut to `max` bytes at a character boundary (specification 7.2) */
static ovr_error_t clean_copy(const ovg_t *g, char *out, uint32_t max, bool keep_lf)
{
    const uint8_t *s = (const uint8_t *)g->text.data;
    uint32_t len = g->text.len, o = 0;
    for (uint32_t i = 0; i < len;) {
        uint32_t n = s[i] < 0x80 ? 1 : (s[i] & 0xE0) == 0xC0 ? 2 : (s[i] & 0xF0) == 0xE0 ? 3 : 4;
        if (i + n > len) {
            if (g->text.full) break;
            return BAD;
        }
        if (!ov_utf8_valid(s + i, n)) return BAD;
        bool c1 = n == 2 && s[i] == 0xC2 && s[i + 1] <= 0x9F;
        bool ctl = c1 || (n == 1 && (s[i] < 32 || s[i] == 127) && !(keep_lf && s[i] == '\n'));
        uint32_t m = ctl ? 1 : n;
        if (o + m > max) break;
        if (ctl) out[o] = ' ';
        else memcpy(out + o, s + i, n);
        o += m;
        i += n;
    }
    out[o] = 0;
    return OVR_OK;
}

/* ---------------------------------------------------------------------------------------------- the index */
static void box_add(ov_box_t *b, int32_t lat, int32_t lon)
{
    if (lat < b->min_lat) b->min_lat = lat;
    if (lat > b->max_lat) b->max_lat = lat;
    if (lon < b->min_lon) b->min_lon = lon;
    if (lon > b->max_lon) b->max_lon = lon;
}

static void box_segment(ov_box_t *b, int32_t lat0, int32_t lon0, int32_t lat1, int32_t lon1)
{
    int64_t d = (int64_t)lon1 - lon0;
    box_add(b, lat0, lon0);
    box_add(b, lat1, lon1);
    if (d > OV_LON_MAX || d < -(int64_t)OV_LON_MAX) { b->min_lon = -OV_LON_MAX; b->max_lon = OV_LON_MAX; }
}

typedef struct { int32_t lat, lon, ele; uint32_t distance, sub; bool brk, joined; int32_t from_lat, from_lon; } emit_t;

static ovr_error_t emit_index(ovg_t *g, const emit_t *p)
{
    ovg_working_t *w = &g->w;
    uint32_t i = w->point_count;
    if (i >= OVG_MAX_POINTS) return OVR_ERR_LIMIT;
    uint32_t k = i / OVR_BLOCK_POINTS;
    if (p->brk) {
        if (w->break_count >= OVG_MAX_BREAKS) return OVR_ERR_LIMIT;
        w->breaks[w->break_count++] = i;
    }
    if (i % OVR_BLOCK_POINTS == 0) {
        ovg_block_t *b = &w->blocks[k];
        *b = (ovg_block_t){ .offset = p->sub ? g->last.offset : g->point.offset, .sub = p->sub,
                            .box = { p->lat, p->lon, p->lat, p->lon }, .start_distance_cm = p->distance };
        w->block_count = k + 1;
        w->crc_block = p->sub ? w->crc_anchor : w->crc_element;
        w->block_live = true;
        if (k && p->joined) box_segment(&w->blocks[k - 1].box, p->from_lat, p->from_lon, p->lat, p->lon);
    } else if (p->joined) {
        box_segment(&w->blocks[k].box, p->from_lat, p->from_lon, p->lat, p->lon);
    } else {
        box_add(&w->blocks[k].box, p->lat, p->lon);
    }
    w->point_count++;
    w->total_distance_cm = p->distance;
    w->blocks[k].crc = w->crc_block;   /* the bytes up to the element that produced the last point so far */
    return OVR_OK;
}

static ovr_error_t emit(ovg_t *g, const emit_t *p)
{
    if (g->mode == MODE_INDEX) return emit_index(g, p);
    if (g->produced < g->want) {
        g->out[g->produced++] = (ov_point_t){ p->lat, p->lon, p->distance, p->ele };
        if (g->produced == g->want) g->w.stop = true;
    }
    return OVR_OK;
}

static void hysteresis(ovg_t *g, int32_t ele)
{
    if (ele == OV_ELE_UNKNOWN) return;
    if (!g->have_ref) { g->have_ref = true; g->ele_ref = ele; return; }
    int64_t d = (int64_t)ele - g->ele_ref;
    if (d >= 200 || d <= -200) {   /* 200 cm: the provisional default of 7.5 */
        uint32_t *t = d > 0 ? &g->w.total_ascent_cm : &g->w.total_descent_cm;
        uint64_t v = (uint64_t)*t + (uint64_t)(d > 0 ? d : -d);
        *t = v > UINT32_MAX ? UINT32_MAX : (uint32_t)v;
        g->ele_ref = ele;
    }
}

/* a raw point element is complete: dedupe, subdivide, measure, emit */
static ovr_error_t commit_point(ovg_t *g)
{
    ovg_working_t *w = &g->w;
    bool joined = g->have_last && !g->new_segment;
    emit_t p = { .lat = g->point.lat, .lon = g->point.lon, .ele = g->point.ele, .distance = g->distance };
    if (joined) {
        int32_t la0 = g->last.lat, lo0 = g->last.lon;
        if (la0 == p.lat && lo0 == p.lon) return OVR_OK;   /* consecutive repeat: keep the first */
        uint32_t n = ov_gap_pieces(la0, lo0, p.lat, p.lon);
        uint32_t pieces = n ? n : 1;
        uint64_t span = 0;
        int32_t la = la0, lo = lo0;
        for (uint32_t i = 1; i <= pieces; i++) {   /* total length of the gap, for the elevation */
            int32_t x = g->point.lat, y = g->point.lon;
            if (i < pieces) ov_gap_point(la0, lo0, g->point.lat, g->point.lon, n, i, &x, &y);
            span += ov_piece_cm(la, lo, x, y);
            la = x; lo = y;
        }
        la = la0; lo = lo0;
        uint64_t along = 0, start = g->distance;
        if (g->skip) {   /* reload from an inserted point: g->distance is the distance of that point */
            uint64_t off = 0;
            int32_t a = la0, b = lo0;
            for (uint32_t i = 1; i <= g->skip && i < pieces; i++) {
                int32_t x, y;
                ov_gap_point(la0, lo0, g->point.lat, g->point.lon, n, i, &x, &y);
                off += ov_piece_cm(a, b, x, y);
                a = x; b = y;
            }
            if (g->skip >= pieces || off > start) return BAD;
            start -= off;
        }
        for (uint32_t i = 1; i <= pieces; i++) {
            int32_t x = g->point.lat, y = g->point.lon;
            if (i < pieces) ov_gap_point(la0, lo0, g->point.lat, g->point.lon, n, i, &x, &y);
            along += ov_piece_cm(la, lo, x, y);
            if (start + along > UINT32_MAX) return OVR_ERR_LIMIT;
            emit_t q = { .lat = x, .lon = y, .distance = (uint32_t)(start + along), .sub = i < pieces ? i : 0,
                         .joined = true, .from_lat = la, .from_lon = lo };
            if (i == pieces) q.ele = g->point.ele;
            else if (g->last.ele == OV_ELE_UNKNOWN || g->point.ele == OV_ELE_UNKNOWN) q.ele = OV_ELE_UNKNOWN;
            else if (span == 0) q.ele = g->last.ele;
            else q.ele = (int32_t)(g->last.ele + ov_round_div(((int64_t)g->point.ele - g->last.ele) * (int64_t)along,
                                                              (int64_t)span));
            la = x; lo = y;
            if (g->skip && i < g->skip) continue;
            TRY(emit(g, &q));
        }
        g->distance = (uint32_t)(start + along);
        g->skip = 0;
    } else if (g->skip) {
        if (g->have_last) return BAD;   /* reload inside a gap: this raw point is only its origin */
    } else {
        p.brk = g->have_last;
        if (p.brk) g->have_ref = false;
        TRY(emit(g, &p));
    }
    if (g->mode == MODE_INDEX) hysteresis(g, g->point.ele);
    g->last = g->point;
    g->have_last = true;
    g->new_segment = false;
    w->crc_anchor = w->crc_element;
    w->anchor_live = true;
    return OVR_OK;
}

/* ------------------------------------------------------------------------------------------- GPX elements */
static bool path_is(const ovg_t *g, int n, uint8_t a, uint8_t b, uint8_t c)
{
    const uint8_t want[3] = { a, b, c };
    if (g->w.depth != n + 1) return false;
    for (int i = 0; i < n; i++) if (g->w.stack[i + 1].id != want[i]) return false;
    return true;
}

static bool is_track_point(const ovg_t *g) { return path_is(g, 3, E_TRK, E_TRKSEG, E_TRKPT); }
static bool is_route_point(const ovg_t *g) { return path_is(g, 2, E_RTE, E_RTEPT, 0); }

static ovr_error_t position(ovg_t *g, int32_t *lat, int32_t *lon)
{
    if (!g->has_lat || !g->has_lon) return BAD;
    TRY(number_end(&g->num_lat, 7, -OV_LAT_MAX, OV_LAT_MAX, lat));
    return number_end(&g->num_lon, 7, -OV_LON_MAX, OV_LON_MAX, lon);
}

/* the element on top of the stack is one whose text is read: it holds text only */
static bool is_field(const ovg_t *g)
{
    const ovg_frame_t *s = g->w.stack;
    int d = g->w.depth;
    if (d < 3) return false;
    uint8_t id = s[d - 1].id;
    if (d == 3 && s[1].id == E_WPT) return id == E_ELE || (id >= E_NAME && id <= E_SYM);
    if (d == 3 && (s[1].id == E_TRK || s[1].id == E_RTE)) return id == E_NAME;
    if (d == 4 && s[1].id == E_RTE && s[2].id == E_RTEPT) return id == E_ELE;
    return d == 5 && s[1].id == E_TRK && s[2].id == E_TRKSEG && s[3].id == E_TRKPT && id == E_ELE;
}

/* the GPX has a track: whatever was indexed from rtept is dropped */
static void restart_for_track(ovg_t *g)
{
    ovg_working_t *w = &g->w;
    w->point_count = w->block_count = w->break_count = 0;
    w->total_distance_cm = w->total_ascent_cm = w->total_descent_cm = 0;
    w->block_live = w->anchor_live = false;
    g->distance = 0;
    g->have_last = g->have_ref = g->new_segment = false;
}

static ovr_error_t on_start(ovg_t *g)
{
    ovg_working_t *w = &g->w;
    if (path_is(g, 2, E_TRK, E_TRKSEG, 0) || path_is(g, 1, E_RTE, 0, 0)) {
        g->new_segment = true;
    } else if (is_track_point(g) || is_route_point(g)) {
        if (is_track_point(g) && g->mode == MODE_INDEX && !g->seen_trkpt) {
            g->seen_trkpt = true;
            restart_for_track(g);
            g->new_segment = false;
        }
        TRY(position(g, &g->point.lat, &g->point.lon));
        g->point.ele = OV_ELE_UNKNOWN;
        g->point.offset = w->tag_start;
    } else if (path_is(g, 1, E_WPT, 0, 0)) {
        TRY(position(g, &g->wpt_lat, &g->wpt_lon));
        g->wpt_offset = w->tag_start;
        g->seen_wpt_fields = 0;
        if (g->wpt_out) {
            ov_waypoint_t *o = g->wpt_out;
            o->lat = g->wpt_lat; o->lon = g->wpt_lon; o->elevation_cm = OV_ELE_UNKNOWN;
            o->name[0] = o->description[0] = o->type[0] = o->symbol[0] = g->cmt[0] = 0;
        }
    }
    return OVR_OK;
}

static ovr_error_t waypoint_field(ovg_t *g, uint8_t id)
{
    if (id == E_ELE) {
        int32_t v;
        TRY(number_end(&g->num_ele, 2, -50000, 900000, &v));
        if (g->wpt_out) g->wpt_out->elevation_cm = v;
        return OVR_OK;
    }
    ov_waypoint_t *o = g->wpt_out;
    if (!o) return OVR_OK;
    uint8_t bit = (uint8_t)(1u << (id - E_NAME));
    if (g->seen_wpt_fields & bit) return OVR_OK;     /* the first one counts */
    g->seen_wpt_fields |= bit;
    if (id == E_NAME) return clean_copy(g, o->name, OV_TEXT_MAX, false);
    if (id == E_DESC) return clean_copy(g, o->description, OV_DESC_MAX, true);
    if (id == E_CMT) return clean_copy(g, g->cmt, OV_DESC_MAX, true);
    if (id == E_TYPE) return clean_copy(g, o->type, OV_TEXT_MAX, false);
    return clean_copy(g, o->symbol, OV_TEXT_MAX, false);
}

/* called with the element still on the stack */
static ovr_error_t on_end(ovg_t *g)
{
    ovg_working_t *w = &g->w;
    uint8_t id = w->stack[w->depth - 1].id;
    bool point = is_track_point(g) || is_route_point(g);
    if (point) {
        bool wanted = g->mode == MODE_INDEX ? (is_track_point(g) || !g->seen_trkpt)
                    : g->mode == MODE_BLOCK && is_route_point(g) == w->from_route;
        if (wanted) TRY(commit_point(g));
        w->in_element = false;
    } else if (id == E_ELE && w->depth >= 4 && is_field(g)) {
        TRY(number_end(&g->num_ele, 2, -50000, 900000, &g->point.ele));
    }
    w->in_ele = false;
    if (g->mode == MODE_INDEX && id == E_NAME) {
        if (path_is(g, 2, E_TRK, E_NAME, 0) && !g->seen_name_trk) {
            g->seen_name_trk = true;
            TRY(clean_copy(g, g->name_trk, OV_TEXT_MAX, false));
        } else if (path_is(g, 2, E_RTE, E_NAME, 0) && !g->seen_name_rte) {
            g->seen_name_rte = true;
            TRY(clean_copy(g, g->name_rte, OV_TEXT_MAX, false));
        }
    }
    if (w->depth == 3 && w->stack[1].id == E_WPT && (id == E_ELE || (id >= E_NAME && id <= E_SYM)))
        TRY(waypoint_field(g, id));
    if (path_is(g, 1, E_WPT, 0, 0)) {
        if (g->mode == MODE_INDEX) {
            if (w->waypoint_count >= OV_MAX_WAYPOINTS) return OVR_ERR_LIMIT;
            w->waypoints[w->waypoint_count++] = (ovg_waypoint_index_t){ g->wpt_lat, g->wpt_lon, g->wpt_offset,
                                                                        w->crc_element };
        } else if (g->mode == MODE_WAYPOINT) {
            if (g->wpt_out && !g->wpt_out->description[0]) strcpy(g->wpt_out->description, g->cmt);
            w->stop = true;
        }
        w->in_element = false;
    }
    return OVR_OK;
}

/* --------------------------------------------------------------------------------------------------- tags */
static ovr_error_t attribute_value(ovg_t *g, ovg_number_t *out)
{
    int quote, c;
    TRY(must(g, &quote));
    if (quote != '"' && quote != '\'') return BAD;
    uint32_t total = 0;
    for (;;) {
        uint8_t u[4];
        int n = 1;
        TRY(must(g, &c));
        if (c == quote) break;
        if (c == '<') return BAD;
        if (c == '&') TRY(reference(g, u, &n));
        else {
            if (c == '\r') {   /* CR LF is one character */
                int d;
                TRY(peek(g, &d));
                if (d == '\n') continue;
            }
            u[0] = (uint8_t)(is_space(c) ? ' ' : c);
        }
        total += (uint32_t)n;
        if (total > OVG_MAX_VALUE) return OVR_ERR_LIMIT;
        if (out)
            for (int i = 0; i < n; i++) number_feed(out, u[i]);
    }
    return OVR_OK;
}

static ovr_error_t start_tag(ovg_t *g, bool fresh)
{
    ovg_working_t *w = &g->w;
    name_t n;
    TRY(read_name(g, &n));
    if (w->depth >= OVG_MAX_DEPTH) return OVR_ERR_LIMIT;
    if (is_field(g)) return BAD;   /* no element inside ele, name, desc, cmt, type, sym */
    uint8_t id = element_id(&n);
    if (w->depth == 0) {
        if (w->root_seen || id != E_GPX) return BAD;
        w->root_seen = true;
    }
    w->stack[w->depth] = (ovg_frame_t){ .hash = n.hash, .length = n.length, .id = id };
    w->text_length[w->depth] = 0;
    w->depth++;
    g->text.len = 0;
    g->text.full = false;
    g->has_lat = g->has_lon = false;
    number_reset(&g->num_lat);
    number_reset(&g->num_lon);
    w->in_ele = id == E_ELE && is_field(g);
    if (w->in_ele) number_reset(&g->num_ele);
    uint32_t attributes = 0;
    bool empty = false;
    for (;;) {
        int c;
        TRY(peek(g, &c));
        bool spaced = is_space(c);
        TRY(skip_space(g));
        TRY(peek(g, &c));
        if (c == '>') { TRY(next(g, &c)); break; }
        if (c == '/') { TRY(expect(g, "/>")); empty = true; break; }
        if (!spaced) return BAD;
        name_t a;
        TRY(read_name(g, &a));
        TRY(skip_space(g));
        TRY(expect(g, "="));
        TRY(skip_space(g));
        /* only unprefixed lat / lon count */
        bool lat = a.length == 3 && a.local_len == 3 && !strcmp(a.local, "lat");
        bool lon = a.length == 3 && a.local_len == 3 && !strcmp(a.local, "lon");
        for (uint32_t i = 0; i < attributes; i++)   /* a hash collision can only refuse a file */
            if (w->attr_hash[i] == a.hash && w->attr_length[i] == a.length) return BAD;
        if (attributes >= OVG_MAX_ATTRIBUTES) return OVR_ERR_LIMIT;
        w->attr_hash[attributes] = a.hash;
        w->attr_length[attributes++] = a.length;
        g->has_lat |= lat;
        g->has_lon |= lon;
        TRY(attribute_value(g, lat ? &g->num_lat : lon ? &g->num_lon : NULL));
    }
    TRY(on_start(g));
    /* the element CRC runs only over points and waypoints */
    if (fresh && !is_track_point(g) && !is_route_point(g) && !path_is(g, 1, E_WPT, 0, 0)) w->in_element = false;
    if (empty) {
        TRY(on_end(g));
        w->depth--;
        g->text.len = 0;
    }
    return OVR_OK;
}

static ovr_error_t end_tag(ovg_t *g)
{
    ovg_working_t *w = &g->w;
    name_t n;
    int c;
    TRY(read_name(g, &n));
    TRY(skip_space(g));
    if (w->depth == 0) return BAD;
    const ovg_frame_t *f = &w->stack[w->depth - 1];
    if (!f->any && (f->hash != n.hash || f->length != n.length)) return BAD;
    /* the '>' belongs to the element: consume it before the element is closed, so its CRC is complete */
    TRY(must(g, &c));
    if (c != '>') return BAD;
    TRY(on_end(g));
    w->depth--;
    g->text.len = 0;
    g->text.full = false;
    return OVR_OK;
}

/* after "<?" */
static ovr_error_t instruction(ovg_t *g)
{
    name_t n;
    TRY(read_name(g, &n));
    bool xml = n.length == 3 && n.local_len == 3 && (n.local[0] | 32) == 'x' && (n.local[1] | 32) == 'm' &&
               (n.local[2] | 32) == 'l';
    if (!xml) return skip_until(g, "?>");
    /* the XML declaration is only the very first thing of the document */
    if (strcmp(n.local, "xml") || g->w.tag_start != (g->w.bom ? 3u : 0u)) return BAD;
    char decl[128];
    size_t len = 0;
    int c, prev = 0;
    for (;;) {
        TRY(must(g, &c));
        if (prev == '?' && c == '>') break;
        if (!(is_space(c) && is_space(prev))) {   /* padding does not count */
            if (len >= sizeof decl - 1) return BAD;
            decl[len++] = (char)((c >= 'A' && c <= 'Z') ? c + 32 : c);
        }
        prev = c;
    }
    decl[len] = 0;
    const char *e = strstr(decl, "encoding");
    if (!e) return OVR_OK;
    e += 8;
    while (is_space((unsigned char)*e) || *e == '=') e++;
    if (*e != '"' && *e != '\'') return BAD;
    e++;
    if (!strncmp(e, "utf-8", 5) && (e[5] == '"' || e[5] == '\'')) return OVR_OK;
    if (!strncmp(e, "us-ascii", 8) && (e[8] == '"' || e[8] == '\'')) return OVR_OK;
    return OVR_ERR_FORMAT;
}

/* after "<!": comment or CDATA; DOCTYPE and any declaration are refused */
static ovr_error_t bang(ovg_t *g)
{
    int c;
    TRY(must(g, &c));
    if (c == '-') {
        TRY(expect(g, "-"));
        for (bool dash = false;;) {   /* "--" only as part of the closing "-->" */
            TRY(must(g, &c));
            if (c == '-' && dash) return expect(g, ">");
            dash = c == '-';
        }
    }
    if (c != '[' || g->w.depth == 0) return BAD;
    TRY(expect(g, "CDATA["));
    int a = -1, b = -1;
    for (;;) {
        TRY(must(g, &c));
        if (a == ']' && b == ']' && c == '>') return OVR_OK;
        if (a >= 0 && !(a == '\r' && b == '\n')) {
            uint8_t u = (uint8_t)(a == '\r' ? '\n' : a);
            TRY(add_text(g, &u, 1));
        }
        a = b;
        b = c;
    }
}

/* read from w->pos until the end of the document or until w->stop */
static ovr_error_t run(ovg_t *g)
{
    ovg_working_t *w = &g->w;
    while (!w->stop) {
        int c;
        uint32_t at = w->pos;
        TRY(next(g, &c));
        if (c == EOF_) break;
        if (c == '>' && w->brackets >= 2) return BAD;   /* "]]>" in character data */
        w->brackets = c == ']' ? w->brackets + 1 : 0;
        if (c == '<') {
            w->tag_start = at;
            TRY(peek(g, &c));
            if (c == '/') { TRY(next(g, &c)); TRY(end_tag(g)); }
            else if (c == '?') { TRY(next(g, &c)); TRY(instruction(g)); }
            else if (c == '!') { TRY(next(g, &c)); TRY(bang(g)); }
            else {
                bool fresh = !w->in_element;
                if (fresh) {
                    w->crc_element = ov_crc32(0, "<", 1);
                    w->in_element = true;
                }
                TRY(start_tag(g, fresh));
            }
        } else if (c == '&') {
            uint8_t u[4];
            int n;
            if (w->depth == 0) return BAD;
            TRY(reference(g, u, &n));
            TRY(add_text(g, u, n));
        } else if (c == '\r') {   /* CR LF and CR become LF */
            int d;
            TRY(peek(g, &d));
            uint8_t lf = '\n';
            if (d != '\n') TRY(add_text(g, &lf, 1));
        } else if (at == 0 && c == 0xEF) {
            TRY(expect(g, "\xBB\xBF"));
            w->bom = true;
        } else {
            uint8_t u = (uint8_t)c;
            TRY(add_text(g, &u, 1));
        }
    }
    return OVR_OK;
}

/* ------------------------------------------------------------------------------------------------ public */
static void reset_parser(ovg_t *g, uint32_t pos, int mode)
{
    ovg_working_t *w = &g->w;
    w->pos = pos;
    w->depth = 0;
    w->root_seen = pos != 0;
    w->stop = false;
    w->in_element = w->anchor_live = w->block_live = false;
    w->crc_element = w->crc_anchor = w->crc_block = 0;
    w->u8_need = 0;
    w->brackets = 0;
    w->in_ele = false;
    w->buf_len = 0;               /* always re-read: the bytes are verified against the index */
    g->mode = mode;
    g->text.len = 0;
    g->text.full = false;
    g->have_last = g->new_segment = g->have_ref = false;
    g->skip = 0;
    g->wpt_out = NULL;
}

/* resume below known ancestors, whose names are not checked again */
static void push(ovg_t *g, uint8_t id)
{
    g->w.stack[g->w.depth] = (ovg_frame_t){ .id = id, .any = true };
    g->w.text_length[g->w.depth++] = 0;
}

static ovr_error_t invalidate(ovg_t *g, ovr_error_t e)
{
    if (g->w.failed == OVR_OK) g->w.failed = e;
    return e;
}

ovr_error_t ovg_open(ovg_t *g, ovr_read_fn read, void *ctx, uint32_t size)
{
    if (!g || !read) return OVR_ERR_ARG;
    memset(g, 0, sizeof *g);
    ovg_working_t *w = &g->w;
    w->read = read;
    w->ctx = ctx;
    w->size = size;
    for (int i = 0; i < OVG_CACHE_BLOCKS; i++) w->cached[i] = OV_BLOCK_UNUSED;
    if (size > OVG_MAX_SIZE) return invalidate(g, OVR_ERR_LIMIT);
    reset_parser(g, 0, MODE_INDEX);
    ovr_error_t e = run(g);
    if (e == OVR_OK && (!w->root_seen || w->depth || w->u8_need || w->point_count < 2)) e = BAD;
    if (e != OVR_OK) return invalidate(g, e);
    w->from_route = !g->seen_trkpt;
    strcpy(w->name, g->seen_name_trk ? g->name_trk : g->name_rte);
    return OVR_OK;
}

static ovr_error_t reload(ovg_t *g, uint32_t k, ov_point_t *out, uint32_t count)
{
    ovg_working_t *w = &g->w;
    const ovg_block_t *b = &w->blocks[k];
    reset_parser(g, b->offset, MODE_BLOCK);
    w->root_seen = true;
    push(g, E_GPX);
    if (w->from_route) {
        push(g, E_RTE);
    } else {
        push(g, E_TRK);
        push(g, E_TRKSEG);
    }
    w->block_live = true;
    g->skip = b->sub;
    g->distance = b->start_distance_cm;
    g->out = out;
    g->want = count;
    g->produced = 0;
    ovr_error_t e = run(g);
    if (e != OVR_OK) return e;
    if (g->produced != count || w->crc_block != b->crc) return OVR_ERR_CRC;
    return OVR_OK;
}

ovr_error_t ovg_point(ovg_t *g, uint32_t index, ov_point_t *out)
{
    ovg_working_t *w = &g->w;
    if (w->failed) return w->failed;
    if (index >= w->point_count) return OVR_ERR_ARG;
    uint32_t k = index / OVR_BLOCK_POINTS;
    int slot = 0;
    for (int i = 0; i < OVG_CACHE_BLOCKS; i++) {
        if (w->cached[i] == (int32_t)k) { slot = i; goto hit; }
        if (w->used[i] < w->used[slot]) slot = i;
    }
    uint32_t n = w->point_count - k * OVR_BLOCK_POINTS;
    if (n > OVR_BLOCK_POINTS) n = OVR_BLOCK_POINTS;
    w->cached[slot] = OV_BLOCK_UNUSED;
    ovr_error_t e = reload(g, k, w->cache[slot], n);
    if (e != OVR_OK) return invalidate(g, e);
    w->cached[slot] = (int32_t)k;
hit:
    w->used[slot] = ++w->tick;
    *out = w->cache[slot][index % OVR_BLOCK_POINTS];
    return OVR_OK;
}

ovr_error_t ovg_is_break(ovg_t *g, uint32_t index, bool *out)
{
    ovg_working_t *w = &g->w;
    if (w->failed) return w->failed;
    if (index >= w->point_count) return OVR_ERR_ARG;
    uint32_t lo = 0, hi = w->break_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        if (w->breaks[mid] < index) lo = mid + 1;
        else hi = mid;
    }
    *out = lo < w->break_count && w->breaks[lo] == index;
    return OVR_OK;
}

ovr_error_t ovg_block(const ovg_t *g, uint32_t k, ov_box_t *box, uint32_t *start_distance_cm)
{
    if (g->w.failed) return g->w.failed;
    if (k >= g->w.block_count) return OVR_ERR_ARG;
    *box = g->w.blocks[k].box;
    if (start_distance_cm) *start_distance_cm = g->w.blocks[k].start_distance_cm;
    return OVR_OK;
}

ovr_error_t ovg_waypoint(ovg_t *g, uint32_t i, ov_waypoint_t *out)
{
    ovg_working_t *w = &g->w;
    if (w->failed) return w->failed;
    if (i >= w->waypoint_count) return OVR_ERR_ARG;
    reset_parser(g, w->waypoints[i].offset, MODE_WAYPOINT);
    w->root_seen = true;
    push(g, E_GPX);
    g->wpt_out = out;
    ovr_error_t e = run(g);
    g->wpt_out = NULL;
    if (e == OVR_OK && (!w->stop || w->crc_element != w->waypoints[i].crc)) e = OVR_ERR_CRC;
    return e == OVR_OK ? OVR_OK : invalidate(g, e);
}

static uint32_t src_count(void *c) { ovg_t *g = c; return g->w.failed ? 0 : g->w.point_count; }
static ovr_error_t src_point(void *c, uint32_t i, ov_point_t *o) { return ovg_point(c, i, o); }
static ovr_error_t src_break(void *c, uint32_t i, bool *o) { return ovg_is_break(c, i, o); }
static ovr_error_t src_block(void *c, uint32_t k, ov_box_t *b, uint32_t *d) { return ovg_block(c, k, b, d); }
static uint32_t src_wcount(void *c) { ovg_t *g = c; return g->w.failed ? 0 : g->w.waypoint_count; }
static ovr_error_t src_waypoint(void *c, uint32_t i, ov_waypoint_t *o) { return ovg_waypoint(c, i, o); }

ov_route_source_t ovg_source(ovg_t *g)
{
    return (ov_route_source_t){ g, src_count, src_point, src_break, src_block, src_wcount, src_waypoint };
}
