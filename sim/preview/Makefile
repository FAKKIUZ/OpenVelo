# Interactive PC preview. SPDX-License-Identifier: GPL-3.0-or-later
# make          build
# make run      build and serve on http://127.0.0.1:8700/ (PORT=n to change)
# make test     build and run the smoke test
# Downloads nothing: LVGL must already be in build/deps (tools/fetch_lvgl.sh).
ROOT := ../..
LVGL := $(ROOT)/build/deps/lvgl
OUT  := $(ROOT)/build/preview
CC   ?= cc
PORT ?= 8700
COMP := $(ROOT)/firmware/components
CFLAGS := -O2 -g -std=gnu11 -D_GNU_SOURCE -pthread -DLV_CONF_INCLUDE_SIMPLE -I$(OUT) -I$(LVGL) -I../shim \
          -I$(COMP)/core/include -I$(COMP)/nav/include -I$(COMP)/ui_engine/include -I$(COMP)/ui_engine/third_party/cJSON -DCJSON_NESTING_LIMIT=16
APP_FLAGS := -Wall -Wextra -Werror -Wno-unused-parameter

APP_SRCS := sim_live.c ../shim/shim.c $(COMP)/ui_engine/src/ov_ui.c $(COMP)/ui_engine/src/route_at.c \
            $(COMP)/ui_engine/src/ov_theme.c $(COMP)/ui_engine/src/ov_glyph.c $(COMP)/ui_engine/src/ov_screen.c $(COMP)/ui_engine/src/ov_style.c $(COMP)/ui_engine/src/ov_mini.c $(COMP)/ui_engine/src/ov_fonts.c $(COMP)/ui_engine/third_party/cJSON/cJSON.c \
            $(COMP)/core/src/datasource.c $(COMP)/nav/src/ovroute.c $(COMP)/nav/src/ovutil.c
HDRS := $(wildcard $(COMP)/core/include/*.h $(COMP)/nav/include/*.h $(COMP)/ui_engine/include/*.h $(COMP)/ui_engine/src/*.h ../shim/*.h ../shim/*/*.h)
LVGL_SRCS := $(shell find $(LVGL)/src -name '*.c' 2>/dev/null)
LVGL_OBJS := $(patsubst $(LVGL)/%.c,$(OUT)/lvgl/%.o,$(LVGL_SRCS))

.PHONY: all run test shots
all: $(OUT)/sim_live $(OUT)/route.ovroute

$(OUT)/lv_conf.h: ../gen_lv_conf.sh Makefile
	@test -f $(LVGL)/lvgl.h || { echo "LVGL missing: run tools/fetch_lvgl.sh (downloads)"; exit 1; }
	@mkdir -p $(OUT)
	../gen_lv_conf.sh
	sed 's/^\(#define LV_FONT_MONTSERRAT_48\) .*/\1 1/' $(ROOT)/build/sim/lv_conf.h > $@

$(OUT)/lvgl/%.o: $(LVGL)/%.c $(OUT)/lv_conf.h
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -c $< -o $@

$(OUT)/sim_live: $(APP_SRCS) $(HDRS) $(LVGL_OBJS)
	$(CC) $(CFLAGS) $(APP_FLAGS) -o $@ $(APP_SRCS) $(LVGL_OBJS) -lm

$(OUT)/route.ovroute: make_route.py $(ROOT)/tools/ovroute.py
	@mkdir -p $(OUT)
	python3 -B -I make_route.py $(OUT)/route.gpx
	python3 -B -I $(ROOT)/tools/ovroute.py build $(OUT)/route.gpx $@

run: all
	python3 -B -I server.py $(OUT)/sim_live $(OUT)/route.ovroute $(PORT)

$(OUT)/test_theme: test_theme.c $(COMP)/ui_engine/src/ov_theme.c $(COMP)/ui_engine/include/ov_theme.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(APP_FLAGS) -o $@ test_theme.c $(COMP)/ui_engine/src/ov_theme.c -lm

shots: all
	python3 -B -I shots.py $(OUT)/sim_live $(OUT)/route.ovroute $(OUT)/shots

test: all $(OUT)/test_theme
	$(OUT)/test_theme
	python3 -B -I test_preview.py $(OUT)/sim_live $(OUT)/route.ovroute
