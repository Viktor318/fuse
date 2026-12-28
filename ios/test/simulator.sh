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

TAPE=yes

# shot <name> <rotation> <arguments of the application...>
# The picture also goes to the log, as base64
shot() {
  local name="$1" turn="$2"
  shift 2
  xcrun simctl launch --terminate-running-process \
    --stderr="$SHOTS/$name.txt" "$DEVICE" "$ID" \
    ${TAPE:+--open "$BUILD/proba.tap"} -AppleLanguages "(hu)" "$@"
  sleep 25
  xcrun simctl io "$DEVICE" screenshot "$SHOTS/$name.png"
  grep "Fuse:" "$SHOTS/$name.txt" || true
  sips -r "$turn" -Z 1200 -s format jpeg -s formatOptions 55 \
    "$SHOTS/$name.png" --out "$BUILD/small.jpg" > /dev/null
  echo "-----BEGIN PICTURE $name-----"
  base64 -i "$BUILD/small.jpg" | fold -w 200
  echo "-----END PICTURE-----"
  # Still running?
  xcrun simctl spawn "$DEVICE" launchctl list | grep "$ID"
}

# Into the background and back, with an interruption that never ends: the
# emulation has to go on
xcrun simctl launch --terminate-running-process \
  --stderr="$SHOTS/resume.txt" "$DEVICE" "$ID" --interrupt
sleep 25
for round in 1 2; do
  xcrun simctl launch "$DEVICE" com.apple.Preferences
  sleep 15
  xcrun simctl launch "$DEVICE" "$ID"
  sleep 15
done
grep "Fuse:" "$SHOTS/resume.txt"
grep -q "interruption began" "$SHOTS/resume.txt"
[ "$(grep -cE "Fuse: [1-9][0-9]+ frames in 4 s after activation, running" \
     "$SHOTS/resume.txt")" -ge 2 ]

# Saved on the way to the background; closed there; started again without a
# file: the program on the tape has to be on the screen
xcrun simctl launch --terminate-running-process "$DEVICE" "$ID" \
  --open "$BUILD/proba.tap"
sleep 20
xcrun simctl launch "$DEVICE" com.apple.Preferences
sleep 10
xcrun simctl terminate "$DEVICE" "$ID"
TAPE=
shot resumed 0
grep -q "Fuse: event 7" "$SHOTS/resumed.txt"
TAPE=yes

shot portrait 0 -showJoystick YES
shot bottom 270 --landscape -overPicture YES
shot fullsolid 270 --landscape -overPicture NO -fullScreen YES \
  -showJoystick YES
shot menu 0 -fullScreen NO -showJoystick NO --menu
shot keyboard 0 -settingsPage 3 --settings

# The keyboards of the later machines; the saved session would start its own
for machine in 128 plus2 plus3; do
  shot "k$machine" 0 -resume NO -startMachine $machine
done
shot k128wide 270 --landscape -resume NO -startMachine 128
shot kplus3over 270 --landscape -resume NO -startMachine plus3 \
  -overPicture YES
shot kpentagon 0 -resume NO -startMachine pentagon -defaultKeyboard 128
grep -q "Fuse: event 6 128" "$SHOTS/k128.txt"

# BASIC as text: load it, then offer it for saving
printf '10 REM proba\n20 FOR n=1 TO 5\n30 PRINT "Szia ";n\n40 NEXT n\n' \
  > "$BUILD/program.bas"
TAPE=
shot basicload 0 --open "$BUILD/program.bas"
grep -q "Fuse: event 3 " "$SHOTS/basicload.txt"
shot basicsave 0 --open "$BUILD/program.bas" --save-basic
grep -q "Fuse: event 9 " "$SHOTS/basicsave.txt"
