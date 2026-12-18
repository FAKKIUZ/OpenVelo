#!/bin/sh
# Generates sim/build/lv_conf.h from the pinned LVGL's own template with a few edits. SPDX-License-Identifier: GPL-3.0-or-later
set -eu
cd "$(dirname "$0")"
T=../build/deps/lvgl/lv_conf_template.h
mkdir -p ../build/sim
sed -e 's/^#if 0 .*/#if 1/' \
    -e 's/^\(#define LV_COLOR_DEPTH\) .*/\1 16/' \
    -e 's/^\([[:space:]]*#define LV_MEM_SIZE\) .*/\1 (256 * 1024U)/' \
    -e 's/^\(#define LV_USE_LOG\) .*/\1 0/' \
    -e 's/^\(#define LV_FONT_MONTSERRAT_18\) .*/\1 1/' \
    -e 's/^\(#define LV_FONT_MONTSERRAT_20\) .*/\1 1/' \
    -e 's/^\(#define LV_FONT_MONTSERRAT_28\) .*/\1 1/' \
    $T > ../build/sim/lv_conf.h
grep -q '^#if 1' ../build/sim/lv_conf.h

# Licence guard: these built-in fonts are proprietary or unverified (docs/licenses/AUDIT.md) and must stay disabled.
for f in LV_FONT_SIMSUN_14_CJK LV_FONT_SIMSUN_16_CJK LV_FONT_UNSCII_8 LV_FONT_UNSCII_16 LV_FONT_DEJAVU_16_PERSIAN_HEBREW; do
    if ! grep -Eq "^#define $f[[:space:]]+0" ../build/sim/lv_conf.h; then
        echo "licence guard: $f must be 0 in lv_conf.h (see docs/licenses/AUDIT.md)" >&2; exit 1
    fi
done
