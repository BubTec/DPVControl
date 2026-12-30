#!/usr/bin/env bash
# Build the Wokwi simulation firmware (env "wokwi") and run it headless with wokwi-cli.
#
# Runs in the Wokwi cloud and needs the environment variable WOKWI_CLI_TOKEN.
# The free plan allows 50 simulation minutes per 30 days: run only the scenarios you need.
# Scenarios live in sim/scenarios/<name>.yaml. An optional sim/scenarios/<name>.config.json
# overrides part attributes and adds texts that fail the run (docs/simulation.md).
# Serial logs are written to .pio/wokwi/<name>.log. With --vcd the logic analyzer recording
# is saved to .pio/wokwi/<name>.vcd; evaluate it with
# python3 scripts/analyze_vcd.py .pio/wokwi/<name>.vcd.
# A cloud session ends after 5 minutes wall clock; the firmware simulates at roughly
# 1/5 of real time, so keep scenarios short (default timeout 40 s simulated time).
# The firmware built here is for the simulator only. Never flash it to real hardware.
#
# Usage:
#   ./scripts/sim.sh                                # build + boot scenario
#   ./scripts/sim.sh --scenario controls,jam        # build + selected scenarios
#   ./scripts/sim.sh --all --no-build               # all scenarios, no rebuild
#   ./scripts/sim.sh --scenario jam --show-serial   # also print the serial output
#   ./scripts/sim.sh --scenario pwm --vcd           # record lamp PWM and VESC commands
#   ./scripts/sim.sh --build-only                   # build for the VS Code view
# Other options: --clean, --timeout-ms 40000

. "$(dirname "${BASH_SOURCE[0]}")/_common.sh"

scenarios=(boot)
all=0
build_only=0
build=1
clean=0
show_serial=0
vcd=0
timeout_ms=40000
while [ $# -gt 0 ]; do
  case "$1" in
    --scenario) need_value "$@"; IFS=', ' read -r -a scenarios <<<"$2"; shift ;;
    --all) all=1 ;;
    --build-only) build_only=1 ;;
    --no-build) build=0 ;;
    --clean) clean=1 ;;
    --show-serial) show_serial=1 ;;
    --vcd) vcd=1 ;;
    --timeout-ms) need_value "$@"; timeout_ms="$2"; shift ;;
    -h | --help) show_help; exit 0 ;;
    *) bad_option "$1" ;;
  esac
  shift
done

PIO_ENV='wokwi'
merged_bin=".pio/build/$PIO_ENV/firmware.merged.bin"
default_fail_texts=('Guru Meditation Error' 'Backtrace:' 'abort() was called')

if have wokwi-cli; then
  cli='wokwi-cli'
elif [ -x "$HOME/.wokwi/bin/wokwi-cli" ]; then
  cli="$HOME/.wokwi/bin/wokwi-cli"
else
  write_fail 'wokwi-cli not found. Install: curl -L https://wokwi.com/ci/install.sh | sh'
  exit 1
fi

# Runs wokwi-cli and returns its exit code. With filter=1 only scenario steps and errors are
# shown; the serial output is in the log file.
invoke_wokwi() {
  local filter="$1" status
  shift
  if [ "$filter" = 0 ]; then
    "$cli" "$@" 2>&1
    return
  fi
  set +e
  "$cli" "$@" 2>&1 | grep --line-buffered -Ei '^\[|error|timeout|fail'
  status=${PIPESTATUS[0]}
  set -e
  return "$status"
}

# Reads a scenario config: writes a diagram copy with the attribute overrides to $2 (only if
# there are any) and prints the additional fail texts, one per line.
apply_scenario_config() {
  "$python" - "$1" "$2" <<'PY'
import json
import sys

config_file, diagram_file = sys.argv[1:3]
with open(config_file, encoding="utf-8-sig") as f:
    config = json.load(f)
if config.get("attrs"):
    with open("diagram.json", encoding="utf-8-sig") as f:
        diagram = json.load(f)
    parts = {part["id"]: part for part in diagram["parts"]}
    for part_id, attrs in config["attrs"].items():
        if part_id not in parts:
            sys.exit(f"attrs override: part '{part_id}' not found in diagram.json")
        target = parts[part_id].setdefault("attrs", {})
        target.update({name: str(value) for name, value in attrs.items()})
    with open(diagram_file, "w", encoding="utf-8") as f:
        json.dump(diagram, f, indent=2, ensure_ascii=False)
fail_texts = config.get("failText") or []
for text in [fail_texts] if isinstance(fail_texts, str) else fail_texts:
    print(text)
PY
}

