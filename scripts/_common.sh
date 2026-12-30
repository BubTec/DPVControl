# Shared helpers for the shell scripts in this folder (Linux/macOS counterpart of _common.ps1).
# Source it: . "$(dirname "${BASH_SOURCE[0]}")/_common.sh"
# shellcheck shell=bash disable=SC2034

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(dirname "$SCRIPT_DIR")"
PIO_ENV='esp32dev'
BUILD_DIR="$REPO_ROOT/.pio/build/$PIO_ENV"
FIRMWARE_BIN="$BUILD_DIR/firmware.bin"

export PYTHONIOENCODING='utf-8'
export PYTHONUTF8='1'

if [ -t 1 ]; then
  C_CYAN=$'\033[36m' C_GREEN=$'\033[32m' C_RED=$'\033[31m' C_YELLOW=$'\033[33m'
  C_GRAY=$'\033[90m' C_RESET=$'\033[0m'
else
  C_CYAN='' C_GREEN='' C_RED='' C_YELLOW='' C_GRAY='' C_RESET=''
fi

write_step() { printf '%s==> %s%s\n' "$C_CYAN" "$*" "$C_RESET"; }
write_ok() { printf '%sOK: %s%s\n' "$C_GREEN" "$*" "$C_RESET"; }
write_fail() { printf '%sFAIL: %s%s\n' "$C_RED" "$*" "$C_RESET"; }
write_warn() { printf '%s%s%s\n' "$C_YELLOW" "$*" "$C_RESET"; }

have() { command -v "$1" >/dev/null 2>&1; }

# Prints the comment block at the top of the calling script.
show_help() {
  awk 'NR == 1 { next } /^#/ { sub(/^# ?/, ""); print; next } { exit }' "$0"
}

# Exit code 64 (usage error) stays distinct from the result codes 1 and 2 of the scripts.
bad_option() {
  write_fail "Unknown option: $1 (see --help)"
  exit 64
}

# Usage: need_value "$@" - fails if the option in $1 has no value in $2.
need_value() {
  if [ $# -lt 2 ] || [ -z "$2" ]; then
    write_fail "Option $1 needs a value (see --help)"
    exit 64
  fi
}

# Prints a Python that has PlatformIO: the project venv first, then the system, then the
# environment of the PlatformIO installer.
find_pio_python() {
  local candidate
  for candidate in "$REPO_ROOT/.venv/bin/python3" python3 python \
    "$HOME/.platformio/penv/bin/python"; do
    if have "$candidate" && "$candidate" -c 'import platformio' >/dev/null 2>&1; then
      printf '%s\n' "$candidate"
      return 0
    fi
  done
  return 1
}

# Prints any Python 3 for helper scripts that only need the standard library.
find_python() {
  local candidate
  for candidate in "$REPO_ROOT/.venv/bin/python3" python3 python; do
    if have "$candidate"; then
      printf '%s\n' "$candidate"
      return 0
    fi
  done
  write_fail 'Python 3 not found' >&2
  return 1
}

# Runs PlatformIO with the given arguments and returns its exit code.
PIO_PYTHON=''
invoke_pio() {
  if [ -z "$PIO_PYTHON" ] && ! PIO_PYTHON="$(find_pio_python)"; then
    write_fail 'PlatformIO not found. Run scripts/setup.sh first.'
    return 1
  fi
  printf '%spio %s%s\n' "$C_GRAY" "$*" "$C_RESET"
  "$PIO_PYTHON" -m platformio "$@"
}

# The pinned pip versions (lint-requirements.txt) in the venv take precedence over system tools.
initialize_lint_tools() {
  if [ -d "$REPO_ROOT/.venv/bin" ]; then PATH="$REPO_ROOT/.venv/bin:$PATH"; fi
}

firmware_version() {
  if [ -f "$REPO_ROOT/upload/version.txt" ]; then
    tr -d '[:space:]' <"$REPO_ROOT/upload/version.txt"
  else
    printf 'unknown'
  fi
}

assert_docker() {
  if ! docker info >/dev/null 2>&1; then
    write_fail 'Docker is not running or not accessible (Linux: is your user in the docker group?)'
    exit 2
  fi
}
