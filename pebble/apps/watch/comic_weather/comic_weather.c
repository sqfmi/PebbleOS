/* SPDX-FileCopyrightText: 2026 chocholom */
/* SPDX-License-Identifier: GPL-3.0-only */

// Comic Weather HR, by chocholom: https://github.com/chocholom/pebble_commics_weather_watchface
//
// The watch face on the firmware's own services rather than its phone script: the weather of the
// Weather app's default location (its hourly series when the phone sends them), the clock's
// 12/24-hour style, health and battery. Its page is 200x228; here it is drawn at 200x200, so
// its places are given on the original page and squashed with Y(). The art is dithered to 1 bit
// by assets.py. Its settings, shake pages and night theme are left out.

#include "comic_weather.h"

#include <string.h>

#include <pbl/util/size.h>

#include <applib/app.h>
#include <applib/app_malloc.h>
#include <applib/battery_state_service.h>
#include <applib/connection_service.h>
#include <applib/event_service_client.h>
#include <applib/fonts/fonts.h>
#include <applib/graphics/graphics.h>
#include <applib/graphics/text.h>
#include <applib/health_service.h>
#include <applib/pbl_std/pbl_std.h>
#include <applib/tick_timer_service.h>
#include <applib/ui/app_window_stack.h>
#include <applib/ui/ui.h>
#include <pebble/services/blob_db/watch_app_prefs_db.h>
#include <pebble/services/blob_db/weather_db.h>
#include <pebble/services/clock.h>
#include <pebble/services/weather/weather_service.h>
#include <pebble/services/weather/weather_service_private.h>
#include <process_state/app_state/app_state.h>
#include <resource/resource.h>
#include <resource/resource_ids.auto.h>

#define W     200
#define H     200
#define PAGE  228
#define Y(y)  (((y) * H + PAGE / 2) / PAGE)
#define ICON  19
#define HOURS (2 * WEATHER_DB_HOURLY_COUNT)
#define CELLS 4

#define SCENE_BOX    GRect(84, 17, 116, 69)
#define TOMORROW_BOX GRect(128, 140, 72, 60)

#define WMO_FOG_1   45
#define WMO_FOG_2   48
#define WMO_THUNDER 95
#define WMO_UNKNOWN 0xFF
#define POP_UNKNOWN 0xFF

typedef enum {
  KIND_CLEAR,
  KIND_CLOUD,
  KIND_RAIN,
  KIND_SNOW,
  KIND_STORM,
  KIND_FOG,
} Kind;

typedef enum {
  THEME_NICE,
  THEME_CLOUD,
  THEME_RAIN,
  THEME_SNOW,
} Theme;

typedef struct {
  bool valid;
  int temp;
  WeatherType type;
  int tomorrow_low;
  int tomorrow_high;
  WeatherType tomorrow_type;
  uint8_t wmo;
  // Today's hours, then tomorrow's; an unknown hour has type WeatherType_Unknown.
  uint8_t hour_type[HOURS];
  int8_t hour_temp[HOURS];
  uint8_t hour_pop[HOURS];
} Wx;

typedef struct {
  Window window;
  Layer canvas;
  GFont font_time;
  GFont font_big;
  GFont font_med;
  GFont font_small;
  GBitmap *base;
  GBitmap *icons;
  GBitmap *scene;
  uint32_t scene_res;
  GBitmap *tomorrow;
  uint32_t tomorrow_res;
  EventServiceInfo weather_event;
  struct pbl_tm tm;
  Wx wx;
  int steps;
  int hr;
  int bat;
  bool connected;
} ComicData;

