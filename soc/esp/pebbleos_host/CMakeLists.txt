# SPDX-FileCopyrightText: 2026 Core Devices LLC
# SPDX-License-Identifier: Apache-2.0
#
# The ESP-IDF side of PebbleOS on an ESP32: kernel threads and interrupts for
# kernel/arch/idf, and the bottom halves of the SoC's drivers. Boards add
# their own bottom halves in components of their application.

set(pbl_base ${CMAKE_CURRENT_LIST_DIR}/../../..)

idf_component_register(
  SRCS
    call.c
    console.c
    flash.c
    host.c
    idf_host.c
    soc.c
    timer.c
  INCLUDE_DIRS
    include
    ${pbl_base}/kernel/arch/idf/include
  REQUIRES esp_hw_support esp_partition esp_system esp_timer freertos
  # The firmware, linked in after, calls into every file.
  WHOLE_ARCHIVE
)
