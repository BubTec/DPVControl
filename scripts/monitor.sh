#!/usr/bin/env bash
# Open the serial monitor (interactive, exit with Ctrl+C).
#
# Usage:
#   ./scripts/monitor.sh
#   ./scripts/monitor.sh --port /dev/ttyUSB0 [--baud 115200]

. "$(dirname "${BASH_SOURCE[0]}")/_common.sh"

port=''
baud=115200
while [ $# -gt 0 ]; do
  case "$1" in
    --port) need_value "$@"; port="$2"; shift ;;
    --baud) need_value "$@"; baud="$2"; shift ;;
    -h | --help) show_help; exit 0 ;;
    *) bad_option "$1" ;;
  esac
  shift
done

cd "$REPO_ROOT"
pio_args=(device monitor -e "$PIO_ENV" -b "$baud")
if [ -n "$port" ]; then pio_args+=(-p "$port"); fi
invoke_pio "${pio_args[@]}"
