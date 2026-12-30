# Firmware logic

How the scooter reacts to levers, sensors and the VESC. Checked against the source code on 2026-12-30.
All times and limits are default values; most of them can be changed in the web UI.

![Logic](../Logic.drawio.png)

## Motor states

Source: `src/button.cpp`, `src/motor.cpp`

| State | Meaning | Left when |
|---|---|---|
| STANDBY | After boot and after 60 s without a lever press. Short beep every 60 s. | 2 clicks on either lever, or start in the web UI |
| OFF | Awake, motor stopped | See the diagram |
| ON | Motor runs at the selected level while a lever is held | Both levers released |
| CRUISE | Motor runs at the selected level without holding a lever | Any click, or a lever held for 1 s |
| TURBO | 100 % speed, the selected level is kept | Both levers released |
| JAMMED | Motor speed below 50 % of the commanded speed (checked from 20 % speed) | Motor speed ramped down, then STANDBY |

The motor also stops in these cases:

| Cause | Reaction |
|---|---|
| No VESC telemetry for 2 s | OFF, start blocked, beep `2222` on a start attempt |
| No battery (USB power only) | OFF, start blocked, beep `111` on a start attempt |
| Main loop stalled for 250 ms | Motor released, STANDBY |
| Web remote control without keepalive for 5 s | OFF |

## Lever controls

| Left lever | Right lever | Action | State |
|---|---|---|---|
| 2 clicks | or 2 clicks | Wake up | STANDBY |
| Hold | or hold | Motor runs (after 0.3 s) | OFF, ON |
| 2 clicks | | One level slower | OFF, ON |
| | 2 clicks | One level faster | OFF, ON |
| 1 click | and 1 click | Cruise | OFF, ON |
| 2 clicks, then hold | and 2 clicks, then hold | Turbo while held (after 1 s) | OFF, ON |
| 4 clicks | and 4 clicks | Reverse mode on / off | All except STANDBY |
| 3 clicks | | Lamp flash | All |
| | 3 clicks | Next lamp level: 1, 2, 3, 4, off | All |
| 4 clicks | | Beep the battery level | All |

- Clicks count as one sequence until 0.6 s have passed after the last release.
- For cruise and reverse, both levers must finish their clicks within 0.15 s.
- In reverse mode the left lever drives backward and the right lever forward, both at the speed of level 1.
  The motor always stops before it changes direction.

## Speed

Source: `src/motor.cpp`, `src/settings.cpp`

- 10 levels. Level 1 is 38 %, level 10 is 100 % of 15,800 eRPM, with even steps in between. Level 3 is selected after boot.
- The speed rises from 0 to 100 % in 3 s and falls from 100 to 0 % in 0.5 s.
- **Overload:** if the battery current reaches 40 A minus the estimated lamp current for more than 5 s, the firmware
  selects one level less (beep `12`) and repeats this every 5 s. Turbo is limited in the same way. When the current is
  normal again, it beeps `21`.

## Monitoring

Runs in every state.

| Function | Trigger | Reaction | Ends |
|---|---|---|---|
| Leak alarm | Sensor wet for 0.1 s | Beep `12121212` every 10 s. LED bar blue: steady while wet, then 2 s every 10 s. Stored in flash. | Reset in the web UI |
| Humidity warning | 70 % or more for 5 min | Half of the LED bar blinks blue, no beep | Below 62 % for 5 min |
| Battery | 30 %, 20 %, 10 % | Beep `222`, `22`, `2` once each | |
| SOS | 15 min in STANDBY without a lever press | Lamp and beeper `111222111` every 10 s | Any lever press |

The leak alarm does **not** stop the motor.

If several displays are active, the bottom LED row shows them in this order: leak, lamp level or flash, humidity warning,
then the regular display (reverse, cruise, speed level or standby). The LED patterns are shown in the
[README](../README.md#led-display), all beep codes in [Beep Codes](../README.md#beep-codes).

## Data

- The VESC receives a command every 10 ms and is read every 100 ms (`src/vesc_task.cpp`).
- The datalogger checks all values every 5 s and stores a row when something changed. The DHT22 is read every 30 s
  (`src/datalog.cpp`).
- Graphs, downloads and settings: web UI at `http://4.3.2.1` or the [REST API](../api-specification.yaml).

## Changes compared with the old diagram

| Old diagram | Firmware |
|---|---|
| Leak reminder every 30 s, short-long-short | Every 10 s, `12121212` |
| Cruise, reverse and jam detection missing | Added |
| Overload, humidity and VESC link monitoring missing | Added |
| Web remote control missing | Added |
| "Standby" leads to "Booting" | Boot leads to STANDBY |

## Updating the diagram

Edit [`Logic.drawio`](Logic.drawio) with [draw.io](https://www.drawio.com/) and export it to `Logic.drawio.png` in the
repository root (PNG, border 10, "include a copy of my diagram" enabled).
