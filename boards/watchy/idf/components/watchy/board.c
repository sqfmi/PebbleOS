/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include "driver/gpio.h"
#include "esp_err.h"
#include "watchy.h"

void watchy_init(void) {
  // Buttons, external power and the display's BUSY line share it.
  ESP_ERROR_CHECK(gpio_install_isr_service(0));
}
