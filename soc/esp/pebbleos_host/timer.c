/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

// The bottom half of drivers/timer/idf.c: a one-shot esp_timer.

#include "esp_timer.h"
#include "idf_host.h"
#include "idf_host_lines.h"

#include <stdint.h>

static esp_timer_handle_t s_timer;

static void prv_fire(void *arg) {
  idf_host_irq_raise(IDF_LINE_TIMER);
}

void pbl_host_timer_init(void) {
  const esp_timer_create_args_t args = {
    .callback = prv_fire,
    .dispatch_method = ESP_TIMER_TASK,
    .name = "pbl_clockevent",
    .skip_unhandled_events = true,
  };
  ESP_ERROR_CHECK(esp_timer_create(&args, &s_timer));
}

// Called with the firmware's interrupt lock held, so never twice at once.
void pbl_timer_idf__bottom_set(uint64_t deadline_us) {
  (void)esp_timer_stop(s_timer);
  if (deadline_us == UINT64_MAX) {
    return;
  }
  int64_t now = esp_timer_get_time();
  uint64_t delta = (deadline_us > (uint64_t)now) ? deadline_us - (uint64_t)now : 0U;
  // A deadline already past fires at once.
  if (delta == 0U) {
    idf_host_irq_raise(IDF_LINE_TIMER);
    return;
  }
  ESP_ERROR_CHECK(esp_timer_start_once(s_timer, delta));
}
