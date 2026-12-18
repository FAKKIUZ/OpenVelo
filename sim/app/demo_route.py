#!/usr/bin/env python3
"""Demo track along real streets of an OSM XML extract, between two points. SPDX-License-Identifier: GPL-3.0-or-later
    demo_route.py ROADS.osm OUT.txt LAT1 LON1 LAT2 LON2 [LAT3 LON3 ...]
"""
import heapq
import math
import sys
import xml.etree.ElementTree as ET

osm, out = sys.argv[1], sys.argv[2]
via = [(float(a), float(b)) for a, b in zip(sys.argv[3::2], sys.argv[4::2])]
south, north = min(p[0] for p in via) - 0.01, max(p[0] for p in via) + 0.01
west, east = min(p[1] for p in via) - 0.01, max(p[1] for p in via) + 0.01
ROADS = {"primary", "secondary", "tertiary", "unclassified", "residential", "living_street", "service", "cycleway"}

nodes, graph = {}, {}


def dist(a, b):
    return math.hypot((a[0] - b[0]) * 111320, (a[1] - b[1]) * 111320 * math.cos(math.radians(a[0])))


for _, el in ET.iterparse(osm):
    if el.tag == "node":
        lat, lon = float(el.get("lat")), float(el.get("lon"))
        if south < lat < north and west < lon < east:
            nodes[el.get("id")] = (lat, lon)
    elif el.tag == "way":
        if any(t.get("k") == "highway" and t.get("v") in ROADS for t in el.findall("tag")):
            ids = [n.get("ref") for n in el.findall("nd")]
            for a, b in zip(ids, ids[1:]):
                if a in nodes and b in nodes:
                    graph.setdefault(a, []).append(b)
                    graph.setdefault(b, []).append(a)
    if el.tag in ("node", "way", "relation"):
        el.clear()


def nearest(p):
    return min(graph, key=lambda i: dist(nodes[i], p))


def path(a, b):
    best, back, todo = {a: 0}, {}, [(0, a)]
    while todo:
        d, i = heapq.heappop(todo)
        if i == b:
            break
        for j in graph[i]:
            n = d + dist(nodes[i], nodes[j])
            if n < best.get(j, 1e18):
                best[j], back[j] = n, i
                heapq.heappush(todo, (n, j))
    line = [b]
    while line[-1] != a:
        line.append(back[line[-1]])
    return line[::-1]


stops = [nearest(p) for p in via]
line = [stops[0]]
for a, b in zip(stops, stops[1:]):
    line += path(a, b)[1:]
with open(out, "w") as f:
    for i in line:
        f.write("%.6f %.6f\n" % nodes[i])
print("%d points, %.1f km" % (len(line), sum(dist(nodes[a], nodes[b]) for a, b in zip(line, line[1:])) / 1000))
