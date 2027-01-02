const assert = require('node:assert/strict');
const lunar = require('../src/pkjs/moon');
const london = iso => lunar(51.5, 0, new Date(iso));
const minute = iso => Date.parse(iso)/60000;
// https://aa.usno.navy.mil/api/rstt/oneday?date=2026-12-27&coords=51.5,0&tz=0
const morning = london('2026-12-27T06:00Z');
const evening = london('2026-12-27T22:00Z');
// Check the calculated maximum against independent per-minute sampling.
const astro = require('astronomy-engine');
const observer = new astro.Observer(51.5, 0, 0);
let best = -Infinity, peak;
for (let m=morning.KEY_MOON_RISE0; m<morning.KEY_MOON_SET0; m++) {
  const date = new Date(m * 60000);
  const eq = astro.Equator(astro.Body.Moon, date, observer, true, true);
  const altitude = astro.Horizon(date, observer, eq.ra, eq.dec).altitude;
  if (altitude > best) { best = altitude; peak = m; }
}
assert.ok(Math.abs(peak - morning.KEY_MOON_PEAK0) <= 1);
const noon = london('2026-12-27T12:00Z');
assert.equal(noon.KEY_MOON_PREV_SET,morning.KEY_MOON_SET0);
assert.equal(noon.KEY_MOON_LOW0,morning.KEY_MOON_LOW1);
let low, lowest = Infinity;
for (let m=noon.KEY_MOON_PREV_SET; m<noon.KEY_MOON_RISE0; m++) {
  const date = new Date(m * 60000);
  const eq = astro.Equator(astro.Body.Moon, date, observer, true, true);
  const altitude = astro.Horizon(date, observer, eq.ra, eq.dec).altitude;
  if (altitude < lowest) { lowest = altitude; low = m; }
}
assert.ok(Math.abs(low - noon.KEY_MOON_LOW0) <= 1);
assert.equal(morning.KEY_MOON_SET0,minute('2026-12-27T10:28Z'));
assert.equal(evening.KEY_MOON_RISE0,minute('2026-12-27T20:42Z'));
assert.equal(morning.KEY_MOON_RISE1,evening.KEY_MOON_RISE0);
assert.equal(morning.KEY_MOON_SET1,evening.KEY_MOON_SET0);
assert.ok(morning.KEY_MOON_PHASE>180 && morning.KEY_MOON_PHASE<270);
assert.equal(london('2026-12-27T15:00Z').KEY_MOON_RISE0,evening.KEY_MOON_RISE0);
for (const lat of [-89,-34,0,51.5,89]) {
  for (const date of ['2026-03-29','2026-06-21','2026-10-25','2026-12-21']) {
    const result = lunar(lat,0,new Date(date));
    assert.ok(result.KEY_MOON_SET0>result.KEY_MOON_EPOCH);
    for (let i=0; i<3 && result['KEY_MOON_RISE'+i]; i++) {
      assert.ok(result['KEY_MOON_PEAK'+i] >= result['KEY_MOON_RISE'+i]);
      assert.ok(result['KEY_MOON_PEAK'+i] < result['KEY_MOON_SET'+i]);
    }
    assert.ok(result.KEY_MOON_SET0>result.KEY_MOON_RISE0);
    if (result.KEY_MOON_SET1) assert.ok(result.KEY_MOON_RISE1>result.KEY_MOON_SET0);
  }
}
console.log('Moonrise, moonset, overnight and polar cases passed');
