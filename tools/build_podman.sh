#!/bin/sh
# Builds the firmware in the ESP-IDF container. BUILD ONLY: no device is passed through to the container,
# and no flash, erase or monitor command is run. SPDX-License-Identifier: GPL-3.0-or-later
set -eu
IMAGE=${IDF_IMAGE:-docker.io/espressif/idf:v5.4.2}
cd "$(dirname "$0")/.."
mkdir -p build/firmware
podman run --rm --security-opt label=disable \
    -v "$PWD:/work" -w /work/firmware "$IMAGE" \
    bash -c 'idf.py -B /work/build/firmware set-target esp32s3 >/dev/null && idf.py -B /work/build/firmware build'
# the build alone does not show what the linker kept
python3 -B -I tools/check_fw_link.py build/firmware
