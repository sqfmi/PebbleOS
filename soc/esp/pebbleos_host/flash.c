/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

// The bottom half of drivers/flash/idf.c: the firmware's data partition.

#include "esp_log.h"
#include "esp_partition.h"
#include "sdkconfig.h"

#include <errno.h>
#include <stddef.h>
#include <stdint.h>

static const char *TAG = "pbl_flash";

static const esp_partition_t *s_part;

int pbl_flash_idf__bottom_init(uint32_t *size, const void **map) {
  s_part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY,
                                    CONFIG_PBL_HOST_FLASH_PARTITION);
  if (s_part == NULL) {
    ESP_LOGE(TAG, "no partition %s", CONFIG_PBL_HOST_FLASH_PARTITION);
    return -ENODEV;
  }
  *size = s_part->size;
  *map = NULL;
#if CONFIG_PBL_HOST_FLASH_MMAP
  esp_partition_mmap_handle_t handle;

  if (esp_partition_mmap(s_part, 0, s_part->size, ESP_PARTITION_MMAP_DATA, map, &handle) !=
      ESP_OK) {
    ESP_LOGW(TAG, "cannot map %s, reading it through the SPI driver",
             CONFIG_PBL_HOST_FLASH_PARTITION);
    *map = NULL;
  }
#endif
  return 0;
}

int pbl_flash_idf__bottom_read(uint32_t addr, void *buf, size_t len) {
  return (esp_partition_read(s_part, addr, buf, len) == ESP_OK) ? 0 : -EIO;
}

int pbl_flash_idf__bottom_write(uint32_t addr, const void *buf, size_t len) {
  return (esp_partition_write(s_part, addr, buf, len) == ESP_OK) ? 0 : -EIO;
}

int pbl_flash_idf__bottom_erase(uint32_t addr, uint32_t size) {
  return (esp_partition_erase_range(s_part, addr, size) == ESP_OK) ? 0 : -EIO;
}
