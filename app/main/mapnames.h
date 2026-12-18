/* Street names on the map, written along the road. SPDX-License-Identifier: GPL-3.0-or-later
 * Collect during a render (begin / point... per way), then draw once on top. Single render task only. */
#pragma once
#include <stddef.h>
#include <stdint.h>

/* UTF-8 to the ASCII of the built-in fonts, stops at '\r'; "" for a script we cannot write. See mapfold.inc. */
void mapnames_fold(char *dst, const char *src, size_t size);

void mapnames_reset(int w, int h);
void mapnames_begin(const char *name);         /* UTF-8; NULL or "" = ignore the following points */
void mapnames_point(float x, float y);         /* screen coordinates */
/* A town or hamlet at screen (x, y), written level and centred on it. rank: 0 city, 1 town, 2 village (capitals), 3 suburb,
 * 4 hamlet; where two names meet the lower rank wins. Drawn by mapnames_draw, before the street names. */
#define MAPNAMES_SMALL 3
void mapnames_place(float x, float y, const char *name, int rank);
/* Pixels whose priority is >= `keep` (the route) are never covered; the centre (position marker) stays free. */
void mapnames_draw(uint16_t *buf, const uint8_t *prio, uint8_t keep, uint16_t text, uint16_t halo);
/* A name written whole in a box, at once, top-left (x, y) of the box; for points of interest (waypoints). */
void mapnames_label(uint16_t *buf, uint8_t *prio, int x, int y, const char *text, uint16_t fill, uint16_t edge, uint16_t ink,
                    uint8_t mark);   /* prio of the box set to `mark`, so later names keep off it */
