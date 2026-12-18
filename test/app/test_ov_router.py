#!/usr/bin/env python3
"""Builds a small road net with tools/gen_roads.py and runs the C test on it. SPDX-License-Identifier: GPL-3.0-or-later
    test_ov_router.py TEST_BINARY OUT_DIR
"""
import array
import os
import subprocess
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools"))
import gen_roads  # noqa: E402

LAT, LON = 45600000, 9800000
# a north-south road (the track follows it) and an eastward one leaving it at LAT+10000
points = [(LAT, LON), (LAT + 10000, LON), (LAT + 30000, LON),
          (LAT + 10000, LON + 4000), (LAT + 10000, LON + 40000)]
lat = array.array("i", (p[0] for p in points))
lon = array.array("i", (p[1] for p in points))
path = os.path.join(sys.argv[2], "test.ovroads")
with open(path, "wb") as f:
    f.write(gen_roads.build(lat, lon, [([0, 1, 2], gen_roads.ROAD, 0), ([1, 3, 4], gen_roads.ROAD, 0)]))
sys.exit(subprocess.call([sys.argv[1], path]))
