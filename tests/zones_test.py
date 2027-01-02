"""Run with python3 -m unittest discover -s tests -p 'zones_test.py'."""
import json
import unittest
from pathlib import Path
from datetime import datetime, timezone
from zones import transitions


def local_time(zone, stamp):
    minute = int(datetime.fromisoformat(stamp).replace(tzinfo=timezone.utc).timestamp()) // 60
    offset = next(v for t, v in reversed(transitions(zone)) if t <= minute)
    return divmod((minute + offset) % 1440, 60)


class ZoneTests(unittest.TestCase):
    def test_dial_labels(self):
        path = Path(__file__).resolve().parents[1] / 'cities.json'
        cities = json.loads(path.read_text())
        self.assertLessEqual(len(cities), 1000)
        for name, _, code, country in cities[1:]:
            self.assertTrue(country)
            self.assertRegex(code, r'^[A-Z]{2,3}$')
            self.assertTrue(name)

    def test_dst(self):
        self.assertEqual(local_time('America/New_York', '2026-03-08T06:59'), (1, 59))
        self.assertEqual(local_time('America/New_York', '2026-03-08T07:00'), (3, 0))
        self.assertEqual(local_time('Europe/London', '2026-10-25T00:59'), (1, 59))
        self.assertEqual(local_time('Europe/London', '2026-10-25T01:00'), (1, 0))
        self.assertEqual(local_time('Australia/Sydney', '2026-12-28T14:22'), (1, 22))
        self.assertEqual(local_time('Australia/Sydney', '2026-06-28T14:22'), (0, 22))

    def test_fractional_offsets(self):
        self.assertEqual(local_time('Asia/Kathmandu', '2026-01-01T22:25'), (4, 10))
        self.assertEqual(local_time('Asia/Kolkata', '2026-01-01T22:25'), (3, 55))
