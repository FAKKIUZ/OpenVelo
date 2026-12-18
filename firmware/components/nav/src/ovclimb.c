/* SPDX-License-Identifier: GPL-3.0-or-later
 * Climb detection: C port of tools/ovroute.py (_climb_profile, _climbs_in_run, detect_climbs). Keep them equal. */
#include <stdbool.h>
#include <string.h>
#include "ovclimb.h"

/* defaults of climb-detection.md section 2 */
#define MIN_LENGTH_CM    s_min_length_cm
#define MIN_GRADIENT_BP  s_min_gradient_bp
#define GAP_MIN_CM       20000
#define GAP_MAX_CM       50000
#define GAP_PERMILLE     500
#define DROP_CM          1000
#define WINDOW_CM        10000
#define SMOOTHING_CM     5000
#define GRID_CM          1000
#define MAX_GRID         100000          /* about 1000 km */
/* thresholds: the defaults of the document, changed by ovclimb_set_min() (openvelo: user setting) */
static int64_t s_min_length_cm = 50000, s_min_gradient_bp = 300;

void ovclimb_set_min(uint32_t length_cm, uint32_t gradient_bp)
{
    s_min_length_cm = length_cm;
    s_min_gradient_bp = gradient_bp;
}

static const int64_t k_category[] = { 8000, 16000, 32000, 64000, 80000 };

static int64_t round_div(int64_t a, int64_t b)   /* half away from zero, b > 0 */
{
    int64_t q = (2 * (a < 0 ? -a : a) + b) / (2 * b);
    return a >= 0 ? q : -q;
}

static int64_t floor_div(int64_t a, int64_t b) { return a / b - (a % b < 0); }

/* first index with d[i] >= x / > x */
static size_t lower(const uint32_t *d, size_t n, int64_t x)
{
    size_t lo = 0, hi = n;
    while (lo < hi) { size_t m = (lo + hi) / 2; if ((int64_t)d[m] < x) lo = m + 1; else hi = m; }
    return lo;
}
static size_t upper(const uint32_t *d, size_t n, int64_t x) { return lower(d, n, x + 1); }

static int64_t elevation_at(const uint32_t *d, const int32_t *e, size_t n, int64_t x)
{
    size_t i = lower(d, n, x);
    if ((int64_t)d[i] == x) return e[i];
    return e[i - 1] + round_div((int64_t)(e[i] - e[i - 1]) * (x - d[i - 1]), (int64_t)d[i] - d[i - 1]);
}

/* twice the area under the polyline up to x, as whole + rest / piece with 0 <= rest < piece */
typedef struct { int64_t whole, rest, piece; } area_t;
static area_t twice_area(const uint32_t *d, const int32_t *e, const int64_t *area, size_t n, int64_t x)
{
    size_t i = upper(d, n, x);
    if (i > n - 1) i = n - 1;
    if (i < 1) i = 1;
    int64_t piece = (int64_t)d[i] - d[i - 1], part = x - d[i - 1], rise = (int64_t)e[i] - e[i - 1];
    int64_t bent = rise * part * part, whole = floor_div(bent, piece);
    return (area_t){ area[i - 1] + 2 * (int64_t)e[i - 1] * part + whole, bent - whole * piece, piece };
}

/* (b - a) / m rounded half away from zero, exactly, without 128-bit integers */
static int32_t mean(area_t a, area_t b, int64_t m)
{
    int64_t q = a.piece * b.piece, f = b.rest * a.piece - a.rest * b.piece;
    int64_t whole = b.whole - a.whole + floor_div(f, q);
    f -= floor_div(f, q) * q;                                /* 0 <= f < q */
    int64_t k = floor_div(whole, m), s = whole - k * m;      /* value = k + (s + f / q) / m */
    bool up = k >= 0 ? 2 * s >= m || (2 * s == m - 1 && 2 * f >= q)
                     : 2 * s > m || (2 * s == m && f > 0) || (2 * s == m - 1 && 2 * f > q);
    return (int32_t)(k + up);
}

/* Window starts in [low, high - window] where the window gradient can change slope: the union, in order, of the
 * points and of the points minus the window, plus the two limits. */
typedef struct { const uint32_t *d; size_t n, i, j; int64_t low, last, prev; } windows_t;
static windows_t windows(const uint32_t *d, size_t n, int64_t low, int64_t high)
{
    return (windows_t){ d, n, lower(d, n, low), lower(d, n, low + WINDOW_CM), low, high - WINDOW_CM, -1 };
}
static bool next_window(windows_t *w, int64_t *out)
{
    if (w->low > w->last) return false;
    int64_t next;
    if (w->prev < 0) {
        next = w->low;
    } else {
        while (w->i < w->n && (int64_t)w->d[w->i] <= w->prev) w->i++;
        while (w->j < w->n && (int64_t)w->d[w->j] - WINDOW_CM <= w->prev) w->j++;
        next = w->last;
        if (w->i < w->n && (int64_t)w->d[w->i] < next) next = w->d[w->i];
        if (w->j < w->n && (int64_t)w->d[w->j] - WINDOW_CM < next) next = (int64_t)w->d[w->j] - WINDOW_CM;
        if (next <= w->prev) return false;
    }
    *out = w->prev = next;
    return true;
}

