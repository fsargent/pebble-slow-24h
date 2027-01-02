const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const forecast = require('../src/pkjs/forecast');
const day = '2026-12-21';
const times = date => Array.from({length: 24}, (_, i) => date + 'T' + String(i).padStart(2, '0') + ':00');
const daily = {sunrise: [day+'T08:04'], sunset: [day+'T15:53']};
const weather = {daily};
const sun = forecast.daylight(weather, 51.5);
assert.equal(sun.KEY_SUNRISE, 484);
assert.equal(sun.KEY_SUNSET, 953);
assert.ok(sun.KEY_TWILIGHT >= 38 && sun.KEY_TWILIGHT <= 43);
assert.throws(() => forecast.daylight({daily: {sunrise:[null], sunset:[null]}}, 51.5));
assert.throws(() => forecast.rain(weather,false));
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
assert.equal(forecast.rain(weather,true).KEY_LEVELS_1 >>> 0, 0xffc84220);
assert.equal(forecast.rain(weather,false).KEY_LEVELS_0, 0x543200);
assert.equal(forecast.rain(weather,false,0,10).KEY_LEVELS_0, 0x543210);
assert.equal(forecast.rain(weather,true,0.5).KEY_LEVELS_0, 0xe0);
assert.equal(forecast.rain(weather,true).KEY_LEVELS_0, 0xe2);
quarter.rain[1] = 0.024;
assert.equal(forecast.rain(weather,true).KEY_LEVELS_0, 0xe0);
quarter.rain[1] = 0.025;
assert.equal(forecast.rain(weather,true).KEY_LEVELS_0, 0xe1);
quarter.rain[1] = 0.13; // London, 13:00–13:15
assert.equal(forecast.rain(weather,true).KEY_LEVELS_0, 0xe2);
quarter.rain[1] = 0.1;
assert.equal(forecast.rain(weather,true,0).KEY_LEVELS_0, 0xe2);
quarter.showers[1] = 0.025;
assert.equal(forecast.rain(weather,true).KEY_LEVELS_0, 0xe2);
quarter.showers[1] = 0;
assert.equal(forecast.rain(weather,false,0,80).KEY_LEVELS_0, 0x500000);
assert.equal(forecast.rain(weather,true).KEY_LEVELS_11 >>> 28, 15);

