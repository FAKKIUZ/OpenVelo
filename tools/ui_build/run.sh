#!/bin/sh
# Compile and size check of ui_engine for ESP32-S3. No network, no device, nothing flashed; sources read-only,
# output in build/ui/. Uses a copy of firmware/sdkconfig. SPDX-License-Identifier: GPL-3.0-or-later
set -eu
IMAGE=${IDF_IMAGE:-docker.io/espressif/idf:v5.4.2}
cd "$(dirname "$0")/../.."
[ -f build/deps/lvgl/lv_conf_template.h ] || { echo "LVGL missing: see tools/fetch_lvgl.sh" >&2; exit 1; }
tools/budget_probe/gen_lv_conf.sh
mkdir -p build/ui/conf
sed 's/^\(#define LV_FONT_MONTSERRAT_48\) .*/\1 0/' build/budget/conf/lv_conf.h > build/ui/conf/lv_conf.h
python3 -B -I tools/budget_probe/variant_sdkconfig.py firmware/sdkconfig build/ui/sdkconfig lvgl
podman run --rm --network=none --security-opt label=disable -v "$PWD:/work:ro" -v "$PWD/build:/work/build" "$IMAGE" bash -c '
    export IDF_COMPONENT_MANAGER=0
    idf() { idf.py -C /work/tools/ui_build -B /work/build/ui/b -D SDKCONFIG=/work/build/ui/sdkconfig "$@"; }
    idf build > /work/build/ui/build.log 2>&1 || { grep -m30 -E "error|Error" /work/build/ui/build.log; exit 1; }
    grep -c "warning:" /work/build/ui/build.log || true
    idf size > /work/build/ui/size.txt 2>&1
    idf size-files > /work/build/ui/files.txt 2>&1
    cd /work/build/ui/b && xtensa-esp32s3-elf-nm -S --size-sort -t d *.elf | grep -iE " [bd] " | tail -25'
cat build/ui/size.txt
grep -E "ov_|cJSON|ovroute|ovutil|route_at|datasource" build/ui/files.txt
