#!/usr/bin/env python3
"""PNG screenshots of the ride screen in both themes, for review. SPDX-License-Identifier: GPL-3.0-or-later

    shots.py SIM_BINARY ROUTE.ovroute OUTDIR
"""
import os
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import server  # noqa: E402


def png(path, frames, scale=2, gap=16):
    w = len(frames) * 240 * scale + (len(frames) + 1) * gap
    h = 320 * scale + 2 * gap
    rows = [bytearray(b"\x70" * (w * 3)) for _ in range(h)]
    for n, f in enumerate(frames):
        for y in range(320):
            line = bytearray()
            for (v,) in struct.iter_unpack("<H", f[y * 480:(y + 1) * 480]):
                r, g, b = v >> 11, (v >> 5) & 63, v & 31
                line += bytes(((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2))) * scale
            x = (gap + n * (240 * scale + gap)) * 3
            for k in range(scale):
                rows[gap + y * scale + k][x:x + len(line)] = line

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    raw = b"".join(b"\0" + bytes(r) for r in rows)
    with open(path, "wb") as out:
        out.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                  + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def main(binary, route, out):
    os.makedirs(out, exist_ok=True)
    sim = server.Sim(binary, route)

    def run(seconds):
        for _ in range(seconds):
            sim.step([["s", 1000, 1]])

    def both():
        frames = []
        for mode in (1, 2):
            sim.step([["t", mode]])
            for _ in range(20):
                sim.step([["s", 100, 1]])
            frames.append(sim.step([])[1])
        return frames

    for _ in range(26):
        sim.step([["s", 1000, 10]])
    run(1)
    png(os.path.join(out, "ride.png"), both())
    sim.step([["k", 1]])
    run(1)
    png(os.path.join(out, "sensors.png"), both())
    sim.step([["k", 1]])
    run(1)
    png(os.path.join(out, "map.png"), both())
    sim.step([["g", 0]])
    sim.step([["w", 1]])
    run(1)
    png(os.path.join(out, "ride-alert.png"), both())
    sim.close()


if __name__ == "__main__":
    main(*sys.argv[1:4])
