/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include <stdint.h>

#include <pbl/drivers/vibe/driver.h>

/**
 * @defgroup drivers_vibe_idf ESP-IDF
 * @ingroup drivers_vibe
 * @brief Vibration motor of an ESP-IDF application board, driven by the board's ESP-IDF
 * component. It cannot brake.
 * @{
 */

/** @cond INTERNAL_HIDDEN */
extern const struct pbl_vibe pbl_vibe_idf;

//! Bottom half, made on the I/O host task. Sets the motor up. Returns 0 or a negative errno.
int pbl_vibe_idf__bottom_init(void);
//! Bottom half, made on the I/O host task. Drives the motor at @p percent, 0 to stop it.
void pbl_vibe_idf__bottom_set(uint8_t percent);
/** @endcond */

/** @brief The vibration motor. */
#define IDF_VIBE (&pbl_vibe_idf)

/** @} */
