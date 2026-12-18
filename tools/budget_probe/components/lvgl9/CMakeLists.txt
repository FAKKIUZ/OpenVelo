# LVGL from build/deps (v9.2.2, already fetched), configured by build/budget/lv_conf.h. SPDX-License-Identifier: GPL-3.0-or-later
set(LVGL "${CMAKE_CURRENT_LIST_DIR}/../../../../build/deps/lvgl")
file(GLOB_RECURSE SRCS "${LVGL}/src/*.c")
idf_component_register(SRCS ${SRCS} INCLUDE_DIRS "${LVGL}" "${CMAKE_CURRENT_LIST_DIR}/../../../../build/budget/conf")
target_compile_definitions(${COMPONENT_LIB} PUBLIC LV_CONF_INCLUDE_SIMPLE)
target_compile_options(${COMPONENT_LIB} PRIVATE -w)
