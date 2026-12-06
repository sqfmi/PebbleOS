/* SPDX-FileCopyrightText: 2026 peerdavid and koichirose */
/* SPDX-License-Identifier: Apache-2.0 */

// Pebble Mesh, by peerdavid and koichirose: https://github.com/peerdavid/pebble-mesh
//
// The watch face with its default settings (the dark theme; weather, temperature, steps and
// battery in its corners), on the firmware's own services rather than its phone script: the
// weather of the Weather app's default location, health and battery. Its Emery layout is kept,
// the corners 8 rows shorter for the 200-row display. Its settings, other corner readouts,
// animation and forecast screen are left out.

#include "mesh.h"

#include <string.h>

#include <pbl/util/size.h>

#include <applib/app.h>
#include <applib/app_malloc.h>
#include <applib/battery_state_service.h>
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
#include <pebble/services/weather/weather_service.h>
#include <process_state/app_state/app_state.h>
#include <resource/resource_ids.auto.h>

#define W            200
#define H            200
#define GRID         8
#define BORDER       3
#define RULE_DY      41
#define CORNER_W     93
#define CORNER_H     52
#define CORNER_X     4
#define CORNER_Y     4
#define PDC_SIZE     25
#define ICON_SIZE    44
#define WEATHER_SIZE 50
#define STEP_GOAL    10000
#define DAY_START    7
#define DAY_END      19

typedef enum {
  CORNER_WEATHER,
  CORNER_TEMPERATURE,
  CORNER_STEPS,
  CORNER_BATTERY,
  CORNER_COUNT,
} Corner;

typedef struct {
  Window window;
  Layer canvas;
  Layer corners[CORNER_COUNT];
  GFont font_time;
  GFont font_date;
  GFont font_big;
  GFont font_value;
  GFont font_place;
  GDrawCommandImage *weather_icon;
  uint32_t weather_res;
  GDrawCommandImage *step_icon;
  GDrawCommandImage *battery_icon;
  EventServiceInfo weather_event;
  struct pbl_tm tm;
  bool weather;
  int temp;
  WeatherType type;
  char place[20];
  int steps;
  int battery;
} MeshData;

// ---------------------------------------------------------------------------- icons

// Its icons are drawn black on white: black is ink, white filler. On the dark theme the ink
// is white and the filler black.
static void prv_recolor(GDrawCommandImage *image) {
  GDrawCommandList *list = gdraw_command_image_get_command_list(image);

  for (uint32_t i = 0; i < gdraw_command_list_get_num_commands(list); i++) {
    GDrawCommand *cmd = gdraw_command_list_get_command(list, i);
    const GColor stroke = gdraw_command_get_stroke_color(cmd);
    const GColor fill = gdraw_command_get_fill_color(cmd);
    if (gcolor_equal(stroke, GColorBlack) || gcolor_equal(stroke, GColorWhite)) {
      gdraw_command_set_stroke_color(cmd,
                                     gcolor_equal(stroke, GColorBlack) ? GColorWhite : GColorBlack);
    }
    if (gcolor_equal(fill, GColorBlack) || gcolor_equal(fill, GColorWhite)) {
      gdraw_command_set_fill_color(cmd,
                                   gcolor_equal(fill, GColorBlack) ? GColorWhite : GColorBlack);
    }
  }
}

static void prv_scale(GDrawCommandImage *image, int from, int to) {
  GDrawCommandList *list = gdraw_command_image_get_command_list(image);

  gdraw_command_image_set_bounds_size(image, GSize(to, to));
  for (uint32_t i = 0; i < gdraw_command_list_get_num_commands(list); i++) {
    GDrawCommand *cmd = gdraw_command_list_get_command(list, i);
    for (uint16_t j = 0; j < gdraw_command_get_num_points(cmd); j++) {
      GPoint pt = gdraw_command_get_point(cmd, j);
      gdraw_command_set_point(cmd, j, GPoint(pt.x * to / from, pt.y * to / from));
    }
  }
}

