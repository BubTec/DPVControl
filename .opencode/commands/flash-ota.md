---
description: Check, build and flash the scooter over WiFi/OTA (scripts/flash-ota.sh or flash-ota.ps1)
---
Flash the firmware to the scooter over WiFi. Extra arguments: `$ARGUMENTS` (e.g. `--target 192.168.1.50`, on Windows `-Target 192.168.1.50`;
default target is the scooter access point `4.3.2.1`).

1. Run `./scripts/check.sh` (Linux/macOS) or `./scripts/check.ps1` (Windows). Stop and report if it fails.
2. Run `./scripts/flash-ota.sh --no-build $ARGUMENTS` or `./scripts/flash-ota.ps1 -NoBuild $ARGUMENTS`.
3. Report old and new device version. If the device is not reachable, remind the user to connect this PC
   to the scooter WiFi (or pass `--target` / `-Target`).
