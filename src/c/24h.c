#include <pebble.h>
#include "design.h"
#include "tilt.h"
#include "knock.h"
#include "moon.h"

static Knock knock;

// Keep the old sunrise, sunset, numeral and overlay preferences. Never
// interpret an old rain bitmask or packed wave heights as a new forecast.
enum {
  RISE = 1,
  SET = 2,
  USE_12H = 3,
  OVERLAY = 5,
  FACE = 21,
  FORECAST = 22,
  USE_TILT = 23,
  BLACK_HAND = 24,
  DETAIL_MODE = 25,
  HINT_DELAY = 26,
  HINT_LIMIT = 27,
  MOON_ENABLED = 28,
  MOON_CACHE = 29
};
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
enum { FLICK = 0, HOLD = 1, BACKLIGHT = 2, DETAILS_OFF = 3, TAP_ZOOM = 4, LIGHT_ZOOM = 5 };
static int detail_mode;
static int hint_delay = 10, hint_limit;  // tenths of a second, seconds (0 = automatic)
static bool hint_expired;
static bool details_visible;
static Forecast forecast;
static LunarCache moon;
static bool moon_enabled = true, moon_polar, moon_above;
static int moon_index = -1, moon_up, moon_down;
static int rise = 330, sunset = 1155;
enum { FULL = 1, RING, TIDES, RIM, RAINFALL };
static int design = DEFAULT_DESIGN;
static bool black_hand, use12, overlay = true;

static bool full_dial(void) { return design != RING && design != TIDES; }

static int rim_width(int r) {
  if (!overlay) return 0;
  if (design == RIM) return r < 110 ? 6 : 8;
  if (design == RAINFALL) return r < 110 ? 16 : 24;
  return 0;
}

static int battery;

static int32_t angle(int minute) { return ((minute + 2160) % 1440) * TRIG_MAX_ANGLE / 1440; }

static bool daytime(int minute) {
  return rise < sunset ? minute >= rise && minute < sunset : minute >= rise || minute < sunset;
}

static GPoint point(GPoint center, int radius, int minute) {
  int32_t a = angle(minute);
  return GPoint(center.x + radius * sin_lookup(a) / TRIG_MAX_RATIO,
                center.y - radius * cos_lookup(a) / TRIG_MAX_RATIO);
}

#include "dial_graphics.h"

