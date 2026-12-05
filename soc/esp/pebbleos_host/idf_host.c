/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

// The host side of kernel/arch/idf: kernel threads as FreeRTOS tasks of one
// core, and the IRQ task that delivers interrupts to them.

#include "idf_host.h"

#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if CONFIG_PBL_HOST_KERNEL_TASK_PRIO + 1 >= CONFIG_PBL_HOST_IRQ_TASK_PRIO
#error "the IRQ task must preempt boosted kernel tasks"
#endif

#if CONFIG_FREERTOS_TASK_NOTIFICATION_ARRAY_ENTRIES < 3
#error "kernel tasks need notification slots 1 (park) and 2 (idle)"
#endif

// Slot 0 is left to ESP-IDF's drivers, which wait on it.
#define NOTIFY_PARK 1
#define NOTIFY_IDLE 2

#define KERNEL_CORE      CONFIG_PBL_HOST_KERNEL_CORE
#define KERNEL_TASK_PRIO CONFIG_PBL_HOST_KERNEL_TASK_PRIO
#define IRQ_TASK_PRIO    CONFIG_PBL_HOST_IRQ_TASK_PRIO

static TaskHandle_t s_irq_task;
static void (*s_dispatch)(void);
static _Atomic uint32_t s_pending;

// A kernel task, its TCB first: its handle is its address.
struct host_task {
  StaticTask_t tcb;
  // The stack, where the host allocated it.
  void *own_stack;
  struct host_task *next;
};

static portMUX_TYPE s_zombie_lock = portMUX_INITIALIZER_UNLOCKED;
// Tasks that halted: suspended, for another task to delete.
static struct host_task *s_zombies;

static void prv_task_free(struct host_task *t) {
  // Not running, so deleted at once: FreeRTOS is done with its memory.
  vTaskDelete((TaskHandle_t)&t->tcb);
  heap_caps_free(t->own_stack);
  heap_caps_free(t);
}

// Deletes the tasks that halted and have stopped running.
static void prv_reap(void) {
  taskENTER_CRITICAL(&s_zombie_lock);
  struct host_task *list = s_zombies;
  s_zombies = NULL;
  taskEXIT_CRITICAL(&s_zombie_lock);

  while (list != NULL) {
    struct host_task *t = list;
    list = t->next;
    if (eTaskGetState((TaskHandle_t)&t->tcb) == eSuspended) {
      prv_task_free(t);
    } else {
      taskENTER_CRITICAL(&s_zombie_lock);
      t->next = s_zombies;
      s_zombies = t;
      taskEXIT_CRITICAL(&s_zombie_lock);
    }
  }
}

bool idf_host_task_create(idf_host_task_t **task, const char *name, void *stack, size_t stack_size,
                          void (*entry)(void *), void *arg) {
  prv_reap();

  struct host_task *t = heap_caps_calloc(1, sizeof(*t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (t == NULL) {
    return false;
  }
  if (stack == NULL) {
    stack = t->own_stack = heap_caps_malloc(stack_size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (stack == NULL) {
      heap_caps_free(t);
      return false;
    }
  }

  // Set before the task can run.
  *task = (idf_host_task_t *)&t->tcb;
  (void)xTaskCreateStaticPinnedToCore(entry, name, stack_size, arg, KERNEL_TASK_PRIO, stack,
                                      &t->tcb, KERNEL_CORE);
  return true;
}

void idf_host_task_delete(idf_host_task_t *task) {
  prv_reap();
  prv_task_free((struct host_task *)task);
}

void idf_host_task_boost(void) {
  vTaskPrioritySet(NULL, KERNEL_TASK_PRIO + 1);
}

void idf_host_task_unboost(void) {
  vTaskPrioritySet(NULL, KERNEL_TASK_PRIO);
}

void idf_host_task_park(void) {
  (void)ulTaskNotifyTakeIndexed(NOTIFY_PARK, pdTRUE, portMAX_DELAY);
}

void idf_host_task_unpark(idf_host_task_t *task) {
  xTaskNotifyGiveIndexed((TaskHandle_t)task, NOTIFY_PARK);
}

void idf_host_task_suspend(idf_host_task_t *task) {
  vTaskSuspend((TaskHandle_t)task);
}

void idf_host_task_resume(idf_host_task_t *task) {
  vTaskResume((TaskHandle_t)task);
}

void idf_host_task_halt(void) {
  struct host_task *t = (struct host_task *)xTaskGetCurrentTaskHandle();

  // Its memory may be in use until it stops, so the next task created or deleted frees it.
  taskENTER_CRITICAL(&s_zombie_lock);
  t->next = s_zombies;
  s_zombies = t;
  taskEXIT_CRITICAL(&s_zombie_lock);
  vTaskSuspend(NULL);
  for (;;) {
  }
}

idf_host_task_t *idf_host_task_self(void) {
  return (idf_host_task_t *)xTaskGetCurrentTaskHandle();
}

static void prv_irq_task(void *arg) {
  (void)arg;
  for (;;) {
    (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    s_dispatch();
  }
}

void idf_host_irq_start(void (*dispatch)(void)) {
  s_dispatch = dispatch;
  xTaskCreatePinnedToCore(prv_irq_task, "pbl_irq", CONFIG_PBL_HOST_IRQ_TASK_STACK_SIZE, NULL,
                          IRQ_TASK_PRIO, &s_irq_task, KERNEL_CORE);
  configASSERT(s_irq_task != NULL);
}

void IRAM_ATTR idf_host_irq_raise(unsigned int line) {
  atomic_fetch_or(&s_pending, 1U << line);
  if (s_irq_task == NULL) {
    return;
  }
  if (xPortInIsrContext()) {
    BaseType_t woken = pdFALSE;
    vTaskNotifyGiveFromISR(s_irq_task, &woken);
    portYIELD_FROM_ISR(woken);
  } else {
    xTaskNotifyGive(s_irq_task);
  }
}

uint32_t idf_host_irq_take(void) {
  return atomic_exchange(&s_pending, 0U);
}

bool idf_host_irq_pending(void) {
  return atomic_load(&s_pending) != 0U;
}

void idf_host_irq_poke(void) {
  xTaskNotifyGive(s_irq_task);
}

void idf_host_cpu_wait(void) {
  (void)ulTaskNotifyTakeIndexed(NOTIFY_IDLE, pdTRUE, portMAX_DELAY);
}

void idf_host_cpu_wake(idf_host_task_t *task) {
  xTaskNotifyGiveIndexed((TaskHandle_t)task, NOTIFY_IDLE);
}

uint64_t idf_host_uptime_us(void) {
  return (uint64_t)esp_timer_get_time();
}

void *idf_host_calloc(size_t n, size_t size) {
  return heap_caps_calloc(n, size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}

void idf_host_free(void *ptr) {
  heap_caps_free(ptr);
}

void idf_host_reset(void) {
  esp_restart();
}

static RTC_NOINIT_ATTR uint32_t s_retained[IDF_HOST_RETAINED_WORDS];

uint32_t *idf_host_retained(void) {
  return s_retained;
}
