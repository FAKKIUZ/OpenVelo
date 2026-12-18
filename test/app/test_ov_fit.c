/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "ov_fit.h"

int main(void)
{
    double cx, cy;
    int32_t base = 300000000 / 2;   /* any point; only the spans count */

    /* a single point: the highest zoom */
    assert(ov_fit_view(base, base, base, base, 188, 90, 12, 8, 17, &cx, &cy) == 17);
    assert(cx == base && cy == base);

    /* 100 px wide at zoom 17 = 800 px at zoom 20: fits 188 - 24 = 164 px at 17 */
    assert(ov_fit_view(base, base + 800, base, base + 100, 188, 90, 12, 8, 17, &cx, &cy) == 17);
    assert(cx == base + 400 && cy == base + 50);

    /* the height decides: 66 px free, 66 * 8 = 528 fits at 17, 529 does not */
    assert(ov_fit_view(base, base + 100, base, base + 528, 188, 90, 12, 8, 17, &cx, &cy) == 17);
    assert(ov_fit_view(base, base + 100, base, base + 529, 188, 90, 12, 8, 17, &cx, &cy) == 16);

    /* the width decides: 164 * 8 = 1312 */
    assert(ov_fit_view(base, base + 1312, base, base + 10, 188, 90, 12, 8, 17, &cx, &cy) == 17);
    assert(ov_fit_view(base, base + 1313, base, base + 10, 188, 90, 12, 8, 17, &cx, &cy) == 16);

    /* a very long track: not below zmin */
    assert(ov_fit_view(0, 200000000, 0, 100000000, 188, 90, 12, 8, 17, &cx, &cy) == 8);

    /* swapped corners, zmax above 20, tiny picture */
    assert(ov_fit_view(base + 800, base, base + 100, base, 188, 90, 12, 8, 17, &cx, &cy) == 17);
    assert(cx == base + 400);
    assert(ov_fit_view(base, base, base, base, 10, 10, 12, 8, 30, &cx, &cy) == 20);

    puts("fit: ok");
    return 0;
}
