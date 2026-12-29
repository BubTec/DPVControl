"""QEMU engine for the DPVControl long-run simulation.

Runs inside the Velxio Docker image (ghcr.io/davidmonterocrespo24/velxio), which ships the
lcgamboa QEMU fork (libqemu-xtensa.so) and its Python worker (esp32_worker.py). The worker is
loaded in this process instead of as a subprocess:

- Its event function `_emit` is replaced, so UART bytes are handled without a JSON pipe.
- The simulated VESC answers on UART1 directly inside the QEMU UART callback, so the reply
  arrives within the reply timeout of the firmware (kReplyTimeoutMs in src/vescProtocol.h).
- Guest time comes from qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL). With -icount it is driven by
  the executed instructions, so scenario timings (lever clicks, holds) use guest time.

The worker's command loop still reads JSON commands (set_pin, stop) from fd 0; this module
replaces fd 0 with a pipe and writes the commands there.
"""

import base64
import collections
import ctypes
import json
import os
import queue
import re
import runpy
import struct
import sys
import tempfile
import threading
import time

LIB_PATH = "/app/lib/libqemu-xtensa.so"
WORKER_PATH = "/app/app/services/esp32_worker.py"
QEMU_CLOCK_VIRTUAL = 1

# GPIOs (src/constants.h, docs/simulation.md)
PIN_LEFT = 26
PIN_RIGHT = 27

# Give the emulated loop time to sample and debounce both edges (observed stall:
# 227 ms, debounce: 20 ms). Keep the press below the 300 ms motor start delay.
CLICK_PRESS_S = 0.27
CLICK_GAP_S = 0.27
PIN_LEAK_FRONT = 32
PIN_LEAK_BACK = 33
PIN_DHT = 14
VESC_UART = 1

# Open circuit voltage per Li-ion cell over the state of charge, the curve of kVoltToSoc in
# src/batteryLogic.h: (volt, soc percent), highest first
CELL_CURVE = [
    (4.18, 100),
    (4.10, 96),
    (3.99, 82),
    (3.85, 68),
    (3.77, 58),
    (3.58, 34),
    (3.42, 20),
    (3.33, 14),
    (3.21, 8),
    (3.00, 2),
    (2.87, 0),
]


def cell_voltage(soc):
    """Open circuit voltage of one cell at `soc` percent."""
    soc = max(0.0, min(100.0, soc))
    for (v_hi, s_hi), (v_lo, s_lo) in zip(CELL_CURVE, CELL_CURVE[1:]):
        if soc >= s_lo:
            return v_lo + (soc - s_lo) / (s_hi - s_lo) * (v_hi - v_lo)
    return CELL_CURVE[-1][0]


COMM_GET_VALUES = 4
COMM_SET_CURRENT = 6
COMM_SET_RPM = 8


def crc16(data):
    """CRC-16/XMODEM, as used by the VESC firmware."""
    crc = 0
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) if crc & 0x8000 else (crc << 1)
            crc &= 0xFFFF
    return crc


