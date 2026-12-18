#!/bin/sh
# Fetches the pinned espressif/esp_tinyusb 1.7.6~2 and espressif/tinyusb (component registry) into build/deps with the
# IDF component manager in a container (the only step of the project that needs the network besides LVGL), then
# lets esp_tinyusb require tinyusb (no component manager in our build). SPDX-License-Identifier: GPL-3.0-or-later
set -eu
IMAGE=${IDF_IMAGE:-docker.io/espressif/idf:v5.4.2}
ESP_HASH=6a50305bc61c7a361da8c0833642be824e92dacb0a6001719a832a4e96e471bf
TUSB_HASH=95e10bf67a64897daadb95681c032cfbbdc77240931fc23f47709a254a3db290
cd "$(dirname "$0")/.."
[ -f build/deps/esp_tinyusb/tinyusb.c ] && [ -f build/deps/tinyusb/CMakeLists.txt ] && { echo "esp_tinyusb already present"; exit 0; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/main"
printf 'cmake_minimum_required(VERSION 3.16)\ninclude($ENV{IDF_PATH}/tools/cmake/project.cmake)\nproject(fetch)\n' > "$T/CMakeLists.txt"
echo 'idf_component_register(SRCS "m.c")' > "$T/main/CMakeLists.txt"; echo 'void app_main(void){}' > "$T/main/m.c"
printf 'dependencies:\n  espressif/esp_tinyusb: "==1.7.6~2"\n' > "$T/main/idf_component.yml"
podman run --rm --security-opt label=disable -v "$T:/w" --entrypoint bash "$IMAGE" -c '. $IDF_PATH/export.sh >/dev/null 2>&1; cd /w && idf.py set-target esp32s3 >/dev/null 2>&1'
grep -q "$ESP_HASH" "$T/dependencies.lock" && grep -q "$TUSB_HASH" "$T/dependencies.lock" || { echo "esp_tinyusb hash mismatch" >&2; exit 1; }
mkdir -p build/deps; rm -rf build/deps/esp_tinyusb build/deps/tinyusb
cp -r "$T/managed_components/espressif__esp_tinyusb" build/deps/esp_tinyusb
cp -r "$T/managed_components/espressif__tinyusb" build/deps/tinyusb
sed -i 's/                       REQUIRES fatfs vfs$/                       REQUIRES fatfs vfs tinyusb/' build/deps/esp_tinyusb/CMakeLists.txt
echo "esp_tinyusb 1.7.6~2 ready in build/deps"
