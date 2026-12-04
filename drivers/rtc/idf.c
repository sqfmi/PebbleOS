/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include <stdint.h>

#include <pbl/drivers/rtc/driver.h>
#include <pbl/drivers/rtc/idf.h>

#include <idf_host.h>

// Words of idf_host_retained(): the backup registers come first.
#define BACKUP_WORDS   (IDF_HOST_RETAINED_WORDS - 3U)
#define OFFSET_LO      (IDF_HOST_RETAINED_WORDS - 3U)
#define OFFSET_HI      (IDF_HOST_RETAINED_WORDS - 2U)
#define OFFSET_CHECK   (IDF_HOST_RETAINED_WORDS - 1U)
#define OFFSET_PATTERN 0x52544321U

void RTC_WriteBackupRegister(uint32_t reg_id, uint32_t value) {
  if (reg_id < BACKUP_WORDS) {
    idf_host_retained()[reg_id] = value;
  }
}

uint32_t RTC_ReadBackupRegister(uint32_t reg_id) {
  return (reg_id < BACKUP_WORDS) ? idf_host_retained()[reg_id] : 0U;
}

// Seconds from the RTC timer to the time, 0 until it is set or after a power loss.
static int64_t prv_offset_s(void) {
  const uint32_t *words = idf_host_retained();
  uint32_t lo = words[OFFSET_LO];
  uint32_t hi = words[OFFSET_HI];

  if ((lo ^ hi ^ OFFSET_PATTERN) != words[OFFSET_CHECK]) {
    return 0;
  }
  return (int64_t)(((uint64_t)hi << 32) | lo);
}

static void prv_offset_set(int64_t offset_s) {
  uint32_t *words = idf_host_retained();
  uint32_t lo = (uint32_t)(uint64_t)offset_s;
  uint32_t hi = (uint32_t)((uint64_t)offset_s >> 32);

  words[OFFSET_LO] = lo;
  words[OFFSET_HI] = hi;
  words[OFFSET_CHECK] = lo ^ hi ^ OFFSET_PATTERN;
}

static int prv_get_time(const struct pbl_rtc *rtc, time_t *t) {
  *t = (time_t)((int64_t)(pbl_rtc_idf__bottom_read_us() / 1000000U) + prv_offset_s());

  return 0;
}

static int prv_set_time(const struct pbl_rtc *rtc, time_t t) {
  prv_offset_set((int64_t)t - (int64_t)(pbl_rtc_idf__bottom_read_us() / 1000000U));

  return 0;
}

static const struct pbl_rtc_ops s_ops = {
  .get_time = prv_get_time,
  .set_time = prv_set_time,
};

PBL_DEVICE_STATE_DEFINE(pbl_rtc_idf);
const struct pbl_rtc pbl_rtc_idf = PBL_RTC_INIT(pbl_rtc_idf, "rtc", nullptr, nullptr, &s_ops);
PBL_DEVICE_REGISTER(pbl_rtc_idf, &pbl_rtc_idf.dev);
