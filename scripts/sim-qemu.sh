#!/usr/bin/env bash
# Long-run simulation of scooter rides in QEMU (local, Docker, no time limit), also in parallel.
#
# Builds the firmware env "qemu-stress" (stress) and/or "qemu" (smoke) and runs every
# combination of --scenario and --seed as its own container in the Velxio Docker image, which
# ships the lcgamboa QEMU fork with emulated GPIO, UART, WiFi and DHT22. sim/qemu/run.py drives
# levers, leak sensors, a simulated VESC on UART1 and the web API, and checks crashes, watchdog
# resets, heap and stack reserves and the reactions of the firmware.
# Each run uses about one CPU core; up to --parallel runs (default: all) run at the same time.
# Minutes are guest time: the emulation runs at about half of real time.
# Results: .pio/qemu/<scenario>-s<seed>/ (console.log, serial.log, health.csv, report.json,
# worker.log). Needs Docker. The firmware built here is for the simulator only.
# Exit codes: 0 = all checks passed, 1 = a check failed, 2 = a simulation could not run.
#
# Usage:
#   ./scripts/sim-qemu.sh                                # stress ride, seed 1, 20 guest minutes
#   ./scripts/sim-qemu.sh --seed 1,2,3,4,5,6             # six stress rides in parallel
#   ./scripts/sim-qemu.sh --scenario smoke --minutes 1   # quick check (~3 min)
#   ./scripts/sim-qemu.sh --seed 1-8 --minutes 60 --parallel 8 --no-build
#   ./scripts/sim-qemu.sh --interactive                  # live panel http://localhost:8190
# Other options: --icount 5
#
# --interactive boots the "qemu" firmware without a scenario and serves the live panel
# (sim/qemu/panel.py) on http://localhost:8190 and the scooter web UI on http://localhost:8180.
# It runs until Ctrl+C or the Shutdown button of the panel; the serial log goes to .pio/qemu/interactive/serial.log.

. "$(dirname "${BASH_SOURCE[0]}")/_common.sh"

# Pinned for reproducible runs; update deliberately (docs/simulation.md), also in sim-qemu.ps1
image='ghcr.io/davidmonterocrespo24/velxio@sha256:b92c9268f75d57464dd36fedbcd1941f83458c15524f5b5529835f480ba4ee35'
sim_dir="$REPO_ROOT/sim/qemu"
qemu_root="$REPO_ROOT/.pio/qemu"

scenarios=(stress)
seeds=(1)
minutes=20
icount=5
parallel=0
interactive=0
build=1

# Expands "1,2,5-8" to the array seeds.
parse_seeds() {
  local items item i
  IFS=', ' read -r -a items <<<"$1"
  seeds=()
  for item in "${items[@]}"; do
    if [[ "$item" =~ ^([0-9]+)-([0-9]+)$ ]]; then
      for ((i = BASH_REMATCH[1]; i <= BASH_REMATCH[2]; i++)); do seeds+=("$i"); done
    elif [[ "$item" =~ ^[0-9]+$ ]]; then
      seeds+=("$item")
    else
      write_fail "Invalid seed: $item"
      exit 64
    fi
  done
  if [ ${#seeds[@]} -eq 0 ]; then
    write_fail "Invalid seed: $1"
    exit 64
  fi
}

while [ $# -gt 0 ]; do
  case "$1" in
    --scenario) need_value "$@"; IFS=', ' read -r -a scenarios <<<"$2"; shift ;;
    --seed) need_value "$@"; parse_seeds "$2"; shift ;;
    --minutes) need_value "$@"; minutes="$2"; shift ;;
    --icount) need_value "$@"; icount="$2"; shift ;;
    --parallel) need_value "$@"; parallel="$2"; shift ;;
    --interactive) interactive=1 ;;
    --no-build) build=0 ;;
    -h | --help) show_help; exit 0 ;;
    *) bad_option "$1" ;;
  esac
  shift
done
for name in "${scenarios[@]}"; do
  case "$name" in
    stress | smoke) ;;
    *) write_fail "Unknown scenario: $name (stress, smoke)"; exit 64 ;;
  esac
done

pio_env_of() {
  if [ "$1" = stress ]; then echo 'qemu-stress'; else echo 'qemu'; fi
}

cd "$REPO_ROOT"
assert_docker
python="$(find_python)"

if [ "$interactive" = 1 ]; then scenarios=(smoke); fi
while IFS= read -r pio_env; do
  if [ "$build" = 1 ]; then
    write_step "Building $pio_env (simulation firmware)"
    invoke_pio run -e "$pio_env" </dev/null || { write_fail "Build of $pio_env failed"; exit 2; }
  fi
  if [ ! -f ".pio/build/$pio_env/firmware.merged.bin" ]; then
    write_fail ".pio/build/$pio_env/firmware.merged.bin is missing. Run without --no-build."
    exit 2
  fi
done < <(for name in "${scenarios[@]}"; do pio_env_of "$name"; done | sort -u)

