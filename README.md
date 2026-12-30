![logic](./images/logo.jpg)

![Branch](https://img.shields.io/badge/dynamic/json?color=blue&label=Branch&query=$.default_branch&url=https://api.github.com/repos/BubTec/DPVControl)
![License](https://img.shields.io/github/license/BubTec/DPVControl)
![Last Commit](https://img.shields.io/github/last-commit/BubTec/DPVControl)
![Issues](https://img.shields.io/github/issues/BubTec/DPVControl)
![Pull Requests](https://img.shields.io/github/issues-pr/BubTec/DPVControl)
[![C++ Code Quality](https://github.com/BubTec/DPVControl/actions/workflows/cpp-lint.yml/badge.svg)](https://github.com/BubTec/DPVControl/actions/workflows/cpp-lint.yml)

# THE PROJECT
In this GitHub project, the aim is to build and operate a DPV (Dive Propulsion Vehicle) using standard components. In my case, I will breathe new life into an old Aquazepp. The motor I'm using is a common 2000-watt scooter motor, controlled by a VESC (Vedder Electronic Speed Controller). The entire system is controlled through Reed switches activated by magnets with a Bowden cable.

See the full build process in my [blog](https://3o0.de/gu0).


I would greatly appreciate support for my project. Every $ contributes to enhancing the project.

<a href="https://www.paypal.com/cgi-bin/webscr?cmd=_s-xclick&hosted_button_id=6ZFSVPZWLLAMC">
  <img src="./paypal-donate-button.png" alt="Donate with PayPal" style="width: 50%;">
</a>

![PROMO](./images/promo1.png)

# Development

The project is built with **PlatformIO Core** (CLI). All common tasks are wrapped in scripts, so it works the same
from a terminal, any editor (VS Code with the PlatformIO extension still works) and AI coding agents.
Rules for AI agents are in [AGENTS.md](./AGENTS.md); OpenCode additionally gets the commands
`/check`, `/build`, `/test`, `/flash-usb` and `/flash-ota` from `.opencode/commands/`.

## Windows (PowerShell)

Requirements: Python 3 and Git.

```powershell
git clone https://github.com/BubTec/DPVControl.git
cd DPVControl
./scripts/setup.ps1        # PlatformIO, lint tools, g++/clang toolchain (WinLibs), pre-commit hook
./scripts/check.ps1        # unit tests + firmware build
```

| Task | Command |
|---|---|
| Unit tests | `./scripts/test.ps1` |
| Build firmware | `./scripts/build.ps1` (`-Clean`) |
| Tests + build + static analysis | `./scripts/check.ps1` (`-NoLint`) |
| Static analysis | `./scripts/lint.ps1` (`-Fix`) |
| Flash via USB | `./scripts/flash-usb.ps1` (`-Port COM4`, `-NoBuild`, `-Monitor`) |
| Flash via WiFi | `./scripts/flash-ota.ps1` (`-Target 4.3.2.1`, `-NoBuild`) |
| Serial monitor | `./scripts/monitor.ps1` |
| Simulation (Wokwi) | `./scripts/sim.ps1` (`-Scenario controls`, `-All`, `-BuildOnly`), see [docs/simulation.md](docs/simulation.md) |

If PowerShell blocks the scripts, allow local scripts once with
`Set-ExecutionPolicy -Scope CurrentUser RemoteSigned`.

### Firmware update over WiFi

Connect to the scooter WiFi and run `./scripts/flash-ota.ps1`. It builds the firmware, uploads it to
`http://4.3.2.1/update`, waits for the reboot and prints the new version. Alternatively open
`http://4.3.2.1/update` in a browser and upload `.pio/build/esp32dev/firmware.bin`.

### VESC configuration and firmware update via the bridge

On land, select **VESC Bridge** under Settings to restart the scooter into maintenance mode.
VESC Tool can discover it on the local Wi-Fi network or connect directly to TCP port `65102`.
The ESP USB port (115200 baud) is also supported. The maintenance page at the scooter's IP
address has an **End maintenance** button. See [docs/vesc_bridge.md](docs/vesc_bridge.md)
for Wi-Fi setup and automatic return to normal mode.

The VESC firmware can be updated through the bridge over the **ESP USB port** (tested: 6.06 → 7.00
on a Flipsky Mini FSESC6.7, hardware `60`). Do not update over WiFi.

1. Back up the motor and app configuration in the VESC Tool first: the update can reset the motor
   configuration to defaults (sensor mode, Hall table, current and battery limits).
2. Upload the default firmware for your hardware (not `no_hw_limits`), e.g.
   `vesc_tool --vescPort COMx --uploadFirmware VESC_default.bin`. Keep USB connected until the VESC
   has restarted.
3. Read both configurations again, restore your backup if values changed and check the limits.
4. Test on land before diving: start-up, all speed levels, stop, telemetry in the web UI.

## Linux / macOS

Install system dependencies first:
```bash
sudo apt update
sudo apt install python3 python3-venv git g++ cppcheck curl   # Debian/Ubuntu
```

Then set up the project:
```bash
git clone https://github.com/BubTec/DPVControl.git
cd DPVControl
./scripts/setup.sh        # .venv with PlatformIO and lint tools, wokwi-cli, pre-commit hook
./scripts/check.sh        # unit tests + firmware build + static analysis
```

| Task | Command |
|---|---|
| Unit tests | `./scripts/test.sh` |
| Build firmware | `./scripts/build.sh` (`--clean`) |
| Tests + build + static analysis | `./scripts/check.sh` (`--no-lint`) |
| Static analysis | `./scripts/lint.sh` (`--fix`) |
| Flash via USB | `./scripts/flash-usb.sh` (`--port /dev/ttyUSB0`, `--no-build`, `--monitor`) |
| Flash via WiFi | `./scripts/flash-ota.sh` (`--target 4.3.2.1`, `--no-build`) |
| Serial monitor | `./scripts/monitor.sh` |
| Simulation (Wokwi) | `./scripts/sim.sh` (`--scenario controls`, `--all`, `--build-only`), see [docs/simulation.md](docs/simulation.md) |

The shell scripts do the same as the PowerShell scripts; `--help` shows the options of each script.
If the serial port is not accessible on Linux, add your user to the group `dialout` and log in again.

The `Makefile` offers the basic tasks as well (`make install|test|build|check|upload`, without static analysis).

### Dependencies
All required libraries are automatically managed through `platformio.ini`:
- ArduinoJson, ESP32Servo, OneWire, DallasTemperature
- DHT sensor library, Adafruit NeoPixel
- ClickButton, Uptime Library

No manual library installation required!

### Pre-commit Hook

A pre-commit hook that runs the unit tests before each commit is installed by `./scripts/setup.ps1` / `./scripts/setup.sh` / `make install`. You can also install it separately with `./scripts/install-hook.ps1`, `./scripts/install-hook.sh` or `make hook`.

> **Note:** The hook only works when committing from the terminal. Many GUIs like GitHub Desktop do not execute local hooks.


# API Documentation

The DPV Control system provides a comprehensive REST API for system monitoring, data retrieval, and configuration management.

📖 **[View API Specification](./api-specification.yaml)** - Complete OpenAPI 3.0 documentation

**Quick Links:**
- **Interactive Documentation:** Open `api-specification.yaml` in [Swagger Editor](https://editor.swagger.io/) or VS Code with OpenAPI extension
- **Base URL:** `http://4.3.2.1` (when connected to DPV WiFi)
- **Format:** JSON REST API

**Available Endpoints:**
- `GET /api/status` - Real-time system status and sensor readings
- `GET /api/data` - Historical sensor data with filtering options
- `GET /api/trip-log` - Complete trip log download
- `GET /api/settings` - Current device configuration
- `POST /api/settings` - Update device settings
- `POST /api/settings/restore` - Restore default settings

**Features:**
- Real-time monitoring of all sensor data
- Historical data retrieval with configurable time ranges
- Complete settings management with validation
- Trip log export functionality
- Session-based data filtering



# Click Codes

| Left lever | Right lever | Function |
|:--------:|:--------:|:--------|
| 2 clicks | or 2 clicks | Wake up from standby |
| Hold | or hold | Motor runs while held |
| 1 click | and 1 click | Cruise control |
| 2 clicks, then hold | and 2 clicks, then hold | Turbo (100 %) while held |
| 2 clicks |          | One speed level slower |
|          | 2 clicks | One speed level faster |
| 3 clicks |          | Short light flash |
|          | 3 clicks | Light level 1, 2, 3, 4, OFF |
| 4 clicks |          | Beep battery level |
| 4 clicks | and 4 clicks | Reverse mode on / off (then left lever = backward, right lever = forward, fixed low speed) |

Details and conditions: [documents/logic.md](documents/logic.md).

# LED Display

Two LED strips with 10 LEDs each (the length of strip 1 is configurable in the settings). The images below are
animated and show the real colors and patterns of the firmware (`src/ledBar.cpp`).

- **Strip 2 (top row):** battery level – see below.
- **Strip 1 (bottom row):** operating state – standby, speed, cruise, reverse, lamp level, warnings. The example images show 70 % battery.

Priority: leak alarm > lamp level display > humidity warning > regular display (standby / speed).

## Power-on

![Startup](./images/led/startup.gif)

A red Knight Rider light sweeps once over both rows, then the regular display appears.

## Standby

![Standby](./images/led/standby.gif)

Motor off: all LEDs of strip 1 are orange (dimmed).

## Driving (speed levels)

![Speed](./images/led/speed.gif)

Pink bar growing from the left, one LED per speed level. All LEDs pink = maximum level.

## Cruise control

![Cruise](./images/led/cruise.gif)

Like driving, but the last LED of the bar is **red** (the other LEDs are pink).

## Reverse mode

![Reverse](./images/led/reverse.gif)

Reverse drive is active (toggle with 4 clicks on both levers): all LEDs alternate red/blue. The pattern replaces the
speed bar, because the speed is fixed and low.

## Battery (top row)

![Battery](./images/led/battery.gif)

Each LED stands for 10 % charge. **Green** LEDs on the left = remaining charge, **red** LEDs on the right = used up (strip 2 is mounted mirrored).
The animation shows 100 % down to 0 %.

## Lamp level

![Lamp](./images/led/lamp.gif)

When the lamp level changes (3 clicks on the right lever), strip 1 shows the level as **white LEDs from the right**:
level 1 = 1 LED … level 4 = 4 LEDs. Level OFF shows no white LED. After 10 seconds without change the regular
display returns; switching the lamp off returns to it immediately.

## Light flash

![Flash](./images/led/flash.gif)

During the short light flash (3 clicks on the left lever) all LEDs of strip 1 are white. The regular display returns
when the flash sequence ends.

## Leak alarm (water ingress)

![Leak](./images/led/leak.gif)

Steady **blue** while a sensor is wet, accompanied by the leak beep code. The alarm is stored persistently and survives a
reboot: when the sensor is dry again, the display returns for 2 s every 10 s until the alarm is reset in the web UI.

| Sensor | Display |
|---|---|
| Back sensor | left half blue |
| Front sensor | right half blue |
| Both sensors | all LEDs blue |

## Humidity warning

![Humidity](./images/led/humidity.gif)

If the humidity inside the housing exceeds the configured limit, the left half of strip 1 **blinks blue** (1 Hz).
In contrast to the leak alarm it is not steady and disappears when the humidity drops. A real leak and the lamp level
display have priority.

# Beep Codes
1 = short beep, 2 = long beep

| Beep | Function |
|:--------:|:--------|
| 12121212 | Leak warning, every 10 s until reset in the web UI |
| 1 | Ready after boot |
| 1 | Still in standby (every 60 s) |
| 2 | Wake up from standby |
| 11 | Going to standby |
| 1 | Highest or lowest speed level reached |
| 2 / 1 | Reverse mode on / off |
| 222 / 22 / 2 | Battery at 30 % / 20 % / 10 % |
| n x 2 | Battery level on request: one long beep per 10 % (1 = below 10 %, 111 = unknown) |
| 12 | Overloaded for too long, speed is lowered |
| 21 | No longer overloaded |
| 111 | No speedup because overloaded, or start blocked: no battery (USB power only) |
| 2222 | Start blocked: VESC not answering |
| 211 | Motor jammed, motor stops |
| 121 | VESC bridge mode started |
| 111222111 | SOS: long time in standby without any action. The lamp flashes the same code. |

# Pinout
![ESP32](./ESP32.png)

# Logic
![logic](./Logic.drawio.png)

Explanation: [documents/logic.md](documents/logic.md). Wiring, parts list and VESC: [documents/](documents/README.md).

# GUI
![logic](./images/GUI1.png)
![logic](./images/GUI2.png)
![logic](./images/GUI3.png)
![logic](./images/GUI4.png)
![logic](./images/GUI5.png)

# Hardware Updates
| Change                                        |
|-----------------------------------------------|
| Handle replaced with POM tube                 |
| Caveline replaced by thin V4A steel cable    |
| Stator integrated to eliminate lateral torque|
| Tow/haul line attached at the top            |
| Impact protection fitted over the magnetic switches|


# Videos
[<img src="./images/video1.png" width="50%">](https://youtu.be/6myfqZKiGTU "Aquazepp first ride")
[<img src="./images/video2.png" width="50%">](https://youtube.com/shorts/ZGKomkWQHeM "Aquazepp Stator")
[<img src="./images/video3.png" width="50%">](https://www.youtube.com/watch?v=6m43nQFAH6o "Full speed drive")


# Build Process
![Build](./buildprocess/3dzepp.jpg)
![Build](./buildprocess/3dzepp_inner.jpg)
![Build](./buildprocess/aquazepp.jpg)
![Build](./buildprocess/prototype_magswitch.jpg)
![Build](./buildprocess/prototype_magswitch2.jpg)
![Build](./buildprocess/testboard.jpg)
![Build](./buildprocess/testboard2.jpg)
![Build](./buildprocess/gear.jpg)
![Build](./buildprocess/gear2.jpg)
![Build](./buildprocess/handle.jpg)
![Build](./buildprocess/handle2.jpg)
![Build](./buildprocess/handle3.jpg)
![Build](./buildprocess/ledtest.jpg)
![Build](./buildprocess/prototype_led.jpg)
![Build](./buildprocess/led.jpg)
![Build](./buildprocess/ledcooler.jpg)
![Build](./buildprocess/leddisplay_hole1.jpg)
![Build](./buildprocess/leddisplay_hole2.jpg)
![Build](./buildprocess/leddisplay_hole3.jpg)
![Build](./buildprocess/leddisplay.jpg)
![Build](./buildprocess/leddisplay2.jpg)
![Build](./buildprocess/magswitch.jpg)
![Build](./buildprocess/mainswitch.jpg)
![Build](./buildprocess/motor1.jpg)
![Build](./buildprocess/motor2.jpg)
![Build](./buildprocess/motor3.jpg)
![Build](./buildprocess/motorplate.jpg)
![Build](./buildprocess/prop.jpg)
![Build](./buildprocess/batt.jpg)
![Build](./buildprocess/batt2.jpg)
![Build](./buildprocess/battlock.jpg)
![Build](./buildprocess/board.jpg)
![Build](./buildprocess/dpvback.jpg)
![Build](./buildprocess/dpvfront.jpg)
![Build](./buildprocess/dpvtop.jpg)
![Build](./buildprocess/dpvtop2.jpg)
![Build](./buildprocess/stator.jpg)
![Build](./buildprocess/me.jpg)
![Build](./buildprocess/me2.jpg)

 
