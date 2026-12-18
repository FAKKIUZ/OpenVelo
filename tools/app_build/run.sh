#!/bin/sh
# Build of app/ (c606-oss base) for the CC700 Pro. No network, no device, nothing flashed; sources read-only, output in
# build/app/. SPDX-License-Identifier: GPL-3.0-or-later
set -eu
IMAGE=${IDF_IMAGE:-docker.io/espressif/idf:v5.4.2}
cd "$(dirname "$0")/../.."
[ -f build/deps/lvgl/Kconfig ] || { echo "LVGL missing: see tools/fetch_lvgl.sh" >&2; exit 1; }
mkdir -p build/app
rm -f build/app/sdkconfig
podman run --rm --network=none --security-opt label=disable -v "$PWD:/work:ro" -v "$PWD/build:/work/build" "$IMAGE" bash -c '
    . "$IDF_PATH/export.sh" >/dev/null 2>&1
    export IDF_COMPONENT_MANAGER=0
    idf() { idf.py -C /work/app -B /work/build/app/b -D SDKCONFIG=/work/build/app/sdkconfig -D BOARD=cc700pro "$@"; }
    idf build > /work/build/app/build.log 2>&1 || { grep -m30 -iE "error" /work/build/app/build.log; exit 1; }
    echo "warnings: $(grep -c "warning:" /work/build/app/build.log || true)"
    idf size > /work/build/app/size.txt 2>&1'
grep -m1 "binary size" build/app/build.log
cat build/app/size.txt
