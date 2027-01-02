// Self-contained Meeus lunar & solar ephemeris (Ch. 25 & 47) and horizon crossing solver.
// Use UTC minutes throughout. The watch projects each event onto its local dial.
var RAD = Math.PI / 180;

function sunState(ms) {
  var d = ms / 86400000 - 10957.5;
  var T = (d + 0.0008) / 36525;
  var M = (357.5291092 + 35999.0502909 * T) * RAD;
  var lon = (280.46646 + 36000.76983 * T + (1.914602 - 0.004817 * T) * Math.sin(M) +
    0.019993 * Math.sin(2 * M)) * RAD;
  var eps = (23.439291 - 0.0130042 * T) * RAD;
  var sLon = Math.sin(lon), cLon = Math.cos(lon);
  return {
    ra: Math.atan2(sLon * Math.cos(eps), cLon),
    dec: Math.asin(Math.sin(eps) * sLon),
    gmst: (280.46061837 + 360.98564736629 * d) * RAD,
    lon: lon
  };
}

function moonState(ms) {
  var d = ms / 86400000 - 10957.5;
  var T = (d + 0.0008) / 36525;
  var T2 = T * T;
  var Lp = (218.3164477 + 481267.88123421 * T - 0.0015786 * T2) * RAD;
  var D  = (297.8501921 + 445267.1114034 * T - 0.0018819 * T2) * RAD;
  var M  = (357.5291092 + 35999.0502909 * T) * RAD;
  var Mp = (134.9633964 + 477198.8675055 * T + 0.0087414 * T2) * RAD;
  var F  = (93.2720950  + 483202.0175233 * T - 0.0036539 * T2) * RAD;
  var D2 = 2 * D, Mp2 = 2 * Mp, F2 = 2 * F;
  var lon = Lp + (
    6.288774 * Math.sin(Mp) +
    1.274027 * Math.sin(D2 - Mp) +
    0.658314 * Math.sin(D2) +
    0.213618 * Math.sin(Mp2) -
    0.185116 * Math.sin(M) -
    0.114332 * Math.sin(F2) +
    0.058793 * Math.sin(D2 - Mp2) +
    0.057066 * Math.sin(D2 - M - Mp) +
    0.053322 * Math.sin(D2 + Mp) +
    0.045758 * Math.sin(D2 - M) -
    0.040923 * Math.sin(M - Mp) -
    0.034720 * Math.sin(D) -
    0.030383 * Math.sin(M + Mp) +
    0.015327 * Math.sin(D2 - F2) -
    0.012528 * Math.sin(Mp + F2) +
    0.010980 * Math.sin(Mp - F2) +
    0.010675 * Math.sin(4 * D - Mp) +
    0.010034 * Math.sin(3 * Mp)
  ) * RAD;
  var lat = (
    5.128122 * Math.sin(F) +
    0.280602 * Math.sin(Mp + F) +
    0.277693 * Math.sin(Mp - F) +
    0.173237 * Math.sin(D2 - F) +
    0.055413 * Math.sin(D2 - Mp + F) +
    0.046271 * Math.sin(D2 - Mp - F) +
    0.032573 * Math.sin(D2 + F) +
    0.017198 * Math.sin(Mp2 + F) +
    0.009266 * Math.sin(D2 + Mp - F) +
    0.008822 * Math.sin(Mp2 - F)
  ) * RAD;
  var dist = 385000.56 - 20905.355 * Math.cos(Mp) - 3699.111 * Math.cos(D2 - Mp) -
    2955.968 * Math.cos(D2) - 569.925 * Math.cos(Mp2);
  var hp = Math.asin(6378.137 / dist);
  var eps = (23.439291 - 0.0130042 * T) * RAD;
  var sLon = Math.sin(lon), cLon = Math.cos(lon);
  var sLat = Math.sin(lat), cLat = Math.cos(lat);
  var sEps = Math.sin(eps), cEps = Math.cos(eps);
  var sunLon = (280.46646 + 36000.76983 * T + (1.914602 - 0.004817 * T) * Math.sin(M) +
    0.019993 * Math.sin(2 * M)) * RAD;
  return {
    ra: Math.atan2(sLon * cEps - Math.tan(lat) * sEps, cLon),
    dec: Math.asin(sLat * cEps + cLat * sEps * sLon),
    hp: hp,
    gmst: (280.46061837 + 360.98564736629 * d) * RAD,
    lon: lon,
    sunLon: sunLon
  };
}

function moonAltitude(ms, sLat, cLat, lonRad) {
  var m = moonState(ms);
  var H = m.gmst + lonRad - m.ra;
  var s = sLat * Math.sin(m.dec) + cLat * Math.cos(m.dec) * Math.cos(H);
  var alt = Math.asin(s < -1 ? -1 : s > 1 ? 1 : s);
  // Apparent upper-limb altitude above the horizon: geocentric - parallax + semidiameter + 34' refraction.
  return alt - m.hp * Math.cos(alt) + 0.272481 * m.hp + 34 / 60 * RAD;
}

function sunAltitude(ms, sLat, cLat, lonRad) {
  var st = sunState(ms);
  var H = st.gmst + lonRad - st.ra;
  var s = sLat * Math.sin(st.dec) + cLat * Math.cos(st.dec) * Math.cos(H);
  return Math.asin(s < -1 ? -1 : s > 1 ? 1 : s) + 0.833 * RAD;
}

