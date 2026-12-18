#!/bin/sh
# Builds the PC map renderer into build/mapshot/. Needs build/preview/lv_conf.h and build/deps/lvgl.
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
cd "$(dirname "$0")/../../.."
O=${O:-build/mapshot}
mkdir -p $O/obj
sed 's/^\(#define LV_FONT_MONTSERRAT_12\) .*/\1 1/' build/preview/lv_conf.h > $O/lv_conf.h
FLAGS="-O2 -std=gnu11 -D_GNU_SOURCE -ffunction-sections -fdata-sections -DLV_CONF_INCLUDE_SIMPLE -I$O -Ibuild/deps/lvgl"
if [ ! -f $O/liblvgl.a ]; then
    find build/deps/lvgl/src -name '*.c' | xargs -P4 -I{} sh -c 'cc '"$FLAGS"' -c "$1" -o '"$O"'/obj/$(basename "$1" .c).o' _ {}
    ar rcs $O/liblvgl.a $O/obj/*.o
fi
cc $FLAGS $EXTRA -Wl,--gc-sections -Itest/app/mapshot/shim -Isim/shim -Iapp/main $(for d in firmware/components/*/include; do printf ' -I%s' $d; done) test/app/mapshot/mapshot.c \
    app/main/mapfile.c app/main/mapnames.c app/main/ov_icons.c app/main/ov_turns.c sim/shim/shim.c $O/liblvgl.a -lm -lpthread -o $O/mapshot
