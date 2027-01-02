"""Compile IANA offsets into the watch binary. City indices persist, so only append entries."""
from datetime import datetime, timezone
from functools import lru_cache
import re
from zoneinfo import ZoneInfo


@lru_cache(None)
def transitions(name):
    zone = ZoneInfo(name)

    def offset(minute):
        return int(datetime.fromtimestamp(minute * 60, zone).utcoffset().total_seconds() // 60)

    start = int(datetime(2025, 1, 1, tzinfo=timezone.utc).timestamp()) // 60
    end = int(datetime(2041, 1, 1, tzinfo=timezone.utc).timestamp()) // 60
    result = [(start, offset(start))]
    for day in range(start + 1440, end + 1, 1440):
        if offset(day) == result[-1][1]:
            continue
        low, high = day - 1440, day
        while high - low > 1:
            mid = (low + high) // 2
            if offset(mid) == result[-1][1]:
                low = mid
            else:
                high = mid
        result.append((high, offset(high)))
    return tuple(result)


def generate(cities, dest):
    assert len(cities) <= 1000
    catalog = []
    rules, rows = {}, []
    for name, zone, code, country in cities:
        changes = transitions(zone or 'UTC')
        idx = rules.setdefault(changes, len(rules))
        rows.append(f'  rule_{idx},')
        # Include seasonal aliases even when the other season is active.
        tz = ZoneInfo(zone or 'UTC')
        names = {offset: datetime.fromtimestamp(minute * 60, tz).tzname()
                 for minute, offset in changes}
        catalog.append([name, country, idx, names])
    lines = ['#pragma once', 'typedef struct { int32_t minute; int16_t offset; } Change;']
    for changes, idx in rules.items():
        entries = ','.join('{%d,%d}' % pair for pair in changes)
        lines.append('static const Change rule_%d[] = {%s,{0,0}};' % (idx, entries))
    lines.extend(['#ifdef PBL_PLATFORM_GABBRO', 'static const char *const zone_names[] = {'])
    for name, _, code, _ in cities:
        label = name.upper() if re.fullmatch('[A-Z ]{1,9}', name.upper()) else code
        lines.append(f'  "{label}",')
    lines.extend(['};', 'static const char *const zone_codes[] = {'])
    lines.extend(f'  "{code}",' for _, _, code, _ in cities)
    lines.extend(['};', '#endif'])
    dest.write_text('\n'.join(lines + ['static const Change *const cities[] = {'] + rows + ['};', '']))
    return {'catalog': catalog, 'rules': list(rules)}
