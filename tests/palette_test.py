import unittest

from palette import oklch, swatches


class PaletteTests(unittest.TestCase):
    def test_hardware_ids_and_neutrals(self):
        values = swatches()
        self.assertEqual(sorted(values), list(range(64)))
        self.assertEqual(values[:4], [63, 42, 21, 0])

    def test_hue_rows_and_lightness(self):
        values = swatches()[4:]
        previous = 0
        for start in range(0, len(values), 6):
            row = [oklch(n) for n in values[start:start + 6]]
            hues = [(h - 10) % 360 for _, _, h in row]
            self.assertGreaterEqual(min(hues), previous)
            previous = max(hues)
            lightness = [l for l, _, _ in row]
            self.assertEqual(lightness, sorted(lightness, reverse=True))
