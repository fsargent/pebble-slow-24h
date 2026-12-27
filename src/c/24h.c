#include <pebble.h>
#include "design.h"
#include "tilt.h"

// Keep the old sunrise, sunset, numeral and overlay preferences. Never
// interpret an old rain bitmask or packed wave heights as a new forecast.
enum { RISE = 1, SET = 2, USE_12H = 3, OVERLAY = 5, FACE = 21, FORECAST = 22, USE_TILT = 23, BLACK_HAND = 24, DETAIL_MODE = 25 };
typedef struct {
  uint32_t levels[12];
  int32_t synced, twilight;
  char highs[48], lows[48];
} Forecast;

static Window *window;
static Layer *canvas;
static GBitmap *quiet_mouse;
static AppTimer *detail_timer;
static Tilt tilt;
// Keep the original KEY_TILT values for flick and tilt.
enum { FLICK = 0, HOLD = 1, BACKLIGHT = 2 };
static int detail_mode;
static bool details_visible;
static Forecast forecast;
static int rise = 330, sunset = 1155;
enum { FULL = 1, RING, TIDES, RIM, RAINFALL };
static int design = DEFAULT_DESIGN;
static bool black_hand, use12, overlay = true;

static bool full_dial(void) {
  return design != RING && design != TIDES;
}

static int rim_width(int r) {
  if (!overlay) return 0;
  if (design == RIM) return r < 110 ? 6 : 8;
  if (design == RAINFALL) return r < 110 ? 16 : 24;
  return 0;
}

static int battery;

static int32_t angle(int minute) {
  return ((minute + 2160) % 1440) * TRIG_MAX_ANGLE / 1440;
}

static bool daytime(int minute) {
  return rise < sunset ? minute >= rise && minute < sunset : minute >= rise || minute < sunset;
}

static GPoint point(GPoint center, int radius, int minute) {
  int32_t a = angle(minute);
  return GPoint(center.x + radius * sin_lookup(a) / TRIG_MAX_RATIO,
                center.y - radius * cos_lookup(a) / TRIG_MAX_RATIO);
}

static void arc(GContext *ctx, GRect box, int width, int from, int to, GColor color) {
  int32_t a = angle(from), b = angle(to);
  graphics_context_set_fill_color(ctx, color);
  if (to - from == 1440) {
    graphics_fill_radial(ctx, box, GOvalScaleModeFitCircle, width, 0, TRIG_MAX_ANGLE);
    return;
  }
  if (a > b) {
    graphics_fill_radial(ctx, box, GOvalScaleModeFitCircle, width, a, TRIG_MAX_ANGLE);
    a = 0;
  }
  if (b > a) graphics_fill_radial(ctx, box, GOvalScaleModeFitCircle, width, a, b);
}

