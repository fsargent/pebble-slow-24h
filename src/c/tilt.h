#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
  bool tracking, visible, leaving;
  uint8_t intervals;
  int x, y, z;
} Tilt;

// Gravity in milli-g. The top of the dial is raised, screen facing up.
// Use a wider exit angle and a short grace period for small wrist movements.
static bool tilt_update(Tilt *t, int x, int y, int z, bool vibrating, int delay_ticks) {
  int32_t g2 = (int32_t)x * x + (int32_t)y * y + (int32_t)z * z;
  if (t->visible) {
    if (!vibrating && x > -700 && x < 700 && y < -105 && z < -70 &&
        g2 > 600*600 && g2 < 1400*1400) {
      t->leaving = false;
    } else if (!t->leaving) {
      t->leaving = true;
      t->intervals = 0;
    } else if (++t->intervals >= 3) {
      *t = (Tilt){0};
    }
    return t->visible;
  }
  if (vibrating || x < -550 || x > 550 || y > -210 || z > -180 ||
      g2 < 830*830 || g2 > 1170*1170) {
    t->tracking = false;
    return false;
  }
  int dx = x - t->x, dy = y - t->y, dz = z - t->z;
  if (!t->tracking || dx*dx + dy*dy + dz*dz > 200*200) {
    t->tracking = true;
    t->intervals = 0;
    t->x = x;
    t->y = y;
    t->z = z;
    t->visible = delay_ticks == 0;
    return t->visible;
  }
  t->visible = ++t->intervals >= delay_ticks;
  return t->visible;
}
