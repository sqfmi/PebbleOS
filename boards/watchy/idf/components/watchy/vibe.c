/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

// The bottom half of drivers/vibe/idf.c: the motor on GPIO17, driven by PWM.

#include "driver/ledc.h"

#include <errno.h>
#include <stdint.h>

#define PIN      17
#define MODE     LEDC_LOW_SPEED_MODE
#define TIMER    LEDC_TIMER_1
#define CHANNEL  LEDC_CHANNEL_1
#define DUTY_MAX ((1U << 10) - 1U)

int pbl_vibe_idf__bottom_init(void) {
  const ledc_timer_config_t timer = {
    .speed_mode = MODE,
    .duty_resolution = LEDC_TIMER_10_BIT,
    .timer_num = TIMER,
    .freq_hz = 1000,
    .clk_cfg = LEDC_AUTO_CLK,
  };
  const ledc_channel_config_t channel = {
    .gpio_num = PIN,
    .speed_mode = MODE,
    .channel = CHANNEL,
    .intr_type = LEDC_INTR_DISABLE,
    .timer_sel = TIMER,
    .duty = 0,
  };

  if (ledc_timer_config(&timer) != ESP_OK || ledc_channel_config(&channel) != ESP_OK) {
    return -EIO;
  }

  return 0;
}

void pbl_vibe_idf__bottom_set(uint8_t percent) {
  uint32_t duty = (percent >= 100U) ? DUTY_MAX : (percent * DUTY_MAX) / 100U;

  (void)ledc_set_duty(MODE, CHANNEL, duty);
  (void)ledc_update_duty(MODE, CHANNEL);
}
