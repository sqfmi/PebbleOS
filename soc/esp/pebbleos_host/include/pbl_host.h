/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

//! Sets the host up and starts the firmware. Call from app_main(), once the board's bottom
//! halves are initialized.
void pbl_host_start(void);

//! Parts of pbl_host_start().
void pbl_host_console_init(void);
void pbl_host_timer_init(void);
void pbl_host_call_init(void);
