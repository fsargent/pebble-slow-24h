#include <assert.h>
#include "../src/c/tilt.h"

int main(void) {
  Tilt t = {0};
  for (int i = 0; i < 20; i++)
    assert(!tilt_update(&t, 0, 0, -1000, false, 10));
  for (int i = 20; i < 30; i++)
    assert(!tilt_update(&t, 0, -600, -800, false, 10));
  assert(!tilt_update(&t, 0, -600, -800, true, 10));
  for (int i = 31; i < 41; i++)
    assert(!tilt_update(&t, 20, -610, -790, false, 10));
  assert(tilt_update(&t, 0, -600, -800, false, 10));
  assert(tilt_update(&t, 0, 0, -1000, false, 10));
  assert(tilt_update(&t, 0, -600, -800, false, 10));
  for (int i = 44; i < 47; i++)
    assert(tilt_update(&t, 1000, 0, 0, false, 10));
  assert(!tilt_update(&t, 1000, 0, 0, false, 10));
  for (int i = 48; i < 80; i++)
    assert(!tilt_update(&t, 0, i%2 ? -600 : -850, i%2 ? -800 : -525, false, 10));
  assert(!tilt_update(&t, 0, -600, -800, false, 10));
  assert(!tilt_update(&t, 0, -600, -800, false, 10));
  for (int delay = 0; delay <= 50; delay += 5) {
    t = (Tilt){0};
    for (int i = 0; i < delay; i++)
      assert(!tilt_update(&t, 0, -600, -800, false, delay));
    assert(tilt_update(&t, 0, -600, -800, false, delay));
  }
}
