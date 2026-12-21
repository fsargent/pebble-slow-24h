# SingleHanded

One hand, one turn per day. Five designs in one watchface for **Pebble Time Round** (Chalk, 180 × 180) and **Time Round 2** (Gabbro, 260 × 260).

[Install SingleHanded from the Pebble Appstore](https://apps.repebble.com/69d3225fb11d3300099f6ac7)

Open **SingleHanded → Settings → Dial** in the Pebble phone app, choose a design and tap **Save**. You can also switch between 12- and 24-hour numerals or hide the forecast. The watch remembers your choice.

| Rain rim · Probability | Rainfall · Intensity |
| :---: | :---: |
| ![A thin band of blue around the full day and night dial](screenshots/gabbro-4.png) | ![Quarter-hour bars grow inward with heavier rain](screenshots/gabbro-5.png) |
| Five shades show the chance of precipitation. | Thicker bars mean heavier rain and showers. |

Both rims show **96 quarter-hour intervals**. Rain rim starts at 10%, 30%, 50%, 70% and 90%, getting darker as the chance increases. Rainfall uses 15 nonzero levels with a square-root scale so drizzle stays visible. The thickest bar represents 10 mm/h or more. [Open-Meteo](https://open-meteo.com/en/docs) interpolates hourly data in some regions.

| #1 · Full dial | #2 · Outer ring | #3 · Tides |
| :---: | :---: | :---: |
| ![Red hand, full daylight dial and blue rain sectors](screenshots/gabbro-1.png) | ![Tapered hand and a slim blue rain ring](screenshots/gabbro-2.png) | ![Variable-width sea level bars around a white dial](screenshots/gabbro-3.png) |

Version 1.5.0 updates the original SingleHanded #1 in place. Earlier standalone installations of #2 and #3 remain separate. All screenshots use the Time Round 2 at its native 260 × 260 resolution with simulated forecasts.

## Reading the dial

**Midnight** sits at the bottom, **6 am** on the left, **noon** at the top and **6 pm** on the right. The hand advances once a minute. Switching to 12-hour numerals changes only the labels.

- **Daylight** appears in white, night in black. The grey wedges mark estimated civil twilight, when the sun is between the horizon and 6° below it.
- **Rain** appears in blue on #1 and #2. Light blue means a 30–50% chance of precipitation, medium blue 51–79% and dark blue 80% or higher. Clear space means less than 30%.
- **Battery** wraps around the centre pin. The arc turns red at 20% or below.
- **Flick your wrist** to see the exact time, date and battery percentage for six seconds. Tap again to dismiss the details early. On #3 you also get the next estimated high and low.

<p align="center">
  <img src="screenshots/gabbro-detail-1.png" width="260" height="260" alt="Time above the hand and date below it on the full dial">
  <img src="screenshots/gabbro-detail.png" width="260" height="260" alt="Wrist flick on Time Round 2 showing the time, date, battery and next high and low water">
</p>

## Tides

The blue bars on #3 show hourly sea levels relative to the day’s range. Thicker bars mean higher water. The wrist view shows **H** for the next high and **L** for the next low in local 24-hour time. A **+** marks tomorrow.

The [Open-Meteo Marine API](https://open-meteo.com/en/docs/marine-weather-api) provides modeled sea level including tides and atmospheric effects. We estimate turning times from adjacent hourly samples. The model can miss local harbour conditions. **Use official tide tables for navigation and coastal safety.**

## Setup and troubleshooting

Allow location and forecast access in the Pebble phone app. Open watchface settings to choose 12-hour numerals or hide the forecast. The phone sends coordinates rounded to three decimal places to [Open-Meteo](https://open-meteo.com/) for local daylight and weather. Only #3 also contacts the marine service.

The forecast refreshes on launch and every three hours, including midnight. The watch retries hourly when overdue. An **orange !** means data is missing, from another day or at least six hours old. Flick your wrist to see **Check Settings** below the date. The watch keeps the previous dial and hides stale tide times. Check phone connectivity and permissions, then reopen the face for a fresh sync. Before the first successful daylight update the defaults are 05:30 and 19:15.

## Build the watchface

Install [Pebble SDK](https://developer.repebble.com/sdk/) 4.44 and Pebble Tool 5.5.0. Python 3 stages the build. Node.js runs the forecast tests.

```sh
python3 build.py
node tests/forecast.js
pebble install --emulator chalk build/release/SingleHanded-1.5.0.pbw
```

The single package includes both round platforms. Use `gabbro` for the larger emulator. To install over a [Developer Connection](https://developer.repebble.com/guides/tools-and-resources/developer-connection/), replace `--emulator chalk` with `--phone <IP>` for LAN testing.

| File | Purpose |
| --- | --- |
| [package.json](package.json) | App identity, permissions and message keys |
| [build.py](build.py) | Stage the release and verify package metadata and binaries |
| [src/c/24h.c](src/c/24h.c) | Dial, gestures, cached forecasts and refresh schedule |
| [src/pkjs/index.js](src/pkjs/index.js) | Location, network requests, settings and watch messages |
| [src/pkjs/forecast.js](src/pkjs/forecast.js) | Civil twilight, rain bands and sea level estimates |

The release defaults to Full dial. Only the screenshot fixtures use a fixed design. The old design branches remain available for history.

Run `./take-screenshots.sh` on macOS to capture both emulator sizes at 10:10, or pass a time such as `14:30:00`. It uses simulated data in `build/demo/` and leaves the release packages untouched. Only distribute packages from `build/release/`.
