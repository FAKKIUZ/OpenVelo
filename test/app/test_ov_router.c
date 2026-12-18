/* Routing on a small made-up road net (test_ov_router.py writes it). SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "ov_router.h"

#define LAT 45600000
#define LON 9800000

/* stands in for opening a file and routing on it: answers by call number and keeps the order */
static int answer[3], calls;
static char order[3][256];
static int fake(const char *path, void *ctx)
{
    (void)ctx;
    strcpy(order[calls], path);
    return answer[calls++];
}

static void each(const char *file)
{
    char paths[3][256] = { "", "/nonexistent", "" }, copy[256];
    snprintf(paths[0], 256, "%s", file);
    snprintf(copy, sizeof copy, "%s.2", file);
    FILE *in = fopen(file, "rb"), *out = fopen(copy, "wb");
    assert(in && out);
    for (int c; (c = fgetc(in)) != EOF;) fputc(c, out);
    fclose(in);
    fclose(out);
    strcpy(paths[2], copy);
    ov_pt_t here = { LAT + 10000, LON + 7700 }, away = { LAT + 900000, LON };
    int tried;
#define RUN(a, b, first, at) (calls = 0, answer[0] = a, answer[1] = b, ov_router_each(paths[0], 256, 3, at, first, fake, NULL, &tried))
    assert(RUN(5, 5, "", here) == 5 && tried == 1 && !strcmp(order[0], file));
    assert(RUN(5, 5, copy, here) == 5 && tried == 1 && !strcmp(order[0], copy));          /* the last good one first */
    assert(RUN(OV_ROUTER_NO_ROAD, 7, "", here) == 7 && tried == 2 && !strcmp(order[1], copy));
    assert(RUN(OV_ROUTER_NO_ROAD, OV_ROUTER_NO_ROAD, "", here) == OV_ROUTER_NO_ROAD && tried == 2);
    assert(RUN(OV_ROUTER_NO_WAY, OV_ROUTER_NO_ROAD, "", here) == OV_ROUTER_NO_WAY);
    assert(RUN(5, 5, "", away) == 0 && tried == 0);
#undef RUN
    remove(copy);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    assert(!ov_router_open("/nonexistent"));
    assert(ov_router_covers(argv[1], (ov_pt_t){ LAT + 10000, LON + 7700 }));
    assert(!ov_router_covers(argv[1], (ov_pt_t){ LAT + 900000, LON }));
    assert(!ov_router_covers(argv[1], (ov_pt_t){ LAT, LON - 900000 }));
    assert(!ov_router_covers("/nonexistent", (ov_pt_t){ LAT, LON }));
    each(argv[1]);
    ov_router_t *r = ov_router_open(argv[1]);
    assert(r);
    /* the track runs north on the western road; the rider is 600 m east, across two tiles of the net */
    ov_pt_t track[] = { { LAT, LON }, { LAT + 30000, LON } }, out[64];
    float len;
    int n = ov_router_back(r, (ov_pt_t){ LAT + 10000, LON + 7700 }, -1, track, 2, 0, out, 64, &len);
    assert(n >= 2);
    assert(out[0].lat == LAT + 10000 && out[0].lon == LON + 7700);
    assert(abs(out[n - 1].lon - LON) <= 300);                    /* ends on the track */
    assert(len > 550 && len < 620);
    /* heading east, away from it: still found */
    assert(ov_router_back(r, (ov_pt_t){ LAT + 10000, LON + 7700 }, 90, track, 2, 0, out, 64, &len) >= 2);
    /* out of reach of any road */
    assert(ov_router_back(r, (ov_pt_t){ LAT - 40000, LON }, -1, track, 2, 0, out, 64, &len) == OV_ROUTER_NO_ROAD);
    /* a track no road leads to */
    ov_pt_t far[] = { { LAT + 500000, LON }, { LAT + 510000, LON } };
    assert(ov_router_back(r, (ov_pt_t){ LAT + 10000, LON + 7700 }, -1, far, 2, 0, out, 64, &len) == OV_ROUTER_NO_WAY);
    /* few output points */
    n = ov_router_back(r, (ov_pt_t){ LAT + 10000, LON + 7700 }, -1, track, 2, 0, out, 2, &len);
    assert(n == 2);
    ov_router_close(r);
    puts("test_ov_router: ok");
    return 0;
}
