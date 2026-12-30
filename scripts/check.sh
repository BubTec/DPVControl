#!/usr/bin/env bash
# Full verification: unit tests + firmware build + static analysis.
# Run this before every commit that touches src/, test/, upload/ or the build setup.
#
# Usage:
#   ./scripts/check.sh
#   ./scripts/check.sh --no-lint

. "$(dirname "${BASH_SOURCE[0]}")/_common.sh"

lint=1
while [ $# -gt 0 ]; do
  case "$1" in
    --no-lint) lint=0 ;;
    -h | --help) show_help; exit 0 ;;
    *) bad_option "$1" ;;
  esac
  shift
done

test_code=0
build_code=0
lint_code=0
"$SCRIPT_DIR/test.sh" || test_code=$?
"$SCRIPT_DIR/build.sh" || build_code=$?
if [ "$lint" = 1 ]; then "$SCRIPT_DIR/lint.sh" || lint_code=$?; fi

failed=0
report() {
  if [ "$2" -eq 0 ]; then
    write_ok "$1"
  elif [ "$2" -eq 2 ] && [ "$1" = 'Unit tests' ]; then
    write_fail "$1 (toolchain missing)"
    failed=1
  else
    write_fail "$1 (exit code $2)"
    failed=1
  fi
}

echo
write_step 'Summary'
report 'Unit tests' "$test_code"
report 'Firmware build' "$build_code"
if [ "$lint" = 1 ]; then report 'Lint' "$lint_code"; fi
exit "$failed"
