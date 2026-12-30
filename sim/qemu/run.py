"""Long-run simulation of a DPVControl ride in QEMU (see docs/simulation.md).

Usage (inside the Velxio container, started by scripts/sim-qemu.ps1):
  python3 /sim/run.py --firmware /fw/firmware.merged.bin --out /out --scenario stress \
      --minutes 20 --seed 1

Times given to the scenario (--minutes, waits, lever holds) are guest time. The emulation runs
at roughly half of real time, so a 20 minute ride takes about 40 minutes.
Exit code 0: all checks passed; 1: a check failed; 2: the simulation could not run.
"""

import argparse
import csv
import json
import os
import random
import re
import sys
import threading
import time
import traceback
import urllib.error
import urllib.request

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from engine import CLICK_GAP_S, CLICK_PRESS_S, Engine  # noqa: E402

# Serial output that always fails the run
FATAL_PATTERNS = [
    r"Guru Meditation Error",
    r"Backtrace:",
    r"abort\(\) was called",
    r"task_wdt:",
    r"Rebooting\.\.\.",
    r"rst:0x",
    r"Stack canary",
    r"A stack overflow in task",
    r"CORRUPT HEAP",
    r"assert failed",
    r"WARNING: task stack almost full",
    r"Heap critical in standby",
]
# Serial output that is reported but does not fail the run
WARNING_PATTERNS = [
    r"WARNING: heap fragmented",
    r"WARNING: VESC command gap",
    r"ERROR",
    r"Loop took",
    r"failed",
    r"Failed",
]
HEALTH_RE = re.compile(
    r"Health: heap (\d+) min (\d+) block (\d+), stack loop (\d+) vesc (\d+) web (\d+) "
    r"log (\d+), max cmd gap (\d+) ms"
)


class Report:
    def __init__(self):
        self.checks = []
        self.lock = threading.Lock()

    def check(self, name, ok, guest_s, detail=""):
        with self.lock:
            self.checks.append(
                {
                    "name": name,
                    "ok": bool(ok),
                    "guest_s": round(guest_s, 1),
                    "detail": detail,
                }
            )
        if not ok:
            print("  FAIL %-28s t=%7.1fs %s" % (name, guest_s, detail), flush=True)
        return ok

    def failed(self):
        return [c for c in self.checks if not c["ok"]]


class Http:
    """Small HTTP client for the firmware API; wall clock timeouts."""

    def __init__(self, port):
        self.base = "http://127.0.0.1:%d" % port
        self.lock = threading.Lock()
        self.requests = 0
        self.failures = 0
        self.max_latency_s = 0.0

    def call(self, method, path, body=None, timeout=20.0):
        data = json.dumps(body).encode() if body is not None else None
        req = urllib.request.Request(self.base + path, data=data, method=method)
        if data is not None:
            req.add_header("Content-Type", "application/json")
        start = time.time()
        try:
            with urllib.request.urlopen(req, timeout=timeout) as resp:
                payload = resp.read()
                status = resp.status
        except urllib.error.HTTPError as e:
            payload = e.read()
            status = e.code
        except Exception as e:  # noqa: BLE001  (timeouts, resets)
            with self.lock:
                self.requests += 1
                self.failures += 1
            return None, str(e)
        latency = time.time() - start
        with self.lock:
            self.requests += 1
            self.max_latency_s = max(self.max_latency_s, latency)
        return status, payload

    def json(self, method, path, body=None, timeout=20.0):
        status, payload = self.call(method, path, body, timeout)
        if status is None:
            return None, payload
        try:
            return status, json.loads(payload.decode("utf-8", errors="replace"))
        except ValueError:
            return status, None


