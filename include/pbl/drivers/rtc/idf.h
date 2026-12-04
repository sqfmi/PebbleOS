/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include <stdint.h>

#include <pbl/drivers/rtc/driver.h>

/**
 * @defgroup drivers_rtc_idf ESP-IDF
 * @ingroup drivers_rtc
 * @brief RTC of an ESP32: its RTC timer, which counts across resets and deep sleep, plus the
 * offset of the time last set, kept in RTC memory. It does not survive a power loss.
 * @{
 */

/** @cond INTERNAL_HIDDEN */
extern const struct pbl_rtc pbl_rtc_idf;
//! Bottom half: microseconds of the RTC timer. Any context.
uint64_t pbl_rtc_idf__bottom_read_us(void);
/** @endcond */

/** @brief The ESP32 RTC. */
#define IDF_RTC (&pbl_rtc_idf)

/** @} */
