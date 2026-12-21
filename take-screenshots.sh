#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
python3 build.py --demo
mkdir -p screenshots
for platform in chalk gabbro; do
  for design in 1 2 4 5 3; do
    pebble install --emulator "$platform" "build/demo/SingleHanded-demo-$design.pbw"
    pebble emu-set-time --emulator "$platform" "${1:-10:10:00}"
    sleep 2
    pebble screenshot --emulator "$platform" --no-open "screenshots/$platform-$design.png"
    if [[ "$platform" == gabbro && "$design" == 1 ]]; then
      pebble emu-tap --emulator "$platform"
      pebble screenshot --emulator "$platform" --no-open screenshots/gabbro-detail-1.png
    fi
  done
  pebble emu-tap --emulator "$platform"
  pebble screenshot --emulator "$platform" --no-open "screenshots/$platform-detail.png"
done
