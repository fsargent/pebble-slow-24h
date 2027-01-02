#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef struct {
  int32_t epoch, phase;  // UTC minutes and elongation in degrees
  int32_t rise[3], set[3], peak[3];
  int32_t previous_set, low[3];
} LunarCache;

static int lunar_interval(const LunarCache *data, int32_t now) {
  if (!data->epoch || now < data->epoch || now - data->epoch >= 2880) return -1;
  for (int i = 0; i < 3; i++) {
    if (data->rise[i] > 0 && data->set[i] > data->rise[i] && data->set[i] > now) return i;
  }
  return -1;
}

// Upper semicircle in quarter-turn units. UTC keeps the path continuous over DST.
static int sky_angle(int32_t rise, int32_t peak, int32_t set, int32_t now) {
  if (now < rise || now >= set) return -32768;
  // Cached intervals from an older companion have no peak yet.
  if (peak <= rise || peak >= set) peak = rise + (set - rise) / 2;
  if (now == peak) return 0;
  int32_t duration = now < peak ? peak - rise : set - peak;
  return (int64_t)(now - peak) * 16384 / duration;
}

// Rotate the same half-circle by half a turn for set -> low -> rise.
static int32_t orbit_angle(const LunarCache *data, int i, int32_t now) {
  if (now >= data->rise[i])
    return sky_angle(data->rise[i], data->peak[i], data->set[i], now);
  int32_t start = i ? data->set[i-1] : data->previous_set;
  if (!start || now < start) return -32768;
  return 32768 + sky_angle(start, data->low[i], data->rise[i], now);
}
