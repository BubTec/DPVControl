#!/usr/bin/env bash
# Build and flash the firmware to the ESP32 over USB/serial.
#
# Usage:
#   ./scripts/flash-usb.sh                       # auto-detect port
#   ./scripts/flash-usb.sh --port /dev/ttyUSB0
#   ./scripts/flash-usb.sh --no-build            # flash only the last app build
#   ./scripts/flash-usb.sh --monitor             # open serial monitor afterwards (interactive)

. "$(dirname "${BASH_SOURCE[0]}")/_common.sh"

port=''
build=1
monitor=0
while [ $# -gt 0 ]; do
  case "$1" in
    --port) need_value "$@"; port="$2"; shift ;;
    --no-build) build=0 ;;
    --monitor) monitor=1 ;;
    -h | --help) show_help; exit 0 ;;
    *) bad_option "$1" ;;
  esac
  shift
done

cd "$REPO_ROOT"
if [ "$build" = 1 ]; then "$SCRIPT_DIR/build.sh" || exit 1; fi

if [ ! -f "$FIRMWARE_BIN" ]; then
  write_fail 'No firmware.bin found. Run scripts/build.sh first.'
  exit 1
fi

write_step 'Detected serial devices'
invoke_pio device list || true

write_step "Flashing firmware $(firmware_version) via USB"
# A normal upload includes the bootloader, partition table and initial OTA metadata.
# PlatformIO's nobuild target uploads only the application (see the OTA reset below).
pio_args=(run -e "$PIO_ENV")
if [ "$build" = 0 ]; then pio_args+=(-t nobuild); fi
pio_args+=(-t upload)
if [ -n "$port" ]; then pio_args+=(--upload-port "$port"); fi
if ! invoke_pio "${pio_args[@]}"; then
  write_fail 'USB upload failed (port busy? hold BOOT button? wrong port? Linux: user in group dialout?)'
  exit 1
fi

if [ "$build" = 0 ]; then
  # The app goes to ota_0. After an OTA update the OTA metadata still selects ota_1, so the
  # device would keep running the old firmware: erase it to boot ota_0.
  write_step 'Resetting OTA boot selection to ota_0'
  esptool_args=(pkg exec -p tool-esptoolpy -- esptool.py)
  if [ -n "$port" ]; then esptool_args+=(--port "$port"); fi
  esptool_args+=(erase_region 0xe000 0x2000)
  if ! invoke_pio "${esptool_args[@]}"; then
    write_fail 'Could not reset the OTA boot selection: the device may still run the old firmware'
    exit 1
  fi
fi
write_ok 'Firmware flashed via USB'

if [ "$monitor" = 1 ]; then
  monitor_args=()
  if [ -n "$port" ]; then monitor_args+=(--port "$port"); fi
  "$SCRIPT_DIR/monitor.sh" ${monitor_args[@]+"${monitor_args[@]}"} || true
fi
