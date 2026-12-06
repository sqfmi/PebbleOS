/* SPDX-FileCopyrightText: 2026 Andrew Klitbo */
/* SPDX-License-Identifier: AGPL-3.0-or-later */

// Runtime, by Andrew Klitbo (Null Syntax), for 1-bit 200x200 displays: its default desktop, a VS
// Code editor, in the Mono theme. The time and date sit in the editor, and the terminal panel
// shows the weather, heart rate and steps, with the battery, bluetooth and Quiet Time in the tab
// strip. Its settings, other desktops and themes are left out. The Emery layout is kept, its
// frame cut from 228 to 200 rows where it only repeats.

#include "runtime.h"

#include <string.h>

#include <pbl/util/size.h>

#include <applib/app.h>
#include <applib/app_malloc.h>
#include <applib/battery_state_service.h>
#include <applib/connection_service.h>
#include <applib/event_service_client.h>
#include <applib/fonts/fonts.h>
#include <applib/graphics/graphics.h>
#include <applib/graphics/gtypes.h>
#include <applib/health_service.h>
#include <applib/pbl_std/pbl_std.h>
#include <applib/tick_timer_service.h>
#include <applib/ui/app_window_stack.h>
#include <applib/ui/ui.h>
#include <pebble/services/clock.h>
#include <pebble/services/notifications/do_not_disturb.h>
#include <pebble/services/weather/weather_service.h>
#include <process_state/app_state/app_state.h>
#include <resource/resource_ids.auto.h>

#define W 200
#define H 200

#define TIME_RECT  GRect(23, 8, 172, 86)
#define DATE_RECT  GRect(18, 96, 182, 22)
#define COND_RECT  GRect(38, 150, 70, 18)
#define TEMP_RECT  GRect(38, 163, 70, 18)
#define HR_RECT    GRect(124, 150, 76, 18)
#define STEPS_RECT GRect(124, 163, 76, 18)
#define WX_ORIGIN  GPoint(24, 153)
#define WX_SIZE    12

// The tab strip's status, packed leftwards from the battery cell.
#define BATT_RECT     GRect(181, 17, 13, 8)
#define BATT_NUB_W    2
#define PERCENT_Y     12
#define PERCENT_H     18
#define PERCENT_MAX_W 40
#define STATUS_Y      17
#define STATUS_GAP    4

typedef enum {
  WX_CLEAR,
  WX_NIGHT_CLEAR,
  WX_PARTLY_CLOUDY,
  WX_NIGHT_PARTLY_CLOUDY,
  WX_CLOUDY,
  WX_DRIZZLE,
  WX_RAIN,
  WX_SNOW,
  WX_SNOW_WIND,
  WX_SLEET,
  WX_NA,
  WX_COUNT
} WeatherIcon;

typedef enum {
  STATUS_BT,
  STATUS_BT_OFF,
  STATUS_QUIET,
  STATUS_COUNT
} StatusIcon;

// The status sheet's glyphs: where each starts, its size and its blank columns.
static const struct {
  int16_t x;
  GSize size;
  int8_t west;
  int8_t east;
} s_status[STATUS_COUNT] = {
  [STATUS_BT] = {0, {10, 10}, 2, 3},
  [STATUS_BT_OFF] = {10, {10, 10}, 0, 0},
  [STATUS_QUIET] = {20, {11, 8}, 0, 0},
};

typedef struct {
  Window window;
  Layer canvas;
  EventServiceInfo weather_event;
  GBitmap *background;
  GBitmap *weather_sheet;
  GBitmap *weather[WX_COUNT];
  GBitmap *status_sheet;
  GBitmap *status[STATUS_COUNT];
  GFont font_time;
  GFont font_date;
  GFont font_text;
  struct pbl_tm tm;
  bool weather_known;
  int temp;
  WeatherType type;
  int steps;
  int battery;
  bool connected;
} RuntimeData;

// ---------------------------------------------------------------------------- data

