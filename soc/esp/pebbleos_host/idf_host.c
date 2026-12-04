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

bool idf_host_task_create(idf_host_task_t **task, const char *name, size_t stack_size,
                          void (*entry)(void *), void *arg) {
  // FreeRTOS sets the handle before the task is made ready.
  return xTaskCreatePinnedToCore(entry, name, stack_size, arg, KERNEL_TASK_PRIO,
                                 (TaskHandle_t *)task, KERNEL_CORE) == pdPASS;
}

void idf_host_task_delete(idf_host_task_t *task) {
  vTaskDelete((TaskHandle_t)task);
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
  vTaskDelete(NULL);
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
