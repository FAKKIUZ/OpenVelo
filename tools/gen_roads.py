#!/usr/bin/env python3
"""Road graph for "Torna alla traccia": OSM XML (highways) -> .ovroads, read by app/main/ov_router.c.
SPDX-License-Identifier: GPL-3.0-or-later
    gen_roads.py IN.osm OUT.ovroads

Little endian. Header: "OVRD", u16 version, u16 nx, u16 ny, u16 0, i32 lat0, lon0, dlat, dlon (microdegrees),
then nx*ny+1 u32 file offsets of the tiles (row major from the south west; equal offsets = empty tile).
Tile: u16 nnodes, u16 nedges, u32 nshape; (nnodes+1) x {u16 y, u16 x (from the tile corner), u16 first_edge};
nedges x {u16 to_tile, u16 to_node, u16 metres, u8 class, u8 nshape, u32 shape_index};
nshape x {i16 dlat, i16 dlon} (points between the two nodes, each a step from the previous one).
"""
import array
import math
import struct
import sys
import xml.etree.ElementTree as ET

DLAT, DLON = 20000, 30000                       # tile, microdegrees (about 2.2 x 2.3 km)
BIG, MID, ROAD, CYCLE, GRAVEL, PATH, STEPS = range(7)
UNPAVED = {"unpaved", "compacted", "fine_gravel", "gravel", "pebblestone", "ground", "dirt", "earth",
           "grass", "sand", "mud", "rock"}
SKIP = {"motorway", "motorway_link", "proposed", "construction", "razed", "abandoned", "platform", "raceway"}
MAX_SHAPE, MAX_STEP = 200, 30000


def road_class(highway, surface):
    if highway in ("trunk", "trunk_link", "primary", "primary_link"):
        return BIG
    if highway in ("secondary", "secondary_link", "tertiary", "tertiary_link"):
        return MID
    if highway == "cycleway":
        return CYCLE
    if highway == "steps":
        return STEPS
    if highway in ("path", "footway", "bridleway", "pedestrian"):
        return PATH
    if highway == "track" or surface in UNPAVED:
        return GRAVEL
    return ROAD


def parse(path):
    index, lat, lon, ways = {}, array.array("i"), array.array("i"), []
    for _, e in ET.iterparse(path):
        if e.tag == "node":
            index[int(e.get("id"))] = len(lat)
            lat.append(round(float(e.get("lat")) * 1e6))
            lon.append(round(float(e.get("lon")) * 1e6))
        elif e.tag == "way":
            t = {x.get("k"): x.get("v") for x in e.findall("tag")}
            h = t.get("highway")
            if (h and h not in SKIP and t.get("access") not in ("no", "private") and t.get("bicycle") != "no"
                    and t.get("motorroad") != "yes" and t.get("area") != "yes"):
                refs = [index[int(n.get("ref"))] for n in e.findall("nd") if int(n.get("ref")) in index]
                contraflow = t.get("oneway:bicycle") == "no" or t.get("cycleway", "").startswith("opposite")
                one = 0 if contraflow else {"yes": 1, "-1": -1}.get(t.get("oneway"), 1 if t.get("junction") == "roundabout" else 0)
                if len(refs) > 1:
                    ways.append((refs, road_class(h, t.get("surface")), one))
        if e.tag in ("node", "way", "relation"):
            e.clear()
    return lat, lon, ways


def metres(a_lat, a_lon, b_lat, b_lon):
    return math.hypot((a_lat - b_lat) * 0.11132, (a_lon - b_lon) * 0.11132 * math.cos(math.radians(a_lat / 1e6)))


def build(lat, lon, ways):
    """Returns the file bytes. Ways are cut where they meet; long pieces get extra nodes."""
    use = bytearray(len(lat))
    for refs, _, _ in ways:
        for n in refs:
            use[n] = min(2, use[n] + 1)
        use[refs[0]] = use[refs[-1]] = 2
    edges = []                                  # (from, to, [(lat, lon) between], metres, class, one)
    for refs, cls, one in ways:
        start, length, shape = refs[0], 0.0, []
        for p, q in zip(refs, refs[1:]):
            a, b = (lat[p], lon[p]), (lat[q], lon[q])
            steps = 1 + max(abs(b[0] - a[0]), abs(b[1] - a[1])) // MAX_STEP
            for k in range(1, steps):
                shape.append((a[0] + (b[0] - a[0]) * k // steps, a[1] + (b[1] - a[1]) * k // steps))
            length += metres(*a, *b)
            if use[q] < 2 and (len(shape) >= MAX_SHAPE - 1 or length > 2000):
                use[q] = 2
            if use[q] >= 2:
                if start != q:
                    edges.append((start, q, shape, length, cls, one))
                start, length, shape = q, 0.0, []
            else:
                shape.append(b)
    nodes = sorted({e[0] for e in edges} | {e[1] for e in edges})
    lat0 = min(lat[n] for n in nodes) // DLAT * DLAT
    lon0 = min(lon[n] for n in nodes) // DLON * DLON
    nx = (max(lon[n] for n in nodes) - lon0) // DLON + 1
    ny = (max(lat[n] for n in nodes) - lat0) // DLAT + 1
    assert nx * ny < 65535, "area too large"
    where, tiles = {}, [[] for _ in range(nx * ny)]
    for n in nodes:
        t = (lat[n] - lat0) // DLAT * nx + (lon[n] - lon0) // DLON
        where[n] = (t, len(tiles[t]))
        tiles[t].append(n)
    out = {n: [] for n in nodes}
    for a, b, shape, length, cls, one in edges:
        if one >= 0:
            out[a].append((b, shape, length, cls))
        if one <= 0:
            out[b].append((a, shape[::-1], length, cls))
    blobs = []
    for t, members in enumerate(tiles):
        if not members:
            blobs.append(b"")
            continue
        y0, x0 = lat0 + t // nx * DLAT, lon0 + t % nx * DLON
        nb, eb, sb, ne, ns = bytearray(), bytearray(), bytearray(), 0, 0
        for n in members:
            nb += struct.pack("<HHH", lat[n] - y0, lon[n] - x0, ne)
            for to, shape, length, cls in out[n]:
                eb += struct.pack("<HHHBBI", *where[to], min(65535, max(1, round(length))), cls, len(shape), ns)
                prev = (lat[n], lon[n])
                for p in shape:
                    sb += struct.pack("<hh", p[0] - prev[0], p[1] - prev[1])
                    prev = p
                ne += 1
                ns += len(shape)
        assert len(members) < 65535 and ne < 65535, "tile too dense"
        nb += struct.pack("<HHH", 0, 0, ne)
        blobs.append(struct.pack("<HHI", len(members), ne, ns) + nb + eb + sb)
    head = struct.pack("<4sHHHHiiii", b"OVRD", 1, nx, ny, 0, lat0, lon0, DLAT, DLON)
    offsets, at = [], len(head) + 4 * (len(blobs) + 1)
    for blob in blobs:
        offsets.append(at)
        at += len(blob)
    offsets.append(at)
    return head + struct.pack("<%dI" % len(offsets), *offsets) + b"".join(blobs)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    data = build(*parse(sys.argv[1]))
    with open(sys.argv[2], "wb") as f:
        f.write(data)
    print("%s: %.1f MB" % (sys.argv[2], len(data) / 1e6))
