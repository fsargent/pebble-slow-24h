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
  DETAIL_MODE = 25,
  HINT_DELAY = 26,
  HINT_LIMIT = 27,
  MOON_DISPLAY = 28,
  MOON_CACHE = 29,
  ENABLE_TAP_ZOOM = 30,
  ZOOM_LIMIT = 31,
  HAND_SETTINGS = 35,
  TICKS_OUTSIDE = 36,
  DIAL_COLORS = 34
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
enum { FLICK = 0, HOLD = 1, BACKLIGHT = 2, DETAILS_OFF = 3, LEGACY_TAP_ZOOM = 4, LIGHT_ZOOM = 5 };
static int detail_mode;
static bool tap_zoom;
static int zoom_limit = 6;
static AppTimer *zoom_timer;
static uint8_t tilt_phase;
static int hint_delay = 10, hint_limit;  // tenths of a second, seconds (0 = automatic)
static bool hint_expired;
static bool details_visible;
static Forecast forecast;
static LunarCache moon;
// Values 0 and 1 are also the original persisted off/on settings.
enum { MOON_OFF, MOON_OUTER, MOON_INNER, MOON_CENTRE };
static int moon_mode = MOON_OUTER;
static bool moon_polar, moon_above;
static int32_t moon_angle;
static int moon_index = -1, moon_up, moon_down;
static int rise = 330, sunset = 1155;
// Packed dial settings shared with the companion. Bit 4 distinguishes
// independent controls from the original preset numbers.
enum { OUTER = 1, BARS = 2, WHITE_CENTER = 4, TIDE_FLAG = 8, LAYOUT = 16 };
static int design = DEFAULT_DESIGN;
static bool use12, overlay = true, ticks_outside;

typedef struct {
  uint16_t city;
  uint8_t style;  // Pebble RGB in bits 0–5, tapered hand in bit 6.
  char label[5];
} Hand;
enum { THICK = 64, HAND_COUNT = 6, RECORD_SIZE = 10 };
static Hand hands[HAND_COUNT] = {{.style = 48}};

static GColor hand_color(const Hand *hand) {
  return (GColor){.argb = 0xc0 | hand->style};
}

static void receive_hands(const Tuple *tuple) {
  if (!tuple || tuple->type != TUPLE_CSTRING || tuple->length < RECORD_SIZE + 1 ||
      tuple->length > HAND_COUNT * RECORD_SIZE + 1 || (tuple->length - 1) % RECORD_SIZE) return;
  Hand next[HAND_COUNT] = {0};
  for (int i = 0; i < (tuple->length - 1) / RECORD_SIZE; i++) {
    const char *row = tuple->value->cstring + i * RECORD_SIZE;
    for (int j = 0; j < 6; j++) if (row[j] < '0' || row[j] > '9') return;
    next[i].city = (row[0] - '0') * 100 + (row[1] - '0') * 10 + row[2] - '0';
    int style = (row[3] - '0') * 100 + (row[4] - '0') * 10 + row[5] - '0';
    if (style > 127 || (i == 0) != (next[i].city == 0)) return;
    next[i].style = style;
    for (int j = 0; j < 4 && row[6+j] != '-'; j++) {
      if (row[6+j] < 'A' || row[6+j] > 'Z') return;
      next[i].label[j] = row[6+j];
    }
  }
  if (!memcmp(next, hands, sizeof hands)) return;
  memcpy(hands, next, sizeof hands);
  if (!DEMO) persist_write_data(HAND_SETTINGS, hands, sizeof hands);
  layer_mark_dirty(canvas);
}
static bool tides = (DEFAULT_DESIGN & TIDE_FLAG) != 0;

static bool full_dial(void) { return !(design & WHITE_CENTER); }
static bool outer_forecast(void) { return design & OUTER; }

static int band_depth(int r) {
  return (design & BARS) ? (r < 110 ? 16 : 24) : (r < 110 ? 6 : 8);
}

static int rim_width(int r) { return overlay && outer_forecast() ? band_depth(r) : 0; }

static int battery;

static int32_t angle(int minute) { return ((minute + 2160) % 1440) * TRIG_MAX_ANGLE / 1440; }

static bool daytime(int minute) {
  return rise < sunset ? minute >= rise && minute < sunset : minute >= rise || minute < sunset;
}

