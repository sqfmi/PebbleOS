/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include <pbl/kernel/init.h>
#include <pbl/kernel/reboot.h>

#include <idf_host.h>
#include <pbl_arch_idf.h>

void pbl_soc_early_init(void) {
}

[[noreturn]] void pbl_soc_reset(void) {
  idf_host_console_flush();
  idf_host_reset();
}

void idf_fw_start(void) {
  extern int pbl_app_main(void);
  pbl_idf_start(pbl_app_main);
}

// Third-party apps are ARM binaries, which an ESP32 cannot run.
const void *const g_pbl_system_tbl[] = {0};
