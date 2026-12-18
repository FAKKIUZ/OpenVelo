# Headless simulator build. SPDX-License-Identifier: GPL-3.0-or-later
# Needs: tools/fetch_lvgl.sh run once (done automatically below).
ROOT   := ..
LVGL   := $(ROOT)/build/deps/lvgl
OUT    := $(ROOT)/build/sim
CC     ?= cc
CFLAGS := -O1 -g -std=gnu11 -DLV_CONF_INCLUDE_SIMPLE -I$(OUT) -I$(LVGL) -I$(ROOT)/firmware/components/hal_api/include -I. -Wall -Wextra -Wno-unused-parameter
GOLDEN := $(ROOT)/test/golden/sim_screens.txt

LVGL_SRCS := $(shell find $(LVGL)/src -name '*.c' 2>/dev/null)
LVGL_OBJS := $(patsubst $(LVGL)/%.c,$(OUT)/lvgl/%.o,$(LVGL_SRCS))
SIM_OBJS  := $(OUT)/sim_main.o $(OUT)/png.o

.PHONY: all run check update deps
all: run

deps:
	$(ROOT)/tools/fetch_lvgl.sh
	./gen_lv_conf.sh

$(OUT)/openvelo_sim: deps
	$(MAKE) -f Makefile build-bin

build-bin: $(OUT)/openvelo_sim.bin
$(OUT)/openvelo_sim.bin: $(LVGL_OBJS) $(SIM_OBJS)
	@echo LD $@
	@$(CC) -o $@ $^ -lm

$(OUT)/lvgl/%.o: $(LVGL)/%.c
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -c $< -o $@
$(OUT)/%.o: %.c
	@mkdir -p $(dir $@)
	@echo CC $<
	@$(CC) $(CFLAGS) -c $< -o $@

run: $(OUT)/openvelo_sim
	@mkdir -p $(OUT)/shots && $(OUT)/openvelo_sim.bin $(OUT)/shots

check: $(OUT)/openvelo_sim
	@mkdir -p $(OUT)/shots && $(OUT)/openvelo_sim.bin $(OUT)/shots --check $(GOLDEN)

update: $(OUT)/openvelo_sim
	@mkdir -p $(OUT)/shots $(dir $(GOLDEN)) && $(OUT)/openvelo_sim.bin $(OUT)/shots --update $(GOLDEN)
