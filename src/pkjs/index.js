var config = require('./design.json');
var design = Number(localStorage.getItem('design')) || config.id;
var generation = 0;
var forecast = require('./forecast');
function preferences() {
  return {
    KEY_DESIGN: design,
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
          var rain = forecast.rain(data, design);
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
  ['Tides', 'Bar length shows sea level. Flick for estimated high and low times. + means tomorrow. Do not use for navigation.'],
  ['Rain rim', 'Five shades around the edge show precipitation probability in 15-minute intervals. Darker blues start at 10%, 30%, 50%, 70% and 90%.'],
  ['Rainfall', 'Bar length shows forecast rain and showers in 15-minute intervals. The scale tops out at 10 mm/h.']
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
  html += '<h3>Display</h3><label><input id="hours" type="checkbox"' +
    (options.KEY_USE_12H ? ' checked' : '') + '>12-hour numerals</label>' +
    '<label><input id="overlay" type="checkbox"' + (options.KEY_SHOW_OVERLAY ? ' checked' : '') +
    '>Show forecast</label><button id="save">Save</button>' +
    '<p><small>Flick for time, date and battery. Tap again to dismiss. Your coordinates go to Open-Meteo for local forecasts. Only Tides uses the marine service.</small></p>' +
    '<script>document.getElementById("save").onclick=function(){var result={' +
    'design:Number(document.querySelector("input[name=face]:checked").value),' +
    'use12h:document.getElementById("hours").checked,showRain:document.getElementById("overlay").checked};' +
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
  localStorage.setItem('design', design);
  localStorage.setItem('use12h', cfg.use12h);
  localStorage.setItem('showRain', cfg.showRain);
  sync();
});
