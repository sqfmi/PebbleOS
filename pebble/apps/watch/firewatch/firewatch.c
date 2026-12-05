/* FireWatch Dynamic, by Satvik Maurya: https://github.com/satvikmaurya/FireWatchDynamic */

// The watch face, on the firmware's own services rather than its phone script: the weather of
// the Weather app's default location, the clock's 12/24-hour style, and the time of day from the
// hour. Its scenes are 200x228; on this 200x200 display the info panel moves up onto the dark
// forest at their foot, and the scenes and icons are dithered to 1 bit (see assets.py).

#include "firewatch.h"

#include <pbl/util/size.h>

#include <applib/app.h>
#include <applib/app_malloc.h>
#include <applib/battery_state_service.h>
#include <applib/event_service_client.h>
#include <applib/fonts/fonts.h>
#include <applib/graphics/gpath.h>
#include <applib/graphics/graphics.h>
#include <applib/health_service.h>
#include <applib/pbl_std/pbl_std.h>
#include <applib/tick_timer_service.h>
#include <applib/ui/app_window_stack.h>
#include <applib/ui/ui.h>
#include <pebble/services/clock.h>
#include <pebble/services/weather/weather_service.h>
#include <process_state/app_state/app_state.h>
#include <resource/resource_ids.auto.h>

#define W         200
#define SCENE_H   200
#define INFO_Y    103 // 131 on the 228-row display it was drawn for
#define INFO_H    97
#define TIME_W    125
#define STAT_X    128
#define STAT_ROW  22
#define STAT_ICON 18
#define STAT_GAP  5
#define STAT_TOP  5

typedef enum {
  COND_CLEAR,
  COND_PARTLY,
  COND_CLOUDY,
  COND_RAIN,
  COND_SNOW,
  COND_STORM,
} WxCond;

typedef enum {
  TOD_NIGHT,
  TOD_DAWN,
  TOD_DAY,
  TOD_DUSK,
} Tod;

typedef struct {
  Window window;
  Layer scene;
  Layer info;
  GFont time_font;
  GFont date_font;
  GFont stat_font;
  GPath *batt_path;
  GBitmap *icon_steps;
  GBitmap *icon_heart;
  GBitmap *icon_temp;
  GBitmap *scene_bmp;
  uint32_t scene_res;
  EventServiceInfo weather_event;
  struct pbl_tm tm;
  WxCond cond;
  int temp;
  bool wx_ready;
  int steps;
  int hr;
  int bat;
} FireWatchData;

static const GPoint BATT_PTS[] = {
  {0, 5}, {2, 3}, {14, 3}, {15, 5}, {15, 14}, {14, 15}, {2, 15}, {0, 14},
};
static const GPathInfo BATT_INFO = {PBL_ARRAY_SIZE(BATT_PTS), (GPoint *)BATT_PTS};

