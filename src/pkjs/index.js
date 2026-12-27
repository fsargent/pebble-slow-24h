var config = require('./design.json');
var design = Number(localStorage.getItem('design')) || config.id;
// Migrate the old design-specific hand once, before a different dial is selected.
var hand = localStorage.getItem('hand');
if (hand !== 'black' && hand !== 'red') {
  hand = design === 2 || design === 3 ? 'black' : 'red';
  if (!config.demo) localStorage.setItem('hand', hand);
}
var generation = 0;
var forecast = require('./forecast');
var rates = [0, 0.1, 0.2, 0.5, 1, 2, 5];
var chances = [10, 20, 30, 40, 50, 60, 70, 80, 90];
function threshold(key, choices, fallback) {
  var raw = localStorage.getItem(key);
  return raw != null && choices.indexOf(Number(raw)) >= 0 ? Number(raw) : fallback;
}
function rateLimit() { return threshold('minRate', rates, 0.5); }
function chanceLimit() { return threshold('minChance', chances, 30); }

function picker(id, title, values, selected, unit) {
  return '<label>' + title + '<select style="margin-left:auto;font-size:16px" id="' + id + '">' +
    values.map(function(v) {
      return '<option value="' + v + '"' + (v === selected ? ' selected' : '') + '>' +
        (v ? v + unit : 'Any rain') + '</option>';
    }).join('') + '</select></label>';
}

function supportsLight() {
  var info = Pebble.getActiveWatchInfo && Pebble.getActiveWatchInfo();
  return !info || info.platform !== 'chalk';
}

function detailMode() {
  var saved = localStorage.getItem('detailMode');
  if (saved === '0' || saved === '1') return Number(saved);
  if (supportsLight()) return 2;
  return localStorage.getItem('tilt') === 'false' ? 0 : 1;
}

function preferences() {
  return {
    KEY_DESIGN: design,
    KEY_BLACK_HAND: hand === 'black' ? 1 : 0,
    KEY_TILT: detailMode(),
    KEY_USE_12H: localStorage.getItem('use12h') === 'true' ? 1 : 0,
    KEY_SHOW_OVERLAY: localStorage.getItem('showRain') === 'false' ? 0 : 1
  };
}

function request(url, callback) {
  var xhr = new XMLHttpRequest();
  xhr.open('GET', url);
  xhr.timeout = 20000;
  xhr.onerror = xhr.ontimeout = function() { console.log('Forecast unavailable'); };
  xhr.onload = function() {
    try {
      if (xhr.status !== 200) throw Error('HTTP ' + xhr.status);
      callback(JSON.parse(xhr.responseText));
    } catch (error) { console.log('Forecast: ' + error.message); }
  };
  xhr.send();
}

function send(message, delivered) {
  Pebble.sendAppMessage(message, delivered || function() {}, function() {
    console.log('Forecast delivery failed. Watch will retry.');
  });
}

function refresh() {
  if (config.demo) return;
  var current = ++generation;
  navigator.geolocation.getCurrentPosition(function(pos) {
    if (current !== generation) return;
    var lat = pos.coords.latitude;
    var query = '?latitude=' + lat.toFixed(3) + '&longitude=' + pos.coords.longitude.toFixed(3) +
      '&timezone=auto';
    var weather = 'https://api.open-meteo.com/v1/forecast' + query +
      '&daily=sunrise,sunset&forecast_days=' + (design === 3 ? 1 : 2);
    if (design === 5) weather += '&minutely_15=rain,showers';
    else if (design === 4) weather += '&minutely_15=precipitation_probability';
    else if (design !== 3) weather += '&hourly=precipitation_probability';
    request(weather, function(data) {
      if (current !== generation) return;
      var sun = forecast.daylight(data, lat);
      if (design !== 3) {
        try {
          var rain = forecast.rain(data, design, rateLimit(), chanceLimit());
          Object.keys(rain).forEach(function(key) { sun[key] = rain[key]; });
        } catch (error) { console.log(error.message); }
        send(sun);
        return;
      }
      // A slow or unavailable marine service must never block daylight.
      send(sun, function() {
        if (current !== generation) return;
        request('https://marine-api.open-meteo.com/v1/marine' + query +
          '&past_days=1&forecast_days=2&hourly=sea_level_height_msl', function(marine) {
          if (current !== generation) return;
          send(forecast.tides(marine.hourly, data.daily.sunrise[0].slice(0, 10)));
        });
      });
    });
  }, function(err) { console.log('Location unavailable: ' + err.message); },
  {timeout: 15000, maximumAge: 300000});
}

function sync() {
  if (!config.demo) send(preferences(), refresh);
}

Pebble.addEventListener('ready', sync);
Pebble.addEventListener('appmessage', function(e) {
  if (e.payload.KEY_REFRESH) sync();
});

var faces = [
  ['Full dial', 'Blue sectors show hourly precipitation probability across the dial.'],
  ['Outer ring', 'A white centre with daylight around the edge and hourly rain probability inside.'],
  ['Tides', 'Bar length shows sea level. Reveal details for estimated high and low times. + means tomorrow. Do not use for navigation.'],
  ['Rain rim', 'Five shades around the edge show precipitation probability in 15-minute intervals. Darker blues start at 10%, 30%, 50%, 70% and 90%.'],
  ['Rainfall', 'Taller, darker blue bars mean heavier rain in each 15-minute interval. The scale tops out at 4 mm/h.']
];