static const char *const DAYS[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
static const char *const MONTHS[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                     "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};

static const uint32_t SCENES[] = {
  [KIND_CLEAR] = RESOURCE_ID_COMIC_WEATHER_SCENE_CLEAR,
  [KIND_CLOUD] = RESOURCE_ID_COMIC_WEATHER_SCENE_CLOUD,
  [KIND_RAIN] = RESOURCE_ID_COMIC_WEATHER_SCENE_RAIN,
  [KIND_SNOW] = RESOURCE_ID_COMIC_WEATHER_SCENE_SNOW,
  [KIND_STORM] = RESOURCE_ID_COMIC_WEATHER_SCENE_STORM,
  [KIND_FOG] = RESOURCE_ID_COMIC_WEATHER_SCENE_FOG,
};

static const uint32_t THEMES[] = {
  [THEME_NICE] = RESOURCE_ID_COMIC_WEATHER_TOMORROW_NICE,
  [THEME_CLOUD] = RESOURCE_ID_COMIC_WEATHER_TOMORROW_CLOUD,
  [THEME_RAIN] = RESOURCE_ID_COMIC_WEATHER_TOMORROW_RAIN,
  [THEME_SNOW] = RESOURCE_ID_COMIC_WEATHER_TOMORROW_SNOW,
};

// ---------------------------------------------------------------------------- weather

static Kind prv_kind(WeatherType type) {
  switch (type) {
    case WeatherType_Sun:
      return KIND_CLEAR;
    case WeatherType_LightRain:
    case WeatherType_HeavyRain:
      return KIND_RAIN;
    case WeatherType_LightSnow:
    case WeatherType_HeavySnow:
    case WeatherType_RainAndSnow:
      return KIND_SNOW;
    default:
      return KIND_CLOUD;
  }
}

// The day's WMO code tells thunder and fog, which the condition types do not.
static Kind prv_current_kind(const Wx *wx) {
  if (!wx->valid) {
    return KIND_CLEAR;
  }
  const Kind kind = prv_kind(wx->type);

  if (wx->wmo == WMO_UNKNOWN) {
    return kind;
  }
  if (kind == KIND_RAIN && wx->wmo >= WMO_THUNDER) {
    return KIND_STORM;
  }
  if (kind == KIND_CLOUD && (wx->wmo == WMO_FOG_1 || wx->wmo == WMO_FOG_2)) {
    return KIND_FOG;
  }
  return kind;
}

static const char *prv_label(const Wx *wx) {
  if (!wx->valid) {
    return "SYNCING";
  }
  switch (prv_current_kind(wx)) {
    case KIND_STORM:
      return "STORM";
    case KIND_FOG:
      return "FOG";
    default:
      break;
  }
  switch (wx->type) {
    case WeatherType_Sun:
      return "CLEAR";
    case WeatherType_LightRain:
      return "RAIN";
    case WeatherType_HeavyRain:
      return "HEAVY RAIN";
    case WeatherType_LightSnow:
      return "SNOW";
    case WeatherType_HeavySnow:
      return "HEAVY SNOW";
    case WeatherType_RainAndSnow:
      return "SLEET";
    default:
      return "CLOUDY";
  }
}

static Theme prv_theme(const Wx *wx) {
  if (!wx->valid) {
    return THEME_NICE;
  }
  switch (prv_kind(wx->tomorrow_type)) {
    case KIND_CLEAR:
      return THEME_NICE;
    case KIND_RAIN:
      return THEME_RAIN;
    case KIND_SNOW:
      return THEME_SNOW;
    default:
      return THEME_CLOUD;
  }
}

// The hourly series and the day's WMO code, from the default location's v4 record.
static void prv_read_record(Wx *wx) {
  memset(wx->hour_type, WeatherType_Unknown, sizeof(wx->hour_type));
  memset(wx->hour_pop, POP_UNKNOWN, sizeof(wx->hour_pop));
  wx->wmo = WMO_UNKNOWN;

  SerializedWeatherAppPrefs *prefs = watch_app_prefs_get_weather();
  if (!prefs) {
    return;
  }
  const bool any = prefs->num_locations > 0;
  WeatherDBKey key;
  if (any) {
    key = prefs->locations[0];
  }
  watch_app_prefs_destroy_weather(prefs);
  if (!any) {
    return;
  }

  const int len = weather_db_get_len((uint8_t *)&key, sizeof(key));
  if (len < (int)WEATHER_DB_V4_0_FIXED_SIZE) {
    return;
  }
  WeatherDBEntry *e = app_malloc(len);
  if (!e) {
    return;
  }
  if (weather_db_read((uint8_t *)&key, sizeof(key), (uint8_t *)e, len) != 0 ||
      e->version != WEATHER_DB_CURRENT_VERSION) {
    goto out;
  }

  const int n = WEATHER_DB_HOURLY_COUNT;
  if (e->today_hourly_count == n) {
    memcpy(wx->hour_type, e->today_hourly_weather_type, n);
    memcpy(wx->hour_temp, e->today_hourly_temp, n);
  }
  if (e->minor_version >= 2 && len >= (int)WEATHER_DB_V4_2_FIXED_SIZE) {
    wx->wmo = e->today_wmo_code;
  }
  if (e->minor_version >= 5 && len >= (int)WEATHER_DB_V4_5_FIXED_SIZE &&
      e->tomorrow_hourly_count == n) {
    memcpy(wx->hour_type + n, e->tomorrow_hourly_weather_type, n);
    memcpy(wx->hour_temp + n, e->tomorrow_hourly_temp, n);
  }
  if (e->minor_version >= 6 && len >= (int)WEATHER_DB_V4_FIXED_SIZE) {
    memcpy(wx->hour_pop, e->today_hourly_precip_probability, n);
    memcpy(wx->hour_pop + n, e->tomorrow_hourly_precip_probability, n);
  }

out:
  app_free(e);
}

static void prv_update_weather(ComicData *data) {
  Wx *wx = &data->wx;
  WeatherLocationForecast *forecast = weather_service_create_default_forecast();

  wx->valid = forecast && forecast->current_temp != WEATHER_SERVICE_LOCATION_FORECAST_UNKNOWN_TEMP;
  if (forecast) {
    wx->temp = forecast->current_temp;
    wx->type = forecast->current_weather_type;
    wx->tomorrow_low = forecast->tomorrow_low;
    wx->tomorrow_high = forecast->tomorrow_high;
    wx->tomorrow_type = forecast->tomorrow_weather_type;
    weather_service_destroy_default_forecast(forecast);
  }
  prv_read_record(wx);
}

// ---------------------------------------------------------------------------- drawing

static void prv_text(GContext *ctx, const char *text, GFont font, GRect box, GTextAlignment align,
                     GColor color) {
  graphics_context_set_text_color(ctx, color);
  graphics_draw_text(ctx, text, font, box, GTextOverflowModeTrailingEllipsis, align, nullptr);
}

// White lettering inked around by r pixels.
static void prv_outlined(GContext *ctx, const char *text, GFont font, GRect box,
                         GTextAlignment align, int r) {
  for (int dx = -r; dx <= r; dx++) {
    for (int dy = -r; dy <= r; dy++) {
      if (dx || dy) {
        prv_text(ctx, text, font,
                 GRect(box.origin.x + dx, box.origin.y + dy, box.size.w, box.size.h), align,
                 GColorBlack);
      }
    }
  }
  prv_text(ctx, text, font, box, align, GColorWhite);
}

static void prv_blit(GContext *ctx, GBitmap *bmp, GRect src, GRect dest, GCompOp op) {
  GBitmap *sub = gbitmap_create_as_sub_bitmap(bmp, src);
  if (sub) {
    graphics_context_set_compositing_mode(ctx, op);
    graphics_draw_bitmap_in_rect(ctx, sub, &dest);
    gbitmap_destroy(sub);
  }
}

// An icon from the sheet: its shape cleared, then its ink, the bottom flood rows from the
// rain-filled row. A halo sets it apart from dark panels: Set paints white under the shape.
static void prv_icon(ComicData *data, GContext *ctx, Kind kind, GPoint at, int flood, bool halo) {
  static const GPoint around[] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
  const int x = kind * ICON;
  const int dry = ICON - flood;

  for (size_t i = 0; halo && i < PBL_ARRAY_SIZE(around); i++) {
    prv_blit(ctx, data->icons, GRect(x, 0, ICON, ICON),
             GRect(at.x + around[i].x, at.y + around[i].y, ICON, ICON), GCompOpSet);
  }
  prv_blit(ctx, data->icons, GRect(x, 0, ICON, ICON), GRect(at.x, at.y, ICON, ICON), GCompOpAnd);
  if (dry > 0) {
    prv_blit(ctx, data->icons, GRect(x, ICON, ICON, dry), GRect(at.x, at.y, ICON, dry), GCompOpOr);
  }
  if (flood > 0) {
    prv_blit(ctx, data->icons, GRect(x, 2 * ICON + dry, ICON, flood),
             GRect(at.x, at.y + dry, ICON, flood), GCompOpOr);
  }
  graphics_context_set_compositing_mode(ctx, GCompOpAssign);
}

static GBitmap *prv_part(GBitmap **bmp, uint32_t *loaded, uint32_t res) {
  if (*loaded != res) {
    gbitmap_destroy(*bmp);
    *bmp = gbitmap_create_with_resource(res);
    *loaded = res;
  }
  return *bmp;
}

static void prv_draw_page(ComicData *data, GContext *ctx) {
  graphics_context_set_compositing_mode(ctx, GCompOpAssign);
  if (data->base) {
    graphics_draw_bitmap_in_rect(ctx, data->base, &GRect(0, 0, W, H));
  }
  GBitmap *scene = prv_part(&data->scene, &data->scene_res, SCENES[prv_current_kind(&data->wx)]);
  if (scene) {
    graphics_draw_bitmap_in_rect(ctx, scene, &SCENE_BOX);
  }
  GBitmap *tomorrow = prv_part(&data->tomorrow, &data->tomorrow_res, THEMES[prv_theme(&data->wx)]);
  if (tomorrow) {
    graphics_draw_bitmap_in_rect(ctx, tomorrow, &TOMORROW_BOX);
  }
}

static void prv_draw_chips(ComicData *data, GContext *ctx) {
  char buf[12];

  if (data->steps >= 100000) {
    pbl_snprintf(buf, sizeof(buf), "%dK", data->steps / 1000);
  } else {
    pbl_snprintf(buf, sizeof(buf), "%d", data->steps);
  }
  prv_text(ctx, buf, data->font_small, GRect(23, Y(2) - 2, 40, 16), GTextAlignmentLeft,
           GColorBlack);

  if (data->hr > 0) {
    pbl_snprintf(buf, sizeof(buf), "%d", data->hr);
  } else {
    pbl_snprintf(buf, sizeof(buf), "--");
  }
  prv_text(ctx, buf, data->font_small, GRect(88, Y(1) - 2, 26, 16), GTextAlignmentLeft,
           GColorBlack);

  // The level, inside the battery drawn on the page.
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, &GRect(128, Y(10), (14 * data->bat) / 100, Y(15) - Y(10)));
  pbl_snprintf(buf, sizeof(buf), "%d%%", data->bat);
  prv_text(ctx, buf, data->font_small, GRect(150, Y(3) - 2, 48, 16), GTextAlignmentLeft,
           GColorBlack);
}

static void prv_draw_calendar(ComicData *data, GContext *ctx) {
  char day[4];

  pbl_snprintf(day, sizeof(day), "%d", data->tm.tm_mday);
  prv_outlined(ctx, MONTHS[data->tm.tm_mon], data->font_small, GRect(9, Y(27), 62, 16),
               GTextAlignmentCenter, 1);
  prv_text(ctx, day, data->font_big, GRect(9, Y(40) - 3, 62, 30), GTextAlignmentCenter,
           GColorBlack);
  prv_text(ctx, DAYS[data->tm.tm_wday], data->font_small, GRect(9, Y(64), 62, 16),
           GTextAlignmentCenter, GColorBlack);
}

static void prv_draw_scene(ComicData *data, GContext *ctx) {
  const Wx *wx = &data->wx;
  char buf[12];

  if (wx->valid) {
    pbl_snprintf(buf, sizeof(buf), "%d\xc2\xb0", wx->temp);
  } else {
    pbl_snprintf(buf, sizeof(buf), "--\xc2\xb0");
  }
  prv_outlined(ctx, buf, data->font_big, GRect(100, Y(18), 92, 30), GTextAlignmentRight, 2);

  // The condition, on a black caption at the foot of the scene.
  const char *label = prv_label(wx);
  const GSize size = app_graphics_text_layout_get_content_size(
      label, data->font_small, GRect(0, 0, 110, 20), GTextOverflowModeTrailingEllipsis,
      GTextAlignmentLeft);
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, &GRect(89, Y(74), size.w + 9, 12));
  prv_text(ctx, label, data->font_small, GRect(93, Y(73) - 1, size.w + 2, 15), GTextAlignmentLeft,
           GColorWhite);
}