class Monitor(threading.Thread):
    """Samples /api/status every `interval_s` guest seconds and writes health.csv."""

    FIELDS = [
        "guest_s",
        "wall_s",
        "uptime_ms",
        "freeHeap",
        "minFreeHeap",
        "unexpectedResets",
        "storageUsedBytes",
        "storageTotalBytes",
        "batteryVoltage",
        "batteryLevel",
        "vescLink",
        "erpm",
        "motor",
        "lampLevel",
        "loggingActive",
        "latency_s",
    ]

    def __init__(self, eng, http, out_dir, interval_s=10.0):
        super().__init__(name="monitor", daemon=True)
        self.eng = eng
        self.http = http
        self.interval_s = interval_s
        self.samples = []
        self.consecutive_failures = 0
        self.max_consecutive_failures = 0
        self.uptime_went_back = False
        self._halt = threading.Event()
        self._file = open(os.path.join(out_dir, "health.csv"), "w", newline="")
        self._csv = csv.DictWriter(self._file, fieldnames=self.FIELDS)
        self._csv.writeheader()

    def stop(self):
        self._halt.set()

    def run(self):
        next_t = self.eng.guest_s()
        while not self._halt.is_set() and self.eng.alive():
            if self.eng.guest_s() < next_t:
                time.sleep(0.05)
                continue
            next_t = self.eng.guest_s() + self.interval_s
            start = time.time()
            status, data = self.http.json("GET", "/api/status")
            if status != 200 or not isinstance(data, dict):
                self.consecutive_failures += 1
                self.max_consecutive_failures = max(
                    self.max_consecutive_failures, self.consecutive_failures
                )
                continue
            self.consecutive_failures = 0
            row = {k: data.get(k) for k in self.FIELDS if k in data}
            row.update(
                guest_s=round(self.eng.guest_s(), 1),
                wall_s=round(self.eng.wall_s(), 1),
                uptime_ms=data.get("uptime"),
                latency_s=round(time.time() - start, 2),
            )
            if (
                self.samples
                and row["uptime_ms"] is not None
                and self.samples[-1]["uptime_ms"] is not None
                and row["uptime_ms"] < self.samples[-1]["uptime_ms"]
            ):
                self.uptime_went_back = True
            self.samples.append(row)
            self._csv.writerow(row)
            self._file.flush()


