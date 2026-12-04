/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

// The bottom half of drivers/sensor/accel/idf.c: the BMA423 on I2C, at +/-4 g,
// duty cycled with 4 samples averaged. Its step counter and other features
// need a firmware upload, left out: steps are counted from the samples.

#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <errno.h>
#include <stdint.h>

#define PIN_SDA  GPIO_NUM_12
#define PIN_SCL  GPIO_NUM_11
#define ADDR     0x18
#define I2C_HZ   400000
#define I2C_TOUT 50

#define REG_CHIP_ID       0x00
#define REG_DATA_8        0x12
#define REG_FIFO_LENGTH   0x24
#define REG_FIFO_DATA     0x26
#define REG_ACC_CONF      0x40
#define REG_ACC_RANGE     0x41
#define REG_FIFO_CONFIG_0 0x48
#define REG_FIFO_CONFIG_1 0x49
#define REG_PWR_CONF      0x7c
#define REG_PWR_CTRL      0x7d
#define REG_CMD           0x7e

#define CHIP_ID         0x13
#define ACC_CONF_AVG4   0x20
#define ACC_RANGE_4G    0x01
#define FIFO_ACC_EN     0x40
#define PWR_CTRL_ACC_EN 0x04
#define CMD_FIFO_FLUSH  0xb0
#define CMD_SOFTRESET   0xb6
#define FRAME_BYTES     6U
#define FIFO_BYTES      1024U

static const char *TAG = "watchy_accel";

static i2c_master_dev_handle_t s_dev;

// Output data rates: 25 Hz << (code - 6), from 12.5 Hz.
static const struct {
  uint8_t code;
  uint32_t interval_us;
} s_odrs[] = {
  {0x05, 80000}, {0x06, 40000}, {0x07, 20000}, {0x08, 10000}, {0x09, 5000}, {0x0a, 2500},
};

static int prv_write(uint8_t reg, uint8_t val) {
  const uint8_t buf[] = {reg, val};

  return (i2c_master_transmit(s_dev, buf, sizeof(buf), I2C_TOUT) == ESP_OK) ? 0 : -EIO;
}

static int prv_read(uint8_t reg, uint8_t *buf, size_t len) {
  return (i2c_master_transmit_receive(s_dev, &reg, 1, buf, len, I2C_TOUT) == ESP_OK) ? 0 : -EIO;
}

// To milli-g, along the Watchy's axes: x is the sensor's y, y its x, z points the other way.
static void prv_convert(const uint8_t *raw, int16_t *xyz) {
  int16_t s[3];

  for (unsigned int i = 0U; i < 3U; i++) {
    s[i] = (int16_t)((uint16_t)raw[2U * i] | ((uint16_t)raw[2U * i + 1U] << 8));
  }
  xyz[0] = (int16_t)((int32_t)s[1] * 125 / 1024);
  xyz[1] = (int16_t)((int32_t)s[0] * 125 / 1024);
  xyz[2] = (int16_t)(-(int32_t)s[2] * 125 / 1024);
}

int pbl_accel_idf__bottom_init(void) {
  const i2c_master_bus_config_t bus_config = {
    .i2c_port = I2C_NUM_0,
    .sda_io_num = PIN_SDA,
    .scl_io_num = PIN_SCL,
    .clk_source = I2C_CLK_SRC_DEFAULT,
    .glitch_ignore_cnt = 7,
    .flags.enable_internal_pullup = true,
  };
  const i2c_device_config_t dev_config = {
    .dev_addr_length = I2C_ADDR_BIT_LEN_7,
    .device_address = ADDR,
    .scl_speed_hz = I2C_HZ,
  };
  i2c_master_bus_handle_t bus;
  uint8_t id;

  if (i2c_new_master_bus(&bus_config, &bus) != ESP_OK ||
      i2c_master_bus_add_device(bus, &dev_config, &s_dev) != ESP_OK) {
    return -EIO;
  }

  // The reset is not acknowledged.
  (void)prv_write(REG_CMD, CMD_SOFTRESET);
  vTaskDelay(pdMS_TO_TICKS(5));
  if (prv_read(REG_CHIP_ID, &id, 1) != 0 || id != CHIP_ID) {
    ESP_LOGE(TAG, "no BMA423");
    return -ENODEV;
  }

  if (prv_write(REG_PWR_CONF, 0x00) != 0 || prv_write(REG_ACC_RANGE, ACC_RANGE_4G) != 0 ||
      prv_write(REG_ACC_CONF, ACC_CONF_AVG4 | s_odrs[0].code) != 0 ||
      prv_write(REG_FIFO_CONFIG_0, 0x00) != 0 || prv_write(REG_FIFO_CONFIG_1, 0x00) != 0 ||
      prv_write(REG_PWR_CTRL, PWR_CTRL_ACC_EN) != 0) {
    return -EIO;
  }

  return 0;
}

// The slowest rate at least as fast as asked; without a FIFO, the slowest of all.
int pbl_accel_idf__bottom_set_interval(uint32_t *interval_us) {
  unsigned int i = 0U;

  if (*interval_us != 0U) {
    while (i < (sizeof(s_odrs) / sizeof(s_odrs[0])) - 1U && s_odrs[i].interval_us > *interval_us) {
      i++;
    }
  }

  if (prv_write(REG_ACC_CONF, ACC_CONF_AVG4 | s_odrs[i].code) != 0 ||
      prv_write(REG_FIFO_CONFIG_1, (*interval_us != 0U) ? FIFO_ACC_EN : 0x00) != 0 ||
      prv_write(REG_CMD, CMD_FIFO_FLUSH) != 0) {
    return -EIO;
  }

  if (*interval_us != 0U) {
    *interval_us = s_odrs[i].interval_us;
  }

  return 0;
}

int pbl_accel_idf__bottom_read(int16_t xyz[3]) {
  uint8_t raw[FRAME_BYTES];
  int ret = prv_read(REG_DATA_8, raw, sizeof(raw));

  if (ret == 0) {
    prv_convert(raw, xyz);
  }

  return ret;
}

int pbl_accel_idf__bottom_fifo(int16_t *xyz, uint16_t max, uint16_t *count) {
  static uint8_t raw[FIFO_BYTES];
  uint8_t len_raw[2];
  int ret = prv_read(REG_FIFO_LENGTH, len_raw, sizeof(len_raw));

  *count = 0U;
  if (ret != 0) {
    return ret;
  }

  uint32_t len = (uint32_t)len_raw[0] | (((uint32_t)len_raw[1] & 0x3fU) << 8);
  uint32_t frames = len / FRAME_BYTES;
  if (frames > max) {
    frames = max;
  }
  if (frames > FIFO_BYTES / FRAME_BYTES) {
    frames = FIFO_BYTES / FRAME_BYTES;
  }
  if (frames == 0U) {
    return 0;
  }

  ret = prv_read(REG_FIFO_DATA, raw, frames * FRAME_BYTES);
  if (ret != 0) {
    return ret;
  }

  for (uint32_t i = 0U; i < frames; i++) {
    prv_convert(&raw[i * FRAME_BYTES], &xyz[3U * i]);
  }
  *count = (uint16_t)frames;

  return 0;
}
