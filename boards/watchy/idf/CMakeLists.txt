# SPDX-FileCopyrightText: 2026 Core Devices LLC
# SPDX-License-Identifier: Apache-2.0
#
# PebbleOS on the Watchy, as an ESP-IDF application:
#
#   idf.py build flash monitor
#
# The firmware is built by its own build system, with the PebbleOS Python
# environment (see docs/getting_started), and linked in; see main/.

cmake_minimum_required(VERSION 3.22)

set(EXTRA_COMPONENT_DIRS ${CMAKE_CURRENT_LIST_DIR}/../../../soc/esp/pebbleos_host)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(pebbleos_watchy)
