/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

struct pbl_thread;
struct idf_thread;

extern struct pbl_thread *pbl_cur;

//! Each kernel thread is a FreeRTOS task that runs only while the kernel says so.
struct pbl_arch_thread {
  struct idf_thread *it;
};

static inline struct pbl_thread *arch_cur_get(void) {
  return pbl_cur;
}
