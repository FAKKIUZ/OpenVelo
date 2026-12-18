/* Test tool: reads profiles ("n" then n lines "distance_cm elevation_cm") from stdin, prints the climbs of each.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <stdlib.h>
#include "ovclimb.h"

int main(void)
{
    size_t n;
    while (scanf("%zu", &n) == 1) {
        uint32_t *d = malloc((n + 1) * sizeof *d);
        int32_t *e = malloc((n + 1) * sizeof *e);
        ovr_climb_t c[512];
        for (size_t i = 0; i < n; i++) if (scanf("%u %d", &d[i], &e[i]) != 2) return 1;
        size_t size = ovclimb_work_size(d, n);
        void *work = malloc(size);                   /* exact size: the sanitizers see an overrun */
        int count = ovclimb_detect(d, e, n, work, size, c, 512);
        free(work);
        printf("%d\n", count);
        for (int i = 0; i < count; i++)
            printf("%u %u %u %d %d %u\n", c[i].start_distance_cm, c[i].end_distance_cm, c[i].ascent_cm,
                   c[i].average_gradient, c[i].maximum_gradient, c[i].category);
        free(d);
        free(e);
    }
    return 0;
}
