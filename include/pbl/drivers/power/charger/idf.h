/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include <pbl/drivers/power/charger/driver.h>

/**
 * @defgroup drivers_charger_idf ESP-IDF
 * @ingroup drivers_charger
 * @brief Charger of an ESP-IDF application board without a fuel gauge: external power, whether
 * charging and the battery voltage, as the board's ESP-IDF component reads them.
 *
 * The component raises IDF_LINE_POWER when external power comes or goes.
 * @{
 */

/** @cond INTERNAL_HIDDEN */
extern const struct pbl_charger pbl_charger_idf;

//! Bottom half, made on the I/O host task. Sets the charger up. Returns 0 or a negative errno.
int pbl_charger_idf__bottom_init(void);
//! Bottom half: whether external power is present. Any context.
bool pbl_charger_idf__bottom_is_online(void);
//! Bottom half, made on the I/O host task. Whether the battery charges. Returns 0 or a negative
//! errno.
int pbl_charger_idf__bottom_is_charging(bool *charging);
//! Bottom half, made on the I/O host task. The battery voltage. Returns 0 or a negative errno.
int pbl_charger_idf__bottom_read_mv(int32_t *mv);
/** @endcond */

/** @brief The charger. */
#define IDF_CHARGER (&pbl_charger_idf)

/** @} */