static void prv_draw_time(ComicData *data, GContext *ctx) {
  char buf[8];
  const GRect box = GRect(0, Y(102), W, 52);

  if (clock_is_24h_style()) {
    pbl_snprintf(buf, sizeof(buf), "%02d:%02d", data->tm.tm_hour, data->tm.tm_min);
  } else {
    const int hour = (data->tm.tm_hour % 12) ? (data->tm.tm_hour % 12) : 12;
    pbl_snprintf(buf, sizeof(buf), "%d:%02d", hour, data->tm.tm_min);
  }
  prv_text(ctx, buf, data->font_time, GRect(box.origin.x + 3, box.origin.y + 3, W, 52),
           GTextAlignmentCenter, GColorBlack);
  prv_outlined(ctx, buf, data->font_time, box, GTextAlignmentCenter, 2);

  if (!data->connected) {
    // The phone is away.
    const GPoint at = GPoint(189, Y(112));
    graphics_context_set_fill_color(ctx, GColorWhite);
    graphics_fill_circle(ctx, at, 7);
    graphics_context_set_stroke_color(ctx, GColorBlack);
    graphics_context_set_stroke_width(ctx, 2);
    graphics_draw_circle(ctx, at, 7);
    graphics_context_set_stroke_width(ctx, 1);
    prv_text(ctx, "!", data->font_small, GRect(at.x - 5, at.y - 8, 11, 16), GTextAlignmentCenter,
             GColorBlack);
  }
}

