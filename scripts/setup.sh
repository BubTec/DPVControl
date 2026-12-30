#!/usr/bin/env bash
# One-time developer setup on Linux/macOS: PlatformIO, lint tools, git hook.
#   - creates .venv and installs/updates platformio, clang-format and cpplint in it
#   - checks for g++ and cppcheck and prints the install command if they are missing
#     (system packages need root, so they are not installed automatically)
#   - installs wokwi-cli for the simulator (docs/simulation.md)
#   - installs the git pre-commit hook
#
# Usage:
#   ./scripts/setup.sh
#   ./scripts/setup.sh [--skip-toolchain] [--skip-wokwi] [--skip-hook]

. "$(dirname "${BASH_SOURCE[0]}")/_common.sh"

toolchain=1
wokwi=1
hook=1
while [ $# -gt 0 ]; do
  case "$1" in
    --skip-toolchain) toolchain=0 ;;
    --skip-wokwi) wokwi=0 ;;
    --skip-hook) hook=0 ;;
    -h | --help) show_help; exit 0 ;;
    *) bad_option "$1" ;;
  esac
  shift
done

cd "$REPO_ROOT"
if ! have python3; then
  write_fail 'python3 not found (Debian/Ubuntu: sudo apt install python3 python3-venv)'
  exit 1
fi

if [ ! -x .venv/bin/python3 ]; then
  write_step 'Creating virtual environment .venv'
  if ! python3 -m venv .venv; then
    write_fail 'Could not create .venv (Debian/Ubuntu: sudo apt install python3-venv)'
    exit 1
  fi
fi

write_step 'Installing/updating PlatformIO and lint tools'
if ! .venv/bin/python3 -m pip install --upgrade platformio -r scripts/lint-requirements.txt; then
  write_fail 'pip install failed'
  exit 1
fi

missing=()
if [ "$toolchain" = 1 ]; then
  for tool in g++ cppcheck; do
    if have "$tool"; then write_ok "$tool found: $(command -v "$tool")"; else missing+=("$tool"); fi
  done
fi

if [ "$wokwi" = 1 ]; then
  if have wokwi-cli || [ -x "$HOME/.wokwi/bin/wokwi-cli" ]; then
    write_ok 'wokwi-cli found'
  else
    write_step 'Installing wokwi-cli (simulator, see docs/simulation.md)'
    if ! curl -fsSL https://wokwi.com/ci/install.sh | sh; then
      write_fail 'wokwi-cli installation failed (use --skip-wokwi to skip it)'
      exit 1
    fi
  fi
fi

if [ "$hook" = 1 ]; then "$SCRIPT_DIR/install-hook.sh"; fi

if [ ${#missing[@]} -gt 0 ]; then
  write_fail "Missing system packages: ${missing[*]} (Debian/Ubuntu: sudo apt install ${missing[*]})"
  exit 1
fi
write_ok 'Setup complete. Next: ./scripts/check.sh'
