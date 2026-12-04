/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

// The firmware's console on ESP-IDF's. Kernel threads and interrupts write to
// a ring without blocking, which a task on the other core drains into stdout:
// the stdio locks are never taken by firmware code, which a preempted kernel
// thread could otherwise hold. Input is polled from stdin into another ring.

#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "idf_host.h"
#include "idf_host_lines.h"
#include "sdkconfig.h"

#include <stdio.h>
#include <string.h>

#define TX_SIZE CONFIG_PBL_HOST_CONSOLE_BUFFER_SIZE
#define RX_SIZE 256U

static char s_tx[TX_SIZE];
static size_t s_tx_head;
static size_t s_tx_tail;
static portMUX_TYPE s_tx_lock = portMUX_INITIALIZER_UNLOCKED;
static TaskHandle_t s_tx_task;

static uint8_t s_rx[RX_SIZE];
static size_t s_rx_head;
static size_t s_rx_tail;
static portMUX_TYPE s_rx_lock = portMUX_INITIALIZER_UNLOCKED;
static bool s_rx_started;

void idf_host_console_write(const char *buf, size_t len) {
  portENTER_CRITICAL_SAFE(&s_tx_lock);
  for (size_t i = 0; i < len; i++) {
    size_t next = (s_tx_head + 1U) % TX_SIZE;
    if (next == s_tx_tail) {
      break;
    }
    s_tx[s_tx_head] = buf[i];
    s_tx_head = next;
  }
  portEXIT_CRITICAL_SAFE(&s_tx_lock);

  if (s_tx_task == NULL) {
    return;
  }
  if (xPortInIsrContext()) {
    BaseType_t woken = pdFALSE;
    vTaskNotifyGiveFromISR(s_tx_task, &woken);
    portYIELD_FROM_ISR(woken);
  } else {
    xTaskNotifyGive(s_tx_task);
  }
}

static bool prv_tx_empty(void) {
  portENTER_CRITICAL_SAFE(&s_tx_lock);
  bool empty = s_tx_head == s_tx_tail;
  portEXIT_CRITICAL_SAFE(&s_tx_lock);
  return empty;
}

void idf_host_console_flush(void) {
  for (int i = 0; i < 200 && !prv_tx_empty(); i++) {
    esp_rom_delay_us(1000);
  }
}

static void prv_tx_task(void *arg) {
  char chunk[128];

  for (;;) {
    (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    for (;;) {
      size_t n = 0;
      portENTER_CRITICAL(&s_tx_lock);
      while (n < sizeof(chunk) && s_tx_tail != s_tx_head) {
        chunk[n++] = s_tx[s_tx_tail];
        s_tx_tail = (s_tx_tail + 1U) % TX_SIZE;
      }
      portEXIT_CRITICAL(&s_tx_lock);
      if (n == 0) {
        break;
      }
      fwrite(chunk, 1, n, stdout);
    }
    fflush(stdout);
  }
}

static void prv_rx_task(void *arg) {
  for (;;) {
    int c = getchar();
    if (c == EOF) {
      clearerr(stdin);
      vTaskDelay(pdMS_TO_TICKS(20));
      continue;
    }
    portENTER_CRITICAL(&s_rx_lock);
    size_t next = (s_rx_head + 1U) % RX_SIZE;
    if (next != s_rx_tail) {
      s_rx[s_rx_head] = (uint8_t)c;
      s_rx_head = next;
    }
    portEXIT_CRITICAL(&s_rx_lock);
    idf_host_irq_raise(IDF_LINE_CONSOLE_RX);
  }
}

void pbl_uart_idf__bottom_start(void) {
  if (!s_rx_started) {
    s_rx_started = true;
    xTaskCreatePinnedToCore(prv_rx_task, "pbl_con_rx", 3072, NULL, 3, NULL, 0);
  }
}

size_t pbl_uart_idf__bottom_read(uint8_t *buf, size_t len) {
  size_t n = 0;

  portENTER_CRITICAL_SAFE(&s_rx_lock);
  while (n < len && s_rx_tail != s_rx_head) {
    buf[n++] = s_rx[s_rx_tail];
    s_rx_tail = (s_rx_tail + 1U) % RX_SIZE;
  }
  portEXIT_CRITICAL_SAFE(&s_rx_lock);
  return n;
}

void pbl_host_console_init(void) {
  setvbuf(stdout, NULL, _IOFBF, 256);
  xTaskCreatePinnedToCore(prv_tx_task, "pbl_con_tx", 3072, NULL, 3, &s_tx_task, 0);
}
