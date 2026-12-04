/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include <errno.h>
#include <string.h>

#include <pbl/drivers/display/idf.h>

#include <idf_host.h>
#include <pbl_arch_idf.h>

#define WIDTH       CONFIG_DISPLAY_IDF_WIDTH
#define HEIGHT      CONFIG_DISPLAY_IDF_HEIGHT
#define PANEL_PITCH (WIDTH / 8)

static_assert((WIDTH % 8) == 0, "whole bytes per row");

// What the panel shows: rows of the panel's own format.
static uint8_t s_frame[PANEL_PITCH * HEIGHT];
static bool s_rotated;
static bool s_enabled;
static struct idf_host_call s_call;
static int s_init_ret;

static void prv_init_fn(void *arg) {
  s_init_ret = pbl_display_idf__bottom_init(WIDTH, HEIGHT);
}

static void prv_present_fn(void *arg) {
  pbl_display_idf__bottom_present(s_frame);
}

static void prv_enable_fn(void *arg) {
  pbl_display_idf__bottom_enable(*(const bool *)arg);
}

static void prv_presented(struct idf_host_call *call) {
  pbl_display_complete(IDF_DISPLAY, 0);
}

static uint8_t prv_reverse(uint8_t b) {
  b = (uint8_t)(((b & 0xf0U) >> 4) | ((b & 0x0fU) << 4));
  b = (uint8_t)(((b & 0xccU) >> 2) | ((b & 0x33U) << 2));
  return (uint8_t)(((b & 0xaaU) >> 1) | ((b & 0x55U) << 1));
}

static int prv_init(const struct pbl_display *disp) {
  pbl_idf_call(IDF_HOST_CALL_QUEUE_DISPLAY, prv_init_fn, nullptr);
  s_enabled = s_init_ret == 0;

  return s_init_ret;
}

static int prv_set_enabled(bool on) {
  pbl_idf_call(IDF_HOST_CALL_QUEUE_DISPLAY, prv_enable_fn, &on);
  s_enabled = on;

  return 0;
}

static int prv_enable(const struct pbl_display *disp) {
  return prv_set_enabled(true);
}

static int prv_disable(const struct pbl_display *disp) {
  return prv_set_enabled(false);
}

static int prv_set_rotated(const struct pbl_display *disp, bool rotated) {
  s_rotated = rotated;

  return 0;
}

// Framebuffer rows have their leftmost pixel in the least significant bit, panel rows in the most
// significant: turned by 180 degrees, the bytes of a row swap ends instead.
static int prv_update(const struct pbl_display *disp, const struct pbl_display_buffer *buf,
                      uint16_t y0, uint16_t y1) {
  for (uint16_t y = y0; y <= y1; y++) {
    const uint8_t *src = &buf->data[y * buf->pitch];

    if (s_rotated) {
      uint8_t *dst = &s_frame[(HEIGHT - 1U - y) * PANEL_PITCH];
      for (uint16_t i = 0U; i < PANEL_PITCH; i++) {
        dst[PANEL_PITCH - 1U - i] = src[i];
      }
    } else {
      uint8_t *dst = &s_frame[y * PANEL_PITCH];
      for (uint16_t i = 0U; i < PANEL_PITCH; i++) {
        dst[i] = prv_reverse(src[i]);
      }
    }
  }

  if (!s_enabled) {
    pbl_display_complete(disp, 0);
    return 0;
  }

  s_call = (struct idf_host_call){.fn = prv_present_fn, .done = prv_presented};
  idf_host_call_submit(IDF_HOST_CALL_QUEUE_DISPLAY, &s_call);

  return 0;
}

static int prv_clear(const struct pbl_display *disp) {
  memset(s_frame, 0xff, sizeof(s_frame));
  if (s_enabled) {
    pbl_idf_call(IDF_HOST_CALL_QUEUE_DISPLAY, prv_present_fn, nullptr);
  }

  return 0;
}

static const struct pbl_display_ops s_ops = {
  .init = prv_init,
  .enable = prv_enable,
  .disable = prv_disable,
  .set_rotated = prv_set_rotated,
  .update = prv_update,
  .clear = prv_clear,
};

PBL_DISPLAY_STATE_DEFINE(pbl_display_idf);
const struct pbl_display pbl_display_idf = PBL_DISPLAY_INIT(
    pbl_display_idf, "display", nullptr, &s_ops, WIDTH, HEIGHT, PBL_DISPLAY_FORMAT_MONO, false);
PBL_DEVICE_REGISTER(pbl_display_idf, &pbl_display_idf.dev);
