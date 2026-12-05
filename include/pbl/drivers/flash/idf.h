/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include <stddef.h>
#include <stdint.h>

#include <pbl/drivers/flash/driver.h>

/**
 * @defgroup drivers_flash_idf ESP-IDF
 * @ingroup drivers_flash
 * @brief @ref drivers_flash driver for an ESP-IDF application: a data partition of its partition
 * table.
 *
 * Reads go through the flash cache, where the host maps the partition, and through a host task
 * where it does not; writes and erases are made by a host task, as ESP-IDF's flash driver blocks
 * and takes locks.
 * @{
 */

/** @cond INTERNAL_HIDDEN */
extern const struct pbl_flash pbl_flash_idf;

//! Bottom half, made on a host task. Finds the partition, setting its @p size and the address
//! it is mapped at, nullptr if it is not. Returns 0 or a negative errno.
int pbl_flash_idf__bottom_init(uint32_t *size, const void **map);
//! Bottom half, made on a host task. Return 0 or a negative errno.
int pbl_flash_idf__bottom_read(uint32_t addr, void *buf, size_t len);
int pbl_flash_idf__bottom_write(uint32_t addr, const void *buf, size_t len);
int pbl_flash_idf__bottom_erase(uint32_t addr, uint32_t size);
/** @endcond */

/** @brief The ESP-IDF flash. */
#define IDF_FLASH (&pbl_flash_idf)

/** @} */
