/* SPDX-License-Identifier: GPL-3.0-or-later
 * Session statistics on the deterministic simulator clock. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "stats.h"
#include "esp_timer.h"

int main(void)
{
    sim_clock_set_us(1000000);
    stats_init();
    stat_values_t v;
    stats_get(STAT_SPEED, &v);
    assert(!v.valid && v.samples == 0);

    stats_update(STAT_SPEED, 10.0f); sim_clock_advance_ms(1000);
    stats_update(STAT_SPEED, 20.0f); sim_clock_advance_ms(1000);
    stats_update(STAT_SPEED, 30.0f);
    stats_get(STAT_SPEED, &v);
    assert(v.valid && v.live && v.samples == 3);
    assert(v.cur == 30.0f && v.min == 10.0f && v.max == 30.0f);
    assert(v.avg >= v.min && v.avg <= v.max);

    /* paused: current value moves, min/max/avg stand still */
    stats_set_paused(true); assert(stats_paused());
    sim_clock_advance_ms(1000);
    stats_update(STAT_SPEED, 99.0f);
    stats_get(STAT_SPEED, &v);
    assert(v.cur == 99.0f && v.max == 30.0f);
    stats_set_paused(false);

    /* stale: "current" is no longer live after stale_ms */
    sim_clock_advance_ms(stats_info(STAT_SPEED)->stale_ms + 100);
    stats_get(STAT_SPEED, &v);
    assert(!v.live);

    char buf[16];
    stats_format(STAT_SPEED, 12.34f, true, buf, sizeof buf);  assert(!strcmp(buf, "12.3"));
    stats_format(STAT_SPEED, 12.34f, false, buf, sizeof buf); assert(!strcmp(buf, "--"));

    stats_reset();
    stats_get(STAT_SPEED, &v);
    assert(!v.valid && v.samples == 0);
    puts("PASS: stats min/max/avg bounds, pause, staleness, format, reset");
    return 0;
}
