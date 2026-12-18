/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "ov_ui.h"

bool ov_route_at(ovr_t *r, uint32_t d, ov_point_t *out)
{
    uint32_t lo = 0, hi = r->header.point_count - 1;
    while (hi - lo > 1) {                        /* distances never decrease */
        uint32_t mid = lo + (hi - lo) / 2;
        ov_point_t p;
        if (ovr_point(r, mid, &p) != OVR_OK) return false;
        if (p.distance_cm <= d) lo = mid; else hi = mid;
    }
    ov_point_t a, b;
    if (ovr_point(r, lo, &a) != OVR_OK || ovr_point(r, hi, &b) != OVR_OK) return false;
    uint32_t len = b.distance_cm - a.distance_cm;
    double t = d <= a.distance_cm || !len ? 0 : d >= b.distance_cm ? 1 : (double)(d - a.distance_cm) / len;
    out->lat = a.lat + (int32_t)(t * ((double)b.lat - a.lat));
    out->lon = a.lon + (int32_t)(t * ((double)b.lon - a.lon));
    out->distance_cm = a.distance_cm + (uint32_t)(t * len);
    if (a.elevation_cm == OV_ELE_UNKNOWN || b.elevation_cm == OV_ELE_UNKNOWN) out->elevation_cm = OV_ELE_UNKNOWN;
    else out->elevation_cm = a.elevation_cm + (int32_t)(t * ((double)b.elevation_cm - a.elevation_cm));
    return true;
}
