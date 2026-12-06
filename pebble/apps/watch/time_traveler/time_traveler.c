/* SPDX-FileCopyrightText: 2026 Dan Tilden */
/* SPDX-License-Identifier: MIT */

// Time Traveler, by Dan Tilden (freakified), for 1-bit 200x200 displays: a world clock that pages
// through its default cities over a world map lit by the sun. The map's greys are dithered. The
// phone script's work is done here: each city's UTC offset, DST included, comes from the
// timezone database, and the watch's own place is estimated from its timezone, as the app does
// without the phone's location. Its settings, custom cities and animations are left out.

#include "time_traveler.h"

#include <string.h>

#include <pbl/kernel/time.h>
#include <pbl/util/math.h>
#include <pbl/util/size.h>
#include <pbl/util/time.h>
#include <pbl/util/trig.h>
#include <pbl/util/units.h>

#include <applib/app.h>
#include <applib/app_malloc.h>
#include <applib/fonts/fonts.h>
#include <applib/graphics/gdraw_command_image.h>
#include <applib/graphics/gdraw_command_list.h>
#include <applib/graphics/graphics.h>
#include <applib/graphics/gtypes.h>
#include <applib/pbl_std/pbl_std.h>
#include <applib/tick_timer_service.h>
#include <applib/ui/animation.h>
#include <applib/ui/animation_timing.h>
#include <applib/ui/app_window_stack.h>
#include <applib/ui/ui.h>
#include <pebble/services/clock.h>
#include <process_state/app_state/app_state.h>
#include <resource/resource_ids.auto.h>

#define W 200
#define H 200

// The Emery layout, its text moved up 28 rows with even gaps.
#define MARGIN         8
#define TEXT_X         (MARGIN - 1)
#define TEXT_W         (W - 2 * MARGIN + 2)
#define STATUS_H       16
#define MAP_CROP       3
#define MAP_RECT       GRect(0, STATUS_H + MAP_CROP, W, 84)
#define MAP_IMAGE_RECT GRect(0, -MAP_CROP, W, 100)
#define MAP_ROWS       90
#define CITY_Y         101
#define CITY_H         30
#define RULER_Y        133
#define TIME_Y         128
#define TIME_H         46
#define MERIDIEM_Y     (TIME_Y + 16)
#define MERIDIEM_W     40
#define INFO_Y         172
#define INFO_H         19
#define DOT_RADIUS     3
#define ARROW_W        12
#define ARROW_H        14
#define ARROW_SPACING  2
#define ARROW_ADJUST   2
#define RULER_LINE     11

// The app's city change: the dot glides, the times count, the city scrolls out and back in, and
// the background wipes, each with its own length and curve within one animation.
#define ANIM_MS         520
#define ANIM_DOT_MS     300
#define ANIM_SCROLL_MS  260
#define ANIM_BG_MS      200
#define ANIM_SCROLL_OUT 20
#define ANIM_SCROLL_IN  8

#define FULL_NIGHT 255
#define MAX_CITIES 21
#define NO_CITY    (-1)

#define CLAMP(v, lo, hi) PBL_MIN(PBL_MAX((v), (lo)), (hi))

// The app's city table, coordinates in hundredths of a degree. Pinned cities make its default
// list; the rest place the watch when its timezone is theirs.
typedef struct {
  const char *name;
  const char *tz;
  int16_t lat;
  int16_t lon;
  int16_t std;
  bool pinned;
} CityInfo;

