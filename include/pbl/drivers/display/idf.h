/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include <pbl/drivers/display/driver.h>

/**
 * @defgroup drivers_display_idf ESP-IDF
 * @ingroup drivers_display
 * @brief @ref drivers_display driver for the monochrome panel of an ESP-IDF application board.
 *
 * The board's ESP-IDF component drives the panel: it takes whole frames of rows of
 * @c CONFIG_DISPLAY_IDF_WIDTH / 8 bytes, the leftmost pixel in the most significant bit, 1 for
 * white. An update completes once the panel took its frame, which it may go on showing after.
 * @{
 */

/** @cond INTERNAL_HIDDEN */
extern const struct pbl_display pbl_display_idf;

//! Bottom half, made on the display host task. Sets the panel up. Returns 0 or a negative errno.
int pbl_display_idf__bottom_init(uint16_t width, uint16_t height);
//! Bottom half, made on the display host task. Shows @p frame, returning once it took it.
void pbl_display_idf__bottom_present(const uint8_t *frame);
//! Bottom half, made on the display host task. Turns the panel on or off; off keeps the image.
void pbl_display_idf__bottom_enable(bool on);
/** @endcond */

/** @brief The display, of @c CONFIG_DISPLAY_IDF_WIDTH by @c CONFIG_DISPLAY_IDF_HEIGHT. */
#define IDF_DISPLAY (&pbl_display_idf)

/** @} */
