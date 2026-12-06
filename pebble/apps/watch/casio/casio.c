/* Casio AE-20W, by PanicMan: https://github.com/PanicMan/Pebble-Casio-AE-20W */

// Casio AE-20W, by PanicMan, for 1-bit 200x200 displays, with its default settings save the
// seconds: the analog hands in the left dial, the date in the small window and the time in the
// big one, with AM/PM, DST, battery and bluetooth, and a buzz when the phone drops. The seconds
// hand and digits are left out, as the face's "never" setting, so the display redraws once a
// minute. Its 144x168 layout is scaled by 25/21 and centred.

#include "casio.h"

#include <pbl/util/size.h>
#include <pbl/util/trig.h>

#include <applib/app.h>
#include <applib/app_malloc.h>
#include <applib/battery_state_service.h>
#include <applib/connection_service.h>
#include <applib/fonts/fonts.h>
#include <applib/graphics/gpath.h>
#include <applib/graphics/graphics.h>
#include <applib/graphics/gtypes.h>
#include <applib/pbl_std/pbl_std.h>
#include <applib/tick_timer_service.h>
#include <applib/ui/app_window_stack.h>
#include <applib/ui/ui.h>
#include <applib/ui/vibes.h>
#include <pebble/services/clock.h>
#include <process_state/app_state/app_state.h>
#include <resource/resource_ids.auto.h>

#define W 200
#define H 200

// The original's 144x168 coordinates, scaled as the background is.
#define X(x) (14 + ((x) * 171 + 72) / 144)
#define Y(y) (((y) * 25 + 10) / 21)

#define CLOCK_CENTER GPoint(X(44), Y(65))
#define DATE_RECT    GRect(X(86), Y(80), 63, 25)
#define TIME_RECT    GRect(X(10), Y(96), 147, 49)
#define AMPM_RECT    GRect(X(7), Y(113), 4, 6)
#define DST_RECT     GRect(X(122), Y(110), 14, 6)
#define BATTERY_RECT GRect(X(118), Y(150), 24, 12)
#define BT_RECT      GRect(X(110), Y(151), 6, 11)

#define BATTERY_LEVELS   11
#define BATTERY_CHARGING 10

static GPoint s_hour_points[] = {{0, -10}, {-4, -36}, {4, -36}};
static GPoint s_minute_points[] = {{-4, -39}, {-4, -48}, {4, -48}, {4, -39}};
static const GPathInfo s_hour_info = {PBL_ARRAY_SIZE(s_hour_points), s_hour_points};
static const GPathInfo s_minute_info = {PBL_ARRAY_SIZE(s_minute_points), s_minute_points};

static const uint32_t s_bt_segments[] = {100, 100, 100, 100, 400, 400, 100, 100, 100};

typedef struct {
  Window window;
  Layer canvas;
  GBitmap *background;
  GBitmap *sprites;
  GBitmap *battery[BATTERY_LEVELS];
  GBitmap *dst;
  GBitmap *am;
  GBitmap *pm;
  GBitmap *bt;
  GPath hour;
  GPath minute;
  GFont font_date;
  GFont font_time;
  struct pbl_tm tm;
  BatteryChargeState battery_state;
  bool connected;
} CasioData;

// ---------------------------------------------------------------------------- drawing

static void prv_hand(GContext *ctx, GPath *path, int32_t angle) {
  gpath_rotate_to(path, angle);
  gpath_draw_filled(ctx, path);
  gpath_draw_outline(ctx, path);
}

static void prv_sprite(GContext *ctx, GBitmap *sprite, GRect rect) {
  graphics_draw_bitmap_in_rect(ctx, sprite, &rect);
}

static void prv_canvas_proc(Layer *layer, GContext *ctx) {
  CasioData *data = app_state_get_user_data();
  const struct pbl_tm *tm = &data->tm;
  char buf[8];

  graphics_draw_bitmap_in_rect(ctx, data->background, &GRect(0, 0, W, H));

  graphics_context_set_stroke_color(ctx, GColorBlack);
  graphics_context_set_fill_color(ctx, GColorBlack);
  gpath_move_to(&data->hour, CLOCK_CENTER);
  gpath_move_to(&data->minute, CLOCK_CENTER);
  prv_hand(ctx, &data->hour,
           (TRIG_MAX_ANGLE * (((tm->tm_hour % 12) * 6) + (tm->tm_min / 10))) / (12 * 6));
  // The minute hand is the hour hand's shape with a tip beyond it.
  prv_hand(ctx, &data->hour, TRIG_MAX_ANGLE * tm->tm_min / 60);
  prv_hand(ctx, &data->minute, TRIG_MAX_ANGLE * tm->tm_min / 60);

  graphics_context_set_text_color(ctx, GColorBlack);
  pbl_strftime(buf, sizeof(buf), "%d.%m", tm);
  graphics_draw_text(ctx, buf, data->font_date, DATE_RECT, GTextOverflowModeTrailingEllipsis,
                     GTextAlignmentCenter, nullptr);
  pbl_strftime(buf, sizeof(buf), clock_is_24h_style() ? "%H:%M" : "%I:%M", tm);
  graphics_draw_text(ctx, buf, data->font_time, TIME_RECT, GTextOverflowModeTrailingEllipsis,
                     GTextAlignmentCenter, nullptr);

  if (!clock_is_24h_style()) {
    prv_sprite(ctx, tm->tm_hour < 12 ? data->am : data->pm, AMPM_RECT);
  }
  if (tm->tm_isdst == 1) {
    prv_sprite(ctx, data->dst, DST_RECT);
  }
  const int level = data->battery_state.is_charging
                        ? BATTERY_CHARGING
                        : 10 - PBL_MIN(data->battery_state.charge_percent, 100) / 10;
  prv_sprite(ctx, data->battery[level], BATTERY_RECT);
  if (data->connected) {
    prv_sprite(ctx, data->bt, BT_RECT);
  }
}

