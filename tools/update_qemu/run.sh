#!/bin/sh
# Runs the self-update writer (app/main/ov_update_{write,flash}.c, unmodified) on an emulated ESP32-S3: QEMU from the
# ESP-IDF image, no network, no device. Work files in build/update-qemu/. About 10 minutes.
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
IMAGE=${IDF_IMAGE:-docker.io/espressif/idf:v5.4.2}
cd "$(dirname "$0")/../.."
mkdir -p build/update-qemu
podman run --rm --network=none --security-opt label=disable -v "$PWD:/work:ro" -v "$PWD/build/update-qemu:/out" \
    --entrypoint bash "$IMAGE" /work/tools/update_qemu/inside.sh
