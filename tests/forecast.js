const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const forecast = require('../src/pkjs/forecast');
const day = '2026-12-21';
const times = date => Array.from({length: 24}, (_, i) => date + 'T' + String(i).padStart(2, '0') + ':00');
const daily = {sunrise: [day+'T08:04'], sunset: [day+'T15:53']};
const weather = {daily, hourly: {time: [...times(day), '2026-12-22T00:00'], precipitation_probability:
  [95,0,29,30,50,51,79,80,100, ...Array(16).fill(80)]}};
const sun = forecast.daylight(weather, 51.5);
assert.equal(sun.KEY_SUNRISE, 484);
assert.equal(sun.KEY_SUNSET, 953);
assert.ok(sun.KEY_TWILIGHT >= 38 && sun.KEY_TWILIGHT <= 43);
assert.throws(() => forecast.daylight({daily: {sunrise:[null], sunset:[null]}}, 51.5));
assert.deepEqual(forecast.rain(weather), {KEY_LEVELS_0:0x33221100, KEY_LEVELS_1:0x33333333, KEY_LEVELS_2:0x33333333});
const time = [...times('2026-12-20'), ...times(day), ...times('2026-12-22')];
const marine = {hourly:{time, sea_level_height_msl:time.map((_, i) => Math.cos(i * Math.PI / 6) - 1)}};
const tide = forecast.tides(marine.hourly, day);
assert.equal(tide.KEY_HIGH, '0,720,1440,2160');
assert.equal(tide.KEY_LOW, '360,1080,1800,2520');
assert.equal(tide.KEY_LEVELS_0 & 15, 15);
assert.equal(tide.KEY_LEVELS_0 >>> 24 & 15, 1);
assert.throws(() => forecast.tides({time,sea_level_height_msl:time.map(() => null)}, day));

const quarter = weather.minutely_15 = {
  time: Array.from({length:97}, (_, i) => new Date(Date.UTC(2026,11,21,0,i*15)).toISOString().slice(0,16)),
  rain: Array(97).fill(0), showers: Array(97).fill(0),
  precipitation_probability: [100,0,10,30,50,70,90, ...Array(90).fill(0)]
};
quarter.rain[1] = 0.1;
quarter.showers[2] = 0.9;
quarter.rain[96] = 3;
quarter.rain.splice(9, 8, 0, .1, .125, .25, .5, .75, 1, 2);
assert.equal(forecast.rain(weather,5).KEY_LEVELS_1 >>> 0, 0xffc84200);
assert.equal(forecast.rain(weather,4).KEY_LEVELS_0, 0x543200);
assert.equal(forecast.rain(weather,4,0,10).KEY_LEVELS_0, 0x543210);
assert.equal(forecast.rain(weather,5).KEY_LEVELS_0, 0xe0);
assert.equal(forecast.rain(weather,5,0).KEY_LEVELS_0, 0xe2);
quarter.showers[1] = 0.025;
assert.equal(forecast.rain(weather,5).KEY_LEVELS_0, 0xe2);
quarter.showers[1] = 0;
assert.equal(forecast.rain(weather,1,0,80).KEY_LEVELS_0, 0x33000000);
assert.equal(forecast.rain(weather,5).KEY_LEVELS_11 >>> 28, 15);

