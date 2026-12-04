/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

// The Watchy's bottom halves in Espressif's QEMU, which has none of its
// peripherals: the display keeps its frame in memory, for the QEMU monitor to
// save (pmemsave of the address logged at boot), and the rest stand still.

#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_log.h"
#include "watchy.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define FRAME_BYTES (200 * 200 / 8)

static const char *TAG = "watchy_qemu";

//! What the panel would show: rows of 25 bytes, the leftmost pixel in the MSB, 1 for white.
uint8_t watchy_qemu_frame[FRAME_BYTES];
//! Frames shown so far.
volatile uint32_t watchy_qemu_frames;

void watchy_init(void) {
  ESP_ERROR_CHECK(gpio_install_isr_service(0));
}

int pbl_display_idf__bottom_init(uint16_t width, uint16_t height) {
  ESP_LOGI(TAG, "frame at %p, %d bytes; count at %p", watchy_qemu_frame, FRAME_BYTES,
           &watchy_qemu_frames);
  return 0;
}

void pbl_display_idf__bottom_present(const uint8_t *frame) {
  memcpy(watchy_qemu_frame, frame, sizeof(watchy_qemu_frame));
  watchy_qemu_frames++;
}

void pbl_display_idf__bottom_enable(bool on) {
}

int pbl_input_idf_keys__bottom_init(void) {
  return 0;
}

uint32_t pbl_input_idf_keys__bottom_read(void) {
  return 0U;
}

int pbl_vibe_idf__bottom_init(void) {
  return 0;
}

void pbl_vibe_idf__bottom_set(uint8_t percent) {
  ESP_LOGI(TAG, "vibe %u%%", percent);
}

int pbl_charger_idf__bottom_init(void) {
  return 0;
}

bool pbl_charger_idf__bottom_is_online(void) {
  return false;
}

int pbl_charger_idf__bottom_is_charging(bool *charging) {
  *charging = false;
  return 0;
}

int pbl_charger_idf__bottom_read_mv(int32_t *mv) {
  *mv = 3900;
  return 0;
}

int pbl_accel_idf__bottom_init(void) {
  return 0;
}

int pbl_accel_idf__bottom_set_interval(uint32_t *interval_us) {
  return 0;
}

// Lying face up.
int pbl_accel_idf__bottom_read(int16_t xyz[3]) {
  xyz[0] = 0;
  xyz[1] = 0;
  xyz[2] = -1000;
  return 0;
}

int pbl_accel_idf__bottom_fifo(int16_t *xyz, uint16_t max, uint16_t *count) {
  *count = 0U;
  return 0;
}
