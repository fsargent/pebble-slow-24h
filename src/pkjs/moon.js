// Use UTC minutes throughout. The watch projects each event onto its local dial.
var astro = require('astronomy-engine');
module.exports = function(latitude, longitude, now) {
  var observer = new astro.Observer(latitude, longitude, 0);
  function event(direction, start, days) {
    var result = astro.SearchRiseSet(astro.Body.Moon, observer, direction, start, days);
    return result && result.date;
  }
  var message = {
    KEY_MOON_EPOCH: Math.floor(now.getTime()/60000),
    KEY_MOON_PHASE: Math.round(astro.MoonPhase(now)) % 360
  };
  // Pair a pre-midnight rise with the following set, even in polar regions.
  var lastRise = event(1, now, -32);
  var lastSet = event(-1, now, -32);
  var rise = lastRise && lastRise > lastSet ? lastRise : event(1, now, 32);
  for (var i = 0; i < 3 && rise; i++) {
    var set = event(-1, rise, 32);
    if (!set) break;
    message['KEY_MOON_RISE'+i] = Math.round(rise.getTime()/60000);
    message['KEY_MOON_SET'+i] = Math.round(set.getTime()/60000);
    if (set.getTime() > now.getTime() + 48*3600000) break;
    rise = event(1, set, 32);
  }
  return message;
};