cd "$REPO_ROOT"
python="$(find_python)"

# Rebuild custom chips whose source changed.
for source in sim/chips/*.chip.c; do
  wasm="${source%.c}.wasm"
  if [ -f "$wasm" ] && [ ! "$source" -nt "$wasm" ]; then continue; fi
  name="$(basename "$source")"
  write_step "Compiling chip $name"
  if ! (cd sim/chips && invoke_wokwi 1 chip compile "$name" -o "$(basename "$wasm")"); then
    write_fail "Chip compile failed: $name"
    exit 1
  fi
done

if [ "$build" = 1 ]; then
  if [ "$clean" = 1 ]; then
    write_step "Cleaning $PIO_ENV"
    invoke_pio run -e "$PIO_ENV" -t clean || { write_fail 'Clean failed'; exit 1; }
  fi
  write_step "Building $PIO_ENV (simulation firmware)"
  invoke_pio run -e "$PIO_ENV" || { write_fail 'Simulation build failed'; exit 1; }
fi
if [ ! -f "$merged_bin" ]; then
  write_fail "$merged_bin is missing. Run without --no-build."
  exit 1
fi
if [ "$build_only" = 1 ]; then
  write_ok 'Simulation firmware built. VS Code: F1 > Wokwi: Start Simulator, web UI on http://localhost:8180'
  exit 0
fi

if [ -z "${WOKWI_CLI_TOKEN:-}" ]; then
  write_fail 'WOKWI_CLI_TOKEN is not set (https://wokwi.com/dashboard/ci).'
  exit 1
fi

if [ "$all" = 1 ]; then
  scenarios=()
  for file in sim/scenarios/*.yaml; do scenarios+=("$(basename "$file" .yaml)"); done
fi
mkdir -p .pio/wokwi

failed=()
for name in "${scenarios[@]}"; do
  if [ ! -f "sim/scenarios/$name.yaml" ]; then
    write_fail "Scenario not found: sim/scenarios/$name.yaml"
    failed+=("$name")
    continue
  fi

  arguments=(. --scenario "sim/scenarios/$name.yaml" --timeout "$timeout_ms"
    --serial-log-file ".pio/wokwi/$name.log" --quiet)
  if [ "$vcd" = 1 ]; then arguments+=(--vcd-file ".pio/wokwi/$name.vcd"); fi
  fail_texts=("${default_fail_texts[@]}")
  config="sim/scenarios/$name.config.json"
  if [ -f "$config" ]; then
    diagram=".pio/wokwi/diagram.$name.json"
    rm -f "$diagram"
    if ! extra="$(apply_scenario_config "$config" "$diagram")"; then
      write_fail "Invalid scenario config: $config"
      exit 1
    fi
    if [ -f "$diagram" ]; then arguments+=(--diagram-file "$diagram"); fi
    while IFS= read -r text; do
      if [ -n "$text" ]; then fail_texts+=("$text"); fi
    done <<<"$extra"
  fi
  for text in "${fail_texts[@]}"; do arguments+=(--fail-text "$text"); done

  write_step "Scenario $name"
  code=0
  invoke_wokwi "$((1 - show_serial))" "${arguments[@]}" || code=$?
  if [ "$code" -eq 0 ]; then
    write_ok "Scenario $name"
  else
    reason="exit code $code"
    if [ "$code" -eq 42 ]; then reason='timeout, expected output not seen'; fi
    write_fail "Scenario $name ($reason), log: .pio/wokwi/$name.log"
    failed+=("$name")
  fi
done

if [ ${#failed[@]} -gt 0 ]; then
  write_fail "Failed scenarios: ${failed[*]}"
  exit 1
fi
write_ok "All scenarios passed: ${scenarios[*]}"
