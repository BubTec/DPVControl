"""Evaluate a Wokwi logic analyzer recording (scripts/sim.ps1 -Vcd).

Channels (diagram.json, part "logic"): lamp (GPIO25, LEDC PWM), vescRx (GPIO23, ESP32 -> VESC UART),
ledBar (GPIO12, WS2812 data), beep (GPIO18).

Reports:
  - lamp: PWM frequency and duty cycle over time, irregular periods, gaps and duty changes
  - VESC: interval between COMM_SET_RPM commands and the smoothness of the commanded eRPM

Usage: python scripts/analyze_vcd.py .pio/wokwi/pwm.vcd
"""

import bisect
import statistics
import struct
import sys

UART_BAUD = 115200
COMM_GET_VALUES = 4
COMM_SET_RPM = 8


def parse_vcd(path):
    """Returns ({channel name: [(time_ns, level), ...]}, end_time_ns)."""
    scale_ns = 1.0
    ids = {}
    changes = {}
    now = 0
    in_timescale = False
    with open(path, encoding="ascii", errors="replace") as f:
        for raw in f:
            line = raw.strip()
            if not line:
                continue
            if line.startswith("$timescale") or in_timescale:
                text = line.replace("$timescale", "").replace("$end", "").strip()
                in_timescale = "$end" not in line
                if text:
                    units = {
                        "s": 1e9,
                        "ms": 1e6,
                        "us": 1e3,
                        "ns": 1.0,
                        "ps": 1e-3,
                        "fs": 1e-6,
                    }
                    number = "".join(c for c in text if c.isdigit()) or "1"
                    unit = "".join(c for c in text if c.isalpha())
                    scale_ns = int(number) * units.get(unit, 1.0)
                continue
            if line.startswith("$var"):
                parts = line.split()
                ids[parts[3]] = parts[4]
                changes[parts[4]] = []
                continue
            if line.startswith("$"):
                continue
            if line[0] == "#":
                now = int(line[1:]) * scale_ns
                continue
            if line[0] in "01xXzZ" and line[1:] in ids:
                level = 1 if line[0] == "1" else 0
                series = changes[ids[line[1:]]]
                if not series or series[-1][1] != level:
                    series.append((now, level))
    return changes, now


def level_at(times, levels, t):
    i = bisect.bisect_right(times, t) - 1
    return levels[i] if i >= 0 else 1  # UART idles high


def decode_uart(series, baud=UART_BAUD):
    """8N1 decoder working on edge lists. Returns [(time_ns, byte), ...]."""
    if not series:
        return []
    times = [t for t, _ in series]
    levels = [lvl for _, lvl in series]
    bit = 1e9 / baud
    out = []
    i = 0
    busy_until = -1.0
    while i < len(series):
        t, lvl = series[i]
        if lvl == 0 and t >= busy_until:
            value = 0
            for b in range(8):
                if level_at(times, levels, t + bit * (1.5 + b)):
                    value |= 1 << b
            out.append((t, value))
            busy_until = t + bit * 9.5  # start + 8 data bits + half stop bit
        i += 1
    return out


def crc16(data):
    crc = 0
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) if crc & 0x8000 else (crc << 1)
            crc &= 0xFFFF
    return crc


def vesc_frames(uart_bytes):
    """Short VESC frames: 0x02 len payload crc_hi crc_lo 0x03. Returns [(time_ns, payload)]."""
    frames = []
    i = 0
    while i < len(uart_bytes):
        t, b = uart_bytes[i]
        if b == 0x02 and i + 1 < len(uart_bytes):
            n = uart_bytes[i + 1][1]
            end = i + 2 + n + 3
            if 0 < n <= 64 and end <= len(uart_bytes):
                payload = bytes(x for _, x in uart_bytes[i + 2 : i + 2 + n])
                crc = (uart_bytes[i + 2 + n][1] << 8) | uart_bytes[i + 3 + n][1]
                if uart_bytes[end - 1][1] == 0x03 and crc == crc16(payload):
                    frames.append((t, payload))
                    i = end
                    continue
        i += 1
    return frames


def pct(values, p):
    if not values:
        return 0.0
    s = sorted(values)
    return s[min(len(s) - 1, int(round(p / 100.0 * (len(s) - 1))))]


def ms(ns):
    return ns / 1e6


