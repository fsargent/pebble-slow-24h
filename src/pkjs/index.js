var config = require('./design.json');
// Match the watch's OUTER, BARS and WHITE_CENTER flags.
function layout(id) {
  if (id >= 16 && id <= 23) return id;
  return [0, 17, 20, 22, 17, 19, 22][id];
}
var saved = Number(localStorage.getItem('design')) || config.id;
var design = layout(saved) || 18;
var tides = saved === 3 || localStorage.getItem('tides') === 'true';
var colors = Number(localStorage.getItem('dialColors') || '63') & 4095;
// The first hand is local. Each ten-character record encodes a city,
// a six-bit colour plus the thick flag, and an optional four-letter label.
function validHands(value) {
  if (typeof value !== 'string' || !/^(?:[0-9]{6}[A-Z-]{4}){1,6}$/.test(value)) return false;
  var seen = {};
  for (var i = 0; i < value.length; i += 10) {
    var id = +value.slice(i, i + 3);
    if ((i === 0) !== (id === 0) || !config.zones.catalog[id] || seen[id]) return false;
    if (+value.slice(i+3, i+6) > 127 || !/^[A-Z]*-*$/.test(value.slice(i+6, i+10))) return false;
    seen[id] = true;
  }
  return true;
}

var hands = localStorage.getItem('hands');
if (!validHands(hands)) {
  hands = localStorage.getItem('hand') === 'black' ? '000064----' : '000048----';
  var old = localStorage.getItem('zoneLines') || '';
  if (/^(?:[0-9]{3}[0-4][A-Z-]{4}){1,5}$/.test(old)) {
    var previous = hands;
    for (var i = 0; i < old.length; i += 8) {
      previous += old.slice(i,i+3) + ['007','052','009','039','054'][+old[i+3]] + old.slice(i+4,i+8);
    }
    if (validHands(previous)) hands = previous;
  }
}

function zoneChoices() {
  var now = Math.floor(Date.now() / 60000);
  var offsets = config.zones.rules.map(function(rule) {
    var i = 0;
    while (i + 1 < rule.length && rule[i + 1][0] <= now) i++;
    return rule[i][1];
  });
  return config.zones.catalog.map(function(city) {
    var offset = offsets[city[2]], names = city[3];
    return [city[0], city[1], offset, names[offset], Object.keys(names).map(function(key) {
      return names[key];
    }).join('/'), city[2]];
  });
}

var generation = 0, previewLocation;
var forecast = require('./forecast');
var delays = [0, 0.5, 1, 1.5, 2, 3, 5];
var limits = [0, 2, 3, 5, 6, 10, 15];
var rates = [0, 0.1, 0.2, 0.5, 1, 2, 5];
var chances = [10, 20, 30, 40, 50, 60, 70, 80, 90];
function threshold(key, choices, fallback) {
  var raw = localStorage.getItem(key);
  return raw != null && choices.indexOf(Number(raw)) >= 0 ? Number(raw) : fallback;
}
// Older settings saved the default on every Save, even for unrelated edits.
if (!localStorage.getItem('rainDefault205')) {
  if (localStorage.getItem('minRate') === '0.5') localStorage.setItem('minRate', '0.1');
  localStorage.setItem('rainDefault205', '1');
}
function rateLimit() { return threshold('minRate', rates, 0.1); }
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
  if (saved === '4') return 3; // Old tap-only mode had no digital hint.
  if (saved === '0' || saved === '1' || saved === '3') return Number(saved);
  if (supportsLight()) return saved === '5' ? 5 : 2;
  return localStorage.getItem('tilt') === 'false' ? 0 : 1;
}

function moonMode() {
  var saved = localStorage.getItem('moon');
  if (saved === 'false') return 0; // Previous tracking switch.
  return /^[0-3]$/.test(saved) ? +saved : 1;
}
function trackMoon() { return moonMode() !== 0; }

