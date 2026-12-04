/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include <pbl/drivers/vibe/idf.h>

#include <idf_host.h>
#include <pbl_arch_idf.h>

struct prv_op {
  uint8_t percent;
  int ret;
};

static void prv_init_fn(void *arg) {
  struct prv_op *op = arg;

  op->ret = pbl_vibe_idf__bottom_init();
}

static void prv_set_fn(void *arg) {
  struct prv_op *op = arg;

  pbl_vibe_idf__bottom_set(op->percent);
}

static int prv_init(const struct pbl_vibe *vibe) {
  struct prv_op op = {};

  pbl_idf_call(IDF_HOST_CALL_QUEUE_IO, prv_init_fn, &op);

  return op.ret;
}

// The motor turns one way only: a negative strength, to brake, stops it.
static int prv_start(const struct pbl_vibe *vibe, int8_t strength) {
  struct prv_op op = {.percent = (strength > 0) ? (uint8_t)strength : 0U};

  pbl_idf_call(IDF_HOST_CALL_QUEUE_IO, prv_set_fn, &op);

  return 0;
}

static int prv_stop(const struct pbl_vibe *vibe) {
  struct prv_op op = {};

  pbl_idf_call(IDF_HOST_CALL_QUEUE_IO, prv_set_fn, &op);

  return 0;
}

static const struct pbl_vibe_ops s_ops = {
  .init = prv_init,
  .start = prv_start,
  .stop = prv_stop,
};

PBL_VIBE_STATE_DEFINE(pbl_vibe_idf);
const struct pbl_vibe pbl_vibe_idf =
    PBL_VIBE_INIT(pbl_vibe_idf, "vibe", nullptr, &s_ops, VIBE_STRENGTH_OFF);
PBL_DEVICE_REGISTER(pbl_vibe_idf, &pbl_vibe_idf.dev);
