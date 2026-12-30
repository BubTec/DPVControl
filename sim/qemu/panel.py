"""Interactive live panel for the QEMU simulation (see docs/simulation.md).

Usage (inside the Velxio container, started by scripts/sim-qemu.ps1 -Interactive):
  python3 /sim/panel.py --firmware /fw/firmware.merged.bin --out /out

Boots the firmware with the same engine as the long rides (simulated VESC on UART1, levers,
leak sensors, DHT22) and serves:
  :8190  the panel (levers, click patterns, leak sensors, VESC model, LED bar, lamp, log)
  :8180  the web UI of the simulated scooter (proxy to the QEMU port forward, which QEMU binds
         to 127.0.0.1 inside the container only)

The LED bar is drawn from the "LEDBAR S1=..." debug lines of src/ledBar.cpp, because the
emulator does not output the NeoPixel data. Click patterns use guest time, like the Wokwi chip
sim/chips/mode-button.chip.c, so they work although the emulation is slower than real time.
"""

import argparse
import http.client
import json
import os
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from engine import CLICK_GAP_S, CLICK_PRESS_S, Engine, cell_voltage  # noqa: E402

PANEL_PORT = 8190
PROXY_PORT = 8180
FIRMWARE_PORT = 8080
PIN_LAMP = 25
PIN_BEEP = 18
PIN_POWERBANK = 13
BEEP_WINDOW_S = 15.0  # Guest seconds shown in the beeper chart

# Exit codes for scripts/sim-qemu.sh and .ps1: 10 and 11 start the container again, 0 ends it
EXIT_SHUTDOWN = 0  # Stop panel, web UI proxy and QEMU
EXIT_RESTART = 10  # Power cycle, flash data kept
EXIT_RESET = 11  # Clean start: empty flash, default values
FLASH_FILE = "flash.bin"  # Flash saved by a restart
STATE_FILE = "panel_state.json"  # VESC and DHT values saved by a restart
# (offset, size) of nvs and spiffs (LittleFS) in ota_dual.csv: kept by a restart
DATA_PARTITIONS = [(0x9000, 0x5000), (0x390000, 0x60000)]


# name: (left, right, clicks, hold) like sim/chips/mode-button.chip.c
PATTERNS = {
    "wake": (False, True, 2, False),
    "lamp": (False, True, 3, False),
    "speed_up": (False, True, 2, False),
    "speed_down": (True, False, 2, False),
    "flash": (True, False, 3, False),
    "battery": (True, False, 4, False),
    "reverse": (True, True, 4, False),
    "cruise": (True, True, 1, False),
    "turbo": (True, True, 2, True),
}

VESC_FIELDS = {
    "voltage": float,
    "load_percent": float,
    "temp_mosfet": float,
    "temp_motor": float,
    "fault": int,
    "responding": bool,
    "battery_model": bool,
    "cells": int,
    "capacity_ah": float,
    "drain_factor": float,
    "soc": float,
}