typedef struct { size_t s, e; } span_t;

/* distance between two neighbours if they can be merged, else -1 */
static int64_t gap_if_mergeable(const uint32_t *d, const int32_t *e, span_t a, span_t b)
{
    int64_t gap = (int64_t)d[b.s] - d[a.e];
    int64_t la = (int64_t)d[a.e] - d[a.s], lb = (int64_t)d[b.e] - d[b.s];
    int64_t limit = (la < lb ? la : lb) * GAP_PERMILLE / 1000;
    if (limit > GAP_MAX_CM) limit = GAP_MAX_CM;
    if (limit < GAP_MIN_CM) limit = GAP_MIN_CM;
    if (gap > limit || e[b.e] <= e[a.e]) return -1;
    int32_t low = e[a.e];
    for (size_t i = a.e; i <= b.s; i++) if (e[i] < low) low = e[i];
    if (e[a.e] - low > DROP_CM) return -1;
    if ((int64_t)(e[b.e] - e[a.s]) * 10000 < (int64_t)MIN_GRADIENT_BP * ((int64_t)d[b.e] - d[a.s])) return -1;
    return gap;
}

/* work memory, largest alignment first: area[points], found[grid / 2 + 1], dist, ele [points], d, e [grid] */
typedef struct { int64_t *area; span_t *found; uint32_t *dist, *d; int32_t *ele, *e; } work_t;

static size_t grid_bound(const uint32_t *dist, size_t n)
{
    uint32_t far = 0;
    for (size_t i = 0; i < n; i++) if (dist[i] > far) far = dist[i];
    size_t m = n + far / GRID_CM + 1;
    return m < MAX_GRID ? m : MAX_GRID;
}

size_t ovclimb_work_size(const uint32_t *dist, size_t n)
{
    size_t m = grid_bound(dist, n);
    return n * (sizeof(int64_t) + 2 * sizeof(int32_t)) + (m / 2 + 1) * sizeof(span_t) + m * 2 * sizeof(int32_t);
}

