#!/usr/bin/env python3
"""Every tag the firmware draws must be in tools/maps/tag-openvelo.xml, or it is missing from the maps we build.
SPDX-License-Identifier: GPL-3.0-or-later"""
import pathlib
import re
import xml.etree.ElementTree as ET

root = pathlib.Path(__file__).resolve().parents[2]
ns = "{http://mapsforge.org/tag-mapping}"
have = {"pois": set(), "ways": set()}
for group in ET.parse(root / "tools/maps/tag-openvelo.xml").getroot():
    kind = group.tag.removeprefix(ns)
    for t in group.iter(ns + "osm-tag"):
        if kind in have and t.get("enabled") != "false":
            have[kind].add(f"{t.get('key')}={t.get('value')}")

src = (root / "app/main/mapview.c").read_text(encoding="utf-8")
styles = src.split("static const style_t k_styles[] = {", 1)[1].split("\n};", 1)[0]
never = re.search(r"#define LAYERS_NEVER +\((.*)\)", src).group(1)
never = set(re.findall(r"L_[A-Z_]+", never))
ways, unused = set(), set()
for line in styles.splitlines():
    tag = re.search(r'"([a-z_:]+=[a-z_]+)"', line)
    if not tag:
        continue
    if set(re.findall(r"\bL_[A-Z_]+", line)) & never or "nature_reserve" in line:   # the reserve has a style that draws nothing
        unused.add(tag.group(1))
    else:
        ways.add(tag.group(1))
poi_code = src.split("static void poi_cb(", 1)[1].split("\n}", 1)[0]
pois = set(re.findall(r'"((?:amenity|shop|railway|tourism)=[a-z_]+)"', poi_code))
pois |= {"place=" + v for v in ("city", "town", "village", "hamlet", "suburb")}                    # names, to come
surfaces = set()
for name in ("unpaved", "paved"):
    body = re.search(name + r"\[\] = \{(.*?)NULL", src, re.S).group(1)
    surfaces |= {"surface=" + v for v in re.findall(r'"([a-z_]+)"', body)}

extra = sorted(unused & have["ways"])
assert not extra, "in tag-openvelo.xml but never drawn: " + ", ".join(extra)
assert len(ways) > 30 and len(pois) > 18 and len(surfaces) > 10, "mapview.c changed shape: fix this test"
missing = sorted((ways | surfaces) - have["ways"]) + sorted(pois - have["pois"])
assert not missing, "not in tag-openvelo.xml: " + ", ".join(missing)
print("ok map tags")
