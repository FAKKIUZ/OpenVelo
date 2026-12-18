#!/usr/bin/env python3
# Writes a copy of the demo route with elevations: flat, a 7 % climb from 25 % to 70 % of the length, flat again.
# usage: climb_route.py TRACK.txt OUT.gpx    SPDX-License-Identifier: GPL-3.0-or-later
import math, sys

pts = [tuple(map(float, l.split())) for l in open(sys.argv[1]) if l.strip()]
cum = [0.0]
for a, b in zip(pts, pts[1:]):
    dy = (b[0] - a[0]) * 111320
    dx = (b[1] - a[1]) * 111320 * math.cos(math.radians(a[0]))
    cum.append(cum[-1] + math.hypot(dx, dy))
start, end = cum[-1] * 0.25, cum[-1] * 0.7

def ele(d):
    return 100 + max(0.0, min(d, end) - start) * 0.07

with open(sys.argv[2], "w") as f:
    f.write('<?xml version="1.0"?><gpx version="1.1"><trk><name>salita-prova</name><trkseg>\n')
    for (la, lo), d in zip(pts, cum):
        f.write('<trkpt lat="%s" lon="%s"><ele>%.1f</ele></trkpt>\n' % (la, lo, ele(d)))
    f.write('</trkseg></trk></gpx>\n')
