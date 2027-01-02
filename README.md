# SingleHanded

One hand, one turn per day. Sixteen dial layouts in one watchface for **Pebble Time Round** (Chalk, 180 × 180) and **Time Round 2** (Gabbro, 260 × 260).

[Install SingleHanded from the Pebble Appstore](https://apps.repebble.com/69d3225fb11d3300099f6ac7)

Under **Settings → Hands → Add time zone**, search by city, country, abbreviation (including seasonal names like PST or PDT), or current offset such as UTC+5:45. Each result shows the difference from your phone. Select UTC for a fixed reference. The main hand always shows local time.

Add up to five extra hands. For each hand, including local time, choose **Thin** or **Thick**, pick any of the 64 colours and optionally enter one to four letters. Choose **Thick** and black for the original tapered hand. On Round 2, each line runs to the edge with the label halfway along it. Leave the label blank for an unlabelled local hand and automatic city names on extra hands. Matching times share the first line, with the local hand taking priority. Zoom shows only local time. Tap **Remove** to delete a hand, then **Save** to apply changes.

The watch calculates city times offline from IANA rules bundled for 2025–2040. Rebuild with updated time zone data if a country changes its clocks.

Open **SingleHanded → Settings → Watch face**. The preview uses sample data and updates as you change the controls. Tap **Save** to send your choices to the watch.

- **Time format** switches the hour numbers and digital time between 12 and 24 hours. The hand still turns once per day.
- **Marking order** sets whether ticks or numerals sit closer to the edge. Choose **Ticks outside** and **Inner** for ticks, numerals, then forecast from the rim inward.
- **Forecast position** places the forecast inside the hour marks or at the outer edge.
- **Forecast style** uses a rim for rain probability or bars for rainfall intensity.
- **Background** fills the dial with day and night colours or keeps a white centre.

Tap **Day** or **Night** to choose from 64 Pebble colours. The same palette is available for every hand. Greys are at the top, followed by rows of related hues ordered from light to dark using OKLCH. Numerals adjust for contrast. **Reset colours** restores white days and black nights. The settings page follows your phone’s theme.

When **Quiet Time** is active, the Pebble mouse appears below the center pin on all sixteen layouts. It moves slightly aside as the hand passes midnight. It updates on redraw, including when you return to the watchface and at the next minute tick.

| Inner rim | Outer rim | Inner bars | Outer bars |
| :---: | :---: | :---: | :---: |
| ![Inner rim](screenshots/gabbro-16.png) | ![Outer rim](screenshots/gabbro-17.png) | ![Inner bars](screenshots/gabbro-18.png) | ![Outer bars](screenshots/gabbro-19.png) |
| ![Inner rim with white centre](screenshots/gabbro-20.png) | ![Outer rim with white centre](screenshots/gabbro-21.png) | ![Inner bars with white centre](screenshots/gabbro-22.png) | ![Outer bars with white centre](screenshots/gabbro-23.png) |

The rain forecast uses 96 quarter-hour intervals. **Rim** uses five shades of blue, with darker shades indicating higher probability. **Bars** use 15 heights up to 4 mm/h. Under **Forecast → Rain filters**, the default minimums are 30% for Rim and 0.1 mm/h for Bars. [Open-Meteo](https://open-meteo.com/en/docs) interpolates hourly data in some regions.

Quarter-hour dots mark :15 and :45 on dials with minute divisions. Longer lines mark half hours and hours. Zoom retains the original tick lengths.

SingleHanded uses PBLKit to smooth the dial arcs and zoomed numerals. It caches the background between hand movements and updates the original SingleHanded #1 in place. The standalone #2 and #3 listings are now unlisted. Existing installations remain separate. All screenshots use the Time Round 2 at its native 260 × 260 resolution with simulated forecasts.

## Reading the dial

**Midnight** sits at the bottom, **6 am** on the left, **noon** at the top and **6 pm** on the right. The hand uses the current second, with fractional pixel shading. It redraws every 15 seconds on the normal dial and every second in zoom.

- **Daylight** defaults to white and night to black. A blend of the two marks estimated civil twilight.
- **Battery** wraps around the centre pin. The arc turns red at 20% or below.
- **Digital details** shows the time, date and battery. Choose **Display → Digital details** to set the trigger or turn it off. Round 2 defaults to **Backlight**. The original Time Round defaults to **Tilt and hold**.
- **Show after** sets the delay from the backlight turning on or your wrist settling into a viewing position. Choose immediately or 0.5, 1, 1.5, 2, 3 or 5 seconds. The default is 1 second. Keep the delay shorter than your backlight duration.
- **Tap to zoom** is a separate switch under Display. It works even with Digital details off. Choose a Zoom duration from 2 to 15 seconds (default 6). A tap redraws the current dial around the hand at 4× with full-resolution numerals and markings. Hold still and tap the glass, then tap again to dismiss. Zoom takes priority over digital details until dismissed. This mode samples motion at 50 Hz and uses extra battery.
- **Zoom on backlight** on Round 2 shows the same magnified dial when the backlight comes on. Set **Show after** to **Immediately** for the fastest response.
- **Show for** limits the hint to 2, 3, 5, 6, 10 or 15 seconds. **Automatic** keeps it visible until the light goes out or you lower your wrist, depending on the trigger. Either event can end its corresponding hint early. **Wrist flick** responds immediately and defaults to six seconds. Flick again to dismiss.

<p align="center">
  <img src="screenshots/gabbro-detail-1.png" width="260" height="260" alt="Time above the hand and date below it on the full dial">
  <img src="screenshots/gabbro-detail.png" width="260" height="260" alt="Wrist flick on Time Round 2 showing the time, date and battery on the tide dial">
</p>

![Rainfall magnified around the hand at 4×](screenshots/gabbro-zoom.png)

## Moon tracking

Choose **Settings → Watch face → Moon display**. Drag **Time** through the day or **Date** through the current year. **Now** resets both. The preview uses the latest location available in this session, falling back to London in UTC. Rain and tides are samples. Saving never changes the watch clock or sends the preview date.

| Off | Outer rim (default) | Inner rim | Moon centre |
| --- | --- | --- | --- |
| ![No lunar indicators](screenshots/gabbro-moon-off.png) | ![Moon at the edge](screenshots/gabbro-moon-outer.png) | ![Moon inside the forecast](screenshots/gabbro-moon-inner.png) | ![Large waxing Moon](screenshots/gabbro-moon-centre.png) |

The lavender arc runs clockwise from moonrise to moonset. When the Moon is below the horizon, the arc shows the next interval. With either rim, the small Moon rises on the left, reaches the top at its highest point and sets on the right. The phone calculates the peak from your location. Below the horizon the icon dims, moves through the bottom at its lowest altitude and returns to the left at moonrise. It moves at a steady rate between each pair of events. **Moon centre** fills the space inside the forecast with the phase, with the time hands above it.

Choose **Off** and save to stop the calculations, remove the lunar indicators and clear the watch’s lunar cache. Rain, tides and daylight keep their existing settings.

The phone uses [Astronomy Engine](https://github.com/cosinekitty/astronomy) and the existing location fix. The preview illustrates the arc with sample data. If the watch has no usable lunar interval, it requests a lunar update every 15 minutes while tracking is enabled. This requires no weather request. The watch can use cached intervals for up to 48 hours. Times are rounded to the nearest minute and assume a clear horizon.

## Tides

Enable **Forecast → Show tides instead of rain** on any dial. Turn it off to return to rain with your filters preserved. Hourly sea level is scaled to the day’s range. Higher water gives a darker rim or taller bars.

The [Open-Meteo Marine API](https://open-meteo.com/en/docs/marine-weather-api) provides modeled sea level including tides and atmospheric effects. We estimate turning times from adjacent hourly samples. The model can miss local harbour conditions. **Use official tide tables for navigation and coastal safety.**

## Setup and troubleshooting

Allow location and forecast access in the Pebble phone app. Open watchface settings to choose 12-hour numerals or hide the forecast. SingleHanded sends coordinates rounded to three decimal places to [Open-Meteo](https://open-meteo.com/) for sunrise, sunset and forecasts. Rim and Bars use 15-minute rain forecasts. Tides uses Open-Meteo’s marine service. Hiding the forecast still requests daylight times but skips rain and tides.

Rain refreshes on launch and every half hour. Tides and daylight-only forecasts refresh every three hours, including midnight, with hourly retries when overdue. An **orange !** means data is missing, from another day or at least six hours old. Reveal the details to see **Check Settings**. The watch keeps the previous dial and hides stale tide times. Check phone connectivity and permissions, then reopen the face for a fresh sync. Before the first successful daylight update the defaults are 05:30 and 19:15.

## Build the watchface

Install [Pebble SDK](https://developer.repebble.com/sdk/) 4.44 and Pebble Tool 5.5.0. Python 3 stages the build. Node.js runs the forecast tests.

```sh
npm ci
python3 build.py
node tests/forecast.js
node tests/moon.js
for test in moon tilt knock; do cc "tests/$test.c" -o "build/$test" && "build/$test"; done
pebble install --emulator chalk build/release/SingleHanded-2.0.5.pbw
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

New installations default to Inner, Bars and Day & night. Only the screenshot fixtures use a fixed design. The old design branches remain available for history.

Run `./take-screenshots.sh` on macOS to capture both emulator sizes at 10:10, or pass a time such as `14:30:00`. It uses simulated data in `build/demo/` and leaves the release packages untouched. Only distribute packages from `build/release/`.

The Quiet Time mouse comes from [PebbleOS](https://github.com/coredevices/pebbleOS/blob/main/pebble/apps/normal/resources/base/images/Pebble_80x80_Quiet_time_mouse.svg) under the [Apache 2.0 license](resources/LICENSE-pebbleOS.txt). The PNGs are 18 and 26 pixel renders of the original SVG.

## Publish an update

Keep the tested PBW in `build/release`. Update [the store description](store/description.txt) and write release notes in `store/<version>.txt`. Use `uv` to run the release script and `pebble login` to authenticate with RePebble. The gallery script uses the macOS SDK layout and an isolated emulator. It inserts sample data into an emulator-only copy. The publisher always uses the original PBW.

```sh
bash store/screenshots.sh
uv run --no-project --with requests python store/release.py
```

Review the five Round 2 screenshots under `build/store<version without dots>/gallery`. The store defaults to the smaller Round images when both sizes are present. Use only the 260 × 260 gallery, starting with time zones and 4× zoom. The PBW supports both watches. The default check reads the public RePebble listing and verifies the watchface UUID, package version and image sizes. For an existing version it also compares the public download with the tested PBW.

Publish only to RePebble using the original SingleHanded listing.

```sh
uv run --no-project --with requests python store/release.py --publish
```
