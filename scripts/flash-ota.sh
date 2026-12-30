#!/usr/bin/env bash
# Build and flash the firmware over WiFi (OTA) using the device's POST /update endpoint.
# Connect to the scooter WiFi (access point, default http://4.3.2.1) or use the
# STA IP of the scooter in your own network via --target.
# The device reboots after flashing; the script waits until /api/version answers again.
#
# Usage:
#   ./scripts/flash-ota.sh
#   ./scripts/flash-ota.sh --target 192.168.1.50
#   ./scripts/flash-ota.sh --no-build [--reboot-timeout-sec 90]

. "$(dirname "${BASH_SOURCE[0]}")/_common.sh"

target='4.3.2.1'
build=1
reboot_timeout=90
while [ $# -gt 0 ]; do
  case "$1" in
    --target) need_value "$@"; target="$2"; shift ;;
    --no-build) build=0 ;;
    --reboot-timeout-sec) need_value "$@"; reboot_timeout="$2"; shift ;;
    -h | --help) show_help; exit 0 ;;
    *) bad_option "$1" ;;
  esac
  shift
done

base_url="http://$target"
python="$(find_python)"

# Prints the version of the device, or nothing if it does not answer.
device_version() {
  curl -fsS --max-time 3 "$base_url/api/version" 2>/dev/null |
    "$python" -c 'import json, sys; print(json.load(sys.stdin).get("version") or "")' 2>/dev/null ||
    true
}

cd "$REPO_ROOT"
if [ "$build" = 1 ]; then "$SCRIPT_DIR/build.sh" || exit 1; fi

if [ ! -f "$FIRMWARE_BIN" ]; then
  write_fail 'No firmware.bin found. Run scripts/build.sh first.'
  exit 1
fi

write_step "Checking device at $base_url"
old_version="$(device_version)"
if [ -z "$old_version" ]; then
  write_fail "Device not reachable at $base_url (connected to the scooter WiFi? correct --target?)"
  exit 1
fi
echo "Device version: $old_version, new build: $(firmware_version)"

write_step 'Uploading firmware (do not power off the scooter)'
# "Expect:" disables curl's 100-continue handshake, which the minimal device webserver does not implement.
curl_exit=0
output="$(curl -sS -H 'Expect:' --max-time 300 \
  -F "firmware=@\"$FIRMWARE_BIN\";filename=firmware.bin" \
  -w '\nHTTP %{http_code}' "$base_url/update" 2>&1)" || curl_exit=$?
printf '%s\n' "$output"

if [ "$curl_exit" -ne 0 ] || [[ "$output" != *'Update OK'* ]]; then
  write_fail "OTA upload failed (curl exit code $curl_exit)"
  exit 1
fi

write_step "Waiting for reboot (max $reboot_timeout s)"
sleep 5
deadline=$((SECONDS + reboot_timeout))
new_version=''
while [ "$SECONDS" -lt "$deadline" ]; do
  new_version="$(device_version)"
  if [ -n "$new_version" ]; then break; fi
  sleep 2
done

if [ -z "$new_version" ]; then
  write_fail 'Device did not come back in time. Reconnect to its WiFi and check /api/version manually.'
  exit 1
fi
write_ok "Device is back online, version $new_version"