class Vesc:
    """Minimal VESC on UART1, same model as sim/chips/vesc.chip.c.

    Runs inside the QEMU thread: keep it short and never block.
    """

    def __init__(self, clock_ns, send):
        self._clock_ns = clock_ns
        self._send = send
        self.voltage = 54.0
        self.load_percent = 100.0
        self.max_current = 30.0
        self.max_rpm = 15800.0
        self.temp_mosfet = 25.0
        self.temp_motor = 22.0
        self.fault = 0
        self.responding = True
        self.noise_bytes = 0  # Garbage sent before every reply (disturbed UART line)
        self.internal_resistance = 0.08  # Ohm, voltage sag under load
        # Battery model (off: `voltage` is set by the scenario or the panel). On, the drawn
        # charge lowers the state of charge and `voltage` follows the cell curve.
        # drain_factor > 1 speeds up the discharge, so a short session shows a whole ride.
        self.battery_model = False
        self.cells = 13
        self.capacity_ah = 10.0
        self.drain_factor = 1.0
        self.soc = 100.0
        self.target_rpm = 0.0
        self.rpm = 0.0
        self.amp_hours = 0.0
        self.watt_hours = 0.0
        self.tachometer = 0.0
        self.packets = {
            "get_values": 0,
            "set_rpm": 0,
            "set_current": 0,
            "other": 0,
            "crc": 0,
        }
        self.max_target_rpm_seen = 0.0
        self._last_ns = None
        self._buf = bytearray()

    def current(self):
        ratio = abs(self.rpm) / self.max_rpm if self.max_rpm > 1 else 0.0
        return self.max_current * ratio**3

    def _update(self):
        now = self._clock_ns()
        last = now if self._last_ns is None else self._last_ns
        dt = (now - last) / 1e9
        self._last_ns = now
        if dt <= 0:
            return
        goal = self.target_rpm * self.load_percent / 100.0
        alpha = min(1.0, dt / 0.05)
        self.rpm += (goal - self.rpm) * alpha
        cur = self.current()
        self.amp_hours += cur * dt / 3600.0
        self.watt_hours += cur * self.voltage * dt / 3600.0
        if self.battery_model and self.capacity_ah > 0:
            used = cur * dt / 3600.0 * self.drain_factor
            self.soc = max(0.0, self.soc - used / self.capacity_ah * 100.0)
            self.voltage = round(self.cells * cell_voltage(self.soc), 2)
        self.tachometer += self.rpm / 60.0 * dt * 6.0

    def feed(self, byte):
        buf = self._buf
        if not buf and byte != 0x02:
            return
        buf.append(byte)
        if len(buf) >= 2 and (buf[1] == 0 or buf[1] > 64):
            buf.clear()
            return
        if len(buf) >= 2 and len(buf) == buf[1] + 5:
            payload = bytes(buf[2:-3])
            crc = (buf[-3] << 8) | buf[-2]
            ok = buf[-1] == 0x03 and crc == crc16(payload)
            buf.clear()
            if ok:
                self._handle(payload)
            else:
                self.packets["crc"] += 1

    def _handle(self, payload):
        cmd = payload[0]
        if cmd == COMM_SET_RPM and len(payload) >= 5:
            self._update()
            self.target_rpm = float(struct.unpack(">i", payload[1:5])[0])
            self.max_target_rpm_seen = max(
                self.max_target_rpm_seen, abs(self.target_rpm)
            )
            self.packets["set_rpm"] += 1
        elif cmd == COMM_SET_CURRENT:
            self._update()
            self.target_rpm = 0.0  # Current 0 releases the motor; it spins down
            self.packets["set_current"] += 1
        elif cmd == COMM_GET_VALUES:
            self.packets["get_values"] += 1
            if self.responding:
                self._send_values()
        else:
            self.packets["other"] += 1

    def _send_values(self):
        self._update()
        cur = self.current()
        duty = self.rpm / self.max_rpm if self.max_rpm > 1 else 0.0
        volts = max(0.0, self.voltage - cur * self.internal_resistance)
        p = bytearray([COMM_GET_VALUES])
        p += struct.pack(">h", int(self.temp_mosfet * 10))
        p += struct.pack(">h", int(self.temp_motor * 10))
        p += struct.pack(">i", int(cur * 1.2 * 100))  # avgMotorCurrent
        p += struct.pack(">i", int(cur * 100))  # avgInputCurrent
        p += struct.pack(">i", 0) + struct.pack(">i", 0)  # avg id, iq
        p += struct.pack(">h", int(duty * 1000))
        p += struct.pack(">i", int(self.rpm))
        p += struct.pack(">h", int(volts * 10))
        p += struct.pack(">i", int(self.amp_hours * 10000))
        p += struct.pack(">i", 0)
        p += struct.pack(">i", int(self.watt_hours * 10000))
        p += struct.pack(">i", 0)
        p += struct.pack(">i", int(self.tachometer))
        p += struct.pack(">i", int(abs(self.tachometer)))
        p += bytes([self.fault & 0xFF])
        p += struct.pack(">i", 0) + bytes([0])
        crc = crc16(p)
        frame = bytes([0x02, len(p)]) + bytes(p) + bytes([crc >> 8, crc & 0xFF, 0x03])
        self._send(b"\xff" * self.noise_bytes + frame)


class Line:
    __slots__ = ("guest_s", "wall_s", "text")

    def __init__(self, guest_s, wall_s, text):
        self.guest_s = guest_s
        self.wall_s = wall_s
        self.text = text


