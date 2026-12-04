# SPDX-FileCopyrightText: 2026 Core Devices LLC
# SPDX-License-Identifier: Apache-2.0

# The Watchy's bottom halves of the firmware's drivers.
if(CONFIG_WATCHY_QEMU)
  set(srcs qemu.c)
else()
  set(srcs accel.c board.c charger.c display.c keys.c vibe.c)
endif()

idf_component_register(
  SRCS ${srcs}
  INCLUDE_DIRS include
  REQUIRES pebbleos_host esp_driver_gpio
  PRIV_REQUIRES esp_adc esp_driver_i2c esp_driver_ledc esp_timer freertos ssd1681_fast
  # The firmware, linked in after, calls into every file.
  WHOLE_ARCHIVE
)
