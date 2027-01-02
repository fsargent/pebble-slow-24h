#pragma once
#include "zones.h"

static int zone_minute(unsigned id, int32_t utc) {
  if (!id || id >= sizeof cities / sizeof *cities) return -1;
  const Change *rule = cities[id];
  while (rule[1].minute && rule[1].minute <= utc) ++rule;
  return (utc + rule->offset) % 1440;
}

#ifdef PBL_PLATFORM_GABBRO
static FFont *city_font;

static void city_label(GContext *ctx, GPoint center, int dir, int mid, unsigned id, int slot, int nearest, GColor background_color) {
  if (!city_font) city_font = ffont_create_from_resource(RESOURCE_ID_CITY_LETTERS);
  bool inner = moon_index >= 0 && moon_mode >= MOON_INNER;
  if (inner && mid > inner_radius(center.x) - 22) mid = inner_radius(center.x) - 22;
  GPoint p = hand_point(center, mid, dir);
  if (large_moon()) {
    int half = disc_width(inner_radius(center.x) - 4, p.y - center.y);
    int edge = half * cos_lookup(moon.phase * TRIG_MAX_ANGLE / 360) / TRIG_MAX_RATIO;
    int dx = (p.x - center.x) * (moon.phase < 180 ? 16 : -16);
    background_color = dx >= edge ? GColorWhite : GColorBlack;
  }
  if (!city_font || !fctx_init_context_rect(&vector, ctx, GRect(p.x - 42, p.y - 42, 84, 84))) return;
  fctx_set_text_em_height(&vector, city_font, 13);
  vector.transform_scale_to.x = vector.transform_scale_to.x * 4 / 5;
  const char *custom = hands[slot].label;
  const char *label = custom[0] ? custom : inner || nearest <= 60 ? zone_codes[id] : zone_names[id];
  int half = (FIXED_TO_INT(fctx_string_width(&vector, label, city_font)) + 1) / 2;
  if (!custom[0] && (half > 27 || (rim_width(center.x) > 16 && half > 17))) {
    label = zone_codes[id];
    half = (FIXED_TO_INT(fctx_string_width(&vector, label, city_font)) + 1) / 2;
  }
  // Clear just the length of the label, including a neighbouring ray if
  // it passes through this text (e.g. Delhi and Kathmandu).
  int gap = half + 3;
  FPoint from = vector.transform_scale_from, to = vector.transform_scale_to;
  fctx_set_scale(&vector, FPointI(1, 1), FPointI(1, 1));
  fctx_set_fill_color(&vector, background_color);
  fctx_begin_fill(&vector);
  fctx_draw_line(&vector, radial_position(center, mid - gap, dir), radial_position(center, mid + gap, dir),
                 INT_TO_FIXED(large_moon() || nearest < 60 ? 12 : (hands[slot].style & THICK) ? 9 : 6), FCapButt);
  fctx_end_fill(&vector);
  fctx_set_scale(&vector, from, to);
  // Keep the baseline upright on both sides of the dial.
  int rot = dir % (TRIG_MAX_ANGLE / 2) - TRIG_MAX_ANGLE / 4;
  GPoint base = hand_point(p, 5, rot + TRIG_MAX_ANGLE / 2);
  fctx_set_rotation(&vector, rot & 65535);
  fctx_set_offset(&vector, FPointI(base.x, base.y));
  fctx_set_fill_color(&vector, contrast(background_color));
  fctx_begin_fill(&vector);
  fctx_draw_string(&vector, label, city_font, GTextAlignmentCenter, FTextAnchorBaseline);
  fctx_end_fill(&vector);
  fctx_deinit_context(&vector);
}
#endif

typedef struct {
  int32_t dir;
  int t, slot;
  unsigned id;
} ZoneRay;

static bool zone_lines(GContext *ctx, GPoint center, int r, int minute, int32_t a, int32_t utc,
                       int32_t *extra_angles, int *extra_pads, int *extra_count) {
  ZoneRay rays[HAND_COUNT - 1];
  int count = 0;
  for (int slot = 1; slot < HAND_COUNT; ++slot) {
    unsigned id = hands[slot].city;
    int t = zone_minute(id, utc);
    if (t < 0 || t == minute) continue;
    int i = 0;
    while (i < count && rays[i].t != t) ++i;
    if (i < count) continue;
    int32_t dir = (a + ((t - minute + 1440) % 1440) * 2048 / 45) % TRIG_MAX_ANGLE;
    rays[count++] = (ZoneRay){.dir = dir, .slot = slot, .t = t, .id = id};
  }
  if (extra_count) *extra_count = count;
  if (!count) return false;
  for (int i = 0; i < count; ++i) {
    ZoneRay *ray = &rays[i];
    hand_stroke(ctx, center, r, ray->t, ray->dir, 1, false, &hands[ray->slot]);
    if (extra_angles) extra_angles[i] = ray->dir;
    if (extra_pads) extra_pads[i] = (hands[ray->slot].style & THICK ? 5 : 3) + 2;
  }
  bool near_meridiem = false;
#ifdef PBL_PLATFORM_GABBRO
  for (int i = 0; i < count; ++i) {
    ZoneRay *ray = &rays[i];
    int nearest = abs((minute - ray->t + 2160) % 1440 - 720);
    bool stagger = false;
    for (int j = 0; j < count; ++j) {
      int diff = abs((rays[j].t - ray->t + 2160) % 1440 - 720);
      if (diff && diff < nearest) nearest = diff;
      if (j < i && diff < 60) stagger = true;
    }
    int mid = (r - rim_width(r) / 2) / 2;
    if (nearest < 60) mid += stagger ? 14 : -14;
    if (abs(ray->t % 720 - 360) < 55) near_meridiem = true;
    city_label(ctx, center, ray->dir, mid, ray->id, ray->slot, nearest, full_dial() ? dial_color(ray->t) : GColorWhite);
  }
#endif
  return near_meridiem;
}