class Ride:
    """Lever patterns and API calls of a rider; every action checks the firmware's reaction."""

    SETTLE_S = 0.9  # > MULTICLICK_TIME (600 ms): the click count is evaluated

    def __init__(self, eng, http, report, rng):
        self.eng = eng
        self.http = http
        self.report = report
        self.rng = rng

    # --- helpers --------------------------------------------------------------------------

    def _check_line(self, name, pattern, since, timeout_s=3.0):
        line = self.eng.wait_for(pattern, timeout_s, since)
        # A rider does not react within one loop iteration of the firmware log; acting at
        # once would always hit the window in which ClickButton still reports old clicks.
        self.eng.sleep(self.rng.uniform(0.2, 0.8))
        return self.report.check(
            name,
            line is not None,
            self.eng.guest_s(),
            "" if line else "no log line /%s/" % pattern,
        )

    def clicks(self, left, right, count):
        for _ in range(count):
            self.eng.levers(left=True if left else None, right=True if right else None)
            self.eng.sleep(CLICK_PRESS_S)
            self.eng.levers(
                left=False if left else None, right=False if right else None
            )
            self.eng.sleep(CLICK_GAP_S)

    def in_standby(self):
        """Last standby transition in the log; the firmware boots into standby."""
        line = self.eng.find_last(r"going to standby|going standby|leaving standby")
        return line is None or "leaving" not in line.text

    def ensure_awake(self):
        if not self.in_standby():
            return True
        mark = self.eng.mark()
        self.clicks(False, True, 2)
        ok = self._check_line("wake up", r"leaving standby", mark, 3.0)
        self.eng.sleep(self.SETTLE_S)
        return ok

    # --- lever actions --------------------------------------------------------------------

    def lamp(self):
        mark = self.eng.mark()
        self.clicks(False, True, 3)
        self._check_line("lamp toggle", r"LED_State", mark)

    def speed_up(self):
        mark = self.eng.mark()
        self.clicks(False, True, 2)
        # At the highest step the firmware only beeps
        self._check_line(
            "speed up", r"speed up|No speedup because overloaded|beepSequence:1", mark
        )

    def double_click_then_hold(self):
        """Speed up, then hold the lever in the loop right after the double click was reported.

        Before the lever::update() fix ClickButton kept reporting the old double click while
        the lever was held, and speedUp() ran in every loop iteration.
        """
        mark = self.eng.mark()
        self.clicks(False, True, 2)
        line = self.eng.wait_for(r"rightClick: 2", 3.0, mark)
        self.eng.levers(right=True)
        if not self.report.check(
            "double click reported", line is not None, self.eng.guest_s()
        ):
            self.eng.levers(right=False)
            return
        self.eng.sleep(1.5)
        self.eng.levers(right=False)
        with self.eng.lines_lock:
            ups = sum(1 for ln in self.eng.lines[mark:] if "speed up" in ln.text)
        self.report.check(
            "one speed step per double click",
            ups <= 1,
            self.eng.guest_s(),
            "%d speed up lines" % ups,
        )
        self.eng.sleep(1.5)

    def speed_down(self):
        mark = self.eng.mark()
        self.clicks(True, False, 2)
        self._check_line("speed down", r"speed down", mark)

    def flash(self):
        mark = self.eng.mark()
        self.clicks(True, False, 3)
        self._check_line("flash", r"flash called at", mark)

    def battery_info(self):
        mark = self.eng.mark()
        self.clicks(True, False, 4)
        self._check_line("battery info", r"battery info", mark)

    def drive(self, seconds, lever="right"):
        """Hold one lever: the motor starts after 300 ms and runs while the lever is held."""
        self.eng.levers(left=lever == "left" or None, right=lever == "right" or None)
        self.eng.sleep(min(1.5, seconds))
        target = abs(self.eng.vesc.target_rpm)
        self.report.check(
            "motor runs (%s lever)" % lever,
            target > 500,
            self.eng.guest_s(),
            "VESC target %.0f eRPM" % target,
        )
        if seconds > 1.5:
            self.eng.sleep(seconds - 1.5)
        self.eng.levers(
            left=False if lever == "left" else None,
            right=False if lever == "right" else None,
        )
        self.eng.sleep(1.5)
        target = abs(self.eng.vesc.target_rpm)
        self.report.check(
            "motor stops on release",
            target < 1,
            self.eng.guest_s(),
            "VESC target %.0f eRPM" % target,
        )

    def cruise(self, seconds):
        mark = self.eng.mark()
        self.eng.levers(left=True, right=True)
        self.eng.sleep(CLICK_PRESS_S)
        self.eng.levers(left=False, right=False)
        if not self._check_line("enter cruise", r"Entering cruise mode", mark, 2.0):
            return
        self.eng.sleep(seconds)
        self.report.check(
            "cruise drives",
            abs(self.eng.vesc.target_rpm) > 500,
            self.eng.guest_s(),
            "VESC target %.0f" % self.eng.vesc.target_rpm,
        )
        mark = self.eng.mark()
        self.clicks(False, True, 1)
        self._check_line("leave cruise", r"leaving cruise mode", mark, 2.0)
        self.eng.sleep(self.SETTLE_S)

    def turbo(self, seconds):
        mark = self.eng.mark()
        for _ in range(2):
            self.eng.levers(left=True, right=True)
            self.eng.sleep(CLICK_PRESS_S)
            self.eng.levers(left=False, right=False)
            self.eng.sleep(CLICK_GAP_S)
        self.eng.levers(left=True, right=True)
        ok = self._check_line("enter turbo", r"enter turbo mode", mark, 3.0)
        if ok:
            self.eng.sleep(seconds)
        mark = self.eng.mark()
        self.eng.levers(left=False, right=False)
        if ok:
            self._check_line("leave turbo", r"leaving turbo mode", mark, 2.0)
        self.eng.sleep(self.SETTLE_S)

    def reverse_ride(self):
        mark = self.eng.mark()
        self.clicks(True, True, 4)
        if not self._check_line("reverse on", r"Reverse mode enabled", mark, 2.0):
            return
        self.eng.sleep(self.SETTLE_S)
        self.drive(3.0, lever="left")
        self.drive(2.0, lever="right")
        mark = self.eng.mark()
        self.clicks(True, True, 4)
        self._check_line("reverse off", r"Reverse mode disabled", mark, 2.0)
        self.eng.sleep(self.SETTLE_S)

    # --- disturbances ---------------------------------------------------------------------

    def vesc_link_drop(self, during_start=False):
        """VESC stops answering while driving: motor must stop, then work again."""
        self.eng.levers(right=True)
        if during_start:
            # Cut telemetry during the ramp, while the last RPM still reads near zero.
            deadline = self.eng.guest_s() + 2.0
            while not self.eng.vesc.target_rpm and self.eng.guest_s() < deadline:
                self.eng.sleep(0.01)
            rpm = abs(self.eng.vesc.target_rpm)
            self.report.check(
                "VESC link cut at low starting RPM",
                0 < rpm < 1500,
                self.eng.guest_s(),
                "VESC target %.0f" % rpm,
            )
        else:
            self.eng.sleep(1.5)
        mark = self.eng.mark()
        self.eng.vesc.responding = False
        self._check_line("VESC link lost", r"VESC link: lost", mark, 5.0)
        self.eng.sleep(0.5)
        self.report.check(
            "motor stops without link",
            abs(self.eng.vesc.target_rpm) < 1,
            self.eng.guest_s(),
            "VESC target %.0f" % self.eng.vesc.target_rpm,
        )
        jam = self.eng.find(r"MOTOR JAMMED!", mark)
        self.report.check(
            "VESC link drop is not a jam",
            jam is None,
            self.eng.guest_s(),
            jam.text if jam else "",
        )
        mark = self.eng.mark()
        self.eng.vesc.responding = True
        self._check_line("VESC link back", r"VESC link: ok", mark, 5.0)
        self.eng.sleep(1.0)
        self.report.check(
            "motor runs after link recovery",
            abs(self.eng.vesc.target_rpm) > 500,
            self.eng.guest_s(),
            "VESC target %.0f" % self.eng.vesc.target_rpm,
        )
        self.eng.levers(right=False)
        self.eng.sleep(1.5)

    def vesc_fault(self):
        """Fault shorter than the logging interval: reported by log, API and session data."""
        mark = self.eng.mark()
        self.eng.vesc.fault = 5
        self._check_line("VESC fault logged", r"VESC fault: OVER_TEMP_FET \(5\)", mark)
        status, data = self.http.json("GET", "/api/status")
        self.report.check(
            "API active VESC fault",
            status == 200 and isinstance(data, dict) and data.get("vescFault") == 5,
            self.eng.guest_s(),
            str(status),
        )
        self.eng.vesc.fault = 0
        self._check_line("VESC fault cleared", r"VESC fault: NONE \(0\)", mark)
        self.eng.sleep(6.0)  # Next log row (every 5 s)
        status, data = self.http.json("GET", "/api/status")
        self.report.check(
            "API VESC fault",
            status == 200
            and isinstance(data, dict)
            and data.get("vescFault") == 0
            and data.get("vescLastFault") == 5
            and data.get("vescLastFaultName") == "OVER_TEMP_FET",
            self.eng.guest_s(),
            str(status),
        )
        status, rows = self.http.json("GET", "/api/data?count=100")
        self.report.check(
            "VESC fault in data points",
            status == 200
            and isinstance(rows, list)
            and any(r.get("vescFault") == 5 for r in rows),
            self.eng.guest_s(),
            str(status),
        )
        status, sessions = self.http.json("GET", "/api/sessions")
        current = (
            next((s for s in sessions if s.get("isCurrent")), None)
            if status == 200 and isinstance(sessions, list)
            else None
        )
        if not self.report.check(
            "current session for VESC fault", current is not None, self.eng.guest_s()
        ):
            return
        path = "/api/sessions/" + current["filename"]
        status, session = self.http.json("GET", path + "/data")
        self.report.check(
            "VESC fault in session data",
            status == 200
            and isinstance(session, dict)
            and any(r.get("vescFault") == 5 for r in session.get("data", [])),
            self.eng.guest_s(),
            str(status),
        )
        status, payload = self.http.call("GET", path + "/csv")
        rows = csv.DictReader(payload.decode().splitlines()) if status == 200 else []
        self.report.check(
            "VESC fault in session CSV",
            any(row.get("VESC Fault Code") == "5" for row in rows),
            self.eng.guest_s(),
            str(status),
        )

    def vesc_noise(self):
        """Garbage bytes in front of every VESC reply: the telemetry must keep working."""
        mark = self.eng.mark()
        self.eng.vesc.noise_bytes = (
            40  # Fits the 128 byte UART FIFO together with the reply
        )
        self.drive(4.0)
        self.eng.vesc.noise_bytes = 0
        lost = self.eng.find(r"VESC link: lost", mark)
        self.report.check(
            "VESC link survives noise",
            lost is None,
            self.eng.guest_s(),
            lost.text if lost else "",
        )

    def jam(self):
        """Propeller blocked: firmware detects the jam and goes to standby."""
        self.eng.vesc.load_percent = 0.0
        mark = self.eng.mark()
        self.eng.levers(right=True)
        self._check_line("jam detected", r"MOTOR JAMMED!", mark, 8.0)
        self.eng.levers(right=False)
        self.eng.vesc.load_percent = 100.0
        self._check_line(
            "standby after jam", r"going standby|going to standby", mark, 8.0
        )
        self.eng.sleep(1.0)

    def leak_spike(self):
        """A wet contact shorter than the debounce time must not raise an alarm."""
        mark = self.eng.mark()
        self.eng.leak(front=True)
        self.eng.sleep(0.03)
        self.eng.leak(front=False)
        self.eng.sleep(1.0)
        alarm = self.eng.find(r"LEAK ALARM TRIGGERED", mark)
        self.report.check(
            "leak spike ignored",
            alarm is None,
            self.eng.guest_s(),
            alarm.text if alarm else "",
        )

    def leak_and_reset(self):
        """Real leak on the back sensor, then the rider resets the stored alarm via the API."""
        mark = self.eng.mark()
        self.eng.leak(back=True)
        self._check_line(
            "leak alarm", r"PERSISTENT BACK LEAK ALARM TRIGGERED", mark, 3.0
        )
        self.eng.sleep(2.0)
        self.eng.leak(back=False)
        self.eng.sleep(1.0)
        mark = self.eng.mark()
        status, data = self.http.json("POST", "/api/leak-alarm/reset")
        self.report.check(
            "API leak reset", status == 200, self.eng.guest_s(), str(status)
        )
        self._check_line(
            "leak alarm cleared", r"Stored leak alarm reset by user", mark, 5.0
        )

    # --- web API --------------------------------------------------------------------------

    def api_tour(self):
        """What a user does in the web UI: sessions, chart data, CSV, settings, lamp."""
        status, sessions = self.http.json("GET", "/api/sessions")
        ok = status == 200 and isinstance(sessions, list) and len(sessions) > 0
        self.report.check("API sessions", ok, self.eng.guest_s(), str(status))
        if ok:
            current = next((s for s in sessions if s.get("isCurrent")), sessions[0])
            name = current.get("filename", "")
            status, data = self.http.json(
                "GET", "/api/sessions/%s/data" % name, timeout=60
            )
            self.report.check(
                "API session data",
                status == 200 and isinstance(data, dict),
                self.eng.guest_s(),
                str(status),
            )
            oldest = sessions[-1].get("filename", "")
            status, payload = self.http.call(
                "GET", "/api/sessions/%s/csv" % oldest, timeout=120
            )
            self.report.check(
                "API session csv",
                status == 200 and payload.startswith(b"Total"),
                self.eng.guest_s(),
                "%s %s bytes" % (status, len(payload or b"")),
            )
        status, data = self.http.json("GET", "/api/settings")
        self.report.check(
            "API settings",
            status == 200 and isinstance(data, dict),
            self.eng.guest_s(),
            str(status),
        )
        level = self.rng.randint(0, 3)
        status, data = self.http.json("POST", "/api/lamp", {"level": level})
        self.report.check(
            "API lamp",
            status == 200 and isinstance(data, dict),
            self.eng.guest_s(),
            str(status),
        )
        status, data = self.http.json("GET", "/api/data")
        self.report.check("API data", status == 200, self.eng.guest_s(), str(status))

    def remote_control(self, seconds):
        """Drive via the web remote control with keepalives, then stop."""
        mark = self.eng.mark()
        status, data = self.http.json(
            "POST", "/api/motor", {"enabled": True, "speed": 40}
        )
        if not self.report.check(
            "API motor start", status == 200, self.eng.guest_s(), str(status)
        ):
            return
        self._check_line("remote drives", r"Remote control set motor step", mark, 3.0)
        end = self.eng.guest_s() + seconds
        while self.eng.guest_s() < end:
            self.eng.sleep(1.0)
            status, _ = self.http.json(
                "POST", "/api/motor", {"enabled": True, "action": "keepalive"}
            )
        self.report.check(
            "remote keeps motor running",
            abs(self.eng.vesc.target_rpm) > 500,
            self.eng.guest_s(),
            "VESC target %.0f" % self.eng.vesc.target_rpm,
        )
        status, data = self.http.json(
            "POST", "/api/motor", {"enabled": False, "action": "stop"}
        )
        self.report.check(
            "API motor stop", status == 200, self.eng.guest_s(), str(status)
        )
        self.eng.sleep(1.5)
        self.report.check(
            "motor stops after API stop",
            abs(self.eng.vesc.target_rpm) < 1,
            self.eng.guest_s(),
            "VESC target %.0f" % self.eng.vesc.target_rpm,
        )


