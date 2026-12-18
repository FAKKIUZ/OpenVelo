/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "ov_back.h"

int main(void)
{
    float lo, hi;
    ov_back_window(0, &lo, &hi);                        /* start of the route: nothing behind */
    assert(lo == 0 && hi == OV_BACK_SKIP_M);
    ov_back_window(200, &lo, &hi);                      /* less than the limit behind */
    assert(lo == 0 && hi == 200 + OV_BACK_SKIP_M);
    ov_back_window(5000, &lo, &hi);
    assert(lo == 5000 - OV_BACK_BEHIND_M && hi == 5000 + OV_BACK_SKIP_M);
    puts("back: ok");
    return 0;
}