function searchCrossing(evalFn, dir, startMs, days, sLat, cLat, lonRad) {
  var step = (days < 0 ? -1 : 1) * 3600000;
  var steps = Math.ceil(Math.abs(days) * 24);
  var t0 = startMs, f0 = evalFn(t0, sLat, cLat, lonRad);
  function bisect(a, b, fa) {
    for (var k = 0; k < 14; k++) {
      var mid = (a + b) / 2, fm = evalFn(mid, sLat, cLat, lonRad);
      if ((fa <= 0) === (fm <= 0)) { a = mid; fa = fm; } else b = mid;
    }
    return b;
  }
  for (var i = 0; i < steps; i++) {
    var t1 = t0 + step, f1 = evalFn(t1, sLat, cLat, lonRad);
    var a = days < 0 ? t1 : t0, b = days < 0 ? t0 : t1;
    var fa = days < 0 ? f1 : f0, fb = days < 0 ? f0 : f1;
    if (dir > 0 ? (fa <= 0 && fb > 0) : (fa >= 0 && fb < 0)) return bisect(a, b, fa);
    t0 = t1; f0 = f1;
  }
  return null;
}

function lunar(latitude, longitude, now) {
  var t = now.getTime();
  var st = moonState(t);
  var phase = ((st.lon - st.sunLon) / RAD % 360 + 360) % 360;
  var message = {
    KEY_MOON_EPOCH: Math.floor(t / 60000),
    KEY_MOON_PHASE: Math.round(phase) % 360
  };
  var sLat = Math.sin(latitude * RAD), cLat = Math.cos(latitude * RAD), lonRad = longitude * RAD;
  function extremum(start, end, direction) {
    function alt(minute) {
      return direction * moonAltitude(minute * 60000, sLat, cLat, lonRad);
    }
    var step = Math.max(1, Math.ceil((end - start) / 16));
    var best = start, high = -Infinity;
    for (var m = start; m <= end; m += step) {
      var v = alt(m);
      if (v > high) { best = m; high = v; }
    }
    var lo = Math.max(start, best - step), hi = Math.min(end, best + step);
    while (hi - lo > 2) {
      var third = Math.floor((hi - lo) / 3);
      if (alt(lo + third) < alt(hi - third)) lo += third;
      else hi -= third;
    }
    return Math.round((lo + hi) / 2);
  }
  // Pair a pre-midnight rise with the following set, even in polar regions.
  var upNow = moonAltitude(t, sLat, cLat, lonRad) > 0;
  var rise = searchCrossing(moonAltitude, 1, t, upNow ? -32 : 32, sLat, cLat, lonRad);
  var lastSet = searchCrossing(moonAltitude, -1, upNow && rise !== null ? rise : t, -32, sLat, cLat, lonRad);
  var previous = lastSet !== null ? Math.round(lastSet / 60000) : null;
  if (previous) message.KEY_MOON_PREV_SET = previous;
  for (var i = 0; i < 3 && rise !== null; i++) {
    var set = searchCrossing(moonAltitude, -1, rise, 32, sLat, cLat, lonRad);
    if (set === null) break;
    var up = Math.round(rise / 60000);
    var down = Math.round(set / 60000);
    message['KEY_MOON_RISE' + i] = up;
    message['KEY_MOON_SET' + i] = down;
    if (previous && previous < up && (i || message.KEY_MOON_EPOCH < up))
      message['KEY_MOON_LOW' + i] = extremum(previous, up, -1);
    previous = down;
    message['KEY_MOON_PEAK' + i] = extremum(up, down, 1);
    if (set > t + 48 * 3600000) break;
    rise = searchCrossing(moonAltitude, 1, set, 32, sLat, cLat, lonRad);
  }
  return message;
}

// Lightweight Astronomy-compatible facade used by the offline settings preview.
lunar.Astronomy = {
  Observer: function(lat, lon) {
    this.latitude = lat;
    this.longitude = lon;
  },
  MoonPhase: function(date) {
    var st = moonState(date.getTime());
    return ((st.lon - st.sunLon) / RAD % 360 + 360) % 360;
  },
  Equator: function(body, date) {
    var st = body === 'Sun' ? sunState(date.getTime()) : moonState(date.getTime());
    return {ra: st.ra, dec: st.dec, gmst: st.gmst};
  },
  Horizon: function(date, observer, ra, dec) {
    var d = date.getTime() / 86400000 - 10957.5;
    var gmst = (280.46061837 + 360.98564736629 * d) * RAD;
    var H = gmst + observer.longitude * RAD - ra;
    var lat = observer.latitude * RAD;
    var s = Math.sin(lat) * Math.sin(dec) + Math.cos(lat) * Math.cos(dec) * Math.cos(H);
    return {altitude: Math.asin(s < -1 ? -1 : s > 1 ? 1 : s) / RAD};
  },
  SearchRiseSet: function(body, observer, dir, start, days) {
    var sLat = Math.sin(observer.latitude * RAD), cLat = Math.cos(observer.latitude * RAD);
    var hit = searchCrossing(body === 'Sun' ? sunAltitude : moonAltitude, dir, start.getTime(), days,
      sLat, cLat, observer.longitude * RAD);
    return hit === null ? null : {date: new Date(hit)};
  }
};

module.exports = lunar;
