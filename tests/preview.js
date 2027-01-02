// Run the offline clock without a webview.
const assert = require('node:assert/strict');
const vm = require('node:vm');
const fs = require('node:fs');
const fields = {};
const context = {
  Date: class extends Date {
    constructor(...args) { super(...(args.length ? args : ['2027-01-01T13:10:00Z'])); }
  }, window:{Astronomy:require('astronomy-engine')},
  document:{getElementById(id) { return fields[id] ||= {nextElementSibling:{}}; }}
};
vm.runInNewContext(fs.readFileSync('src/preview.js','utf8'), context);
const preview = context.previewClock(null, require('../src/pkjs/moon'), () => {});
const time = fields.previewTime, date = fields.previewDate;
const original = [time.value,date.value];
time.value = 720;
date.value = 1;
const winter = preview(1, false);
assert.equal(time.nextElementSibling.textContent,'12:00');
assert.equal(date.nextElementSibling.textContent,'1 Jan');
date.value = 172;
const summer = preview(1, true);
assert.equal(time.nextElementSibling.textContent,'12:00 pm');
assert.ok(summer.daylight > winter.daylight + 7);
assert.notEqual(summer.phase,winter.phase);
const rules = [[0,0],[Date.UTC(2027,2,30)/60000,60]];
assert.equal(winter.offset(rules),0);
assert.equal(summer.offset(rules),60);
assert.equal(summer.offset(null),0);
const states = new Set();
for (let m = 0; m < 1440; m += 15) {
  time.value = m;
  const sample = preview(1,false);
  assert.equal(sample.hour,m/60);
  assert.ok(sample.progress >= 0 && sample.progress < 2);
  assert.equal(sample.below, sample.progress >= 1);
  states.add(Math.floor(sample.progress * 2));
}
assert.equal(states.size,4);
assert.equal(preview(0,false).phase,undefined);
assert.ok(fields.moonStatus.hidden);
fields.now.onclick();
assert.deepEqual([time.value,date.value],original);
console.log('Preview seasons, time formats, Moon visibility and reset passed');
