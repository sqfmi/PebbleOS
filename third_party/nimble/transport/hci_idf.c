/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

// H4 HCI to the controller of ESP-IDF's Bluetooth component, through its VHCI
// interface. The controller runs on the host's other core: the bottom half
// rings what it sends and raises IDF_LINE_BT, and packets go to it through a
// host task, as ESP-IDF calls do.

#include "hci_alloc.h"

#include <errno.h>
#include <stdatomic.h>
#include <stdint.h>
#include <string.h>

#include <pbl/kernel/assert.h>
#include <pbl/kernel/mutex.h>
#include <pbl/kernel/sem.h>
#include <pbl/kernel/thread.h>
#include <pbl/logging/logging.h>
#include <pbl/util/math.h>

// clang-format off
#include <os/os_mbuf.h>
// clang-format on
#include <idf_host.h>
#include <idf_host_lines.h>
#include <nimble/hci_common.h>
#include <nimble/nimble_port_pebble.h>
#include <nimble/transport.h>
#include <nimble/transport/hci_h4.h>
#include <nimble/transport_impl.h>
#include <pbl_arch_idf.h>

PBL_LOG_MODULE_DECLARE(nimble, CONFIG_NIMBLE_LOG_LEVEL);

// Bottom half, made on a host task: starts the controller. Returns 0 or a negative errno.
int nimble_hci_idf__bottom_init(void);
// Bottom half, made on a host task: hands the controller an H4 packet, once it can take one.
// Returns 0 or a negative errno.
int nimble_hci_idf__bottom_send(const uint8_t *pkt, size_t len);
// Bottom half, any context: takes up to @p len bytes the controller sent.
size_t nimble_hci_idf__bottom_read(uint8_t *buf, size_t len);

// The largest packet the host sends, with its H4 type.
#define TX_SIZE                                    \
  (1U + PBL_MAX(sizeof(struct ble_hci_cmd) + 255U, \
                BLE_HCI_DATA_HDR_SZ + MYNEWT_VAL(BLE_TRANSPORT_ACL_SIZE)))

#define RX_CHUNK 256U

struct prv_send {
  size_t len;
  int ret;
};

static struct pbl_thread s_hci_thread;
PBL_THREAD_STACK_DEFINE(s_hci_task_stack, CONFIG_NIMBLE_HCI_THREAD_STACK_SIZE);
static PBL_SEM_DEFINE(s_rx_ready, 0, 1);
// Given once the controller runs, and given back by each waiter.
static PBL_SEM_DEFINE(s_ctrl_ready, 0, 1);
static atomic_bool s_ctrl_up;
// Held while s_tx is in use.
static PBL_MUTEX_DEFINE(s_tx_lock);
static struct hci_h4_sm s_hci_h4sm;

static uint8_t s_tx[TX_SIZE];
static uint8_t s_rx[RX_CHUNK];

static int prv_hci_frame_cb(uint8_t pkt_type, void *data) {
  switch (pkt_type) {
    case HCI_H4_EVT:
      return ble_transport_to_hs_evt(data);
    case HCI_H4_ACL:
      return ble_transport_to_hs_acl(data);
    default:
      PBL_ASSERT(false, "HCI packet type %u", pkt_type);
  }

  return -1;
}

static void prv_rx_isr(void *arg) {
  pbl_sem_give(&s_rx_ready);
}

static void prv_init_fn(void *arg) {
  int *ret = arg;

  *ret = nimble_hci_idf__bottom_init();
}

static void prv_send_fn(void *arg) {
  struct prv_send *op = arg;

  op->ret = nimble_hci_idf__bottom_send(s_tx, op->len);
}

