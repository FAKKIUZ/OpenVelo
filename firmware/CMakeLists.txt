# openvelo firmware (ESP-IDF >= 5.4). SPDX-License-Identifier: GPL-3.0-or-later
# Build only. Nothing here flashes a device; see docs/architecture/device-safety-and-recovery.md.
cmake_minimum_required(VERSION 3.16)
set(PROJECT_VER "0.0.0-phase0")
set(SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_LIST_DIR}/sdkconfig.defaults")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(openvelo)
