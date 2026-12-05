/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include <string.h>

#include <pbl/kernel/time.h>

#include <idf_host.h>
#include <kernel.h>
#include <pbl_arch_idf.h>

// Kernel threads are FreeRTOS tasks of one core, of which only the one the
// kernel considers running is let run: the others are parked or suspended.
// Interrupts come from the IRQ task, of a higher priority on the same core,
// which preempts the running thread as an interrupt would, unless the
// interrupt lock is held: the interrupts then wait for it to be dropped.
//
// s_irq_locked goes with the CPU. A thread that switches away holds it, and
// gets it back held when it is switched to again; a thread preempted by an
// interrupt did not, and gets it back dropped.

struct idf_thread {
  idf_host_task_t *task;
  void (*entry)(void *);
  void *arg;
  char name[16];
  void *stack;
  size_t stack_size;
  // Not started yet: the switch to it creates its task.
  bool started;
  // Stopped by an interrupt rather than parked.
  bool preempted;
  // The interrupt lock it gets back.
  bool irq_locked;
};

struct pbl_thread *pbl_cur;

void arch_cur_set(struct pbl_thread *t) {
  pbl_cur = t;
}

static volatile bool s_irq_locked = true;
static volatile bool s_in_isr;
static volatile bool s_switch_pending;
static volatile bool s_started;
static volatile bool s_cpu_waiting;
static bool s_heap_locked;

static struct {
  void (*isr)(void *);
  void *arg;
} s_lines[IDF_HOST_IRQ_LINES];

static int (*s_entry)(void);

static struct idf_thread *prv_it(struct pbl_thread *t) {
  return t->backend.arch.it;
}

void pbl_idf_irq_connect(unsigned int line, void (*isr)(void *), void *arg) {
  PBL_ASSERTN(line < IDF_HOST_IRQ_LINES);
  s_lines[line].arg = arg;
  s_lines[line].isr = isr;
}

// Runs the pending interrupts, with the lock held and the CPU taken.
static void prv_run_isrs(void) {
  uint32_t pending;

  s_in_isr = true;
  while ((pending = idf_host_irq_take()) != 0U) {
    while (pending != 0U) {
      unsigned int line = (unsigned int)__builtin_ctz(pending);
      pending &= pending - 1U;
      if (s_lines[line].isr != nullptr) {
        s_lines[line].isr(s_lines[line].arg);
      }
    }
  }
  s_in_isr = false;
}

static void prv_task_main(void *arg);

// Lets @p it run, which the caller made pbl_cur.
static void prv_wake(struct idf_thread *it) {
  if (!it->started) {
    it->started = true;
    PBL_ASSERTN(
        idf_host_task_create(&it->task, it->name, it->stack, it->stack_size, prv_task_main, it));
  } else if (it->preempted) {
    it->preempted = false;
    idf_host_task_resume(it->task);
  } else {
    idf_host_task_unpark(it->task);
  }
}

// Hands the CPU to @p next with its interrupt lock, poking the IRQ task if
// that lets pending interrupts in.
static void prv_handover(struct idf_thread *next) {
  s_irq_locked = next->irq_locked;
  if (!next->irq_locked && idf_host_irq_pending()) {
    idf_host_irq_poke();
  }
}

// Switches from the calling thread, with the interrupt lock held. Returns once
// switched to again, with the lock held.
static void prv_switch(void) {
  s_switch_pending = false;
  struct pbl_thread *prev = pbl_cur;
  struct pbl_thread *next = sched_next;
  if (next == prev) {
    return;
  }

  struct idf_thread *pit = prv_it(prev);
  struct idf_thread *nit = prv_it(next);
  bool dead = prev->backend.state == PBL_THREAD_DEAD;

  arch_cur_set(next);
  pit->irq_locked = true;
  pit->preempted = false;
  if (dead) {
    prev->backend.arch.it = nullptr;
  }
  // Next must not run before it has the interrupt lock it expects.
  idf_host_task_boost();
  prv_wake(nit);
  // From here on the IRQ task may run: what follows only concerns this task.
  prv_handover(nit);
  if (dead) {
    idf_host_free(pit);
    idf_host_task_halt();
  }
  idf_host_task_unboost();
  idf_host_task_park();
}

// The IRQ task: interrupts preempt the running thread, unless it holds the lock.
static void prv_dispatch(void) {
  if (!s_started) {
    return;
  }
  if (s_irq_locked) {
    // The interrupts run once the lock is dropped; an idle wait for them ends.
    if (s_cpu_waiting) {
      idf_host_cpu_wake(prv_it(pbl_cur)->task);
    }
    return;
  }

  s_irq_locked = true;
  prv_run_isrs();

  if (s_switch_pending) {
    s_switch_pending = false;
    struct pbl_thread *prev = pbl_cur;
    struct pbl_thread *next = sched_next;
    if (next != prev) {
      struct idf_thread *pit = prv_it(prev);
      struct idf_thread *nit = prv_it(next);

      idf_host_task_suspend(pit->task);
      pit->preempted = true;
      pit->irq_locked = false;
      arch_cur_set(next);
      prv_wake(nit);
      prv_handover(nit);
      return;
    }
  }

  s_irq_locked = false;
  if (idf_host_irq_pending()) {
    idf_host_irq_poke();
  }
}

