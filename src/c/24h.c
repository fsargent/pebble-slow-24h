#include <pebble.h>
#include "design.h"

// Keep the old sunrise, sunset, numeral and overlay preferences. Never
// interpret an old rain bitmask or packed wave heights as a new forecast.
enum { RISE = 1, SET = 2, USE_12H = 3, OVERLAY = 5, FACE = 21, FORECAST = 22 };
typedef struct {
  uint32_t levels[12];
  int32_t synced, twilight;
  char highs[48], lows[48];
} Forecast;

static Window *window;
static Layer *canvas;
static AppTimer *detail_timer;
static Forecast forecast;
static int rise = 330, sunset = 1155;
enum { FULL = 1, RING, TIDES, RIM, RAINFALL };
static int design = DEFAULT_DESIGN;
static bool use12, overlay = true;

static bool full_dial(void) {
  return design != RING && design != TIDES;
}

static int rim_width(int r) {
  if (!overlay) return 0;
  if (design == RIM) return r < 110 ? 6 : 8;
  if (design == RAINFALL) return r < 110 ? 13 : 18;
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

static void dial(GContext *ctx, GRect bounds, GPoint center, int r) {
  int width = full_dial() ? r : 38;
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_circle(ctx, center, r);
  arc(ctx, bounds, width, sunset, rise, GColorBlack);
  int night = (rise - sunset + 1440) % 1440;
  int twilight = forecast.twilight < night / 2 ? forecast.twilight : night / 2;
  arc(ctx, bounds, width, rise - twilight, rise, GColorDarkGray);
  arc(ctx, bounds, width, sunset, sunset + twilight, GColorDarkGray);

  int rim = rim_width(r);
  if (rim) {
    const GColor blues[] = { GColorClear, GColorCeleste, GColorElectricBlue,
                             GColorPictonBlue, GColorBlueMoon, GColorCobaltBlue };
    for (int i = 0; i < 96; i++) {
      int value = (forecast.levels[i / 8] >> ((i % 8) * 4)) & 15;
      if (!value) continue;
      int start = i * 15;
      int thickness = design == RIM ? rim : 1 + (value * (rim - 1) + 7) / 15;
      GColor color = design == RIM ? blues[value > 5 ? 5 : value] : GColorPictonBlue;
      while (i < 95) {
        int next = i + 1;
        if (((forecast.levels[next / 8] >> ((next % 8) * 4)) & 15) != (uint32_t)value) break;
        i++;
      }
      arc(ctx, bounds, thickness, start, (i + 1) * 15, color);
    }
  } else if (overlay) {
    GRect band = design == FULL ? bounds : grect_inset(bounds, GEdgeInsets(33));
    for (int h = 0; h < 24; h++) {
      int value = (forecast.levels[h / 8] >> (4 * (h % 8))) & 15;
      if (!value) continue;
      int from = h * 60;
      if (design == TIDES) {
        // Keep room for the high/low labels on the 180px dial.
        int thickness = detail_timer && r < 110 ? 1 + value / 3 : value + 2;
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
  if (!full_dial() && !detail_timer) {
    int offset = (r - 48) * 2 / 3;
    text(ctx, "AM", small, GRect(center.x-offset-12, center.y-8, 24, 18), GColorDarkGray);
    text(ctx, "PM", small, GRect(center.x+offset-12, center.y-8, 24, 18), GColorDarkGray);
  }
}

static void hand(GContext *ctx, GPoint center, int r, int minute) {
  GPoint tip = point(center, r - (full_dial() ? rim_width(r) + 1 : 18), minute);
  GPoint tail = point(center, -13, minute);
  GColor ink = full_dial() ? GColorRed : GColorBlack;
  graphics_context_set_fill_color(ctx, ink);
  if (!full_dial()) {
    GPoint pts[] = {tip, point(center, 4, minute + 360), tail, point(center, 4, minute - 360)};
    GPath *path = gpath_create(&(GPathInfo){ .num_points = 4, .points = pts });
    if (path) {
      gpath_draw_filled(ctx, path);
      gpath_destroy(path);
    }
  }
  graphics_context_set_stroke_color(ctx, ink);
  graphics_context_set_stroke_width(ctx, 1);
  graphics_draw_line(ctx, tail, tip);
  if (!full_dial() && !daytime(minute)) {
    graphics_context_set_stroke_color(ctx, GColorWhite);
    graphics_draw_line(ctx, point(center, r - 37, minute), tip);
  }
  graphics_fill_circle(ctx, center, full_dial() ? 3 : 5);
  GRect pin = GRect(center.x - 9, center.y - 9, 18, 18);
  graphics_context_set_stroke_width(ctx, 2);
  graphics_context_set_stroke_color(ctx, GColorLightGray);
  graphics_draw_circle(ctx, center, 9);
  graphics_context_set_stroke_color(ctx, battery <= 20 ? GColorRed : GColorDarkGreen);
  if (battery) graphics_draw_arc(ctx, pin, GOvalScaleModeFitCircle, 0, TRIG_MAX_ANGLE * battery / 100);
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

static void details(GContext *ctx, GPoint center, struct tm *local, bool stale) {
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
  if (stale) {
    detail_label(ctx, "Check Settings", small, x, y + (compact ? 26 : 42), lower);
  } else if (design == TIDES && overlay) {
    int now = local->tm_hour * 60 + local->tm_min;
    for (int i = 0; i < 2; i++) {
      int t = next_event(i ? forecast.lows : forecast.highs, now);
      if (t < 0) continue;
      snprintf(line, sizeof line, "%s %02d:%02d%s", i ? "L" : "H", t / 60 % 24, t % 60, t >= 1440 ? "+" : "");
      detail_label(ctx, line, small, x + (i ? 1 : -1) * (compact ? 25 : 32),
                   y + (compact ? 23 : 42), GColorBlack);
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
  dial(ctx, bounds, center, bounds.size.w / 2);
  hand(ctx, center, bounds.size.w / 2, local->tm_hour * 60 + local->tm_min);
  if (stale && !detail_timer) {
    GPoint p = GPoint(center.x, center.y+24);
    graphics_context_set_fill_color(ctx, GColorOrange);
    graphics_fill_circle(ctx, p, 7);
    text(ctx, "!", fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD), GRect(p.x-6, p.y-9, 12, 18), GColorBlack);
  }
  if (detail_timer) details(ctx, center, local, stale);
}

static void hide_details(void *unused) {
  detail_timer = NULL;
  layer_mark_dirty(canvas);
}

static void tap(AccelAxisType axis, int32_t direction) {
  if (detail_timer) {
    app_timer_cancel(detail_timer);
    hide_details(NULL);
    return;
  }
  detail_timer = app_timer_register(6000, hide_details, NULL);
  layer_mark_dirty(canvas);
}

static void battery_changed(BatteryChargeState state) {
  battery = state.charge_percent;
  layer_mark_dirty(canvas);
}

#define GET(name) dict_find(iter, MESSAGE_KEY_KEY_##name)
static void receive(DictionaryIterator *iter, void *context) {
  if (DEMO) return;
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

int main(void) {
  if (!DEMO && persist_exists(FACE)) design = persist_read_int(FACE);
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
  window = window_create();
  Layer *root = window_get_root_layer(window);
  canvas = layer_create(layer_get_bounds(root));
  layer_set_update_proc(canvas, draw);
  layer_add_child(root, canvas);
  window_stack_push(window, false);
  app_message_register_inbox_received(receive);
  app_message_open(512, 128);
  tick_timer_service_subscribe(MINUTE_UNIT, tick);
  battery_changed(battery_state_service_peek());
  battery_state_service_subscribe(battery_changed);
  accel_tap_service_subscribe(tap);
  app_event_loop();
  accel_tap_service_unsubscribe();
  battery_state_service_unsubscribe();
  tick_timer_service_unsubscribe();
  if (detail_timer) app_timer_cancel(detail_timer);
  layer_destroy(canvas);
  window_destroy(window);
}
