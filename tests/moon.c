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
}
