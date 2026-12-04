/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include <stdint.h>

/**
 * @defgroup drivers_input_idf_keys ESP-IDF keys
 * @ingroup drivers_input
 * @brief Watch buttons of an ESP-IDF application board.
 *
 * The board's ESP-IDF component reads the buttons and raises IDF_LINE_BUTTONS when one changes;
 * the driver reports them once they settled.
 * @{
 */

/** @cond INTERNAL_HIDDEN */
//! Bits of pbl_input_idf_keys__bottom_read().
#define PBL_INPUT_IDF_KEY_BACK   (1U << 0)
#define PBL_INPUT_IDF_KEY_UP     (1U << 1)
#define PBL_INPUT_IDF_KEY_SELECT (1U << 2)
#define PBL_INPUT_IDF_KEY_DOWN   (1U << 3)

//! Bottom half, made on the I/O host task. Sets the buttons up. Returns 0 or a negative errno.
int pbl_input_idf_keys__bottom_init(void);
//! Bottom half: the buttons pressed. Any context.
uint32_t pbl_input_idf_keys__bottom_read(void);
/** @endcond */

/** @} */
