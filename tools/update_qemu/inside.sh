# Runs inside the ESP-IDF container; started by run.sh. Three small applications share the flash: A in ota_0 installs
# whatever is in "staging" over itself, B is a new version, C sits in ota_1 where a CC700 Pro has the original firmware.
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
. "$IDF_PATH/export.sh" >/dev/null 2>&1
export IDF_COMPONENT_MANAGER=0
cp -r /work/tools/update_qemu/proj /tmp/proj
cp /work/app/main/ov_update_write.[ch] /work/app/main/ov_update_flash.[ch] /work/app/main/linker.lf /tmp/proj/main/
for w in 1 2 3; do
    WHO=$w idf.py -C /tmp/proj -B /tmp/b$w -D SDKCONFIG=/tmp/sdk$w -D IDF_TARGET=esp32s3 build > /out/build$w.log 2>&1 ||
        { grep -iE -m20 error /out/build$w.log; exit 1; }
    cp /tmp/b$w/selfupd.bin /out/app$w.bin
done
cp /tmp/b1/bootloader/bootloader.bin /tmp/b1/partition_table/partition-table.bin /out/
python3 -I /work/tools/update_qemu/scenarios.py /out
