#!/bin/sh
# Sanitizer run of the map code in the IDF container (no network, no device).
# Usage: fuzz.sh DIR_WITH_bergamo-light.map_AND_comuni.ovtowns
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
podman run --rm --network=none --security-opt label=disable -v "$ROOT:/work" -v "$(cd "$1" && pwd):/data:ro" -w /work \
    --entrypoint sh docker.io/espressif/idf:v5.4.2 -c '
    set -e
    SAN="-fsanitize=address,undefined -fno-sanitize-recover=all -g"
    O=build/mapshot-san EXTRA="$SAN" test/app/mapshot/build.sh
    cc -std=gnu11 -O1 $SAN -Iapp/main test/app/mapshot/walk.c app/main/ov_towns.c -lm -o build/mapshot-san/walk
    python3 -B -I test/app/mapshot/fuzz.py build/mapshot-san/mapshot /data/bergamo-light.map build/mapshot-san/walk /data/comuni.ovtowns'
