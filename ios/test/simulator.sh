#!/bin/bash
# simulator.sh: Starts the application in the iPad simulator, loads a tape,
# and checks that the picture shows what the program on it does
# Copyright (c) 2026 Viktor (GitHub: Viktor318); GPL version 2 or later

set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
BUILD="$HERE/../build"
SHOTS="$BUILD/shots"
APP="$BUILD/sim/Build/Products/Release-iphonesimulator/Fuse.app"
ID=hu.viktor318.fuse
mkdir -p "$SHOTS"

DEVICE="$(xcrun simctl list devices available -j | python3 -c '
import json, sys
for runtime, devices in json.load(sys.stdin)["devices"].items():
    if "iOS" in runtime:
        for device in devices:
            if "iPad" in device["name"]: print(device["udid"])' | tail -1)"
echo "Device: $DEVICE"
xcrun simctl boot "$DEVICE"
xcrun simctl bootstatus "$DEVICE" -b > /dev/null
xcrun simctl install "$DEVICE" "$APP"

python3 "$HERE/make_tape.py" "$BUILD/proba.tap"

# shot <name> <rotation> <arguments of the application...>
# The picture also goes to the log, as base64
shot() {
  local name="$1" turn="$2"
  shift 2
  xcrun simctl launch --terminate-running-process \
    --stderr="$SHOTS/$name.txt" "$DEVICE" "$ID" \
    --open "$BUILD/proba.tap" -AppleLanguages "(hu)" "$@"
  sleep 25
  xcrun simctl io "$DEVICE" screenshot "$SHOTS/$name.png"
  grep "Fuse:" "$SHOTS/$name.txt" || true
  sips -r "$turn" -Z 900 -s format jpeg -s formatOptions 55 \
    "$SHOTS/$name.png" --out "$BUILD/small.jpg" > /dev/null
  echo "-----BEGIN PICTURE $name-----"
  base64 -i "$BUILD/small.jpg" | fold -w 200
  echo "-----END PICTURE-----"
  # Still running?
  xcrun simctl spawn "$DEVICE" launchctl list | grep "$ID"
}

shot portrait 0 -showJoystick YES
shot split 270 --landscape
shot bottom 270 --landscape -overPicture YES
shot top 270 --landscape -overPicture YES -keyboardOnTop YES
shot full 270 --landscape -overPicture YES -keyboardOnTop YES \
  -fullScreen YES -showJoystick YES -keyOpacity 0.05