class Panel:
    def __init__(self, eng, boots=1, flash_path=None, state_path=None):
        self.eng = eng
        self.boots = boots
        self.flash_path = flash_path
        self.state_path = state_path
        self.lock = threading.Lock()
        self.pattern = None  # Name of the running click pattern
        self.hold = (
            threading.Event()
        )  # Set while a hold pattern (turbo) button is pressed
        self.levers = {"left": False, "right": False}
        self.leak = {"front": False, "back": False}
        self.status = None
        self.status_time = 0.0
        self.strips = {"1": "", "2": ""}  # Last "LEDBAR S<n>=" frame per strip
        self.beeps = []  # [guest_s, sequence] of the "beepSequence:" lines in the chart window
        eng.trace_gpio(PIN_BEEP)
        self._scanned = 0
        threading.Thread(target=self._poll_status, name="status", daemon=True).start()

    # --- inputs ---------------------------------------------------------------------------

    def set_lever(self, name, pressed):
        self.levers[name] = pressed
        self.eng.levers(**{name: pressed})

    def set_leak(self, name, wet):
        self.leak[name] = wet
        self.eng.leak(**{name: wet})

    def start_pattern(self, name, pressed):
        if name not in PATTERNS:
            return False
        if not pressed:
            self.hold.clear()
            return True
        with self.lock:
            if self.pattern is not None:
                return False
            self.pattern = name
        self.hold.set()
        threading.Thread(target=self._run_pattern, args=(name,), daemon=True).start()
        return True

    def _run_pattern(self, name):
        left, right, clicks, hold = PATTERNS[name]
        try:
            for _ in range(clicks):
                self._both(left, right, True)
                self.eng.sleep(CLICK_PRESS_S)
                self._both(left, right, False)
                self.eng.sleep(CLICK_GAP_S)
            if hold and self.hold.is_set():
                self._both(left, right, True)
                while self.hold.is_set() and self.eng.alive():
                    time.sleep(0.02)
                self._both(left, right, False)
        finally:
            with self.lock:
                self.pattern = None

    def _both(self, left, right, pressed):
        if left:
            self.set_lever("left", pressed)
        if right:
            self.set_lever("right", pressed)

    def power(self, action):
        """restart: power cycle keeping the flash data; reset: clean start; shutdown: stop."""
        if action == "restart":
            image = self.eng.flash_image()
            if image is not None:
                with open(self.flash_path, "wb") as f:
                    f.write(image)
            v = self.eng.vesc
            state = {
                "boots": self.boots,
                "vesc": {k: getattr(v, k) for k in VESC_FIELDS},
                "dht": self.eng.dht(),
            }
            with open(self.state_path, "w") as f:
                json.dump(state, f)
            code = EXIT_RESTART
        elif action == "reset":
            for path in (self.flash_path, self.state_path):
                if os.path.exists(path):
                    os.remove(path)
            code = EXIT_RESET
        elif action == "shutdown":
            code = EXIT_SHUTDOWN
        else:
            return False
        print("Panel: %s" % action, flush=True)
        self.eng.flush()

        def leave():
            time.sleep(0.3)  # Let the HTTP reply go out
            os._exit(code)

        threading.Thread(target=leave, daemon=True).start()
        return True

    def set_vesc(self, values):
        v = self.eng.vesc
        for key, kind in VESC_FIELDS.items():
            if key in values:
                setattr(v, key, kind(values[key]))
        v.soc = max(0.0, min(100.0, v.soc))
        if v.battery_model and "voltage" in values and "soc" not in values:
            v.battery_model = False  # A voltage set by hand ends the battery model
        if v.battery_model:
            v.voltage = round(v.cells * cell_voltage(v.soc), 2)

    # --- state ----------------------------------------------------------------------------

    def _poll_status(self):
        while True:
            # Every request costs the emulated CPU time and log lines: poll every 2 guest seconds
            try:
                self.eng.sleep(2.0)
            except RuntimeError:  # QEMU stopped
                time.sleep(1.0)
                continue
            try:
                conn = http.client.HTTPConnection("127.0.0.1", FIRMWARE_PORT, timeout=5)
                conn.request("GET", "/api/status")
                resp = conn.getresponse()
                if resp.status == 200:
                    self.status = json.loads(resp.read().decode("utf-8", "replace"))
                    self.status_time = time.time()
                conn.close()
            except Exception:  # noqa: BLE001  (firmware busy or rebooting)
                pass

    def state(self, since):
        eng = self.eng
        with eng.lines_lock:
            total = len(eng.lines)
            start = max(since, total - 300)
            lines = [[ln.guest_s, ln.text] for ln in eng.lines[start:]]
            for ln in eng.lines[self._scanned : total]:
                if ln.text.startswith("LEDBAR S") and "=" in ln.text:
                    self.strips[ln.text[8:9]] = ln.text.split("=", 1)[1].strip()
                elif ln.text.startswith("beepSequence:"):
                    self.beeps.append([round(ln.guest_s, 3), ln.text[13:].strip()])
            self._scanned = total
        v = eng.vesc
        guest = eng.guest_s()
        beep_since = guest - BEEP_WINDOW_S
        self.beeps = [b for b in self.beeps if b[0] >= beep_since]
        before, changes = eng.gpio_trace(PIN_BEEP, beep_since)
        wall = eng.wall_s()
        return {
            "alive": eng.alive(),
            "guest_s": round(guest, 2),
            "wall_s": round(wall, 1),
            "reboots": eng.reboots,
            "boot": self.boots,
            "levers": self.levers,
            "leak": self.leak,
            "pattern": self.pattern,
            "ledbar": self.strips,
            "gpio": {
                "lamp": eng.gpio.get(PIN_LAMP),
                "beep": eng.gpio.get(PIN_BEEP),
                "powerbank": eng.gpio.get(PIN_POWERBANK),
            },
            "ledc": eng.ledc,
            "beep_trace": {
                "window_s": BEEP_WINDOW_S,
                "before": before,
                "changes": changes,
                "sequences": self.beeps,
            },
            "dht": eng.dht(),
            "vesc": {
                "target_rpm": round(v.target_rpm),
                "rpm": round(v.rpm),
                "current": round(v.current(), 2),
                "voltage": v.voltage,
                "load_percent": v.load_percent,
                "temp_mosfet": v.temp_mosfet,
                "temp_motor": v.temp_motor,
                "fault": v.fault,
                "responding": v.responding,
                "amp_hours": round(v.amp_hours, 4),
                "packets": v.packets,
                "battery_model": v.battery_model,
                "cells": v.cells,
                "capacity_ah": v.capacity_ah,
                "drain_factor": v.drain_factor,
                "soc": round(v.soc, 2),
            },
            "status": self.status,
            "status_age_s": round(time.time() - self.status_time, 1)
            if self.status_time
            else None,
            "log_total": total,
            "log_start": start,
            "log": lines,
        }


