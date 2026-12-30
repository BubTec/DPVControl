#!/usr/bin/env bash
# Build the ESP32 firmware. Web files from upload/ are embedded by extra_script.py.
#
# Usage:
#   ./scripts/build.sh
#   ./scripts/build.sh --clean

. "$(dirname "${BASH_SOURCE[0]}")/_common.sh"

clean=0
while [ $# -gt 0 ]; do
  case "$1" in
    --clean) clean=1 ;;
    -h | --help) show_help; exit 0 ;;
    *) bad_option "$1" ;;
  esac
  shift
done

cd "$REPO_ROOT"
if [ "$clean" = 1 ]; then
  write_step "Cleaning $PIO_ENV"
  invoke_pio run -e "$PIO_ENV" -t clean || { write_fail 'Clean failed'; exit 1; }
fi

write_step "Building $PIO_ENV"
invoke_pio run -e "$PIO_ENV" || { write_fail 'Firmware build failed'; exit 1; }

if [ ! -f "$FIRMWARE_BIN" ]; then
  write_fail "Build reported success but $FIRMWARE_BIN is missing"
  exit 1
fi

size_kb="$(wc -c <"$FIRMWARE_BIN" | LC_ALL=C awk '{ printf "%.1f", $1 / 1024 }')"
write_ok "Firmware $(firmware_version) built: .pio/build/$PIO_ENV/firmware.bin ($size_kb KB)"
