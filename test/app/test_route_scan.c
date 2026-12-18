/* Host test: route_scan_step gives the same summary as route_scan, whatever the slice size. SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/semphr.h"
#include "fit.h"
#include "fitread.h"
#include "route.h"

static const char *s_dir;
extern FILE *__real_fopen(const char *, const char *);
FILE *__wrap_fopen(const char *p, const char *m)   /* every route file lives in the test directory */
{
    char b[512];
    const char *s = strrchr(p, '/');
    snprintf(b, sizeof b, "%s/%s", s_dir, s ? s + 1 : p);
    return __real_fopen(b, m);
}
SemaphoreHandle_t xSemaphoreCreateMutex(void) { return (SemaphoreHandle_t)1; }
BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t t) { return 1; }
BaseType_t xSemaphoreGive(SemaphoreHandle_t s) { return 1; }

static void write_gpx(const char *name, int n, int with_ele)
{
    char b[512];
    snprintf(b, sizeof b, "%s/%s", s_dir, name);
    FILE *f = __real_fopen(b, "w");
    assert(f);
    fputs("<?xml version=\"1.0\"?>\n<gpx version=\"1.1\"><trk><trkseg>\n", f);
    for (int i = 0; i < n; i++) {
        double lat = 45.6943 + i * 0.00008 + 0.0003 * sin(i / 90.0), lon = 9.6598 + i * 0.00011 + 0.0003 * cos(i / 70.0);
        if (with_ele) fprintf(f, "<trkpt lat=\"%.6f\" lon=\"%.6f\"><ele>%.1f</ele><time>2026-12-18T08:00:00Z</time></trkpt>\n", lat, lon, 250 + 80 * sin(i / 400.0));
        else fprintf(f, "<trkpt lat=\"%.6f\" lon=\"%.6f\"/>\n", lat, lon);
    }
    fputs("</trkseg></trk></gpx>\n", f);
    fclose(f);
}

static void same(const route_info_t *a, const route_info_t *b)
{
    assert(a->npoints == b->npoints && a->n == b->n && a->has_ele == b->has_ele && a->is_fit == b->is_fit);
    if (a->is_fit)
        assert(a->fit.records == b->fit.records && a->fit.distance_m == b->fit.distance_m && a->fit.timer_ms == b->fit.timer_ms &&
               a->fit.elapsed_ms == b->fit.elapsed_ms && a->fit.start_time == b->fit.start_time &&
               a->fit.ascent_m == b->fit.ascent_m && a->fit.max_hr == b->fit.max_hr &&
               !strcmp(a->fit.sport_name, b->fit.sport_name));
    assert(a->len_m == b->len_m && a->climb_m == b->climb_m && a->descent_m == b->descent_m);
    assert(a->min_ele_m == b->min_ele_m && a->max_ele_m == b->max_ele_m);
    assert(a->min_lat == b->min_lat && a->max_lat == b->max_lat && a->min_lon == b->min_lon && a->max_lon == b->max_lon);
    for (size_t i = 0; i < a->n; i++) assert(a->x20[i] == b->x20[i] && a->y20[i] == b->y20[i] && a->ele[i] == b->ele[i]);
}

static void sliced(const char *name, size_t max_points, size_t slice, route_info_t *out, int *steps)
{
    route_scan_t *s = route_scan_begin(name, max_points);
    assert(s);
    int r, n = 0;
    while ((r = route_scan_step(s, slice, out)) == ROUTE_SCAN_MORE) n++;
    assert(r == 0);
    *steps = n + 1;
}

typedef struct __attribute__((packed)) {
    uint32_t timestamp; int32_t lat, lon; uint16_t alt; uint8_t hr;
} fit_rec_msg_t;
static const fit_field_t k_fit_fields[] = {
    { 253, 4, FIT_UINT32 }, { 0, 4, FIT_SINT32 }, { 1, 4, FIT_SINT32 }, { 2, 2, FIT_UINT16 }, { 3, 1, FIT_UINT8 },
};
static const fit_mesg_t k_fit_rec = { 20, 5, k_fit_fields };

