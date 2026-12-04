/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

// Bottom halves of the SoC's simplest drivers.

#include "esp_random.h"
#include "esp_rtc_time.h"

#include <stdint.h>

uint32_t pbl_rng_idf__bottom_read(void) {
  return esp_random();
}

uint64_t pbl_rtc_idf__bottom_read_us(void) {
  return esp_rtc_get_time_us();
}
