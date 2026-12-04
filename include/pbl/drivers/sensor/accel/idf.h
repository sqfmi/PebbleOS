/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include <stdint.h>

#include <pbl/drivers/sensor/driver.h>

/**
 * @defgroup drivers_sensor_accel_idf ESP-IDF
 * @ingroup drivers_sensor
 * @brief Accelerometer of an ESP-IDF application board, read by the board's ESP-IDF component.
 *
 * Samples are in milli-g, along the axes of the device; streams are read from the
 * accelerometer's FIFO, polled.
 * @{
 */

/** @cond INTERNAL_HIDDEN */
extern const struct pbl_sensor pbl_accel_idf;

//! Bottom halves, made on the I/O host task. Return 0 or a negative errno.
//! Sets the accelerometer up.
int pbl_accel_idf__bottom_init(void);
//! Samples every @p interval_us into the FIFO, 0 for no FIFO, writing back the interval applied.
int pbl_accel_idf__bottom_set_interval(uint32_t *interval_us);
//! The latest sample.
int pbl_accel_idf__bottom_read(int16_t xyz[3]);
//! Takes up to @p max samples from the FIFO into @p xyz, oldest first, setting @p count.
int pbl_accel_idf__bottom_fifo(int16_t *xyz, uint16_t max, uint16_t *count);
/** @endcond */

/** @brief The accelerometer. */
#define IDF_ACCEL (&pbl_accel_idf)

/** @} */