function preferences() {
  var legacyTap = localStorage.getItem('detailMode') === '4';
  return {
    KEY_DESIGN: design | (tides ? 8 : 0),
    KEY_TICKS_OUTSIDE: localStorage.getItem('ticksOutside') == null ? (design & 1) :
      Number(localStorage.getItem('ticksOutside')) & 1,
    KEY_DIAL_COLORS: colors,
    KEY_HANDS: hands,
    KEY_MOON: moonMode(),
    KEY_TILT: detailMode(),
    KEY_TAP_ZOOM: legacyTap || localStorage.getItem('tapZoom') === 'true' ? 1 : 0,
    KEY_ZOOM_LIMIT: threshold(legacyTap ? 'hintLimit' : 'zoomLimit', limits, 6) || 6,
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

function refresh(requestType) {
  var moonOnly = requestType === 2, weatherOnly = requestType === 3;
  if (config.demo || (moonOnly && !trackMoon())) return;
  var current = moonOnly ? generation : ++generation;
  navigator.geolocation.getCurrentPosition(function(pos) {
    if (current !== generation) return;
    var lat = pos.coords.latitude;
    previewLocation = [lat, pos.coords.longitude].map(function(v) { return Math.round(v * 100) / 100; });
    if (!weatherOnly && trackMoon()) {
      try {
        var lunar = require('./moon')(lat, pos.coords.longitude, new Date());
        var resume = function() {
          if (!moonOnly && current === generation) fetchWeather(current, lat, pos.coords.longitude);
        };
        function deliver(retries) {
          if (current !== generation) return;
          Pebble.sendAppMessage(lunar, resume, function() {
            if (retries) setTimeout(function() { deliver(retries - 1); }, 800);
            else resume();
          });
        }
        deliver(2);
        return;
      } catch (error) { console.log('Moon: ' + error.message); }
    }
    if (!moonOnly) fetchWeather(current, lat, pos.coords.longitude);
  }, function(err) { console.log('Location unavailable: ' + err.message); },
  {timeout: 15000, maximumAge: 300000});
}

function fetchWeather(current, lat, longitude) {
  var query = '?latitude=' + lat.toFixed(3) + '&longitude=' + longitude.toFixed(3) +
    '&timezone=auto';
  var hidden = localStorage.getItem('showRain') === 'false';
  var weather = 'https://api.open-meteo.com/v1/forecast' + query +
    '&daily=sunrise,sunset&forecast_days=' + (tides || hidden ? 1 : 2);
  if (!hidden && !tides) weather += design & 2 ? '&minutely_15=rain,showers' : '&minutely_15=precipitation_probability';
  request(weather, function(data) {
    if (current !== generation) return;
    var sun = forecast.daylight(data, lat);
    if (hidden) {
      // Mark a daylight-only update complete without displaying old bars.
      for (var i=0; i<(tides ? 3 : 12); i++) sun['KEY_LEVELS_'+i] = 0;
      send(sun);
      return;
    }
    if (!tides) {
      try {
        var rain = forecast.rain(data, !!(design & 2), rateLimit(), chanceLimit());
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
  if (preview === true && options.KEY_TAP_ZOOM) options.KEY_PREVIEW_ZOOM = 1;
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
  if (e.payload.KEY_REFRESH) refresh(e.payload.KEY_REFRESH);
});

function segments(title, name, bit, left, right, selected) {
  return '<fieldset><legend>' + title + '</legend><div class="segments">' +
    [left, right].map(function(label, index) {
      var value = index * bit;
      return '<label><input type="radio" name="' + name + '" value="' + value + '"' +
        (((selected == null ? design : selected) & bit) === value ? ' checked' : '') + '><span>' + label + '</span></label>';
    }).join('') + '</div></fieldset>';
}

Pebble.addEventListener('showConfiguration', function() {
  var options = preferences();
  var html = '<!doctype html><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">' +
    '<meta name="color-scheme" content="light dark"><style>' + config.css + '</style>' +
    '<h2>SingleHanded</h2>' +
    '<h3>Watch face</h3><div class="details dial">' +
    '<canvas id="sample" width="520" height="520" aria-label="Sample dial preview"></canvas>' +
    '<div class="scrub"><div><strong id="place"></strong><button id="now">Now</button></div>' +
    '<label>Time<input type="range" id="previewTime" min="0" max="1439"><output></output></label>' +
    '<label>Date<input type="range" id="previewDate" min="1" max="365"><output></output></label>' +
    '<small id="moonStatus"></small><small id="sampleHelp"></small></div>' +
    '<label>Moon display<select id="moon">' +
    ['Off','Outer rim','Inner rim','Moon centre'].map(function(name, n) {
      return '<option value="' + n + '"' + (options.KEY_MOON === n ? ' selected' : '') + '>' + name + '</option>';
    }).join('') + '</select></label>' +
    '<small id="moonHelp">The lavender arc marks moonrise to moonset. The Moon rises on the left and sets on the right. It dims below the horizon and reaches the bottom at its lowest point.</small>' +
    segments('Time format', 'hours', 1, '24-hour', '12-hour', options.KEY_USE_12H) +
    segments('Marking order', 'order', 1, 'Numerals outside', 'Ticks outside', options.KEY_TICKS_OUTSIDE) +
    segments('Forecast position', 'position', 1, 'Inner', 'Outer') +
    segments('Forecast style', 'style', 2, 'Rim', 'Bars') +
    segments('Background', 'background', 4, 'Day &amp; night', 'White centre') +
    '<div class="swatches"><button id="day">Day</button><button id="night">Night</button></div>' +
    '<div id="palette" hidden></div><button id="resetColors">Reset colours</button></div>';
  html += '<section class="zones"><h3>Hands</h3>' +
    '<small>Up to five extra hands. Differences are relative to your phone. Matching times share a hand.</small>' +
    '<div id="zoneList"></div><button id="addZone">+ Add time zone</button>' +
    '<div id="zoneSearch" hidden><input type="search" id="query" aria-label="Search time zones" placeholder="City, country, PST or UTC+5:30">' +
    '<div id="results"></div><button id="cancelZone">Cancel</button></div></section>';
  html += '<h3>Display</h3>' +
    '<div class="details"><label>Digital details<select id="mode" aria-describedby="hintHelp">' +
    (supportsLight() ? '<option value="2"' + (options.KEY_TILT === 2 ? ' selected' : '') + '>Backlight</option>' : '') +
    '<option value="1"' + (options.KEY_TILT === 1 ? ' selected' : '') + '>Tilt and hold</option>' +
    '<option value="0"' + (options.KEY_TILT === 0 ? ' selected' : '') + '>Wrist flick</option>' +
    (supportsLight() ? '<option value="5"' + (options.KEY_TILT === 5 ? ' selected' : '') + '>Zoom on backlight</option>' : '') +
    '<option value="3"' + (options.KEY_TILT === 3 ? ' selected' : '') + '>Off</option></select></label><small id="hintHelp"></small></div>' +
    '<div id="hintTiming"><div id="raiseTiming">' +
    picker('hintDelay', 'Show after', delays, options.KEY_HINT_DELAY / 10, ' sec', 'Immediately') +
    '</div>' + picker('hintLimit', 'Show for', limits, options.KEY_HINT_LIMIT, ' sec', 'Automatic') +
    '</div>' +
    '<div class="details"><label><input type="checkbox" id="tapZoom"' + (options.KEY_TAP_ZOOM ? ' checked' : '') +
    '>Tap to zoom</label><small>Tap the glass to zoom 4×. Tap again to dismiss. Works with digital details off. Uses extra battery.</small></div>' +
    '<div id="zoomTiming">' + picker('zoomLimit', 'Zoom duration', limits.slice(1), options.KEY_ZOOM_LIMIT, ' sec') + '</div>' +
    '<h3>Forecast</h3>' +
    '<label><input id="overlay" type="checkbox"' + (options.KEY_SHOW_OVERLAY ? ' checked' : '') +
    '>Show forecast</label>' +
    '<div id="forecastOptions"><div class="details"><label><input id="tides" type="checkbox"' +
    (tides ? ' checked' : '') + '>Show tides instead of rain</label>' +
    '<small>Keep this dial and show hourly sea levels. Taller bars or a darker rim indicate higher water. Do not use for navigation.</small></div>' +
    '<div id="filters"><h3>Rain filters</h3>' +
    picker('minRate', 'Rainfall minimum', rates, rateLimit(), ' mm/h') +
    picker('minChance', 'Minimum chance', chances, chanceLimit(), '%') +
    '<small>Rain refreshes every 30 minutes. Bars use the rainfall minimum. Rim uses minimum chance.</small></div></div>' +
    '<button id="save">Save</button>' +
    '<p><small>Open-Meteo uses your location for daylight and forecasts. Only Tides uses its marine service.</small></p>' +
    '<script>' + config.astronomy + '</script>' +
    '<script>var previewClock=' + config.preview + ';var previewLocation=' + JSON.stringify(previewLocation || null) +
    ';var previewMoon=(function(module,require){' + config.moon + ';return module.exports;})({},function(){return Astronomy;});' +
    'var previewRules=' + JSON.stringify(config.zones.rules) + ';var dial=(' + config.dial + ')(' + colors + ',' + JSON.stringify(config.swatches) + ');</script>' +
    '<script>var handValue=' + JSON.stringify(hands) + ';(' + config.picker + ')(' + JSON.stringify(zoneChoices()) + ',dial);</script>' +
    '<script>var tideSwitch=document.getElementById("tides"),overlay=document.getElementById("overlay");' +
    'function forecastOptions(){document.getElementById("forecastOptions").hidden=!overlay.checked;document.getElementById("filters").hidden=tideSwitch.checked;}' +
    'overlay.onchange=tideSwitch.onchange=forecastOptions;forecastOptions();' +
    'var mode=document.getElementById("mode"),zoom=document.getElementById("tapZoom");function timing(){document.getElementById("zoomTiming").style.display=zoom.checked?"block":"none";' +
    'document.getElementById("hintTiming").style.display=mode.value==="3"?"none":"block";' +
    'document.getElementById("raiseTiming").style.display=mode.value==="0"?"none":"block";' +
    'document.getElementById("hintHelp").textContent=[' +
    '"Flick your wrist to show the time and date. Flick again to dismiss. Automatic lasts 6 seconds.",' +
    '"Raise your wrist and hold it steady to see the time and date. Lower it to dismiss.",' +
    '"Show the time and date while the backlight is on. Choose a delay shorter than the backlight duration.",' +
    '"Keep the dial clear. Raising your wrist, flicking it or turning on the backlight won’t show digital details.",' +
    '"",' +
    '"Magnify the dial 4× while the backlight is on. Choose Immediately for the fastest response."' +
    '][mode.value];}' +
    'zoom.onchange=mode.onchange=timing;timing();document.getElementById("save").onclick=function(){var result={' +
    'design:dial.layout(),' +
    'moon:+document.getElementById("moon").value,' +
    'minRate:Number(document.getElementById("minRate").value),minChance:Number(document.getElementById("minChance").value),' +
    'hintDelay:Number(document.getElementById("hintDelay").value),hintLimit:Number(document.getElementById("hintLimit").value),' +
    'tapZoom:zoom.checked,zoomLimit:Number(document.getElementById("zoomLimit").value),detailMode:Number(document.getElementById("mode").value),use12h:dial.hours(),showRain:document.getElementById("overlay").checked};' +
    'document.location="pebblejs://close#s7_"+[result.design,result.detailMode,result.hintDelay,result.hintLimit,handValue,+tideSwitch.checked,result.minRate,result.minChance,+result.moon,+result.use12h,+result.showRain,+result.tapZoom,result.zoomLimit,dial.colors(),dial.order()].join("_")}</script>';
  Pebble.openURL('data:text/html;charset=utf-8,' + encodeURIComponent(html));
});

// Keep the URL fragment short and free of escaping across phone webviews.
// Also accept the JSON returned by an already-open older settings page.
function readSettings(response) {
  if (typeof response === 'object') return response;
  var raw = String(response).replace(/^.*#/, '').trim();
  for (var i = 0; i < 3; i++) {
    if (/^s[237]_/.test(raw)) {
      var f = raw.split('_');
      var modern = f[0] === 's7', independent = modern || f[0] === 's3';
      var hasOrder = modern && f.length === 16;
      if (!/^[0-3]$/.test(f[9])) return null;
      if (hasOrder && !/^[01]$/.test(f[15])) return null;
      if (modern && !/^[01]$/.test(f[6])) return null;
      if (modern && (!validHands(f[5]) || !/^\d{1,4}$/.test(f[14]) || +f[14] > 4095)) return null;
      if (independent && (!/^[01]$/.test(f[12]) || limits.slice(1).indexOf(+f[13]) < 0)) return null;
      if (f.length !== (hasOrder ? 16 : modern ? 15 : independent ? 14 : 12) || !layout(+f[1]) || !/^[0-5]$/.test(f[2])) return null;
      return {ticksOutside:hasOrder ? +f[15] : undefined, colors:modern ? +f[14] : undefined, hands:modern ? f[5] : undefined, design:+f[1], detailMode:+f[2], hintDelay:+f[3], hintLimit:+f[4],
        tides:modern && f[6] === '1', minRate:+f[7], minChance:+f[8],
        tapZoom:independent ? f[12] === '1' : +f[2] === 4, zoomLimit:independent ? +f[13] : undefined,
        moon:+f[9], use12h:f[10] === '1', showRain:f[11] === '1'};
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
  if (!cfg || !layout(+cfg.design)) return;
  generation++;
  if (validHands(cfg.hands)) {
    hands = cfg.hands;
    localStorage.setItem('hands', hands);
  }
  var wasZoom = preferences().KEY_TAP_ZOOM;
  if (cfg.detailMode === 4) {
    cfg.tapZoom = true;
    cfg.zoomLimit = cfg.hintLimit || 6;
    cfg.detailMode = 3;
  }
  if (typeof cfg.tapZoom === 'boolean') localStorage.setItem('tapZoom', String(cfg.tapZoom));
  if (limits.slice(1).indexOf(cfg.zoomLimit) >= 0) localStorage.setItem('zoomLimit', cfg.zoomLimit);
  tides = +cfg.design === 3 || cfg.tides === true;
  design = layout(+cfg.design);
  if (cfg.ticksOutside === 0 || cfg.ticksOutside === 1) localStorage.setItem('ticksOutside', String(cfg.ticksOutside));
  if (typeof cfg.colors === 'number') {
    colors = cfg.colors & 4095;
    localStorage.setItem('dialColors', String(colors));
  }
  localStorage.setItem('tides', String(tides));
  if (typeof cfg.moon === 'boolean' || /^[0-3]$/.test(cfg.moon)) localStorage.setItem('moon', +cfg.moon);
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
  sync(!wasZoom);
});
