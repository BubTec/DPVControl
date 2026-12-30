#!/usr/bin/env bash
# Interactive simulation in a self-hosted Velxio web UI (local, Docker, no time limit).
#
# Starts the Velxio container "velxio-ui" (http://localhost:3080), applies the local patches
# of sim/velxio/patch_velxio.py, builds the firmware env "qemu" and creates the Velxio project
# .pio/velxio/dpvcontrol.vlx from diagram.json (sim/velxio/make_project.py: all Wokwi parts
# incl. the custom chips, Velxio layout from sim/velxio/layout.json, auto-routed wires).
# Project and firmware are also served by the container under /dpv/ for automation.
# Load in the web UI: File > Open project (.vlx), then File > Upload firmware (.bin), then Run.
# The firmware built here is for the simulator only.
#
# Usage:
#   ./scripts/sim-velxio.sh              # build, create the project, start or update the container
#   ./scripts/sim-velxio.sh --no-build   # reuse the last qemu build
#   ./scripts/sim-velxio.sh --stop       # stop the container (toolchains stay in Docker volumes)

. "$(dirname "${BASH_SOURCE[0]}")/_common.sh"

# Pinned for reproducible runs; same image as scripts/sim-qemu.sh
image='ghcr.io/davidmonterocrespo24/velxio@sha256:b92c9268f75d57464dd36fedbcd1941f83458c15524f5b5529835f480ba4ee35'
container='velxio-ui'
url='http://localhost:3080'
out_dir='.pio/velxio'

build=1
stop=0
while [ $# -gt 0 ]; do
  case "$1" in
    --no-build) build=0 ;;
    --stop) stop=1 ;;
    -h | --help) show_help; exit 0 ;;
    *) bad_option "$1" ;;
  esac
  shift
done

die() {
  write_fail "$1"
  exit 2
}

cd "$REPO_ROOT"
assert_docker
if [ "$stop" = 1 ]; then
  docker stop "$container" >/dev/null 2>&1 || true
  write_ok "$container stopped"
  exit 0
fi

python="$(find_python)"
if [ "$build" = 1 ]; then
  write_step 'Building qemu (simulation firmware)'
  invoke_pio run -e qemu || die 'Build of qemu failed'
fi
firmware='.pio/build/qemu/firmware.merged.bin'
[ -f "$firmware" ] || die "$firmware is missing. Run without --no-build."

if ! running="$(docker inspect -f '{{.State.Running}}' "$container" 2>/dev/null)"; then
  write_step "Starting $container (first start installs toolchains, a few minutes)"
  docker run -d --name "$container" -p 3080:80 \
    -v velxio-data:/app/data -v velxio-arduino-libs:/root/.arduino15 \
    -v velxio-arduino-user-libs:/root/Arduino -v velxio-ccache:/var/cache/ccache \
    -v velxio-build:/var/lib/velxio-build "$image" >/dev/null || die "Could not start $container"
elif [ "$running" != true ]; then
  write_step "Starting $container"
  docker start "$container" >/dev/null || die "Could not start $container"
fi

write_step 'Waiting for the web UI'
ready=0
for ((i = 0; i < 60; i++)); do
  if curl -fsS --max-time 5 -o /dev/null "$url" 2>/dev/null; then
    ready=1
    break
  fi
  sleep 5
done
[ "$ready" = 1 ] || die "$url does not answer (docker logs $container)"

write_step 'Applying local patches and serving the project under /dpv/'
docker cp sim/velxio/patch_velxio.py "$container:/tmp/patch_velxio.py" >/dev/null 2>&1 ||
  die 'Could not copy patch_velxio.py'
docker exec "$container" python3 /tmp/patch_velxio.py 2>&1 | sed 's/^/  /' ||
  die 'patch_velxio.py failed'

write_step 'Creating the Velxio project (chips compiled with the Velxio toolchain)'
chip_dir="$out_dir/chips"
vlx="$out_dir/dpvcontrol.vlx"
mkdir -p "$out_dir"
rm -rf "$chip_dir"
"$python" sim/velxio/make_project.py diagram.json "$vlx" --chip-sources "$chip_dir" >/dev/null ||
  die 'make_project.py failed'
docker exec "$container" rm -rf /tmp/dpv-chips
docker cp "$chip_dir" "$container:/tmp/dpv-chips" >/dev/null 2>&1 || die 'Could not copy the chips'
docker cp sim/velxio/compile_chips.sh "$container:/tmp/compile_chips.sh" >/dev/null 2>&1 ||
  die 'Could not copy compile_chips.sh'
docker exec "$container" sh /tmp/compile_chips.sh /tmp/dpv-chips 2>&1 | sed 's/^/  /' ||
  die 'Chip compile failed'
rm -rf "$chip_dir"
docker cp "$container:/tmp/dpv-chips" "$chip_dir" >/dev/null 2>&1 ||
  die 'Could not copy the compiled chips'
"$python" sim/velxio/make_project.py diagram.json "$vlx" --chip-wasm "$chip_dir" ||
  die 'make_project.py failed'
cp -f "$firmware" "$out_dir/firmware.bin"

web_dir='/usr/share/nginx/html/dpv'
docker exec "$container" mkdir -p "$web_dir"
docker cp "$vlx" "$container:$web_dir/project.vlx" >/dev/null 2>&1 || die 'Could not copy the project'
docker cp "$out_dir/firmware.bin" "$container:$web_dir/firmware.bin" >/dev/null 2>&1 ||
  die 'Could not copy the firmware'
# docker cp keeps the host file mode; with a strict umask nginx could not read the files.
docker exec "$container" chmod -R a+rX "$web_dir"

write_ok "Velxio: $url/editor"
echo "  File > Open project:    $vlx"
echo "  File > Upload firmware: $out_dir/firmware.bin, then Run"
echo '  Reload the page once so the patched styles apply.'