/* One run of known elevation, distances strictly increasing. Returns the new number of climbs, -1 on failure. */
static int run(const work_t *work, size_t cap, size_t n, ovr_climb_t *out, int count, int max)
{
    const uint32_t *dist = work->dist;
    const int32_t *ele = work->ele;
    uint32_t *d = work->d;
    int32_t *e = work->e;
    int64_t *area = work->area;
    span_t *found = work->found;
    /* the climb profile: points at most GRID_CM apart, mean of the polyline around each */
    size_t m = 1;
    for (size_t i = 1; i < n; i++) {
        m += (dist[i] - dist[i - 1] + GRID_CM - 1) / GRID_CM;
        if (m > cap) return -1;
    }
    area[0] = 0;
    for (size_t i = 1; i < n; i++)
        area[i] = area[i - 1] + ((int64_t)ele[i] + ele[i - 1]) * ((int64_t)dist[i] - dist[i - 1]);
    size_t g = 0;
    for (size_t i = 1; i < n; i++) {
        uint32_t a = dist[i - 1], len = dist[i] - a, k = (len + GRID_CM - 1) / GRID_CM;
        for (uint32_t j = 0; j < k; j++) d[g++] = a + (uint32_t)((uint64_t)len * j / k);
    }
    d[g++] = dist[n - 1];
    for (size_t i = 0; i < m; i++) {
        int64_t x = d[i], half = SMOOTHING_CM / 2;
        if (x - dist[0] < half) half = x - dist[0];
        if ((int64_t)dist[n - 1] - x < half) half = (int64_t)dist[n - 1] - x;
        e[i] = half <= 0 ? (int32_t)elevation_at(dist, ele, n, x)
             : mean(twice_area(dist, ele, area, n, x - half), twice_area(dist, ele, area, n, x + half), 4 * half);
    }

    /* uphill windows, widened to the surrounding points and joined; then trim each range */
    size_t nf = 0, lo = 0, hi = 0;
    bool open = false;
    windows_t w = windows(d, m, d[0], d[m - 1]);
    int64_t a;
    for (bool more = next_window(&w, &a); ; more = next_window(&w, &a)) {
        size_t from = 0, to = 0;
        if (more) {
            if ((elevation_at(d, e, m, a + WINDOW_CM) - elevation_at(d, e, m, a)) * 10000
                < (int64_t)MIN_GRADIENT_BP * WINDOW_CM) continue;
            from = upper(d, m, a) - 1;
            to = lower(d, m, a + WINDOW_CM);
            if (open && from <= hi) { if (to > hi) hi = to; continue; }
        }
        if (open) {                  /* the first highest point, then the last lowest point before it */
            size_t top = lo, foot;
            for (size_t i = lo + 1; i <= hi; i++) if (e[i] > e[top]) top = i;
            foot = lo;
            for (size_t i = lo + 1; i <= top; i++) if (e[i] <= e[foot]) foot = i;
            if (foot < top) found[nf++] = (span_t){ foot, top };
        }
        if (!more) break;
        open = true;
        lo = from;
        hi = to;
    }

    for (;;) {                       /* shortest gap first; of equal gaps, the first along the route */
        int64_t best = -1;
        size_t at = 0;
        for (size_t i = 0; i + 1 < nf; i++) {
            int64_t gap = gap_if_mergeable(d, e, found[i], found[i + 1]);
            if (gap >= 0 && (best < 0 || gap < best)) { best = gap; at = i; }
        }
        if (best < 0) break;
        found[at].e = found[at + 1].e;
        memmove(&found[at + 1], &found[at + 2], (nf - at - 2) * sizeof *found);
        nf--;
    }

    for (size_t i = 0; i < nf && count < max; i++) {
        size_t s = found[i].s, t = found[i].e;
        int64_t length = (int64_t)d[t] - d[s], gain = (int64_t)e[t] - e[s];
        if (length < MIN_LENGTH_CM || gain * 10000 < (int64_t)MIN_GRADIENT_BP * length) continue;
        int64_t average = round_div(gain * 10000, length), steep = 0;
        bool any = false;
        windows_t in = windows(d, m, d[s], d[t]);
        while (next_window(&in, &a)) {
            int64_t g100 = round_div((elevation_at(d, e, m, a + WINDOW_CM) - elevation_at(d, e, m, a)) * 10000, WINDOW_CM);
            if (!any || g100 > steep) steep = g100;
            any = true;
        }
        if (!any) steep = average;
        ovr_climb_t *c = &out[count++];
        memset(c, 0, sizeof *c);
        c->start_distance_cm = d[s];
        c->end_distance_cm = d[t];
        c->ascent_cm = c->score = (uint32_t)gain;
        c->average_gradient = (int16_t)(average > 32767 ? 32767 : average);
        c->maximum_gradient = (int16_t)(steep > 32767 ? 32767 : steep);
        for (size_t k = 0; k < sizeof k_category / sizeof *k_category; k++)
            if (gain >= k_category[k]) c->category = (uint8_t)(k + 1);
    }
    return count;
}

void ovclimb_interpolate(const uint32_t *dist, int32_t *ele, size_t n)
{
    size_t prev = n;
    for (size_t i = 0; i < n; i++) {
        if (ele[i] == OV_ELE_UNKNOWN) continue;
        if (prev < n && i > prev + 1) {
            int64_t a = ele[prev], span = (int64_t)dist[i] - dist[prev];
            for (size_t q = prev + 1; q < i; q++)
                ele[q] = (int32_t)(span ? a + round_div((ele[i] - a) * ((int64_t)dist[q] - dist[prev]), span) : a);
        }
        prev = i;
    }
}

int ovclimb_detect(const uint32_t *distances, const int32_t *elevations, size_t n, void *work, size_t work_size,
                   ovr_climb_t *out, int max)
{
    if (!work || work_size < ovclimb_work_size(distances, n)) return -1;
    size_t cap = grid_bound(distances, n);
    work_t w;
    w.area = work;
    w.found = (span_t *)(w.area + n);
    w.dist = (uint32_t *)(w.found + cap / 2 + 1);
    w.ele = (int32_t *)(w.dist + n);
    w.d = (uint32_t *)(w.ele + n);
    w.e = (int32_t *)(w.d + cap);
    int count = 0;
    for (size_t i = 0; count >= 0 && i < n; ) {
        if (elevations[i] == OV_ELE_UNKNOWN) { i++; continue; }
        size_t m = 0;
        for (; i < n && elevations[i] != OV_ELE_UNKNOWN; i++) {      /* one point per distance */
            if (m && distances[i] <= w.dist[m - 1]) continue;
            if (m && distances[i] - w.dist[m - 1] > OVC_MAX_PIECE_CM) break;
            w.dist[m] = distances[i];
            w.ele[m++] = elevations[i];
        }
        if (m >= 2) count = run(&w, cap, m, out, count, max);
    }
    return count;
}
