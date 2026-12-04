/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include <pbl/kernel/irq.h>
#include <pbl/kernel/sched.h>
#include <pbl/kernel/sem.h>
#include <pbl/kernel/thread.h>

#include <idf_host.h>
#include <idf_host_lines.h>
#include <pbl_arch_idf.h>

struct prv_waiter {
  struct idf_host_call call;
  struct pbl_sem done;
};

static void prv_isr(void *arg) {
  struct idf_host_call *call;

  while ((call = idf_host_call_take_done()) != nullptr) {
    call->done(call);
  }
}

static void prv_wake(struct idf_host_call *call) {
  struct prv_waiter *w = (struct prv_waiter *)call;

  pbl_sem_give(&w->done);
}

static bool prv_can_block(void) {
  return pbl_kernel_is_running() && !pbl_in_isr() && !pbl_irq_is_locked() && !pbl_sched_is_locked();
}

void pbl_idf_call(unsigned int queue, void (*fn)(void *), void *arg) {
  struct prv_waiter w = {
    .call = {.fn = fn, .arg = arg},
  };

  if (!prv_can_block()) {
    idf_host_call_submit(queue, &w.call);
    while (w.call.finished == 0U) {
    }
    return;
  }

  pbl_sem_init(&w.done, 0, 1);
  w.call.done = prv_wake;
  idf_host_call_submit(queue, &w.call);
  (void)pbl_sem_take(&w.done, PBL_FOREVER);
}

void pbl_idf_call_init(void) {
  pbl_idf_irq_connect(IDF_LINE_CALL, prv_isr, nullptr);
}
