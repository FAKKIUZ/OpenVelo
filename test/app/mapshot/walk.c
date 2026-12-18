/* PC tool: runs ov_towns over "lat lon" lines (used by fuzz.py). SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <stdlib.h>
#include "ov_towns.h"

int main(int argc, char **argv)
{
    if (argc < 3) return 2;
    FILE *f = fopen(argv[1], "rb");
    if (!f || fseek(f, 0, SEEK_END)) return 2;
    long n = ftell(f);
    rewind(f);
    void *b = malloc(n > 0 ? (size_t)n : 1);        /* exact size, so an overrun is seen */
    if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) return 2;
    ov_towns_t t;
    if (!ov_towns_open(&t, b, (size_t)n)) return 1;
    ov_town_state_t s = { 0 };
    FILE *r = fopen(argv[2], "r");
    double lat, lon;
    while (r && fscanf(r, "%lf %lf", &lat, &lon) == 2) {
        const char *x = ov_towns_update(&t, &s, (int32_t)(lat * 1e6), (int32_t)(lon * 1e6));
        if (x) puts(x);
    }
    return 0;
}
