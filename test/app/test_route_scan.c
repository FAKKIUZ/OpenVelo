/* Host test: route_scan_step gives the same summary as route_scan, whatever the slice size. SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/semphr.h"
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
    assert(a->npoints == b->npoints && a->n == b->n && a->has_ele == b->has_ele && !a->is_fit && !b->is_fit);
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

int main(int argc, char **argv)
{
    assert(argc == 2);
    s_dir = argv[1];
    write_gpx("ele.gpx", 3000, 1);
    write_gpx("flat.gpx", 500, 0);
    const size_t points[] = { 24, 100, 4000 };
    const size_t slices[] = { 1, 4096, 20000, (size_t)1 << 30 };
    for (const char *const *nm = (const char *[]){ "ele.gpx", "flat.gpx", NULL }; *nm; nm++) {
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
    assert(route_scan_begin("ride.fit", 24) == NULL);               /* FIT: use route_scan */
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
