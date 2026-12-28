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
./scripts/setup.ps1        # PlatformIO, cpplint, g++/clang toolchain (WinLibs), pre-commit hook
./scripts/check.ps1        # unit tests + firmware build
```

| Task | Command |
|---|---|
| Unit tests | `./scripts/test.ps1` |
| Build firmware | `./scripts/build.ps1` (`-Clean`) |
| Tests + build | `./scripts/check.ps1` (`-Lint`) |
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

## Linux / macOS

Install system dependencies first:
```bash
sudo apt update
sudo apt install python3 python3-venv git g++   # Debian/Ubuntu
```
### Run make

Then set up the project:
```bash
git clone https://github.com/BubTec/DPVControl.git
cd DPVControl
make install   # creates .venv, installs PlatformIO, sets up pre-commit hook
make test      # run unit tests
make build     # build the firmware
make check     # unit tests + build
make upload    # upload firmware to the ESP32 via USB
```

Use `make` without arguments to list all available targets.

### Dependencies
All required libraries are automatically managed through `platformio.ini`:
- ArduinoJson, ESP32Servo, OneWire, DallasTemperature
- DHT sensor library, Adafruit NeoPixel
- VescUart, ClickButton, Uptime Library

No manual library installation required!

### Pre-commit Hook

A pre-commit hook that runs the unit tests before each commit is installed by `./scripts/setup.ps1` / `make install`. You can also install it separately with `./scripts/install-hook.ps1` or `make hook`.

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

| Switch 1 | Switch 2 | Function |
|:--------:|:--------:|:--------:|
| Hold     | Hold     | Turn motor ON |
| Hold     |          | Turn motor ON |
|          | Hold     | Turn motor ON |
| 1 Click  | 1 Click  |  cruise control |
| 1 Click  |          |           |
|          | 1 Click  |           |
| 2 Clicks | 2 Clicks | Boost Mode |
| 2 Clicks |          | Reactivate |
|          | 2 Clicks | Reactivate |
| 2 Clicks | 	      | Stepwise slower |
|          | 2 Clicks | Stepwise faster |
| 3 Clicks | 3 Clicks | PowerBank ON/OFF|
| 3 Clicks |          | Short light flash |
|          | 3 Clicks | Light Level 1, 2, 3, 4, OFF |
| 4 Clicks | 4 Clicks | toggle reverse drive mode (both levers 4 clicks; then left lever = backward, right lever = forward, fixed low speed) |
| 4 Clicks |          | beep Battery level |
|          | 4 Clicks |  |

# Beep Codes
1 = short beep
2= long beep
| Beep | Function | 
|:--------:|:--------:|
| 12121212 | Leak warning |
|1|still in standby|
|11|going to standby or wake up from standby|
|2|10% battery left|
|22|20% battery left|
|222|30% battery left|
|n*2| Get n beep for every 10% left in battery (beep Battery level)|
|1| once after boot|
|111|No speedup because overloaded|
|1|speed steps exeeded|
|12|Overloaded for too long. Lowering speed.|
|21|No longer overloaded|
|111222111|SOS - Long time without any action. The lamp is also activated with the same code|

# Pinout
![ESP32](./ESP32.png)

# Logic
![logic](./Logic.drawio.png)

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

 
