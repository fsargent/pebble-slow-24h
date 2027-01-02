// Embedded in the offline settings page. Draw sample data at double resolution.
function dialPicker(colors, swatches) {
  function get(id) { return document.getElementById(id); }
  function choice(name) { return +document.querySelector('input[name="' + name + '"]:checked').value; }
  function layout() { return 16 | choice('position') | choice('style') | choice('background'); }
  function rgb(n) { return [n >> 4, n >> 2 & 3, n & 3]; }
  function paint(n) { return 'rgb(' + rgb(n).map(function(v) { return v * 85; }).join(',') + ')'; }
  function ink(n) {
    var c = rgb(n);
    return 299*c[0] + 587*c[1] + 114*c[2] >= 1500 ? 'black' : 'white';
  }
  var palette = get('palette'), editing, hands = [];
  function close() {
    if (editing) editing.setAttribute('aria-expanded', 'false');
    editing = null;
    palette.hidden = true;
    get('resetColors').before(palette);
  }
  function open(button, selected, change) {
    var same = editing === button;
    close();
    if (same) return;
    editing = button;
    button.setAttribute('aria-expanded', 'true');
    button.parentNode.after(palette);
    palette.hidden = false;
    palette.textContent = '';
    swatches.forEach(function(n) {
      var cell = document.createElement('button');
      cell.value = n;
      cell.style.backgroundColor = paint(n);
      cell.style.color = ink(n);
      cell.setAttribute('aria-label', paint(n));
      cell.setAttribute('aria-pressed', selected === n);
      if (selected === n) cell.textContent = '✓';
      cell.onclick = function() { close(); change(n); draw(); };
      palette.appendChild(cell);
    });
  }
  var ctx = get('sample').getContext('2d');
  ctx.scale(2, 2);
  ctx.translate(130, 130);
  function angle(hour) { return (hour + 6) * Math.PI / 12; }
  function arc(radius, width, from, to, color) {
    ctx.beginPath();
    ctx.arc(0, 0, radius - width / 2, angle(from), angle(to));
    ctx.strokeStyle = color;
    ctx.lineWidth = width;
    ctx.stroke();
  }
  function phaseDisc(x, y, radius, phase, below) {
    ctx.save();
    ctx.translate(x, y);
    ctx.fillStyle = 'black';
    ctx.beginPath();
    ctx.arc(0, 0, radius, 0, 2 * Math.PI);
    ctx.fill();
    ctx.strokeStyle = below ? '#555' : radius > 6 ? '#aaa' : '#aaf';
    ctx.lineWidth = 1;
    ctx.stroke();
    if (phase > 180) ctx.scale(-1, 1);
    ctx.fillStyle = below ? '#aaa' : 'white';
    ctx.beginPath();
    ctx.arc(0, 0, radius, -Math.PI/2, Math.PI/2);
    var cosine = Math.cos(phase * Math.PI / 180);
    for (var i = 0; i <= 60; i++) {
      var a = i * Math.PI / 60;
      ctx.lineTo(radius * Math.sin(a) * cosine, radius * Math.cos(a));
    }
    ctx.fill();
    ctx.restore();
  }
  var preview = previewClock(previewLocation, previewMoon, draw);
  function draw() {
    var day = colors & 63, night = colors >> 6;
    ['day','night'].forEach(function(id) {
      var value = id === 'day' ? day : night;
      get(id).style.backgroundColor = paint(value);
      get(id).style.color = ink(value);
    });
    var ticks = choice('order');
    var outer = choice('position'), bars = choice('style'), white = choice('background');
    var show = get('overlay').checked, tides = get('tides').checked;
    var depth = bars ? 24 : 8, rim = outer && show ? depth : 0;
    var width = white ? (outer ? (ticks ? 31 : 34) + rim : 38) : 130;
    var dusk = rgb(day).reduce(function(n, v, i) {
      return n * 4 + Math.round((v + 2 * rgb(night)[i]) / 3);
    }, 0);
    ctx.fillStyle = 'white';
    ctx.fillRect(-130, -130, 260, 260);
    arc(130, width, 0, 24, paint(day));
    var moon = +get('moon').value, sample = preview(moon, choice('hours'));
    var sunrise = sample.sunrise, sunset = sunrise + sample.daylight;
    var twilight = sample.daylight && Math.min(2/3, (24 - sample.daylight)/2);
    function surfaceAt(h) {
      var delta = (h - sunrise + 48) % 24;
      return delta < sample.daylight ? day : delta < sample.daylight + twilight || delta >= 24 - twilight ? dusk : night;
    }
    if (sample.daylight < 24) arc(130, width, sunset, sunrise + 24, paint(night));
    if (sample.daylight && twilight) {
      arc(130, width, sunrise - twilight, sunrise, paint(dusk));
      arc(130, width, sunset, sunset + twilight, paint(dusk));
    }
    var blues = ['#aaffff','#55ffff','#55aaff','#0055aa','#005555'];
    var rainBars = bars && !tides;
    if (rainBars) blues = ['#00ffff','#00aaff','#0055ff','#0055aa','#005555'];
    var step = tides ? 1 : 0.25;
    for (var h = 0; show && h < 24; h += step) {
      var level = tides ? 0.54 + 0.46 * Math.cos(h * Math.PI / 6) :
        Math.max(0, 1 - Math.abs(13.5 - h) / 2, 0.65 - Math.abs(3.5 - h) / 2);
      if (level <= 0) continue;
      var value = Math.ceil(level * 15);
      var shade = rainBars ? (value <= 2 ? 0 : value <= 4 ? 1 : value <= 7 ? 2 : value <= 11 ? 3 : 4)
                           : Math.ceil(level * 5) - 1;
      var height = rainBars ? 5 + Math.round((value - 1) * (depth - 5) / 14) : 1 + level * (depth - 1);
      arc(outer ? 130 : white ? 90 : 97, bars ? height : depth, h, h + step, blues[shade]);
    }
    var phase = sample.phase;
    get('moonHelp').hidden = !moon || moon === 3;
    var inner = show && !outer ? (white ? 90 : 97) - depth - 1 :
      127 - (outer ? rim + (ticks ? 31 : 34) : 38);
    var sampleHour = sample.hour, rise = sample.rise, track = moon === 1 ? 130 : inner;
    if (sample.span) {
      arc(track, 3, rise, rise + sample.span, '#555');
      arc(track, 2, rise, rise + sample.span, '#aaf');
    }
    if (moon === 3) phaseDisc(0, 0, inner - 4, phase);
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.font = '16px sans-serif';
    for (var i = 0; i < 96; i++) {
      var hour = i / 4, a = angle(hour);
      var color = ink(surfaceAt(hour));
      var len = i % 4 ? (i % 2 ? 2 : 5) : (ticks ? 7 : 11);
      arc((ticks ? 129 : 109) - rim, len, hour - 0.02, hour + 0.02, color);
      if (i % 4) continue;
      var radius = (ticks ? 111 : 119) - rim;
      ctx.fillStyle = color;
      ctx.fillText(choice('hours') ? hour % 12 || 12 : hour, radius*Math.cos(a), radius*Math.sin(a));
    }
    var sky = (moon === 1 || moon === 2) && sample.progress != null;
    if (white && moon !== 3) {
      var offset = sky ? Math.min(54, inner - 29) : 54;
      ctx.fillStyle = '#555';
      ctx.font = '10px sans-serif';
      ctx.fillText('AM', -offset, 0);
      ctx.fillText('PM', offset, 0);
    }
    var seen = {};
    var visible = hands.filter(function(hand) {
      hand.offset = sample.offset(hand.rule);
      var key = (hand.offset + 2880) % 1440;
      if (seen[key]) return false;
      return seen[key] = true;
    });
    visible.reverse().forEach(function(hand) {
      var a = angle(sampleHour + hand.offset / 60);
      var local = hand === hands[0], reach = 130;
      var width = hand.thick ? 4 : local ? 1.5 : 0.8;
      ctx.save();
      ctx.rotate(a);
      ctx.fillStyle = paint(hand.color);
      ctx.strokeStyle = ink(hand.color);
      ctx.lineWidth = 1.5;
      ctx.beginPath();
      ctx.moveTo(local ? -12 : 0, 0);
      ctx.lineTo(0, -width);
      ctx.lineTo(reach, hand.thick ? -0.5 : -width);
      ctx.lineTo(reach, hand.thick ? 0.5 : width);
      ctx.lineTo(0, width);
      ctx.closePath();
      if (local || hand.thick || moon === 3) ctx.stroke();
      ctx.fill();
      if (hand.label) {
        var labelRadius = moon >= 2 ? Math.min(65 - rim / 4, inner - 22) : 65 - rim / 4;
        ctx.translate(labelRadius, 0);
        if (Math.cos(a) < 0) ctx.rotate(Math.PI);
        var surface = white ? 63 : surfaceAt(sampleHour + hand.offset / 60);
        if (moon === 3) {
          var y = labelRadius * Math.sin(a), x = labelRadius * Math.cos(a);
          var boundary = Math.sqrt((inner - 4) * (inner - 4) - y*y) * Math.cos(phase * Math.PI / 180);
          surface = (phase > 180 ? -x : x) > boundary ? 63 : 0;
        }
        ctx.font = '11px sans-serif';
        var length = Math.min(48, ctx.measureText(hand.label).width) + 5;
        ctx.fillStyle = paint(surface);
        ctx.fillRect(-length/2, -6, length, 12);
        ctx.fillStyle = ink(surface);
        ctx.fillText(hand.label, 0, 0, 48);
      }
      ctx.restore();
    });
    if (sky) {
      var skyAngle = Math.PI + sample.progress * Math.PI;
      phaseDisc((inner - 11) * Math.cos(skyAngle), (inner - 11) * Math.sin(skyAngle), 6, phase, sample.below);
    }
    arc(7, 2, 0, 24, '#005500');
    get('sampleHelp').textContent = !show ? 'Forecast hidden' : 'Sample · ' +
      (tides ? (bars ? 'Taller bars mean higher water' : 'Darker blue means higher water') :
      (bars ? 'Taller bars mean heavier rain' : 'Darker blue means rain is more likely'));
  }
  get('day').onclick = function() {
    open(this, colors & 63, function(n) { colors = (colors & ~63) | n; });
  };
  get('night').onclick = function() {
    open(this, colors >> 6, function(n) { colors = (colors & 63) | (n << 6); });
  };
  get('resetColors').onclick = function() { colors = 63; close(); draw(); };
  document.addEventListener('change', draw);
  return {layout:layout, order:function() { return choice('order'); }, colors:function() { return colors; }, hours:function() { return choice('hours'); },
          open:open, close:close, paint:paint, ink:ink, hands:function(value) { hands = value; draw(); }};
}
