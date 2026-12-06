/* SPDX-FileCopyrightText: 2025 irek */
/* SPDX-License-Identifier: GPL-2.0-or-later */

// BRUTAL, by irek: https://git.benstokman.me/benjistokman/brutal
//
// The watch face with its default settings, on the firmware's own services rather than its phone
// script: the weather of the Weather app's default location, health, battery, the phone
// connection and Quiet Time. Its digits are scaled to fill the 200x200 display as they fill the
// 200x228 one (see digits.py). Its settings, chronograph and Quick View motion are left out.

#include "brutal.h"

#include <string.h>

#include <applib/app.h>
#include <applib/app_malloc.h>
#include <applib/battery_state_service.h>
#include <applib/connection_service.h>
#include <applib/event_service_client.h>
#include <applib/fonts/fonts.h>
#include <applib/graphics/gdraw_command_image.h>
#include <applib/graphics/gdraw_command_list.h>
#include <applib/graphics/graphics.h>
#include <applib/health_service.h>
#include <applib/pbl_std/pbl_std.h>
#include <applib/tick_timer_service.h>
#include <applib/ui/app_window_stack.h>
#include <applib/ui/ui.h>
#include <pebble/services/clock.h>
#include <pebble/services/notifications/do_not_disturb.h>
#include <pebble/services/weather/weather_service.h>
#include <process_state/app_state/app_state.h>
#include <resource/resource.h>
#include <resource/resource_ids.auto.h>

#define W             200
#define H             200
#define MARGIN        5
#define SPACING       7
#define DIGITSW       72
#define DIGITSH       84
#define FONT7W        7
#define FONT7H        7
#define FONT10W       8
#define FONT10H       10
#define LETTERSPACING 2
#define DIVIDER       0x7F
#define SHADOW        16
#define SIDEMAX       ((H - MARGIN * 2 - FONT10H - SPACING + LETTERSPACING * 2) / FONT7H)
#define BOTTOMMAX     ((W - MARGIN * 2 + LETTERSPACING) / FONT10W)

// Its default layout: the weather and the day at the foot, the month, the phone, Quiet Time
// and the battery up the side.
#define BOTTOM "&t*d&i,%a %d"
#define SIDE   "%B %Y,*w*q#b%%*b*c"

// Glyphs of its fonts.
typedef enum {
  ICON_DEGREE = 0x22,
  ICON_SUN = 0x23,
  ICON_CLOUDS = 0x26,
  ICON_RAIN = 0x29,
  ICON_SNOW = 0x2C,
  ICON_BATTERY0 = 0x3B,
  ICON_BATTERY20 = 0x3C,
  ICON_BATTERY40 = 0x3D,
  ICON_BATTERY60 = 0x3E,
  ICON_BATTERY80 = 0x3F,
  ICON_BATTERY100 = 0x40,
  ICON_CHARGING = 0x5B,
  ICON_WARNING = 0x5C,
  ICON_QUIET = 0x60,
} Icon;

typedef struct {
  Window window;
  Layer body;
  Layer hour;
  Layer minute;
  Layer bottom;
  Layer side;
  GDrawCommandImage *digits;
  GFont font10;
  GFont font7;
  EventServiceInfo weather_event;
  struct pbl_tm tm;
  uint8_t battery;
  bool charging;
  bool connected;
  bool weather;
  int temp;
  WeatherType type;
} BrutalData;

static const int16_t DIGITS_WIDTH[10] = {
  DIGITSW, DIGITSW / 2, DIGITSW,         DIGITSW, DIGITSW * 3 / 4,
  DIGITSW, DIGITSW,     DIGITSW * 3 / 4, DIGITSW, DIGITSW,
};

// Weather icons take two cells.
static bool prv_is_weather_icon(char c) {
  return c == ICON_SUN || c == ICON_CLOUDS || c == ICON_RAIN || c == ICON_SNOW;
}

// Pads the text at its divider to fill max cells.
static void prv_spread(char *str, int max) {
  const int len = strlen(str);
  int gap = max - len;
  int di = -1;

  for (int i = 0; str[i]; i++) {
    if (str[i] == DIVIDER) {
      di = i;
    } else if (prv_is_weather_icon(str[i])) {
      gap--;
    }
  }
  if (gap <= 0 || di == -1) {
    return;
  }
  memmove(str + di + gap, str + di, len - di + 1);
  memset(str + di, ' ', gap + 1);
}

static void prv_uppercase(char *str) {
  for (; *str; str++) {
    if (*str >= 'a' && *str <= 'z') {
      *str &= ~0x20;
    }
  }
}

