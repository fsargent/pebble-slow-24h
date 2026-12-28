#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

// At 50 Hz look for a short impulse normal to the glass, followed by
// recovery. Ignore sustained wrist rotation, motor vibration and ringing.
typedef struct {
  int x, y, z, baseline;
  uint8_t stable, pending, cooldown;
  bool ready;
} Knock;

static bool knock_sample(Knock *k, int x, int y, int z, bool vib) {
  int dx = x - k->x, dy = y - k->y, dz = z - k->z;
  k->x = x;
  k->y = y;
  k->z = z;
  if (vib || !k->ready) {
    k->ready = true;
    k->cooldown = vib ? 15 : 0;
    k->stable = k->pending = 0;
    return false;
  }
  if (k->cooldown) {
    k->cooldown--;
    return false;
  }
  if (k->pending) {
    k->pending--;
    if (abs(z - k->baseline) < 125) {
      k->pending = 0;
      k->cooldown = 24;
      return true;
    }
  } else if (k->stable >= 3 && abs(dz) >= 210 && abs(dz) * 2 > abs(dx) + abs(dy)) {
    k->baseline = z - dz;
    k->pending = 4;
  }
  if (abs(dx) + abs(dy) + abs(dz) < 160) {
    if (k->stable < 3) k->stable++;
  } else
    k->stable = 0;
  return false;
}