// Two six-bit Pebble RGB values. The white centre is independent of both.
static int dial_colors = 63;
static GColor dial_color(int minute) {
  return (GColor){.argb = 0xc0 | ((dial_colors >> (daytime(minute) ? 0 : 6)) & 63)};
}

static GColor contrast(GColor color) {
  int brightness = 299 * color.r + 587 * color.g + 114 * color.b;
  return brightness >= 1500 ? GColorBlack : GColorWhite;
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

static void hand_stroke(GContext *ctx, GPoint origin, int r, int minute, int32_t a, int scale, bool tip, const Hand *hand) {
  bool local = hand == hands, thick = hand->style & THICK;
  int reach = scale * (r - (rim_width(r) + (ticks_outside ? 11 : 18)));
  int length = scale * (r + 3);
  int dx = sin_lookup(a), dy = -cos_lookup(a);
  int from = tip ? reach - 1 : (local ? -13 * scale : 0);
  int to = tip || !local ? length : reach;
  if (!local) reach = length;
  int size = 2 * r;
  int normal = abs((r - origin.x) * dy - (r - origin.y) * dx) / TRIG_MAX_RATIO;
  int radial = ((r - origin.x) * dx + (r - origin.y) * dy) / TRIG_MAX_RATIO;
  if (normal > r + 44 || radial < from - r - 2 || radial > to + r + 2) return;
  GBitmap *fb = graphics_capture_frame_buffer(ctx);
  if (!fb) return;
  GColor color = hand_color(hand);
  GColor surface = dial_color(minute);
  uint8_t ink = tip && gcolor_equal(color, surface) ? contrast(surface).argb : color.argb;
  uint8_t outline = contrast(color).argb;
  // Limit scan lines to the projected stroke and its antialiased border.
  int pad = tip ? 2 : (thick ? 5 : 3) * scale + 2;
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
      int half = scale * (local ? 384 : 192);
      if (tip)
        half = scale == 1 ? 128 : 384;
      else if (thick) {
        int taper = along < 0 ? (13 * scale + along) * 896 / (13 * scale) : (reach - along) * 896 / reach;
        half = scale * (128 + taper);
      }
      uint8_t pixel = row.data[x];
      if (!tip && (local || thick || moon_mode == MOON_CENTRE || gcolor_equal(color, surface) ||
                   (!full_dial() && gcolor_equal(color, GColorWhite))))
        pixel = blend(pixel, outline, half + scale * 256 + 128 - d);
      row.data[x] = blend(pixel, ink, half + 128 - d);
    }
  }
  graphics_release_frame_buffer(ctx, fb);
}

static void center_pin(GContext *ctx, GPoint center, int scale) {
  graphics_context_set_fill_color(ctx, hand_color(hands));
  graphics_fill_circle(ctx, center, (hands[0].style & THICK ? 5 : 3) * scale);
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
  moon_index = moon_mode ? lunar_interval(&moon, now) : -1;
  if (moon_index < 0) return;
  int i = moon_index;
  moon_up = lunar_minute(moon.rise[i]);
  moon_down = lunar_minute(moon.set[i]);
  // A multi-day polar interval has no two distinct endpoints on a 24h dial.
  moon_polar = moon.set[i] - moon.rise[i] >= 1440 || moon.rise[i] - now >= 1440;
  moon_above = moon.rise[i] <= now;
  moon_angle = orbit_angle(&moon, i, now);
}

// Slice the illuminated hemisphere into horizontal scan lines. Waxing lights
// the right limb, waning the left. A dark outline works on daylight and rain.
static void moon_disc(GContext *ctx, GPoint p, int radius, int phase) {
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_circle(ctx, p, radius + 1);
  int cosine = cos_lookup(phase * TRIG_MAX_ANGLE / 360);
  graphics_context_set_stroke_width(ctx, 1);
  graphics_context_set_stroke_color(ctx, moon_above ? GColorWhite : GColorLightGray);
  for (int y = -radius; y <= radius; y++) {
    int x = radius;
    while (x * x + y * y > radius * radius) x--;
    int edge = x * cosine / TRIG_MAX_RATIO;
    if (edge == x && cosine > 0) continue;
    int from = phase < 180 ? edge : -x;
    int to = phase < 180 ? x : -edge;
    graphics_draw_line(ctx, GPoint(p.x + from, p.y + y), GPoint(p.x + to, p.y + y));
  }
  graphics_context_set_stroke_color(ctx, moon_above ? GColorFromHEX(0xAAAAFF) : GColorDarkGray);
  graphics_draw_circle(ctx, p, radius);
}