def stress(eng, http, report, rng, minutes):
    """Dense ride: every function of the scooter in random order, repeated until the time is up.

    The VESC voltage falls from a full to an almost empty 13S pack over the ride.
    """
    ride = Ride(eng, http, report, rng)
    start = eng.guest_s()
    end = start + minutes * 60
    v_full, v_empty = 54.0, 43.0
    actions = [
        ("drive", lambda: ride.drive(rng.uniform(3, 15))),
        ("drive", lambda: ride.drive(rng.uniform(3, 15))),
        ("lamp", ride.lamp),
        ("speed_up", ride.speed_up),
        ("speed_down", ride.speed_down),
        ("click_hold", ride.double_click_then_hold),
        ("cruise", lambda: ride.cruise(rng.uniform(3, 10))),
        ("turbo", lambda: ride.turbo(rng.uniform(1.5, 4))),
        ("reverse", ride.reverse_ride),
        ("flash", ride.flash),
        ("battery", ride.battery_info),
        ("api", ride.api_tour),
        ("remote", lambda: ride.remote_control(rng.uniform(3, 8))),
        ("leak_spike", ride.leak_spike),
    ]
    rare = [
        ("vesc_link", ride.vesc_link_drop),
        ("leak", ride.leak_and_reset),
        ("jam", ride.jam),
        ("vesc_noise", ride.vesc_noise),
        ("vesc_fault", ride.vesc_fault),
    ]
    counts = {}
    round_no = 0
    while eng.guest_s() < end and eng.alive():
        round_no += 1
        progress = (eng.guest_s() - start) / (end - start)
        eng.vesc.voltage = v_full - (v_full - v_empty) * progress
        print(
            "Round %d: guest %.0fs, wall %.0fs, VESC %.1f V"
            % (round_no, eng.guest_s(), eng.wall_s(), eng.vesc.voltage),
            flush=True,
        )
        plan = rng.sample(actions, len(actions))
        if round_no % 2 == 0:
            plan.append(rare[(round_no // 2 - 1) % len(rare)])
        for name, action in plan:
            if eng.guest_s() >= end or not eng.alive():
                break
            ride.ensure_awake()
            action()
            counts[name] = counts.get(name, 0) + 1
            eng.sleep(rng.uniform(0.3, 1.5))
        if round_no % 3 == 0 and eng.guest_s() < end - 75:
            # Idle until the firmware goes to standby by itself (standby delay 60 s). A jam or
            # link drop of the last action may already have sent it to standby.
            mark = eng.mark()
            line = (
                None
                if ride.in_standby()
                else eng.wait_for(r"going to standby", 75.0, mark)
            )
            report.check(
                "standby after idle",
                ride.in_standby() or line is not None,
                eng.guest_s(),
            )
            if line is None:
                eng.sleep(
                    60.0
                )  # Still idle, so the idle time of the round stays the same
    return counts


def scan_log(eng, report):
    fatal = [re.compile(p) for p in FATAL_PATTERNS]
    warn = [re.compile(p) for p in WARNING_PATTERNS]
    boot = eng.find(r"Booting finished!")
    warnings = {}
    fatal_lines = []
    target_timeouts = []
    for line in eng.lines:
        if boot is not None and line.guest_s < boot.guest_s:
            continue
        if "Motor target timeout; motor released" in line.text:
            target_timeouts.append("%.1fs" % line.guest_s)
        for regex in fatal:
            if regex.search(line.text):
                fatal_lines.append("%.1fs %s" % (line.guest_s, line.text))
                break
        else:
            for regex in warn:
                if regex.search(line.text):
                    warnings[regex.pattern] = warnings.get(regex.pattern, 0) + 1
                    break
    report.check(
        "no crash/watchdog/stack warning in log",
        not fatal_lines,
        eng.guest_s(),
        "; ".join(fatal_lines[:5]),
    )
    report.check(
        "no motor target timeout",
        not target_timeouts,
        eng.guest_s(),
        ", ".join(target_timeouts),
    )
    return warnings, fatal_lines


def health_lines(eng):
    rows = []
    for line in eng.lines:
        m = HEALTH_RE.search(line.text)
        if m:
            vals = [int(x) for x in m.groups()]
            rows.append(
                {
                    "guest_s": round(line.guest_s, 1),
                    "heap": vals[0],
                    "min": vals[1],
                    "block": vals[2],
                    "stack_loop": vals[3],
                    "stack_vesc": vals[4],
                    "stack_web": vals[5],
                    "stack_log": vals[6],
                    "cmd_gap_ms": vals[7],
                }
            )
    return rows


def evaluate_health(monitor, health, report, eng, args):
    samples = [s for s in monitor.samples if s.get("freeHeap") is not None]
    report.check(
        "API reachable",
        monitor.max_consecutive_failures < 6,
        eng.guest_s(),
        "max %d status polls failed in a row" % monitor.max_consecutive_failures,
    )
    report.check(
        "uptime never reset",
        not monitor.uptime_went_back and eng.reboots == 0,
        eng.guest_s(),
        "reboots %d" % eng.reboots,
    )
    if samples:
        resets = samples[-1].get("unexpectedResets") or 0
        report.check("no unexpected resets", resets == 0, eng.guest_s(), str(resets))
        min_free = min(s["minFreeHeap"] for s in samples)
        report.check(
            "min free heap >= %d" % args.min_heap,
            min_free >= args.min_heap,
            eng.guest_s(),
            str(min_free),
        )
        # Leak check: compare the free heap of the first and last quarter (after warm-up)
        if len(samples) >= 8:
            quarter = len(samples) // 4
            first = sum(s["freeHeap"] for s in samples[:quarter]) / quarter
            last = sum(s["freeHeap"] for s in samples[-quarter:]) / quarter
            report.check(
                "no heap leak (<%d B drop)" % args.max_heap_drop,
                first - last < args.max_heap_drop,
                eng.guest_s(),
                "first quarter %.0f, last quarter %.0f" % (first, last),
            )
        logging_off = [s for s in samples if s.get("loggingActive") is False]
        report.check(
            "datalog writes ok",
            not logging_off,
            eng.guest_s(),
            "%d samples with loggingActive=false" % len(logging_off),
        )
    if health:
        min_block = min(h["block"] for h in health)
        report.check(
            "largest heap block >= 16 KB",
            min_block >= 16384,
            eng.guest_s(),
            str(min_block),
        )
        min_stack = min(
            min(h["stack_loop"], h["stack_vesc"], h["stack_web"], h["stack_log"])
            for h in health
        )
        report.check(
            "stack reserve >= 1 KB", min_stack >= 1024, eng.guest_s(), str(min_stack)
        )


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--firmware", default="/fw/firmware.merged.bin")
    ap.add_argument("--out", default="/out")
    ap.add_argument("--scenario", default="stress", choices=["stress", "smoke"])
    ap.add_argument("--minutes", type=float, default=20.0, help="guest minutes to ride")
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--icount", type=int, default=5)
    ap.add_argument("--min-heap", type=int, default=40000)
    ap.add_argument("--max-heap-drop", type=int, default=8000)
    args = ap.parse_args()

    os.makedirs(args.out, exist_ok=True)
    report = Report()
    rng = random.Random(args.seed)
    eng = Engine(args.firmware, args.out, icount_shift=args.icount)
    http = Http(eng.http_port)
    print(
        "Starting QEMU (icount %d, seed %d, %s, %.1f guest minutes)"
        % (args.icount, args.seed, args.scenario, args.minutes),
        flush=True,
    )
    eng.start()
    counts = {}
    monitor = None
    exit_code = 0
    try:
        if not report.check(
            "boot",
            eng.wait_for(r"Booting finished!", 120, 0) is not None,
            eng.guest_s(),
        ):
            raise RuntimeError("firmware did not boot")
        if not report.check(
            "webserver",
            eng.wait_for(r"HTTP server started", 120, 0) is not None,
            eng.guest_s(),
        ):
            raise RuntimeError("webserver did not start")
        print(
            "Booted: guest %.1fs, wall %.1fs" % (eng.guest_s(), eng.wall_s()),
            flush=True,
        )
        monitor = Monitor(eng, http, args.out)
        monitor.start()
        eng.sleep(2.0)
        if args.scenario == "smoke":
            # The emulated WLAN is open and the scooter AP still has its factory password.
            status, data = http.json("POST", "/api/vesc-bridge")
            report.check(
                "bridge refuses unsecured Wi-Fi",
                status == 403
                and data == {
                    "success": False,
                    "error": "Configure secured Wi-Fi for the VESC bridge",
                },
                eng.guest_s(),
                str(status),
            )
            ride = Ride(eng, http, report, rng)
            ride.ensure_awake()
            # Keep driving across the periodic health and VESC reports at about 60 s.
            eng.sleep(max(0.0, 57.0 - eng.guest_s()))
            start = eng.guest_s()
            mark = eng.mark()
            ride.drive(8.0)
            health = eng.find(HEALTH_RE.pattern, mark)
            report.check(
                "health report while driving",
                health is not None and start + 1.5 <= health.guest_s < start + 8.0,
                eng.guest_s(),
            )
            telemetry = eng.find(r"^eRPM: -?\d+\.\d+$", mark)
            report.check(
                "VESC telemetry report while driving",
                telemetry is not None
                and start + 1.5 <= telemetry.guest_s < start + 8.0,
                eng.guest_s(),
            )
            ride.lamp()
            ride.drive(4.0)
            ride.vesc_link_drop(during_start=True)
            ride.jam()
            ride.ensure_awake()
            ride.vesc_noise()
            ride.vesc_fault()
            ride.ensure_awake()
            ride.battery_info()
            ride.remote_control(6.0)
            ride.api_tour()
            eng.sleep(args.minutes * 60)
        else:
            counts = stress(eng, http, report, rng, args.minutes)
        status, data = http.json("GET", "/api/sessions/session_9999.bin/data")
        report.check(
            "API missing session data",
            status == 200 and data == {"data": [], "meta": {"error": "File not found"}},
            eng.guest_s(),
            str(status),
        )
        eng.sleep(12.0)  # last status sample
    except Exception as e:  # noqa: BLE001
        report.check("scenario ran to the end", False, eng.guest_s(), repr(e))
        traceback.print_exc(file=sys.stdout)
    finally:
        if monitor:
            monitor.stop()
            monitor.join(timeout=30)

    warnings, _ = scan_log(eng, report)
    health = health_lines(eng)
    if monitor:
        evaluate_health(monitor, health, report, eng, args)
    vesc = eng.vesc
    # The process ends with os._exit() below; the worker's "stop" command would exit early
    eng.flush()

    failed = report.failed()
    summary = {
        "scenario": args.scenario,
        "seed": args.seed,
        "icount": args.icount,
        "guest_s": round(
            eng.guest_s()
            if eng.alive()
            else (eng.lines[-1].guest_s if eng.lines else 0),
            1,
        ),
        "wall_s": round(eng.wall_s(), 1),
        "checks": len(report.checks),
        "failed": len(failed),
        "actions": counts,
        "warnings": warnings,
        "http": {
            "requests": http.requests,
            "failures": http.failures,
            "max_latency_s": round(http.max_latency_s, 1),
        },
        "vesc_packets": vesc.packets,
        "health_first": health[0] if health else None,
        "health_last": health[-1] if health else None,
        "status_last": monitor.samples[-1] if monitor and monitor.samples else None,
        "failures": failed[:50],
    }
    with open(os.path.join(args.out, "report.json"), "w") as f:
        json.dump(
            {"summary": summary, "checks": report.checks, "health": health}, f, indent=1
        )
    print(json.dumps(summary, indent=1), flush=True)
    exit_code = 1 if failed else 0
    print(
        "RESULT: %s (%d checks, %d failed)"
        % ("PASS" if not failed else "FAIL", len(report.checks), len(failed)),
        flush=True,
    )
    sys.stdout.flush()
    os._exit(exit_code)


if __name__ == "__main__":
    try:
        main()
    except SystemExit:
        raise
    except Exception:  # noqa: BLE001
        traceback.print_exc(file=sys.stdout)
        os._exit(2)