static Icon prv_weather_icon(WeatherType type) {
  switch (type) {
    case WeatherType_Sun:
      return ICON_SUN;
    case WeatherType_LightRain:
    case WeatherType_HeavyRain:
      return ICON_RAIN;
    case WeatherType_LightSnow:
    case WeatherType_HeavySnow:
    case WeatherType_RainAndSnow:
      return ICON_SNOW;
    case WeatherType_PartlyCloudy:
    case WeatherType_CloudyDay:
    case WeatherType_Generic:
      return ICON_CLOUDS;
    default:
      return ICON_WARNING;
  }
}

static Icon prv_battery_icon(uint8_t battery) {
  if (battery > 95) {
    return ICON_BATTERY100;
  }
  if (battery > 75) {
    return ICON_BATTERY80;
  }
  if (battery > 55) {
    return ICON_BATTERY60;
  }
  if (battery > 35) {
    return ICON_BATTERY40;
  }
  if (battery > 15) {
    return ICON_BATTERY20;
  }
  return ICON_BATTERY0;
}

// Its format: #b battery, *x icons, &x weather, ',' the divider; the rest goes to strftime.
static void prv_format(BrutalData *data, const char *fmt, char *out, size_t size) {
  char buf[64];
  size_t i = 0;
  const size_t n = sizeof(buf);

  for (; *fmt && i < n - 1; fmt++) {
    Icon icon = 0;
    switch (*fmt) {
      case '#':
        if (*++fmt == 'b') {
          i += pbl_snprintf(buf + i, n - i, "%u", data->battery);
        }
        break;
      case '*':
        switch (*++fmt) {
          case 'd':
            icon = ICON_DEGREE;
            break;
          case 'q':
            icon = do_not_disturb_is_active() ? ICON_QUIET : 0;
            break;
          case 'w':
            icon = data->connected ? 0 : ICON_WARNING;
            break;
          case 'c':
            icon = data->charging ? ICON_CHARGING : 0;
            break;
          case 'b':
            icon = prv_battery_icon(data->battery);
            break;
        }
        if (icon) {
          buf[i++] = icon;
        }
        break;
      case '&':
        fmt++;
        if (!data->weather) {
          i += pbl_snprintf(buf + i, n - i, "NA");
        } else if (*fmt == 't') {
          i += pbl_snprintf(buf + i, n - i, "%d", data->temp);
        } else if (*fmt == 'i') {
          buf[i++] = prv_weather_icon(data->type);
        }
        break;
      case '%':
        buf[i++] = '%';
        buf[i++] = *++fmt;
        break;
      case ',':
        buf[i++] = DIVIDER;
        break;
      default:
        buf[i++] = *fmt;
    }
    i = (i < n - 1) ? i : n - 1;
  }
  buf[i] = '\0';

  pbl_strftime(out, size, buf, &data->tm);
  prv_uppercase(out);
}

static void prv_draw_pixel(GBitmapDataRowInfo *info, int16_t x, GColor color) {
  uint8_t *bp = info->data + x / 8;
  const uint8_t value = gcolor_equal(color, GColorWhite) ? 1 : 0;

  *bp ^= (-value ^ *bp) & (1 << (x % 8));
}

// Fades what the layer holds: amount of 256 of its pixels go to the background.
static void prv_dither(Layer *layer, GContext *ctx, uint8_t amount) {
  static const uint8_t map[8][8] = {
    {0, 128, 32, 160, 8, 136, 40, 168},   {192, 64, 224, 96, 200, 72, 232, 104},
    {48, 176, 16, 144, 56, 184, 24, 152}, {240, 112, 208, 80, 248, 120, 216, 88},
    {12, 140, 44, 172, 4, 132, 36, 164},  {204, 76, 236, 108, 196, 68, 228, 100},
    {60, 188, 28, 156, 52, 180, 20, 148}, {252, 124, 220, 92, 244, 116, 212, 84},
  };
  const GRect frame = layer->frame;
  GBitmap *fb = graphics_capture_frame_buffer(ctx);

  if (!fb) {
    return;
  }
  for (int16_t y = frame.origin.y; y < frame.origin.y + frame.size.h; y++) {
    GBitmapDataRowInfo info = gbitmap_get_data_row_info(fb, y);
    const int16_t maxx = PBL_MIN(frame.origin.x + frame.size.w, info.max_x);
    for (int16_t x = PBL_MAX(frame.origin.x, info.min_x); x < maxx; x++) {
      if (amount > map[y % 8][x % 8]) {
        prv_draw_pixel(&info, x, GColorWhite);
      }
    }
  }
  graphics_release_frame_buffer(ctx, fb);
}

static void prv_draw_digit(BrutalData *data, GContext *ctx, int digit, GPoint at) {
  GDrawCommandList *cmds = gdraw_command_image_get_command_list(data->digits);
  GDrawCommand *cmd = gdraw_command_list_get_command(cmds, digit);

  gdraw_command_set_hidden(cmd, false);
  gdraw_command_set_stroke_color(cmd, GColorBlack);
  gdraw_command_set_fill_color(cmd, GColorBlack);
  gdraw_command_image_draw(ctx, data->digits, at);
  gdraw_command_set_hidden(cmd, true);
}