// The next hours, their rain chance filling their icons from the bottom.
static void prv_draw_today(ComicData *data, GContext *ctx) {
  static const int cx[CELLS] = {16, 47, 77, 108};
  const Wx *wx = &data->wx;
  char buf[8];

  for (int i = 0; i < CELLS; i++) {
    const int h = data->tm.tm_hour + i;
    if (h >= HOURS || wx->hour_type[h] == WeatherType_Unknown) {
      continue;
    }
    const int hour = h % 24;
    if (clock_is_24h_style()) {
      pbl_snprintf(buf, sizeof(buf), "%02d", hour);
    } else {
      pbl_snprintf(buf, sizeof(buf), "%d", (hour % 12) ? (hour % 12) : 12);
    }
    prv_text(ctx, buf, data->font_small, GRect(cx[i] - 15, Y(176) + 1, 30, 16),
             GTextAlignmentCenter, GColorBlack);

    const int pop = (wx->hour_pop[h] == POP_UNKNOWN) ? 0 : PBL_MIN(wx->hour_pop[h], 100);
    prv_icon(data, ctx, prv_kind(wx->hour_type[h]), GPoint(cx[i] - ICON / 2, Y(192)),
             (ICON * pop) / 100, false);

    pbl_snprintf(buf, sizeof(buf), "%d", wx->hour_temp[h]);
    prv_text(ctx, buf, data->font_med, GRect(cx[i] - 15, Y(209), 30, 18), GTextAlignmentCenter,
             GColorBlack);
  }
}

