/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include <errno.h>
#include <string.h>

#include <pbl/drivers/sensor/accel/idf.h>
#include <pbl/kernel/time.h>
#include <pbl/kernel/work.h>
#include <pbl/util/math.h>
#include <pbl/util/size.h>

#include <idf_host.h>
#include <pbl_arch_idf.h>

#define FRAME_SIZE 6U
#define BATCH_MAX  CONFIG_SENSOR_ACCEL_IDF_BATCH_MAX

// Frames are the bottom's samples as they are: three native int16_t, in milli-g.
static const struct pbl_sensor_chan s_chans[] = {
  PBL_SENSOR_CHAN(PBL_SENSOR_ACCEL, PBL_SENSOR_MOD_X, 0, PBL_SENSOR_FMT_S16_LE, 196133, 20, -6, 0),
  PBL_SENSOR_CHAN(PBL_SENSOR_ACCEL, PBL_SENSOR_MOD_Y, 2, PBL_SENSOR_FMT_S16_LE, 196133, 20, -6, 0),
  PBL_SENSOR_CHAN(PBL_SENSOR_ACCEL, PBL_SENSOR_MOD_Z, 4, PBL_SENSOR_FMT_S16_LE, 196133, 20, -6, 0),
};

static_assert(FRAME_SIZE == 3U * sizeof(int16_t), "frames are the bottom's samples");

struct prv_op {
  int16_t *xyz;
  uint32_t interval_us;
  uint16_t max;
  uint16_t count;
  int ret;
};

static uint32_t s_interval_us;
static int32_t s_latency_us = PBL_SENSOR_LATENCY_NONE;
static struct pbl_delayed_work s_poll;

static void prv_init_fn(void *arg) {
  struct prv_op *op = arg;

  op->ret = pbl_accel_idf__bottom_init();
}

static void prv_interval_fn(void *arg) {
  struct prv_op *op = arg;

  op->ret = pbl_accel_idf__bottom_set_interval(&op->interval_us);
}

static void prv_read_fn(void *arg) {
  struct prv_op *op = arg;

  op->ret = pbl_accel_idf__bottom_read(op->xyz);
}

static void prv_fifo_fn(void *arg) {
  struct prv_op *op = arg;

  op->ret = pbl_accel_idf__bottom_fifo(op->xyz, op->max, &op->count);
}

static bool prv_streaming(void) {
  return (s_latency_us >= 0) && (s_interval_us > 0U);
}

// Often enough for the frames to fit a batch twice over, as the latency allows.
static uint32_t prv_poll_us(void) {
  uint32_t poll_us = PBL_MAX((uint32_t)s_latency_us, s_interval_us);

  return PBL_MIN(poll_us, s_interval_us * (BATCH_MAX / 2U));
}

static void prv_poll(struct pbl_work *work) {
  const struct pbl_sensor *sensor = IDF_ACCEL;

  pbl_sensor_lock(sensor);

  if (prv_streaming()) {
    uint8_t *data = pbl_sensor_buf_alloc(sensor, nullptr);

    if (data != nullptr) {
      struct prv_op op = {.xyz = (int16_t *)data, .max = BATCH_MAX};

      pbl_idf_call(IDF_HOST_CALL_QUEUE_IO, prv_fifo_fn, &op);
      if (op.ret == 0 && op.count > 0U) {
        const struct pbl_sensor_batch batch = {
          .data = data,
          .chans = s_chans,
          .num_chans = PBL_ARRAY_SIZE(s_chans),
          .stride = FRAME_SIZE,
          .num_frames = op.count,
          .timestamp_us = pbl_uptime_us(),
          .interval_us = s_interval_us,
        };

        pbl_sensor_report(sensor, &batch);
      } else {
        pbl_sensor_buf_free(sensor, data);
      }
    }

    pbl_delayed_work_schedule_next(&s_poll, pbl_ms_to_ticks(prv_poll_us() / 1000U));
  }

  pbl_sensor_unlock(sensor);
}

static int prv_apply(void) {
  struct prv_op op = {.interval_us = (s_latency_us >= 0) ? s_interval_us : 0U};

  pbl_idf_call(IDF_HOST_CALL_QUEUE_IO, prv_interval_fn, &op);
  if (op.ret != 0) {
    return op.ret;
  }
  if (op.interval_us != 0U) {
    s_interval_us = op.interval_us;
  }

  if (prv_streaming()) {
    pbl_delayed_work_reschedule(&pbl_sys_workq_high, &s_poll, PBL_MSEC(prv_poll_us() / 1000U));
  } else {
    pbl_delayed_work_cancel(&s_poll);
  }

  return 0;
}

static int prv_init(const struct pbl_sensor *sensor) {
  struct prv_op op = {};

  pbl_delayed_work_init(&s_poll, prv_poll);
  pbl_idf_call(IDF_HOST_CALL_QUEUE_IO, prv_init_fn, &op);

  return op.ret;
}

static int prv_read(const struct pbl_sensor *sensor, enum pbl_sensor_type type,
                    struct pbl_sensor_frame *frame) {
  int16_t xyz[3];
  struct prv_op op = {.xyz = xyz};

  pbl_idf_call(IDF_HOST_CALL_QUEUE_IO, prv_read_fn, &op);
  if (op.ret != 0) {
    return op.ret;
  }

  memcpy(frame->data, xyz, sizeof(xyz));
  frame->chans = s_chans;
  frame->num_chans = PBL_ARRAY_SIZE(s_chans);
  frame->timestamp_us = pbl_uptime_us();

  return 0;
}

static int prv_attr_set(const struct pbl_sensor *sensor, enum pbl_sensor_type type,
                        enum pbl_sensor_attr attr, int32_t *val) {
  int ret;

  switch (attr) {
    case PBL_SENSOR_ATTR_SAMPLING_FREQUENCY:
      if (*val < 0) {
        return -EINVAL;
      }
      s_interval_us = pbl_sensor_mhz_to_us(*val);
      ret = prv_apply();
      *val = pbl_sensor_us_to_mhz(s_interval_us);
      return ret;
    case PBL_SENSOR_ATTR_REPORT_LATENCY:
      s_latency_us = (*val < 0) ? PBL_SENSOR_LATENCY_NONE : *val;
      *val = s_latency_us;
      return prv_apply();
    default:
      return -ENOTSUP;
  }
}

static int prv_attr_get(const struct pbl_sensor *sensor, enum pbl_sensor_type type,
                        enum pbl_sensor_attr attr, int32_t *val) {
  switch (attr) {
    case PBL_SENSOR_ATTR_SAMPLING_FREQUENCY:
      *val = pbl_sensor_us_to_mhz(s_interval_us);
      return 0;
    case PBL_SENSOR_ATTR_REPORT_LATENCY:
      *val = s_latency_us;
      return 0;
    case PBL_SENSOR_ATTR_BATCH_MAX:
      *val = BATCH_MAX;
      return 0;
    default:
      return -ENOTSUP;
  }
}

static const struct pbl_sensor_ops s_ops = {
  .init = prv_init,
  .read = prv_read,
  .attr_set = prv_attr_set,
  .attr_get = prv_attr_get,
};

PBL_SENSOR_STREAM_STATE_DEFINE(pbl_accel_idf, 2, BATCH_MAX *FRAME_SIZE);
const struct pbl_sensor pbl_accel_idf = PBL_SENSOR_INIT(pbl_accel_idf, "accel", nullptr, &s_ops,
                                                        s_chans, 0U, PBL_SENSOR_MOUNT_IDENTITY);
PBL_DEVICE_REGISTER(pbl_accel_idf, &pbl_accel_idf.dev);
