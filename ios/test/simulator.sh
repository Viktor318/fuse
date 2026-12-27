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
xcrun simctl launch --stderr="$SHOTS/stderr.txt" --stdout="$SHOTS/stdout.txt" \
  "$DEVICE" "$ID" --open "$BUILD/proba.tap" \
  -AppleLanguages "(hu)" -showJoystick YES
sleep 25
xcrun simctl io "$DEVICE" screenshot "$SHOTS/tape.png"
xcrun simctl spawn "$DEVICE" log show --last 2m --style compact \
  --predicate 'process == "Fuse" AND eventMessage BEGINSWITH "Fuse:"' \
  > "$SHOTS/log.txt" || true
cat "$SHOTS/log.txt"; head -50 "$SHOTS/stderr.txt" || true

# For reading the picture from the log alone
sips -Z 900 -s format jpeg -s formatOptions 55 "$SHOTS/tape.png" \
  --out "$BUILD/small.jpg" > /dev/null
echo "-----BEGIN PICTURE-----"
base64 -i "$BUILD/small.jpg" | fold -w 200
echo "-----END PICTURE-----"

xcrun simctl listapps "$DEVICE" | grep -q "$ID"
xcrun simctl spawn "$DEVICE" launchctl list | grep "$ID"
