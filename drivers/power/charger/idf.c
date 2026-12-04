/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include <pbl/drivers/power/charger/idf.h>
#include <pbl/kernel/work.h>

#include <idf_host.h>
#include <idf_host_lines.h>
#include <pbl_arch_idf.h>

struct prv_op {
  bool charging;
  int32_t mv;
  int ret;
};

static struct pbl_work s_online_work;

static void prv_online_changed(struct pbl_work *work) {
  pbl_charger_report_online_changed(IDF_CHARGER);
}

static void prv_isr(void *arg) {
  (void)pbl_work_submit(&pbl_sys_workq, &s_online_work);
}

static void prv_init_fn(void *arg) {
  struct prv_op *op = arg;

  op->ret = pbl_charger_idf__bottom_init();
}

static void prv_charging_fn(void *arg) {
  struct prv_op *op = arg;

  op->ret = pbl_charger_idf__bottom_is_charging(&op->charging);
}

static void prv_read_fn(void *arg) {
  struct prv_op *op = arg;

  op->ret = pbl_charger_idf__bottom_read_mv(&op->mv);
}

static int prv_init(const struct pbl_charger *charger) {
  struct prv_op op = {};

  pbl_work_init(&s_online_work, prv_online_changed);
  pbl_idf_irq_connect(IDF_LINE_POWER, prv_isr, nullptr);
  pbl_idf_call(IDF_HOST_CALL_QUEUE_IO, prv_init_fn, &op);

  return op.ret;
}

static int prv_is_online(const struct pbl_charger *charger, bool *online) {
  *online = pbl_charger_idf__bottom_is_online();

  return 0;
}

// Without external power, nothing charges; with it, a battery that does not is full.
static int prv_get_status(const struct pbl_charger *charger, enum pbl_charger_status *status) {
  struct prv_op op = {};

  if (!pbl_charger_idf__bottom_is_online()) {
    *status = PBL_CHARGER_STATUS_UNKNOWN;
    return 0;
  }

  pbl_idf_call(IDF_HOST_CALL_QUEUE_IO, prv_charging_fn, &op);
  if (op.ret != 0) {
    return op.ret;
  }

  *status = op.charging ? PBL_CHARGER_STATUS_CONSTANT_CURRENT : PBL_CHARGER_STATUS_FULL;

  return 0;
}

static int prv_get_measurements(const struct pbl_charger *charger,
                                struct pbl_charger_measurements *meas) {
  struct prv_op op = {};

  pbl_idf_call(IDF_HOST_CALL_QUEUE_IO, prv_read_fn, &op);
  if (op.ret != 0) {
    return op.ret;
  }

  meas->voltage_mv = op.mv;
  meas->current_ua = 0;
  meas->temp_mc = 25000;

  return 0;
}

static const struct pbl_charger_ops s_ops = {
  .init = prv_init,
  .is_online = prv_is_online,
  .get_status = prv_get_status,
  .get_measurements = prv_get_measurements,
};

PBL_CHARGER_STATE_DEFINE(pbl_charger_idf);
const struct pbl_charger pbl_charger_idf =
    PBL_CHARGER_INIT(pbl_charger_idf, "charger", nullptr, &s_ops);
PBL_DEVICE_REGISTER(pbl_charger_idf, &pbl_charger_idf.dev);