def make_panel_handler(panel, html_path):
    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *args):
            pass

        def _send(self, code, body, kind="application/json"):
            data = body if isinstance(body, bytes) else body.encode()
            self.send_response(code)
            self.send_header("Content-Type", kind)
            self.send_header("Content-Length", str(len(data)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(data)

        def do_GET(self):
            if self.path in ("/", "/index.html"):
                # Read on every request, so panel.html changes need no restart
                with open(html_path, "rb") as f:
                    self._send(200, f.read(), "text/html; charset=utf-8")
            elif self.path.startswith("/state"):
                since = 0
                if "since=" in self.path:
                    try:
                        since = int(self.path.split("since=", 1)[1].split("&")[0])
                    except ValueError:
                        since = 0
                self._send(200, json.dumps(panel.state(since)))
            else:
                self._send(404, '{"error":"not found"}')

        def do_POST(self):
            length = int(self.headers.get("Content-Length") or 0)
            try:
                body = json.loads(self.rfile.read(length) or b"{}")
            except ValueError:
                self._send(400, '{"error":"invalid json"}')
                return
            ok = True
            if "lever" in body and body["lever"] in panel.levers:
                panel.set_lever(body["lever"], bool(body.get("pressed")))
            elif "leak" in body and body["leak"] in panel.leak:
                panel.set_leak(body["leak"], bool(body.get("wet")))
            elif "pattern" in body:
                ok = panel.start_pattern(
                    body["pattern"], bool(body.get("pressed", True))
                )
            elif "power" in body:
                ok = panel.power(body["power"])
            elif "dht" in body and isinstance(body["dht"], dict):
                try:
                    panel.eng.set_dht(
                        body["dht"].get("temperature"), body["dht"].get("humidity")
                    )
                except (TypeError, ValueError):
                    ok = False
            elif "vesc" in body and isinstance(body["vesc"], dict):
                try:
                    panel.set_vesc(body["vesc"])
                except (TypeError, ValueError):
                    ok = False
            else:
                ok = False
            self._send(200 if ok else 409, json.dumps({"ok": ok}))

    return Handler


class ProxyHandler(BaseHTTPRequestHandler):
    """Forwards every request to the firmware webserver (QEMU port forward)."""

    protocol_version = "HTTP/1.0"

    def log_message(self, *args):
        pass

    def _forward(self):
        length = int(self.headers.get("Content-Length") or 0)
        body = self.rfile.read(length) if length else None
        headers = {
            k: v
            for k, v in self.headers.items()
            if k.lower() not in ("host", "connection", "keep-alive", "accept-encoding")
        }
        try:
            conn = http.client.HTTPConnection("127.0.0.1", FIRMWARE_PORT, timeout=120)
            conn.request(self.command, self.path, body=body, headers=headers)
            resp = conn.getresponse()
        except Exception as e:  # noqa: BLE001
            msg = ("Simulated scooter not reachable: %s" % e).encode()
            self.send_response(502)
            self.send_header("Content-Type", "text/plain")
            self.send_header("Content-Length", str(len(msg)))
            self.end_headers()
            self.wfile.write(msg)
            return
        self.send_response(resp.status, resp.reason)
        for k, v in resp.getheaders():
            if k.lower() not in ("connection", "transfer-encoding", "keep-alive"):
                self.send_header(k, v)
        self.send_header("Connection", "close")
        self.end_headers()
        try:
            while True:
                chunk = resp.read(4096)
                if not chunk:
                    break
                self.wfile.write(chunk)
        except Exception:  # noqa: BLE001  (client or firmware closed early)
            pass
        conn.close()

    do_GET = do_POST = do_PUT = do_DELETE = do_PATCH = do_OPTIONS = do_HEAD = _forward


def serve(port, handler):
    server = ThreadingHTTPServer(("0.0.0.0", port), handler)
    server.daemon_threads = True
    threading.Thread(
        target=server.serve_forever, name="http-%d" % port, daemon=True
    ).start()


def splice_flash(firmware, saved):
    """New firmware image with the data partitions (NVS, LittleFS) of the saved flash."""
    image = bytearray(firmware)
    if len(saved) != len(image):
        return bytes(image)
    for start, size in DATA_PARTITIONS:
        image[start : start + size] = saved[start : start + size]
    return bytes(image)


def load_json(path):
    try:
        with open(path) as f:
            return json.load(f)
    except (OSError, ValueError):
        return {}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--firmware", default="/fw/firmware.merged.bin")
    ap.add_argument("--out", default="/out")
    ap.add_argument("--icount", type=int, default=5)
    ap.add_argument("--temperature", type=float, default=22.0)
    ap.add_argument("--humidity", type=float, default=45.0)
    args = ap.parse_args()

    os.makedirs(args.out, exist_ok=True)
    html_path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "panel.html")
    flash_path = os.path.join(args.out, FLASH_FILE)
    state_path = os.path.join(args.out, STATE_FILE)
    saved_state = load_json(state_path)
    boots = int(saved_state.get("boots", 0)) + 1

    with open(args.firmware, "rb") as f:
        firmware = f.read()
    kept = os.path.exists(flash_path)
    if kept:
        with open(flash_path, "rb") as f:
            firmware = splice_flash(firmware, f.read())
    boot_image = os.path.join(args.out, "boot.bin")
    with open(boot_image, "wb") as f:
        f.write(firmware)

    dht = saved_state.get("dht", {})
    eng = Engine(
        boot_image,
        args.out,
        icount_shift=args.icount,
        http_port=FIRMWARE_PORT,
        dht_temperature=float(dht.get("temperature", args.temperature)),
        dht_humidity=float(dht.get("humidity", args.humidity)),
        serial_append=boots > 1,
    )
    panel = Panel(eng, boots, flash_path, state_path)
    try:
        panel.set_vesc(saved_state.get("vesc", {}))
    except (TypeError, ValueError):
        pass
    serve(PANEL_PORT, make_panel_handler(panel, html_path))
    serve(PROXY_PORT, ProxyHandler)
    print(
        "Starting QEMU (icount %d, boot %d, %s)"
        % (args.icount, boots, "data kept" if kept else "clean flash"),
        flush=True,
    )
    eng.start()
    print(
        "Panel: http://localhost:%d  Scooter web UI: http://localhost:%d"
        % (PANEL_PORT, PROXY_PORT),
        flush=True,
    )
    booted = eng.wait_for(r"Booting finished!", 180, 0)
    print(
        "Booted: guest %.1fs, wall %.1fs" % (eng.guest_s(), eng.wall_s())
        if booted
        else "Boot not seen in the log",
        flush=True,
    )
    try:
        while eng.alive():
            time.sleep(1.0)
            eng.flush()
    except KeyboardInterrupt:
        pass
    eng.flush()
    print("QEMU stopped", flush=True)
    os._exit(0)


if __name__ == "__main__":
    main()