static void prv_draw_digits_left(BrutalData *data, GContext *ctx, const char *str) {
  GPoint at = GPointZero;

  for (; *str; str++) {
    prv_draw_digit(data, ctx, *str - '0', at);
    at.x += DIGITS_WIDTH[*str - '0'] + SPACING;
  }
}

static void prv_draw_digits_right(BrutalData *data, GContext *ctx, const char *str, int16_t right) {
  GPoint at = GPoint(right, 0);

  for (int i = strlen(str); i; i--) {
    const int digit = str[i - 1] - '0';
    at.x -= DIGITS_WIDTH[digit];
    prv_draw_digit(data, ctx, digit, at);
    at.x -= SPACING;
  }
}

// The digits at the right, over a faint shadow of them at the left.
static void prv_draw_number(Layer *layer, GContext *ctx, const char *str) {
  BrutalData *data = app_state_get_user_data();

  prv_draw_digits_left(data, ctx, str);
  prv_dither(layer, ctx, 255 - SHADOW);
  prv_draw_digits_right(data, ctx, str, layer->bounds.size.w);
}

static void prv_body_proc(Layer *layer, GContext *ctx) {
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_rect(ctx, &layer->bounds);
}

static void prv_hour_proc(Layer *layer, GContext *ctx) {
  BrutalData *data = app_state_get_user_data();
  char buf[4];

  pbl_strftime(buf, sizeof(buf), clock_is_24h_style() ? "%H" : "%I", &data->tm);
  prv_draw_number(layer, ctx, buf);
}

static void prv_minute_proc(Layer *layer, GContext *ctx) {
  BrutalData *data = app_state_get_user_data();
  char buf[4];

  pbl_strftime(buf, sizeof(buf), "%M", &data->tm);
  prv_draw_number(layer, ctx, buf);
}

static void prv_bottom_proc(Layer *layer, GContext *ctx) {
  BrutalData *data = app_state_get_user_data();
  char buf[32];

  prv_format(data, BOTTOM, buf, sizeof(buf));
  prv_spread(buf, BOTTOMMAX);
  graphics_context_set_text_color(ctx, GColorBlack);
  graphics_draw_text(ctx, buf, data->font10, layer->bounds, GTextOverflowModeWordWrap,
                     GTextAlignmentRight, nullptr);
}

// Up the side, a character a line.
static void prv_side_proc(Layer *layer, GContext *ctx) {
  BrutalData *data = app_state_get_user_data();
  char tmp[32];
  char buf[64];
  size_t j = 0;

  prv_format(data, SIDE, tmp, sizeof(tmp));
  prv_spread(tmp, SIDEMAX);
  for (size_t i = 0; tmp[i] && j < sizeof(buf) - 2; i++) {
    buf[j++] = tmp[i];
    buf[j++] = '\n';
  }
  buf[j] = '\0';
  graphics_context_set_text_color(ctx, GColorBlack);
  graphics_draw_text(ctx, buf, data->font7, layer->bounds, GTextOverflowModeWordWrap,
                     GTextAlignmentLeft, nullptr);
}

static void prv_mark_text(BrutalData *data) {
  layer_mark_dirty(&data->bottom);
  layer_mark_dirty(&data->side);
}

static void prv_update_weather(BrutalData *data) {
  WeatherLocationForecast *forecast = weather_service_create_default_forecast();

  data->weather =
      forecast && forecast->current_temp != WEATHER_SERVICE_LOCATION_FORECAST_UNKNOWN_TEMP;
  if (forecast) {
    data->temp = forecast->current_temp;
    data->type = forecast->current_weather_type;
    weather_service_destroy_default_forecast(forecast);
  }
}

static void prv_weather_handler(PebbleEvent *event, void *context) {
  BrutalData *data = context;

  prv_update_weather(data);
  prv_mark_text(data);
}

static void prv_tick_handler(struct pbl_tm *tick_time, TimeUnits units_changed) {
  BrutalData *data = app_state_get_user_data();

  data->tm = *tick_time;
  prv_mark_text(data);
  if (units_changed & HOUR_UNIT) {
    layer_mark_dirty(&data->hour);
  }
  if (units_changed & MINUTE_UNIT) {
    layer_mark_dirty(&data->minute);
  }
}

static void prv_battery_handler(BatteryChargeState state) {
  BrutalData *data = app_state_get_user_data();

  data->battery = state.charge_percent;
  data->charging = state.is_charging;
  prv_mark_text(data);
}

