/* openvelo: see units.h. SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <string.h>
#include "config.h"
#include "l10n.h"
#include "units.h"

static const struct { const char *metric, *imperial; double k; } k_unit[] = {
    { "km", "mi", 0.621371 }, { "km/h", "mph", 0.621371 }, { "m", "ft", 3.28084 }, { "m/h", "ft/h", 3.28084 },
};

static int find(const char *unit)
{
    if (!config_get()->imperial) return -1;
    for (int i = 0; i < (int)(sizeof k_unit / sizeof *k_unit); i++)
        if (!strcmp(unit, k_unit[i].metric)) return i;
    return -1;
}

double units_conv(const char *unit, double v)
{
    int i = find(unit);
    return i < 0 ? v : v * k_unit[i].k;
}

const char *units_label(const char *unit)
{
    int i = find(unit);
    return i < 0 ? unit : k_unit[i].imperial;
}

void units_far(char *out, size_t n, float metres, int decimals)
{
    snprintf(out, n, "%.*f %s", decimals, units_conv("km", metres / 1000.0), tr(units_label("km")));
}

void units_near(char *out, size_t n, float metres)
{
    snprintf(out, n, "%d %s", (int)(units_conv("m", metres) + 0.5), tr(units_label("m")));
}

int units_hour(int hour)
{
    return config_get()->clock12 ? (hour + 11) % 12 + 1 : hour;
}

void units_clock(char *out, size_t n, int hour, int min)
{
    snprintf(out, n, config_get()->clock12 ? "%d:%02d" : "%02d:%02d", units_hour(hour), min);
}
