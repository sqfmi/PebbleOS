/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include <stddef.h>
#include <stdint.h>

#include <pbl/kernel/assert.h>
#include <pbl/kernel/malloc.h>
#include <pbl/util/build_id.h>

#include <idf_host.h>

void pbl_soc_kernel_heap(void **start, void **end) {
  char *heap = idf_host_calloc(1, CONFIG_SOC_ESP_KERNEL_HEAP_SIZE);

  PBL_ASSERTN(heap != nullptr);
  *start = heap;
  *end = heap + CONFIG_SOC_ESP_KERNEL_HEAP_SIZE;
}

// What the firmware linker script would lay out, as plain objects: ESP-IDF links
// the firmware with its own.

uint32_t __isr_stack_start__[CONFIG_KERNEL_ISR_STACK_SIZE / sizeof(uint32_t)];

const struct {
  uint32_t name_length;
  uint32_t data_length;
  uint32_t type;
  uint8_t data[4 + BUILD_ID_EXPECTED_LEN];
} TINTIN_BUILD_ID = {
  .name_length = 4,
  .data_length = BUILD_ID_EXPECTED_LEN,
  .type = 3,
  .data = {'G', 'N', 'U', '\0'},
};

static_assert(offsetof(typeof(TINTIN_BUILD_ID), data) == offsetof(ElfExternalNote, data), "");
