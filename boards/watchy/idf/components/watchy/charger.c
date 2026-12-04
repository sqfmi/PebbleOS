/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

// The bottom half of drivers/power/charger/idf.c. USB power shows on GPIO21;
// the battery, through a 100k/360k divider, on GPIO9 (ADC1 channel 8); the
// charger's status output on GPIO10 (ADC1 channel 9), low while charging.

#include "driver/gpio.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "idf_host.h"
#include "idf_host_lines.h"
#include "sdkconfig.h"

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>

#define PIN_USB      GPIO_NUM_21
#define CHAN_BATTERY ADC_CHANNEL_8
#define CHAN_STATUS  ADC_CHANNEL_9
#define SAMPLES      8

static const char *TAG = "watchy_chg";

static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_cali;

static void IRAM_ATTR prv_isr(void *arg) {
  idf_host_irq_raise(IDF_LINE_POWER);
}

static int prv_read_mv(adc_channel_t channel, int *mv) {
  int sum = 0;

  for (int i = 0; i < SAMPLES; i++) {
    int raw;
    if (adc_oneshot_read(s_adc, channel, &raw) != ESP_OK) {
      return -EIO;
    }
    sum += raw;
  }

  if (adc_cali_raw_to_voltage(s_cali, sum / SAMPLES, mv) != ESP_OK) {
    return -EIO;
  }

  return 0;
}

int pbl_charger_idf__bottom_init(void) {
  const gpio_config_t usb = {
    .pin_bit_mask = 1ULL << PIN_USB,
    .mode = GPIO_MODE_INPUT,
    .intr_type = GPIO_INTR_ANYEDGE,
  };
  const adc_oneshot_unit_init_cfg_t unit = {.unit_id = ADC_UNIT_1};
  const adc_oneshot_chan_cfg_t chan = {
    .atten = ADC_ATTEN_DB_12,
    .bitwidth = ADC_BITWIDTH_DEFAULT,
  };
  const adc_cali_curve_fitting_config_t cali = {
    .unit_id = ADC_UNIT_1,
    .chan = CHAN_BATTERY,
    .atten = ADC_ATTEN_DB_12,
    .bitwidth = ADC_BITWIDTH_DEFAULT,
  };

  if (gpio_config(&usb) != ESP_OK || gpio_isr_handler_add(PIN_USB, prv_isr, NULL) != ESP_OK) {
    return -EIO;
  }
  if (adc_oneshot_new_unit(&unit, &s_adc) != ESP_OK ||
      adc_oneshot_config_channel(s_adc, CHAN_BATTERY, &chan) != ESP_OK ||
      adc_oneshot_config_channel(s_adc, CHAN_STATUS, &chan) != ESP_OK) {
    ESP_LOGE(TAG, "no ADC");
    return -EIO;
  }
  if (adc_cali_create_scheme_curve_fitting(&cali, &s_cali) != ESP_OK) {
    ESP_LOGE(TAG, "no ADC calibration");
    return -EIO;
  }

  return 0;
}

bool pbl_charger_idf__bottom_is_online(void) {
  return gpio_get_level(PIN_USB) != 0;
}

int pbl_charger_idf__bottom_is_charging(bool *charging) {
  int mv;
  int ret = prv_read_mv(CHAN_STATUS, &mv);

  if (ret == 0) {
    *charging = mv < CONFIG_WATCHY_CHARGE_STATUS_MV;
  }

  return ret;
}

// The ADC saturates near 3.1 V, 3.96 V of battery: a battery past 3.9 V is taken as full.
int pbl_charger_idf__bottom_read_mv(int32_t *mv) {
  int adc_mv;
  int ret = prv_read_mv(CHAN_BATTERY, &adc_mv);

  if (ret == 0) {
    int32_t battery = (int32_t)adc_mv * (100 + 360) / 360;
    *mv = (battery >= 3900) ? 4200 : battery;
  }

  return ret;
}