static void prv_draw_tomorrow(ComicData *data, GContext *ctx) {
  const Wx *wx = &data->wx;
  char buf[12];

  if (!wx->valid || wx->tomorrow_low == WEATHER_SERVICE_LOCATION_FORECAST_UNKNOWN_TEMP ||
      wx->tomorrow_high == WEATHER_SERVICE_LOCATION_FORECAST_UNKNOWN_TEMP) {
    return;
  }
  prv_icon(data, ctx, prv_kind(wx->tomorrow_type), GPoint(165 - ICON / 2, Y(180)), 0, true);
  pbl_snprintf(buf, sizeof(buf), "%d/%d", wx->tomorrow_low, wx->tomorrow_high);
  prv_outlined(ctx, buf, data->font_med, GRect(128, Y(204), 72, 20), GTextAlignmentCenter, 1);
}

static void prv_update_proc(Layer *layer, GContext *ctx) {
  ComicData *data = app_state_get_user_data();

  prv_draw_page(data, ctx);
  prv_draw_chips(data, ctx);
  prv_draw_calendar(data, ctx);
  prv_draw_scene(data, ctx);
  prv_draw_time(data, ctx);
  prv_draw_today(data, ctx);
  prv_draw_tomorrow(data, ctx);
}

// ---------------------------------------------------------------------------- events

static void prv_update_health(ComicData *data) {
  data->steps = (int)health_service_sum_today(HealthMetricStepCount);
  data->hr = (int)health_service_peek_current_value(HealthMetricHeartRateBPM);
}

static void prv_weather_handler(PebbleEvent *event, void *context) {
  ComicData *data = context;

  prv_update_weather(data);
  layer_mark_dirty(&data->canvas);
}

static void prv_tick_handler(struct pbl_tm *tick_time, TimeUnits units_changed) {
  ComicData *data = app_state_get_user_data();

  data->tm = *tick_time;
  layer_mark_dirty(&data->canvas);
}

