# SingleHanded

One hand, one turn per day. Five designs in one watchface for **Pebble Time Round** (Chalk, 180 × 180) and **Time Round 2** (Gabbro, 260 × 260).

[Install SingleHanded from the Pebble Appstore](https://apps.repebble.com/69d3225fb11d3300099f6ac7)

**Settings theme** follows your phone by default. Choose **Light** or **Dark** to override it, then tap **Save**. This affects the settings page only. Each dial includes an offline Round 2 preview with simulated data.

Open **SingleHanded → Settings → Dial** in the Pebble phone app, choose a design and tap **Save**. Choose **Display → Hand** for a red hand with a fine tip or a thicker, tapered black hand. The hand stays the same when you change designs. You can also switch between 12- and 24-hour numerals or hide the forecast. The watch remembers your choice.

When **Quiet Time** is active, the Pebble mouse appears below the center pin on all five dials. It moves slightly aside as the hand passes midnight. It updates on redraw, including when you return to the watchface and at the next minute tick.

| Rain rim · Probability | Rainfall · Intensity |
| :---: | :---: |
| ![A thin band of blue around the full day and night dial](screenshots/gabbro-4.png) | ![Quarter-hour bars grow inward with heavier rain](screenshots/gabbro-5.png) |
| Five shades show the chance of precipitation. | Thicker bars mean heavier rain and showers. |

![Rainfall with the tapered black hand at night](screenshots/gabbro-black.png)

Under **Settings → Rain filters**, Rainfall hides rates below **0.5 mm/h** by default. Choose **Any rain** to include drizzle. The minimum chance defaults to **30%**. Choose **10%** for the original Rain rim, or raise the cutoff to filter all probability designs. Full dial and Outer ring always start at 30% or higher. Filters apply on the next successful forecast after saving.

Both rims show **96 quarter-hour intervals**. Rain rim starts at 10%, 30%, 50%, 70% and 90%, getting darker as the chance increases. Rainfall uses 15 heights and five shades of blue. Heavier rain reaches farther inward and gets darker. The scale runs up to 4 mm/h, filling 24 pixels on Round 2 and 16 on Time Round. [Open-Meteo](https://open-meteo.com/en/docs) interpolates hourly data in some regions.

| #1 · Full dial | #2 · Outer ring | #3 · Tides |
| :---: | :---: | :---: |
| ![Red hand, full daylight dial and blue rain sectors](screenshots/gabbro-1.png) | ![Tapered hand and a slim blue rain ring](screenshots/gabbro-2.png) | ![Variable-width sea level bars around a white dial](screenshots/gabbro-3.png) |

Quarter-hour dots mark :15 and :45 on dials with minute divisions. Longer lines mark half hours and hours. Zoom retains the original tick lengths.

SingleHanded uses PBLKit to smooth the dial arcs and zoomed numerals. It caches the background between hand movements and updates the original SingleHanded #1 in place. The standalone #2 and #3 listings are now unlisted. Existing installations remain separate. All screenshots use the Time Round 2 at its native 260 × 260 resolution with simulated forecasts.

## Reading the dial

**Midnight** sits at the bottom, **6 am** on the left, **noon** at the top and **6 pm** on the right. The hand uses the current second, with fractional pixel shading. It redraws every 15 seconds on the normal dial and every second in zoom. Switching to 12-hour numerals changes only the labels.

- **Daylight** appears in white, night in black. The grey wedges mark estimated civil twilight, when the sun is between the horizon and 6° below it.
- **Rain** appears in blue on #1 and #2. Light blue means a 30–50% chance of precipitation, medium blue 51–79% and dark blue 80% or higher. Clear space means less than 30%.
- **Battery** wraps around the centre pin. The arc turns red at 20% or below.
- **Digital details** shows the time, date and battery, plus upcoming high and low water on Tides. Choose **Display → Digital details** to set the trigger or turn it off. Round 2 defaults to **Backlight**. The original Time Round defaults to **Tilt and hold**.
- **Show after** sets the delay from the backlight turning on or your wrist settling into a viewing position. Choose immediately or 0.5, 1, 1.5, 2, 3 or 5 seconds. The default is 1 second. Keep the delay shorter than your backlight duration.
- **Tap to zoom** redraws the current dial around the hand at 4× with full-resolution numerals and markings. Hold still and tap the glass, then tap again to dismiss. Automatic lasts six seconds. This mode samples motion at 50 Hz and uses extra battery.
- **Zoom on backlight** on Round 2 shows the same magnified dial when the backlight comes on. Set **Show after** to **Immediately** for the fastest response.
- **Show for** limits the hint to 2, 3, 5, 6, 10 or 15 seconds. **Automatic** keeps it visible until the light goes out or you lower your wrist, depending on the trigger. Either event can end its corresponding hint early. **Wrist flick** responds immediately and defaults to six seconds. Flick again to dismiss.

<p align="center">
  <img src="screenshots/gabbro-detail-1.png" width="260" height="260" alt="Time above the hand and date below it on the full dial">
  <img src="screenshots/gabbro-detail.png" width="260" height="260" alt="Wrist flick on Time Round 2 showing the time, date, battery and next high and low water">
</p>

## Moon tracking

The thin lavender arc on the outer edge runs clockwise from moonrise to moonset. The small disc at its midpoint shows the current phase. If the Moon is below the horizon, the arc shows the next interval. The hand shows where you are in that interval when the Moon is up.

![Moon arc and phase on Rainfall](screenshots/gabbro-moon.png) ![Moonrise and moonset below the date](screenshots/gabbro-moon-detail.png)

Reveal digital details for **↑ moonrise** and **↓ moonset**, in local 24-hour time. Read the times as a pair. For example, 15:20 to 04:40 crosses midnight. For prolonged polar intervals the hint shows **Moon up** or **Moon down**.

Moon tracking defaults to on for every dial. Turn off **Settings → Display → Moon tracking** and save to stop the calculations, remove the lunar indicators and clear the watch’s lunar cache. Rain, tides and daylight keep their existing settings.

The phone uses [Astronomy Engine](https://github.com/cosinekitty/astronomy) and the existing location fix. There is no lunar web request. The watch can use cached intervals for up to 48 hours. Times are rounded to the nearest minute and assume a clear horizon.

## Tides

The blue bars on #3 show hourly sea levels relative to the day’s range. Thicker bars mean higher water. The wrist view shows **H** for the next high and **L** for the next low in local 24-hour time. A **+** marks tomorrow.

The [Open-Meteo Marine API](https://open-meteo.com/en/docs/marine-weather-api) provides modeled sea level including tides and atmospheric effects. We estimate turning times from adjacent hourly samples. The model can miss local harbour conditions. **Use official tide tables for navigation and coastal safety.**

## Setup and troubleshooting

Allow location and forecast access in the Pebble phone app. Open watchface settings to choose 12-hour numerals or hide the forecast. SingleHanded sends coordinates rounded to three decimal places to [Open-Meteo](https://open-meteo.com/) for sunrise, sunset and forecasts. Full dial and Outer ring use hourly rain probabilities. Rain rim and Rainfall use 15-minute forecasts. Tides uses Open-Meteo’s marine service. Hiding the forecast still requests daylight times but skips rain and tides.

The forecast refreshes on launch and every three hours, including midnight. The watch retries hourly when overdue. An **orange !** means data is missing, from another day or at least six hours old. Reveal the details to see **Check Settings**. The watch keeps the previous dial and hides stale tide times. Check phone connectivity and permissions, then reopen the face for a fresh sync. Before the first successful daylight update the defaults are 05:30 and 19:15.

## Build the watchface

Install [Pebble SDK](https://developer.repebble.com/sdk/) 4.44 and Pebble Tool 5.5.0. Python 3 stages the build. Node.js runs the forecast tests.

```sh
npm ci
python3 build.py
node tests/forecast.js
node tests/moon.js
for test in moon tilt knock; do cc "tests/$test.c" -o "build/$test" && "build/$test"; done
pebble install --emulator chalk build/release/SingleHanded-1.8.1.pbw
```

The single package includes both round platforms. Use `gabbro` for the larger emulator. To install over a [Developer Connection](https://developer.repebble.com/guides/tools-and-resources/developer-connection/), replace `--emulator chalk` with `--phone <IP>` for LAN testing.

| File | Purpose |
| --- | --- |
| [package.json](package.json) | App identity, permissions and message keys |
| [build.py](build.py) | Stage the release and verify package metadata and binaries |
| [src/c/24h.c](src/c/24h.c) | Dial, gestures, cached forecasts and refresh schedule |
| [src/pkjs/moon.js](src/pkjs/moon.js) | Lunar phase and local horizon crossings |
| [src/pkjs/index.js](src/pkjs/index.js) | Location, network requests, settings and watch messages |
| [src/pkjs/forecast.js](src/pkjs/forecast.js) | Civil twilight, rain bands and sea level estimates |

The release defaults to Full dial. Only the screenshot fixtures use a fixed design. The old design branches remain available for history.

Run `./take-screenshots.sh` on macOS to capture both emulator sizes at 10:10, or pass a time such as `14:30:00`. It uses simulated data in `build/demo/` and leaves the release packages untouched. Only distribute packages from `build/release/`.

The Quiet Time mouse comes from [PebbleOS](https://github.com/coredevices/pebbleOS/blob/main/pebble/apps/normal/resources/base/images/Pebble_80x80_Quiet_time_mouse.svg) under the [Apache 2.0 license](resources/LICENSE-pebbleOS.txt). The PNGs are 18 and 26 pixel renders of the original SVG.