static void prv_task_main(void *arg) {
  struct idf_thread *it = arg;

  it->entry(it->arg);
  pbl_thread_abort(nullptr);
  PBL_ASSERTN(false);
}

void arch_early_init(void) {
  pbl_cycles_per_sec_set(1000000U);
}

void arch_thread_init(struct pbl_thread *t, void (*entry)(void *), void *arg) {
  struct idf_thread *it = idf_host_calloc(1, sizeof(*it));
  PBL_ASSERTN(it != nullptr);

  it->entry = entry;
  it->arg = arg;
  strncpy(it->name, t->name, sizeof(it->name) - 1);
  // Sized with ARCH_THREAD_STACK_SIZE().
  it->stack = t->stack;
  it->stack_size = t->stack_size;
  t->backend.arch.it = it;
}

void arch_thread_aborted(struct pbl_thread *t) {
  struct idf_thread *it = prv_it(t);

  if (it->started) {
    idf_host_task_delete(it->task);
  }
  idf_host_free(it);
  t->backend.arch.it = nullptr;
}

void arch_thread_exit(void) {
  // pbl_thread_abort() already switched away for good.
  PBL_ASSERTN(false);
  for (;;) {
  }
}

void arch_start(void) {
  struct idf_thread *it = prv_it(pbl_cur);

  // The first thread starts with the lock dropped.
  it->irq_locked = false;
  s_started = true;
  idf_host_task_boost();
  prv_wake(it);
  prv_handover(it);
  // The boot task is done.
  idf_host_task_halt();
}

void arch_switch_request(void) {
  s_switch_pending = true;
}

bool arch_in_isr(void) {
  return s_in_isr;
}

unsigned int arch_irq_lock(void) {
  unsigned int key = s_irq_locked ? 1U : 0U;
  s_irq_locked = true;
  return key;
}

bool arch_irq_is_locked(void) {
  return s_irq_locked;
}

void arch_irq_unlock(unsigned int key) {
  if (key != 0U || s_in_isr) {
    return;
  }
  if (!s_started) {
    s_irq_locked = false;
    return;
  }

  // Interrupts that came while locked run first, then the switch they asked for.
  for (;;) {
    if (idf_host_irq_pending()) {
      prv_run_isrs();
      continue;
    }
    if (s_switch_pending) {
      prv_switch();
      continue;
    }
    s_irq_locked = false;
    if (idf_host_irq_pending() || s_switch_pending) {
      s_irq_locked = true;
      continue;
    }
    break;
  }
}

// The heap is used from interrupts too: hold off interrupts while it is.
void arch_heap_lock(void) {
  if (!s_irq_locked) {
    s_irq_locked = true;
    s_heap_locked = true;
  }
}

void arch_heap_unlock(void) {
  if (s_heap_locked) {
    s_heap_locked = false;
    s_irq_locked = false;
    if (s_started && idf_host_irq_pending()) {
      idf_host_irq_poke();
    }
  }
}

void arch_thread_saved_regs(const struct pbl_thread *t, struct pbl_thread_saved_regs *regs) {
  (void)t;
  *regs = (struct pbl_thread_saved_regs){};
}

void arch_idle(pbl_tick_t max_ticks) {
  // Masked, as a CPU waits for an interrupt with interrupts masked.
  unsigned int key = arch_irq_lock();
  if (sched_idle_confirm()) {
    if (max_ticks == 0U) {
      // A timeout is due: its interrupt is on the way.
      arch_cpu_wait();
    } else {
      idle_enter(max_ticks);
    }
  }
  arch_irq_unlock(key);
}

void arch_cpu_wait(void) {
  s_cpu_waiting = true;
  if (!idf_host_irq_pending()) {
    idf_host_cpu_wait();
  }
  s_cpu_waiting = false;
}

uint32_t arch_cycle_get_32(void) {
  return (uint32_t)idf_host_uptime_us();
}

[[noreturn]] void arch_reset(void) {
  idf_host_console_flush();
  idf_host_reset();
}

static void prv_boot(void *arg) {
  (void)arg;
  kernel_init(s_entry);
}

void pbl_idf_start(int (*entry)(void)) {
  extern void pbl_idf_call_init(void);

  s_entry = entry;
  pbl_idf_call_init();
  idf_host_irq_start(prv_dispatch);
  static idf_host_task_t *s_boot;

  PBL_ASSERTN(idf_host_task_create(&s_boot, "boot", nullptr, CONFIG_ARCH_IDF_BOOT_STACK_SIZE,
                                   prv_boot, nullptr));
}
