#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
version=$(node -p 'require("./package.json").version')
out="$PWD/build/store${version//./}/gallery"
mkdir -p "$out"
# The simulated data below replaces the companion in this emulator-only copy.
cp "build/release/SingleHanded-$version.pbw" "$out/../simulator.pbw"
zip -qd "$out/../simulator.pbw" pebble-js-app.js
# Isolate simulated weather, hands and clock from personal SDK settings.
sdk="$HOME/Library/Application Support/Pebble SDK/SDKs"
export HOME="$PWD/build/store-simulator"
export TMPDIR="$HOME/tmp/"
mkdir -p "$TMPDIR" "$HOME/Library/Application Support/Pebble SDK"
if [[ -d "$sdk" && ! -e "$HOME/Library/Application Support/Pebble SDK/SDKs" ]]; then
  ln -s "$sdk" "$HOME/Library/Application Support/Pebble SDK/SDKs"
fi
platform=gabbro
msg(){ pebble send-app-message --emulator "$platform" --int "$@"; }
shot(){ pebble screenshot --no-open --emulator "$platform" "$out/gabbro_$1.png"; }
pebble install --emulator "$platform" "$out/../simulator.pbw"
sleep 2
# Match the settings sample at 10:13 Central European time. The emulator
# runs in UTC, so the three sample rays use -1, -6 and -9 hour offsets
# to show UK, New York and San Francisco relative to the local hand.
pebble emu-set-time --emulator gabbro 1798452780
weather=(10003=0 10006=-1970912768 10007=582 10011=0 10012=0 10013=536870912 10014=-539256732 10015=2386075 10016=0 10017=0 10018=0 10019=0)
msg 10020=18 10025=1 10002=1 10004=1 10021=3 10038=63 10037=1 10000=480 10001=960 10008=40 "${weather[@]}" --string 10022=000064----030007UK--089009NYC-012052SF--
msg 10026=29974213 10027=120 10028=29974440 10029=29975160 10042=29973720 10043=29974080
shot 0

# Restore the 24-hour gallery setup and forecast for the remaining shots.
pebble emu-set-time --emulator "$platform" 1798452600
weather=(10003=0 10006=710000000 10007=309 10011=0 10012=0 10013=839909376 10014=1828632147 10015=591812457 10016=273 10017=1108344832 10018=291 10019=0)
msg 10002=0 10000=480 10001=960 10008=40
msg 10026=29974210 10027=120 10028=29973860 10029=29974580 10039=29974250
msg 10020=22 10037=1 10025=3 "${weather[@]}" --string 10022=000064----
shot 2
msg 10025=1 "${weather[@]}" --string 10022=000112----281009NYC-389007TYO-
shot 3
msg 10020=19 10025=0 "${weather[@]}" --string 10022=000048----
shot 4
# Zoom last so the preview timer cannot obscure subsequent shots.
pebble emu-set-time --emulator "$platform" 1798461600
msg 10020=18 10037=0 10035=1 10036=15 10034=1 "${weather[@]}" --string 10022=000048----
shot 1
