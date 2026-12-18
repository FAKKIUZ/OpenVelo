#!/usr/bin/env python3
"""Runs the map renderer and the town lookup (built with sanitizers) on a real and on damaged files.
Usage: fuzz.py MAPSHOT MAP TOWNS_WALK TOWNS   (only a sanitizer report or a crash is a failure)
SPDX-License-Identifier: GPL-3.0-or-later"""
import os
import random
import subprocess
import sys

shot, real_map, walk, real_towns = sys.argv[1:5]
env = dict(os.environ, ASAN_OPTIONS="exitcode=99:detect_leaks=0", UBSAN_OPTIONS="halt_on_error=1:exitcode=99")
random.seed(7)
bad = []


def run(cmd, what):
    r = subprocess.run(cmd, env=env, capture_output=True, timeout=60)
    if r.returncode not in (0, 1):
        bad.append((what, r.returncode, r.stderr.decode(errors="replace")[:3000]))
    return r.returncode


with open("/tmp/route.txt", "w") as f:
    for i in range(400):
        f.write(f"{45.69 + i * 0.0004} {9.66 + random.uniform(-0.002, 0.002)}\n")

counts = {0: 0, 1: 0}
for i in range(250):
    lat, lon = random.uniform(45.45, 46.12), random.uniform(9.38, 10.25)
    if i % 5 == 0:
        lat, lon = 45.6940, 9.6600
    code = run([shot, real_map, str(lat), str(lon), str(random.randint(10, 17)), random.choice(["light", "dark"]),
                "/tmp/o.ppm", "/tmp/route.txt", str(random.uniform(-180, 180))], f"real {i}")
    counts[code] = counts.get(code, 0) + 1
print("real map renders:", counts)

data = open(real_map, "rb").read()
counts = {}
for i in range(200):
    d = bytearray(data)
    for _ in range(40 if i < 60 else 200000):
        at = random.randrange(0 if i < 60 else 4096, 3000 if i < 60 else len(d))
        d[at] = random.randrange(256)
    if i % 17 == 0:
        del d[random.randrange(100, len(d)):]
    open("/tmp/bad.map", "wb").write(d)
    code = run([shot, "/tmp/bad.map", "45.6940", "9.6600", "16", "light", "/tmp/o.ppm", "-", "30"], f"damaged {i}")
    counts[code] = counts.get(code, 0) + 1
print("damaged map renders:", counts)

towns = open(real_towns, "rb").read()
counts = {}
for i in range(300):
    d = bytearray(towns)
    for _ in range(random.randint(1, 50)):
        d[random.randrange(len(d) if i % 2 else 200)] = random.randrange(256)
    if i % 7 == 0:
        del d[random.randrange(len(d)):]
    open("/tmp/bad.ovtowns", "wb").write(d)
    code = run([walk, "/tmp/bad.ovtowns", "/tmp/route.txt"], f"towns {i}")
    counts[code] = counts.get(code, 0) + 1
print("damaged town files:", counts)
print("FAILURES", len(bad))
for what, code, err in bad[:4]:
    print("==", what, "exit", code)
    print(err)
sys.exit(1 if bad else 0)
