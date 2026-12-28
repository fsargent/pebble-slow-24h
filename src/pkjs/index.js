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
var delays = [0, 0.5, 1, 1.5, 2, 3, 5];
var limits = [0, 2, 3, 5, 6, 10, 15];
var rates = [0, 0.1, 0.2, 0.5, 1, 2, 5];
var chances = [10, 20, 30, 40, 50, 60, 70, 80, 90];
function threshold(key, choices, fallback) {
  var raw = localStorage.getItem(key);
  return raw != null && choices.indexOf(Number(raw)) >= 0 ? Number(raw) : fallback;
}
function rateLimit() { return threshold('minRate', rates, 0.5); }
function chanceLimit() { return threshold('minChance', chances, 30); }

function picker(id, title, values, selected, unit, zero) {
  return '<label>' + title + '<select id="' + id + '">' +
    values.map(function(v) {
      return '<option value="' + v + '"' + (v === selected ? ' selected' : '') + '>' +
        (v ? v + unit : (zero || 'Any rain')) + '</option>';
    }).join('') + '</select></label>';
}

function supportsLight() {
  var info = Pebble.getActiveWatchInfo && Pebble.getActiveWatchInfo();
  return !info || info.platform !== 'chalk';
}

function detailMode() {
  var saved = String(localStorage.getItem('detailMode'));
  if (saved === '0' || saved === '1' || saved === '3' || saved === '4') return Number(saved);
  if (supportsLight()) return saved === '5' ? 5 : 2;
  return localStorage.getItem('tilt') === 'false' ? 0 : 1;
}

function trackMoon() { return localStorage.getItem('moon') !== 'false'; }

function preferences() {
  return {
    KEY_DESIGN: design,
    KEY_MOON: trackMoon() ? 1 : 0,
    KEY_BLACK_HAND: hand === 'black' ? 1 : 0,
    KEY_TILT: detailMode(),
    KEY_HINT_DELAY: Math.round(threshold('hintDelay', delays, 1) * 10),
    KEY_HINT_LIMIT: threshold('hintLimit', limits, 0),
    KEY_USE_12H: localStorage.getItem('use12h') === 'true' ? 1 : 0,
    KEY_SHOW_OVERLAY: localStorage.getItem('showRain') === 'false' ? 0 : 1
  };
}

function request(url, callback) {
  var xhr = new XMLHttpRequest();
  xhr.open('GET', url);
  xhr.timeout = 20000;
  xhr.onerror = xhr.ontimeout = function() {
    console.log('Forecast unavailable');
  };
  xhr.onload = function() {
    try {
      if (xhr.status !== 200) throw Error('HTTP ' + xhr.status);
      callback(JSON.parse(xhr.responseText));
    } catch (error) {
      console.log('Forecast: ' + error.message);
    }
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
    if (trackMoon()) {
      try {
        var lunar = require('./moon')(lat, pos.coords.longitude, new Date());
        var resume = function() {
          if (current === generation) fetchWeather(current, lat, pos.coords.longitude);
        };
        Pebble.sendAppMessage(lunar, resume, resume);
        return;
      } catch (error) { console.log('Moon: ' + error.message); }
    }
    fetchWeather(current, lat, pos.coords.longitude);
  }, function(err) { console.log('Location unavailable: ' + err.message); },
  {timeout: 15000, maximumAge: 300000});
}

