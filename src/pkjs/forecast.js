// Local wall-clock minutes, matching the 24-hour dial.
function minutes(iso) {
  if (typeof iso !== 'string' || !/T([01]\d|2[0-3]):[0-5]\d/.test(iso)) return null;
  return Number(iso.slice(11, 13)) * 60 + Number(iso.slice(14, 16));
}

// Difference in solar hour angles at apparent sunrise and civil dawn.
// Anchor the duration to Open-Meteo's local sunrise/sunset, including DST.
function twilight(date, latitude) {
  var day = (Date.parse(date + 'T00:00:00Z') - Date.UTC(+date.slice(0, 4), 0, 1)) / 86400000 + 1;
  var rad = Math.PI / 180, lat = latitude * rad;
  var dec = -23.44 * rad * Math.cos(2 * Math.PI * (day + 10) / 365.25);
  function angle(alt) {
    var x = (Math.sin(alt * rad) - Math.sin(lat) * Math.sin(dec)) /
      (Math.cos(lat) * Math.cos(dec));
    return Math.acos(Math.max(-1, Math.min(1, x))) / rad;
  }
  return Math.round(4 * (angle(-6) - angle(-0.833)));
}

function daylight(data, latitude) {
  var daily = data.daily;
  var rise = daily.sunrise[0], set = daily.sunset[0];
  var sr = minutes(rise), ss = minutes(set);
  if (sr === null || ss === null || sr === ss) throw Error('No sunrise/sunset pair');
  return {KEY_SUNRISE: sr, KEY_SUNSET: ss, KEY_TWILIGHT: twilight(rise.slice(0, 10), latitude)};
}

// Pack eight 4-bit samples in each signed AppMessage integer.
function levels(values) {
  var message = {};
  for (var i = 0; i < values.length; i++) {
    var key = 'KEY_LEVELS_' + Math.floor(i / 8);
    message[key] |= values[i] << (4 * (i % 8));
  }
  return message;
}

function samples(hourly, key, date) {
  var values = [], count = 0;
  hourly.time.forEach(function(t, i) {
    var v = hourly[key][i];
    if (t.slice(0, 10) !== date || typeof v !== 'number' || !isFinite(v)) return;
    var hour = Math.floor(minutes(t) / 60);
    if (values[hour] === undefined) count++;
    values[hour] = v;
  });
  if (count < 23) throw Error('Incomplete hourly forecast');
  return values;
}

// Accumulations are timestamped at the end of their interval. Use the
// following midnight for the final slice, leaving any DST gap empty.
function rain(data, design, minRate, minChance) {
  if (minRate === undefined) minRate = 0.5;
  if (minChance === undefined) minChance = 30;
  var fine = design === 4 || design === 5;
  var series = fine ? data.minutely_15 : data.hourly;
  var step = fine ? 15 : 60, count = 1440 / step;
  var date = data.daily.sunrise[0].slice(0, 10);
  var values = new Array(count), valid = 0;
  series.time.forEach(function(t, i) {
    var end = (Date.parse(t.slice(0, 10)) - Date.parse(date)) / 60000 + minutes(t);
    if (end <= 0 || end > 1440 || end % step) return;
    var index = end / step - 1, level;
    if (design === 5) {
      var rain = series.rain[i], showers = series.showers[i];
      if (typeof rain !== 'number' || typeof showers !== 'number') return;
      // Expand everyday rain over the full band, keeping the cutoff in mm/h.
      var rate = Math.max(0, rain + showers) * 4;
      level = rate <= 0 || rate < minRate ? 0 : Math.min(15, Math.ceil(15 * rate / 4));
    } else {
      var p = series.precipitation_probability[i];
      if (typeof p !== 'number') return;
      level = p < minChance ? 0 : fine ? Math.min(5, Math.floor((p + 10) / 20)) :
        p >= 80 ? 3 : p > 50 ? 2 : p >= 30 ? 1 : 0;
    }
    if (values[index] === undefined) valid++;
    values[index] = level;
  });
  if (valid < count - 60 / step) throw Error('Incomplete rain forecast');
  return levels(values);
}

function tides(hourly, date) {
  var key = 'sea_level_height_msl', raw = hourly[key];
  var values = samples(hourly, key, date);
  var valid = values.filter(function(v) { return typeof v === 'number'; });
  var min = Math.min.apply(null, valid), max = Math.max.apply(null, valid);
  if (max === min) throw Error('No sea level variation');
  var result = levels(values.map(function(v) {
    return 1 + Math.round(14 * (v - min) / (max - min));
  }));
  // Fit a parabola around each hourly extremum. Include adjacent days so
  // midnight peaks and the next event after the last one today are visible.
  var highs = [], lows = [];
  for (var i = 1; i < raw.length - 1; i++) {
    var a = raw[i - 1], b = raw[i], c = raw[i + 1];
    if ([a,b,c].some(function(v) { return typeof v !== 'number' || !isFinite(v); })) continue;
    var high = b > a && b >= c, low = b < a && b <= c;
    if (!high && !low) continue;
    var t = hourly.time[i];
    var offset = (Date.parse(t.slice(0, 10)) - Date.parse(date)) / 60000;
    var estimate = offset + minutes(t) + Math.round(30 * (a - c) / (a - 2*b + c));
    if (estimate >= 0 && estimate < 2880) (high ? highs : lows).push(estimate);
  }
  result.KEY_HIGH = highs.join(',');
  result.KEY_LOW = lows.join(',');
  return result;
}

module.exports = {daylight: daylight, rain: rain, tides: tides};