// ---------------------------------------------------------------------------- events

static void prv_tick_handler(struct pbl_tm *tick_time, TimeUnits units_changed) {
  CasioData *data = app_state_get_user_data();

  data->tm = *tick_time;
  layer_mark_dirty(&data->canvas);
}

static void prv_battery_handler(BatteryChargeState state) {
  CasioData *data = app_state_get_user_data();

  data->battery_state = state;
  layer_mark_dirty(&data->canvas);
}

static void prv_connection_handler(bool connected) {
  CasioData *data = app_state_get_user_data();

  data->connected = connected;
  if (!connected) {
    vibes_enqueue_custom_pattern((VibePattern){
      .durations = s_bt_segments,
      .num_segments = PBL_ARRAY_SIZE(s_bt_segments),
    });
  }
  layer_mark_dirty(&data->canvas);
}

static GBitmap *prv_sub(GBitmap *sheet, int16_t x, int16_t y, int16_t w, int16_t h) {
  return gbitmap_create_as_sub_bitmap(sheet, GRect(x, y, w, h));
}

static void prv_window_load(Window *window) {
  CasioData *data = window_get_user_data(window);

  layer_init(&data->canvas, &GRect(0, 0, W, H));
  layer_set_update_proc(&data->canvas, prv_canvas_proc);
  layer_add_child(window_get_root_layer(window), &data->canvas);

  data->background = gbitmap_create_with_resource(RESOURCE_ID_CASIO_BACKGROUND);
  data->sprites = gbitmap_create_with_resource(RESOURCE_ID_CASIO_SPRITES);
  for (int i = 0; i < BATTERY_LEVELS; i++) {
    data->battery[i] = prv_sub(data->sprites, 0, 12 * i, 24, 12);
  }
  data->dst = prv_sub(data->sprites, 0, 132, 14, 6);
  data->am = prv_sub(data->sprites, 15, 132, 4, 6);
  data->pm = prv_sub(data->sprites, 20, 132, 4, 6);
  data->bt = prv_sub(data->sprites, 0, 138, 6, 11);
  gpath_init(&data->hour, &s_hour_info);
  gpath_init(&data->minute, &s_minute_info);
  data->font_date = fonts_load_custom_font_system(SYSTEM_APP, RESOURCE_ID_CASIO_DIGITAL_24);
  data->font_time = fonts_load_custom_font_system(SYSTEM_APP, RESOURCE_ID_CASIO_DIGITAL_48);
}

static void prv_window_unload(Window *window) {
  CasioData *data = window_get_user_data(window);

  fonts_unload_custom_font(data->font_time);
  fonts_unload_custom_font(data->font_date);
  gbitmap_destroy(data->bt);
  gbitmap_destroy(data->pm);
  gbitmap_destroy(data->am);
  gbitmap_destroy(data->dst);
  for (int i = 0; i < BATTERY_LEVELS; i++) {
    gbitmap_destroy(data->battery[i]);
  }
  gbitmap_destroy(data->sprites);
  gbitmap_destroy(data->background);
  layer_deinit(&data->canvas);
}

static void prv_main(void) {
  CasioData *data = app_zalloc_check(sizeof(*data));
  app_state_set_user_data(data);

  clock_get_time_tm(&data->tm);
  data->battery_state = battery_state_service_peek();
  data->connected = connection_service_peek_pebble_app_connection();

  window_init(&data->window, WINDOW_NAME("Casio AE-20W"));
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

  app_event_loop();

  connection_service_unsubscribe();
  battery_state_service_unsubscribe();
  tick_timer_service_unsubscribe();
  window_deinit(&data->window);
  app_free(data);
}

const PebbleProcessMd *casio_get_app_info(void) {
  static const PebbleProcessMdSystem s_app_md = {
    .common =
        {
          // UUID: 36ceec93-b32e-47e3-8353-971daf398008, one past the original's: the watch
          // refuses the original's ARM binary, which the phone may install under its own.
          .uuid =
              {0x36, 0xce, 0xec, 0x93, 0xb3, 0x2e, 0x47, 0xe3, 0x83, 0x53, 0x97, 0x1d, 0xaf, 0x39,
               0x80, 0x08},
          .main_func = prv_main,
          .process_type = ProcessTypeWatchface,
        },
    .icon_resource_id = RESOURCE_ID_MENU_ICON_TICTOC_WATCH,
    .name = "Casio AE-20W",
  };
  return (const PebbleProcessMd *)&s_app_md;
}
