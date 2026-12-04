/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include <stdint.h>

//! Starts the firmware on a task of the kernel's core: @p entry runs once the kernel is up.
void pbl_idf_start(int (*entry)(void));

//! Runs @p isr(@p arg) as the interrupt of host line @p line, once it is raised.
void pbl_idf_irq_connect(unsigned int line, void (*isr)(void *), void *arg);

//! Makes @p fn(@p arg) on the host task of @p queue (see idf_host_call_submit()) and returns once
//! it returned. The calling thread blocks meanwhile, or spins where it cannot block.
void pbl_idf_call(unsigned int queue, void (*fn)(void *), void *arg);
