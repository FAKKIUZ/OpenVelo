#!/usr/bin/env python3
"""C climb detection against tools/ovroute.py on synthetic profiles. Usage: test_climb_c.py CLIMBDUMP
SPDX-License-Identifier: GPL-3.0-or-later"""
import glob
import os
import random
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import ovroute  # noqa: E402


def random_profile(rng):
    dist, ele = [0], [rng.randrange(-40000, 300000)]
    step = rng.choice((300, 1000, 2500, 20000))            # largest spacing, cm
    grade = 0.0
    length = rng.randrange(50000, 3000000)
    while dist[-1] < length and len(dist) < 1500:
        if rng.random() < 0.05:
            grade = rng.uniform(-0.12, 0.14)
        d = 0 if rng.random() < 0.02 else rng.randrange(1, step)
        dist.append(dist[-1] + d)
        ele.append(ele[-1] + int(d * grade) + rng.randrange(-60, 61))
    for _ in range(rng.choice((0, 0, 3))):                  # unknown elevation
        ele[rng.randrange(len(ele))] = ovroute.ELE_UNKNOWN
    return dist, ele


def fixtures():
    for path in sorted(glob.glob(os.path.join(ROOT, "test/fixtures/route/*.gpx"))):
        with open(path, "rb") as f:
            try:
                segments = ovroute.densify(ovroute.parse_gpx(f.read())[0])
            except ovroute.RouteError:
                continue
        for seg in segments:
            ovroute.interpolate(seg)
            yield [p[2] for p in seg], [p[3] for p in seg]


def main(tool):
    rng = random.Random(1)
    params = ovroute.make_climb_params()
    profiles = list(fixtures()) + [random_profile(rng) for _ in range(400)]
    text = "".join("%d\n%s" % (len(d), "".join("%d %d\n" % p for p in zip(d, e))) for d, e in profiles)
    out = iter(subprocess.run([tool], input=text, capture_output=True, text=True, check=True).stdout.splitlines())
    climbs = 0
    for number, (dist, ele) in enumerate(profiles):
        want = [(c["start_cm"], c["end_cm"], c["ascent"], c["average"], c["maximum"], c["category"])
                for c in ovroute.detect_climbs(dist, ele, params)]
        got = [tuple(map(int, next(out).split())) for _ in range(int(next(out)))]
        if got != want:
            sys.exit("profile %d differs:\n  C      %s\n  Python %s" % (number, got, want))
        climbs += len(want)
    if climbs < 200:
        sys.exit("too few climbs to mean anything: %d" % climbs)
    print("test_climb_c: ok (%d profiles, %d climbs, equal)" % (len(profiles), climbs))


if __name__ == "__main__":
    main(sys.argv[1])
