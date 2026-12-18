#!/bin/sh
# Tests the protocol on the PC and builds the RAM program in the existing container (no network, no device).
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
cd "$(dirname "$0")"
ROOT=$(cd ../.. && pwd)
OUT="$ROOT/build/emmc_reader"
mkdir -p "$OUT"
cc -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -Imain -o "$OUT/fake_device" fake_device.c main/proto.c
python3 -B -I test_dump.py "$OUT/fake_device"
podman run --rm --network=none --security-opt label=disable -v "$ROOT:/work:ro" -v "$OUT:/out" -w /tmp \
  --entrypoint bash docker.io/espressif/idf:v5.4.2 -c '
  . $IDF_PATH/export.sh >/dev/null 2>&1
  cp -r /work/tools/emmc_reader /tmp/p && cd /tmp/p && rm -f sdkconfig
  idf.py -B /out/b build > /out/build.log 2>&1 || { grep -E "error|Error" /out/build.log | head -20; exit 1; }
  cp sdkconfig /out/sdkconfig
  echo "warnings: $(grep -c "warning:" /out/build.log)"
  esptool.py --chip esp32s3 image_info --version 2 /out/b/emmc_reader.bin | grep -aE "Segment|IRAM|DRAM|DROM|IROM|0x|Checksum|Hash"
  echo "--- flash/card write symbols in the program:"
  xtensa-esp32s3-elf-nm /out/b/emmc_reader.elf | grep -iE " [tTwW] .*(esp_flash_(write|erase)|spi_flash_(write|erase)|bootloader_flash|esp_rom_spiflash_(write|erase|unlock)|sdmmc_(write|erase)|sdmmc_mmc_(trim|discard|sanitize))" || echo none
'
