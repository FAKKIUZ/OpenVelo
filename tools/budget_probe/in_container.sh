#!/bin/bash
# Runs inside the ESP-IDF container (see run.sh). /work is read-only except /work/build. SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
export IDF_COMPONENT_MANAGER=0
OUT=/work/build/budget
for v in stub platform lvgl radio qemu; do
    echo "== $v"
    d=$OUT/$v; mkdir -p "$d"
    python3 -B -I /work/tools/budget_probe/variant_sdkconfig.py /work/firmware/sdkconfig "$d/sdkconfig" "$v"
    src=/work/tools/budget_probe; [ "$v" = stub ] && src=/work/firmware
    PROBE_VARIANT=$v idf.py -C "$src" -B "$d/b" -D SDKCONFIG="$d/sdkconfig" build > "$d/build.log" 2>&1 || { tail -40 "$d/build.log"; exit 1; }
    elf=$(ls "$d"/b/*.elf)
    xtensa-esp32s3-elf-size -A "$elf" > "$d/sections.txt"
    PROBE_VARIANT=$v idf.py -C "$src" -B "$d/b" -D SDKCONFIG="$d/sdkconfig" size-components > "$d/components.txt" 2>&1
done
xtensa-esp32s3-elf-size -t "$OUT"/lvgl/b/esp-idf/lvgl9/liblvgl9.a > "$OUT/lvgl-prelink.txt"
xtensa-esp32s3-elf-nm -S --size-sort "$OUT"/lvgl/b/*.elf > "$OUT/lvgl/nm.txt"

# QEMU: assemble the flash image here (no esptool, no device), run until the probe says it is done
python3 -B -I /work/tools/budget_probe/flash_image.py "$OUT/qemu/b" "$OUT/qemu/flash.bin"
QEMU=$(ls /opt/esp/tools/qemu-xtensa/*/qemu/bin/qemu-system-xtensa)
log=$OUT/qemu/run.log; : > "$log"
timeout 180 "$QEMU" -nographic -no-reboot -machine esp32s3 -drive file="$OUT/qemu/flash.bin",if=mtd,format=raw -nic none > "$log" 2>&1 < /dev/null &
pid=$!
until grep -q 'PROBE done' "$log" || ! kill -0 $pid 2>/dev/null; do sleep 1; done
kill $pid 2>/dev/null || true
grep -q 'PROBE done' "$log" || { tail -40 "$log"; exit 1; }
grep '^PROBE' "$log"
