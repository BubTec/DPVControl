---
description: Check, build and flash the scooter via USB (scripts/flash-usb.sh or flash-usb.ps1)
---
Flash the firmware to the scooter ESP32 via USB. Extra arguments: `$ARGUMENTS` (e.g. `--port /dev/ttyUSB0`, on Windows `-Port COM4`).

1. Run `./scripts/check.sh` (Linux/macOS) or `./scripts/check.ps1` (Windows). Stop and report if it fails.
2. Run `./scripts/flash-usb.sh --no-build $ARGUMENTS` or `./scripts/flash-usb.ps1 -NoBuild $ARGUMENTS`.
3. Report the flashed version and the used port. On failure show the relevant esptool lines and typical causes
   (wrong/busy port, serial monitor still open, BOOT button needed).

Do not open the serial monitor; it is interactive.
