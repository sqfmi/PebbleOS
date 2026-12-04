/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include "idf_host.h"
#include "pbl_host.h"

void pbl_host_start(void) {
  pbl_host_console_init();
  pbl_host_timer_init();
  pbl_host_call_init();
  idf_fw_start();
}