static int lunar_span(void) {
  if (moon_index < 0 || (moon_polar && !moon_above)) return 0;
  return moon_polar ? 1440 : (moon_down - moon_up + 1440) % 1440;
}

static int daylight_width(int r) {
  return outer_forecast() ? rim_width(r) + (ticks_outside ? 31 : 34) : 38;
}

static int forecast_inset(int r) {
  return full_dial() ? 33 : daylight_width(r) + 2;
}

// Reserve the full forecast depth so the Moon stays put as the weather changes.
static int inner_radius(int r) {
  if (overlay && !outer_forecast()) return r - forecast_inset(r) - band_depth(r) - 1;
  return r - daylight_width(r) - 3;
}

static bool large_moon(void) { return moon_mode == MOON_CENTRE && moon_index >= 0; }

// Half-width of the Moon at a given y, in sixteenths of a pixel.
static int disc_width(int radius, int y) {
  int lo = 0, hi = radius * 16 + 1;
  int limit = (radius * radius - y * y) * 256;
  while (hi - lo > 1) {
    int mid = (hi + lo) / 2;
    if (mid * mid <= limit) lo = mid;
    else hi = mid;
  }
  return lo;
}

// Project the lit hemisphere directly at the output scale. Only the two
// limbs and the terminator need fractional coverage. Cached with the dial.
static void draw_moon_centre(GContext *ctx, GPoint center, int r, int scale) {
  int radius = (inner_radius(r) - 4) * scale;
  if (center.x + radius < 0 || center.x - radius >= 2*r ||
      center.y + radius < 0 || center.y - radius >= 2*r) return;
  GBitmap *fb = graphics_capture_frame_buffer(ctx);
  if (!fb) return;
  int cosine = cos_lookup(moon.phase * TRIG_MAX_ANGLE / 360);
  for (int y = -radius; y <= radius; y++) {
    int row_y = center.y + y;
    if (row_y < 0 || row_y >= 2*r) continue;
    GBitmapDataRowInfo row = gbitmap_get_data_row_info(fb, row_y);
    int half = disc_width(radius, y);
    int edge = half * cosine / TRIG_MAX_RATIO;
    int left = center.x - (half + 8) / 16, right = center.x + (half + 8) / 16;
    if (left < row.min_x) left = row.min_x;
    if (right > row.max_x) right = row.max_x;
    for (int x = left; x <= right; ++x) {
      int dx = (x - center.x) * 16;
      int light = (moon.phase < 180 ? dx : -dx) - edge + 8;
      uint8_t ink = blend(GColorBlack.argb, GColorWhite.argb, light * 16);
      row.data[x] = blend(row.data[x], ink, (half - abs(dx) + 8) * 16);
    }
  }
  graphics_release_frame_buffer(ctx, fb);
}

static void lunar_rim(GContext *ctx, GRect bounds, int r, int scale) {
  int span = lunar_span();
  if (!span) return;
  int start = moon_polar ? 0 : moon_up;
  bool outer = moon_mode == MOON_OUTER;
  int inset = outer ? -3 : r - inner_radius(r);
  GRect edge = grect_inset(bounds, GEdgeInsets(inset * scale));
  arc(ctx, edge, (outer ? 6 : 3) * scale, start, start + span, GColorDarkGray);
  arc(ctx, edge, (outer ? 5 : 2) * scale, start, start + span, GColorFromHEX(0xAAAAFF));
}

// Keep sky position independent of the 24-hour visibility arc.
static void lunar_phase(GContext *ctx, GPoint center, int r, int scale) {
  if (moon_index < 0 || large_moon()) return;
  if (moon_angle == -32768) return;
  int size = r < 110 ? 4 : 6;
  int distance = inner_radius(r) - size - 5;
  moon_disc(ctx, hand_point(center, distance * scale, moon_angle & 65535), size * scale, moon.phase);
}

