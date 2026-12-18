#!/usr/bin/env bash
# Build one OpenVelo map tile (.map) from an OpenStreetMap extract.
# Usage: tools/maps/build_map.sh <extract.osm.pbf> <name> <south> <west> <north> <east> [style]
#   style: openvelo (default) | openvelo-light | openvelo-viaggio  (tools/maps/tag-<style>.xml)
# Needs (not downloaded by this script): java, Osmosis (OSMOSIS_HOME) and the
# Mapsforge map-writer plugin in ~/.openstreetmap/osmosis/plugins/.
# SPDX-License-Identifier: GPL-3.0-or-later
# Output: $OUT/<name>.map (default OUT=./out). Map data (c) OpenStreetMap contributors, ODbL.
set -euo pipefail
[ $# -ge 6 ] || { sed -n 2,6p "$0"; exit 2; }
in=$1 name=$2 s=$3 w=$4 n=$5 e=$6 style=${7:-openvelo}
here=$(cd "$(dirname "$0")" && pwd)
osmosis=${OSMOSIS_HOME:-$HOME/.cache/openvelo-maps/osmosis/osmosis-0.49.2}/bin/osmosis
tags=$here/tag-$style.xml
out=${OUT:-./out}
[ -f "$in" ] && [ -x "$osmosis" ] && [ -f "$tags" ] || { echo "missing input, osmosis or style" >&2; exit 1; }
mkdir -p "$out"
tmp=$out/$name.map.part
# a way is kept whole if it touches the box, so tiles overlap a little at the edges.
# Roads not built yet are dropped here: with bicycle=designated they would be drawn as cycle paths.
JAVACMD_OPTIONS="${JAVACMD_OPTIONS:--Xmx3g}" "$osmosis" \
  --rb file="$in" \
  --tf reject-ways highway=construction,proposed \
  --bounding-box top="$n" left="$w" bottom="$s" right="$e" completeWays=yes \
  --mw file="$tmp" type=hd bbox="$s,$w,$n,$e" \
       zoom-interval-conf=5,0,7,10,8,11,14,12,21 \
       tag-conf-file="$tags" comment="OpenVelo $style, OpenStreetMap contributors (ODbL)"
mv "$tmp" "$out/$name.map"
ls -l "$out/$name.map"
