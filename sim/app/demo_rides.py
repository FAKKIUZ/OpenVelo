#!/usr/bin/env python3
# Writes a few synthetic rides (FIT) for the simulator's history, from the demo track.
# usage: demo_rides.py TRACK.txt RIDES_DIR    SPDX-License-Identifier: GPL-3.0-or-later
import datetime, math, os, struct, sys

FIT_EPOCH = 631065600
ENUM, U8, U16, U32, S32, STR = 0x00, 0x02, 0x84, 0x86, 0x85, 0x07
FMT = {ENUM: "B", U8: "B", U16: "H", U32: "I", S32: "i"}


def definition(local, number, fields):
    out = struct.pack("<BBBHB", 0x40 | local, 0, 0, number, len(fields))
    return out + b"".join(struct.pack("<BBB", n, s, t) for n, s, t in fields)


def data(local, fields, values):
    out = bytes([local])
    for (_, size, kind), v in zip(fields, values):
        out += v.encode()[:size - 1].ljust(size, b"\0") if kind == STR else struct.pack("<" + FMT[kind], v)
    return out


def ride(path, track, start, activity, laps, kmh, hr0):
    sport = [(0, 1, ENUM), (1, 1, ENUM), (3, 16, STR)]
    rec = [(253, 4, U32), (0, 4, S32), (1, 4, S32), (2, 2, U16), (5, 4, U32), (6, 2, U16), (3, 1, U8)]
    ses = [(253, 4, U32), (2, 4, U32), (7, 4, U32), (8, 4, U32), (9, 4, U32), (11, 2, U16), (14, 2, U16), (22, 2, U16)]
    body = definition(0, 12, sport) + data(0, sport, [2, 0, activity]) + definition(1, 20, rec)
    t, dist, up, last = start - FIT_EPOCH, 0.0, 0.0, None
    points = (track + track[::-1]) * laps
    for i, (lat, lon) in enumerate(points):
        if last:
            step = math.hypot((lat - last[0]) * 111320, (lon - last[1]) * 111320 * math.cos(math.radians(lat)))
            dist += step
            t += max(1, round(step / (kmh / 3.6)))
        alt = 150 + 40 * math.sin(i / 40.0)
        up += max(0.0, alt - (150 + 40 * math.sin((i - 1) / 40.0))) if i else 0
        hr = int(hr0 + 28 * math.sin(i / 55.0) + 8 * math.sin(i / 9.0))
        body += data(1, rec, [t, int(lat / 180 * 2 ** 31), int(lon / 180 * 2 ** 31), int((alt + 500) * 5),
                              int(dist * 100), int(kmh / 3.6 * 1000), hr])
        last = (lat, lon)
    took = t - (start - FIT_EPOCH)
    body += definition(2, 18, ses) + data(2, ses, [t, start - FIT_EPOCH, took * 1000, took * 1000, int(dist * 100),
                                                   int(dist / 1000 * 24), int(kmh / 3.6 * 1000), int(up)])
    with open(path, "wb") as f:
        f.write(struct.pack("<BBHI4sH", 14, 0x20, 2140, len(body), b".FIT", 0) + body)


track = [tuple(map(float, l.split())) for l in open(sys.argv[1]) if l.strip()]
os.makedirs(sys.argv[2], exist_ok=True)
today = datetime.datetime.now().replace(hour=8, minute=15, second=0, microsecond=0)
for days, activity, laps, kmh, hr in ((0, "Gravel", 6, 19, 142), (1, "Strada", 12, 27, 150), (6, "MTB", 4, 14, 156)):
    when = today - datetime.timedelta(days=days)
    ride(os.path.join(sys.argv[2], when.strftime("%Y%m%d-%H%M%S.fit")), track, int(when.timestamp()), activity, laps, kmh, hr)
