/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include <stdint.h>

#include <pbl/drivers/timer/idf.h>

#include <idf_host.h>
#include <idf_host_lines.h>
#include <pbl_arch_idf.h>

#define HOST_HZ 1000000U

// Host uptime of the pending event, UINT64_MAX if none: the line may still be
// raised for an event since replaced.
static uint64_t s_deadline_us = UINT64_MAX;

static int prv_cs_init(const struct pbl_device *dev);
static int prv_ce_init(const struct pbl_device *dev);

static uint32_t prv_read(const struct pbl_clocksource *cs) {
  return (uint32_t)idf_host_uptime_us();
}

static const struct pbl_clocksource_ops s_cs_ops = {
  .read = prv_read,
};

PBL_DEVICE_STATE_DEFINE(pbl_timer_idf_cs);
const struct pbl_clocksource pbl_timer_idf_cs =
    PBL_CLOCKSOURCE_INIT(pbl_timer_idf_cs, "esp_timer", prv_cs_init, nullptr, &s_cs_ops, 32);
PBL_DEVICE_REGISTER(pbl_timer_idf_cs, &pbl_timer_idf_cs.dev);

static void prv_set_next(const struct pbl_clockevent *ce, uint32_t delta) {
  s_deadline_us = idf_host_uptime_us() + delta;
  pbl_timer_idf__bottom_set(s_deadline_us);
}

static void prv_shutdown(const struct pbl_clockevent *ce) {
  s_deadline_us = UINT64_MAX;
  pbl_timer_idf__bottom_set(UINT64_MAX);
}

static const struct pbl_clockevent_ops s_ce_ops = {
  .set_next = prv_set_next,
  .shutdown = prv_shutdown,
};

PBL_DEVICE_STATE_DEFINE(pbl_timer_idf_ce);
const struct pbl_clockevent pbl_timer_idf_ce = PBL_CLOCKEVENT_INIT(
    pbl_timer_idf_ce, "esp_timer", prv_ce_init, nullptr, &s_ce_ops, 1U, UINT32_MAX);
PBL_DEVICE_REGISTER(pbl_timer_idf_ce, &pbl_timer_idf_ce.dev);

static void prv_isr(void *arg) {
  if (s_deadline_us > idf_host_uptime_us()) {
    return;
  }
  s_deadline_us = UINT64_MAX;
  pbl_clockevent_handler(&pbl_timer_idf_ce);
}

static int prv_cs_init(const struct pbl_device *dev) {
  pbl_clocksource_set_hz(&pbl_timer_idf_cs, HOST_HZ);

  return 0;
}

static int prv_ce_init(const struct pbl_device *dev) {
  pbl_clockevent_set_hz(&pbl_timer_idf_ce, HOST_HZ);
  pbl_idf_irq_connect(IDF_LINE_TIMER, prv_isr, nullptr);

  return 0;
}
