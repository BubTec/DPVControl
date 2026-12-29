#!/bin/sh
# Compiles the converted chip sources in $1 (inside the Velxio container) to WASM with the
# flags of /app/app/services/chip_compile.py, so the project can carry ready-made modules.
set -e
CLANG=/opt/wasi-sdk/bin/clang
[ -x "$CLANG" ] || CLANG=$(command -v clang)
for f in "$1"/*.chip.c; do
  "$CLANG" --target=wasm32-unknown-wasip1 -O2 -nostartfiles -Wl,--import-memory \
    -Wl,--export-table -Wl,--no-entry -Wl,--export=chip_setup -Wl,--export=__stack_pointer \
    -Wl,--allow-undefined -I /app/sdk "$f" -o "${f%.c}.wasm"
  echo "compiled $(basename "$f")"
done
