// Use UTC minutes throughout. The watch projects each event onto its local dial.
var astro = require('astronomy-engine');
module.exports = function(latitude, longitude, now) {
  var observer = new astro.Observer(latitude, longitude, 0);
  function event(direction, start, days) {
    var result = astro.SearchRiseSet(astro.Body.Moon, observer, direction, start, days);
    return result && result.date;
  }
  // Find the highest or lowest position, which need not be halfway through
  // the rise/set interval. Scan first in case a polar interval has many peaks.
  function extremum(start, end, direction) {
    function altitude(minute) {
      var t = new Date(minute * 60000);
      var eq = astro.Equator(astro.Body.Moon, t, observer, true, true);
      return direction * astro.Horizon(t, observer, eq.ra, eq.dec).altitude;
    }
    var step = Math.max(1, Math.ceil((end - start) / 16));
    var best = start, high = -Infinity;
    for (var m = start; m <= end; m += step) {
      var alt = altitude(m);
      if (alt > high) { best = m; high = alt; }
    }
    var lo = Math.max(start, best - step), hi = Math.min(end, best + step);
    while (hi - lo > 2) {
      var third = Math.floor((hi - lo) / 3);
      if (altitude(lo + third) < altitude(hi - third)) lo += third;
      else hi -= third;
    }
    return Math.round((lo + hi) / 2);
  }
  var message = {
    KEY_MOON_EPOCH: Math.floor(now.getTime()/60000),
    KEY_MOON_PHASE: Math.round(astro.MoonPhase(now)) % 360
  };
  // Pair a pre-midnight rise with the following set, even in polar regions.
  var lastRise = event(1, now, -32);
  var lastSet = event(-1, now, -32);
  var rise = lastRise && lastRise > lastSet ? lastRise : event(1, now, 32);
  var previous = lastSet && Math.round(lastSet.getTime()/60000);
  if (previous) message.KEY_MOON_PREV_SET = previous;
  for (var i = 0; i < 3 && rise; i++) {
    var set = event(-1, rise, 32);
    if (!set) break;
    message['KEY_MOON_RISE'+i] = Math.round(rise.getTime()/60000);
    message['KEY_MOON_SET'+i] = Math.round(set.getTime()/60000);
    var up = message['KEY_MOON_RISE'+i];
    if (previous && previous < up && (i || message.KEY_MOON_EPOCH < up))
      message['KEY_MOON_LOW'+i] = extremum(previous, up, -1);
    previous = message['KEY_MOON_SET'+i];
    message['KEY_MOON_PEAK'+i] = extremum(up, previous, 1);
    if (set.getTime() > now.getTime() + 48*3600000) break;
    rise = event(1, set, 32);
  }
  return message;
};