static void prv_update_weather(RuntimeData *data) {
  WeatherLocationForecast *forecast = weather_service_create_default_forecast();

  data->weather_known =
      forecast && forecast->current_temp != WEATHER_SERVICE_LOCATION_FORECAST_UNKNOWN_TEMP;
  if (forecast) {
    data->temp = forecast->current_temp;
    data->type = forecast->current_weather_type;
    weather_service_destroy_default_forecast(forecast);
  }
}

static void prv_update_steps(RuntimeData *data) {
  data->steps = (int)health_service_sum_today(HealthMetricStepCount);
}

static bool prv_is_night(const RuntimeData *data) {
  return data->tm.tm_hour < 7 || data->tm.tm_hour >= 19;
}

static WeatherIcon prv_weather_icon(const RuntimeData *data) {
  if (!data->weather_known) {
    return WX_NA;
  }
  const bool night = prv_is_night(data);
  switch (data->type) {
    case WeatherType_Sun:
      return night ? WX_NIGHT_CLEAR : WX_CLEAR;
    case WeatherType_PartlyCloudy:
      return night ? WX_NIGHT_PARTLY_CLOUDY : WX_PARTLY_CLOUDY;
    case WeatherType_CloudyDay:
      return WX_CLOUDY;
    case WeatherType_LightRain:
      return WX_DRIZZLE;
    case WeatherType_HeavyRain:
      return WX_RAIN;
    case WeatherType_LightSnow:
      return WX_SNOW;
    case WeatherType_HeavySnow:
      return WX_SNOW_WIND;
    case WeatherType_RainAndSnow:
      return WX_SLEET;
    default:
      return WX_NA;
  }
}

// The framework's short condition labels.
static const char *prv_condition(const RuntimeData *data) {
  if (!data->weather_known) {
    return "--";
  }
  switch (data->type) {
    case WeatherType_Sun:
      return "CLEAR";
    case WeatherType_PartlyCloudy:
      return "PCLDY";
    case WeatherType_CloudyDay:
      return "CLDY";
    case WeatherType_LightRain:
      return "DRZL";
    case WeatherType_HeavyRain:
      return "RAIN";
    case WeatherType_LightSnow:
    case WeatherType_HeavySnow:
      return "SNOW";
    case WeatherType_RainAndSnow:
      return "SNSH";
    default:
      return "--";
  }
}

// ---------------------------------------------------------------------------- drawing

static void prv_text(GContext *ctx, const char *text, GFont font, GRect box, GTextAlignment align) {
  graphics_draw_text(ctx, text, font, box, GTextOverflowModeFill, align, nullptr);
}

static void prv_battery(GContext *ctx, int level) {
  GRect cell = BATT_RECT;

  graphics_draw_rect(ctx, &cell);
  graphics_fill_rect(ctx, &GRect(cell.origin.x + cell.size.w, cell.origin.y + cell.size.h / 4,
                                 BATT_NUB_W, cell.size.h / 2));
  const int inner_w = cell.size.w - 2;
  const int fill_w = (level * inner_w + 50) / 100;
  if (fill_w > 0) {
    graphics_fill_rect(ctx, &GRect(cell.origin.x + 1, cell.origin.y + 1, fill_w, cell.size.h - 2));
  }
}

// Draws a status glyph with its art STATUS_GAP left of *right, and moves *right past it.
static void prv_pack(GContext *ctx, const RuntimeData *data, StatusIcon icon, int *right) {
  const int x = *right - s_status[icon].size.w + s_status[icon].east;

  graphics_draw_bitmap_in_rect(ctx, data->status[icon],
                               &(GRect){{x, STATUS_Y}, s_status[icon].size});
  *right = x + s_status[icon].west - STATUS_GAP;
}