/* a ride of `n` one-second records (a recorder's file: no session message) */
static void write_fit(const char *name, int n)
{
    fit_writer_t w = {0};
    assert(fit_open(&w, name) == ESP_OK);
    for (int i = 0; i < n; i++) {
        fit_rec_msg_t r = { FIT_TS(1800000000u + i), (int32_t)((45.6943 + i * 1e-5 + 0.0003 * sin(i / 90.0)) * (2147483648.0 / 180.0)),
                            (int32_t)((9.6598 + i * 1.3e-5 + 0.0003 * cos(i / 70.0)) * (2147483648.0 / 180.0)),
                            (uint16_t)((120 + i % 90 + 500) * 5), (uint8_t)(90 + i % 70) };
        assert(fit_write(&w, 0, &k_fit_rec, &r, sizeof r) == ESP_OK);
    }
    assert(fit_close(&w) == ESP_OK);
}

typedef struct { unsigned n; double sum; uint64_t ts; } fit_acc_t;
static void on_fit_rec(const fit_rec_t *r, void *ctx)
{
    fit_acc_t *a = ctx;
    a->n++;
    if (r->has_pos) a->sum += r->lat * 3 + r->lon * 7;
    if (r->has_alt) a->sum += r->alt_m;
    a->sum += r->hr;
    a->ts += r->timestamp;
}

