/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include <errno.h>
#include <inttypes.h>
#include <string.h>

#include <pbl/drivers/flash.h>
#include <pbl/drivers/flash/idf.h>
#include <pbl/logging/logging.h>

#include <idf_host.h>
#include <pbl_arch_idf.h>

PBL_LOG_MODULE_DECLARE(driver_flash, CONFIG_DRIVER_FLASH_LOG_LEVEL);

static const struct pbl_flash_geometry s_geometry = {
  .size = CONFIG_FLASH_IDF_SIZE,
  .page_size = PAGE_SIZE_BYTES,
  .sector_size = SECTOR_SIZE_BYTES,
  .subsector_size = SUBSECTOR_SIZE_BYTES,
  .sector_erase_ms = 400U,
  .subsector_erase_ms = 45U,
};

static bool s_ready;
static const uint8_t *s_map;

struct prv_op {
  uint32_t addr;
  void *buf;
  size_t len;
  int ret;
};

static void prv_init_fn(void *arg) {
  int *ret = arg;
  uint32_t size = 0U;
  const void *map = nullptr;

  *ret = pbl_flash_idf__bottom_init(&size, &map);
  if (*ret == 0 && size < CONFIG_FLASH_IDF_SIZE) {
    PBL_LOG_ERR("partition of %" PRIu32 " bytes, smaller than the flash", size);
    *ret = -ENODEV;
  }
  s_map = map;
}

static void prv_read_fn(void *arg) {
  struct prv_op *op = arg;

  op->ret = pbl_flash_idf__bottom_read(op->addr, op->buf, op->len);
}

static void prv_write_fn(void *arg) {
  struct prv_op *op = arg;

  op->ret = pbl_flash_idf__bottom_write(op->addr, op->buf, op->len);
}

static void prv_erase_fn(void *arg) {
  struct prv_op *op = arg;

  op->ret = pbl_flash_idf__bottom_erase(op->addr, (uint32_t)op->len);
}

static int prv_init(const struct pbl_flash *flash) {
  int ret = 0;

  if (!s_ready) {
    pbl_idf_call(IDF_HOST_CALL_QUEUE_IO, prv_init_fn, &ret);
    s_ready = ret == 0;
  }

  return ret;
}

static int prv_read(const struct pbl_flash *flash, uint32_t addr, void *buf, size_t len) {
  if (s_map != nullptr) {
    memcpy(buf, &s_map[addr], len);
    return 0;
  }

  struct prv_op op = {.addr = addr, .buf = buf, .len = len};

  pbl_idf_call(IDF_HOST_CALL_QUEUE_IO, prv_read_fn, &op);

  return op.ret;
}

static int prv_write(const struct pbl_flash *flash, uint32_t addr, const void *buf, size_t len) {
  struct prv_op op = {.addr = addr, .buf = (void *)buf, .len = len};

  pbl_idf_call(IDF_HOST_CALL_QUEUE_IO, prv_write_fn, &op);

  return op.ret;
}

static int prv_erase(const struct pbl_flash *flash, uint32_t addr, uint32_t size) {
  struct prv_op op = {.addr = addr, .len = size};

  pbl_idf_call(IDF_HOST_CALL_QUEUE_IO, prv_erase_fn, &op);

  return op.ret;
}

static const struct pbl_flash_ops s_ops = {
  .init = prv_init,
  .read = prv_read,
  .write = prv_write,
  .erase = prv_erase,
};

PBL_FLASH_STATE_DEFINE(pbl_flash_idf);
const struct pbl_flash pbl_flash_idf =
    PBL_FLASH_INIT(pbl_flash_idf, "flash", nullptr, &s_ops, &s_geometry, nullptr, nullptr);
PBL_DEVICE_REGISTER(pbl_flash_idf, &pbl_flash_idf.dev);