def analyze_lamp(series, end_ns):
    print("== Lamp PWM (GPIO25) ==")
    if series and series[0][0] == 0 and series[0][1] == 1:
        fall = series[1][0] if len(series) > 1 else end_ns
        print(
            f"  initial level HIGH until {ms(fall):.3f} ms (pin not yet driven by LEDC)"
        )
    rises = [t for t, lvl in series if lvl == 1 and t > 0]
    if len(rises) < 3:
        state = "HIGH" if series and series[-1][1] else "LOW"
        print(f"  no PWM recorded (constant {state}, {len(series)} edges)")
        return
    periods = []  # (start_ns, period_ns, high_ns)
    times = [t for t, _ in series]
    for a, b in zip(rises, rises[1:]):
        i = bisect.bisect_right(times, a)
        fall = (
            series[i][0]
            if i < len(series) and series[i][1] == 0 and series[i][0] < b
            else b
        )
        periods.append((a, b - a, fall - a))

    nominal = statistics.median(p for _, p, _ in periods)
    print(
        f"  {len(periods)} periods, nominal {1e9 / nominal:.1f} Hz ({nominal / 1e3:.1f} us)"
    )
    lengths = [p for _, p, _ in periods]
    print(
        f"  period min/median/max: {min(lengths) / 1e3:.1f} / {nominal / 1e3:.1f} / "
        f"{max(lengths) / 1e3:.1f} us"
    )

    irregular = [(t, p) for t, p, _ in periods if abs(p - nominal) > 0.05 * nominal]
    print(f"  periods off by >5%: {len(irregular)}")
    for t, p in irregular[:15]:
        print(f"    at {ms(t):10.3f} ms: {p / 1e3:.1f} us")

    # Duty cycle segments: consecutive periods with (almost) the same duty.
    segments = []
    for t, p, h in periods:
        duty = 100.0 * h / p
        if segments and abs(segments[-1][2] - duty) < 1.0:
            segments[-1][1] = t + p
            segments[-1][3] += 1
        else:
            segments.append([t, t + p, duty, 1])
    print(f"  duty cycle segments: {len(segments)}")
    for start, stop, duty, count in segments[:30]:
        print(
            f"    {ms(start):10.3f} - {ms(stop):10.3f} ms: {duty:5.1f} % ({count} periods)"
        )
    short = [s for s in segments if s[3] < 5]
    if short:
        print(
            f"  WARNING: {len(short)} short duty segments (<5 periods) = visible flicker candidates"
        )
    last = rises[-1]
    if end_ns - last > 3 * nominal and series[-1][1] == 0:
        print(f"  PWM stopped at {ms(last):.3f} ms (lamp off)")


def analyze_vesc(series):
    print("== VESC UART commands (GPIO23, ESP32 -> VESC) ==")
    frames = vesc_frames(decode_uart(series))
    rpm_cmds = [
        (t, struct.unpack(">i", p[1:5])[0])
        for t, p in frames
        if p[0] == COMM_SET_RPM and len(p) >= 5
    ]
    gets = [t for t, p in frames if p[0] == COMM_GET_VALUES]
    print(f"  frames: {len(frames)}, SET_RPM: {len(rpm_cmds)}, GET_VALUES: {len(gets)}")
    if len(rpm_cmds) < 2:
        return

    intervals = [b[0] - a[0] for a, b in zip(rpm_cmds, rpm_cmds[1:])]
    print(
        f"  SET_RPM interval median/p99/max: {ms(statistics.median(intervals)):.2f} / "
        f"{ms(pct(intervals, 99)):.2f} / {ms(max(intervals)):.2f} ms"
    )
    gaps = [(rpm_cmds[i][0], d) for i, d in enumerate(intervals) if d > 30e6]
    print(f"  gaps > 30 ms between commands: {len(gaps)}")
    for t, d in gaps[:15]:
        print(f"    at {ms(t):10.3f} ms: {ms(d):.1f} ms without command")

    # Ramps: commands while the commanded eRPM changes.
    steps = []  # (time_ns, delta_rpm, since_last_change_ns)
    last_change_t = rpm_cmds[0][0]
    for (ta, ra), (tb, rb) in zip(rpm_cmds, rpm_cmds[1:]):
        if rb != ra:
            steps.append((tb, rb - ra, tb - last_change_t))
            last_change_t = tb
    if not steps:
        print("  commanded eRPM never changes")
        return
    print(
        f"  eRPM changes: {len(steps)}, range {min(r for _, r in rpm_cmds)} .. "
        f"{max(r for _, r in rpm_cmds)}"
    )
    ramp_steps = [
        s for s in steps if s[2] < 200e6
    ]  # inside a ramp: changes close together
    if ramp_steps:
        deltas = [abs(d) for _, d, _ in ramp_steps]
        holds = [h for _, _, h in ramp_steps]
        print(
            f"  during ramps: |step| median/p99/max {statistics.median(deltas):.0f} / "
            f"{pct(deltas, 99):.0f} / {max(deltas):.0f} eRPM, "
            f"time between changes median/p99/max {ms(statistics.median(holds)):.1f} / "
            f"{ms(pct(holds, 99)):.1f} / {ms(max(holds)):.1f} ms"
        )
        typical_hold = statistics.median(holds)
        plateaus = [s for s in ramp_steps if s[2] > 3 * typical_hold and s[2] > 25e6]
        print(f"  plateaus inside ramps (> 3x typical hold, > 25 ms): {len(plateaus)}")
        for t, d, h in plateaus[:15]:
            print(f"    until {ms(t):10.3f} ms: eRPM held {ms(h):.1f} ms, then {d:+d}")
        # Speed-up and slow-down ramps have different step sizes: compare each step with its direction.
        typical_up = statistics.median([d for _, d, _ in ramp_steps if d > 0] or [1])
        typical_down = statistics.median([-d for _, d, _ in ramp_steps if d < 0] or [1])
        jumps = [
            s
            for s in ramp_steps
            if abs(s[1]) > 3 * (typical_up if s[1] > 0 else typical_down)
            and abs(s[1]) > 50
        ]
        print(f"  steps > 3x typical (stutter candidates): {len(jumps)}")
        for t, d, h in jumps[:15]:
            print(
                f"    at {ms(t):10.3f} ms: {d:+d} eRPM after {ms(h):.1f} ms without change"
            )


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    changes, end_ns = parse_vcd(sys.argv[1])
    print(
        f"Recording: {ms(end_ns):.1f} ms simulated, channels: "
        + ", ".join(f"{k} ({len(v)} edges)" for k, v in changes.items())
    )
    analyze_lamp(changes.get("lamp", []), end_ns)
    analyze_vesc(changes.get("vescRx", []))
    return 0


if __name__ == "__main__":
    sys.exit(main())