Pebble.addEventListener('showConfiguration', function() {
  var options = preferences();
  var html = '<!doctype html><meta name="viewport" content="width=device-width,initial-scale=1">' +
    '<style>body{font:16px/1.4 -apple-system,sans-serif;margin:20px;background:#f3f5f7;color:#142535}' +
    'label{display:flex;align-items:center;background:white;padding:12px;border-radius:12px;margin:8px 0}' +
    'input{margin:0 14px 0 0;min-width:21px;height:21px;accent-color:#0067ab}' +
    'small{display:block;color:#495e70}button{width:100%;background:#0067ab;color:white;border:none;' +
    'padding:14px;font-size:17px;border-radius:12px}h2{margin:0}h3{margin-bottom:6px}</style>' +
    '<h2>SingleHanded</h2><h3>Dial</h3>';
  faces.forEach(function(face, index) {
    html += '<label><input type="radio" name="face" value="' + (index+1) + '"' +
      (design === index+1 ? ' checked' : '') + '><span><b>' + face[0] +
      '</b><small>' + face[1] + '</small></span></label>';
  });
  html += '<h3>Display</h3><label>Hand<select id="hand" style="margin-left:auto;font-size:16px">' +
    '<option value="red"' + (hand === 'red' ? ' selected' : '') + '>Red · fine tip</option>' +
    '<option value="black"' + (hand === 'black' ? ' selected' : '') + '>Black · tapered</option></select></label>' +
    '<label><input id="hours" type="checkbox"' +
    (options.KEY_USE_12H ? ' checked' : '') + '>12-hour numerals</label>' +
    '<label><input id="overlay" type="checkbox"' + (options.KEY_SHOW_OVERLAY ? ' checked' : '') +
    '>Show forecast</label>' +
    '<label>Digital details<select id="mode" style="margin-left:auto;font-size:16px">' +
    (supportsLight() ? '<option value="2"' + (options.KEY_TILT === 2 ? ' selected' : '') + '>Backlight + 1 sec</option>' : '') +
    '<option value="1"' + (options.KEY_TILT === 1 ? ' selected' : '') + '>Tilt and hold</option>' +
    '<option value="0"' + (options.KEY_TILT === 0 ? ' selected' : '') + '>Wrist flick</option></select></label>' +
    (supportsLight() ? '<small>Backlight mode shows the time and date after one second and hides them when the light goes out.</small>' : '') +
    '<h3>Rain filters</h3>' +
    picker('minRate', 'Rainfall minimum', rates, rateLimit(), ' mm/h') +
    picker('minChance', 'Minimum chance', chances, chanceLimit(), '%') +
    '<small>Rainfall uses mm/h. Rain rim uses chance. Full dial and Outer ring already start at 30% and follow higher limits. Tides is unaffected.</small>' +
    '<button id="save">Save</button>' +
    '<p><small>Your coordinates go to Open-Meteo for local forecasts. Only Tides uses the marine service.</small></p>' +
    '<script>document.getElementById("save").onclick=function(){var result={' +
    'design:Number(document.querySelector("input[name=face]:checked").value),' +
    'hand:document.getElementById("hand").value,' +
    'minRate:Number(document.getElementById("minRate").value),minChance:Number(document.getElementById("minChance").value),' +
    'detailMode:Number(document.getElementById("mode").value),use12h:document.getElementById("hours").checked,showRain:document.getElementById("overlay").checked};' +
    'document.location="pebblejs://close#"+encodeURIComponent(JSON.stringify(result))}</script>';
  Pebble.openURL('data:text/html;charset=utf-8,' + encodeURIComponent(html));
});

Pebble.addEventListener('webviewclosed', function(e) {
  if (!e || !e.response || e.response === 'CANCELLED') return;
  var cfg;
  try { cfg = JSON.parse(decodeURIComponent(e.response)); } catch (error) { return; }
  if (!cfg || !faces[cfg.design - 1]) return;
  generation++;
  design = Number(cfg.design);
  if (cfg.hand === 'black' || cfg.hand === 'red') {
    hand = cfg.hand;
    localStorage.setItem('hand', hand);
  }
  if (rates.indexOf(cfg.minRate) >= 0) localStorage.setItem('minRate', cfg.minRate);
  if (chances.indexOf(cfg.minChance) >= 0) localStorage.setItem('minChance', cfg.minChance);
  if ([0,1,2].indexOf(cfg.detailMode) >= 0) localStorage.setItem('detailMode', cfg.detailMode);
  else if (typeof cfg.tilt === 'boolean') localStorage.setItem('detailMode', cfg.tilt ? 1 : 0);
  if (typeof cfg.tilt === 'boolean') localStorage.setItem('tilt', cfg.tilt);
  localStorage.setItem('design', design);
  localStorage.setItem('use12h', cfg.use12h);
  localStorage.setItem('showRain', cfg.showRain);
  sync();
});
