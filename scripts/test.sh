#!/usr/bin/env bash
# Run the native unit tests (no hardware needed). Needs g++ on the host.
# Exit codes: 0 = passed, 1 = failed, 2 = toolchain missing.
#
# Usage:
#   ./scripts/test.sh
#   ./scripts/test.sh --filter test_api

. "$(dirname "${BASH_SOURCE[0]}")/_common.sh"

filter=''
while [ $# -gt 0 ]; do
  case "$1" in
    --filter) need_value "$@"; filter="$2"; shift ;;
    -h | --help) show_help; exit 0 ;;
    *) bad_option "$1" ;;
  esac
  shift
done

cd "$REPO_ROOT"
if ! have g++; then
  write_fail 'g++ not found. Install it (Debian/Ubuntu: sudo apt install g++)'
  exit 2
fi

write_step 'Running native unit tests'
pio_args=(test -e native)
if [ -n "$filter" ]; then pio_args+=(-f "$filter"); fi
invoke_pio "${pio_args[@]}" || { write_fail 'Unit tests failed'; exit 1; }
write_ok 'Unit tests passed'
