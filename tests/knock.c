#include <assert.h>
#include "../src/c/knock.h"

static void rest(Knock *k, int n) {
  while (n--) assert(!knock_sample(k, 0, 0, -1000, false));
}

int main(void) {
  Knock k = {0};
  rest(&k, 10);
  assert(!knock_sample(&k, 0, 0, -1300, true));
  rest(&k, 25);
  assert(!knock_sample(&k, 0, 0, -1250, false));
  assert(knock_sample(&k, 0, 0, -990, false));
  assert(!knock_sample(&k, 0, 0, -1400, false));
  rest(&k, 30);
  assert(!knock_sample(&k, 20, 15, -720, false));
  assert(knock_sample(&k, 0, 0, -980, false));
  rest(&k, 30);
  for (int i = 0; i < 30; i++) assert(!knock_sample(&k, 0, 0, -650, false));
}
