#include <assert.h>
#include "../src/c/tilt.h"

int main(void) {
  Tilt t = {0};
  for (int i = 0; i < 20; i++)
    assert(!tilt_update(&t, 0, 0, -1000, false));
  for (int i = 20; i < 30; i++)
    assert(!tilt_update(&t, 0, -600, -800, false));
  assert(!tilt_update(&t, 0, -600, -800, true));
  for (int i = 31; i < 41; i++)
    assert(!tilt_update(&t, 20, -610, -790, false));
  assert(tilt_update(&t, 0, -600, -800, false));
  assert(tilt_update(&t, 0, 0, -1000, false));
  assert(tilt_update(&t, 0, -600, -800, false));
  for (int i = 44; i < 47; i++)
    assert(tilt_update(&t, 1000, 0, 0, false));
  assert(!tilt_update(&t, 1000, 0, 0, false));
  for (int i = 48; i < 80; i++)
    assert(!tilt_update(&t, 0, i%2 ? -600 : -850, i%2 ? -800 : -525, false));
  assert(!tilt_update(&t, 0, -600, -800, false));
  assert(!tilt_update(&t, 0, -600, -800, false));
}
