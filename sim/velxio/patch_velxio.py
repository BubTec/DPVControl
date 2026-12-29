"""Local patches for the self-hosted Velxio container (run inside the container, idempotent).

1. ESP32 runs always use -icount 5: with guest time on host time the watchdog resets the
   DPVControl firmware during boot (same setting as the QEMU long rides in sim/qemu/).
2. The wire layer is drawn below the parts, so a wire never hides a part.
"""

import glob

WORKER = "/app/app/services/esp32_worker.py"
MARKER = '    """The `-icount` shift for this run, or None to leave guest time on host time."""\n'
ICOUNT = "    if machine == 'esp32-picsimlab':\n        return 5  # DPVControl: consistent guest time\n"
CSS_TAG = "/* DPVControl: wires below parts */"
CSS = (
    "\n" + CSS_TAG + "\n.wire-layer{z-index:0 !important}"
    ".dynamic-component-wrapper,velxio-esp32{z-index:1}\n"
)

src = open(WORKER).read()
if "DPVControl: consistent guest time" in src:
    print("icount: already patched")
elif MARKER in src:
    open(WORKER, "w").write(src.replace(MARKER, MARKER + ICOUNT, 1))
    print("icount: patched")
else:
    raise SystemExit(
        "icount: marker not found, Velxio changed (see docs/simulation.md)"
    )

for css in glob.glob("/usr/share/nginx/html/assets/index-*.css"):
    text = open(css).read()
    if CSS_TAG in text:
        print("css: already patched", css)
    else:
        open(css, "a").write(CSS)
        print("css: patched", css)
