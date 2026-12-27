#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
python3 build.py --demo
mkdir -p screenshots
hand_key=$(python3 -c 'import json,zipfile; print(json.loads(zipfile.ZipFile("build/demo/SingleHanded-demo-5.pbw").read("appinfo.json"))["messageKeys"]["KEY_BLACK_HAND"])')
for platform in chalk gabbro; do
  for design in 1 2 4 5 3; do
    pebble install --emulator "$platform" "build/demo/SingleHanded-demo-$design.pbw"
    pebble emu-set-time --emulator "$platform" "${1:-10:10:00}"
    sleep 2
    pebble screenshot --emulator "$platform" --no-open "screenshots/$platform-$design.png"
    if [[ "$design" == 5 ]]; then
      pebble send-app-message --emulator "$platform" --int "$hand_key=1"
      pebble emu-set-time --emulator "$platform" 20:20:00
      sleep 1
      pebble screenshot --emulator "$platform" --no-open "screenshots/$platform-black.png"
    fi
    if [[ "$design" == 1 ]]; then
      pebble emu-tap --emulator "$platform"
      pebble screenshot --emulator "$platform" --no-open "screenshots/$platform-detail-1.png"
    fi
  done
  pebble emu-tap --emulator "$platform"
  pebble screenshot --emulator "$platform" --no-open "screenshots/$platform-detail.png"
done