static const CityInfo s_city_info[] = {
  {"PAGO PAGO", "Pacific/Pago_Pago", -1427, -17070, -660, false},
  {"HONOLULU", "Pacific/Honolulu", 2131, -15786, -600, true},
  {"ANCHORAGE", "America/Anchorage", 6122, -14990, -540, true},
  {"VANCOUVER", "America/Vancouver", 4928, -12312, -480, false},
  {"SAN FRANCISCO", "America/Los_Angeles", 3777, -12242, -480, true},
  {"EDMONTON", "America/Edmonton", 5354, -11349, -420, false},
  {"DENVER", "America/Denver", 3974, -10499, -420, true},
  {"MEXICO CITY", "America/Mexico_City", 1943, -9913, -360, false},
  {"CHICAGO", "America/Chicago", 4188, -8763, -360, true},
  {"NEW YORK", "America/New_York", 4071, -7401, -300, true},
  {"SANTIAGO", "America/Santiago", -3345, -7067, -240, false},
  {"HALIFAX", "America/Halifax", 4465, -6357, -240, false},
  {"ST. JOHNS", "America/St_Johns", 4756, -5271, -210, true},
  {"RIO DE JANEIRO", "America/Sao_Paulo", -2291, -4317, -180, true},
  {"F. DE NORONHA", "America/Noronha", -386, -3242, -120, false},
  {"PRAIA", "Atlantic/Cape_Verde", 1492, -2351, -60, false},
  {"LISBON", "Europe/Lisbon", 3872, -914, 0, false},
  {"LONDON", "Europe/London", 5151, -13, 0, true},
  {"MADRID", "Europe/Madrid", 4042, -370, 60, false},
  {"PARIS", "Europe/Paris", 4886, 235, 60, false},
  {"ROME", "Europe/Rome", 4190, 1250, 60, false},
  {"BERLIN", "Europe/Berlin", 5252, 1341, 60, true},
  {"STOCKHOLM", "Europe/Stockholm", 5933, 1807, 60, false},
  {"ATHENS", "Europe/Athens", 3798, 2373, 120, false},
  {"CAIRO", "Africa/Cairo", 3004, 3124, 120, true},
  {"JERUSALEM", "Asia/Jerusalem", 3177, 3523, 120, false},
  {"MOSCOW", "Europe/Moscow", 5576, 3762, 180, true},
  {"JEDDAH", "Asia/Riyadh", 2149, 3919, 180, false},
  {"TEHRAN", "Asia/Tehran", 3569, 5139, 210, false},
  {"DUBAI", "Asia/Dubai", 2520, 5527, 240, true},
  {"KABUL", "Asia/Kabul", 3453, 6917, 270, false},
  {"KARACHI", "Asia/Karachi", 2486, 6701, 300, false},
  {"DELHI", "Asia/Kolkata", 2861, 7721, 330, true},
  {"KATHMANDU", "Asia/Kathmandu", 2772, 8532, 345, true},
  {"DHAKA", "Asia/Dhaka", 2381, 9041, 360, false},
  {"YANGON", "Asia/Yangon", 1687, 9620, 390, false},
  {"BANGKOK", "Asia/Bangkok", 1376, 10050, 420, true},
  {"SINGAPORE", "Asia/Singapore", 135, 10382, 480, false},
  {"HONG KONG", "Asia/Hong_Kong", 2232, 11417, 480, false},
  {"BEIJING", "Asia/Shanghai", 3990, 11640, 480, true},
  {"TAIPEI", "Asia/Taipei", 2503, 12157, 480, false},
  {"SEOUL", "Asia/Seoul", 3757, 12698, 540, false},
  {"TOKYO", "Asia/Tokyo", 3568, 13969, 540, true},
  {"ADELAIDE", "Australia/Adelaide", -3493, 13860, 570, false},
  {"GUAM", "Pacific/Guam", 1344, 14479, 600, false},
  {"SYDNEY", "Australia/Sydney", -3387, 15121, 600, true},
  {"NOUMEA", "Pacific/Noumea", -2228, 16646, 660, false},
  {"WELLINGTON", "Pacific/Auckland", -4129, 17478, 720, true},
};

typedef struct {
  const char *name;
  const CityInfo *info; // NULL for the watch's own place
  int16_t lat;
  int16_t lon;
  int16_t offset; // minutes east of UTC
} City;

typedef struct {
  int16_t hour;
  int16_t minute;
  int16_t offset;
} Numbers;

typedef struct {
  Animation *animation;
  uint32_t ms;
  int from;
  int direction; // 1 to the next city, -1 to the previous
  GPoint dot_from;
  Numbers numbers_from;
  bool night_from;
} Transition;

typedef struct {
  Window window;
  Layer map_layer;
  Layer city_layer;
  Layer ruler_layer;
  Layer time_layer;
  Layer info_layer;
  GBitmap *map_day;
  GBitmap *map_night;
  GFont font_status;
  GFont font_city;
  GFont font_time;
  GFont font_meridiem;
  GFont font_info;
  City cities[MAX_CITIES];
  int num_cities;
  int user;
  int current;
  uint8_t day_start[MAP_ROWS];
  uint8_t day_end[MAP_ROWS];
  Transition transition;
} TimeTravelerData;

// ---------------------------------------------------------------------------- the sun

