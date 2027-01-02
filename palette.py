"""Order Pebble's fixed sRGB palette at build time, keeping hardware IDs intact."""
from math import atan2, degrees, hypot


def oklch(value):
    # Linear sRGB to Oklab, https://bottosson.github.io/posts/oklab/
    def linear(v):
        return ((v / 3 + .055) / 1.055) ** 2.4 if v else 0

    r, g, b = (linear((value >> shift) & 3) for shift in (4, 2, 0))
    l = (.4122214708*r + .5363325363*g + .0514459929*b) ** (1/3)
    m = (.2119034982*r + .6806995451*g + .1073969566*b) ** (1/3)
    s = (.0883024619*r + .2817188376*g + .6299787005*b) ** (1/3)
    lightness = .2104542553*l + .793617785*m - .0040720468*s
    a = 1.9779984951*l - 2.428592205*m + .4505937099*s
    b = .0259040371*l + .7827717662*m - .808675766*s
    return lightness, hypot(a, b), degrees(atan2(b, a)) % 360


def swatches():
    palette = [oklch(i) for i in range(64)]
    chromatic = [i for i, (_, c, _) in enumerate(palette) if c > .001]
    chromatic.sort(key=lambda i: (palette[i][2] - 10) % 360)
    ordered = [63, 42, 21, 0]
    for start in range(0, len(chromatic), 6):
        ordered.extend(sorted(chromatic[start:start+6], key=lambda i: -palette[i][0]))
    return ordered