// Starting the controller calibrates the radio, so it is not done by ble_transport_ll_init().
static void prv_hci_task_main(void *unused) {
  int ret = 0;

  pbl_idf_call(IDF_HOST_CALL_QUEUE_IO, prv_init_fn, &ret);
  PBL_ASSERT(ret == 0, "Controller start failed (%d)", ret);

  atomic_store_explicit(&s_ctrl_up, true, memory_order_release);
  pbl_sem_give(&s_ctrl_ready);

  while (true) {
    size_t len;

    pbl_sem_take(&s_rx_ready, PBL_FOREVER);

    while ((len = nimble_hci_idf__bottom_read(s_rx, sizeof(s_rx))) > 0U) {
      const uint8_t *data = s_rx;

      while (len > 0U) {
        // The allocators wait for a buffer, so this is not expected to fail.
        int consumed = hci_h4_sm_rx(&s_hci_h4sm, data, len);
        if (consumed <= 0) {
          PBL_LOG_ERR("hci_h4_sm_rx returned %d", consumed);
          break;
        }
        data += consumed;
        len -= (size_t)consumed;
      }
    }
  }
}

// Takes s_tx, once the controller runs.
static void prv_tx_begin(void) {
  if (!atomic_load_explicit(&s_ctrl_up, memory_order_acquire)) {
    pbl_sem_take(&s_ctrl_ready, PBL_FOREVER);
    pbl_sem_give(&s_ctrl_ready);
  }

  pbl_mutex_lock(&s_tx_lock, PBL_FOREVER);
}

// Sends the @p len bytes of s_tx and gives it back.
static int prv_tx_end(size_t len) {
  struct prv_send op = {.len = len};

  pbl_idf_call(IDF_HOST_CALL_QUEUE_IO, prv_send_fn, &op);
  pbl_mutex_unlock(&s_tx_lock);

  return op.ret;
}

static int prv_write_mbuf(uint8_t h4_type, struct os_mbuf *om) {
  size_t len = OS_MBUF_PKTLEN(om);
  int ret = -EMSGSIZE;

  if (1U + len <= sizeof(s_tx)) {
    prv_tx_begin();
    s_tx[0] = h4_type;
    (void)os_mbuf_copydata(om, 0, (int)len, &s_tx[1]);
    ret = prv_tx_end(1U + len);
  }

  os_mbuf_free_chain(om);

  return ret;
}

void ble_transport_ll_init(void) {
  nimble_hci__alloc_init();
  hci_h4_sm_init(&s_hci_h4sm, &nimble_hci__allocs_from_ll, prv_hci_frame_cb);

  pbl_idf_irq_connect(IDF_LINE_BT, prv_rx_isr, nullptr);

  struct pbl_thread_attr attr = {
    .name = "NimbleHCI",
    .entry = prv_hci_task_main,
    .prio = CONFIG_NIMBLE_HCI_THREAD_PRIO,
    .privileged = true,
    .stack = s_hci_task_stack,
    .stack_size = sizeof(s_hci_task_stack),
  };

  PBL_ASSERTN(pbl_thread_create(&s_hci_thread, &attr) == 0);
}

int ble_transport_to_ll_cmd_impl(void *buf) {
  struct ble_hci_cmd *cmd = buf;
  size_t len = sizeof(*cmd) + cmd->length;
  int ret;

  prv_tx_begin();
  s_tx[0] = HCI_H4_CMD;
  memcpy(&s_tx[1], cmd, len);
  ret = prv_tx_end(1U + len);

  ble_transport_free(buf);

  if (ret != 0) {
    PBL_LOG_ERR("Failed to write HCI CMD (%d)", ret);
    return BLE_ERR_MEM_CAPACITY;
  }

  return 0;
}

int ble_transport_to_ll_acl_impl(struct os_mbuf *om) {
  int ret = prv_write_mbuf(HCI_H4_ACL, om);

  if (ret != 0) {
    PBL_LOG_ERR("Failed to write HCI ACL (%d)", ret);
    return BLE_ERR_MEM_CAPACITY;
  }

  return 0;
}

int ble_transport_to_ll_iso_impl(struct os_mbuf *om) {
  int ret = prv_write_mbuf(HCI_H4_ISO, om);

  if (ret != 0) {
    PBL_LOG_ERR("Failed to write HCI ISO (%d)", ret);
    return BLE_ERR_MEM_CAPACITY;
  }

  return 0;
}

struct pbl_thread *nimble_port_pebble_hci_thread(void) {
  return &s_hci_thread;
}