// acos over [-TRIG_MAX_RATIO, TRIG_MAX_RATIO] to [0, TRIG_MAX_ANGLE / 2], from the app.
static const uint16_t s_acos[256] = {
  32768, 31461, 30918, 30501, 30148, 29837, 29555, 29296, 29053, 28826, 28609, 28404, 28206, 28017,
  27834, 27658, 27486, 27320, 27158, 27001, 26847, 26696, 26549, 26405, 26263, 26125, 25988, 25854,
  25722, 25592, 25465, 25338, 25214, 25092, 24970, 24851, 24733, 24616, 24500, 24386, 24273, 24161,
  24050, 23941, 23832, 23724, 23617, 23511, 23406, 23302, 23199, 23096, 22994, 22893, 22792, 22693,
  22594, 22495, 22397, 22300, 22203, 22107, 22011, 21916, 21822, 21728, 21634, 21541, 21448, 21356,
  21264, 21173, 21081, 20991, 20900, 20811, 20721, 20632, 20543, 20454, 20366, 20278, 20190, 20103,
  20016, 19929, 19842, 19756, 19669, 19584, 19498, 19412, 19327, 19242, 19157, 19072, 18988, 18904,
  18819, 18735, 18652, 18568, 18484, 18401, 18318, 18234, 18151, 18068, 17986, 17903, 17820, 17738,
  17655, 17573, 17490, 17408, 17326, 17244, 17162, 17080, 16998, 16916, 16834, 16752, 16670, 16589,
  16507, 16425, 16343, 16261, 16179, 16098, 16016, 15934, 15852, 15770, 15688, 15606, 15524, 15442,
  15360, 15278, 15195, 15113, 15030, 14948, 14865, 14782, 14700, 14617, 14534, 14450, 14367, 14284,
  14200, 14116, 14033, 13949, 13864, 13780, 13696, 13611, 13526, 13441, 13356, 13270, 13184, 13099,
  13012, 12926, 12839, 12752, 12665, 12578, 12490, 12402, 12314, 12225, 12136, 12047, 11957, 11868,
  11777, 11687, 11595, 11504, 11412, 11320, 11227, 11134, 11040, 10946, 10852, 10757, 10661, 10565,
  10468, 10371, 10273, 10174, 10075, 9976,  9875,  9774,  9672,  9569,  9466,  9362,  9257,  9151,
  9044,  8936,  8827,  8718,  8607,  8495,  8382,  8268,  8152,  8035,  7917,  7798,  7676,  7554,
  7430,  7303,  7176,  7046,  6914,  6780,  6643,  6505,  6363,  6219,  6072,  5921,  5767,  5610,
  5448,  5282,  5110,  4934,  4751,  4562,  4364,  4159,  3942,  3715,  3472,  3213,  2931,  2620,
  2267,  1850,  1307,  0,
};

static int32_t prv_acos(int32_t x) {
  if (x <= -TRIG_MAX_RATIO) {
    return s_acos[0];
  }
  if (x >= TRIG_MAX_RATIO) {
    return s_acos[255];
  }
  return s_acos[(x + TRIG_MAX_RATIO) * 255 / (TRIG_MAX_RATIO * 2)];
}

// tan(lat) * tan(decl) * TRIG_MAX_RATIO
static int32_t prv_tan_product(int32_t lat, int32_t decl) {
  const int32_t sin_lat = sin_lookup(lat);
  const int32_t cos_lat = cos_lookup(lat);
  const int32_t sin_decl = sin_lookup(decl);
  const int32_t cos_decl = cos_lookup(decl);

  if (cos_lat == 0 || cos_decl == 0) {
    return ((sin_lat > 0) == (sin_decl > 0)) ? TRIG_MAX_RATIO * 10 : -TRIG_MAX_RATIO * 10;
  }
  const int64_t result =
      ((int64_t)sin_lat * sin_decl * TRIG_MAX_RATIO) / ((int64_t)cos_lat * cos_decl);
  return (int32_t)CLAMP(result, -TRIG_MAX_RATIO * 100, TRIG_MAX_RATIO * 100);
}

static uint8_t prv_longitude_px(int32_t lon) {
  lon = ((lon % TRIG_MAX_ANGLE) + TRIG_MAX_ANGLE) % TRIG_MAX_ANGLE;
  return (uint8_t)PBL_MIN((lon * (W - 1)) / TRIG_MAX_ANGLE, 254);
}

// The columns each map row is lit between, or FULL_NIGHT, from the sun's place now.
static void prv_update_daylight(TimeTravelerData *data, time_t now) {
  struct pbl_tm t;
  pbl_gmtime_r(&now, &t);

  const int32_t seconds = t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec;
  int32_t gamma = (t.tm_yday * TRIG_MAX_ANGLE) / 365;
  gamma += ((seconds - 43200) * TRIG_MAX_ANGLE) / (365 * 86400);

  const int32_t decl =
      72 - (4171 * cos_lookup(gamma)) / TRIG_MAX_RATIO +
      (733 * sin_lookup(gamma)) / TRIG_MAX_RATIO - (70 * cos_lookup(2 * gamma)) / TRIG_MAX_RATIO +
      (9 * sin_lookup(2 * gamma)) / TRIG_MAX_RATIO - (28 * cos_lookup(3 * gamma)) / TRIG_MAX_RATIO +
      (15 * sin_lookup(3 * gamma)) / TRIG_MAX_RATIO;
  const int32_t eq_base = 75 + (1868 * cos_lookup(gamma)) / TRIG_MAX_RATIO -
                          (32077 * sin_lookup(gamma)) / TRIG_MAX_RATIO -
                          (14615 * cos_lookup(2 * gamma)) / TRIG_MAX_RATIO -
                          (40849 * sin_lookup(2 * gamma)) / TRIG_MAX_RATIO;
  const int32_t minutes = seconds / 60 + (229 * eq_base) / 1000000;
  int32_t subsolar = -(minutes * TRIG_MAX_ANGLE) / 1440;
  subsolar = ((subsolar % TRIG_MAX_ANGLE) + TRIG_MAX_ANGLE) % TRIG_MAX_ANGLE;

  for (int row = 0; row < MAP_ROWS; row++) {
    const int32_t lat =
        (TRIG_MAX_ANGLE / 4) - ((row * 2 + 1) * (TRIG_MAX_ANGLE / 2)) / (2 * MAP_ROWS);
    const int32_t tan_product = prv_tan_product(lat, decl);
    const int32_t hour_angle = prv_acos(-tan_product);

    if (tan_product <= -TRIG_MAX_RATIO) {
      data->day_start[row] = FULL_NIGHT;
      data->day_end[row] = FULL_NIGHT;
    } else if (tan_product >= TRIG_MAX_RATIO || hour_angle >= TRIG_MAX_ANGLE / 2) {
      data->day_start[row] = 0;
      data->day_end[row] = W - 1;
    } else {
      data->day_start[row] = prv_longitude_px(subsolar - hour_angle);
      data->day_end[row] = prv_longitude_px(subsolar + hour_angle);
    }
  }
}