static void prv_connection_handler(bool connected) {
  BrutalData *data = app_state_get_user_data();

  data->connected = connected;
  prv_mark_text(data);
}

static void prv_add(Layer *parent, Layer *layer, GRect frame, LayerUpdateProc proc) {
  layer_init(layer, &frame);
  layer_set_update_proc(layer, proc);
  layer_add_child(parent, layer);
}

static void prv_window_load(Window *window) {
  BrutalData *data = window_get_user_data(window);
  const int16_t digits_x = W - MARGIN - DIGITSW * 2 - SPACING;
  const int16_t minute_y = MARGIN + DIGITSH + SPACING;
  const int16_t bottom_y = minute_y + DIGITSH + SPACING - LETTERSPACING;

  prv_add(window_get_root_layer(window), &data->body, GRect(0, 0, W, H), prv_body_proc);
  prv_add(&data->body, &data->hour, GRect(digits_x, MARGIN, DIGITSW * 2 + SPACING, DIGITSH),
          prv_hour_proc);
  prv_add(&data->body, &data->minute, GRect(digits_x, minute_y, DIGITSW * 2 + SPACING, DIGITSH),
          prv_minute_proc);
  prv_add(&data->body, &data->bottom,
          GRect(MARGIN, bottom_y, W - MARGIN * 2 + LETTERSPACING, FONT10H), prv_bottom_proc);
  prv_add(&data->body, &data->side,
          GRect(MARGIN, MARGIN - LETTERSPACING, FONT7W,
                H - MARGIN * 2 - SPACING - FONT10H + LETTERSPACING * 2),
          prv_side_proc);
}

static void prv_window_unload(Window *window) {
  BrutalData *data = window_get_user_data(window);

  layer_deinit(&data->side);
  layer_deinit(&data->bottom);
  layer_deinit(&data->minute);
  layer_deinit(&data->hour);
  layer_deinit(&data->body);
}

static void prv_main(void) {
  BrutalData *data = app_zalloc_check(sizeof(*data));
  app_state_set_user_data(data);

  data->digits = gdraw_command_image_create_with_resource(RESOURCE_ID_BRUTAL_DIGITS);
  data->font10 = fonts_load_custom_font_system(SYSTEM_APP, RESOURCE_ID_BRUTAL_FONT_10);
  data->font7 = fonts_load_custom_font_system(SYSTEM_APP, RESOURCE_ID_BRUTAL_FONT_7);

  clock_get_time_tm(&data->tm);
  prv_update_weather(data);
  const BatteryChargeState battery = battery_state_service_peek();
  data->battery = battery.charge_percent;
  data->charging = battery.is_charging;
  data->connected = connection_service_peek_pebble_app_connection();

  window_init(&data->window, WINDOW_NAME("BRUTAL"));
  window_set_user_data(&data->window, data);
  window_set_window_handlers(&data->window, &(WindowHandlers){
                                              .load = prv_window_load,
                                              .unload = prv_window_unload,
                                            });
  app_window_stack_push(&data->window, true);

  tick_timer_service_subscribe(MINUTE_UNIT, prv_tick_handler);
  battery_state_service_subscribe(prv_battery_handler);
  connection_service_subscribe((ConnectionHandlers){
    .pebble_app_connection_handler = prv_connection_handler,
  });
  data->weather_event = (EventServiceInfo){
    .type = PEBBLE_WEATHER_EVENT,
    .handler = prv_weather_handler,
    .context = data,
  };
  event_service_client_subscribe(&data->weather_event);

  app_event_loop();

  event_service_client_unsubscribe(&data->weather_event);
  connection_service_unsubscribe();
  battery_state_service_unsubscribe();
  tick_timer_service_unsubscribe();
  window_deinit(&data->window);
  gdraw_command_image_destroy(data->digits);
  fonts_unload_custom_font(data->font10);
  fonts_unload_custom_font(data->font7);
  app_free(data);
}

const PebbleProcessMd *brutal_get_app_info(void) {
  static const PebbleProcessMdSystem s_app_md = {
    .common =
        {
          // UUID: ceab2ac8-a9b0-451c-a3e2-d00a8fd5fc53, one past the original's: the watch
          // refuses the original's ARM binary, which the phone may install under its own.
          .uuid =
              {0xce, 0xab, 0x2a, 0xc8, 0xa9, 0xb0, 0x45, 0x1c, 0xa3, 0xe2, 0xd0, 0x0a, 0x8f, 0xd5,
               0xfc, 0x53},
          .main_func = prv_main,
          .process_type = ProcessTypeWatchface,
        },
    .icon_resource_id = RESOURCE_ID_MENU_ICON_TICTOC_WATCH,
    .name = "BRUTAL",
  };
  return (const PebbleProcessMd *)&s_app_md;
}