static void arc(GContext *ctx, GRect box, int width, int from, int to, GColor color) {
  int32_t a = angle(from), b = angle(to);
  if (drawing_arcs) {
    int outer = box.size.w / 2;
    GPoint c = grect_center_point(&box);
    if (b < a || to - from == 1440) b += TRIG_MAX_ANGLE;
    if (a == b) return;
    fctx_set_fill_color(&vector, color);
    fctx_begin_fill(&vector);
    fctx_draw_arc(&vector, FPointI(c.x, c.y), INT_TO_FIXED(outer - width), INT_TO_FIXED(outer), a, b);
    fctx_end_fill(&vector);
    return;
  }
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

static GFont zoom_font;
static GPoint hand_point(GPoint center, int radius, int32_t a) {
  int x = radius * sin_lookup(a), y = radius * cos_lookup(a);
  int half = TRIG_MAX_RATIO / 2;
  return GPoint(center.x + (x + (x < 0 ? -half : half)) / TRIG_MAX_RATIO,
                center.y - (y + (y < 0 ? -half : half)) / TRIG_MAX_RATIO);
}

// The 24-hour hand moves only 0.038 pixels per second even at 4x.
// Retain fractional coverage across the edge of each stroke.
static uint8_t blend(uint8_t bg, uint8_t fg, int coverage) {
  if (coverage >= 256) return fg;
  if (coverage <= 0) return bg;
  uint8_t result = 0xc0;
  for (int shift = 0; shift <= 4; shift += 2) {
    int b = (bg >> shift) & 3, f = (fg >> shift) & 3;
    result |= ((b * (256 - coverage) + f * coverage + 128) >> 8) << shift;
  }
  return result;
}

static void hand_stroke(GContext *ctx, GPoint origin, int r, int minute, int32_t a, int scale, bool tip) {
  int reach = scale * (r - (full_dial() ? rim_width(r) + 11 : 18));
  int length = scale * (r + 3);
  int dx = sin_lookup(a), dy = -cos_lookup(a);
  int from = tip ? reach - 1 : -13 * scale, to = tip ? length : reach;
  int size = 2 * r;
  int normal = abs((r - origin.x) * dy - (r - origin.y) * dx) / TRIG_MAX_RATIO;
  int radial = ((r - origin.x) * dx + (r - origin.y) * dy) / TRIG_MAX_RATIO;
  if (normal > r + 44 || radial < from - r - 2 || radial > to + r + 2) return;
  GBitmap *fb = graphics_capture_frame_buffer(ctx);
  if (!fb) return;
  uint8_t ink = black_hand ? (tip && !daytime(minute) ? GColorWhite.argb : GColorBlack.argb) : GColorRed.argb;
  // Limit scan lines to the projected stroke and its antialiased border.
  int pad = tip ? 2 : (black_hand ? 5 : 3) * scale + 2;
  int y0 = origin.y + (dy < 0 ? to : from) * dy / TRIG_MAX_RATIO - pad;
  int y1 = origin.y + (dy < 0 ? from : to) * dy / TRIG_MAX_RATIO + pad;
  if (y0 < 0) y0 = 0;
  if (y1 >= size) y1 = size - 1;
  for (int y = y0; y <= y1; ++y) {
    GBitmapDataRowInfo row = gbitmap_get_data_row_info(fb, y);
    int start = row.min_x, end = row.max_x;
    // Restrict work to a narrow strip around the shaft on steep diagonals.
    if (abs(dy) > TRIG_MAX_RATIO / 2) {
      int mid = origin.x + (y - origin.y) * dx / dy;
      if (start < mid - 2 * pad) start = mid - 2 * pad;
      if (end > mid + 2 * pad) end = mid + 2 * pad;
    }
    for (int x = start; x <= end; ++x) {
      int along = ((x - origin.x) * dx + (y - origin.y) * dy) / TRIG_MAX_RATIO;
      if (along < from || along > to) continue;
      int d = abs((x - origin.x) * dy - (y - origin.y) * dx) / 256;
      if (d > 6 * scale * 256) continue;
      int half = scale * 384;
      if (tip)
        half = scale == 1 ? 128 : 384;
      else if (black_hand) {
        int taper = along < 0 ? (13 * scale + along) * 896 / (13 * scale) : (reach - along) * 896 / reach;
        half = scale * (128 + taper);
      }
      uint8_t pixel = row.data[x];
      if (!tip && (black_hand || along < reach - 3 * scale))
        pixel = blend(pixel, GColorWhite.argb, half + scale * 256 + 128 - d);
      row.data[x] = blend(pixel, ink, half + 128 - d);
    }
  }
  graphics_release_frame_buffer(ctx, fb);
}

static void center_pin(GContext *ctx, GPoint center, int scale) {
  graphics_context_set_fill_color(ctx, black_hand ? GColorBlack : GColorRed);
  graphics_fill_circle(ctx, center, (black_hand ? 5 : 3) * scale);
  GRect pin = GRect(center.x - 9 * scale, center.y - 9 * scale, 18 * scale, 18 * scale);
  graphics_context_set_stroke_width(ctx, 2 * scale);
  graphics_context_set_stroke_color(ctx, GColorLightGray);
  graphics_draw_circle(ctx, center, 9 * scale);
  graphics_context_set_stroke_color(ctx, battery <= 20 ? GColorRed : GColorDarkGreen);
  if (battery) graphics_draw_arc(ctx, pin, GOvalScaleModeFitCircle, 0, TRIG_MAX_ANGLE * battery / 100);
}

// Convert each event separately so the arc follows local wall time across DST.
static int lunar_minute(int32_t minutes) {
  time_t t = minutes * 60;
  struct tm *event = localtime(&t);
  return event->tm_hour * 60 + event->tm_min;
}

static void update_moon(int32_t now) {
  moon_index = moon_enabled ? lunar_interval(&moon, now) : -1;
  if (moon_index < 0) return;
  int i = moon_index;
  moon_up = lunar_minute(moon.rise[i]);
  moon_down = lunar_minute(moon.set[i]);
  // A multi-day polar interval has no two distinct endpoints on a 24h dial.
  moon_polar = moon.set[i] - moon.rise[i] >= 1440 || moon.rise[i] - now >= 1440;
  moon_above = moon.rise[i] <= now;
}

// Slice the illuminated hemisphere into horizontal scan lines. Waxing lights
// the right limb, waning the left. A dark outline works on daylight and rain.
static void moon_disc(GContext *ctx, GPoint p, int radius, int phase) {
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_circle(ctx, p, radius + 1);
  int cosine = cos_lookup(phase * TRIG_MAX_ANGLE / 360);
  graphics_context_set_stroke_width(ctx, 1);
  graphics_context_set_stroke_color(ctx, GColorWhite);
  for (int y = -radius; y <= radius; y++) {
    int x = radius;
    while (x * x + y * y > radius * radius) x--;
    int edge = x * cosine / TRIG_MAX_RATIO;
    if (edge == x && cosine > 0) continue;
    int from = phase < 180 ? edge : -x;
    int to = phase < 180 ? x : -edge;
    graphics_draw_line(ctx, GPoint(p.x + from, p.y + y), GPoint(p.x + to, p.y + y));
  }
  graphics_context_set_stroke_color(ctx, GColorFromHEX(0xAAAAFF));
  graphics_draw_circle(ctx, p, radius);
}

static void lunar_rim(GContext *ctx, GRect bounds, GPoint center, int r, int scale) {
  if (moon_index < 0 || (moon_polar && !moon_above)) return;
  int span = moon_polar ? 1440 : (moon_down - moon_up + 1440) % 1440;
  int start = moon_polar ? 0 : moon_up;
  GRect edge = grect_inset(bounds, GEdgeInsets(-3 * scale));
  arc(ctx, edge, 6 * scale, start, start + span, GColorDarkGray);
  arc(ctx, edge, 5 * scale, start, start + span, GColorFromHEX(0xAAAAFF));
  int size = r < 110 ? 4 : 5;
  int distance = full_dial() ? r - size - 3 : r - 26;
  moon_disc(ctx, point(center, distance * scale, start + span / 2), size * scale, moon.phase);
}

static void backdrop(GContext *ctx, GRect bounds, GPoint center, int r, bool with_details, int scale) {
  if (restore_background(ctx, center, scale, with_details)) return;
  drawing_arcs = fctx_init_context(&vector, ctx);
  // The radial rasterizer leaves a fringe inside the round display mask.
  // Bleed edge arcs outwards without shifting their inner boundary.
  const int bleed = 3;
  GRect edge = grect_inset(bounds, GEdgeInsets(-bleed * scale));
  int width = (full_dial() ? r : 38) + bleed;
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_circle(ctx, center, r * scale);
  arc(ctx, edge, width * scale, sunset, rise, GColorBlack);
  int night = (rise - sunset + 1440) % 1440;
  int twilight = forecast.twilight < night / 2 ? forecast.twilight : night / 2;
  arc(ctx, edge, width * scale, rise - twilight, rise, GColorDarkGray);
  arc(ctx, edge, width * scale, sunset, sunset + twilight, GColorDarkGray);

  int rim = rim_width(r);
  if (rim) {
    const GColor blues[] = {GColorClear,      GColorCeleste,  GColorElectricBlue,
                            GColorPictonBlue, GColorBlueMoon, GColorCobaltBlue};
    for (int i = 0; i < 96; i++) {
      int value = (forecast.levels[i / 8] >> ((i % 8) * 4)) & 15;
      if (!value) continue;
      int start = i * 15;
      int thickness = design == RIM ? rim : 1 + (value * (rim - 1) + 7) / 15;
      // Preserve the probability palette. Separate light showers from steady rain.
      int shade = design == RIM ? value
                  : value <= 2  ? 1
                  : value <= 4  ? 2
                  : value <= 7  ? 3
                  : value <= 11 ? 4
                                : 5;
      GColor color = blues[shade > 5 ? 5 : shade];
      while (i < 95) {
        int next = i + 1;
        if (((forecast.levels[next / 8] >> ((next % 8) * 4)) & 15) != (uint32_t)value) break;
        i++;
      }
      arc(ctx, edge, (thickness + bleed) * scale, start, (i + 1) * 15, color);
    }
  } else if (overlay) {
    GRect band = design == FULL ? bounds : grect_inset(bounds, GEdgeInsets(33 * scale));
    for (int h = 0; h < 24; h++) {
      int value = (forecast.levels[h / 8] >> (4 * (h % 8))) & 15;
      if (!value) continue;
      int from = h * 60;
      if (design == TIDES) {
        // Keep room for the high/low labels on the 180px dial.
        int thickness = with_details && r < 110 ? 1 + value / 3 : value + 2;
        arc(ctx, band, thickness * scale, from, from + 60,
            daytime(from) ? GColorPictonBlue : GColorOxfordBlue);
      } else {
        GColor blue = value == 1 ? GColorCeleste : value == 2 ? GColorPictonBlue : GColorBlueMoon;
        // Leave the outer edge of the full dial clear for daylight and twilight.
        GRect rain = design == FULL ? grect_inset(band, GEdgeInsets(14 * scale)) : band;
        // A single arc avoids fine seams between equal adjacent hours.
        while (h < 23) {
          int next = h + 1;
          int level = (forecast.levels[next / 8] >> (4 * (next % 8))) & 15;
          if (level != value) break;
          h++;
        }
        arc(ctx, rain, (design == FULL ? r - 14 : 10) * scale, from, (h + 1) * 60, blue);
      }
    }
  }

  lunar_rim(ctx, bounds, center, r, scale);
  if (drawing_arcs) fctx_deinit_context(&vector);
  drawing_arcs = false;
  background = frame_cache_create(ctx, 12000);
}

static void dial(GContext *ctx, GRect bounds, GPoint center, int r, int minute, bool with_details, int scale,
                 int32_t a) {
  bool zoom = scale > 1;
  int rim = rim_width(r);
  backdrop(ctx, bounds, center, r, with_details, scale);
  // Draw the thicker hand behind the hour labels so it never erases a numeral.
  hand_stroke(ctx, center, r, minute, a, scale, false);
  if (!zoom) center_pin(ctx, center, scale);
  GFont small = fonts_get_system_font(FONT_KEY_GOTHIC_14);
  for (int m = 0; m < 1440; m += design == FULL ? 60 : 15) {
    // Only draw marks in the visible sector of the magnified dial.
    if (zoom && abs((m - minute + 2160) % 1440 - 720) > 150) continue;
    bool major = m % 360 == 0;
    int outer = r - (full_dial() ? rim + 1 : 18);
    int len = design >= RIM    ? (major         ? 10
                                  : m % 60 == 0 ? 6
                                  : m % 30 == 0 ? 4
                                                : 2)
              : design == FULL ? (major          ? 12
                                  : m % 180 == 0 ? 8
                                                 : 5)
                               : (m % 60 == 0   ? 14
                                  : m % 30 == 0 ? 10
                                                : 5);
    if (!zoom && !full_dial()) {
      outer -= 3;
      len -= 3;
    }
    GColor fg = daytime(m) ? GColorBlack : GColorWhite;
    GColor bg = daytime(m) ? GColorWhite : GColorBlack;
    graphics_context_set_stroke_color(ctx, fg);
    graphics_context_set_stroke_width(ctx, (full_dial() && major ? 2 : 1) * scale);
    if (zoom || !fine_marker(ctx, center, outer, len, m, fg))
      graphics_draw_line(ctx, point(center, outer * scale, m), point(center, (outer - len) * scale, m));
    if (m % 60) continue;
    int hour = m / 60;
    char label[12];
    snprintf(label, sizeof label, "%d", use12 ? (hour + 11) % 12 + 1 : hour);
    int inset = full_dial() ? rim + (r < 110 ? 17 : 19) : 11;
    if (zoom) inset = full_dial() ? rim + (major ? 22 : 19) : 10;
    GPoint p = point(center, (r - inset) * scale, m);
    if (zoom) {
      if (p.x < -44 || p.x > 2 * r + 44 || p.y < -37 || p.y > 2 * r + 37) continue;
      if (vector_label(ctx, p, label, fg, bg, 52)) continue;
      if (!zoom_font) zoom_font = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_ZOOM_DIGITS_52));
      for (int dx = -2; dx <= 2; dx += 2)
        for (int dy = -2; dy <= 2; dy += 2)
          if (dx || dy) text(ctx, label, zoom_font, GRect(p.x - 44 + dx, p.y - 31 + dy, 88, 68), bg);
      text(ctx, label, zoom_font, GRect(p.x - 44, p.y - 31, 88, 68), fg);
      continue;
    }
    // Keep the two-digit hours separated across the narrowest rainfall dial.
    int em = r < 110 ? (rim >= 16 ? 13 : 14) : 16;
    if (vector_label(ctx, p, label, fg, bg, em)) continue;
    GFont font = !full_dial()
                     ? small
                     : fonts_get_system_font(major ? FONT_KEY_GOTHIC_14_BOLD : FONT_KEY_FONT_FALLBACK);
    for (int dx = -1; dx <= 1; dx++) {
      for (int dy = -1; dy <= 1; dy++) {
        if (dx || dy) text(ctx, label, font, GRect(p.x - 11 + dx, p.y - 9 + dy, 22, 18), bg);
      }
    }
    text(ctx, label, font, GRect(p.x - 11, p.y - 9, 22, 18), fg);
  }
  if (full_dial()) hand_stroke(ctx, center, r, minute, a, scale, true);
  if (!zoom && !full_dial() && !with_details) {
    int offset = (r - 48) * 2 / 3;
    text(ctx, "AM", small, GRect(center.x - offset - 12, center.y - 8, 24, 18), GColorDarkGray);
    text(ctx, "PM", small, GRect(center.x + offset - 12, center.y - 8, 24, 18), GColorDarkGray);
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
    } else
      value = value * 10 + *list - '0';
    list++;
  }
  return value >= now ? value : -1;
}