class Engine:
    """Boots the firmware in QEMU and offers lever, leak, VESC and log access."""

    def __init__(
        self,
        firmware_path,
        out_dir,
        icount_shift=5,
        http_port=8080,
        dht_temperature=22.0,
        dht_humidity=45.0,
        serial_append=False,
    ):
        self.out_dir = out_dir
        self.http_port = http_port
        self.lib = ctypes.CDLL(LIB_PATH)
        self.lib.qemu_clock_get_ns.restype = ctypes.c_int64
        self.lib.qemu_clock_get_ns.argtypes = [ctypes.c_int]
        self.wall_start = time.time()
        self.lines = []
        self.lines_lock = threading.Lock()
        self.events = queue.Queue()
        self.reboots = 0
        self.gpio = {}  # Last output level per GPIO (gpio_change events)
        self.ledc = {}  # Last PWM duty in percent per LEDC channel
        self.gpio_traces = {}  # pin -> deque of (guest_s, level), see trace_gpio()
        self._uart0 = bytearray()
        self._serial_log = open(
            os.path.join(out_dir, "serial.log"),
            "a" if serial_append else "w",
            encoding="utf-8",
        )
        self.vesc = Vesc(self.guest_ns, self._vesc_send)
        self._firmware_path = firmware_path
        self._icount_shift = icount_shift
        self._dht = (dht_temperature, dht_humidity)
        self._cmd_w = None
        self._commands = queue.Queue()
        self._qemu_ready = threading.Event()
        self._pins_lock = threading.Lock()
        self._pins = {PIN_LEFT: 1, PIN_RIGHT: 1, PIN_LEAK_FRONT: 1, PIN_LEAK_BACK: 1}
        self._worker_thread = None

    # --- time -----------------------------------------------------------------------------

    def guest_ns(self):
        # The QEMU clocks exist only after qemu_init() ("booted" event of the worker)
        if not self._qemu_ready.is_set():
            return 0
        return int(self.lib.qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL))

    def guest_s(self):
        return self.guest_ns() / 1e9

    def wall_s(self):
        return time.time() - self.wall_start

    def sleep(self, seconds):
        """Wait for `seconds` of guest time."""
        end = self.guest_ns() + int(seconds * 1e9)
        while self.guest_ns() < end:
            if not self.alive():
                raise RuntimeError("QEMU stopped")
            time.sleep(0.003)

    # --- worker ---------------------------------------------------------------------------

    def start(self):
        with open(self._firmware_path, "rb") as f:
            firmware = f.read()
        cfg = {
            "lib_path": LIB_PATH,
            "firmware_b64": base64.b64encode(firmware).decode(),
            "machine": "esp32-picsimlab",
            "sensors": [
                {
                    "sensor_type": "dht22",
                    "pin": PIN_DHT,
                    "temperature": self._dht[0],
                    "humidity": self._dht[1],
                }
            ],
            "wifi_enabled": True,
            "wifi_hostfwd_port": self.http_port,
        }
        read_fd, write_fd = os.pipe()
        os.dup2(read_fd, 0)
        os.close(read_fd)
        self._cmd_w = os.fdopen(write_fd, "w", buffering=1)
        # The config (several MB) is larger than the pipe: a writer thread feeds the worker
        # while it reads, so nothing blocks the caller.
        threading.Thread(
            target=self._write_commands, name="commands", daemon=True
        ).start()
        self._commands.put(json.dumps(cfg))
        # External pull-ups like on the scooter: levers released, leak sensors dry (LOW = wet).
        # The worker's pad model keeps a pulled pad HIGH whenever nothing drives it LOW.
        pulls = [{"pin": p, "pull": "up", "owner": "dpv"} for p in self._pins]
        self._command({"cmd": "bus_map", "pulls": pulls})
        self._refresh_pins()
        threading.Thread(target=self._pin_refresher, name="pins", daemon=True).start()

        sys.path.insert(0, "/app")
        sys.path.insert(0, os.path.dirname(WORKER_PATH))
        sys.stderr = open(
            os.path.join(self.out_dir, "worker.log"), "w", encoding="utf-8"
        )
        worker = runpy.run_path(WORKER_PATH, run_name="dpv_worker")
        main = worker["main"]
        shift = self._icount_shift
        main.__globals__["icount_shift_for_run"] = lambda *a, **k: shift
        main.__globals__["_emit"] = self._on_event
        self._worker_thread = threading.Thread(
            target=main, name="velxio-worker", daemon=True
        )
        self._worker_thread.start()

    def trace_gpio(self, pin, length=2000):
        """Record the level changes of an output pin with guest time."""
        self.gpio_traces[pin] = collections.deque(maxlen=length)

    def gpio_trace(self, pin, since_s):
        """Level changes of a traced pin since guest time `since_s` and the level before them."""
        trace = list(self.gpio_traces.get(pin, ()))
        before = 0
        changes = []
        for t, level in trace:
            if t < since_s:
                before = level
            else:
                changes.append([round(t, 3), level])
        return before, changes

    def flash_image(self):
        """Current content of the emulated 4 MB flash (the worker's temporary image file)."""
        size = os.path.getsize(self._firmware_path)
        tmp = tempfile.gettempdir()
        files = [
            os.path.join(tmp, n)
            for n in os.listdir(tmp)
            if n.endswith(".bin") and os.path.getsize(os.path.join(tmp, n)) == size
        ]
        if not files:
            return None
        with open(max(files, key=os.path.getmtime), "rb") as f:
            return f.read()

    def alive(self):
        return self._worker_thread is not None and self._worker_thread.is_alive()

    def flush(self):
        self._serial_log.flush()

    def _command(self, cmd):
        self._commands.put(json.dumps(cmd))

    def _write_commands(self):
        while True:
            text = self._commands.get()
            try:
                self._cmd_w.write(text + "\n")
            except (OSError, ValueError):
                return

    # --- events (called from QEMU and worker threads) -------------------------------------

    def _on_event(self, ev):
        kind = ev.get("type")
        if kind == "uart_tx":
            uart = ev.get("uart")
            if uart == VESC_UART:
                self.vesc.feed(ev["byte"])
            elif uart == 0:
                self._on_uart0(ev["byte"])
            return
        if kind == "gpio_change":
            pin = ev.get("pin")
            self.gpio[pin] = ev.get("state")
            trace = self.gpio_traces.get(pin)
            if trace is not None:
                trace.append((self.guest_s(), 1 if ev.get("state") else 0))
            return
        if kind == "ledc_duty":
            self.ledc[ev.get("channel")] = ev.get("duty_pct")
            return
        if kind == "system" and ev.get("event") == "booted":
            self._qemu_ready.set()
        if kind == "system" and ev.get("event") == "reboot":
            self.reboots += 1
        if kind in ("system", "error"):
            self.events.put(ev)

    def _on_uart0(self, byte):
        if byte == 0x0A:
            text = self._uart0.decode("utf-8", errors="replace").rstrip("\r")
            self._uart0.clear()
            line = Line(self.guest_s(), self.wall_s(), text)
            with self.lines_lock:
                self.lines.append(line)
            self._serial_log.write(
                "%10.3f %9.1f %s\n" % (line.guest_s, line.wall_s, text)
            )
        elif len(self._uart0) < 2048:
            self._uart0.append(byte)

    def _vesc_send(self, frame):
        # Called inside the QEMU UART callback, which holds the QEMU lock.
        buf = (ctypes.c_uint8 * len(frame))(*frame)
        self.lib.qemu_picsimlab_uart_receive(VESC_UART, buf, len(frame))

    # --- inputs ---------------------------------------------------------------------------

    def set_pin(self, pin, value):
        with self._pins_lock:
            self._pins[pin] = int(value)
            self._command({"cmd": "set_pin", "pin": pin, "value": int(value)})

    def _refresh_pins(self):
        with self._pins_lock:
            for pin, value in self._pins.items():
                self._command({"cmd": "set_pin", "pin": pin, "value": value})

    def _pin_refresher(self):
        # The input register keeps the last written level; re-apply the wanted levels in case
        # a pin reconfiguration of the firmware changed it.
        while True:
            time.sleep(0.5)
            self._refresh_pins()

    def levers(self, left=None, right=None):
        """Press (True) or release (False) the levers; None keeps the lever as it is."""
        if left is not None:
            self.set_pin(PIN_LEFT, 0 if left else 1)
        if right is not None:
            self.set_pin(PIN_RIGHT, 0 if right else 1)

    def set_dht(self, temperature=None, humidity=None):
        """Change the DHT22 reading; the firmware sees it on its next read."""
        t, h = self._dht
        self._dht = (
            t if temperature is None else float(temperature),
            h if humidity is None else float(humidity),
        )
        self._command(
            {
                "cmd": "sensor_update",
                "pin": PIN_DHT,
                "temperature": self._dht[0],
                "humidity": self._dht[1],
            }
        )

    def dht(self):
        return {"temperature": self._dht[0], "humidity": self._dht[1]}

    def leak(self, front=None, back=None):
        if front is not None:
            self.set_pin(PIN_LEAK_FRONT, 0 if front else 1)
        if back is not None:
            self.set_pin(PIN_LEAK_BACK, 0 if back else 1)

    # --- serial log -----------------------------------------------------------------------

    def mark(self):
        with self.lines_lock:
            return len(self.lines)

    def find(self, pattern, since=0):
        regex = re.compile(pattern)
        with self.lines_lock:
            for line in self.lines[since:]:
                if regex.search(line.text):
                    return line
        return None

    def find_last(self, pattern):
        regex = re.compile(pattern)
        with self.lines_lock:
            for line in reversed(self.lines):
                if regex.search(line.text):
                    return line
        return None

    def wait_for(self, pattern, timeout_s, since=None):
        """Wait up to `timeout_s` guest seconds for a log line matching `pattern`."""
        start = self.mark() if since is None else since
        end = self.guest_s() + timeout_s
        while True:
            line = self.find(pattern, start)
            if line is not None:
                return line
            if self.guest_s() >= end:
                return None
            if not self.alive():
                return None
            time.sleep(0.01)
