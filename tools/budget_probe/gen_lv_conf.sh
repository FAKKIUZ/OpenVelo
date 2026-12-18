#!/bin/sh
# Device-like LVGL configuration for the probe, from the pinned template. Writes build/budget/conf/lv_conf.h.
# C library allocator (so heap use shows in the ESP-IDF heap), 16 bpp, fonts 14/20/28/48. SPDX-License-Identifier: GPL-3.0-or-later
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/budget/conf
O=build/budget/conf/lv_conf.h
sed -e 's/^#if 0 .*/#if 1/' \
    -e 's/^\(#define LV_COLOR_DEPTH\) .*/\1 16/' \
    -e 's/^\([[:space:]]*#define LV_USE_STDLIB_MALLOC\) .*/\1 LV_STDLIB_CLIB/' \
    -e 's/^\(#define LV_USE_LOG\) .*/\1 0/' \
    -e 's/^\(#define LV_FONT_MONTSERRAT_\(20\|28\|48\)\) .*/\1 1/' \
    build/deps/lvgl/lv_conf_template.h > $O
grep -q '^#if 1' $O
grep -q 'LV_USE_STDLIB_MALLOC *LV_STDLIB_CLIB' $O
# Licence guard, as in sim/gen_lv_conf.sh
for f in LV_FONT_SIMSUN_14_CJK LV_FONT_SIMSUN_16_CJK LV_FONT_UNSCII_8 LV_FONT_UNSCII_16 LV_FONT_DEJAVU_16_PERSIAN_HEBREW; do
    grep -Eq "^#define $f[[:space:]]+0" $O || { echo "licence guard: $f must be 0" >&2; exit 1; }
done