static GDrawCommandImage *prv_icon(uint32_t res, int from, int to) {
  GDrawCommandImage *image = gdraw_command_image_create_with_resource(res);

  if (image) {
    prv_scale(image, from, to);
    prv_recolor(image);
  }
  return image;
}

static void prv_draw_icon(GContext *ctx, GDrawCommandImage *image, GRect box) {
  if (!image) {
    return;
  }
  const GSize size = gdraw_command_image_get_bounds_size(image);
  gdraw_command_image_draw(
      ctx, image,
      GPoint(box.origin.x + (box.size.w - size.w) / 2, box.origin.y + (box.size.h - size.h) / 2));
}

// ---------------------------------------------------------------------------- weather

static uint32_t prv_weather_resource(const MeshData *data) {
  const bool day = data->tm.tm_hour >= DAY_START && data->tm.tm_hour < DAY_END;

  if (!data->weather) {
    return RESOURCE_ID_MESH_QUESTION;
  }
  switch (data->type) {
    case WeatherType_Sun:
      return day ? RESOURCE_ID_MESH_SUNNY : RESOURCE_ID_MESH_CLEAR_NIGHT;
    case WeatherType_PartlyCloudy:
      return day ? RESOURCE_ID_MESH_PARTLY_CLOUDY : RESOURCE_ID_MESH_PARTLY_CLOUDY_NIGHT;
    case WeatherType_CloudyDay:
    case WeatherType_Generic:
      return RESOURCE_ID_MESH_CLOUDY;
    case WeatherType_LightRain:
      return RESOURCE_ID_MESH_LIGHT_RAIN;
    case WeatherType_HeavyRain:
      return RESOURCE_ID_MESH_HEAVY_RAIN;
    case WeatherType_LightSnow:
      return RESOURCE_ID_MESH_LIGHT_SNOW;
    case WeatherType_HeavySnow:
      return RESOURCE_ID_MESH_HEAVY_SNOW;
    case WeatherType_RainAndSnow:
      return RESOURCE_ID_MESH_RAIN_SNOW;
    default:
      return RESOURCE_ID_MESH_QUESTION;
  }
}

static void prv_update_weather(MeshData *data) {
  WeatherLocationForecast *forecast = weather_service_create_default_forecast();

  data->weather =
      forecast && forecast->current_temp != WEATHER_SERVICE_LOCATION_FORECAST_UNKNOWN_TEMP;
  if (forecast) {
    data->temp = forecast->current_temp;
    data->type = forecast->current_weather_type;
    strncpy(data->place, forecast->location_name ? forecast->location_name : "",
            sizeof(data->place) - 1);
    weather_service_destroy_default_forecast(forecast);
  }
}

// ---------------------------------------------------------------------------- drawing

static void prv_text(GContext *ctx, const char *text, GFont font, GRect box) {
  graphics_context_set_text_color(ctx, GColorWhite);
  graphics_draw_text(ctx, text, font, box, GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter,
                     nullptr);
}

// A bar under an icon: the background, then the share in grey.
static void prv_bar(GContext *ctx, GRect box, int share, int whole) {
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, &box);
  box.size.w = box.size.w * PBL_MIN(share, whole) / whole;
  graphics_context_set_fill_color(ctx, GColorLightGray);
  graphics_fill_rect(ctx, &box);
}

