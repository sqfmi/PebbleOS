/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

//! Sets up what the Watchy's bottom halves share. Call from app_main(), before pbl_host_start().
void watchy_init(void);