// Run all six choices in the same installed JS bundle.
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
      if (storage.showRain !== 'false' && storage.tides !== 'true' && (+storage.design & 2)) assert.ok(url.includes('minutely_15=rain,showers'));
      if (storage.showRain !== 'false' && storage.tides !== 'true' && !(+storage.design & 2) && storage.design) assert.ok(url.includes('minutely_15=precipitation_probability'));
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
assert.equal(messages[0].KEY_DESIGN,18); // Inner bars, day & night
assert.equal(messages[0].KEY_MOON,1);
assert.equal(messages[0].KEY_TILT,2);
events.showConfiguration();
assert.ok(settings.includes('value="0.1" selected>0.1 mm/h'));
messages.length = 0;
events.appmessage({payload:{KEY_REFRESH:3}});
assert.equal(messages.length,1);
assert.equal(messages[0].KEY_LEVELS_0,0xe2);
delete storage.rainDefault205;
storage.minRate = '0.5';
vm.runInNewContext(bundle,context);
assert.equal(storage.minRate,'0.1');
storage.minRate = '0.5';
vm.runInNewContext(bundle,context);
assert.equal(storage.minRate,'0.5');
const layouts = [16,17,18,19,20,21,22,23];
for (const id of layouts) {
  messages.length = 0;
  events.showConfiguration();
  assert.equal(settings.match(/type="radio"/g).length,10);
  assert.ok(settings.includes('id="sample"'));
  assert.ok(!settings.includes('sectors'));
  const document = {
    documentElement: {dataset:{}},
    getElementById: key => key === 'save' ? save : {style:{}, checked:key !== 'tides' || id === 18, value:key === 'hintDelay' ? '0.5' : key === 'mode' || key === 'moon' ? '1' : key === 'hand' ? 'black' : key === 'minRate' ? '0' : '10'},
    querySelector: () => ({value:String(id === 18 ? 6 : id)})
  };
  const save = {};
  vm.runInNewContext(settings.split('<script>').at(-1).split('</script>')[0], {document,handValue:'000064----',dial:{hours:()=>1,order:()=>1,layout:()=>id,colors:()=>443}});
  assert.ok(!settings.includes('id="appearance"'));
  assert.ok(settings.includes('prefers-color-scheme: dark'));
  save.onclick();
  assert.match(document.location, /^pebblejs:\/\/close#s7_[a-z0-9_.-]+$/);
  events.webviewclosed({response: document.location.split('#')[1]});
  assert.equal(storage.tides,String(id === 18));
  assert.equal(storage.detailMode,'1');
  assert.equal(storage.tapZoom,'true');
  assert.equal(messages[0].KEY_ZOOM_LIMIT,10);
  assert.equal(messages[0].KEY_PREVIEW_ZOOM,id === 16 ? 1 : undefined);
  assert.equal(messages[0].KEY_HINT_DELAY,5);
  assert.equal(messages[0].KEY_HINT_LIMIT,10);
  assert.equal(messages[0].KEY_DESIGN, id === 18 ? 26 : id);
  assert.equal(messages[0].KEY_DIAL_COLORS,443);
  assert.equal(messages[0].KEY_TICKS_OUTSIDE,1);
  assert.equal(messages[0].KEY_HANDS, '000064----');
  assert.equal(messages[2].KEY_SUNRISE,484);
  if (id === 18) assert.equal(messages[3].KEY_LOW,tide.KEY_LOW);
  else assert.equal(messages[2].KEY_LEVELS_0,forecast.rain(weather,id & 2,0,10).KEY_LEVELS_0);
  offline = true;
  messages.length = 0;
  events.appmessage({payload:{KEY_REFRESH:1}});
  assert.ok(messages.every(m => m.KEY_DESIGN === undefined));
  assert.equal(messages.at(-1).KEY_SUNSET,953);
  offline = false;
}
events.showConfiguration();
assert.ok(!settings.includes('Settings theme'));
assert.ok(settings.includes('value="0" selected>Any rain'));
assert.ok(settings.includes('value="10" selected>10%'));
noLocation = true;
vm.runInNewContext(bundle, context);
events.ready();
assert.equal(messages.at(-1).KEY_DESIGN,23);
assert.equal(messages.at(-1).KEY_DIAL_COLORS,443);
events.webviewclosed({response: JSON.stringify({design:2, use12h:true,showRain:false})});
assert.equal(messages.at(-1).KEY_SHOW_OVERLAY,0);
assert.equal(messages.at(-1).KEY_DESIGN,20);
console.log('All eight layouts, picker, persistence, offline and forecast checks passed');
events.webviewclosed({response: JSON.stringify({design:2, tilt:false})});
assert.equal(messages.at(-1).KEY_TILT, 0);
vm.runInNewContext(bundle, context);
events.ready();
assert.equal(messages.at(-1).KEY_TILT, 0);
events.webviewclosed({response: JSON.stringify({design:2, tilt:true})});
assert.equal(messages.at(-1).KEY_TILT, 1);

assert.equal(messages.at(-1).KEY_HANDS, '000064----');
delete storage.hands;
storage.hand='black';
storage.zoneLines='2812WORK3743MUM-';
vm.runInNewContext(bundle, context);
events.ready();
assert.equal(messages.at(-1).KEY_HANDS, '000064----281009WORK374039MUM-');
events.showConfiguration();
assert.ok(!settings.includes('id="hand"'));
assert.ok(settings.includes('Time format'));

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
assert.ok(settings.includes('<select id="moon"><option value="0" selected>Off'));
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
// Missing lunar data can be repaired without a weather request.
messages.length = 0;
const normalSend = context.Pebble.sendAppMessage;
let attempts = 0;
context.setTimeout = fn => fn();
context.Pebble.sendAppMessage = (msg,ok,fail) => {
  if (++attempts < 3) fail();
  else normalSend(msg,ok);
};
events.appmessage({payload:{KEY_REFRESH:2}});
assert.equal(attempts,3);
assert.equal(messages.length,1);
assert.ok(messages[0].KEY_MOON_SET0 > messages[0].KEY_MOON_RISE0);
context.Pebble.sendAppMessage = normalSend;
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
for (const design of layouts) {
  for (const showRain of [true,false]) {
    urls.length = 0;
    events.webviewclosed({response:JSON.stringify({design,moon:false,showRain})});
    assert.equal(urls.length, 1);
    assert.equal(urls[0].hostname, 'api.open-meteo.com');
    const query = urls[0].searchParams;
    assert.strictEqual(query.get('daily'), 'sunrise,sunset');
    assert.strictEqual(query.get('hourly'), null);
    assert.strictEqual(query.get('minutely_15'), !showRain ? null :
      design & 2 ? 'rain,showers' : 'precipitation_probability');
    if (urls.length === 2) assert.equal(urls[1].hostname, 'marine-api.open-meteo.com');
  }
}
assert.equal(subscriptions, 0);
console.log('Open-Meteo requests passed for all eight layouts with forecasts on and off');

events.webviewclosed({response: JSON.stringify({design:5, detailMode:4, hintLimit:5})});
messages.length = 0;
events.ready();
assert.equal(messages[0].KEY_TILT, 3);
assert.equal(messages[0].KEY_TAP_ZOOM,1);
assert.equal(messages[0].KEY_ZOOM_LIMIT,5);
assert.equal(messages[0].KEY_HINT_LIMIT, 5);
events.showConfiguration();
assert.ok(settings.includes('id="tapZoom" checked>Tap to zoom'));

for (const response of [{design:1,detailMode:4},encodeURIComponent(encodeURIComponent(JSON.stringify({design:1,detailMode:4}))), 's2_1_4_1_0_red_auto_0.5_30_1_0_1']) {
  storage.detailMode = '2';
  events.webviewclosed({response});
  vm.runInNewContext(bundle,context);
  events.showConfiguration();
  assert.ok(settings.includes('id="tapZoom" checked>Tap to zoom'));
  messages.length = 0;
  events.ready();
  assert.equal(messages[0].KEY_TILT,3);
  assert.equal(messages[0].KEY_TAP_ZOOM,1);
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

storage.detailMode = '4';
storage.hintLimit = '15';
delete storage.tapZoom;
vm.runInNewContext(bundle,context);
messages.length = 0;
events.ready();
assert.equal(messages[0].KEY_TILT,3);
assert.equal(messages[0].KEY_TAP_ZOOM,1);
assert.equal(messages[0].KEY_ZOOM_LIMIT,15);
context.Pebble.getActiveWatchInfo = () => ({platform:'gabbro'});
for (const mode of [0,1,2,3,5]) {
  for (const enabled of [0,1]) {
    events.webviewclosed({response:'s3_5_'+mode+'_1_10_red_auto_0.5_30_1_0_1_'+enabled+'_3'});
    vm.runInNewContext(bundle,context);
    messages.length = 0;
    events.ready();
    assert.equal(messages[0].KEY_TAP_ZOOM,enabled);
    assert.equal(messages[0].KEY_TILT,mode);
    assert.equal(messages[0].KEY_ZOOM_LIMIT,3);
    assert.equal(messages[0].KEY_HINT_LIMIT,10);
    assert.equal(messages[0].KEY_PREVIEW_ZOOM,undefined);
  }
}
console.log('Independent tap zoom and digital details combinations passed');

// A saved custom label and colour survive restart, dial changes and offline use.
const custom = '000082HOME281071WORK374103MUM-';
for (const value of [custom,'999001----','000001----000002----','000128----','000001-W--',custom+'!', '000000----']) {
  events.webviewclosed({response:'s7_18_3_1_10_'+value+'_0_0.5_30_1_0_1_1_3_63'});
  vm.runInNewContext(bundle,context);
  messages.length = 0;
  events.ready();
  const expected = value === '000000----' ? value : custom;
  assert.equal(messages[0].KEY_HANDS,expected);
  events.showConfiguration();
  assert.ok(settings.includes('var handValue="'+expected+'"'));
}
console.log('Custom hand validation, persistence and removal passed');

for (const design of layouts) {
  for (const enabled of [1,0]) for (const order of [0,1]) {
    events.webviewclosed({response:'s7_'+design+'_3_1_10_000048----_'+enabled+'_0.5_30_0_0_1_1_3_63_'+order});
    vm.runInNewContext(bundle,context);
    messages.length = urls.length = 0;
    events.ready();
    assert.equal(messages[0].KEY_DESIGN,enabled ? (design | 8) : design);
    assert.equal(messages[0].KEY_TICKS_OUTSIDE,order);
    assert.equal(urls.length,enabled ? 2 : 1);
    if (enabled) {
      assert.equal(messages.at(-1).KEY_LOW,tide.KEY_LOW);
      assert.ok(!urls[0].searchParams.has('minutely_15'));
      assert.ok(!urls[0].searchParams.has('hourly'));
    }
    events.showConfiguration();
    assert.ok(settings.includes('name="order" value="'+order+'" checked'));
    for (const [name,bit] of [['position',1],['style',2],['background',4]]) {
      assert.ok(settings.includes('name="'+name+'" value="'+(design & bit)+'" checked'));
    }
    assert.equal(settings.includes('id="tides" type="checkbox" checked'),!!enabled);
  }
}
console.log('Marking order and tides survive restart across all 16 layouts');

for (const mode of [3, 2, 0, 1]) {
  events.webviewclosed({response:'s7_18_3_1_10_000048----_0_0.5_30_'+mode+'_0_1_1_3_63_0'});
  vm.runInNewContext(bundle,context);
  messages.length=0;
  events.ready();
  assert.equal(messages[0].KEY_MOON, mode);
  events.showConfiguration();
  assert.ok(settings.split('<select id="moon">')[1].split('</select>')[0].includes('value="'+mode+'" selected'));
}
console.log('All four Moon modes survive restart');
for (const [saved, mode] of [['false', 0], ['true', 1]]) {
  storage.moon = saved;
  vm.runInNewContext(bundle, context);
  messages.length = 0;
  events.ready();
  assert.equal(messages[0].KEY_MOON, mode);
}
console.log('Previous Moon tracking switch preserved');