// ---------------------------------------------------------------------------- cities

static GPoint prv_map_point(const City *city) {
  const int x = ((city->lon + 18000) * W) / 36000;
  const int row = ((9000 - city->lat) * MAP_ROWS) / 18000;
  return GPoint(CLAMP(x, 0, W - 1), CLAMP(row, 0, MAP_ROWS - 1) - MAP_CROP);
}

static bool prv_is_night(const TimeTravelerData *data, const City *city) {
  const GPoint p = prv_map_point(city);
  const uint8_t start = data->day_start[p.y + MAP_CROP];
  const uint8_t end = data->day_end[p.y + MAP_CROP];

  if (start == FULL_NIGHT) {
    return true;
  }
  if (start <= end) {
    return p.x < start || p.x > end;
  }
  return p.x > end && p.x < start;
}

static void prv_update_offsets(TimeTravelerData *data, time_t now) {
  for (int i = 0; i < data->num_cities; i++) {
    City *city = &data->cities[i];
    int32_t offset;
    if (!city->info) {
      continue;
    }
    city->offset = clock_get_region_utc_offset(city->info->tz, now, &offset)
                       ? (int16_t)(offset / PBL_SEC_PER_MIN)
                       : city->info->std;
  }
}

// The pinned cities west to east, with the watch's own place among them by its longitude.
static void prv_build_cities(TimeTravelerData *data) {
  char region[TIMEZONE_NAME_LENGTH] = {};
  struct pbl_tm now;
  City user = {.name = "EST. LOCATION", .lat = 4000};

  clock_get_time_tm(&now);
  clock_get_timezone_region(region, sizeof(region));
  user.lon = (int16_t)CLAMP(now.tm_gmtoff * 15 * 100 / PBL_SEC_PER_HOUR, -18000, 18000);
  for (size_t i = 0; i < PBL_ARRAY_SIZE(s_city_info); i++) {
    if (strcmp(region, s_city_info[i].tz) == 0) {
      user.lat = s_city_info[i].lat;
      user.lon = s_city_info[i].lon;
      break;
    }
  }

  data->num_cities = 0;
  data->user = NO_CITY;
  for (size_t i = 0; i < PBL_ARRAY_SIZE(s_city_info); i++) {
    const CityInfo *info = &s_city_info[i];
    if (!info->pinned) {
      continue;
    }
    if (data->user == NO_CITY && user.lon < info->lon) {
      data->user = data->num_cities;
      data->cities[data->num_cities++] = user;
    }
    data->cities[data->num_cities++] = (City){
      .name = info->name,
      .info = info,
      .lat = info->lat,
      .lon = info->lon,
      .offset = info->std,
    };
  }
  if (data->user == NO_CITY) {
    data->user = data->num_cities;
    data->cities[data->num_cities++] = user;
  }
}

// ---------------------------------------------------------------------------- text

static int prv_floor_div(int a, int b) {
  return (a >= 0) ? a / b : -((-a + b - 1) / b);
}

// The city's time and its offset from the watch's: the watch's wall clock moved by the offsets'
// difference.
static Numbers prv_numbers(const TimeTravelerData *data, int index, const struct pbl_tm *local) {
  const City *city = &data->cities[index];
  const int relative =
      (index == data->user) ? 0 : city->offset - local->tm_gmtoff / PBL_SEC_PER_MIN;
  const int minutes =
      (((local->tm_hour * 60 + local->tm_min + relative) % PBL_MIN_PER_DAY) + PBL_MIN_PER_DAY) %
      PBL_MIN_PER_DAY;
  return (Numbers){.hour = minutes / 60, .minute = minutes % 60, .offset = relative};
}

