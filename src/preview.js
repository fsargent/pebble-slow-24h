// The settings page runs offline. Cache a day's events while scrubbing minutes.
function previewClock(location, lunar, redraw) {
  var time = document.getElementById('previewTime'), date = document.getElementById('previewDate');
  var astro = window.Astronomy, observer = new astro.Observer(location ? location[0] : 51.51, location ? location[1] : -0.13, 0);
  var year, cachedDay, sun, events, frame;
  function wall(t) {
    return new Date(+t - (location ? t.getTimezoneOffset() * 60000 : 0));
  }
  function instant(day, minute) {
    return location ? new Date(year, 0, day, 0, minute) : new Date(Date.UTC(year, 0, day, 0, minute));
  }
  function hour(t) {
    var d = wall(t);
    return d.getUTCHours() + d.getUTCMinutes() / 60;
  }
  function clock(t, twelve) {
    var d = wall(t), h = d.getUTCHours();
    return (twelve ? h % 12 || 12 : ('0'+h).slice(-2)) + ':' + ('0'+d.getUTCMinutes()).slice(-2) +
      (twelve ? h < 12 ? ' am' : ' pm' : '');
  }
  function today() {
    var now = wall(new Date());
    year = now.getUTCFullYear();
    date.max = (Date.UTC(year+1,0,1) - Date.UTC(year,0,1)) / 86400000;
    date.value = 1 + (Date.UTC(year,now.getUTCMonth(),now.getUTCDate()) - Date.UTC(year,0,1)) / 86400000;
    time.value = now.getUTCHours()*60 + now.getUTCMinutes();
    cachedDay = null;
  }
  function schedule() {
    if (!frame) frame = requestAnimationFrame(function() { frame = null; redraw(); });
  }
  today();
  time.oninput = date.oninput = schedule;
  document.getElementById('now').onclick = function() { today(); redraw(); };
  document.getElementById('place').textContent = location ? 'Local preview' : 'London sample · UTC';
  return function(moon, twelve) {
    var day = +date.value, start = instant(day, 0), now = instant(day, +time.value);
    if (cachedDay !== day) {
      var rise = astro.SearchRiseSet('Sun', observer, 1, start, 1);
      var set = astro.SearchRiseSet('Sun', observer, -1, start, 1);
      var length = rise && set ? (hour(set.date) - hour(rise.date) + 24) % 24 : 0;
      if (!rise && !set) {
        var eq = astro.Equator('Sun', start, observer, true, true);
        if (astro.Horizon(start, observer, eq.ra, eq.dec).altitude > -0.833) length = 24;
      }
      sun = {rise:rise ? hour(rise.date) : 0, length:rise && !set ? 24-hour(rise.date) : !rise && set ? hour(set.date) : length};
      cachedDay = day;
      events = null;
    }
    var stamp = wall(now);
    date.nextElementSibling.textContent = date.ariaValueText = stamp.toLocaleDateString('en-GB',{day:'numeric',month:'short',timeZone:'UTC'});
    time.nextElementSibling.textContent = time.ariaValueText = clock(now, twelve);
    var minute = Math.floor(+now / 60000);
    var result = {hour:hour(now), sunrise:sun.rise, daylight:sun.length,
      offset:function(rule) {
        if (!rule) return 0;
        var index = 0;
        while (index + 1 < rule.length && rule[index + 1][0] <= minute) index++;
        return rule[index][1] + (location ? now.getTimezoneOffset() : 0);
      }};
    var status = document.getElementById('moonStatus');
    status.hidden = !moon;
    if (!moon) return result;
    if (!events) events = lunar(observer.latitude, observer.longitude, start);
    result.phase = astro.MoonPhase(now);
    var i = 0;
    while (i < 3 && events['KEY_MOON_SET'+i] <= minute) i++;
    var up = events['KEY_MOON_RISE'+i], peak = events['KEY_MOON_PEAK'+i], down = events['KEY_MOON_SET'+i];
    if (!down) { status.textContent = 'No Moon times available'; return result; }
    var riseTime = new Date(up*60000), setTime = new Date(down*60000);
    result.rise = hour(riseTime);
    result.span = down-up >= 1440 ? 24 : (hour(setTime)-result.rise+24)%24;
    result.below = minute < up;
    var from = result.below ? (i ? events['KEY_MOON_SET'+(i-1)] : events.KEY_MOON_PREV_SET) : up;
    var middle = result.below ? events['KEY_MOON_LOW'+i] : peak;
    var to = result.below ? up : down;
    if (from && from <= minute) {
      if (!(middle > from && middle < to)) middle = (from + to) / 2;
      result.progress = (result.below ? 1 : 0) + (minute < middle ?
        (minute-from)/(middle-from)/2 : 0.5+(minute-middle)/(to-middle)/2);
    }
    if (result.below && (down-up >= 1440 || up-minute >= 1440)) result.span = 0;
    var next = minute < up ? riseTime : setTime;
    var later = wall(next).getUTCDate() !== stamp.getUTCDate();
    status.textContent = (minute < up ? 'Moon below horizon · rises ' : 'Moon up · sets ') +
      (later ? wall(next).toLocaleDateString('en-GB',{day:'numeric',month:'short',timeZone:'UTC'})+' at ' : '') + clock(next,twelve);
    return result;
  };
}
