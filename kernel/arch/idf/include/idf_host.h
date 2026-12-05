/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// What the ESP-IDF host provides to the firmware of an ESP32 SoC. The firmware
// runs as an application of ESP-IDF: its kernel threads are FreeRTOS tasks, and
// its drivers are split in two, as those of a native build are. The top half is
// firmware code; the bottom half is an ESP-IDF component that talks to the
// hardware and sees none of the firmware headers. This header is all they
// share, so it holds no enums (the firmware builds with -fshort-enums, ESP-IDF
// does not) and no firmware type.

// Tasks of kernel threads: all on the kernel's core, at a single priority.

//! A FreeRTOS task, opaque to the firmware.
typedef struct idf_host_task idf_host_task_t;

//! Creates and starts a task on the kernel's core, running @p entry(@p arg) on the @p stack_size
//! bytes at @p stack, which must outlive the task, or on as many the host allocates if @p stack is
//! nullptr. @p task is set before the task can run. @return false if out of memory.
bool idf_host_task_create(idf_host_task_t **task, const char *name, void *stack, size_t stack_size,
                          void (*entry)(void *), void *arg);

//! Deletes a task that is not the calling one and is not running.
void idf_host_task_delete(idf_host_task_t *task);

//! Raises the calling task above the other kernel tasks, so that a task it wakes does not run
//! before it is done handing the CPU over: FreeRTOS time-slices tasks of a priority.
void idf_host_task_boost(void);

//! Undoes idf_host_task_boost().
void idf_host_task_unboost(void);

//! Blocks the calling task until idf_host_task_unpark(). An unpark that came first is not
//! lost: the call then returns at once.
void idf_host_task_park(void);

//! Lets a parked task go on.
void idf_host_task_unpark(idf_host_task_t *task);

//! Stops a task that is not the calling one wherever it is, as an interrupt would.
void idf_host_task_suspend(idf_host_task_t *task);

//! Lets a task stopped by idf_host_task_suspend() go on.
void idf_host_task_resume(idf_host_task_t *task);

//! Stops the calling task for good; the next task created or deleted deletes it. Its stack is
//! free for reuse once another kernel task runs.
[[noreturn]] void idf_host_task_halt(void);

// Interrupts. Host bottoms raise lines from any context, ISRs included; the
// IRQ task, of a higher priority than the kernel threads on the same core,
// then calls the firmware's dispatch, which preempts the running thread.

//! Number of interrupt lines.
#define IDF_HOST_IRQ_LINES 32U

//! Starts the IRQ task, which calls @p dispatch whenever it is poked or a line is raised.
void idf_host_irq_start(void (*dispatch)(void));

//! Marks @p line pending and pokes the IRQ task. Any context.
void idf_host_irq_raise(unsigned int line);

//! Takes the pending lines, a bit for each.
uint32_t idf_host_irq_take(void);

//! Whether a line is pending.
bool idf_host_irq_pending(void);

//! Pokes the IRQ task: it preempts the calling kernel thread at once.
void idf_host_irq_poke(void);

//! Idle: blocks the calling task until idf_host_cpu_wake().
void idf_host_cpu_wait(void);

//! Ends idf_host_cpu_wait() of @p task, or its next one.
void idf_host_cpu_wake(idf_host_task_t *task);

//! The calling task.
idf_host_task_t *idf_host_task_self(void);

// Calls into ESP-IDF that block or take its locks, which a kernel thread must
// not make: preempted while holding a FreeRTOS lock, it would keep the others
// from it. A host task makes them instead.

//! A call for a host task to make.
struct idf_host_call {
  //! Made on the host task.
  void (*fn)(void *arg);
  void *arg;
  //! Called once @c fn returned, as the interrupt of IDF_LINE_CALL. Without it, the host sets
  //! @c finished instead, for the caller to poll.
  void (*done)(struct idf_host_call *call);
  volatile uint32_t finished;
  //! The host's.
  struct idf_host_call *next;
};

//! The queue of calls to make one after another: each has its host task.
#define IDF_HOST_CALL_QUEUE_IO      0U
#define IDF_HOST_CALL_QUEUE_DISPLAY 1U
#define IDF_HOST_CALL_QUEUES        2U

//! Queues @p call, which must stay valid until done, on @p queue. Any context.
void idf_host_call_submit(unsigned int queue, struct idf_host_call *call);

//! Takes a call that is done, nullptr if none.
struct idf_host_call *idf_host_call_take_done(void);

// Miscellaneous.

//! Microseconds since boot.
uint64_t idf_host_uptime_us(void);

//! Memory of the host, for state the firmware keeps outside of its own heaps.
void *idf_host_calloc(size_t n, size_t size);
void idf_host_free(void *ptr);

//! Restarts the chip.
[[noreturn]] void idf_host_reset(void);

//! Number of words idf_host_retained() holds.
#define IDF_HOST_RETAINED_WORDS 16U

//! Words that survive a reset, but not a power loss.
uint32_t *idf_host_retained(void);

//! Writes text to the host console without blocking, from any context. Text that does not fit
//! is dropped.
void idf_host_console_write(const char *buf, size_t len);

//! Waits until the console wrote what it was given, or a while.
void idf_host_console_flush(void);

//! Starts the firmware. Implemented by the firmware: the host calls it from app_main().
void idf_fw_start(void);
