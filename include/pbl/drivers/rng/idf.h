/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include <stdint.h>

#include <pbl/drivers/rng/driver.h>

/**
 * @defgroup drivers_rng_idf ESP-IDF
 * @ingroup drivers_rng
 * @brief Random number generator of an ESP32.
 * @{
 */

/** @cond INTERNAL_HIDDEN */
extern const struct pbl_rng pbl_rng_idf;
//! Bottom half: a random word. Any context.
uint32_t pbl_rng_idf__bottom_read(void);
/** @endcond */

/** @brief The ESP32 random number generator. */
#define IDF_RNG (&pbl_rng_idf)

/** @} */