function fetchWeather(current, lat, longitude) {
  var query = '?latitude=' + lat.toFixed(3) + '&longitude=' + longitude.toFixed(3) +
    '&timezone=auto';
  var hidden = localStorage.getItem('showRain') === 'false';
  var weather = 'https://api.open-meteo.com/v1/forecast' + query +
    '&daily=sunrise,sunset&forecast_days=' + (design === 3 || hidden ? 1 : 2);
  if (!hidden && design === 5) weather += '&minutely_15=rain,showers';
  else if (!hidden && design === 4) weather += '&minutely_15=precipitation_probability';
  else if (!hidden && design !== 3) weather += '&hourly=precipitation_probability';
  request(weather, function(data) {
    if (current !== generation) return;
    var sun = forecast.daylight(data, lat);
    if (hidden) {
      // Mark a daylight-only update complete without displaying old bars.
      for (var i=0; i<(design >= 4 ? 12 : 3); i++) sun['KEY_LEVELS_'+i] = 0;
      send(sun);
      return;
    }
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
}

var syncId = 0;
function sync(preview) {
  if (config.demo) return;
  var id = ++syncId, options = preferences();
  if (preview === true && options.KEY_TILT === 4) options.KEY_PREVIEW_ZOOM = 1;
  function attempt(retries) {
    if (id !== syncId) return;
    Pebble.sendAppMessage(options, function() {
      if (id === syncId) refresh();
    }, function() {
      if (retries) setTimeout(function() { attempt(retries - 1); }, 800);
      else console.log('Settings delivery failed');
    });
  }
  attempt(2);
}

Pebble.addEventListener('ready', sync);
Pebble.addEventListener('appmessage', function(e) {
  if (e.payload.KEY_REFRESH) refresh();
});

var faces = [
  ['Full dial', 'Blue sectors show the hourly chance of rain.'],
  ['Outer ring', 'Daylight and hourly rain wrap around a white centre.'],
  ['Tides', 'Bar length shows sea level. Reveal details for high and low times.'],
  ['Rain rim', 'Darker blue means rain is more likely. Each segment spans 15 minutes.'],
  ['Rainfall', 'Taller bars show heavier rain in each 15-minute interval.']
];

Pebble.addEventListener('showConfiguration', function() {
  var options = preferences();
  var theme = localStorage.getItem('appearance');
  var html = '<!doctype html><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">' +
    '<meta name="color-scheme" content="light dark"><style>' + config.css + '</style>' +
    '<h2>SingleHanded</h2>' +
    '<label>Settings theme<select id="appearance">' +
    '<option value="auto">System</option>' +
    '<option value="light"' + (theme === 'light' ? ' selected' : '') + '>Light</option>' +
    '<option value="dark"' + (theme === 'dark' ? ' selected' : '') + '>Dark</option></select></label>' +
    '<h3>Dial</h3>';
  faces.forEach(function(face, index) {
    html += '<label class="dial"><input type="radio" name="face" value="' + (index+1) + '"' +
      (design === index+1 ? ' checked' : '') + '><img alt="" width="260" height="260" src="data:image/png;base64,' +
      config.previews[index] + '"><span><b>' + face[0] +
      '</b><small>' + face[1] + '</small></span></label>';
  });
  html += '<small>Previews use sample forecasts. Tide estimates are for reference only. Do not use for navigation.</small>';
  html += '<h3>Display</h3><label>Hand<select id="hand">' +
    '<option value="red"' + (hand === 'red' ? ' selected' : '') + '>Red · fine tip</option>' +
    '<option value="black"' + (hand === 'black' ? ' selected' : '') + '>Black · tapered</option></select></label>' +
    '<label><input id="hours" type="checkbox"' +
    (options.KEY_USE_12H ? ' checked' : '') + '>12-hour numerals</label>' +
    '<label><input id="overlay" type="checkbox"' + (options.KEY_SHOW_OVERLAY ? ' checked' : '') +
    '>Show forecast</label>' +
    '<label><input id="moon" type="checkbox"' + (options.KEY_MOON ? ' checked' : '') +
    '>Moon tracking</label><small>Show the lunar arc, phase and rise/set times. Calculated on your phone.</small>' +
    '<div class="details"><label>Digital details<select id="mode" aria-describedby="hintHelp">' +
    (supportsLight() ? '<option value="2"' + (options.KEY_TILT === 2 ? ' selected' : '') + '>Backlight</option>' : '') +
    '<option value="1"' + (options.KEY_TILT === 1 ? ' selected' : '') + '>Tilt and hold</option>' +
    '<option value="0"' + (options.KEY_TILT === 0 ? ' selected' : '') + '>Wrist flick</option>' +
    '<option value="4"' + (options.KEY_TILT === 4 ? ' selected' : '') + '>Tap to zoom</option>' +
    (supportsLight() ? '<option value="5"' + (options.KEY_TILT === 5 ? ' selected' : '') + '>Zoom on backlight</option>' : '') +
    '<option value="3"' + (options.KEY_TILT === 3 ? ' selected' : '') + '>Off</option></select></label><small id="hintHelp"></small></div>' +
    '<div id="hintTiming"><div id="raiseTiming">' +
    picker('hintDelay', 'Show after', delays, options.KEY_HINT_DELAY / 10, ' sec', 'Immediately') +
    '</div>' + picker('hintLimit', 'Show for', limits, options.KEY_HINT_LIMIT, ' sec', 'Automatic') +
    '</div>' +
    '<h3>Rain filters</h3>' +
    picker('minRate', 'Rainfall minimum', rates, rateLimit(), ' mm/h') +
    picker('minChance', 'Minimum chance', chances, chanceLimit(), '%') +
    '<small>Rainfall uses mm/h. Rain rim uses chance. Full dial and Outer ring already start at 30% and follow higher limits. Tides is unaffected.</small>' +
    '<button id="save">Save</button>' +
    '<p><small>Open-Meteo uses your location for daylight and forecasts. Only Tides uses its marine service.</small></p>' +
    '<script>var theme=document.getElementById("appearance"),system=window.matchMedia("(prefers-color-scheme: dark)");' +
    'function applyTheme(){document.documentElement.dataset.theme=theme.value==="auto"?(system.matches?"dark":"light"):theme.value;}' +
    'theme.onchange=applyTheme;if(system.addEventListener)system.addEventListener("change",applyTheme);else if(system.addListener)system.addListener(applyTheme);applyTheme();var mode=document.getElementById("mode");function timing(){' +
    'document.getElementById("hintTiming").style.display=mode.value==="3"?"none":"block";' +
    'document.getElementById("raiseTiming").style.display=(mode.value==="0"||mode.value==="4")?"none":"block";' +
    'document.getElementById("hintHelp").textContent=[' +
    '"Flick your wrist to show the time and date. Flick again to dismiss. Automatic lasts 6 seconds.",' +
    '"Raise your wrist and hold it steady to see the time and date. Lower it to dismiss.",' +
    '"Show the time and date while the backlight is on. Choose a delay shorter than the backlight duration.",' +
    '"Keep the dial clear. Raising your wrist, flicking it or turning on the backlight won’t show digital details.",' +
    '"Save to preview. Hold still and tap the glass to magnify the dial 4×. Tap again to dismiss. Motion sensing uses extra battery.",' +
    '"Magnify the dial 4× while the backlight is on. Choose Immediately for the fastest response."' +
    '][mode.value];}' +
    'mode.onchange=timing;timing();document.getElementById("save").onclick=function(){var result={' +
    'appearance:theme.value,design:Number(document.querySelector("input[name=face]:checked").value),' +
    'moon:document.getElementById("moon").checked,hand:document.getElementById("hand").value,' +
    'minRate:Number(document.getElementById("minRate").value),minChance:Number(document.getElementById("minChance").value),' +
    'hintDelay:Number(document.getElementById("hintDelay").value),hintLimit:Number(document.getElementById("hintLimit").value),' +
    'detailMode:Number(document.getElementById("mode").value),use12h:document.getElementById("hours").checked,showRain:document.getElementById("overlay").checked};' +
    'document.location="pebblejs://close#s2_"+[result.design,result.detailMode,result.hintDelay,result.hintLimit,result.hand,result.appearance,result.minRate,result.minChance,+result.moon,+result.use12h,+result.showRain].join("_")}</script>';
  Pebble.openURL('data:text/html;charset=utf-8,' + encodeURIComponent(html));
});

// Keep the URL fragment short and free of escaping across phone webviews.
// Also accept the JSON returned by an already-open older settings page.
function readSettings(response) {
  if (typeof response === 'object') return response;
  var raw = String(response).replace(/^.*#/, '').trim();
  for (var i = 0; i < 3; i++) {
    if (raw.indexOf('s2_') === 0) {
      var f = raw.split('_');
      if (f.length !== 12 || !/^[1-5]$/.test(f[1]) || !/^[0-5]$/.test(f[2])) return null;
      return {design:+f[1], detailMode:+f[2], hintDelay:+f[3], hintLimit:+f[4],
        hand:f[5], appearance:f[6], minRate:+f[7], minChance:+f[8],
        moon:f[9] === '1', use12h:f[10] === '1', showRain:f[11] === '1'};
    }
    if (raw.charAt(0) === '{') return JSON.parse(raw);
    raw = raw.charAt(0) === '"' ? JSON.parse(raw) : decodeURIComponent(raw);
  }
  return null;
}

Pebble.addEventListener('webviewclosed', function(e) {
  if (!e || !e.response || e.response === 'CANCELLED') return;
  var cfg;
  try { cfg = readSettings(e.response); } catch (error) { return; }
  if (!cfg || !faces[cfg.design - 1]) return;
  generation++;
  design = Number(cfg.design);
  if (cfg.hand === 'black' || cfg.hand === 'red') {
    hand = cfg.hand;
    localStorage.setItem('hand', hand);
  }
  if (['auto','dark','light'].indexOf(cfg.appearance) >= 0) localStorage.setItem('appearance',cfg.appearance);
  if (typeof cfg.moon === 'boolean') localStorage.setItem('moon', cfg.moon);
  if (rates.indexOf(cfg.minRate) >= 0) localStorage.setItem('minRate', cfg.minRate);
  if (chances.indexOf(cfg.minChance) >= 0) localStorage.setItem('minChance', cfg.minChance);
  if (delays.indexOf(cfg.hintDelay) >= 0) localStorage.setItem('hintDelay', cfg.hintDelay);
  if (limits.indexOf(cfg.hintLimit) >= 0) localStorage.setItem('hintLimit', cfg.hintLimit);
  if ([0,1,2,3,4,5].indexOf(cfg.detailMode) >= 0) localStorage.setItem('detailMode', String(cfg.detailMode));
  else if (typeof cfg.tilt === 'boolean') localStorage.setItem('detailMode', cfg.tilt ? 1 : 0);
  if (typeof cfg.tilt === 'boolean') localStorage.setItem('tilt', cfg.tilt);
  localStorage.setItem('design', design);
  localStorage.setItem('use12h', cfg.use12h);
  localStorage.setItem('showRain', cfg.showRain);
  sync(true);
});
