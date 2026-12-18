/* Origin: HighwayStar/c606-oss @ ec9f1ee6ef88bda847091ef94180399831e63f87, main/map_zoom.c
 * Copyright (C) Vitalii Tomin (HighwayStar) and contributors. GPL-3.0-or-later.
 * Modified by openvelo (fixed 100 m automatic zoom); see UPSTREAM.md. */
#include "map_zoom.h"
#include <math.h>

void map_zoom_init(map_zoom_state_t *s)
{
    *s = (map_zoom_state_t){ .zoom = MAP_ZOOM_NORMAL, .candidate = MAP_ZOOM_NORMAL,
                            .auto_was_enabled = true };
}

void map_zoom_manual(map_zoom_state_t *s, int zoom, uint32_t now_ms)
{
    if (zoom < MAP_ZOOM_MIN) zoom = MAP_ZOOM_MIN;
    if (zoom > MAP_ZOOM_MAX) zoom = MAP_ZOOM_MAX;
    s->zoom = s->candidate = zoom;
    s->candidate_since = s->manual_since = now_ms;
    s->manual = true;
}

uint8_t map_zoom_update(map_zoom_state_t *s, float speed, bool valid, bool enabled, uint32_t now)
{
    if (!enabled) {
        s->auto_was_enabled = false;
        s->candidate = s->zoom;
        return s->zoom;
    }
    if (!s->auto_was_enabled) {
        s->auto_was_enabled = true;
        s->manual = false;
        s->candidate = s->zoom;
    }
    if (s->manual) {
        if (now - s->manual_since < MAP_ZOOM_MANUAL_MS) return s->zoom;
        s->manual = false;
        s->candidate = s->zoom;
    }
    if (!valid || !isfinite(speed) || speed < 0) {
        s->candidate = s->zoom;
        return s->zoom;
    }
    /* openvelo: as the vendor firmware, 100 m scale whatever the speed; turns bring it to 50 m
     * (mapview_turn_zoom) and a manual zoom holds for MAP_ZOOM_MANUAL_MS. */
    uint8_t target = MAP_ZOOM_NORMAL;
    if (target != s->candidate) {
        s->candidate = target;
        s->candidate_since = now;
    } else if (target != s->zoom && now - s->candidate_since >= MAP_ZOOM_DWELL_MS) {
        s->zoom = target;
    }
    return s->zoom;
}