// A one-pixel outline keeps the dial visible behind the wrist-flick labels.
static void detail_label(GContext *ctx, const char *label, GFont font, int x, int y, GColor ink) {
  GColor outline = gcolor_equal(ink, GColorWhite) ? GColorBlack : GColorWhite;
  for (int dx = -1; dx <= 1; dx++) {
    for (int dy = -1; dy <= 1; dy++) {
      if (dx || dy) text(ctx, label, font, GRect(x - 60 + dx, y + dy, 120, 34), outline);
    }
  }
  text(ctx, label, font, GRect(x - 60, y, 120, 34), ink);
}

static void lunar_times(GContext *ctx, GPoint center, int y, GFont font) {
  if (moon_polar) {
    detail_label(ctx, moon_above ? "Moon up" : "Moon down", font, center.x, y, GColorBlack);
    return;
  }
  GColor ink = GColorFromHEX(0xAAAAFF);
  for (int i = 0; i < 2; i++) {
    int m = i ? moon_down : moon_up;
    int x = center.x + (i ? 1 : -1) * (center.x < 110 ? 21 : 25);
    char value[16];
    snprintf(value, sizeof value, "%02d:%02d", m / 60, m % 60);
    detail_label(ctx, value, font, x + 4, y, ink);
    int tip = y + (i ? 12 : 5), sign = i ? -1 : 1;
    int ax = x - 15;
    for (int outline = 1; outline >= 0; outline--) {
      graphics_context_set_stroke_width(ctx, outline ? 3 : 1);
      graphics_context_set_stroke_color(ctx, outline ? GColorBlack : ink);
      GPoint end = GPoint(ax, tip);
      graphics_draw_line(ctx, end, GPoint(ax, tip + sign * 7));
      graphics_draw_line(ctx, end, GPoint(ax - 2, tip + sign * 2));
      graphics_draw_line(ctx, end, GPoint(ax + 2, tip + sign * 2));
    }
  }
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
  detail_label(ctx, line, small, x - (compact ? 27 : 44), y - 9, lower);
  bool extra = stale || (design == TIDES && overlay);
  if (moon_index >= 0) {
    int lunar_y = quiet && !extra ? y - (compact ? 49 : 65) : y + (compact ? 26 : 42);
    lunar_times(ctx, center, lunar_y, small);
  }
  int extra_y = (quiet || moon_index >= 0) ? y - (compact ? 49 : 65) : y + (compact ? (stale ? 26 : 23) : 42);
  if (stale) {
    detail_label(ctx, "Check Settings", small, x, extra_y, (quiet || moon_index >= 0) ? GColorBlack : lower);
  } else if (design == TIDES && overlay) {
    int now = local->tm_hour * 60 + local->tm_min;
    for (int i = 0; i < 2; i++) {
      int t = next_event(i ? forecast.lows : forecast.highs, now);
      if (t < 0) continue;
      snprintf(line, sizeof line, "%s %02d:%02d%s", i ? "L" : "H", t / 60 % 24, t % 60, t >= 1440 ? "+" : "");
      detail_label(ctx, line, small, x + (i ? 1 : -1) * (compact ? 25 : 32), extra_y, GColorBlack);
    }
  }
}

