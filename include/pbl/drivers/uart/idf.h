/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include <stddef.h>
#include <stdint.h>

#include <pbl/drivers/uart/driver.h>

/**
 * @defgroup drivers_uart_idf ESP-IDF console
 * @ingroup drivers_uart
 * @brief Serial port on the console of ESP-IDF: its UART, or its USB serial port.
 * @{
 */

/** @cond INTERNAL_HIDDEN */
extern const struct pbl_uart pbl_uart_idf_console;

//! Bottom half: starts receiving, raising IDF_LINE_CONSOLE_RX when bytes come in.
void pbl_uart_idf__bottom_start(void);
//! Bottom half: takes up to @p len received bytes. @return how many.
size_t pbl_uart_idf__bottom_read(uint8_t *buf, size_t len);
/** @endcond */

/** @brief The ESP-IDF console. */
#define IDF_CONSOLE_UART (&pbl_uart_idf_console)

/** @} */
