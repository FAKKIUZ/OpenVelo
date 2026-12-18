#!/usr/bin/env python3
"""Writes the SYNTHETIC GPX of the preview (an invented loop-like track with two climbs). No real ride data.
SPDX-License-Identifier: GPL-3.0-or-later"""
import math
import sys

# (length m, gradient) pieces
PROFILE = [(1000, 0.0), (700, 0.04), (600, 0.08), (500, 0.055), (400, 0.10), (1800, -0.05), (900, 0.0),
           (500, 0.045), (800, 0.07), (1200, -0.046), (600, 0.0)]
STEP = 20.0


def main(path):
    lat, lon, ele, done = 45.0, 11.0, 150.0, 0.0
    total = sum(p[0] for p in PROFILE)
    out = ['<?xml version="1.0" encoding="UTF-8"?>', '<gpx version="1.1" creator="synthetic">',
           '<trk><name>anteprima</name><trkseg>']
    for length, grad in PROFILE:
        for _ in range(int(length / STEP)):
            out.append('<trkpt lat="%.6f" lon="%.6f"><ele>%.2f</ele></trkpt>' % (lat, lon, ele))
            t = done / total
            heading = 1.7 * math.pi * t + 0.7 * math.sin(14 * math.pi * t)
            lat += STEP * math.cos(heading) / 111195.0
            lon += STEP * math.sin(heading) / (111195.0 * math.cos(math.radians(lat)))
            ele += STEP * grad
            done += STEP
    out += ['</trkseg></trk>', '</gpx>', '']
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(out))


if __name__ == "__main__":
    main(sys.argv[1])