static time_t zoom_anchor;
static int32_t zoom_angle;
static AppTimer *sweep_timer;
static bool in_focus = true;

static void sweep(void *unused) {
  sweep_timer = NULL;
  layer_mark_dirty(canvas);
}

static void draw(Layer *layer, GContext *ctx) {
  GRect bounds = layer_get_bounds(layer);
  GPoint center = grect_center_point(&bounds);
  time_t now = time(NULL);
  update_moon(now / 60);
  struct tm synced = *localtime(&forecast.synced);
  struct tm *local = localtime(&now);
  bool stale = !DEMO && (!forecast.synced || now < forecast.synced || now - forecast.synced >= 6 * 3600 ||
                         synced.tm_yday != local->tm_yday);
  int minute = local->tm_hour * 60 + local->tm_min;
  bool zoom = (detail_mode == TAP_ZOOM || detail_mode == LIGHT_ZOOM) && details_visible;
  if (sweep_timer) app_timer_cancel(sweep_timer);
  int interval = zoom ? 1 : 15;
  int delay = interval - local->tm_sec % interval;
  // The minute tick already owns the next minute boundary.
  sweep_timer = in_focus && local->tm_sec + delay < 60 ? app_timer_register(delay * 1000, sweep, NULL) : NULL;
  int seconds = minute * 60 + local->tm_sec;
  int32_t a = ((int64_t)((seconds + 43200) % 86400) * TRIG_MAX_ANGLE + 43200) / 86400;
  int r = center.x;
  if (zoom) {
    // Anchor the viewport when zoom opens so the hand moves against fixed ticks.
    if (!zoom_anchor || now < zoom_anchor || now - zoom_anchor >= 300) {
      zoom_anchor = now;
      zoom_angle = a;
    }
    int scale = 4;
    GPoint offset = hand_point(GPoint(0, 0), 3 * r - 4, zoom_angle);
    GPoint origin = GPoint(center.x - offset.x, center.y - offset.y);
    GRect large = GRect(origin.x - scale * r, origin.y - scale * r, 2 * scale * r, 2 * scale * r);
    dial(ctx, large, origin, r, minute, false, scale, a);
    return;
  }
  zoom_anchor = 0;
  dial(ctx, bounds, center, r, minute, details_visible, 1, a);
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
    if (details_visible && moon_index >= 0 && (stale || (design == TIDES && overlay))) {
      offset = center.x < 110 ? 28 : 44;
      south = 0;
    }
    icon.origin = GPoint(center.x + offset - icon.size.w / 2, center.y + south - icon.size.h / 2);
    graphics_context_set_compositing_mode(ctx, GCompOpSet);
    graphics_draw_bitmap_in_rect(ctx, quiet_mouse, icon);
  }
  if (stale && !details_visible) {
    GPoint p = GPoint(center.x, center.y + (quiet ? -24 : 24));
    graphics_context_set_fill_color(ctx, GColorOrange);
    graphics_fill_circle(ctx, p, 7);
    text(ctx, "!", fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD), GRect(p.x - 6, p.y - 9, 12, 18),
         GColorBlack);
  }
  if (details_visible) details(ctx, center, local, stale, quiet);
}

