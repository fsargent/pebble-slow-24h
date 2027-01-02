// All allocations are optional on the smaller Round.
#include <@pblkit/pebble-fctx/fctx.h>
#include <@pblkit/pebble-fctx/ffont.h>
#include <@pblkit/pebble-frame-cache/frame_cache.h>

static FrameCache *background;
static FContext vector;
static bool drawing_arcs;
static FFont *digits;

static void invalidate_background(void) {
  frame_cache_destroy(background);
  background = NULL;
}

static bool restore_background(GContext *ctx, GPoint center, int scale, bool details) {
  // Incoming settings and forecasts invalidate the cache in receive().
  // Only the viewport, tide/AM-PM details and lunar interval can change in between.
  static GPoint previous;
  static int previous_scale, previous_moon;
  static bool previous_details, previous_polar, previous_above;
  if (background && gpoint_equal(&center, &previous) && scale == previous_scale && details == previous_details &&
      moon_index == previous_moon && moon_polar == previous_polar && moon_above == previous_above &&
      frame_cache_draw(background, ctx)) return true;
  invalidate_background();
  previous = center;
  previous_scale = scale;
  previous_details = details;
  previous_moon = moon_index;
  previous_polar = moon_polar;
  previous_above = moon_above;
  return false;
}

static bool vector_label(GContext *ctx, GPoint p, const char *label, GColor fg, GColor bg, int em) {
  if (!digits) digits = ffont_create_from_resource(RESOURCE_ID_ZOOM_VECTOR);
  int w = em == 52 ? 44 : 15, h = em == 52 ? 32 : 12;
  int halo = em == 52 ? 2 : 1, baseline = (em * 37 + 50) / 100;
  if (!digits || !fctx_init_context_rect(&vector, ctx, GRect(p.x - w, p.y - h, 2 * w, 2 * h))) return false;
  fctx_set_text_em_height(&vector, digits, em);
  if (em < 52) {
    // Condense only horizontally. Retain the full pixel height of each glyph.
    vector.transform_scale_to.x = vector.transform_scale_to.x * (em == 13 ? 78 : 90) / 100;
    fctx_set_text_letter_spacing(&vector, -FIX1);
  }
  for (int dx = -halo; dx <= halo; dx += halo) {
    for (int dy = -halo; dy <= halo; dy += halo) {
      if (!dx && !dy) continue;
      fctx_set_fill_color(&vector, bg);
      fctx_set_offset(&vector, FPointI(p.x + dx, p.y + baseline + dy));
      fctx_begin_fill(&vector);
      fctx_draw_string(&vector, label, digits, GTextAlignmentCenter, FTextAnchorBaseline);
      fctx_end_fill(&vector);
    }
  }
  fctx_set_fill_color(&vector, fg);
  fctx_set_offset(&vector, FPointI(p.x, p.y + baseline));
  fctx_begin_fill(&vector);
  fctx_draw_string(&vector, label, digits, GTextAlignmentCenter, FTextAnchorBaseline);
  fctx_end_fill(&vector);
  fctx_deinit_context(&vector);
  return true;
}

static FPoint radial_position(GPoint center, int radius, int32_t a) {
  return FPoint(INT_TO_FIXED(center.x) + INT_TO_FIXED(radius) * sin_lookup(a) / TRIG_MAX_RATIO,
                INT_TO_FIXED(center.y) - INT_TO_FIXED(radius) * cos_lookup(a) / TRIG_MAX_RATIO);
}

static bool fine_marker(GContext *ctx, GPoint center, int outer, int len, int m, GColor fg) {
  int32_t a = angle(m);
  GPoint mid = point(center, outer - len / 2, m);
  if (!fctx_init_context_rect(&vector, ctx, GRect(mid.x - 12, mid.y - 12, 24, 24))) return false;
  fctx_set_fill_color(&vector, fg);
  fctx_begin_fill(&vector);
  if (m % 30) {
    FPoint dot = radial_position(center, outer - 1, a);
    fctx_plot_circle(&vector, &dot, center.x < 110 ? 14 : 17);
  } else {
    fctx_draw_line(&vector, radial_position(center, outer, a), radial_position(center, outer - len, a),
                   m % 360 == 0 ? 32 : (m % 60 == 0 ? 21 : 16), FCapButt);
  }
  fctx_end_fill(&vector);
  fctx_deinit_context(&vector);
  return true;
}