static void prv_battery_handler(BatteryChargeState state) {
  ComicData *data = app_state_get_user_data();

  data->bat = state.charge_percent;
  layer_mark_dirty(&data->canvas);
}

static void prv_health_handler(HealthEventType event, void *context) {
  ComicData *data = context;

  prv_update_health(data);
  layer_mark_dirty(&data->canvas);
}

static void prv_connection_handler(bool connected) {
  ComicData *data = app_state_get_user_data();

  data->connected = connected;
  layer_mark_dirty(&data->canvas);
}

static void prv_window_load(Window *window) {
  ComicData *data = window_get_user_data(window);

  layer_init(&data->canvas, &GRect(0, 0, W, H));
  layer_set_update_proc(&data->canvas, prv_update_proc);
  layer_add_child(window_get_root_layer(window), &data->canvas);

  data->font_time = fonts_load_custom_font_system(SYSTEM_APP, RESOURCE_ID_COMIC_WEATHER_LILITA_44);
  data->font_big = fonts_load_custom_font_system(SYSTEM_APP, RESOURCE_ID_COMIC_WEATHER_LILITA_26);
  data->font_med = fonts_load_custom_font_system(SYSTEM_APP, RESOURCE_ID_COMIC_WEATHER_LILITA_16);
  data->font_small = fonts_load_custom_font_system(SYSTEM_APP, RESOURCE_ID_COMIC_WEATHER_LILITA_14);
  data->base = gbitmap_create_with_resource(RESOURCE_ID_COMIC_WEATHER_BASE);
  data->icons = gbitmap_create_with_resource(RESOURCE_ID_COMIC_WEATHER_ICONS);
}

static void prv_window_unload(Window *window) {
  ComicData *data = window_get_user_data(window);

  gbitmap_destroy(data->base);
  gbitmap_destroy(data->icons);
  gbitmap_destroy(data->scene);
  gbitmap_destroy(data->tomorrow);
  fonts_unload_custom_font(data->font_time);
  fonts_unload_custom_font(data->font_big);
  fonts_unload_custom_font(data->font_med);
  fonts_unload_custom_font(data->font_small);
  layer_deinit(&data->canvas);
}

static void prv_main(void) {
  ComicData *data = app_zalloc_check(sizeof(*data));
  app_state_set_user_data(data);

  data->scene_res = UINT32_MAX;
  data->tomorrow_res = UINT32_MAX;
  clock_get_time_tm(&data->tm);
  prv_update_weather(data);
  prv_update_health(data);
  data->bat = battery_state_service_peek().charge_percent;
  data->connected = connection_service_peek_pebble_app_connection();

  window_init(&data->window, WINDOW_NAME("Comic Weather"));
  window_set_user_data(&data->window, data);
  window_set_background_color(&data->window, GColorWhite);
  window_set_window_handlers(&data->window, &(WindowHandlers){
                                              .load = prv_window_load,
                                              .unload = prv_window_unload,
                                            });
  app_window_stack_push(&data->window, true);

  tick_timer_service_subscribe(MINUTE_UNIT, prv_tick_handler);
  battery_state_service_subscribe(prv_battery_handler);
  health_service_events_subscribe(prv_health_handler, data);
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
  health_service_events_unsubscribe();
  battery_state_service_unsubscribe();
  tick_timer_service_unsubscribe();
  window_deinit(&data->window);
  app_free(data);
}

const PebbleProcessMd *comic_weather_get_app_info(void) {
  static const PebbleProcessMdSystem s_app_md = {
    .common =
        {
          // UUID: 47d8c8ba-420c-4d9c-a43b-e0a93f3078b3, one past the original's: the watch
          // refuses the original's ARM binary, which the phone may install under its own.
          .uuid =
              {0x47, 0xd8, 0xc8, 0xba, 0x42, 0x0c, 0x4d, 0x9c, 0xa4, 0x3b, 0xe0, 0xa9, 0x3f, 0x30,
               0x78, 0xb3},
          .main_func = prv_main,
          .process_type = ProcessTypeWatchface,
        },
    .icon_resource_id = RESOURCE_ID_MENU_ICON_TICTOC_WATCH,
    .name = "Comic Weather",
  };
  return (const PebbleProcessMd *)&s_app_md;
}
