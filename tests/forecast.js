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
const folder = 'build/release/singlehanded/build/';
const info = JSON.parse(fs.readFileSync(folder+'appinfo.json'));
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
      if (storage.design === '5') assert.ok(url.includes('minutely_15=rain,showers'));
      if (storage.design === '4') assert.ok(url.includes('minutely_15=precipitation_probability'));
    }
    send() {
      if (this.marine && offline) return this.onerror();
      this.status = 200;
      this.responseText = JSON.stringify(this.marine ? marine : weather);
      this.onload();
    }
  }
};
const bundle = fs.readFileSync(folder+'pebble-js-app.js','utf8');
vm.runInNewContext(bundle, context);
events.ready();
assert.equal(messages[0].KEY_DESIGN,1);
assert.equal(messages[0].KEY_TILT,2);
for (const id of [1,2,3,4,5]) {
  messages.length = 0;
  events.showConfiguration();
  assert.equal(settings.match(/type="radio"/g).length,5);
  const document = {
    getElementById: key => key === 'save' ? save : {checked:true, value:key === 'mode' ? '2' : key === 'hand' ? 'black' : key === 'minRate' ? '0' : '10'},
    querySelector: () => ({value:String(id)})
  };
  const save = {};
  vm.runInNewContext(settings.split('<script>')[1].split('</script>')[0], {document});
  save.onclick();
  events.webviewclosed({response: document.location.split('#')[1]});
  assert.equal(messages[0].KEY_DESIGN, id);
  assert.equal(messages[0].KEY_BLACK_HAND, 1);
  assert.equal(messages[1].KEY_SUNRISE,484);
  if (id === 3) assert.equal(messages[2].KEY_LOW,tide.KEY_LOW);
  else assert.equal(messages[1].KEY_LEVELS_0,forecast.rain(weather,id,0,10).KEY_LEVELS_0);
  offline = true;
  events.appmessage({payload:{KEY_REFRESH:1}});
  assert.equal(messages.at(-1).KEY_SUNSET,953);
  offline = false;
}
events.showConfiguration();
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
assert.ok(!settings.includes('Backlight +'));
events.ready();
assert.equal(messages.at(-1).KEY_TILT, 1);
