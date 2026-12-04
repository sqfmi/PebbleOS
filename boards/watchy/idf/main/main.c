/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include "pbl_host.h"
#include "watchy.h"

void app_main(void) {
  watchy_init();
  pbl_host_start();
}
