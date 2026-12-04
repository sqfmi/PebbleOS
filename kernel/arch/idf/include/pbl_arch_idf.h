/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include <stdint.h>

//! Starts the firmware on a task of the kernel's core: @p entry runs once the kernel is up.
void pbl_idf_start(int (*entry)(void));

//! Runs @p isr(@p arg) as the interrupt of host line @p line, once it is raised.
void pbl_idf_irq_connect(unsigned int line, void (*isr)(void *), void *arg);
