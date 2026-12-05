/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

// The bottom half of third_party/nimble/transport/hci_idf.c: ESP-IDF's
// Bluetooth controller, through its virtual HCI. What the controller sends is
// rung for the firmware, which drains it from IDF_LINE_BT.

#include "esp_bt.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "idf_host.h"
#include "idf_host_lines.h"

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define RX_SIZE         2048U
#define SEND_TIMEOUT_MS 2000U

static const char *TAG = "pbl_bt";

static uint8_t s_rx[RX_SIZE];
static size_t s_rx_head;
static size_t s_rx_tail;
static portMUX_TYPE s_rx_lock = portMUX_INITIALIZER_UNLOCKED;

// Given when the controller can take a packet.
static StaticSemaphore_t s_send_sem_buf;
static SemaphoreHandle_t s_send_sem;

static void prv_send_available(void) {
  xSemaphoreGive(s_send_sem);
}

// Ring a packet, or nothing of it.
static bool prv_rx_put(const uint8_t *data, size_t len) {
  bool put = false;

  portENTER_CRITICAL(&s_rx_lock);
  size_t space = (s_rx_tail + RX_SIZE - s_rx_head - 1U) % RX_SIZE;
  if (len <= space) {
    size_t first = RX_SIZE - s_rx_head;
    if (first > len) {
      first = len;
    }
    memcpy(&s_rx[s_rx_head], data, first);
    memcpy(s_rx, &data[first], len - first);
    s_rx_head = (s_rx_head + len) % RX_SIZE;
    put = true;
  }
  portEXIT_CRITICAL(&s_rx_lock);

  return put;
}

// Called on the controller's task: it waits while the firmware drains the ring.
static int prv_recv(uint8_t *data, uint16_t len) {
  if (len >= RX_SIZE) {
    ESP_LOGE(TAG, "packet of %u bytes dropped", len);
    return 0;
  }

  while (!prv_rx_put(data, len)) {
    idf_host_irq_raise(IDF_LINE_BT);
    vTaskDelay(1);
  }
  idf_host_irq_raise(IDF_LINE_BT);

  return 0;
}

static const esp_vhci_host_callback_t s_vhci_cb = {
  .notify_host_send_available = prv_send_available,
  .notify_host_recv = prv_recv,
};

int nimble_hci_idf__bottom_init(void) {
  esp_bt_controller_config_t cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
  esp_err_t err;

  s_send_sem = xSemaphoreCreateBinaryStatic(&s_send_sem_buf);
  xSemaphoreGive(s_send_sem);

  err = esp_bt_controller_init(&cfg);
  if (err == ESP_OK) {
    err = esp_bt_controller_enable(ESP_BT_MODE_BLE);
  }
  if (err == ESP_OK) {
    err = esp_vhci_host_register_callback(&s_vhci_cb);
  }
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "controller start: %s", esp_err_to_name(err));
    return -EIO;
  }

  return 0;
}

int nimble_hci_idf__bottom_send(const uint8_t *pkt, size_t len) {
  if (xSemaphoreTake(s_send_sem, pdMS_TO_TICKS(SEND_TIMEOUT_MS)) != pdTRUE) {
    return -ETIMEDOUT;
  }
  esp_vhci_host_send_packet((uint8_t *)pkt, (uint16_t)len);

  return 0;
}

size_t nimble_hci_idf__bottom_read(uint8_t *buf, size_t len) {
  size_t n = 0U;

  portENTER_CRITICAL_SAFE(&s_rx_lock);
  while (n < len && s_rx_tail != s_rx_head) {
    size_t chunk = (s_rx_head > s_rx_tail) ? (s_rx_head - s_rx_tail) : (RX_SIZE - s_rx_tail);
    if (chunk > len - n) {
      chunk = len - n;
    }
    memcpy(&buf[n], &s_rx[s_rx_tail], chunk);
    s_rx_tail = (s_rx_tail + chunk) % RX_SIZE;
    n += chunk;
  }
  portEXIT_CRITICAL_SAFE(&s_rx_lock);

  return n;
}
