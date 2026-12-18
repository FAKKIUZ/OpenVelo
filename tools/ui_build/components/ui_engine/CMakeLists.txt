# SPDX-License-Identifier: GPL-3.0-or-later
set(C "${CMAKE_CURRENT_LIST_DIR}/../../../../firmware/components")
set(UI "${C}/ui_engine")
idf_component_register(SRCS "${UI}/src/ov_ui.c" "${UI}/src/ov_screen.c" "${UI}/src/ov_theme.c" "${UI}/src/ov_glyph.c"
                            "${UI}/src/ov_fonts.c" "${UI}/src/route_at.c" "${UI}/third_party/cJSON/cJSON.c"
                            "${C}/nav/src/ovroute.c" "${C}/nav/src/ovutil.c"
                       INCLUDE_DIRS "${UI}/include" "${C}/nav/include"
                       PRIV_INCLUDE_DIRS "${UI}/third_party/cJSON"
                       REQUIRES core lvgl9)
target_compile_definitions(${COMPONENT_LIB} PRIVATE CJSON_NESTING_LIMIT=16)