static void hide_details(void *unused) {
  detail_timer = NULL;
  details_visible = false;
  layer_mark_dirty(canvas);
}

static void expire_hint(void *unused) {
  hint_expired = true;
  hide_details(NULL);
}

static void show_hint(void) {
  if (hint_expired || details_visible) return;
  details_visible = true;
  if (hint_limit) detail_timer = app_timer_register(hint_limit * 1000, expire_hint, NULL);
  layer_mark_dirty(canvas);
}

static void tap(AccelAxisType axis, int32_t direction) {
  if (detail_mode != FLICK && detail_mode != TAP_ZOOM) return;
  if (detail_timer) {
    app_timer_cancel(detail_timer);
    hide_details(NULL);
    return;
  }
  detail_timer = app_timer_register(hint_limit ? hint_limit * 1000 : 6000, hide_details, NULL);
  details_visible = detail_timer != NULL;
  layer_mark_dirty(canvas);
}

static void motion(AccelData *samples, uint32_t count) {
  if (detail_mode == TAP_ZOOM) {
    for (uint32_t i = 0; i < count; ++i) {
      AccelData *a = &samples[i];
      if (knock_sample(&knock, a->x, a->y, a->z, a->did_vibrate)) tap(ACCEL_AXIS_Z, 1);
    }
    return;
  }
  if (detail_mode != HOLD) return;
  // Count samples at 10 Hz. Wall-clock timestamps can jump between batches.
  for (uint32_t i = 0; i < count; ++i) {
    AccelData *a = &samples[i];
    tilt_update(&tilt, a->x, a->y, a->z, a->did_vibrate, hint_delay);
  }
  if (tilt.visible) {
    show_hint();
  } else if (details_visible || hint_expired) {
    if (detail_timer) app_timer_cancel(detail_timer);
    hint_expired = false;
    hide_details(NULL);
  }
}

