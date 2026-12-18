#!/bin/sh
# Reproduces the PC measurements of docs/architecture/memory-performance-budget.md. SPDX-License-Identifier: GPL-3.0-or-later
# No network, no device passed to the container, nothing flashed. Sources are mounted read-only; output in build/budget/.
set -eu
IMAGE=${IDF_IMAGE:-docker.io/espressif/idf:v5.4.2}
cd "$(dirname "$0")/../.."
[ -f build/deps/lvgl/lv_conf_template.h ] || { echo "LVGL missing: see tools/fetch_lvgl.sh" >&2; exit 1; }
tools/budget_probe/gen_lv_conf.sh
podman run --rm --network=none --security-opt label=disable \
    -v "$PWD:/work:ro" -v "$PWD/build:/work/build" "$IMAGE" /work/tools/budget_probe/in_container.sh
