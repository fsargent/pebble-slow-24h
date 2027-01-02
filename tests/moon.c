#include <assert.h>
#include "../src/c/moon.h"

int main(void) {
  LunarCache data = {.epoch = 1000, .rise = {900, 1800, 3200}, .set = {1150, 2500, 4000}};
  assert(lunar_interval(&data, 999) == -1);
  assert(lunar_interval(&data, 1000) == 0);
  assert(lunar_interval(&data, 1150) == 1);
  assert(lunar_interval(&data, 2499) == 1);
  assert(lunar_interval(&data, 2500) == 2);
  assert(lunar_interval(&data, 3880) == -1);
  assert(lunar_interval(&(LunarCache){0}, 1000) == -1);
  // A late peak must still reach twelve o'clock exactly.
  assert(sky_angle(100, 500, 800, 99) == -32768);
  assert(sky_angle(100, 500, 800, 100) == -16384);
  assert(sky_angle(100, 500, 800, 300) == -8192);
  assert(sky_angle(100, 500, 800, 500) == 0);
  assert(sky_angle(100, 500, 800, 650) == 8192);
  assert(sky_angle(100, 500, 800, 799) > 16000);
  assert(sky_angle(100, 500, 800, 800) == -32768);
  assert(sky_angle(100, 0, 800, 450) == 0);
  data.low[1] = 1400;
  assert(orbit_angle(&data, 1, 1150) == 16384);
  assert(orbit_angle(&data, 1, 1400) == 32768);
  assert(orbit_angle(&data, 1, 1799) > 49000);
  assert(orbit_angle(&data, 1, 1800) == -16384);
  assert(orbit_angle(&data, 0, 800) == -32768);
  data.previous_set = 500;
  data.low[0] = 800;
  assert(orbit_angle(&data, 0, 800) == 32768);
}