static void text(GContext *ctx, const char *str, GFont font, GRect rect, GColor color) {
  graphics_context_set_text_color(ctx, color);
  graphics_draw_text(ctx, str, font, rect, GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
}

static void hand(GContext *ctx, GPoint center, int r, int minute) {
  const int reach = r - (full_dial() ? rim_width(r) + 11 : 18);
  GPoint tip = point(center, reach, minute);
  GPoint tail = point(center, -13, minute);
  GColor ink = black_hand ? GColorBlack : GColorRed;
  graphics_context_set_fill_color(ctx, ink);
  if (black_hand) {
    GPoint pts[] = {tip, point(center, 4, minute + 360), tail, point(center, 4, minute - 360)};
    GPath *path = gpath_create(&(GPathInfo){ .num_points = 4, .points = pts });
    if (path) {
      graphics_context_set_stroke_color(ctx, GColorWhite);
      graphics_context_set_stroke_width(ctx, 3);
      gpath_draw_outline(ctx, path);
      gpath_draw_filled(ctx, path);
      gpath_destroy(path);
    }
  } else {
    graphics_context_set_stroke_color(ctx, GColorWhite);
    graphics_context_set_stroke_width(ctx, 5);
    graphics_draw_line(ctx, tail, point(center, reach - 3, minute));
  }
  graphics_context_set_stroke_color(ctx, ink);
  graphics_context_set_stroke_width(ctx, black_hand ? 1 : 3);
  graphics_draw_line(ctx, tail, tip);
  graphics_fill_circle(ctx, center, black_hand ? 5 : 3);
  GRect pin = GRect(center.x - 9, center.y - 9, 18, 18);
  graphics_context_set_stroke_width(ctx, 2);
  graphics_context_set_stroke_color(ctx, GColorLightGray);
  graphics_draw_circle(ctx, center, 9);
  graphics_context_set_stroke_color(ctx, battery <= 20 ? GColorRed : GColorDarkGreen);
  if (battery) graphics_draw_arc(ctx, pin, GOvalScaleModeFitCircle, 0, TRIG_MAX_ANGLE * battery / 100);
}

static void dial(GContext *ctx, GRect bounds, GPoint center, int r, int minute) {
  // The radial rasterizer leaves a fringe inside the round display mask.
  // Bleed edge arcs outwards without shifting their inner boundary.
  const int bleed = 3;
  GRect edge = grect_inset(bounds, GEdgeInsets(-bleed));
  int width = (full_dial() ? r : 38) + bleed;
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_circle(ctx, center, r);
  arc(ctx, edge, width, sunset, rise, GColorBlack);
  int night = (rise - sunset + 1440) % 1440;
  int twilight = forecast.twilight < night / 2 ? forecast.twilight : night / 2;
  arc(ctx, edge, width, rise - twilight, rise, GColorDarkGray);
  arc(ctx, edge, width, sunset, sunset + twilight, GColorDarkGray);

  int rim = rim_width(r);
  if (rim) {
    const GColor blues[] = { GColorClear, GColorCeleste, GColorElectricBlue,
                             GColorPictonBlue, GColorBlueMoon, GColorCobaltBlue };
    for (int i = 0; i < 96; i++) {
      int value = (forecast.levels[i / 8] >> ((i % 8) * 4)) & 15;
      if (!value) continue;
      int start = i * 15;
      int thickness = design == RIM ? rim : 1 + (value * (rim - 1) + 7) / 15;
      // Preserve the probability palette. Separate light showers from steady rain.
      int shade = design == RIM ? value : value <= 2 ? 1 : value <= 4 ? 2 :
                  value <= 7 ? 3 : value <= 11 ? 4 : 5;
      GColor color = blues[shade > 5 ? 5 : shade];
      while (i < 95) {
        int next = i + 1;
        if (((forecast.levels[next / 8] >> ((next % 8) * 4)) & 15) != (uint32_t)value) break;
        i++;
      }
      arc(ctx, edge, thickness + bleed, start, (i + 1) * 15, color);
    }
  } else if (overlay) {
    GRect band = design == FULL ? bounds : grect_inset(bounds, GEdgeInsets(33));
    for (int h = 0; h < 24; h++) {
      int value = (forecast.levels[h / 8] >> (4 * (h % 8))) & 15;
      if (!value) continue;
      int from = h * 60;
      if (design == TIDES) {
        // Keep room for the high/low labels on the 180px dial.
        int thickness = details_visible && r < 110 ? 1 + value / 3 : value + 2;
        arc(ctx, band, thickness, from, from + 60, daytime(from) ? GColorPictonBlue : GColorOxfordBlue);
      } else {
        GColor blue = value == 1 ? GColorCeleste : value == 2 ? GColorPictonBlue : GColorBlueMoon;
        // Leave the outer edge of the full dial clear for daylight and twilight.
        GRect rain = design == FULL ? grect_inset(band, GEdgeInsets(14)) : band;
        // A single arc avoids fine seams between equal adjacent hours.
        while (h < 23) {
          int next = h + 1;
          int level = (forecast.levels[next / 8] >> (4 * (next % 8))) & 15;
          if (level != value) break;
          h++;
        }
        arc(ctx, rain, design == FULL ? r - 14 : 10, from, (h + 1) * 60, blue);
      }
    }
  }

  // Draw the thicker hand behind the hour labels so it never erases a numeral.
  hand(ctx, center, r, minute);
  GFont small = fonts_get_system_font(FONT_KEY_GOTHIC_14);
  for (int m = 0; m < 1440; m += design == FULL ? 60 : 15) {
    bool major = m % 360 == 0;
    int outer = r - (full_dial() ? rim + 1 : 18);
    int len = design >= RIM ? (major ? 10 : m % 60 == 0 ? 6 : m % 30 == 0 ? 4 : 2) : design == FULL ? (major ? 12 : m % 180 == 0 ? 8 : 5)
                          : (m % 60 == 0 ? 14 : m % 30 == 0 ? 10 : 5);
    GColor fg = daytime(m) ? GColorBlack : GColorWhite;
    GColor bg = daytime(m) ? GColorWhite : GColorBlack;
    graphics_context_set_stroke_color(ctx, fg);
    graphics_context_set_stroke_width(ctx, full_dial() && major ? 2 : 1);
    graphics_draw_line(ctx, point(center, outer, m), point(center, outer - len, m));
    if (m % 60) continue;
    int hour = m / 60;
    char label[12];
    snprintf(label, sizeof label, "%d", use12 ? (hour + 11) % 12 + 1 : hour);
    GPoint p = point(center, r - (full_dial() ? rim + (major ? 22 : 19) : 8), m);
    GFont font = !full_dial() ? small : fonts_get_system_font(major ? FONT_KEY_GOTHIC_14_BOLD : FONT_KEY_FONT_FALLBACK);
    for (int dx = -1; dx <= 1; dx++) {
      for (int dy = -1; dy <= 1; dy++) {
        if (dx || dy) text(ctx, label, font, GRect(p.x-11+dx, p.y-9+dy, 22, 18), bg);
      }
    }
    text(ctx, label, font, GRect(p.x-11, p.y-9, 22, 18), fg);
  }
  if (full_dial()) {
    // Cross ticks and rain with a single pixel, clipped by the round screen.
    // Round the endpoint to the nearest pixel to avoid bias near cardinal hours.
    int32_t a = angle(minute);
    int32_t x = (r + 3) * sin_lookup(a), y = (r + 3) * cos_lookup(a);
    int half = TRIG_MAX_RATIO / 2;
    GPoint end = GPoint(center.x + (x + (x < 0 ? -half : half)) / TRIG_MAX_RATIO,
                        center.y - (y + (y < 0 ? -half : half)) / TRIG_MAX_RATIO);
    GColor tip_color = black_hand ? (daytime(minute) ? GColorBlack : GColorWhite) : GColorRed;
    graphics_context_set_stroke_color(ctx, tip_color);
    graphics_context_set_stroke_width(ctx, 1);
    graphics_context_set_antialiased(ctx, false);
    graphics_draw_line(ctx, point(center, r - rim - 11, minute), end);
    graphics_context_set_antialiased(ctx, true);
  }
  if (!full_dial() && !details_visible) {
    int offset = (r - 48) * 2 / 3;
    text(ctx, "AM", small, GRect(center.x-offset-12, center.y-8, 24, 18), GColorDarkGray);
    text(ctx, "PM", small, GRect(center.x+offset-12, center.y-8, 24, 18), GColorDarkGray);
  }
}

// Sorted local minutes, with tomorrow's events starting at 1440.
static int next_event(const char *list, int now) {
  if (!*list) return -1;
  int value = 0;
  while (*list) {
    if (*list == ',') {
      if (value >= now) return value;
      value = 0;
    } else value = value * 10 + *list - '0';
    list++;
  }
  return value >= now ? value : -1;
}

// A one-pixel outline keeps the dial visible behind the wrist-flick labels.
static void detail_label(GContext *ctx, const char *label, GFont font, int x, int y, GColor ink) {
  GColor outline = gcolor_equal(ink, GColorWhite) ? GColorBlack : GColorWhite;
  for (int dx = -1; dx <= 1; dx++) {
    for (int dy = -1; dy <= 1; dy++) {
      if (dx || dy) text(ctx, label, font, GRect(x-60+dx, y+dy, 120, 34), outline);
    }
  }
  text(ctx, label, font, GRect(x-60, y, 120, 34), ink);
}

static void details(GContext *ctx, GPoint center, struct tm *local, bool stale, bool quiet) {
  int x = center.x, y = center.y;
  bool compact = x < 110;
  GFont small = fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD);
  GFont clock = fonts_get_system_font(compact ? FONT_KEY_GOTHIC_18_BOLD : FONT_KEY_GOTHIC_28_BOLD);
  GFont date = compact ? small : fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
  GColor lower = full_dial() ? GColorWhite : GColorBlack;
  char line[32];
  strftime(line, sizeof line, use12 ? "%I:%M %p" : "%H:%M", local);
  detail_label(ctx, line, clock, x, y - (compact ? 35 : 50), GColorBlack);
  strftime(line, sizeof line, compact ? "%d %b" : "%a %d %b", local);
  detail_label(ctx, line, date, x, y + (compact ? 10 : 17), lower);
  snprintf(line, sizeof line, "%d%%", battery);
  detail_label(ctx, line, small, x - (compact ? 27 : 44), y-9, lower);
  // Keep the south position clear for Quiet Time, including in Tides.
  int extra_y = quiet ? y - (compact ? 49 : 65) : y + (compact ? (stale ? 26 : 23) : 42);
  if (stale) {
    detail_label(ctx, "Check Settings", small, x, extra_y, quiet ? GColorBlack : lower);
  } else if (design == TIDES && overlay) {
    int now = local->tm_hour * 60 + local->tm_min;
    for (int i = 0; i < 2; i++) {
      int t = next_event(i ? forecast.lows : forecast.highs, now);
      if (t < 0) continue;
      snprintf(line, sizeof line, "%s %02d:%02d%s", i ? "L" : "H", t / 60 % 24, t % 60, t >= 1440 ? "+" : "");
      detail_label(ctx, line, small, x + (i ? 1 : -1) * (compact ? 25 : 32),
                   extra_y, GColorBlack);
    }
  }
}