static void prv_relative_info(const TimeTravelerData *data, int index, int relative,
                              const struct pbl_tm *local, char *buf, size_t size) {
  static const char *s_days[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
  static const char *s_months[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                   "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};

  if (index == data->user) {
    pbl_snprintf(buf, size, "%s, %s %02d", s_days[local->tm_wday], s_months[local->tm_mon],
                 local->tm_mday);
    return;
  }

  const time_t now = pbl_realtime();
  const int city_offset = data->cities[index].offset;
  const int local_offset = local->tm_gmtoff / PBL_SEC_PER_MIN;
  const int day = prv_floor_div(now / PBL_SEC_PER_MIN + city_offset, PBL_MIN_PER_DAY) -
                  prv_floor_div(now / PBL_SEC_PER_MIN + local_offset, PBL_MIN_PER_DAY);
  const char *label = (day < 0) ? "YESTERDAY" : (day > 0) ? "TOMORROW" : "TODAY";
  const int minutes = PBL_ABS(relative);
  const char sign = (relative >= 0) ? '+' : '-';

  if (minutes % 60) {
    pbl_snprintf(buf, size, "%s, %c%d:%02d HRS", label, sign, minutes / 60, minutes % 60);
  } else {
    pbl_snprintf(buf, size, "%s, %c%d HRS", label, sign, minutes / 60);
  }
}

static void prv_gps_arrow(GContext *ctx, GColor color, GPoint at) {
  GDrawCommandImage *image =
      gdraw_command_image_create_with_resource(RESOURCE_ID_TIME_TRAVELER_GPS_ARROW);
  if (!image) {
    return;
  }
  GDrawCommandList *list = gdraw_command_image_get_command_list(image);
  for (uint32_t i = 0; i < gdraw_command_list_get_num_commands(list); i++) {
    GDrawCommand *command = gdraw_command_list_get_command(list, i);
    gdraw_command_set_stroke_color(command, color);
    gdraw_command_set_fill_color(command, color);
  }
  gdraw_command_image_draw(ctx, image, at);
  gdraw_command_image_destroy(image);
}

// ---------------------------------------------------------------------------- transition

static bool prv_animating(const TimeTravelerData *data) {
  return data->transition.animation != nullptr;
}

// A part's progress, ANIMATION_NORMALIZED_MAX once its own length is over.
static AnimationProgress prv_part(const TimeTravelerData *data, uint32_t length_ms,
                                  AnimationCurve curve) {
  if (!prv_animating(data) || data->transition.ms >= length_ms) {
    return ANIMATION_NORMALIZED_MAX;
  }
  return animation_timing_curve(
      (AnimationProgress)((data->transition.ms * ANIMATION_NORMALIZED_MAX) / length_ms), curve);
}

static int prv_lerp(int from, int to, AnimationProgress progress) {
  return from + ((to - from) * (int32_t)progress) / ANIMATION_NORMALIZED_MAX;
}

static bool prv_night(const TimeTravelerData *data) {
  return prv_is_night(data, &data->cities[data->current]);
}

static GPoint prv_dot(const TimeTravelerData *data) {
  const GPoint to = prv_map_point(&data->cities[data->current]);
  const AnimationProgress p = prv_part(data, ANIM_DOT_MS, AnimationCurveEaseInOut);
  return GPoint(prv_lerp(data->transition.dot_from.x, to.x, p),
                prv_lerp(data->transition.dot_from.y, to.y, p));
}

static Numbers prv_shown_numbers(const TimeTravelerData *data, const struct pbl_tm *local) {
  const Numbers to = prv_numbers(data, data->current, local);
  const Numbers from = data->transition.numbers_from;
  const AnimationProgress p = prv_part(data, ANIM_MS, AnimationCurveEaseInOut);
  return (Numbers){
    .hour = prv_lerp(from.hour, to.hour, p),
    .minute = prv_lerp(from.minute, to.minute, p),
    .offset = prv_lerp(from.offset, to.offset, p),
  };
}

static bool prv_scrolling_out(const TimeTravelerData *data) {
  return prv_animating(data) && data->transition.ms < ANIM_SCROLL_MS;
}

// The city shown by the scrolling text: the last one until it has scrolled out.
static int prv_shown_city(const TimeTravelerData *data) {
  return prv_scrolling_out(data) ? data->transition.from : data->current;
}

// How far the scrolling text has moved: out over the first half, back in over the second.
static int prv_scroll(const TimeTravelerData *data) {
  if (!prv_animating(data)) {
    return 0;
  }
  const int direction = data->transition.direction;
  if (prv_scrolling_out(data)) {
    const AnimationProgress p = animation_timing_curve(
        (AnimationProgress)((data->transition.ms * ANIMATION_NORMALIZED_MAX) / ANIM_SCROLL_MS),
        AnimationCurveLinear);
    return prv_lerp(0, -direction * ANIM_SCROLL_OUT, p);
  }
  const uint32_t ms = PBL_MIN(data->transition.ms - ANIM_SCROLL_MS, ANIM_SCROLL_MS);
  const AnimationProgress p = animation_timing_curve(
      (AnimationProgress)((ms * ANIMATION_NORMALIZED_MAX) / ANIM_SCROLL_MS), AnimationCurveEaseOut);
  return prv_lerp(-direction * ANIM_SCROLL_IN, 0, p);
}

// Only the city, ruler and arrow scroll out; everything scrolls in.
static int prv_scroll_numbers(const TimeTravelerData *data) {
  return prv_scrolling_out(data) ? 0 : prv_scroll(data);
}

static void prv_redraw(TimeTravelerData *data) {
  layer_mark_dirty(window_get_root_layer(&data->window));
}

static void prv_transition_update(Animation *animation, const AnimationProgress progress) {
  TimeTravelerData *data = app_state_get_user_data();
  data->transition.ms = ((uint32_t)progress * ANIM_MS) / ANIMATION_NORMALIZED_MAX;
  prv_redraw(data);
}

static void prv_transition_stopped(Animation *animation, bool finished, void *context) {
  TimeTravelerData *data = context;
  data->transition.animation = nullptr;
  prv_redraw(data);
}

static const AnimationImplementation s_transition = {
  .update = prv_transition_update,
};

// ---------------------------------------------------------------------------- drawing

static GColor prv_fg(const TimeTravelerData *data) {
  return prv_night(data) ? GColorWhite : GColorBlack;
}

static void prv_window_proc(Layer *layer, GContext *ctx) {
  TimeTravelerData *data = app_state_get_user_data();
  const bool night = prv_night(data);
  char buf[16];

  // The new background wipes over the old, down when going back, up when going on.
  const GColor bg_new = night ? GColorBlack : GColorWhite;
  const GColor bg_old = data->transition.night_from ? GColorBlack : GColorWhite;
  const AnimationProgress p = prv_part(data, ANIM_BG_MS, AnimationCurveEaseInOut);
  if (data->transition.direction < 0) {
    const int y = prv_lerp(0, H, p);
    graphics_context_set_fill_color(ctx, bg_new);
    graphics_fill_rect(ctx, &GRect(0, 0, W, y));
    graphics_context_set_fill_color(ctx, bg_old);
    graphics_fill_rect(ctx, &GRect(0, y, W, H - y));
  } else {
    const int y = prv_lerp(H, 0, p);
    graphics_context_set_fill_color(ctx, bg_old);
    graphics_fill_rect(ctx, &GRect(0, 0, W, y));
    graphics_context_set_fill_color(ctx, bg_new);
    graphics_fill_rect(ctx, &GRect(0, y, W, H - y));
  }

  // Status bar: the watch's time and the page.
  graphics_context_set_text_color(ctx, prv_fg(data));
  const GSize status = app_graphics_text_layout_get_content_size(
      "00:00", data->font_status, GRect(0, 0, W - 2 * MARGIN, STATUS_H),
      GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter);
  const GRect status_box = GRect(MARGIN, (STATUS_H - status.h) / 2 - 1, W - 2 * MARGIN, status.h);
  clock_copy_time_string(buf, sizeof(buf));
  graphics_draw_text(ctx, buf, data->font_status, status_box, GTextOverflowModeTrailingEllipsis,
                     GTextAlignmentCenter, nullptr);
  pbl_snprintf(buf, sizeof(buf), "%d/%d", prv_shown_city(data) + 1, data->num_cities);
  graphics_draw_text(ctx, buf, data->font_status, status_box, GTextOverflowModeTrailingEllipsis,
                     GTextAlignmentRight, nullptr);
}

// City, with an arrow for the watch's own place.
static void prv_city_proc(Layer *layer, GContext *ctx) {
  TimeTravelerData *data = app_state_get_user_data();
  const int index = prv_shown_city(data);
  const char *name = data->cities[index].name;
  const GColor fg = prv_fg(data);
  const GRect box = GRect(0, prv_scroll(data), TEXT_W, CITY_H);

  graphics_context_set_text_color(ctx, fg);
  graphics_draw_text(ctx, name, data->font_city, box, GTextOverflowModeTrailingEllipsis,
                     GTextAlignmentLeft, nullptr);
  if (index == data->user) {
    const GSize size = app_graphics_text_layout_get_content_size(
        name, data->font_city, box, GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft);
    prv_gps_arrow(ctx, fg,
                  GPoint(size.w + ARROW_SPACING + ARROW_ADJUST,
                         box.origin.y + (CITY_H - ARROW_H) / 2 + ARROW_ADJUST));
  }
}

static void prv_ruler_proc(Layer *layer, GContext *ctx) {
  TimeTravelerData *data = app_state_get_user_data();
  const int y = RULER_LINE + prv_scroll(data);

  graphics_context_set_stroke_color(ctx, prv_fg(data));
  graphics_draw_line(ctx, GPoint(0, y), GPoint(layer->bounds.size.w, y));
}

static void prv_time_proc(Layer *layer, GContext *ctx) {
  TimeTravelerData *data = app_state_get_user_data();
  struct pbl_tm local;
  char buf[8];

  clock_get_time_tm(&local);
  const Numbers numbers = prv_shown_numbers(data, &local);
  const int hour = numbers.hour;
  const GRect box = GRect(0, prv_scroll_numbers(data), layer->bounds.size.w, TIME_H);
  if (clock_is_24h_style()) {
    pbl_snprintf(buf, sizeof(buf), "%02d:%02d", hour, numbers.minute);
  } else {
    pbl_snprintf(buf, sizeof(buf), "%d:%02d", (hour % 12) ? (hour % 12) : 12, numbers.minute);
  }
  graphics_context_set_text_color(ctx, prv_fg(data));
  graphics_draw_text(ctx, buf, data->font_time, box, GTextOverflowModeTrailingEllipsis,
                     GTextAlignmentLeft, nullptr);
  if (!clock_is_24h_style()) {
    const GSize size = app_graphics_text_layout_get_content_size(
        buf, data->font_time, box, GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft);
    graphics_draw_text(ctx, hour < 12 ? "AM" : "PM", data->font_meridiem,
                       GRect(size.w + 2, box.origin.y + MERIDIEM_Y - TIME_Y, MERIDIEM_W, TIME_H),
                       GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft, nullptr);
  }
}

static void prv_info_proc(Layer *layer, GContext *ctx) {
  TimeTravelerData *data = app_state_get_user_data();
  struct pbl_tm local;
  char buf[36];

  clock_get_time_tm(&local);
  prv_relative_info(data, data->current, prv_shown_numbers(data, &local).offset, &local, buf,
                    sizeof(buf));
  graphics_context_set_text_color(ctx, prv_fg(data));
  graphics_draw_text(ctx, buf, data->font_info, GRect(0, prv_scroll_numbers(data), TEXT_W, INFO_H),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft, nullptr);
}

// Draws columns from..to of a night map row over the day map.
static void prv_night_span(GContext *ctx, const GBitmap *night, int row, int from, int to) {
  if (from > to) {
    return;
  }
  GBitmap span = *night;
  span.bounds = GRect(from, row, to - from + 1, 1);
  graphics_draw_bitmap_in_rect(ctx, &span, &GRect(from, row - MAP_CROP, to - from + 1, 1));
}

static void prv_map_proc(Layer *layer, GContext *ctx) {
  TimeTravelerData *data = app_state_get_user_data();

  graphics_draw_bitmap_in_rect(ctx, data->map_day, &MAP_IMAGE_RECT);
  for (int row = 0; row < MAP_ROWS; row++) {
    const uint8_t start = data->day_start[row];
    const uint8_t end = data->day_end[row];
    if (start == FULL_NIGHT) {
      prv_night_span(ctx, data->map_night, row, 0, W - 1);
    } else if (start <= end) {
      prv_night_span(ctx, data->map_night, row, 0, start - 1);
      prv_night_span(ctx, data->map_night, row, end + 1, W - 1);
    } else {
      prv_night_span(ctx, data->map_night, row, end + 1, start - 1);
    }
  }

  const GPoint dot = prv_dot(data);
  const GRect bounds = layer->bounds;
  graphics_context_set_stroke_color(ctx, prv_fg(data));
  graphics_draw_line(ctx, GPoint(0, dot.y), GPoint(bounds.size.w, dot.y));
  graphics_draw_line(ctx, GPoint(dot.x, 0), GPoint(dot.x, bounds.size.h));
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_circle(ctx, dot, DOT_RADIUS);
  graphics_context_set_stroke_color(ctx, GColorBlack);
  graphics_draw_circle(ctx, dot, DOT_RADIUS);
}

// ---------------------------------------------------------------------------- events

static void prv_show(TimeTravelerData *data, int index, int direction) {
  index = (index + data->num_cities) % data->num_cities;
  if (index == data->current) {
    return;
  }

  // The new transition starts from what is on screen now.
  struct pbl_tm local;
  clock_get_time_tm(&local);
  const Transition from = {
    .from = prv_shown_city(data),
    .direction = direction,
    .dot_from = prv_dot(data),
    .numbers_from = prv_shown_numbers(data, &local),
    .night_from = prv_night(data),
  };
  if (prv_animating(data)) {
    animation_unschedule(data->transition.animation);
  }
  data->transition = from;
  data->current = index;

  Animation *animation = animation_create();
  animation_set_duration(animation, ANIM_MS);
  animation_set_curve(animation, AnimationCurveLinear);
  animation_set_implementation(animation, &s_transition);
  animation_set_handlers(animation, (AnimationHandlers){.stopped = prv_transition_stopped}, data);
  data->transition.animation = animation;
  animation_schedule(animation);
}

static void prv_up(ClickRecognizerRef recognizer, void *context) {
  TimeTravelerData *data = context;
  prv_show(data, data->current - 1, -1);
}

static void prv_down(ClickRecognizerRef recognizer, void *context) {
  TimeTravelerData *data = context;
  prv_show(data, data->current + 1, 1);
}

static void prv_first(ClickRecognizerRef recognizer, void *context) {
  TimeTravelerData *data = context;
  prv_show(data, 0, -1);
}

static void prv_last(ClickRecognizerRef recognizer, void *context) {
  TimeTravelerData *data = context;
  prv_show(data, data->num_cities - 1, 1);
}

static void prv_home(ClickRecognizerRef recognizer, void *context) {
  TimeTravelerData *data = context;
  prv_show(data, data->user, (data->current < data->user) ? 1 : -1);
}

static void prv_click_config(void *context) {
  window_single_click_subscribe(BUTTON_ID_UP, prv_up);
  window_single_click_subscribe(BUTTON_ID_DOWN, prv_down);
  window_long_click_subscribe(BUTTON_ID_UP, 0, prv_first, nullptr);
  window_long_click_subscribe(BUTTON_ID_DOWN, 0, prv_last, nullptr);
  window_single_click_subscribe(BUTTON_ID_SELECT, prv_home);
}

static void prv_tick_handler(struct pbl_tm *tick_time, TimeUnits units_changed) {
  TimeTravelerData *data = app_state_get_user_data();
  const time_t now = pbl_realtime();

  // Offsets change only with DST, on the hour or half hour.
  if (tick_time->tm_min % 30 == 0) {
    prv_update_offsets(data, now);
  }
  prv_update_daylight(data, now);
  prv_redraw(data);
}

static void prv_child(Layer *parent, Layer *layer, GRect frame, LayerUpdateProc proc) {
  layer_init(layer, &frame);
  layer_set_update_proc(layer, proc);
  layer_add_child(parent, layer);
}

static void prv_window_load(Window *window) {
  TimeTravelerData *data = window_get_user_data(window);
  Layer *root = window_get_root_layer(window);

  layer_set_update_proc(root, prv_window_proc);
  prv_child(root, &data->map_layer, MAP_RECT, prv_map_proc);
  prv_child(root, &data->city_layer, GRect(TEXT_X, CITY_Y, W - TEXT_X, CITY_H), prv_city_proc);
  prv_child(root, &data->ruler_layer, GRect(MARGIN, RULER_Y - RULER_LINE, W - 2 * MARGIN, 20),
            prv_ruler_proc);
  prv_child(root, &data->time_layer, GRect(TEXT_X, TIME_Y, W - TEXT_X, TIME_H), prv_time_proc);
  prv_child(root, &data->info_layer, GRect(TEXT_X, INFO_Y, TEXT_W, INFO_H), prv_info_proc);

  data->map_day = gbitmap_create_with_resource(RESOURCE_ID_TIME_TRAVELER_MAP_DAY);
  data->map_night = gbitmap_create_with_resource(RESOURCE_ID_TIME_TRAVELER_MAP_NIGHT);
  data->font_status = fonts_get_system_font(FONT_KEY_GOTHIC_18);
  data->font_city = fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD);
  data->font_time = fonts_get_system_font(FONT_KEY_LECO_42_NUMBERS);
  data->font_meridiem = fonts_get_system_font(FONT_KEY_LECO_26_BOLD_NUMBERS_AM_PM);
  data->font_info = fonts_get_system_font(FONT_KEY_GOTHIC_18);
}

static void prv_window_unload(Window *window) {
  TimeTravelerData *data = window_get_user_data(window);

  if (prv_animating(data)) {
    animation_unschedule(data->transition.animation);
  }
  gbitmap_destroy(data->map_night);
  gbitmap_destroy(data->map_day);
  layer_deinit(&data->info_layer);
  layer_deinit(&data->time_layer);
  layer_deinit(&data->ruler_layer);
  layer_deinit(&data->city_layer);
  layer_deinit(&data->map_layer);
}

static void prv_main(void) {
  TimeTravelerData *data = app_zalloc_check(sizeof(*data));
  app_state_set_user_data(data);

  const time_t now = pbl_realtime();
  prv_build_cities(data);
  prv_update_offsets(data, now);
  prv_update_daylight(data, now);
  data->current = data->user;

  window_init(&data->window, WINDOW_NAME("Time Traveler"));
  window_set_user_data(&data->window, data);
  window_set_click_config_provider_with_context(&data->window, prv_click_config, data);
  window_set_window_handlers(&data->window, &(WindowHandlers){
                                              .load = prv_window_load,
                                              .unload = prv_window_unload,
                                            });
  app_window_stack_push(&data->window, true);

  tick_timer_service_subscribe(MINUTE_UNIT, prv_tick_handler);

  app_event_loop();

  tick_timer_service_unsubscribe();
  window_deinit(&data->window);
  app_free(data);
}

const PebbleProcessMd *time_traveler_get_app_info(void) {
  static const PebbleProcessMdSystem s_app_md = {
    .common =
        {
          // UUID: 29d0fd74-736a-49cd-83de-204775c46d27, one past the original's: the watch
          // refuses the original's ARM binary, which the phone may install under its own.
          .uuid =
              {0x29, 0xd0, 0xfd, 0x74, 0x73, 0x6a, 0x49, 0xcd, 0x83, 0xde, 0x20, 0x47, 0x75, 0xc4,
               0x6d, 0x27},
          .main_func = prv_main,
        },
    .icon_resource_id = RESOURCE_ID_TIME_TRAVELER_MENU_ICON,
    .name = "Time Traveler",
  };
  return (const PebbleProcessMd *)&s_app_md;
}
