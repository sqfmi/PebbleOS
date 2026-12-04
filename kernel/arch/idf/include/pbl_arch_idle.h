/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

//! Waits for an interrupt, with the interrupt lock held.
void arch_cpu_wait(void);

#define arch_cpu_idle() arch_cpu_wait()