static void draw(Layer *layer, GContext *ctx) {
  GRect bounds = layer_get_bounds(layer);
  GPoint center = grect_center_point(&bounds);
  time_t now = time(NULL);
  struct tm synced = *localtime(&forecast.synced);
  struct tm *local = localtime(&now);
  bool stale = !DEMO && (!forecast.synced || now < forecast.synced || now - forecast.synced >= 6 * 3600 ||
               synced.tm_yday != local->tm_yday);
  int minute = local->tm_hour * 60 + local->tm_min;
  dial(ctx, bounds, center, bounds.size.w / 2, minute);
  bool quiet = quiet_time_is_active() && quiet_mouse;
  if (quiet) {
    GRect icon = gbitmap_get_bounds(quiet_mouse);
    int south = center.x < 110 ? 34 : 52;
    // At midnight keep the hand continuous by moving just to its side.
    int dx = point(center, south, minute).x - center.x;
    int clearance = icon.size.w / 2 + 5;
    int offset = 0;
    if ((minute < 180 || minute > 1260) && abs(dx) < clearance)
      offset = dx < 0 ? clearance + dx : dx - clearance;
    icon.origin = GPoint(center.x + offset - icon.size.w/2, center.y + south - icon.size.h/2);
    graphics_context_set_compositing_mode(ctx, GCompOpSet);
    graphics_draw_bitmap_in_rect(ctx, quiet_mouse, icon);
  }
  if (stale && !details_visible) {
    GPoint p = GPoint(center.x, center.y + (quiet ? -24 : 24));
    graphics_context_set_fill_color(ctx, GColorOrange);
    graphics_fill_circle(ctx, p, 7);
    text(ctx, "!", fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD), GRect(p.x-6, p.y-9, 12, 18), GColorBlack);
  }
  if (details_visible) details(ctx, center, local, stale, quiet);
}

