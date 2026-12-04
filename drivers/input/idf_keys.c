/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include <pbl/device.h>
#include <pbl/drivers/input/idf_keys.h>
#include <pbl/input/input.h>
#include <pbl/kernel/timer.h>

#include <idf_host.h>
#include <idf_host_lines.h>
#include <pbl_arch_idf.h>

static const uint16_t s_codes[] = {
  PBL_INPUT_KEY_BACK,
  PBL_INPUT_KEY_UP,
  PBL_INPUT_KEY_SELECT,
  PBL_INPUT_KEY_DOWN,
};

static struct pbl_timer s_debounce;
static uint32_t s_pressed;
static int s_init_ret;

static void prv_debounced(struct pbl_timer *timer) {
  uint32_t pressed = pbl_input_idf_keys__bottom_read();
  uint32_t changed = pressed ^ s_pressed;

  s_pressed = pressed;
  for (unsigned int i = 0U; i < (sizeof(s_codes) / sizeof(s_codes[0])); i++) {
    if ((changed & (1U << i)) != 0U) {
      pbl_input_report_key(s_codes[i], (pressed & (1U << i)) != 0U, true);
    }
  }
}

static void prv_isr(void *arg) {
  pbl_timer_start(&s_debounce, PBL_MSEC(CONFIG_INPUT_IDF_KEYS_DEBOUNCE_MS));
}

static void prv_init_fn(void *arg) {
  s_init_ret = pbl_input_idf_keys__bottom_init();
}

static int prv_init(const struct pbl_device *dev) {
  pbl_timer_init(&s_debounce, prv_debounced);
  pbl_idf_irq_connect(IDF_LINE_BUTTONS, prv_isr, nullptr);
  pbl_idf_call(IDF_HOST_CALL_QUEUE_IO, prv_init_fn, nullptr);

  return s_init_ret;
}

PBL_DEVICE_STATE_DEFINE(input_idf_keys);
static const struct pbl_device input_idf_keys =
    PBL_DEVICE_INIT_CLASS(input_idf_keys, "input_idf_keys", prv_init, nullptr, &pbl_input_class);
PBL_DEVICE_REGISTER(input_idf_keys, &input_idf_keys);