static void backdrop(GContext *ctx, GRect bounds, GPoint center, int r, bool with_details, int scale) {
  if (restore_background(ctx, center, scale, with_details)) return;
  drawing_arcs = fctx_init_context(&vector, ctx);
  // The radial rasterizer leaves a fringe inside the round display mask.
  // Bleed edge arcs outwards without shifting their inner boundary.
  const int bleed = 3;
  GRect edge = grect_inset(bounds, GEdgeInsets(-bleed * scale));
  int width = (full_dial() ? r : daylight_width(r)) + bleed;
  GColor day = dial_color(rise), night_color = dial_color(sunset);
  graphics_context_set_fill_color(ctx, day);
  graphics_fill_circle(ctx, center, r * scale);
  arc(ctx, edge, width * scale, sunset, rise, night_color);
  int night = (rise - sunset + 1440) % 1440;
  int twilight = forecast.twilight < night / 2 ? forecast.twilight : night / 2;
  GColor dusk = {.argb = blend(night_color.argb, day.argb, 86)};
  arc(ctx, edge, width * scale, rise - twilight, rise, dusk);
  arc(ctx, edge, width * scale, sunset, sunset + twilight, dusk);
  if (!full_dial()) {
    graphics_context_set_fill_color(ctx, GColorWhite);
    graphics_fill_circle(ctx, center, (r + bleed - width) * scale);
  }

  if (overlay) {
    bool outer = outer_forecast();
    // Leave two clear pixels between the night band and the inner forecast.
    int inset = forecast_inset(r);
    GRect band = outer ? edge : grect_inset(bounds, GEdgeInsets(inset * scale));
    int depth = band_depth(r);
    if (!outer && with_details && r < 110 && depth > 8) depth = 8;
    const GColor blues[] = {GColorClear, GColorCeleste, GColorElectricBlue,
                            GColorPictonBlue, GColorBlueMoon, GColorCobaltBlue};
    int step = tides ? 60 : 15;
    int count = 1440 / step;
    for (int i = 0; i < count; i++) {
      int value = (forecast.levels[i / 8] >> ((i % 8) * 4)) & 15;
      if (!value) continue;
      int start = i * step;
      int thickness = (design & BARS) ? 1 + (value * (depth - 1) + 7) / 15 : depth;
      // Probability uses five levels. Rain rate and sea level use fifteen.
      int shade = tides ? (value + 2) / 3 : value;
      GColor color = blues[shade > 5 ? 5 : shade];
      if (!tides && (design & BARS)) {
        int base = r < 110 ? 3 : 5;
        thickness = base + ((value - 1) * (depth - base) + 7) / 14;
        color = value <= 2 ? GColorFromHEX(0x00FFFF) :
                value <= 4 ? GColorFromHEX(0x00AAFF) :
                value <= 7 ? GColorFromHEX(0x0055FF) :
                value <= 11 ? GColorFromHEX(0x0055AA) : GColorFromHEX(0x005555);
      }
      while (i + 1 < count) {
        int next = i + 1;
        if (((forecast.levels[next / 8] >> ((next % 8) * 4)) & 15) != (uint32_t)value) break;
        i++;
      }
      arc(ctx, band, (thickness + (outer ? bleed : 0)) * scale, start, (i + 1) * step,
          color);
    }
  }

  if (large_moon()) {
    GRect outline = grect_inset(bounds, GEdgeInsets((r - inner_radius(r) + 3) * scale));
    arc(ctx, outline, 2 * scale, 0, 1440, GColorLightGray);
  }
  lunar_rim(ctx, bounds, r, scale);
  if (drawing_arcs) fctx_deinit_context(&vector);
  drawing_arcs = false;
  if (large_moon()) draw_moon_centre(ctx, center, r, scale);
  background = frame_cache_create(ctx, 12000);
}

#include "zone_lines.h"