// Run all five choices in the same installed JS bundle.
const {execFileSync} = require('node:child_process');
const pbw = 'build/release/SingleHanded-' + require('../package.json').version + '.pbw';
const readBundle = name => execFileSync('unzip', ['-p', pbw, name], {encoding:'utf8'});
const info = JSON.parse(readBundle('appinfo.json'));
const events = {}, messages = [], storage = {};
let offline = false, settings, noLocation = false;
const context = {
  Pebble: {
    addEventListener(name, handler) { events[name] = handler; },
    sendAppMessage(message, ok) {
      for (const key of Object.keys(message)) assert.ok(Number.isInteger(info.messageKeys[key]));
      messages.push(message);
      ok();
    },
    openURL(url) {settings = decodeURIComponent(url);}
  },
  localStorage: {getItem: k => storage[k] ?? null, setItem: (k,v) => storage[k] = String(v)},
  navigator: {geolocation: {getCurrentPosition(cb, fail) {
    if (noLocation) fail({message:'denied'});
    else cb({coords:{latitude:51.5,longitude:0}});
  }}},
  XMLHttpRequest: class {
    open(method, url) {
      assert.ok(info.usesPermissions.some(p => p.parameters?.domains.includes(new URL(url).hostname)));
      this.marine = url.includes('marine-api');
      if (this.marine) assert.ok(url.includes('sea_level_height_msl'));
      if (storage.showRain !== 'false' && storage.design === '5') assert.ok(url.includes('minutely_15=rain,showers'));
      if (storage.showRain !== 'false' && storage.design === '4') assert.ok(url.includes('minutely_15=precipitation_probability'));
    }
    send() {
      if (this.marine && offline) return this.onerror();
      this.status = 200;
      this.responseText = JSON.stringify(this.marine ? marine : weather);
      this.onload();
    }
  }
};
const bundle = readBundle('pebble-js-app.js');
vm.runInNewContext(bundle, context);
events.ready();
assert.equal(messages[0].KEY_DESIGN,1);
assert.equal(messages[0].KEY_TILT,2);
for (const id of [1,2,3,4,5]) {
  messages.length = 0;
  events.showConfiguration();
  assert.equal(settings.match(/type="radio"/g).length,5);
  const previews = [...settings.matchAll(/src="data:image\/png;base64,([^"]+)"/g)];
  assert.equal(previews.length, 5);
  previews.forEach((match, i) => assert.deepEqual(Buffer.from(match[1],'base64'),
    fs.readFileSync('screenshots/gabbro-'+(i+1)+'.png')));
  const theme = {value:'auto'}, system = {matches:true, addListener(fn) {this.change=fn;}};
  const document = {
    documentElement: {dataset:{}},
    getElementById: key => key === 'save' ? save : key === 'appearance' ? theme : {style:{}, checked:true, value:key === 'hintDelay' ? '0.5' : key === 'mode' ? '4' : key === 'hand' ? 'black' : key === 'minRate' ? '0' : '10'},
    querySelector: () => ({value:String(id)})
  };
  const save = {};
  vm.runInNewContext(settings.split('<script>')[1].split('</script>')[0], {document, window:{matchMedia: () => system}});
  assert.equal(document.documentElement.dataset.theme,'dark');
  system.matches = false;
  system.change();
  assert.equal(document.documentElement.dataset.theme,'light');
  theme.value='dark';
  theme.onchange();
  assert.equal(document.documentElement.dataset.theme,'dark');
  save.onclick();
  assert.match(document.location, /^pebblejs:\/\/close#s2_[a-z0-9_.]+$/);
  events.webviewclosed({response: document.location.split('#')[1]});
  assert.equal(storage.appearance,'dark');
  assert.equal(storage.detailMode,'4');
  assert.equal(messages[0].KEY_PREVIEW_ZOOM,1);
  assert.equal(messages[0].KEY_HINT_DELAY,5);
  assert.equal(messages[0].KEY_HINT_LIMIT,10);
  assert.equal(messages[0].KEY_DESIGN, id);
  assert.equal(messages[0].KEY_BLACK_HAND, 1);
  assert.equal(messages[2].KEY_SUNRISE,484);
  if (id === 3) assert.equal(messages[3].KEY_LOW,tide.KEY_LOW);
  else assert.equal(messages[2].KEY_LEVELS_0,forecast.rain(weather,id,0,10).KEY_LEVELS_0);
  offline = true;
  messages.length = 0;
  events.appmessage({payload:{KEY_REFRESH:1}});
  assert.ok(messages.every(m => m.KEY_DESIGN === undefined));
  assert.equal(messages.at(-1).KEY_SUNSET,953);
  offline = false;
}
events.showConfiguration();
assert.ok(settings.includes('value="dark" selected>Dark'));
assert.ok(settings.includes('value="0" selected>Any rain'));
assert.ok(settings.includes('value="10" selected>10%'));
noLocation = true;
vm.runInNewContext(bundle, context);
events.ready();
assert.equal(messages.at(-1).KEY_DESIGN,5);
events.webviewclosed({response: JSON.stringify({design:2, use12h:true,showRain:false})});
assert.equal(messages.at(-1).KEY_SHOW_OVERLAY,0);
assert.equal(messages.at(-1).KEY_DESIGN,2);
console.log('All five designs, picker, persistence, offline and forecast checks passed');
events.webviewclosed({response: JSON.stringify({design:2, tilt:false})});
assert.equal(messages.at(-1).KEY_TILT, 0);
vm.runInNewContext(bundle, context);
events.ready();
assert.equal(messages.at(-1).KEY_TILT, 0);
events.webviewclosed({response: JSON.stringify({design:2, tilt:true})});
assert.equal(messages.at(-1).KEY_TILT, 1);

assert.equal(messages.at(-1).KEY_BLACK_HAND, 1);
events.webviewclosed({response: JSON.stringify({design:3, hand:'red'})});
assert.equal(messages.at(-1).KEY_BLACK_HAND, 0);
vm.runInNewContext(bundle, context);
events.ready();
assert.equal(messages.at(-1).KEY_BLACK_HAND, 0);
delete storage.hand;
vm.runInNewContext(bundle, context);
events.ready();
assert.equal(messages.at(-1).KEY_BLACK_HAND, 1);
events.showConfiguration();
assert.ok(settings.includes('value="black" selected'));

events.webviewclosed({response: JSON.stringify({design:5, detailMode:2})});
vm.runInNewContext(bundle, context);
events.ready();
assert.equal(messages.at(-1).KEY_TILT, 2);
events.showConfiguration();
assert.ok(settings.includes('value="2" selected>Backlight'));
context.Pebble.getActiveWatchInfo = () => ({platform:'chalk'});
events.showConfiguration();
assert.ok(!settings.includes('>Backlight<'));
events.ready();
assert.equal(messages.at(-1).KEY_TILT, 1);

events.webviewclosed({response: JSON.stringify({design:5, detailMode:3, hintDelay:0, hintLimit:0})});
vm.runInNewContext(bundle, context);
events.ready();
assert.equal(messages.at(-1).KEY_TILT,3);
assert.equal(messages.at(-1).KEY_HINT_DELAY,0);
assert.equal(messages.at(-1).KEY_HINT_LIMIT,0);
events.webviewclosed({response: JSON.stringify({design:5, detailMode:1, hintDelay:1.5, hintLimit:5})});
events.webviewclosed({response: JSON.stringify({design:5, hintDelay:12, hintLimit:-2})});
assert.equal(messages.at(-1).KEY_HINT_DELAY,15);
assert.equal(messages.at(-1).KEY_HINT_LIMIT,5);

noLocation = false;
messages.length = 0;
events.webviewclosed({response: JSON.stringify({design:5, moon:false})});
assert.equal(messages[0].KEY_MOON,0);
assert.equal(messages.length,2);
assert.equal(messages[1].KEY_SUNRISE,484);
vm.runInNewContext(bundle,context);
events.showConfiguration();
assert.ok(settings.includes('id="moon" type="checkbox">'));
messages.length = 0;
events.ready();
assert.equal(messages[0].KEY_MOON,0);
assert.ok(messages.every(m => m.KEY_MOON_PHASE === undefined));
messages.length = 0;
events.webviewclosed({response: JSON.stringify({design:5, moon:true, showRain:false})});
assert.equal(messages[0].KEY_SHOW_OVERLAY,0);
assert.equal(messages[0].KEY_MOON,1);
assert.ok(messages[1].KEY_MOON_SET0 > messages[1].KEY_MOON_RISE0);
assert.ok(messages[1].KEY_MOON_PHASE >= 0 && messages[1].KEY_MOON_PHASE < 360);
messages.length = 0;
noLocation = true;
events.webviewclosed({response: JSON.stringify({design:5, moon:false})});
assert.equal(messages.length,1);
assert.equal(messages[0].KEY_MOON,0);
console.log('Moon preferences, forecast independence and offline switch passed');

// Check the requests made by the bundled phone app for every dial.
noLocation = false;
let subscriptions = 0;
context.Pebble.subscribeToSource = () => { subscriptions++; };
const urls = [];
const OriginalXHR = context.XMLHttpRequest;
context.XMLHttpRequest = class extends OriginalXHR {
  open(method,url) { urls.push(new URL(url)); super.open(method,url); }
};
for (const design of [1,2,3,4,5]) {
  for (const showRain of [true,false]) {
    urls.length = 0;
    events.webviewclosed({response:JSON.stringify({design,moon:false,showRain})});
    assert.equal(urls.length, showRain && design === 3 ? 2 : 1);
    assert.equal(urls[0].hostname, 'api.open-meteo.com');
    const query = urls[0].searchParams;
    assert.strictEqual(query.get('daily'), 'sunrise,sunset');
    assert.strictEqual(query.get('hourly'), showRain && design <= 2 ? 'precipitation_probability' : null);
    assert.strictEqual(query.get('minutely_15'), !showRain || design < 4 ? null :
      design === 4 ? 'precipitation_probability' : 'rain,showers');
    if (urls.length === 2) assert.equal(urls[1].hostname, 'marine-api.open-meteo.com');
  }
}
assert.equal(subscriptions, 0);
console.log('Open-Meteo requests passed for all five designs with forecasts on and off');

events.webviewclosed({response: JSON.stringify({design:5, detailMode:4, hintLimit:5})});
messages.length = 0;
events.ready();
assert.equal(messages[0].KEY_TILT, 4);
assert.equal(messages[0].KEY_HINT_LIMIT, 5);
events.showConfiguration();
assert.ok(settings.includes('value="4" selected>Tap to zoom'));

for (const response of [{design:1,detailMode:4},encodeURIComponent(encodeURIComponent(JSON.stringify({design:1,detailMode:4}))), 's2_1_4_1_0_red_auto_0.5_30_1_0_1']) {
  storage.detailMode = '2';
  events.webviewclosed({response});
  vm.runInNewContext(bundle,context);
  events.showConfiguration();
  assert.ok(settings.includes('value="4" selected>Tap to zoom'));
  messages.length = 0;
  events.ready();
  assert.equal(messages[0].KEY_TILT,4);
  assert.equal(messages[0].KEY_PREVIEW_ZOOM,undefined);
}
console.log('Zoom save, restart and preview checks passed');
context.Pebble.getActiveWatchInfo = () => ({platform:'gabbro'});
events.webviewclosed({response:'s2_5_5_0_0_red_auto_0.5_30_1_0_1'});
vm.runInNewContext(bundle,context);
events.showConfiguration();
assert.ok(settings.includes('value="5" selected>Zoom on backlight'));
messages.length=0;
events.ready();
assert.equal(messages[0].KEY_TILT,5);
assert.equal(messages[0].KEY_HINT_DELAY,0);
context.Pebble.getActiveWatchInfo = () => ({platform:'chalk'});
events.showConfiguration();
assert.ok(!settings.includes('>Zoom on backlight'));
