# Bring-up application: ui_engine on the board drivers. SPDX-License-Identifier: GPL-3.0-or-later
# Never run on a device: flashing needs the owner's authorisation. Built by run.sh, into build/ui/.
cmake_minimum_required(VERSION 3.16)
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../../firmware/components/core"
                         "${CMAKE_CURRENT_LIST_DIR}/../../firmware/components/hal_esp32s3")
set(COMPONENTS main)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(ui_build)