static const char *const DAYS[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
static const char *const MONTHS[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                     "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

static WxCond prv_cond(WeatherType type) {
  switch (type) {
    case WeatherType_PartlyCloudy:
      return COND_PARTLY;
    case WeatherType_CloudyDay:
      return COND_CLOUDY;
    case WeatherType_LightRain:
      return COND_RAIN;
    case WeatherType_HeavyRain:
      return COND_STORM;
    case WeatherType_LightSnow:
    case WeatherType_HeavySnow:
    case WeatherType_RainAndSnow:
      return COND_SNOW;
    default:
      return COND_CLEAR;
  }
}

static Tod prv_tod(int hour) {
  if (hour < 5 || hour >= 20) {
    return TOD_NIGHT;
  }
  if (hour < 8) {
    return TOD_DAWN;
  }
  if (hour < 18) {
    return TOD_DAY;
  }
  return TOD_DUSK;
}

static uint32_t prv_scene_resource(Tod tod, WxCond cond) {
  if (tod == TOD_DAWN || tod == TOD_DUSK) {
    switch (cond) {
      case COND_CLEAR:
      case COND_PARTLY:
      case COND_CLOUDY:
        return (tod == TOD_DAWN) ? RESOURCE_ID_FIREWATCH_SCENE_DAWN_CLEAR
                                 : RESOURCE_ID_FIREWATCH_SCENE_DUSK_CLEAR;
      case COND_SNOW:
        return RESOURCE_ID_FIREWATCH_SCENE_DUSK_SNOW;
      default:
        return (tod == TOD_DAWN) ? RESOURCE_ID_FIREWATCH_SCENE_DAWN_RAIN
                                 : RESOURCE_ID_FIREWATCH_SCENE_DUSK_RAIN;
    }
  }

  if (tod == TOD_NIGHT) {
    switch (cond) {
      case COND_CLEAR:
      case COND_PARTLY:
        return RESOURCE_ID_FIREWATCH_SCENE_NIGHT_CLEAR;
      case COND_CLOUDY:
        return RESOURCE_ID_FIREWATCH_SCENE_NIGHT_CLOUD;
      case COND_SNOW:
        return RESOURCE_ID_FIREWATCH_SCENE_NIGHT_SNOW;
      case COND_STORM:
        return RESOURCE_ID_FIREWATCH_SCENE_NIGHT_STORM;
      default:
        return RESOURCE_ID_FIREWATCH_SCENE_NIGHT_RAIN;
    }
  }

  switch (cond) {
    case COND_CLEAR:
      return RESOURCE_ID_FIREWATCH_SCENE_DAY_CLEAR;
    case COND_PARTLY:
      return RESOURCE_ID_FIREWATCH_SCENE_DAY_PARTLY;
    case COND_CLOUDY:
      return RESOURCE_ID_FIREWATCH_SCENE_DAY_CLOUD;
    case COND_SNOW:
      return RESOURCE_ID_FIREWATCH_SCENE_DAY_SNOW;
    case COND_STORM:
      return RESOURCE_ID_FIREWATCH_SCENE_DAY_STORM;
    default:
      return RESOURCE_ID_FIREWATCH_SCENE_DAY_RAIN;
  }
}

static void prv_scene_proc(Layer *layer, GContext *ctx) {
  FireWatchData *data = app_state_get_user_data();
  const uint32_t res = prv_scene_resource(prv_tod(data->tm.tm_hour), data->cond);

  if (res != data->scene_res) {
    gbitmap_destroy(data->scene_bmp);
    data->scene_bmp = gbitmap_create_with_resource(res);
    data->scene_res = res;
  }
  if (data->scene_bmp) {
    graphics_context_set_compositing_mode(ctx, GCompOpAssign);
    graphics_draw_bitmap_in_rect(ctx, data->scene_bmp, &GRect(0, 0, W, SCENE_H));
  }
}

static void prv_icon_batt(FireWatchData *data, GContext *ctx, int x, int y) {
  graphics_context_set_fill_color(ctx, GColorWhite);
  gpath_move_to(data->batt_path, GPoint(x, y));
  gpath_draw_filled(ctx, data->batt_path);
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, &GRect(x + 2, y + 5, 11, 9));
  graphics_context_set_fill_color(ctx, GColorWhite);
  const int fill = (data->bat * 11) / 100;
  if (fill > 0) {
    graphics_fill_rect(ctx, &GRect(x + 2, y + 5, fill, 9));
  }
  graphics_fill_rect(ctx, &GRect(x + 15, y + 7, 3, 5));
}

static void prv_stat(FireWatchData *data, GContext *ctx, int row, const char *text) {
  const int text_x = STAT_X + 6 + STAT_ICON + STAT_GAP;
  const int text_w = W - 4 - text_x;

  graphics_draw_text(ctx, text, data->stat_font,
                     GRect(text_x, STAT_TOP + row * STAT_ROW - 3, text_w, STAT_ROW),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft, nullptr);
}

static void prv_info_proc(Layer *layer, GContext *ctx) {
  FireWatchData *data = app_state_get_user_data();
  const int icon_x = STAT_X + 6;
  char buf[20];

  graphics_context_set_text_color(ctx, GColorWhite);

  if (clock_is_24h_style()) {
    pbl_snprintf(buf, sizeof(buf), "%02d:%02d", data->tm.tm_hour, data->tm.tm_min);
  } else {
    const int hour = (data->tm.tm_hour % 12) ? (data->tm.tm_hour % 12) : 12;
    pbl_snprintf(buf, sizeof(buf), "%d:%02d", hour, data->tm.tm_min);
  }
  graphics_draw_text(ctx, buf, data->time_font, GRect(2, 2, TIME_W - 4, 48),
                     GTextOverflowModeWordWrap, GTextAlignmentCenter, nullptr);

  pbl_snprintf(buf, sizeof(buf), "%s %d %s", DAYS[data->tm.tm_wday], data->tm.tm_mday,
               MONTHS[data->tm.tm_mon]);
  graphics_draw_text(ctx, buf, data->date_font, GRect(2, 52, TIME_W - 4, 20),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, nullptr);

  // White on black: OR keeps the scene around them.
  graphics_context_set_compositing_mode(ctx, GCompOpOr);
  graphics_draw_bitmap_in_rect(ctx, data->icon_temp, &GRect(icon_x + 4, STAT_TOP + 1, 8, 16));
  graphics_draw_bitmap_in_rect(ctx, data->icon_steps,
                               &GRect(icon_x + 2, STAT_TOP + STAT_ROW + 1, 12, 16));
  graphics_draw_bitmap_in_rect(ctx, data->icon_heart,
                               &GRect(icon_x, STAT_TOP + 2 * STAT_ROW + 1, 16, 14));
  graphics_context_set_compositing_mode(ctx, GCompOpAssign);

  if (data->wx_ready) {
    pbl_snprintf(buf, sizeof(buf), "%d\xc2\xb0", data->temp);
  } else {
    pbl_snprintf(buf, sizeof(buf), "--\xc2\xb0");
  }
  prv_stat(data, ctx, 0, buf);

  if (data->steps >= 1000) {
    pbl_snprintf(buf, sizeof(buf), "%d,%03d", data->steps / 1000, data->steps % 1000);
  } else {
    pbl_snprintf(buf, sizeof(buf), "%d", data->steps);
  }
  prv_stat(data, ctx, 1, buf);

  if (data->hr > 0) {
    pbl_snprintf(buf, sizeof(buf), "%d", data->hr);
  } else {
    pbl_snprintf(buf, sizeof(buf), "--");
  }
  prv_stat(data, ctx, 2, buf);

  prv_icon_batt(data, ctx, icon_x, STAT_TOP + 3 * STAT_ROW);
  pbl_snprintf(buf, sizeof(buf), "%d%%", data->bat);
  prv_stat(data, ctx, 3, buf);
}

static void prv_redraw(FireWatchData *data) {
  layer_mark_dirty(&data->scene);
  layer_mark_dirty(&data->info);
}

static void prv_update_weather(FireWatchData *data) {
  WeatherLocationForecast *forecast = weather_service_create_default_forecast();

  data->wx_ready = (forecast != nullptr) &&
                   (forecast->current_temp != WEATHER_SERVICE_LOCATION_FORECAST_UNKNOWN_TEMP);
  if (forecast) {
    data->temp = forecast->current_temp;
    data->cond = prv_cond(forecast->current_weather_type);
    weather_service_destroy_default_forecast(forecast);
  } else {
    data->cond = COND_CLEAR;
  }
}

static void prv_update_health(FireWatchData *data) {
  data->steps = (int)health_service_sum_today(HealthMetricStepCount);
  data->hr = (int)health_service_peek_current_value(HealthMetricHeartRateBPM);
}

static void prv_weather_handler(PebbleEvent *event, void *context) {
  FireWatchData *data = context;

  prv_update_weather(data);
  prv_redraw(data);
}

static void prv_tick_handler(struct pbl_tm *tick_time, TimeUnits units_changed) {
  FireWatchData *data = app_state_get_user_data();

  data->tm = *tick_time;
  prv_redraw(data);
}

static void prv_battery_handler(BatteryChargeState state) {
  FireWatchData *data = app_state_get_user_data();

  data->bat = state.charge_percent;
  layer_mark_dirty(&data->info);
}

static void prv_health_handler(HealthEventType event, void *context) {
  FireWatchData *data = context;

  prv_update_health(data);
  layer_mark_dirty(&data->info);
}

static void prv_window_load(Window *window) {
  FireWatchData *data = window_get_user_data(window);
  Layer *root = window_get_root_layer(window);

  layer_init(&data->scene, &GRect(0, 0, W, SCENE_H));
  layer_set_update_proc(&data->scene, prv_scene_proc);
  layer_add_child(root, &data->scene);

  layer_init(&data->info, &GRect(0, INFO_Y, W, INFO_H));
  layer_set_update_proc(&data->info, prv_info_proc);
  layer_add_child(root, &data->info);

  data->time_font = fonts_get_system_font(FONT_KEY_LECO_38_BOLD_NUMBERS);
  data->date_font = fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
  data->stat_font = fonts_get_system_font(FONT_KEY_GOTHIC_18);

  data->icon_steps = gbitmap_create_with_resource(RESOURCE_ID_FIREWATCH_ICON_STEPS);
  data->icon_heart = gbitmap_create_with_resource(RESOURCE_ID_FIREWATCH_ICON_HEART);
  data->icon_temp = gbitmap_create_with_resource(RESOURCE_ID_FIREWATCH_ICON_TEMP);
  data->batt_path = gpath_create(&BATT_INFO);
}

static void prv_window_unload(Window *window) {
  FireWatchData *data = window_get_user_data(window);

  gbitmap_destroy(data->icon_steps);
  gbitmap_destroy(data->icon_heart);
  gbitmap_destroy(data->icon_temp);
  gbitmap_destroy(data->scene_bmp);
  gpath_destroy(data->batt_path);
  layer_deinit(&data->scene);
  layer_deinit(&data->info);
}

static void prv_main(void) {
  FireWatchData *data = app_zalloc_check(sizeof(*data));
  app_state_set_user_data(data);

  data->scene_res = UINT32_MAX;
  clock_get_time_tm(&data->tm);
  prv_update_weather(data);
  prv_update_health(data);
  data->bat = battery_state_service_peek().charge_percent;

  window_init(&data->window, WINDOW_NAME("FireWatch"));
  window_set_user_data(&data->window, data);
  window_set_background_color(&data->window, GColorBlack);
  window_set_window_handlers(&data->window, &(WindowHandlers){
                                              .load = prv_window_load,
                                              .unload = prv_window_unload,
                                            });
  app_window_stack_push(&data->window, true);

  tick_timer_service_subscribe(MINUTE_UNIT, prv_tick_handler);
  battery_state_service_subscribe(prv_battery_handler);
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
  battery_state_service_unsubscribe();
  tick_timer_service_unsubscribe();
  window_deinit(&data->window);
  app_free(data);
}

const PebbleProcessMd *firewatch_get_app_info(void) {
  static const PebbleProcessMdSystem s_app_md = {
    .common =
        {
          // UUID: 0de960fa-1ad2-4fa7-af23-b50442caf56b, one past the original's: the watch
          // refuses the original's ARM binary, which the phone may install under its own.
          .uuid =
              {0x0d, 0xe9, 0x60, 0xfa, 0x1a, 0xd2, 0x4f, 0xa7, 0xaf, 0x23, 0xb5, 0x04, 0x42, 0xca,
               0xf5, 0x6b},
          .main_func = prv_main,
          .process_type = ProcessTypeWatchface,
        },
    .icon_resource_id = RESOURCE_ID_MENU_ICON_TICTOC_WATCH,
    .name = "FireWatch",
  };
  return (const PebbleProcessMd *)&s_app_md;
}