static void prv_status(GContext *ctx, const RuntimeData *data) {
  int level = PBL_MAX(0, PBL_MIN(data->battery, 100));
  char percent[8];

  prv_battery(ctx, level);
  int right = BATT_RECT.origin.x - STATUS_GAP;
  pbl_snprintf(percent, sizeof(percent), "%d%%", level);
  const GRect box = GRect(right - PERCENT_MAX_W, PERCENT_Y, PERCENT_MAX_W, PERCENT_H);
  const GSize size = app_graphics_text_layout_get_content_size(
      percent, data->font_text, box, GTextOverflowModeFill, GTextAlignmentRight);
  prv_text(ctx, percent, data->font_text, box, GTextAlignmentRight);
  right -= size.w + STATUS_GAP;
  prv_pack(ctx, data, data->connected ? STATUS_BT : STATUS_BT_OFF, &right);
  if (do_not_disturb_is_active()) {
    prv_pack(ctx, data, STATUS_QUIET, &right);
  }
}

static void prv_canvas_proc(Layer *layer, GContext *ctx) {
  RuntimeData *data = app_state_get_user_data();
  char buf[24];
  char date[16];

  graphics_draw_bitmap_in_rect(ctx, data->background, &GRect(0, 0, W, H));
  graphics_context_set_text_color(ctx, GColorWhite);
  graphics_context_set_stroke_color(ctx, GColorWhite);
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_context_set_compositing_mode(ctx, GCompOpOr);

  pbl_strftime(buf, sizeof(buf), clock_is_24h_style() ? "%H:%M" : "%I:%M", &data->tm);
  prv_text(ctx, buf, data->font_time, TIME_RECT, GTextAlignmentCenter);

  pbl_strftime(date, sizeof(date), "%b %d", &data->tm);
  for (char *c = date; *c; c++) {
    if (*c >= 'a' && *c <= 'z') {
      *c -= 'a' - 'A';
    }
  }
  pbl_snprintf(buf, sizeof(buf), "\"%s\";", date);
  prv_text(ctx, buf, data->font_date, DATE_RECT, GTextAlignmentCenter);

  graphics_draw_bitmap_in_rect(ctx, data->weather[prv_weather_icon(data)],
                               &(GRect){WX_ORIGIN, {WX_SIZE, WX_SIZE}});
  prv_text(ctx, prv_condition(data), data->font_text, COND_RECT, GTextAlignmentLeft);
  if (data->weather_known) {
    pbl_snprintf(buf, sizeof(buf), "%d°", data->temp);
  } else {
    strcpy(buf, "--");
  }
  prv_text(ctx, buf, data->font_text, TEMP_RECT, GTextAlignmentLeft);

  // No heart rate sensor: the face's reading for none.
  prv_text(ctx, "--", data->font_text, HR_RECT, GTextAlignmentLeft);
  pbl_snprintf(buf, sizeof(buf), "%d", data->steps);
  prv_text(ctx, buf, data->font_text, STEPS_RECT, GTextAlignmentLeft);

  prv_status(ctx, data);
}

// ---------------------------------------------------------------------------- events

static void prv_redraw(RuntimeData *data) {
  layer_mark_dirty(&data->canvas);
}

static void prv_weather_handler(PebbleEvent *event, void *context) {
  RuntimeData *data = context;

  prv_update_weather(data);
  prv_redraw(data);
}

static void prv_tick_handler(struct pbl_tm *tick_time, TimeUnits units_changed) {
  RuntimeData *data = app_state_get_user_data();

  data->tm = *tick_time;
  prv_update_steps(data);
  prv_redraw(data);
}

static void prv_battery_handler(BatteryChargeState state) {
  RuntimeData *data = app_state_get_user_data();

  data->battery = state.charge_percent;
  prv_redraw(data);
}

static void prv_connection_handler(bool connected) {
  RuntimeData *data = app_state_get_user_data();

  data->connected = connected;
  prv_redraw(data);
}

static void prv_health_handler(HealthEventType event, void *context) {
  RuntimeData *data = context;

  prv_update_steps(data);
  prv_redraw(data);
}

