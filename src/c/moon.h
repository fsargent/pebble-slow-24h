#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef struct {
  int32_t epoch, phase;  // UTC minutes and elongation in degrees
  int32_t rise[3], set[3];
} LunarCache;

static int lunar_interval(const LunarCache *data, int32_t now) {
  if (!data->epoch || now < data->epoch || now - data->epoch >= 2880) return -1;
  for (int i = 0; i < 3; i++) {
    if (data->rise[i] > 0 && data->set[i] > data->rise[i] && data->set[i] > now) return i;
  }
  return -1;
}