static void prv_canvas_proc(Layer *layer, GContext *ctx) {
  MeshData *data = app_state_get_user_data();
  const int rule_w = W * 4 / 5;
  const int rule_x = (W - rule_w) / 2;
  const int time_y = H / 2 - 48;
  char buf[16];

  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, &GRect(0, 0, W, H));

  graphics_context_set_stroke_color(ctx, GColorWhite);
  graphics_context_set_stroke_width(ctx, BORDER);
  graphics_draw_rect(ctx, &GRect(1, 1, W - 2, H - 2));

  // The mesh.
  for (int y = 0; y < H; y += GRID) {
    for (int x = 0; x < W; x += GRID) {
      graphics_draw_pixel(ctx, GPoint(x, y));
    }
  }

  graphics_draw_line(ctx, GPoint(rule_x, H / 2 - RULE_DY),
                     GPoint(rule_x + rule_w, H / 2 - RULE_DY));
  graphics_draw_line(ctx, GPoint(rule_x, H / 2 + RULE_DY),
                     GPoint(rule_x + rule_w, H / 2 + RULE_DY));
  graphics_context_set_stroke_width(ctx, 1);

  pbl_strftime(buf, sizeof(buf), clock_is_24h_style() ? "%H:%M" : "%I:%M", &data->tm);
  prv_text(ctx, buf, data->font_time, GRect(0, time_y, W, 72));
  pbl_strftime(buf, sizeof(buf), " %a %d", &data->tm);
  prv_text(ctx, buf, data->font_date, GRect(0, time_y + 56, W, 28));
}

static void prv_corner_proc(Layer *layer, GContext *ctx) {
  MeshData *data = app_state_get_user_data();
  const GSize size = layer->bounds.size;
  const int icon_x = size.w / 2 - ICON_SIZE / 2;
  char buf[24];

  switch ((Corner)(layer - data->corners)) {
    case CORNER_WEATHER:
      if (data->weather_res != prv_weather_resource(data)) {
        gdraw_command_image_destroy(data->weather_icon);
        data->weather_res = prv_weather_resource(data);
        data->weather_icon = prv_icon(data->weather_res, WEATHER_SIZE, WEATHER_SIZE);
      }
      prv_draw_icon(ctx, data->weather_icon, layer->bounds);
      break;

    case CORNER_TEMPERATURE: {
      const int y = size.h / 2 - 10;
      if (data->weather) {
        pbl_snprintf(buf, sizeof(buf), "%d\xc2\xb0", data->temp);
      } else {
        pbl_snprintf(buf, sizeof(buf), "---\xc2\xb0");
      }
      prv_text(ctx, buf, data->font_big, GRect(0, y - 16, size.w, 28));
      prv_text(ctx, data->place[0] ? data->place : "---", data->font_place,
               GRect(0, y + 12, size.w, 24));
      break;
    }

    case CORNER_STEPS: {
      const int y = size.h / 4 + 1;
      prv_bar(ctx, GRect(icon_x, y - ICON_SIZE / 6, ICON_SIZE - 1, ICON_SIZE / 2), data->steps,
              STEP_GOAL);
      if (data->steps < 1000) {
        pbl_snprintf(buf, sizeof(buf), "%d", data->steps);
      } else {
        pbl_snprintf(buf, sizeof(buf), "%d.%dk", data->steps / 1000, (data->steps % 1000) / 100);
      }
      prv_text(ctx, buf, data->font_value, GRect(0, y + 10, size.w, 32));
      prv_draw_icon(ctx, data->step_icon,
                    GRect(icon_x, y - ICON_SIZE / 2 + 1, ICON_SIZE, ICON_SIZE));
      break;
    }

    case CORNER_BATTERY: {
      const int y = size.h / 2 - ICON_SIZE / 2;
      prv_bar(ctx, GRect(icon_x, y, ICON_SIZE - ICON_SIZE / 6, ICON_SIZE / 2 - 2), data->battery,
              100);
      pbl_snprintf(buf, sizeof(buf), "%d%%", data->battery);
      prv_text(ctx, buf, data->font_value, GRect(0, y + 16, size.w, 28));
      prv_draw_icon(ctx, data->battery_icon, GRect(icon_x, y - 11, ICON_SIZE, ICON_SIZE));
      break;
    }

    default:
      break;
  }
}

// ---------------------------------------------------------------------------- events

static void prv_update_steps(MeshData *data) {
  data->steps = (int)health_service_sum_today(HealthMetricStepCount);
}

static void prv_redraw(MeshData *data) {
  layer_mark_dirty(&data->canvas);
}

