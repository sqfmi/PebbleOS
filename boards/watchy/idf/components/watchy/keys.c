/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

// The bottom half of drivers/input/idf_keys.c: four buttons to ground.

#include "driver/gpio.h"
#include "esp_attr.h"
#include "idf_host.h"
#include "idf_host_lines.h"

#include <errno.h>
#include <stdint.h>

// In the order of the PBL_INPUT_IDF_KEY_ bits: back, up, select, down.
static const gpio_num_t s_pins[] = {GPIO_NUM_6, GPIO_NUM_0, GPIO_NUM_7, GPIO_NUM_8};

static void IRAM_ATTR prv_isr(void *arg) {
  idf_host_irq_raise(IDF_LINE_BUTTONS);
}

int pbl_input_idf_keys__bottom_init(void) {
  gpio_config_t config = {
    .mode = GPIO_MODE_INPUT,
    .pull_up_en = GPIO_PULLUP_ENABLE,
    .intr_type = GPIO_INTR_ANYEDGE,
  };

  for (unsigned int i = 0U; i < (sizeof(s_pins) / sizeof(s_pins[0])); i++) {
    config.pin_bit_mask |= 1ULL << s_pins[i];
  }
  if (gpio_config(&config) != ESP_OK) {
    return -EIO;
  }
  for (unsigned int i = 0U; i < (sizeof(s_pins) / sizeof(s_pins[0])); i++) {
    if (gpio_isr_handler_add(s_pins[i], prv_isr, NULL) != ESP_OK) {
      return -EIO;
    }
  }

  return 0;
}

uint32_t pbl_input_idf_keys__bottom_read(void) {
  uint32_t pressed = 0U;

  for (unsigned int i = 0U; i < (sizeof(s_pins) / sizeof(s_pins[0])); i++) {
    if (gpio_get_level(s_pins[i]) == 0) {
      pressed |= 1U << i;
    }
  }

  return pressed;
}