static void prv_window_load(Window *window) {
  RuntimeData *data = window_get_user_data(window);

  layer_init(&data->canvas, &GRect(0, 0, W, H));
  layer_set_update_proc(&data->canvas, prv_canvas_proc);
  layer_add_child(window_get_root_layer(window), &data->canvas);

  data->background = gbitmap_create_with_resource(RESOURCE_ID_RUNTIME_BACKGROUND);
  data->weather_sheet = gbitmap_create_with_resource(RESOURCE_ID_RUNTIME_WEATHER);
  for (int i = 0; i < WX_COUNT; i++) {
    data->weather[i] =
        gbitmap_create_as_sub_bitmap(data->weather_sheet, GRect(i * WX_SIZE, 0, WX_SIZE, WX_SIZE));
  }
  data->status_sheet = gbitmap_create_with_resource(RESOURCE_ID_RUNTIME_STATUS);
  for (int i = 0; i < STATUS_COUNT; i++) {
    data->status[i] = gbitmap_create_as_sub_bitmap(data->status_sheet,
                                                   (GRect){{s_status[i].x, 0}, s_status[i].size});
  }
  data->font_time = fonts_load_custom_font_system(SYSTEM_APP, RESOURCE_ID_RUNTIME_TEKO_82);
  data->font_date = fonts_load_custom_font_system(SYSTEM_APP, RESOURCE_ID_RUNTIME_STM_20);
  data->font_text = fonts_load_custom_font_system(SYSTEM_APP, RESOURCE_ID_RUNTIME_STM_14);
}

static void prv_window_unload(Window *window) {
  RuntimeData *data = window_get_user_data(window);

  fonts_unload_custom_font(data->font_text);
  fonts_unload_custom_font(data->font_date);
  fonts_unload_custom_font(data->font_time);
  for (int i = 0; i < STATUS_COUNT; i++) {
    gbitmap_destroy(data->status[i]);
  }
  gbitmap_destroy(data->status_sheet);
  for (int i = 0; i < WX_COUNT; i++) {
    gbitmap_destroy(data->weather[i]);
  }
  gbitmap_destroy(data->weather_sheet);
  gbitmap_destroy(data->background);
  layer_deinit(&data->canvas);
}

static void prv_main(void) {
  RuntimeData *data = app_zalloc_check(sizeof(*data));
  app_state_set_user_data(data);

  clock_get_time_tm(&data->tm);
  prv_update_weather(data);
  prv_update_steps(data);
  data->battery = battery_state_service_peek().charge_percent;
  data->connected = connection_service_peek_pebble_app_connection();

  window_init(&data->window, WINDOW_NAME("Runtime"));
  window_set_user_data(&data->window, data);
  window_set_background_color(&data->window, GColorBlack);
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
  health_service_events_subscribe(prv_health_handler, data);
  data->weather_event = (EventServiceInfo){
    .type = PEBBLE_WEATHER_EVENT,
    .handler = prv_weather_handler,
    .context = data,
  };
  event_service_client_subscribe(&data->weather_event);

  app_event_loop();

  event_service_client_unsubscribe(&data->weather_event);
  health_service_events_unsubscribe();
  connection_service_unsubscribe();
  battery_state_service_unsubscribe();
  tick_timer_service_unsubscribe();
  window_deinit(&data->window);
  app_free(data);
}

const PebbleProcessMd *runtime_get_app_info(void) {
  static const PebbleProcessMdSystem s_app_md = {
    .common =
        {
          // UUID: 1ab9dff0-f6fd-4e0a-8e23-bc9ff80d45f3, one past the original's: the watch
          // refuses the original's ARM binary, which the phone may install under its own.
          .uuid =
              {0x1a, 0xb9, 0xdf, 0xf0, 0xf6, 0xfd, 0x4e, 0x0a, 0x8e, 0x23, 0xbc, 0x9f, 0xf8, 0x0d,
               0x45, 0xf3},
          .main_func = prv_main,
          .process_type = ProcessTypeWatchface,
        },
    .icon_resource_id = RESOURCE_ID_MENU_ICON_TICTOC_WATCH,
    .name = "Runtime",
  };
  return (const PebbleProcessMd *)&s_app_md;
}
