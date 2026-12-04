# SPDX-FileCopyrightText: 2026 Core Devices LLC
# SPDX-License-Identifier: Apache-2.0
#
# The ESP32-S3 Xtensa toolchain of ESP-IDF, which its export script puts on
# PATH, or another one, see cmake/modules/cross_compile.cmake. The firmware
# is linked into an ESP-IDF application, which passes its flags on.

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR xtensa)

include(${CMAKE_CURRENT_LIST_DIR}/../modules/cross_compile.cmake)

pbl_find_cross_compile(CROSS_COMPILE ${PBL_XTENSA_ESP32S3_TUPLES})
pbl_cross_toolchain()