static void prv_weather_handler(PebbleEvent *event, void *context) {
  MeshData *data = context;

  prv_update_weather(data);
  prv_redraw(data);
}

static void prv_tick_handler(struct pbl_tm *tick_time, TimeUnits units_changed) {
  MeshData *data = app_state_get_user_data();

  data->tm = *tick_time;
  prv_update_steps(data);
  prv_redraw(data);
}

static void prv_battery_handler(BatteryChargeState state) {
  MeshData *data = app_state_get_user_data();

  data->battery = state.charge_percent;
  prv_redraw(data);
}

static void prv_health_handler(HealthEventType event, void *context) {
  MeshData *data = context;

  prv_update_steps(data);
  prv_redraw(data);
}

static void prv_window_load(Window *window) {
  MeshData *data = window_get_user_data(window);
  const int16_t right = W - CORNER_W - CORNER_X;
  const int16_t bottom = H - CORNER_H - CORNER_Y;
  const GPoint corners[CORNER_COUNT] = {
    [CORNER_WEATHER] = {CORNER_X, CORNER_Y},
    [CORNER_TEMPERATURE] = {right, CORNER_Y},
    [CORNER_STEPS] = {CORNER_X, bottom},
    [CORNER_BATTERY] = {right, bottom},
  };

  layer_init(&data->canvas, &GRect(0, 0, W, H));
  layer_set_update_proc(&data->canvas, prv_canvas_proc);
  layer_add_child(window_get_root_layer(window), &data->canvas);
  for (int i = 0; i < CORNER_COUNT; i++) {
    layer_init(&data->corners[i], &GRect(corners[i].x, corners[i].y, CORNER_W, CORNER_H));
    layer_set_update_proc(&data->corners[i], prv_corner_proc);
    layer_add_child(&data->canvas, &data->corners[i]);
  }

  data->font_time = fonts_get_system_font(FONT_KEY_LECO_60_NUMBERS_AM_PM);
  data->font_date = fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD);
  data->font_big = fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD);
  data->font_value = fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD);
  data->font_place = fonts_get_system_font(FONT_KEY_GOTHIC_18);
  data->step_icon = prv_icon(RESOURCE_ID_MESH_STEP, PDC_SIZE, ICON_SIZE);
  data->battery_icon = prv_icon(RESOURCE_ID_MESH_BATTERY, PDC_SIZE, ICON_SIZE);
}

static void prv_window_unload(Window *window) {
  MeshData *data = window_get_user_data(window);

  gdraw_command_image_destroy(data->weather_icon);
  gdraw_command_image_destroy(data->step_icon);
  gdraw_command_image_destroy(data->battery_icon);
  for (int i = 0; i < CORNER_COUNT; i++) {
    layer_deinit(&data->corners[i]);
  }
  layer_deinit(&data->canvas);
}

static void prv_main(void) {
  MeshData *data = app_zalloc_check(sizeof(*data));
  app_state_set_user_data(data);

  data->weather_res = UINT32_MAX;
  clock_get_time_tm(&data->tm);
  prv_update_weather(data);
  prv_update_steps(data);
  data->battery = battery_state_service_peek().charge_percent;

  window_init(&data->window, WINDOW_NAME("Mesh"));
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

const PebbleProcessMd *mesh_get_app_info(void) {
  static const PebbleProcessMdSystem s_app_md = {
    .common =
        {
          // UUID: 556723f4-387d-48f8-9318-419a041222d6, one past the original's: the watch
          // refuses the original's ARM binary, which the phone may install under its own.
          .uuid =
              {0x55, 0x67, 0x23, 0xf4, 0x38, 0x7d, 0x48, 0xf8, 0x93, 0x18, 0x41, 0x9a, 0x04, 0x12,
               0x22, 0xd6},
          .main_func = prv_main,
          .process_type = ProcessTypeWatchface,
        },
    .icon_resource_id = RESOURCE_ID_MENU_ICON_TICTOC_WATCH,
    .name = "Mesh",
  };
  return (const PebbleProcessMd *)&s_app_md;
}