if [ "$interactive" = 1 ]; then
  out_dir="$qemu_root/interactive"
  container='dpv-qemu-interactive'
  docker rm -f "$container" >/dev/null 2>&1 || true
  rm -rf "$out_dir"
  mkdir -p "$out_dir"
  write_step 'Live panel: http://localhost:8190   scooter web UI: http://localhost:8180   (Ctrl+C stops)'
  # The panel ends with exit code 10 (restart, flash data kept) or 11 (clean reset); both start
  # the container again, so the page stays usable.
  while true; do
    code=0
    docker run --rm --name "$container" -p 8190:8190 -p 8180:8180 \
      -v "$sim_dir:/sim:ro" -v "$REPO_ROOT/.pio/build/qemu:/fw:ro" -v "$out_dir:/out" \
      --entrypoint python3 "$image" -u /sim/panel.py \
      --firmware /fw/firmware.merged.bin --out /out --icount "$icount" || code=$?
    case "$code" in
      10) write_step 'Restart (flash data kept)' ;;
      11) write_step 'Reset (clean flash)' ;;
      *) exit "$code" ;;
    esac
  done
fi

run_scenarios=()
run_seeds=()
for name in "${scenarios[@]}"; do
  for seed in "${seeds[@]}"; do
    run_scenarios+=("$name")
    run_seeds+=("$seed")
  done
done
total=${#run_scenarios[@]}
limit=$total
if [ "$parallel" -gt 0 ]; then limit=$parallel; fi
wall_min="$(LC_ALL=C awk -v m="$minutes" 'BEGIN { w = m * 2 + 2; c = int(w); if (c < w) c++; print c }')"
write_step "$total run(s), $limit in parallel, $minutes guest minutes each (about $wall_min min per run)"

active_names=()
active_pids=()
done_lines=()

# Background containers do not receive Ctrl+C, so stop them explicitly.
# shellcheck disable=SC2329  # called by the trap
stop_active() {
  trap - INT TERM
  local name
  for name in ${active_names[@]+"${active_names[@]}"}; do
    docker rm -f "dpv-qemu-$name" >/dev/null 2>&1 || true
  done
  exit 130
}
trap stop_active INT TERM

next=0
while [ "$next" -lt "$total" ] || [ ${#active_names[@]} -gt 0 ]; do
  while [ "$next" -lt "$total" ] && [ ${#active_names[@]} -lt "$limit" ]; do
    scenario="${run_scenarios[next]}"
    seed="${run_seeds[next]}"
    next=$((next + 1))
    name="$scenario-s$seed"
    out_dir="$qemu_root/$name"
    docker rm -f "dpv-qemu-$name" >/dev/null 2>&1 || true
    rm -rf "$out_dir"
    mkdir -p "$out_dir"
    docker run --rm --name "dpv-qemu-$name" \
      -v "$sim_dir:/sim:ro" -v "$REPO_ROOT/.pio/build/$(pio_env_of "$scenario"):/fw:ro" \
      -v "$out_dir:/out" --entrypoint python3 "$image" -u /sim/run.py \
      --firmware /fw/firmware.merged.bin --out /out --scenario "$scenario" \
      --minutes "$minutes" --seed "$seed" --icount "$icount" \
      >"$out_dir/console.log" 2>"$out_dir/console.err.log" &
    active_names+=("$name")
    active_pids+=("$!")
    echo "  started $name"
  done
  sleep 5
  still_names=()
  still_pids=()
  for i in "${!active_names[@]}"; do
    name="${active_names[i]}"
    pid="${active_pids[i]}"
    if kill -0 "$pid" 2>/dev/null; then
      still_names+=("$name")
      still_pids+=("$pid")
      continue
    fi
    code=0
    wait "$pid" || code=$?
    case "$code" in
      0) result='PASS' ;;
      1) result='FAIL' ;;
      *) result="ERROR ($code)" ;;
    esac
    echo "  finished $name: $result"
    done_lines+=("$name $code")
  done
  active_names=(${still_names[@]+"${still_names[@]}"})
  active_pids=(${still_pids[@]+"${still_pids[@]}"})
done
trap - INT TERM

# Prints the summary of one report.json.
report_summary() {
  "$python" - "$1" "$2" <<'PY'
import json
import sys

name, report_file = sys.argv[1:3]
line = f"{name:<16}"
try:
    with open(report_file, encoding="utf-8") as f:
        s = json.load(f)["summary"]
except (OSError, ValueError, KeyError):
    print(line + " no report.json (see console.log / worker.log)")
    sys.exit()
heap = (s.get("status_last") or {}).get("minFreeHeap", "?")
line += (
    f" {s.get('checks')!s:>4} checks, {s.get('failed')!s:>3} failed,"
    f" guest {s.get('guest_s')!s:>6}s, minFreeHeap {heap}"
)
for f in (s.get("failures") or [])[:3]:
    line += f"\n      - {f.get('name')} at {f.get('guest_s')}s: {f.get('detail')}"
print(line)
PY
}

write_step 'Summary'
worst=0
while read -r name code; do
  line="$(report_summary "$name" "$qemu_root/$name/report.json")"
  if [ "$code" -eq 0 ]; then
    write_ok "$line"
  else
    write_fail "$line"
    if [ "$code" -gt 1 ]; then worst=2; elif [ "$worst" -lt 1 ]; then worst=1; fi
  fi
done < <(printf '%s\n' "${done_lines[@]}" | sort)
echo 'Results: .pio/qemu/<scenario>-s<seed>/'
exit "$worst"