#ifdef PBL_PLATFORM_GABBRO
static void reveal_if_lit(void *unused) {
  detail_timer = NULL;
  if ((detail_mode != BACKLIGHT && detail_mode != LIGHT_ZOOM) || !light_is_on()) return;
  show_hint();
}

static void backlight_changed(bool on) {
  if (detail_mode != BACKLIGHT && detail_mode != LIGHT_ZOOM) return;
  if (on) {
    if (!detail_timer && !details_visible && !hint_expired) {
      if (hint_delay)
        detail_timer = app_timer_register(hint_delay * 100, reveal_if_lit, NULL);
      else
        show_hint();
    }
  } else {
    hint_expired = false;
    if (detail_timer) app_timer_cancel(detail_timer);
    hide_details(NULL);
  }
}
#endif

static void stop_gesture(void) {
#ifdef PBL_PLATFORM_GABBRO
  if (detail_mode == BACKLIGHT || detail_mode == LIGHT_ZOOM) backlight_service_unsubscribe();
#endif
  if (detail_mode == HOLD || detail_mode == TAP_ZOOM) accel_data_service_unsubscribe();
  if (detail_mode == FLICK) accel_tap_service_unsubscribe();
  if (detail_timer) app_timer_cancel(detail_timer);
  detail_timer = NULL;
  hint_expired = false;
  tilt = (Tilt){0};
  details_visible = false;
}