/* fitread_step gives the same records and summary as fitread_file, whatever the slice */
static void test_fitread_slices(void)
{
    write_fit("slice.fit", 4000);
    fit_acc_t whole = {0};
    fit_summary_t sw;
    assert(fitread_file("slice.fit", on_fit_rec, &whole, &sw) == ESP_OK && whole.n == 4000 && sw.records == 4000);
    const size_t slices[] = { 0, 1, 100, 4096, (size_t)1 << 30 };
    for (unsigned k = 0; k < sizeof slices / sizeof *slices; k++) {
        fit_acc_t part = {0};
        fit_summary_t sp;
        fitread_t *s;
        assert(fitread_begin("slice.fit", on_fit_rec, &part, &sp, &s) == ESP_OK && s);
        int r, steps = 1;
        while ((r = fitread_step(s, slices[k])) == FITREAD_MORE) assert(++steps < 100000);
        assert(r == ESP_OK);
        assert(part.n == whole.n && part.sum == whole.sum && part.ts == whole.ts);
        assert(sp.records == sw.records && sp.distance_m == sw.distance_m && sp.timer_ms == sw.timer_ms &&
               sp.elapsed_ms == sw.elapsed_ms && sp.start_time == sw.start_time && sp.end_time == sw.end_time &&
               sp.ascent_m == sw.ascent_m && sp.descent_m == sw.descent_m && sp.max_alt_m == sw.max_alt_m &&
               sp.min_alt_m == sw.min_alt_m && sp.avg_hr == sw.avg_hr && sp.max_hr == sw.max_hr);
        if (slices[k] == 100) assert(steps > 100);   /* about 80 KB of messages: many calls */
        if (slices[k] == (size_t)1 << 30) assert(steps == 1);
    }
    fitread_t *s;
    assert(fitread_begin("slice.fit", on_fit_rec, &whole, NULL, &s) == ESP_OK && fitread_step(s, 100) == FITREAD_MORE);   /* stopped halfway: released */
    fitread_cancel(s);
    fitread_cancel(NULL);
    assert(fitread_begin("missing.fit", NULL, NULL, NULL, &s) != ESP_OK && s == NULL);
    char b[512];
    snprintf(b, sizeof b, "%s/junk.fit", s_dir);   /* not a FIT file */
    FILE *f = __real_fopen(b, "w");
    fputs("this is not a FIT file at all\n", f);
    fclose(f);
    assert(fitread_begin("junk.fit", NULL, NULL, NULL, &s) == ESP_ERR_INVALID_ARG && s == NULL);
    assert(fitread_file("junk.fit", NULL, NULL, NULL) == ESP_ERR_INVALID_ARG);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    s_dir = argv[1];
    test_fitread_slices();
    write_gpx("ele.gpx", 3000, 1);
    write_gpx("flat.gpx", 500, 0);
    const size_t points[] = { 24, 100, 4000 };
    const size_t slices[] = { 1, 4096, 20000, (size_t)1 << 30 };
    for (const char *const *nm = (const char *[]){ "ele.gpx", "flat.gpx", "slice.fit", NULL }; *nm; nm++) {
        for (unsigned p = 0; p < 3; p++) {
            route_info_t whole;
            assert(route_scan(*nm, points[p], &whole) == 0 && whole.npoints > 100);
            for (unsigned k = 0; k < 4; k++) {
                route_info_t part;
                int steps;
                sliced(*nm, points[p], slices[k], &part, &steps);
                same(&whole, &part);
                if (k == 0) assert(steps > (**nm == 'e' ? 50 : 3));   /* a 4 KB slice really is many calls on a 330 KB / 22 KB file */
                if (k == 3) assert(steps == 1);
                route_info_free(&part);
            }
            route_info_free(&whole);
        }
    }
    {   /* an indoor ride (no positions) is not an error for a FIT file, whole or in slices */
        const fit_field_t flds[] = { { 253, 4, FIT_UINT32 }, { 3, 1, FIT_UINT8 } };
        const fit_mesg_t mesg = { 20, 2, flds };
        fit_writer_t w = {0};
        assert(fit_open(&w, "indoor.fit") == ESP_OK);
        for (int i = 0; i < 500; i++) {
            struct __attribute__((packed)) { uint32_t ts; uint8_t hr; } r = { FIT_TS(1800000000u + i), (uint8_t)(100 + i % 40) };
            assert(fit_write(&w, 0, &mesg, &r, sizeof r) == ESP_OK);
        }
        assert(fit_close(&w) == ESP_OK);
        route_info_t iw, ip;
        int st;
        assert(route_scan("indoor.fit", 24, &iw) == 0 && iw.is_fit && iw.npoints == 0 && iw.fit.records == 500);
        sliced("indoor.fit", 24, 300, &ip, &st);
        assert(st > 3);
        same(&iw, &ip);
        route_info_free(&iw);
        route_info_free(&ip);
    }
    /* a file without a track point: an error, the same as route_scan */
    char b[512];
    snprintf(b, sizeof b, "%s/empty.gpx", s_dir);
    FILE *f = __real_fopen(b, "w");
    fputs("<gpx></gpx>\n", f);
    fclose(f);
    route_info_t e;
    assert(route_scan("empty.gpx", 24, &e) != 0);
    route_scan_t *s = route_scan_begin("empty.gpx", 24);
    assert(s && route_scan_step(s, 1 << 20, &e) != 0 && e.x20 == NULL);
    assert(route_scan_begin("missing.gpx", 24) == NULL);           /* no such file */
    assert(route_scan_begin("ride.fit", 24) == NULL);               /* no such FIT file */
    assert(route_scan_begin("junk.fit", 24) == NULL);               /* not a FIT file */
    s = route_scan_begin("slice.fit", 24);                           /* a FIT stopped halfway: released too */
    assert(s && route_scan_step(s, 4096, &e) == ROUTE_SCAN_MORE);
    route_scan_cancel(s);
    s = route_scan_begin("ele.gpx", 24);                             /* stopped halfway: released, nothing to free by hand */
    assert(s && route_scan_step(s, 4096, &e) == ROUTE_SCAN_MORE);
    route_scan_cancel(s);
    route_scan_cancel(NULL);
    {   /* max_bytes 0 still advances: the loop ends */
        route_info_t z;
        s = route_scan_begin("ele.gpx", 24);
        int r, n = 0;
        while ((r = route_scan_step(s, 0, &z)) == ROUTE_SCAN_MORE) assert(++n < 1000);
        assert(r == 0);
        route_info_free(&z);
    }
    printf("PASS: route_scan_step equals route_scan for every slice size, errors and cancel\n");
    return 0;
}