static void hide_details(void *unused) {
  detail_timer = NULL;
  details_visible = false;
  layer_mark_dirty(canvas);
}

static void tap(AccelAxisType axis, int32_t direction) {
  if (detail_mode != FLICK) return;
  if (detail_timer) {
    app_timer_cancel(detail_timer);
    hide_details(NULL);
    return;
  }
  detail_timer = app_timer_register(6000, hide_details, NULL);
  details_visible = detail_timer != NULL;
  layer_mark_dirty(canvas);
}

static void motion(AccelData *samples, uint32_t count) {
  if (detail_mode != HOLD) return;
  // Count samples at 10 Hz. Wall-clock timestamps can jump between batches.
  for (uint32_t i = 0; i < count; ++i) {
    AccelData *a = &samples[i];
    tilt_update(&tilt, a->x, a->y, a->z, a->did_vibrate);
  }
  if (details_visible != tilt.visible) {
    details_visible = tilt.visible;
    layer_mark_dirty(canvas);
  }
}

#ifdef PBL_PLATFORM_GABBRO
static void reveal_if_lit(void *unused) {
  detail_timer = NULL;
  if (detail_mode != BACKLIGHT || !light_is_on()) return;
  details_visible = true;
  layer_mark_dirty(canvas);
}

static void backlight_changed(bool on) {
  if (detail_mode != BACKLIGHT) return;
  if (on) {
    if (!detail_timer && !details_visible)
      detail_timer = app_timer_register(1000, reveal_if_lit, NULL);
  } else {
    if (detail_timer) app_timer_cancel(detail_timer);
    hide_details(NULL);
  }
}
#endif

