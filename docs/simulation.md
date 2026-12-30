# Simulation with Wokwi

The firmware can run in the [Wokwi](https://wokwi.com) ESP32 simulator, including buttons, leak sensors,
lamp, LED bar, DHT22 and a simulated VESC. Use it to test behaviour without the scooter.

All scripts exist as `.ps1` (Windows) and `.sh` (Linux/macOS) with the same behaviour. This page shows the
PowerShell form; the shell form uses `--kebab-case` options, e.g. `./scripts/sim.sh --scenario jam --show-serial`
for `./scripts/sim.ps1 -Scenario jam -ShowSerial`. `--help` lists the options.

There are two ways to run it, both use the same `wokwi.toml` and `diagram.json`:

| | Headless (agents, scripts) | Interactive view (VS Code) |
|---|---|---|
| Tool | `wokwi-cli` via `./scripts/sim.ps1` | Wokwi extension for VS Code |
| Runs | Wokwi cloud | Locally |
| Limits (free) | 50 simulation minutes / 30 days, 5 min wall clock per run | Free for open source projects |
| Use | Automated scenarios in `sim/scenarios/` | Click buttons, watch LEDs, open the web UI |

The simulated firmware is built from the PlatformIO env `wokwi` (`esp32dev` plus `-DDPV_SIMULATION`).
**Never flash that build to the scooter.** `flash-usb.ps1` and `flash-ota.ps1` always build `esp32dev`.

## Setup (once)

1. Install the CLI: `iwr https://wokwi.com/ci/install.ps1 -useb | iex` (also done by `scripts/setup.ps1`);
   Linux/macOS: `curl -L https://wokwi.com/ci/install.sh | sh` (also done by `scripts/setup.sh`).
2. Create a CI token at <https://wokwi.com/dashboard/ci> and store it as user environment variable
   `WOKWI_CLI_TOKEN`. Never commit it.
3. For the interactive view: install the VS Code extension "Wokwi Simulator" (`wokwi.wokwi-vscode`) and run
   F1 > "Wokwi: Request a new License" (free community license for open source projects).

## Usage

```powershell
./scripts/sim.ps1                          # build + boot scenario
./scripts/sim.ps1 -Scenario controls,jam   # build + selected scenarios
./scripts/sim.ps1 -All -NoBuild            # all scenarios with the existing build
./scripts/sim.ps1 -Scenario jam -ShowSerial
./scripts/sim.ps1 -BuildOnly               # only build, e.g. for the VS Code view
```

Serial logs of each run: `.pio/wokwi/<scenario>.log`.

Interactive view: run `./scripts/sim.ps1 -BuildOnly`, open the repo in VS Code, F1 > "Wokwi: Start Simulator".
Keep the simulator tab visible, otherwise the simulation pauses. After every rebuild the view reloads the new
firmware automatically. The web UI of the simulated device is forwarded to <http://localhost:8180>
(Wokwi documents incoming connections as a feature of its private gateway; if the page does not load,
the license does not include it).

## Wiring (`diagram.json`)

| Function | GPIO | Simulated part | Notes |
|---|---|---|---|
| Left / right lever | 26 / 27 | Push buttons `btnLeft`, `btnRight` to GND + 10 kOhm pull-up | Active LOW, like the reed switches |
| Both levers (helper) | 26 + 27 | Push button `btnBoth` -> custom chip `both` (`sim/chips/both-levers.chip.c`) | Simulation only: pulls both lever lines LOW at once (cruise, turbo, reverse) |
| Mode buttons (helpers) | 26 / 27 | Push buttons `btnWake`, `btnLamp`, `btnSpeedUp`, `btnSpeedDown`, `btnFlash`, `btnBattery`, `btnReverse`, `btnTurbo` -> custom chip `mode-button` (`sim/chips/mode-button.chip.c`) | Simulation only: one click plays the lever click pattern of that mode (attribute `mode`). `btnTurbo` keeps both levers pressed while held |
| Leak front / back | 32 / 33 | Push buttons `leakFront`, `leakBack` to GND | Internal pull-up, LOW = leak |
| Lamp | 25 | White LED `lamp` + custom chip `lampMeter` (`sim/chips/lamp-meter.chip.c`) | The LED shows the PWM brightness; the meter display shows the duty cycle in %, as x/255 and as a bar |
| Beeper | 18 | Orange LED `beep` | The Wokwi buzzer needs a tone, the firmware switches DC |
| LED bar | 12 | 20 chained single `wokwi-neopixel` (`px0`-`px19`) | Lower row `px0`-`px9` left to right (speed/status), upper row `px10`-`px19` right to left (battery), like the mirrored strip 2 on the scooter. Matches the default `ledBarNum` = 10 |
| Temperature / humidity | 14 | `wokwi-dht22` `dht` | |
| Power bank relay | 13 | Relay module `powerbank` | |
| VESC UART | 22 (RX) / 23 (TX) | Custom chip `vesc` | See below |
| Motor (visual) | - | `vesc:STEP/DIR` -> A4988 `motorDrv` -> stepper `motor` | Arrow turns with the simulated rpm, direction follows its sign; stops when jammed |

Layout in the view: lever and leak buttons, DHT22 and power bank relay left of the ESP32, lamp, lamp meter and
beeper above it, VESC, motor and logic analyzer on the right, LED bar below.

Hold Ctrl while clicking a button in the view to keep it pressed.

Mode buttons (below the LED bar) trigger the lever click patterns with one click each:

| Button | Pattern (levers) | Firmware action |
|---|---|---|
| Wake up | right 2x | leave standby |
| Lamp | right 3x | `toggleLED()` (next lamp level) |
| Speed + | right 2x | `speedUp()` |
| Speed - | left 2x | `speedDown()` |
| Flash | left 3x | `flash()` |
| Battery info | left 4x | `outputBatteryInfo()` |
| Reverse | both 4x | `toggleReverseMode()` (reverse on/off) |
| Turbo (hold) | both 2x, then hold | turbo while held (at least 1 s), leaves on release |

A running pattern ignores further presses of the same button. Like the real levers, the patterns
only have an effect in the states the firmware accepts them in (e.g. wake-up only in standby,
reverse not in standby).

## Simulated VESC (`sim/chips/vesc.chip.c`)

A Wokwi custom chip that speaks the VESC UART protocol (`src/vescProtocol.h`):

- `COMM_SET_RPM`: stores the commanded eRPM. The reported rpm follows it with a 50 ms lag, scaled by `loadPercent`.
- `COMM_GET_VALUES`: replies with voltage, currents, temperatures, duty cycle, rpm, Ah/Wh and tachometer.
  Input current grows with the cube of the speed (`maxCurrent` at `maxRpm`).

Controls (sliders in the view, `attrs` in `diagram.json`): `voltage` (default 50 V, 13S),
`loadPercent` (100; 0 simulates a jammed propeller), `maxCurrent` (30 A), `tempMosfet`, `tempMotor`,
`responding` (1; 0 drops the telemetry replies like a broken UART link). A `voltage` of about 4 V simulates
USB power without battery.
Additional attributes: `maxRpm` (15800), `faultCode` (0), `motorStepsPerSec` (600).

Wokwi has no DC/BLDC motor part, so the chip drives a stepper motor for the visualization: `STEP` pulses at
`|rpm| / maxRpm * motorStepsPerSec` steps per second (200 steps per revolution, max 1000/s), `DIR` is HIGH
(clockwise) for positive rpm. The rotation speed is scaled down and not the real propeller speed.

`sim.ps1` recompiles every `sim/chips/*.chip.c` (`wokwi-cli chip compile`) that is newer than its committed
`.chip.wasm`; commit the updated `.wasm` together with the source.

## Scenarios (`sim/scenarios/`)

| Scenario | Checks |
|---|---|
| `boot` | Boot completes, STA connects to Wokwi-GUEST, HTTP server starts |
| `controls` | Wake up (double click), lamp (triple click), motor runs at step 3 without jam, cruise mode via both levers, front leak alarm |
| `jam` | VESC reports 0 rpm: firmware detects the jam and goes to standby |
| `battery` | 44.2 V: battery info (4 clicks left) reports 18 % |
| `vesclink` | VESC stops answering while driving: motor stops without jam alarm, drives again after recovery |
| `nobattery` | USB power only (4.2 V): battery info "unknown", no battery alarm, motor start blocked |
| `ledbar` | LED bar frames: standby, speed steps 3/4, lamp level, restore after the lamp timeout while the datalogger writes, cruise |
| `lampmeter` | Lamp meter display off and at lamp level 1; screenshots in `.pio/wokwi/lampmeter-*.png` |
| `pwm` | Lamp level 1, motor soft start and stop; meant for `-Vcd` (see below) |
| `modes` | Mode buttons: wake up, lamp, speed +/-, flash, battery info, reverse on/off, turbo hold and release |

### Signal recording (`-Vcd`)

`diagram.json` contains a logic analyzer `logic` on lamp (GPIO25), ESP32 -> VESC UART (GPIO23), LED bar data
(GPIO12), beeper (GPIO18) and the motor STEP/DIR lines of the VESC chip (`motorStep`, `motorDir`). `./scripts/sim.ps1 -Scenario pwm -Vcd` saves the recording to
`.pio/wokwi/pwm.vcd`; `python scripts/analyze_vcd.py .pio/wokwi/pwm.vcd` reports lamp PWM frequency/duty
segments and decodes the VESC commands (SET_RPM interval, gaps, plateaus and jumps of the eRPM ramp).
The VS Code view saves the same recording as `wokwi.vcd` when the simulation stops.

The LED bar logs every changed strip at log level Debug, one character per pixel:
`LEDBAR S1=PPP.......` (strip 1, status/speed) and `LEDBAR S2=RRGGGGGGGG` (strip 2, battery).
Codes: `.` off, `R`/`G`/`B` single colour, `O` orange (red+green), `P` pink (red+blue), `C` cyan, `W` white.
The log shows the pixel buffer, not the electrical signal on the data line.

`<name>.yaml` uses the [automation scenario](https://docs.wokwi.com/wokwi-ci/automation-scenarios) format.
An optional `<name>.config.json` overrides part attributes and adds texts that fail the run:

```json
{ "attrs": { "vesc": { "voltage": "44.2" } }, "failText": ["MOTOR JAMMED!"] }
```

`Guru Meditation Error`, `Backtrace:` and `abort() was called` always fail a run.

Tips for new scenarios:

- Wait for `HTTP server started` before pressing buttons; presses during start-up are missed.
- Button clicks are logged as `leftClick: n` / `rightClick: n` (the simulation build uses log level Debug).
- The firmware simulates at roughly 1/5 of real time and boots in about 13 s simulated time.
  Keep scenarios below ~40 s simulated time (default `-TimeoutMs 40000`).

## Differences to the real device (`DPV_SIMULATION`)

- The soft AP starts, but Wokwi cannot connect to it. The simulation build therefore sets the home network
  (STA) default to `Wokwi-GUEST` (channel 6); once connected the firmware disables its AP as usual.
- Default log level is Debug (2) instead of Info.
- Default LED bar brightness is 150 / 80 instead of 15 / 3, otherwise the LEDs are barely visible in the view.
- On first boot LittleFS reports `Corrupted dir pair` / `mount failed` and then formats the empty flash.
  This is expected; every simulation starts with an empty filesystem.

Not covered: real motor and propeller behaviour, power supply, water, radio range, OTA updates
(the `huge_app.csv` partition table has no second OTA slot).

# Long rides in QEMU (local, no time limit)

Wokwi runs at about 1/5 of real time with a 5 minute limit per run, too short for a ride. Long rides
run locally in QEMU instead: the [Velxio](https://github.com/davidmonterocrespo24/velxio) Docker image
ships the lcgamboa QEMU fork with emulated GPIO, UART, WiFi, RMT, LEDC and a DHT22 model.
`sim/qemu/` drives it; nothing of Velxio is copied into this repo.

```powershell
./scripts/sim-qemu.ps1                          # stress ride, seed 1, 20 guest minutes (~45 min)
./scripts/sim-qemu.ps1 -Seed 1,2,3,4,5,6        # six stress rides in parallel
./scripts/sim-qemu.ps1 -Minutes 60 -Seed 3      # longer ride, other random order
./scripts/sim-qemu.ps1 -Scenario smoke -Minutes 1
./scripts/sim-qemu.ps1 -NoBuild                 # reuse the last build
```

Every combination of `-Scenario` and `-Seed` runs as its own container (own flash, WiFi, VESC).
A ride does not get faster, but parallel rides test more orders and timings per hour. Each run uses about
one CPU core; `-Parallel N` limits the number of simultaneous runs (default: all).

Needs Docker (Windows: Docker Desktop). The image is pinned by digest in `scripts/sim-qemu.ps1`, `sim-qemu.sh`,
`sim-velxio.ps1` and `sim-velxio.sh` (about 7 GB on disk
after the first pull). Exit code 0: all checks passed, 1: a check failed, 2: a simulation could not run.
The script prints a summary per run. Results in `.pio/qemu/<scenario>-s<seed>/`:

| File | Content |
|---|---|
| `console.log` | Progress and summary of `run.py` |
| `serial.log` | Serial output with guest time and wall time (seconds) per line |
| `health.csv` | `/api/status` every 10 guest seconds: heap, min heap, resets, storage, battery, VESC link |
| `report.json` | Summary, every check with result, `Health:` lines of the firmware |
| `worker.log` | Velxio worker and QEMU messages |

## Scenarios (`sim/qemu/run.py`)

| Scenario | Content |
|---|---|
| `smoke` | Boot, refuse VESC bridge with unsecured Wi-Fi, wake up, lamp, short drive, VESC link drop during startup, jammed propeller, drive with garbage bytes on the VESC UART, short VESC fault, web API tour, then idle |
| `stress` | Rounds of all rider actions in random order (seeded): driving, lamp, speed +/-, cruise, turbo, reverse ride, flash, battery info, API tour (sessions, chart data, CSV, settings, lamp, data), remote control with keepalives, short leak spike. Every second round one of: VESC link drop while driving, real leak with reset via API, jammed propeller, garbage bytes on the VESC UART, short VESC fault. Every third round idle until standby. The VESC voltage falls from 54 V to 43 V over the ride |

Every action checks the reaction of the firmware (log line or commanded eRPM of the simulated VESC).
At the end the run fails on: crash, watchdog, reboot or `rst:` line, stack warning, uptime going back,
unexpected resets, `minFreeHeap` below 40 KB, free heap of the last quarter more than 8 KB below the first
quarter (leak), largest heap block below 16 KB, task stack reserve below 1 KB, `/api/status` failing
6 times in a row, `loggingActive` false.

## Live panel (`-Interactive`)

```powershell
./scripts/sim-qemu.ps1 -Interactive     # builds env qemu, runs until Ctrl+C or Shutdown
```

Boots the firmware without a scenario and serves two pages:

| URL | Content |
|---|---|
| http://localhost:8190 | Live panel (`sim/qemu/panel.py`, `panel.html`) |
| http://localhost:8180 | Web UI of the simulated scooter (proxy to the QEMU port forward) |

The panel offers:
- levers: hold with the mouse, or keys A and L;
- click patterns timed in guest time: wake up, lamp, speed +/-, flash, battery info, reverse, cruise,
  and turbo while held;
- leak sensors;
- DHT22 temperature and humidity (sliders, applied while the firmware runs);
- the simulated VESC: voltage, load (0 = jammed propeller), temperatures, fault code, link drop;
- a battery model (off by default): the charge drawn by the motor lowers the state of charge and the
  voltage follows the cell curve of `src/batteryLogic.h`; capacity, cells and a drain speed factor are
  adjustable, so a short session can show a whole ride down to an empty battery;
- the LED bar, battery strip (S2) on top, drawn from the `LEDBAR S1=/S2=` debug lines;
- lamp, beeper and power bank outputs;
- a level chart of the beeper (GPIO 18) over the last 15 guest seconds, with the length of each pulse
  and the requested `beepSequence`;
- the `/api/status` values and the filterable serial log.

Two buttons in the header start the scooter again:
- **Restart** is a power cycle. The NVS and LittleFS partitions are kept, so settings, sessions and the
  stored leak alarm survive, and so do the VESC and DHT values. The current build of env `qemu` is
  loaded, so a rebuilt firmware is picked up.
- **Reset (clean)** starts with an empty flash and default values and clears the log.

Both end the container with exit code 10 or 11, and `sim-qemu.ps1` starts it again
(files `flash.bin` and `panel_state.json` in `.pio/qemu/interactive/`).

**Shutdown** (asks for confirmation) stops QEMU, the panel and the web UI: the container ends with exit
code 0 and so does the script. Start it again from the command line; that is a clean start.
The serial log is written to `.pio/qemu/interactive/serial.log`. The emulation runs slower than real time
(the header shows the rate). Own lever clicks are timed in real time, so press calmly or use the patterns.

## Velxio web GUI (schematic view)

```powershell
./scripts/sim-velxio.ps1            # build env qemu, create .pio/velxio/dpvcontrol.vlx, start velxio-ui
./scripts/sim-velxio.ps1 -Stop
```

http://localhost:3080/editor shows the Wokwi circuit (`diagram.json`) with the Velxio layout
(`sim/velxio/layout.json`, `parts.json`). Wires are drawn below the parts. The custom chips are
compiled with `sim/velxio/wokwi-compat.h`. Project and firmware are also served under `/dpv/`.

Working in Velxio:
- boot, WiFi, the Left/Right levers (hold every click about 0.4 s), leak sensors, DHT22, the lamp meter
  and the serial log.

Not working in Velxio, so use the live panel instead:
- the VESC: its UART on GPIO 22/23 is not routed (`uart-no-clock`);
- the NeoPixel LED bar: no pixel data arrives;
- the mode and both-lever buttons: their chips run in the backend without pin watches.

Agents drive the GUI with the Chrome DevTools MCP (`chrome-devtools`, enable it with `mcp_manage`).
In `evaluate_script`, load the project like this:
1. Fetch `/dpv/project.vlx` and `/dpv/firmware.bin`.
2. Set them on the hidden file inputs (`accept` starts with `.vlx` or `.bin`) and dispatch `change`.
3. Click the button "Run (auto-compiles if needed)".

Press a part by dispatching `button-press` / `button-release` on the `wokwi-pushbutton` inside
`[data-component-id="btnRight"]`. Clicks made through the DevTools are too short for the debounce.

## How it works

- `scripts/sim-qemu.ps1` builds env `qemu-stress` (stress) or `qemu` (smoke) and runs
  `sim/qemu/run.py` in the Velxio container.
- `sim/qemu/engine.py` loads Velxio's `esp32_worker.py` in its own process and replaces its event
  function. The simulated VESC (same model as `sim/chips/vesc.chip.c`) answers on UART1 inside the
  QEMU UART callback, so replies arrive within the 30 ms timeout of the firmware.
- QEMU runs with `-icount 5`: guest time follows the executed instructions, so timers, watchdogs and
  the CPU stay consistent. Without it the emulated CPU is much slower than the real-time timers and the
  task watchdog fires. The guest runs at about half of real time; all scenario times are guest time.
- Levers and leak sensors have external pull-ups like on the scooter (pad model of the worker).

## Differences of the QEMU builds (`DPV_SIM_QEMU`)

In addition to the Wokwi differences above:

- WiFi station only (`PICSimLabWifi`, the network the emulator provides); its soft AP does not work
  under `-icount`. The API is reached through a port forward inside the container.
- No PSRAM (`-DBOARD_HAS_PSRAM` removed): the emulated chip has none, probing it resets the chip.
- `qemu-stress`: datalog row interval 500 ms instead of 5 s (`DPV_SIM_DATALOG_INTERVAL_MS`), so session
  parts rotate and the file system fills sooner.

Limits: both cores are emulated in turn, not in parallel, so races between tasks show up less often
than on the device. The emulated CPU is slower than the real one (occasional `Loop took` lines are
expected). Runs are repeatable in their actions (seed), not cycle exact (WiFi uses host time).
