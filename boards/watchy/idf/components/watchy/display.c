/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

// The bottom half of drivers/display/idf.c: the SSD1681 panel, refreshed by
// InkBoy's dithered drive. A task of its own scans the panel every 30 ms while
// pixels move; each scan pulses the pixels still on their way to the latest
// frame, eight pulses taking one from black to white or back. A frame is
// taken at the next scan, so frames may come faster than pixels settle. Now
// and then a frame is shown by a full refresh instead, which cleans the panel.

#include "drive_counters.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "ssd1681_fast.h"

#include <errno.h>
#include <stdbool.h>
#include <string.h>

#define PULSES         8U
#define SCAN_PERIOD_US 30000

static const char *TAG = "watchy_disp";

// Requests of the display host task, which waits for each to be done.
static uint8_t s_next[SSD1681_FRAME_BYTES];
static volatile bool s_next_ready;
static volatile bool s_want_on = true;
static SemaphoreHandle_t s_done;
static TaskHandle_t s_task;

// The panel task's.
static uint8_t s_target[SSD1681_FRAME_BYTES];
static DMA_ATTR uint8_t s_black[SSD1681_FRAME_BYTES];
static DMA_ATTR uint8_t s_white[SSD1681_FRAME_BYTES];
static drive_counters_t *s_counters;
static ssd1681_handle_t s_panel;
static bool s_on = true;
// Scanned since the full refresh: what mixed_resume needs.
static bool s_prepared;
// Owes a scan that pulses nothing, which ends the pulses of the last.
static bool s_hold_end;
static unsigned int s_scans;
static int64_t s_last_scan;

static bool prv_moving(void) {
  return s_panel != NULL && (s_counters->pending_pixels != 0U || s_hold_end);
}

static void prv_close(void) {
  if (s_panel != NULL) {
    (void)ssd1681_destroy(s_panel);
    s_panel = NULL;
  }
}

static esp_err_t prv_full(void) {
  ssd1681_timing_t timing;
  esp_err_t err = ESP_OK;

  if (s_panel == NULL) {
    err = ssd1681_create(&s_panel);
    // Its own cleaning keeps the panel within the update limits the driver enforces otherwise.
    if (err == ESP_OK) {
      err = ssd1681_enable_continuous_play(s_panel);
    }
    if (err == ESP_OK) {
      err = ssd1681_power_on(s_panel);
    }
  }
  if (err == ESP_OK) {
    err = ssd1681_vendor_full(s_panel, s_target, SSD1681_FRAME_BYTES, &timing);
  }
  if (err == ESP_OK) {
    err = ssd1681_vendor_enable_mixed(s_panel);
  }
  if (err == ESP_OK) {
    err = ssd1681_vendor_set_mixed_frames(s_panel, 1);
  }
  if (err == ESP_OK) {
    err = ssd1681_vendor_set_fast_transport(s_panel, true);
  }
  if (err != ESP_OK) {
    return err;
  }

  drive_counters_seed(s_counters, s_target);
  s_prepared = false;
  s_hold_end = false;
  s_scans = 0U;
  s_last_scan = 0;
  ESP_LOGD(TAG, "full refresh, %lld us", timing.busy_us);

  return ESP_OK;
}

static esp_err_t prv_scan(void) {
  ssd1681_timing_t timing;
  esp_err_t err = ESP_OK;

  // Powers the panel back up after idling, keeping its RAM.
  if (s_prepared) {
    err = ssd1681_vendor_mixed_resume(s_panel, &timing);
  }
  if (err != ESP_OK) {
    return err;
  }

  int64_t start = esp_timer_get_time();
  unsigned int driven =
      drive_counters_prepare(s_counters, s_target, PULSES, PULSES, s_black, s_white);
  err = ssd1681_vendor_mixed_scan(s_panel, s_black, s_white, SSD1681_FRAME_BYTES, &timing);
  if (err != ESP_OK) {
    return err;
  }

  drive_counters_complete(s_counters, s_black, s_white);
  s_hold_end = driven != 0U;
  s_prepared = true;
  s_scans++;
  s_last_scan = start;

  return ESP_OK;
}

// Settled: the panel powers its analog part down until the next frame.
static void prv_idle(void) {
  ssd1681_timing_t timing;

  if (s_panel != NULL && s_prepared) {
    (void)ssd1681_analog_power(s_panel, false, &timing);
  }
}

static void prv_task(void *arg) {
  for (;;) {
    if (!prv_moving()) {
      prv_idle();
      (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    } else {
      int64_t wait = s_last_scan + SCAN_PERIOD_US - esp_timer_get_time();
      if (wait > 0) {
        vTaskDelay(pdMS_TO_TICKS((wait + 999) / 1000));
      }
    }

    bool request = false;
    bool took = false;
    if (s_want_on != s_on) {
      request = true;
      s_on = s_want_on;
      if (!s_on) {
        prv_close();
      }
    }
    if (s_next_ready) {
      request = true;
      // Frames that do not change the image are not shown again.
      took = memcmp(s_next, s_target, sizeof(s_next)) != 0 || s_panel == NULL;
      memcpy(s_target, s_next, sizeof(s_target));
      s_next_ready = false;
    }

    esp_err_t err = ESP_OK;
    if (s_on) {
      if (took && (s_panel == NULL || s_scans >= CONFIG_WATCHY_DISPLAY_FULL_REFRESH_SCANS)) {
        err = prv_full();
      } else if (took || prv_moving()) {
        err = prv_scan();
      }
    }
    if (err != ESP_OK) {
      ESP_LOGE(TAG, "panel: %s", esp_err_to_name(err));
      prv_close();
    }

    if (request) {
      xSemaphoreGive(s_done);
    }
  }
}

int pbl_display_idf__bottom_init(uint16_t width, uint16_t height) {
  if (width != SSD1681_WIDTH || height != SSD1681_HEIGHT) {
    return -EINVAL;
  }

  s_counters = heap_caps_calloc(1, sizeof(*s_counters), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  s_done = xSemaphoreCreateBinary();
  if (s_counters == NULL || s_done == NULL) {
    return -ENOMEM;
  }
  if (xTaskCreatePinnedToCore(prv_task, "watchy_disp", 4096, NULL, CONFIG_WATCHY_DISPLAY_TASK_PRIO,
                              &s_task, CONFIG_PBL_HOST_CALL_CORE) != pdPASS) {
    return -ENOMEM;
  }

  return 0;
}

void pbl_display_idf__bottom_present(const uint8_t *frame) {
  memcpy(s_next, frame, sizeof(s_next));
  s_next_ready = true;
  xTaskNotifyGive(s_task);
  (void)xSemaphoreTake(s_done, portMAX_DELAY);
}

void pbl_display_idf__bottom_enable(bool on) {
  s_want_on = on;
  xTaskNotifyGive(s_task);
  (void)xSemaphoreTake(s_done, portMAX_DELAY);
}