static void dial(GContext *ctx, GRect bounds, GPoint center, int r, int minute, bool with_details, int scale,
                 int32_t a) {
  bool zoom = scale > 1;
  int rim = rim_width(r);
  backdrop(ctx, bounds, center, r, with_details, scale);
  // The local hand, numerals and centre pin always stay in front.
  bool crowded = hands[1].city && !zoom && zone_lines(ctx, center, r, minute, a, time(NULL) / 60);
  hand_stroke(ctx, center, r, minute, a, scale, false, hands);
#ifdef PBL_PLATFORM_GABBRO
  if (!zoom && hands[0].label[0]) {
    city_label(ctx, center, a, (r - rim / 2) / 2, 0, 0, 60, full_dial() ? dial_color(minute) : GColorWhite);
    crowded |= abs(minute % 720 - 360) < 55;
  }
#endif
  if (!zoom) center_pin(ctx, center, scale);
  GFont small = fonts_get_system_font(FONT_KEY_GOTHIC_14);
  for (int m = 0; m < 1440; m += 15) {
    // Only draw marks in the visible sector of the magnified dial.
    if (zoom && abs((m - minute + 2160) % 1440 - 720) > 150) continue;
    bool major = m % 360 == 0;
    int outer = r - rim - (ticks_outside ? 1 : 18);
    int len = ticks_outside ? (major         ? 10
                                  : m % 60 == 0 ? 6
                                  : m % 30 == 0 ? 4
                                                : 2)
                               : (m % 60 == 0   ? 14
                                  : m % 30 == 0 ? 10
                                                : 5);
    if (!zoom && !ticks_outside) {
      outer -= 3;
      len -= 3;
    }
    GColor fg = contrast(dial_color(m));
    GColor bg = contrast(fg);
    graphics_context_set_stroke_color(ctx, fg);
    graphics_context_set_stroke_width(ctx, (ticks_outside && major ? 2 : 1) * scale);
    if (zoom || !fine_marker(ctx, center, outer, len, m, fg))
      graphics_draw_line(ctx, point(center, outer * scale, m), point(center, (outer - len) * scale, m));
    if (m % 60) continue;
    int hour = m / 60;
    char label[12];
    snprintf(label, sizeof label, "%d", use12 ? (hour + 11) % 12 + 1 : hour);
    int inset = rim + (ticks_outside ? (r < 110 ? 17 : 19) : 11);
    if (zoom) inset = rim + (ticks_outside ? (major ? 22 : 19) : 10);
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
    GFont font = !ticks_outside
                     ? small
                     : fonts_get_system_font(major ? FONT_KEY_GOTHIC_14_BOLD : FONT_KEY_FONT_FALLBACK);
    for (int dx = -1; dx <= 1; dx++) {
      for (int dy = -1; dy <= 1; dy++) {
        if (dx || dy) text(ctx, label, font, GRect(p.x - 11 + dx, p.y - 9 + dy, 22, 18), bg);
      }
    }
    text(ctx, label, font, GRect(p.x - 11, p.y - 9, 22, 18), fg);
  }
  // Draw the fine tip over the hour track in both forecast positions.
  hand_stroke(ctx, center, r, minute, a, scale, true, hands);
  lunar_phase(ctx, center, r, scale);
  if (!zoom && !full_dial() && !large_moon() && !with_details && !crowded) {
    int offset = (r - 48) * 2 / 3;
    if (moon_index >= 0 && offset > inner_radius(r) - 29)
      offset = inner_radius(r) - 29;
    if (offset < 22) return;
    text(ctx, "AM", small, GRect(center.x - offset - 12, center.y - 8, 24, 18), GColorDarkGray);
    text(ctx, "PM", small, GRect(center.x + offset - 12, center.y - 8, 24, 18), GColorDarkGray);
  }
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

static void details(GContext *ctx, GPoint center, struct tm *local, bool stale) {
  int x = center.x, y = center.y;
  bool compact = x < 110;
  GFont small = fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD);
  GFont clock = fonts_get_system_font(compact ? FONT_KEY_GOTHIC_18_BOLD : FONT_KEY_GOTHIC_28_BOLD);
  GFont date = compact ? small : fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
  GColor lower = full_dial() ? contrast(dial_color(0)) : GColorBlack;
  GColor upper = full_dial() ? contrast(dial_color(720)) : GColorBlack;
  char line[32];
  strftime(line, sizeof line, use12 ? "%I:%M %p" : "%H:%M", local);
  detail_label(ctx, line, clock, x, y - (compact ? 35 : 50), upper);
  strftime(line, sizeof line, compact ? "%d %b" : "%a %d %b", local);
  detail_label(ctx, line, date, x, y + (compact ? 10 : 17), lower);
  snprintf(line, sizeof line, "%d%%", battery);
  detail_label(ctx, line, small, x - (compact ? 27 : 44), y - 9, lower);
  if (stale) {
    detail_label(ctx, "Check Settings", small, x, y - (compact ? 49 : 65), upper);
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
  bool zoom = zoom_timer || (detail_mode == LIGHT_ZOOM && details_visible);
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
    // Leave the lower orbit clear when Quiet Time and the Moon meet.
    if (moon_index >= 0 && !large_moon() && !moon_above && moon_angle != -32768) {
      int size = r < 110 ? 4 : 6;
      GPoint pos = hand_point(GPointZero, inner_radius(r) - size - 5, moon_angle);
      int gap = icon.size.w / 2 + size + 2;
      if (abs(pos.y - south) < icon.size.h / 2 + size + 2 && abs(pos.x - offset) < gap) {
        int left = pos.x - gap, right = pos.x + gap;
        offset = abs(left) <= abs(right) ? left : right;
        if ((minute < 180 || minute > 1260) && abs(offset - dx) < clearance)
          offset = offset == left ? right : left;
      }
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
  if (details_visible) details(ctx, center, local, stale);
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

static void end_zoom(void *unused) {
  zoom_timer = NULL;
  zoom_anchor = 0;
  layer_mark_dirty(canvas);
}

static void toggle_zoom(void) {
  if (zoom_timer) {
    app_timer_cancel(zoom_timer);
    end_zoom(NULL);
  } else if (detail_mode == LIGHT_ZOOM && details_visible) {
    if (detail_timer) app_timer_cancel(detail_timer);
    expire_hint(NULL);
  } else {
    // Keep the underlying hint's timer independent of the magnifier.
    zoom_timer = app_timer_register(zoom_limit * 1000, end_zoom, NULL);
    layer_mark_dirty(canvas);
  }
}

static void tap(AccelAxisType axis, int32_t direction) {
  if (detail_mode != FLICK || zoom_timer) return;
  // Glass-normal impulses belong to the knock detector when enabled.
  if (tap_zoom && (axis == ACCEL_AXIS_Z || knock.cooldown)) return;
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
  for (uint32_t i = 0; i < count; ++i) {
    AccelData *a = &samples[i];
    if (tap_zoom) {
      if (knock_sample(&knock, a->x, a->y, a->z, a->did_vibrate)) toggle_zoom();
      // Tilt delays count 10 Hz ticks even on the shared 50 Hz stream.
      if (++tilt_phase < 5) continue;
      tilt_phase = 0;
    }
    if (detail_mode == HOLD)
      tilt_update(&tilt, a->x, a->y, a->z, a->did_vibrate, hint_delay);
  }
  if (detail_mode != HOLD) return;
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
  if (detail_mode == HOLD || tap_zoom) accel_data_service_unsubscribe();
  if (detail_mode == FLICK) accel_tap_service_unsubscribe();
  if (detail_timer) app_timer_cancel(detail_timer);
  detail_timer = NULL;
  hint_expired = false;
  if (zoom_timer) app_timer_cancel(zoom_timer);
  zoom_timer = NULL;
  zoom_anchor = 0;
  tilt_phase = 0;
  tilt = (Tilt){0};
  details_visible = false;
}

static void start_gesture(int mode) {
  detail_mode = mode;

#ifdef PBL_PLATFORM_GABBRO
  if (mode == BACKLIGHT || mode == LIGHT_ZOOM) {
    backlight_service_subscribe(backlight_changed);
    if (light_is_on()) backlight_changed(true);
  }
#endif
  if (mode == FLICK) accel_tap_service_subscribe(tap);
  if (tap_zoom) {
    knock = (Knock){0};
    accel_data_service_subscribe(5, motion);
    accel_service_set_sampling_rate(ACCEL_SAMPLING_50HZ);
  } else if (mode == HOLD) {
    accel_data_service_subscribe(3, motion);
    accel_service_set_sampling_rate(ACCEL_SAMPLING_10HZ);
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
  receive_hands(GET(HANDS));
  if (DEMO) return;
  Tuple *mode_tuple = GET(MOON);
  if (mode_tuple && mode_tuple->value->uint32 <= MOON_CENTRE &&
      moon_mode != mode_tuple->value->int32) {
    moon_mode = mode_tuple->value->int32;
    persist_write_int(MOON_DISPLAY, moon_mode);
    if (moon_mode == MOON_OFF) {
      moon = (LunarCache){0};
      persist_delete(MOON_CACHE);
    }
  }
  Tuple *epoch = GET(MOON_EPOCH), *phase = GET(MOON_PHASE);
  if (moon_mode && epoch && phase) {
    Tuple *up[] = {GET(MOON_RISE0), GET(MOON_RISE1), GET(MOON_RISE2)};
    Tuple *down[] = {GET(MOON_SET0), GET(MOON_SET1), GET(MOON_SET2)};
    Tuple *peak[] = {GET(MOON_PEAK0), GET(MOON_PEAK1), GET(MOON_PEAK2)};
    Tuple *low[] = {GET(MOON_LOW0), GET(MOON_LOW1), GET(MOON_LOW2)};
    Tuple *previous = GET(MOON_PREV_SET);
    moon = (LunarCache){.epoch = epoch->value->int32, .phase = phase->value->int32};
    if (previous) moon.previous_set = previous->value->int32;
    for (int i = 0; i < 3 && up[i] && down[i]; i++) {
      moon.rise[i] = up[i]->value->int32;
      moon.set[i] = down[i]->value->int32;
      if (low[i]) moon.low[i] = low[i]->value->int32;
      if (peak[i]) moon.peak[i] = peak[i]->value->int32;
    }
    persist_write_data(MOON_CACHE, &moon, sizeof moon);
    layer_mark_dirty(canvas);
    return;
  }
  Tuple *gesture = GET(TILT), *delay = GET(HINT_DELAY), *limit = GET(HINT_LIMIT);
  int mode = gesture ? gesture->value->int32 : detail_mode;
#ifndef PBL_PLATFORM_GABBRO
  if (mode == BACKLIGHT) mode = HOLD;
  if (mode == LIGHT_ZOOM) mode = LEGACY_TAP_ZOOM;
#endif
  if (mode < FLICK || mode > LIGHT_ZOOM) mode = detail_mode;
  Tuple *tap_setting = GET(TAP_ZOOM), *duration = GET(ZOOM_LIMIT);
  bool enable = tap_setting ? tap_setting->value->int32 != 0 : tap_zoom;
  int zoom_seconds = duration ? duration->value->int32 : zoom_limit;
  if (mode == LEGACY_TAP_ZOOM) {
    mode = DETAILS_OFF;
    enable = true;
    zoom_seconds = limit ? limit->value->int32 : 6;
  }
  if (zoom_seconds < 2 || zoom_seconds > 15) zoom_seconds = 6;
  int ticks = delay ? delay->value->int32 : hint_delay;
  int seconds = limit ? limit->value->int32 : hint_limit;
  if (ticks < 0 || ticks > 50) ticks = hint_delay;
  if (seconds < 0 || seconds > 15) seconds = hint_limit;
  if (mode != detail_mode || ticks != hint_delay || seconds != hint_limit ||
      enable != tap_zoom || zoom_seconds != zoom_limit) {
    stop_gesture();
    tap_zoom = enable;
    zoom_limit = zoom_seconds;
    persist_write_bool(ENABLE_TAP_ZOOM, tap_zoom);
    persist_write_int(ZOOM_LIMIT, zoom_limit);
    hint_delay = ticks;
    hint_limit = seconds;
    persist_write_int(HINT_DELAY, ticks);
    persist_write_int(HINT_LIMIT, seconds);
    persist_write_int(DETAIL_MODE, mode);
    start_gesture(mode);
    layer_mark_dirty(canvas);
  }
  if (GET(PREVIEW_ZOOM) && tap_zoom && !zoom_timer && !(detail_mode == LIGHT_ZOOM && details_visible)) toggle_zoom();
  bool save_forecast = false;
  Tuple *colors = GET(DIAL_COLORS);
  if (colors && dial_colors != (colors->value->int32 & 4095)) {
    dial_colors = colors->value->uint32 & 4095;
    persist_write_int(DIAL_COLORS, dial_colors);
  }
  Tuple *choice = GET(DESIGN);
  if (choice) {
    int encoded = choice->value->int32;
    int selected = encoded & ~TIDE_FLAG;
    bool marine = encoded & TIDE_FLAG;
    if (selected < LAYOUT || selected >= LAYOUT + 8) return;
    // Geometry and palette changes can reuse the same cached samples.
    if (marine != tides || (!marine && ((selected ^ design) & BARS))) {
      forecast = (Forecast){.twilight = forecast.twilight};
      save_forecast = true;
    }
    if (selected != design || marine != tides || persist_read_int(FACE) != encoded) {
      design = selected;
      tides = marine;
      persist_write_int(FACE, encoded);
    }
  }
  Tuple *order = GET(TICKS_OUTSIDE);
  if (order && (!persist_exists(TICKS_OUTSIDE) || ticks_outside != (order->value->int32 != 0))) {
    ticks_outside = order->value->int32 != 0;
    persist_write_bool(TICKS_OUTSIDE, ticks_outside);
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
  int count = tides ? 3 : 12;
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
  bool refresh = !clock.tm_min && (clock.tm_hour % 3 == 0 || previous_day || !forecast.synced ||
                                    now < forecast.synced || now - forecast.synced >= 3 * 3600);
  bool missing_moon = moon_mode && clock.tm_min % 15 == 0 && lunar_interval(&moon, now / 60) < 0;
  bool rain_due = overlay && !tides && clock.tm_min % 30 == 0;
  if (!DEMO && (refresh || missing_moon || rain_due)) {
    DictionaryIterator *out;
    if (app_message_outbox_begin(&out) == APP_MSG_OK) {
      // Extra rain updates can skip the lunar calculations unless due too.
      int request = refresh || (rain_due && missing_moon) ? 1 : rain_due ? 3 : 2;
      dict_write_uint8(out, MESSAGE_KEY_KEY_REFRESH, request);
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
  if (!DEMO && persist_exists(DIAL_COLORS)) dial_colors = persist_read_int(DIAL_COLORS);
  if (!DEMO && persist_get_size(HAND_SETTINGS) == sizeof hands)
    persist_read_data(HAND_SETTINGS, hands, sizeof hands);
  if (!DEMO && persist_exists(FACE)) {
    int encoded = persist_read_int(FACE);
    if (encoded >= LAYOUT && encoded < 2 * LAYOUT) {
      design = encoded & ~TIDE_FLAG;
      tides = encoded & TIDE_FLAG;
    }
  }
  // Existing installs used outside ticks only with the outer forecast.
  ticks_outside = !DEMO && persist_exists(TICKS_OUTSIDE) ? persist_read_bool(TICKS_OUTSIDE) : outer_forecast();
  if (persist_exists(RISE)) rise = persist_read_int(RISE);
  if (persist_exists(SET)) sunset = persist_read_int(SET);
  if (persist_exists(USE_12H)) use12 = persist_read_bool(USE_12H);
  if (persist_exists(OVERLAY)) overlay = persist_read_bool(OVERLAY);
  if (persist_read_int(FACE) >= LAYOUT) persist_read_data(FORECAST, &forecast, sizeof forecast);
  if (!DEMO && persist_exists(MOON_DISPLAY)) {
    moon_mode = persist_get_size(MOON_DISPLAY) == 1 ? persist_read_bool(MOON_DISPLAY)
                                                   : persist_read_int(MOON_DISPLAY);
  }
  if (moon_mode) persist_read_data(MOON_CACHE, &moon, sizeof moon);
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
    uint32_t tide[] = {0xADEFDB74, 0x74211247, 0x1247ADEF};
    if (!tides) {
      uint32_t chance[] = {0,          0x45543210, 0x00000123, 0,          0,          0x32100000,
                           0x45555543, 0x12334444, 0x00000111, 0x32100000, 0x00000123, 0};
      uint32_t amount[] = {0,          0x8BA43210, 0x00000135, 0,          0,          0x32100000,
                           0x8CFEB653, 0x23465769, 0x00000111, 0x42100000, 0x00000123, 0};
      memcpy(forecast.levels, (design & BARS) ? amount : chance, sizeof amount);
    } else
      memcpy(forecast.levels, tide, sizeof tide);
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
  int mode = initial_mode();
  tap_zoom = !DEMO && persist_read_bool(ENABLE_TAP_ZOOM);
  if (!DEMO && persist_exists(ZOOM_LIMIT)) zoom_limit = persist_read_int(ZOOM_LIMIT);
  if (mode == LEGACY_TAP_ZOOM) {
    mode = DETAILS_OFF;
    tap_zoom = true;
    zoom_limit = hint_limit ? hint_limit : 6;
  }
  start_gesture(mode);
  app_event_loop();
  stop_gesture();
  battery_state_service_unsubscribe();
  tick_timer_service_unsubscribe();
  app_focus_service_unsubscribe();
  if (sweep_timer) app_timer_cancel(sweep_timer);
  invalidate_background();
#ifdef PBL_PLATFORM_GABBRO
  if (city_font) ffont_destroy(city_font);
#endif
  if (digits) ffont_destroy(digits);
  if (zoom_font) fonts_unload_custom_font(zoom_font);
  if (quiet_mouse) gbitmap_destroy(quiet_mouse);
  layer_destroy(canvas);
  window_destroy(window);
}
