# Memory-budget probe (T1.5). SPDX-License-Identifier: GPL-3.0-or-later
# A measurement tool, NOT firmware: never flash it. Built only by run.sh, into build/budget/.
cmake_minimum_required(VERSION 3.16)
if(NOT "$ENV{PROBE_VARIANT}" STREQUAL "qemu")
    set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../../firmware/components")
else()
    set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../../firmware/components/core")
endif()
set(COMPONENTS main)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(budget_probe)
