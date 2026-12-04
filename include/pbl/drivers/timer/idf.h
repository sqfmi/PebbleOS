/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include <stdint.h>

#include <pbl/drivers/timer/driver.h>

/**
 * @defgroup drivers_timer_idf ESP-IDF timer
 * @ingroup drivers_timer
 * @brief Clock source and clock event device on ESP-IDF's high resolution timer.
 * @{
 */

/** @cond INTERNAL_HIDDEN */
extern const struct pbl_clocksource pbl_timer_idf_cs;
extern const struct pbl_clockevent pbl_timer_idf_ce;

//! Bottom half: raises IDF_LINE_TIMER at @p deadline_us of idf_host_uptime_us(), UINT64_MAX for
//! never.
void pbl_timer_idf__bottom_set(uint64_t deadline_us);
/** @endcond */

/** @brief The ESP-IDF clock source. */
#define IDF_CLOCKSOURCE (&pbl_timer_idf_cs)

/** @brief The ESP-IDF clock event device. */
#define IDF_CLOCKEVENT (&pbl_timer_idf_ce)

/** @} */