static void stop_gesture(void) {
#ifdef PBL_PLATFORM_GABBRO
  if (detail_mode == BACKLIGHT) backlight_service_unsubscribe();
#endif
  if (detail_mode == HOLD) accel_data_service_unsubscribe();
  if (detail_mode == FLICK) accel_tap_service_unsubscribe();
  if (detail_timer) app_timer_cancel(detail_timer);
  detail_timer = NULL;
  tilt = (Tilt){0};
  details_visible = false;
}

static void start_gesture(int mode) {
  detail_mode = mode;
#ifdef PBL_PLATFORM_GABBRO
  if (mode == BACKLIGHT) {
    backlight_service_subscribe(backlight_changed);
    if (light_is_on()) backlight_changed(true);
    return;
  }
#endif
  if (mode == HOLD) {
    accel_data_service_subscribe(3, motion);
    accel_service_set_sampling_rate(ACCEL_SAMPLING_10HZ);
  } else {
    accel_tap_service_subscribe(tap);
  }
}

static int initial_mode(void) {
  if (DEMO) return FLICK;
  if (persist_exists(DETAIL_MODE)) return persist_read_int(DETAIL_MODE);
#ifdef PBL_PLATFORM_GABBRO
  return BACKLIGHT;
#else
  return persist_exists(USE_TILT) && !persist_read_bool(USE_TILT) ? FLICK : HOLD;
#endif
}

static void battery_changed(BatteryChargeState state) {
  battery = state.charge_percent;
  layer_mark_dirty(canvas);
}

#define GET(name) dict_find(iter, MESSAGE_KEY_KEY_##name)
static void receive(DictionaryIterator *iter, void *context) {
  Tuple *style = GET(BLACK_HAND);
  if (style) {
    black_hand = style->value->int32 != 0;
    if (!DEMO) persist_write_bool(BLACK_HAND, black_hand);
    layer_mark_dirty(canvas);
  }
  if (DEMO) return;
  Tuple *gesture = GET(TILT);
  if (gesture) {
    int mode = gesture->value->int32;
#ifndef PBL_PLATFORM_GABBRO
    if (mode == BACKLIGHT) mode = HOLD;
#endif
    if (mode >= FLICK && mode <= BACKLIGHT && mode != detail_mode) {
      stop_gesture();
      start_gesture(mode);
      persist_write_int(DETAIL_MODE, mode);
      layer_mark_dirty(canvas);
    }
  }
  Tuple *choice = GET(DESIGN);
  if (choice) {
    int selected = choice->value->int32;
    if (selected < FULL || selected > RAINFALL) return;
    if (selected != design) {
      // Preserve daylight, but don't decode probability as tide height or vice versa.
      forecast = (Forecast){ .twilight = forecast.twilight };
      design = selected;
      persist_write_int(FACE, design);
    }
  }
  Tuple *mode = GET(USE_12H), *show = GET(SHOW_OVERLAY);
  if (mode) persist_write_bool(USE_12H, use12 = mode->value->int32 != 0);
  if (show) persist_write_bool(OVERLAY, overlay = show->value->int32 != 0);
  Tuple *sr = GET(SUNRISE), *ss = GET(SUNSET), *tw = GET(TWILIGHT);
  if (sr && ss && tw) {
    persist_write_int(RISE, rise = sr->value->int32);
    persist_write_int(SET, sunset = ss->value->int32);
    forecast.twilight = tw->value->int32;
  }
  Tuple *levels[] = {GET(LEVELS_0), GET(LEVELS_1), GET(LEVELS_2), GET(LEVELS_3),
    GET(LEVELS_4), GET(LEVELS_5), GET(LEVELS_6), GET(LEVELS_7),
    GET(LEVELS_8), GET(LEVELS_9), GET(LEVELS_10), GET(LEVELS_11)};
  int count = design >= RIM ? 12 : 3;
  bool complete = true;
  for (int i = 0; i < count; i++) if (!levels[i]) complete = false;
  if (complete) {
    for (int i = 0; i < count; i++) forecast.levels[i] = levels[i]->value->uint32;
    Tuple *hi = GET(HIGH), *lo = GET(LOW);
    if (hi && lo) {
      snprintf(forecast.highs, sizeof forecast.highs, "%s", hi->value->cstring);
      snprintf(forecast.lows, sizeof forecast.lows, "%s", lo->value->cstring);
    }
    forecast.synced = time(NULL);
  }
  persist_write_data(FORECAST, &forecast, sizeof forecast);
  layer_mark_dirty(canvas);
}

