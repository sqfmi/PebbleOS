/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

struct pbl_thread;
struct idf_thread;

extern struct pbl_thread *pbl_cur;

//! Stack a thread asking for @p size bytes gets: Xtensa frames and the FreeRTOS context take more
//! than the ARM the sizes are for.
#define ARCH_THREAD_STACK_SIZE(size) ((size) * 2 + CONFIG_ARCH_IDF_STACK_EXTRA)

//! Each kernel thread is a FreeRTOS task that runs only while the kernel says so.
struct pbl_arch_thread {
  struct idf_thread *it;
};

static inline struct pbl_thread *arch_cur_get(void) {
  return pbl_cur;
}