static void start_gesture(int mode) {
  detail_mode = mode;
  if (mode == DETAILS_OFF) return;
#ifdef PBL_PLATFORM_GABBRO
  if (mode == BACKLIGHT || mode == LIGHT_ZOOM) {
    backlight_service_subscribe(backlight_changed);
    if (light_is_on()) backlight_changed(true);
    return;
  }
#endif
  if (mode == TAP_ZOOM) {
    knock = (Knock){0};
    accel_data_service_subscribe(5, motion);
    accel_service_set_sampling_rate(ACCEL_SAMPLING_50HZ);
  } else if (mode == HOLD) {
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
  invalidate_background();
  Tuple *style = GET(BLACK_HAND);
  if (style && (!persist_exists(BLACK_HAND) || black_hand != (style->value->int32 != 0))) {
    black_hand = style->value->int32 != 0;
    if (!DEMO) persist_write_bool(BLACK_HAND, black_hand);
    layer_mark_dirty(canvas);
  }
  if (DEMO) return;
  Tuple *enabled = GET(MOON);
  if (enabled && moon_enabled != (enabled->value->int32 != 0)) {
    moon_enabled = enabled->value->int32 != 0;
    persist_write_bool(MOON_ENABLED, moon_enabled);
    if (!moon_enabled) {
      moon = (LunarCache){0};
      persist_delete(MOON_CACHE);
    }
  }
  Tuple *epoch = GET(MOON_EPOCH), *phase = GET(MOON_PHASE);
  if (moon_enabled && epoch && phase) {
    Tuple *up[] = {GET(MOON_RISE0), GET(MOON_RISE1), GET(MOON_RISE2)};
    Tuple *down[] = {GET(MOON_SET0), GET(MOON_SET1), GET(MOON_SET2)};
    moon = (LunarCache){.epoch = epoch->value->int32, .phase = phase->value->int32};
    for (int i = 0; i < 3 && up[i] && down[i]; i++) {
      moon.rise[i] = up[i]->value->int32;
      moon.set[i] = down[i]->value->int32;
    }
    persist_write_data(MOON_CACHE, &moon, sizeof moon);
    layer_mark_dirty(canvas);
    return;
  }
  Tuple *gesture = GET(TILT), *delay = GET(HINT_DELAY), *limit = GET(HINT_LIMIT);
  int mode = gesture ? gesture->value->int32 : detail_mode;
#ifndef PBL_PLATFORM_GABBRO
  if (mode == BACKLIGHT) mode = HOLD;
  if (mode == LIGHT_ZOOM) mode = TAP_ZOOM;
#endif
  if (mode < FLICK || mode > LIGHT_ZOOM) mode = detail_mode;
  int ticks = delay ? delay->value->int32 : hint_delay;
  int seconds = limit ? limit->value->int32 : hint_limit;
  if (ticks < 0 || ticks > 50) ticks = hint_delay;
  if (seconds < 0 || seconds > 15) seconds = hint_limit;
  if (mode != detail_mode || ticks != hint_delay || seconds != hint_limit) {
    stop_gesture();
    hint_delay = ticks;
    hint_limit = seconds;
    persist_write_int(HINT_DELAY, ticks);
    persist_write_int(HINT_LIMIT, seconds);
    persist_write_int(DETAIL_MODE, mode);
    start_gesture(mode);
    layer_mark_dirty(canvas);
  }
  if (GET(PREVIEW_ZOOM) && detail_mode == TAP_ZOOM && !details_visible) {
    tap(ACCEL_AXIS_X, 1);
  }
  bool save_forecast = false;
  Tuple *choice = GET(DESIGN);
  if (choice) {
    int selected = choice->value->int32;
    if (selected < FULL || selected > RAINFALL) return;
    if (selected != design) {
      // Preserve daylight, but don't decode probability as tide height or vice versa.
      forecast = (Forecast){.twilight = forecast.twilight};
      save_forecast = true;
      design = selected;
      persist_write_int(FACE, design);
    }
  }
  Tuple *format = GET(USE_12H), *show = GET(SHOW_OVERLAY);
  if (format && use12 != (format->value->int32 != 0))
    persist_write_bool(USE_12H, use12 = format->value->int32 != 0);
  if (show && overlay != (show->value->int32 != 0))
    persist_write_bool(OVERLAY, overlay = show->value->int32 != 0);
  Tuple *sr = GET(SUNRISE), *ss = GET(SUNSET), *tw = GET(TWILIGHT);
  if (sr && ss && tw) {
    if (rise != sr->value->int32) persist_write_int(RISE, rise = sr->value->int32);
    if (sunset != ss->value->int32) persist_write_int(SET, sunset = ss->value->int32);
    save_forecast |= forecast.twilight != tw->value->int32;
    forecast.twilight = tw->value->int32;
  }
  Tuple *levels[] = {GET(LEVELS_0), GET(LEVELS_1), GET(LEVELS_2),  GET(LEVELS_3),
                     GET(LEVELS_4), GET(LEVELS_5), GET(LEVELS_6),  GET(LEVELS_7),
                     GET(LEVELS_8), GET(LEVELS_9), GET(LEVELS_10), GET(LEVELS_11)};
  int count = design >= RIM ? 12 : 3;
  bool complete = true;
  for (int i = 0; i < count; i++)
    if (!levels[i]) complete = false;
  if (complete) {
    for (int i = 0; i < count; i++) forecast.levels[i] = levels[i]->value->uint32;
    Tuple *hi = GET(HIGH), *lo = GET(LOW);
    if (hi && lo) {
      snprintf(forecast.highs, sizeof forecast.highs, "%s", hi->value->cstring);
      snprintf(forecast.lows, sizeof forecast.lows, "%s", lo->value->cstring);
    }
    forecast.synced = time(NULL);
  }
  if (complete || save_forecast) persist_write_data(FORECAST, &forecast, sizeof forecast);
  layer_mark_dirty(canvas);
}

static void tick(struct tm *local, TimeUnits changed) {
  time_t now = time(NULL);
  struct tm clock = *local;
  bool previous_day = localtime(&forecast.synced)->tm_yday != clock.tm_yday;
  if (!DEMO && !clock.tm_min &&
      (clock.tm_hour % 3 == 0 || previous_day || !forecast.synced || now < forecast.synced ||
       now - forecast.synced >= 3 * 3600)) {
    DictionaryIterator *out;
    if (app_message_outbox_begin(&out) == APP_MSG_OK) {
      dict_write_uint8(out, MESSAGE_KEY_KEY_REFRESH, 1);
      app_message_outbox_send();
    }
  }
  layer_mark_dirty(canvas);
}

static void focus_changed(bool focused) {
  in_focus = focused;
  if (focused)
    layer_mark_dirty(canvas);
  else if (sweep_timer) {
    app_timer_cancel(sweep_timer);
    sweep_timer = NULL;
  }
}

int main(void) {
  if (!DEMO && persist_exists(FACE)) design = persist_read_int(FACE);
  black_hand = !DEMO && persist_exists(BLACK_HAND) ? persist_read_bool(BLACK_HAND) : !full_dial();
  if (persist_exists(RISE)) rise = persist_read_int(RISE);
  if (persist_exists(SET)) sunset = persist_read_int(SET);
  if (persist_exists(USE_12H)) use12 = persist_read_bool(USE_12H);
  if (persist_exists(OVERLAY)) overlay = persist_read_bool(OVERLAY);
  persist_read_data(FORECAST, &forecast, sizeof forecast);
  if (!DEMO && persist_exists(MOON_ENABLED)) moon_enabled = persist_read_bool(MOON_ENABLED);
  if (moon_enabled) persist_read_data(MOON_CACHE, &moon, sizeof moon);
  if (DEMO) {
    time_t now = time(NULL);
    struct tm *local = localtime(&now);
    int32_t midnight = now / 60 - local->tm_hour * 60 - local->tm_min;
    moon = (LunarCache){.epoch = midnight - 1440,
                        .phase = 132,
                        .rise = {midnight - 520, midnight + 920},
                        .set = {midnight + 280, midnight + 1720}};
    rise = 484;
    sunset = 953;
    use12 = !full_dial();
    overlay = true;
    forecast =
        (Forecast){.twilight = 40, .synced = time(NULL), .highs = "312,1050,1815", .lows = "684,1426,2165"};
    uint32_t rain[] = {0x00122300, 0x23321000, 0x00000112};
    uint32_t tide[] = {0xADEFDB74, 0x74211247, 0x1247ADEF};
    if (design >= RIM) {
      uint32_t chance[] = {0,          0x45543210, 0x00000123, 0,          0,          0x32100000,
                           0x45555543, 0x12334444, 0x00000111, 0x32100000, 0x00000123, 0};
      uint32_t amount[] = {0,          0x8BA43210, 0x00000135, 0,          0,          0x32100000,
                           0x8CFEB653, 0x23465769, 0x00000111, 0x42100000, 0x00000123, 0};
      memcpy(forecast.levels, design == RIM ? chance : amount, sizeof amount);
    } else
      memcpy(forecast.levels, design == TIDES ? tide : rain, sizeof rain);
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
  if (!DEMO && persist_exists(HINT_DELAY)) hint_delay = persist_read_int(HINT_DELAY);
  if (!DEMO && persist_exists(HINT_LIMIT)) hint_limit = persist_read_int(HINT_LIMIT);
  start_gesture(initial_mode());
  app_event_loop();
  stop_gesture();
  battery_state_service_unsubscribe();
  tick_timer_service_unsubscribe();
  app_focus_service_unsubscribe();
  if (sweep_timer) app_timer_cancel(sweep_timer);
  invalidate_background();
  if (digits) ffont_destroy(digits);
  if (zoom_font) fonts_unload_custom_font(zoom_font);
  if (quiet_mouse) gbitmap_destroy(quiet_mouse);
  layer_destroy(canvas);
  window_destroy(window);
}
