#!/usr/bin/env python3
"""OSM XML with admin_level=8 relations (and their ways and nodes) -> .ovtowns file.

Usage: ovtowns.py IN.osm OUT.ovtowns SOUTH WEST NORTH EAST
Format, little endian: "OVTN", u16 version=1, u16 towns; per town: i32 south, west, north, east (microdegrees),
char name[40] (ASCII, NUL padded), u16 rings; per ring: u16 points, then points x (i32 lat, i32 lon).
Holes are just more rings (even-odd rule). Data (c) OpenStreetMap contributors, ODbL.
SPDX-License-Identifier: GPL-3.0-or-later
"""
import math
import struct
import sys
import unicodedata
import xml.etree.ElementTree as ET

TOLERANCE_M = 10.0


def ascii_name(name):
    text = unicodedata.normalize("NFKD", name.replace("’", "'"))
    return text.encode("ascii", "ignore").decode()[:39]


def rings_of(ways):
    """Joins way node lists end to end into closed rings; None when one stays open."""
    left, rings = [list(w) for w in ways], []
    while left:
        ring = left.pop()
        while ring[0] != ring[-1]:
            for i, way in enumerate(left):
                if ring[-1] in (way[0], way[-1]):
                    ring += (way if way[0] == ring[-1] else way[::-1])[1:]
                    del left[i]
                    break
            else:
                return None
        rings.append(ring)
    return rings


def simplify(points, tolerance):
    """Douglas-Peucker on (lat, lon) microdegrees."""
    if len(points) < 3:
        return points
    k = math.cos(math.radians(points[0][0] / 1e6))
    xy = [(lon * k * 0.11132, lat * 0.11132) for lat, lon in points]
    keep, stack = {0, len(points) - 1}, [(0, len(points) - 1)]
    while stack:
        a, b = stack.pop()
        (ax, ay), (bx, by) = xy[a], xy[b]
        dx, dy = bx - ax, by - ay
        length = dx * dx + dy * dy
        worst, at = 0.0, None
        for i in range(a + 1, b):
            px, py = xy[i]
            t = max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / length)) if length else 0.0
            d = math.hypot(px - ax - t * dx, py - ay - t * dy)
            if d > worst:
                worst, at = d, i
        if at is not None and worst > tolerance:
            keep.add(at)
            stack += [(a, at), (at, b)]
    return [points[i] for i in sorted(keep)]


def pack(towns):
    """towns: [(name, [ring of (lat, lon) microdegrees])] -> file bytes."""
    out = bytearray(struct.pack("<4sHH", b"OVTN", 1, len(towns)))
    for name, rings in towns:
        lats = [p[0] for r in rings for p in r]
        lons = [p[1] for r in rings for p in r]
        out += struct.pack("<4i40sH", min(lats), min(lons), max(lats), max(lons), ascii_name(name).encode(), len(rings))
        for ring in rings:
            out += struct.pack("<H", len(ring))
            for point in ring:
                out += struct.pack("<2i", *point)
    return bytes(out)


def main(argv):
    src, dst = argv[1], argv[2]
    south, west, north, east = (float(v) * 1e6 for v in argv[3:7])
    nodes, ways, towns, skipped = {}, {}, [], []
    for _, el in ET.iterparse(src):
        if el.tag == "node":
            nodes[el.get("id")] = (round(float(el.get("lat")) * 1e6), round(float(el.get("lon")) * 1e6))
        elif el.tag == "way":
            ways[el.get("id")] = [n.get("ref") for n in el.findall("nd")]
        elif el.tag == "relation":
            tags = {t.get("k"): t.get("v") for t in el.findall("tag")}
            if tags.get("boundary") != "administrative" or tags.get("admin_level") != "8" or "name" not in tags:
                continue
            refs = [m.get("ref") for m in el.findall("member") if m.get("type") == "way"]
            rings = rings_of([ways[r] for r in refs]) if refs and all(r in ways for r in refs) else None
            if not rings or any(n not in nodes for r in rings for n in r):
                skipped.append(tags["name"])
                continue
            rings = [simplify([nodes[n] for n in r], TOLERANCE_M) for r in rings]
            lats = [p[0] for r in rings for p in r]
            lons = [p[1] for r in rings for p in r]
            if max(lats) < south or min(lats) > north or max(lons) < west or min(lons) > east:
                continue
            if any(len(r) > 65535 for r in rings):
                skipped.append(tags["name"])
                continue
            towns.append((tags["name"], rings))
        else:
            continue
        el.clear()
    data = pack(sorted(towns))
    with open(dst, "wb") as f:
        f.write(data)
    print(f"towns {len(towns)}, incomplete {len(skipped)}, bytes {len(data)}")


if __name__ == "__main__":
    main(sys.argv)