static void tick(struct tm *local, TimeUnits changed) {
  time_t now = time(NULL);
  struct tm clock = *local;
  bool previous_day = localtime(&forecast.synced)->tm_yday != clock.tm_yday;
  if (!DEMO && !clock.tm_min && (clock.tm_hour % 3 == 0 || previous_day || !forecast.synced ||
      now < forecast.synced || now - forecast.synced >= 3 * 3600)) {
    DictionaryIterator *out;
    if (app_message_outbox_begin(&out) == APP_MSG_OK) {
      dict_write_uint8(out, MESSAGE_KEY_KEY_REFRESH, 1);
      app_message_outbox_send();
    }
  }
  layer_mark_dirty(canvas);
}

static void focus_changed(bool focused) {
  if (focused) layer_mark_dirty(canvas);
}

int main(void) {
  if (!DEMO && persist_exists(FACE)) design = persist_read_int(FACE);
  black_hand = !DEMO && persist_exists(BLACK_HAND) ? persist_read_bool(BLACK_HAND) : !full_dial();
  if (persist_exists(RISE)) rise = persist_read_int(RISE);
  if (persist_exists(SET)) sunset = persist_read_int(SET);
  if (persist_exists(USE_12H)) use12 = persist_read_bool(USE_12H);
  if (persist_exists(OVERLAY)) overlay = persist_read_bool(OVERLAY);
  persist_read_data(FORECAST, &forecast, sizeof forecast);
  if (DEMO) {
    rise = 484;
    sunset = 953;
    use12 = !full_dial();
    overlay = true;
    forecast = (Forecast){.twilight = 40, .synced = time(NULL),
      .highs = "312,1050,1815", .lows = "684,1426,2165"};
    uint32_t rain[] = {0x00122300, 0x23321000, 0x00000112};
    uint32_t tide[] = {0xADEFDB74, 0x74211247, 0x1247ADEF};
    if (design >= RIM) {
      uint32_t chance[] = {0,0x45543210,0x00000123,0,0,0x32100000,
        0x45555543,0x12334444,0x00000111,0x32100000,0x00000123,0};
      uint32_t amount[] = {0,0x8BA43210,0x00000135,0,0,0x32100000,
        0x8CFEB653,0x23465769,0x00000111,0x42100000,0x00000123,0};
      memcpy(forecast.levels, design == RIM ? chance : amount, sizeof amount);
    } else memcpy(forecast.levels, design == TIDES ? tide : rain, sizeof rain);
  }
  quiet_mouse = gbitmap_create_with_resource(RESOURCE_ID_QUIET_MOUSE);
  window = window_create();
  window_set_background_color(window, GColorBlack);
  Layer *root = window_get_root_layer(window);
  canvas = layer_create(layer_get_bounds(root));
  layer_set_update_proc(canvas, draw);
  layer_add_child(root, canvas);
  app_focus_service_subscribe(focus_changed);
  window_stack_push(window, false);
  app_message_register_inbox_received(receive);
  app_message_open(512, 128);
  tick_timer_service_subscribe(MINUTE_UNIT, tick);
  battery_changed(battery_state_service_peek());
  battery_state_service_subscribe(battery_changed);
  start_gesture(initial_mode());
  app_event_loop();
  stop_gesture();
  battery_state_service_unsubscribe();
  tick_timer_service_unsubscribe();
  app_focus_service_unsubscribe();
  if (quiet_mouse) gbitmap_destroy(quiet_mouse);
  layer_destroy(canvas);
  window_destroy(window);
}
