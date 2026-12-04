/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

// Host tasks making the calls into ESP-IDF that kernel threads cannot make,
// one task per queue, on the core the kernel does not run on.

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "idf_host.h"
#include "idf_host_lines.h"
#include "sdkconfig.h"

struct queue {
  const char *name;
  UBaseType_t prio;
  TaskHandle_t task;
  struct idf_host_call *head;
  struct idf_host_call *tail;
};

static struct queue s_queues[IDF_HOST_CALL_QUEUES] = {
  [IDF_HOST_CALL_QUEUE_IO] = {.name = "pbl_io", .prio = CONFIG_PBL_HOST_CALL_IO_PRIO},
  [IDF_HOST_CALL_QUEUE_DISPLAY] = {.name = "pbl_disp", .prio = CONFIG_PBL_HOST_CALL_DISPLAY_PRIO},
};
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static struct idf_host_call *s_done;

void idf_host_call_submit(unsigned int queue, struct idf_host_call *call) {
  struct queue *q = &s_queues[queue];

  call->next = NULL;
  call->finished = 0U;
  portENTER_CRITICAL_SAFE(&s_lock);
  if (q->tail != NULL) {
    q->tail->next = call;
  } else {
    q->head = call;
  }
  q->tail = call;
  portEXIT_CRITICAL_SAFE(&s_lock);

  if (xPortInIsrContext()) {
    BaseType_t woken = pdFALSE;
    vTaskNotifyGiveFromISR(q->task, &woken);
    portYIELD_FROM_ISR(woken);
  } else {
    xTaskNotifyGive(q->task);
  }
}

struct idf_host_call *idf_host_call_take_done(void) {
  portENTER_CRITICAL_SAFE(&s_lock);
  struct idf_host_call *call = s_done;
  if (call != NULL) {
    s_done = call->next;
  }
  portEXIT_CRITICAL_SAFE(&s_lock);
  return call;
}

static struct idf_host_call *prv_pop(struct queue *q) {
  portENTER_CRITICAL(&s_lock);
  struct idf_host_call *call = q->head;
  if (call != NULL) {
    q->head = call->next;
    if (q->head == NULL) {
      q->tail = NULL;
    }
  }
  portEXIT_CRITICAL(&s_lock);
  return call;
}

static void prv_task(void *arg) {
  struct queue *q = arg;

  for (;;) {
    struct idf_host_call *call = prv_pop(q);
    if (call == NULL) {
      (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      continue;
    }

    call->fn(call->arg);

    if (call->done == NULL) {
      // The caller polls, and the call is gone once it sees this.
      call->finished = 1U;
      continue;
    }
    portENTER_CRITICAL(&s_lock);
    call->next = s_done;
    s_done = call;
    portEXIT_CRITICAL(&s_lock);
    idf_host_irq_raise(IDF_LINE_CALL);
  }
}

void pbl_host_call_init(void) {
  for (unsigned int i = 0; i < IDF_HOST_CALL_QUEUES; i++) {
    struct queue *q = &s_queues[i];
    xTaskCreatePinnedToCore(prv_task, q->name, CONFIG_PBL_HOST_CALL_STACK_SIZE, q, q->prio,
                            &q->task, CONFIG_PBL_HOST_CALL_CORE);
    configASSERT(q->task != NULL);
  }
}
