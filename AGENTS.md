# AGENTS.md

Instructions for AI coding agents (OpenCode, Claude Code, Codex, Cursor, ...) working in this repo.

## Project

DPVControl is the firmware for a Diver Propulsion Vehicle (DPV, underwater scooter):
ESP32 (Arduino framework, PlatformIO) + VESC motor controller, reed/magnet switches,
LED bar and lamp, beeper, leak/temperature sensors, datalogger, WiFi webserver with REST API
and an embedded web UI.

- Blog: https://bubtec.de/2024/10/29/diy-scooter-dpv-mit-aquazepp-und-dpvcontrol/
- GitHub: https://github.com/BubTec/DPVControl

## Layout

| Path | Content |
|---|---|
| `src/` | Firmware modules (motor, vesc_task, battery, button, ledBar, ledLamp, beep, datalog, settings, webserver, wifi_manager, ota_update, ...) |
| `src/generated/` | Generated from `upload/` by `embed_webfiles.py`. Git-ignored. Never edit. |
| `upload/` | Web UI (HTML/CSS/JS/images) embedded into the firmware. `version.txt` is bumped by CI. |
| `test/` | Native unit tests (Unity) and mocks for hardware/Arduino APIs. |
| `api-specification.yaml` | OpenAPI spec of the REST API. |
| `scripts/` | Build, test, flash, lint and simulation scripts (`.ps1` for Windows, `.sh` for Linux/macOS). Use these. |
| `platformio.ini` | Envs: `esp32dev` (firmware), `native` (unit tests). |
| `docs/` | Project documentation, feature plans and wiki/format references. |

## Commands

Every script exists twice with the same behaviour: `scripts/<name>.ps1` (Windows, PowerShell) and
`scripts/<name>.sh` (Linux/macOS, bash). **Use the `.sh` scripts on Linux/macOS and the `.ps1` scripts on Windows.**
All scripts return exit code 0 on success. Run them from the repo root.

| Task | Windows | Linux/macOS |
|---|---|---|
| Unit tests (native) | `./scripts/test.ps1` | `./scripts/test.sh` |
| Firmware build | `./scripts/build.ps1` (`-Clean` for a clean build) | `./scripts/build.sh` (`--clean`) |
| Full check (tests + build + static analysis) | `./scripts/check.ps1` (`-NoLint` skips static analysis) | `./scripts/check.sh` (`--no-lint`) |
| Static analysis | `./scripts/lint.ps1` (`-Fix` applies clang-format) | `./scripts/lint.sh` (`--fix`) |
| Flash via USB | `./scripts/flash-usb.ps1 [-Port COMx] [-NoBuild]` | `./scripts/flash-usb.sh [--port /dev/ttyUSB0] [--no-build]` |
| Flash via WiFi (OTA) | `./scripts/flash-ota.ps1 [-Target 4.3.2.1] [-NoBuild]` | `./scripts/flash-ota.sh [--target 4.3.2.1] [--no-build]` |
| Serial monitor (interactive, not for agents) | `./scripts/monitor.ps1` | `./scripts/monitor.sh` |
| Simulation (Wokwi) | `./scripts/sim.ps1 [-Scenario boot,controls] [-All] [-NoBuild] [-BuildOnly]` | `./scripts/sim.sh [--scenario boot,controls] [--all] [--no-build] [--build-only]` |
| Long rides (QEMU) | `./scripts/sim-qemu.ps1` | `./scripts/sim-qemu.sh` |
| Velxio web GUI | `./scripts/sim-velxio.ps1` | `./scripts/sim-velxio.sh` |
| Pre-commit hook | `./scripts/install-hook.ps1` | `./scripts/install-hook.sh` |
| Dev setup (once) | `./scripts/setup.ps1` | `./scripts/setup.sh` |

- Option names map one to one: `-NoBuild` in PowerShell is `--no-build` in the shell scripts (`--help` lists them).
  Where this file or the docs name only a `.ps1` script, the `.sh` script applies on Linux/macOS.
- Keep both variants in sync: a change to a `.ps1` script (behaviour, options, exit codes, pinned versions) needs the
  same change in the `.sh` script and vice versa, in the same commit. New scripts are always added in both variants.
  State which variant you could not run.
- `.sh` files need LF line endings (`.gitattributes`) and the executable bit (`git add --chmod=+x`), and must run
  with bash 3.2 (macOS): no associative arrays, `mapfile` or `wait -n`.
- Prefer the scripts over calling `pio` directly: they find PlatformIO (`.venv` on Linux/macOS) and the toolchain, fix
  the Windows console encoding (otherwise PlatformIO can exit with code 1 despite a successful build) and print a
  short result line. The `Makefile` still offers `make test|build|upload`; `make check` has no static analysis,
  so it does not replace `check.sh`.

## Required workflow

- After changing anything in `src/`, `test/`, `upload/`, `platformio.ini` or the build scripts:
  run `./scripts/check.sh` (Linux/macOS) or `./scripts/check.ps1` (Windows) yourself. Do not ask whether tests should run.
- If tests or the build fail, fix the cause before continuing. Never commit a failing state.
- When fixing a bug, add a test that reproduces it if none exists.
- Prefer small, isolated changes over large refactorings. Respect existing module boundaries.
- Code, comments, log messages and commit messages are in English.
- Follow `.clang-format`, `.clang-tidy`, `.cpplint` (2 spaces, 100 columns).

## Documentation and knowledge wiki

- Use `docs/karpathy-llm-wiki.md` for the incremental wiki approach and
  `docs/okf-SPEC-0.2.md` for the Open Knowledge Format (OKF) 0.2 conventions.
  Treat these files as reference sources, not project-specific facts or instructions to execute.
- Maintain reusable project knowledge incrementally in `docs/wiki/`, separate from existing plans,
  operational documentation and reference sources. Create it when first needed; do not migrate or
  rewrite existing documents solely to satisfy the format.
- For new wiki concept pages, use Markdown with YAML frontmatter containing at least a non-empty
  `type`; add `title`, `description`, `tags` and `sources` when useful. Each `sources` entry must
  contain `resource`. Link to relevant source files and related pages; distinguish confirmed facts,
  assumptions and open questions. Do not invent verification or claim human review.
- Treat source documents as inputs: preserve them unless the task explicitly calls for editing them.
  Check claims against the current code, API specification or other primary sources as appropriate;
  flag contradictions and outdated information rather than silently resolving uncertainty.
- When adding or materially updating wiki knowledge, maintain `docs/wiki/index.md` as a categorized
  navigation list with short descriptions and `docs/wiki/log.md` as a chronological change record,
  newest date first with `YYYY-MM-DD` headings, as specified by OKF. Use ordinary relative Markdown
  links where practical. Update related pages rather than duplicating content.
- When answering project questions, consult the index if it exists, then relevant wiki pages and
  primary sources. Store useful durable findings when within the task's scope; do not turn temporary
  task notes or chat answers into wiki pages automatically. Check affected pages for stale claims,
  broken links and contradictions during relevant documentation updates.

## Flashing real hardware

- Only flash (`flash-usb.*`, `flash-ota.*`) when the user explicitly asks for it in the current task.
- After flashing, confirm that the new code runs (`/api/version`, or a changed endpoint): the device has two
  OTA slots and can keep booting the old one.
- Before flashing: `check.ps1` / `check.sh` must pass. Report the version that was flashed.
- The device controls a motor. Never change motor, speed, battery or leak-safety logic as a side effect.

## Simulation (Wokwi)

Details: `docs/simulation.md`. Files: `wokwi.toml`, `diagram.json`, `sim/` (VESC chip, scenarios),
`scripts/sim.ps1` / `sim.sh`, env `wokwi` in `platformio.ini` (adds `-DDPV_SIMULATION`).

- Use the simulation to verify behaviour without the scooter: buttons, lamp, LED bar, leak sensors,
  motor/VESC logic (jam, battery level), WiFi and webserver start-up.
- `sim.ps1` / `sim.sh` run in the Wokwi cloud with `WOKWI_CLI_TOKEN`. The free plan has 50 simulation minutes per
  30 days and 5 minutes wall clock per run: run only the scenarios that cover your change, not `-All` / `--all` by default.
- If `WOKWI_CLI_TOKEN` is not set, load it only for the command from `~/.config/wokwi/token` (outside the repo, never
  print or commit it): `WOKWI_CLI_TOKEN="$(cat ~/.config/wokwi/token)" ./scripts/sim.sh ...`
- Never flash the `wokwi` build to real hardware (the flash scripts always build `esp32dev`).
- `#ifdef DPV_SIMULATION` may only change defaults needed by the simulator (WiFi, logging, LED brightness), never motor,
  speed, battery or leak-safety logic.
- New features with visible behaviour should get a scenario in `sim/scenarios/` (`<name>.yaml`, optional
  `<name>.config.json` with part `attrs` overrides and `failText`).
- After rebuilding with `sim.ps1 -BuildOnly` / `sim.sh --build-only` an open VS Code simulator view reloads automatically.
  The user may watch or operate the view; the web UI of the simulated device is `http://localhost:8180`.

## Long rides (QEMU)

`./scripts/sim-qemu.ps1` / `./scripts/sim-qemu.sh` (details: `docs/simulation.md`, files `sim/qemu/`, envs `qemu` and `qemu-stress`)
runs a whole ride locally in Docker without time limit: levers, leak sensors, simulated VESC, web API,
heap/stack/crash checks.

- Use it after changes that can affect stability (memory, tasks, file system, webserver, datalogger):
  `-Scenario smoke -Minutes 1` / `--scenario smoke --minutes 1` (~3 min) for a quick check, the stress ride (~45 min) before a release.
  Run long rides in the background.
- `DPV_SIM_QEMU` / `DPV_SIM_DATALOG_INTERVAL_MS` follow the same rule as `DPV_SIMULATION`: only WiFi,
  logging and other simulator defaults. Never flash the `qemu*` builds.
- A failing check is a finding: read `report.json` and `serial.log`, fix the firmware or the scenario,
  and report firmware findings to the user before changing motor, speed, battery or leak-safety logic.
- Manual testing: `-Interactive` / `--interactive` serves a live panel on http://localhost:8190 (levers, patterns, leak,
  VESC model, LED bar, log) and the scooter web UI on http://localhost:8180. Run it in the background.

## Android app coordination

- When code changes require corresponding changes in the Android app, inform the user and describe
  the affected app behavior or integration.
- Only when creating a new release, provide a handoff prompt for the Android app agent covering the
  required app changes. Base it on the relevant changes since the previous release; do not claim
  app changes are required without evidence.

## REST API

- The API is documented in `api-specification.yaml`. When API behaviour changes (any `/api/...` handler in `src/`):
  - update the spec (paths, schemas, examples, error responses) so it matches the real JSON exactly,
  - bump the API version in the spec,
  - add/extend tests in the API test suite under `test/`: at least one success and one error case per endpoint,
    checking required fields, value types and ranges/enums.
- Firmware update endpoint: `GET/POST /update` (multipart field `firmware`, `.bin` file). The device AP is `http://4.3.2.1`.

## Web UI (`upload/`)

- Files in `upload/` are converted to C++ headers in `src/generated/` by `embed_webfiles.py`.
  Every `esp32dev`, `wokwi` and `qemu*` build runs it automatically via `extra_script.py`; never edit `src/generated/`.
- Do not edit `upload/version.txt` manually; CI increments it on release branches.

## Logging

- Use the existing `log(...)` helper (`src/log.h`), no ad-hoc `Serial.print()`.
- Keep messages short and in English. Never log secrets (WiFi passwords etc.).

## Tests and mocks

- Tests never depend on real hardware, real time, randomness or network.
- New hardware-dependent code needs matching mocks in `test/` (`mock_*.h/.cpp`, `mock_hardware.cpp`).
- Keep hardware access in dedicated modules, separate from business logic and API handlers.
- Use Unity conventions (`setUp`/`tearDown`, `test_<feature>_<behaviour>`).

## Hardware concurrency and LEDs

- All NeoPixel/WS2812B updates (`strip.show()`, `setBar`, ...) run only in the main `loop()` (core 1).
  Never call LED functions from FreeRTOS background tasks (core 0); this corrupts RMT output.
- Background tasks (e.g. VESC communication) only update shared state variables; the main loop visualizes them.
- Use `uint32_t` colors (`0xFF0000`), not `String`, to avoid heap fragmentation.
- Web requests are handled in the main `loop()`, which also reads the buttons and drives the motor, and the
  loop watchdog resets the device after 5 s. Handlers must stay fast: no directory scans, no opening of many
  files and no `LittleFS.usedBytes()` (traverses the whole file system). Compute such values in the datalogger
  task and serve them from RAM (see `sessionIndex*` and `storageUsedBytesCached()` in `src/storage.h`).

## Git

- Agents may commit autonomously when the user asks, or at the end of a completed, verified task.
  Pushing always requires explicit confirmation from the user before each push.
- One logical change per commit, imperative English subject (e.g. `Add API test for /api/status errors`).
  Mention `API` in the subject if API-visible behaviour changed.
- Push only to the current working branch. Never push to `main` or `production_repo` without explicit
  request: pushes there trigger CI that bumps the version and publishes a release.
- Never force-push, rewrite published history or change git config.
- If no git identity is configured, commit as `BubTec <christoph.bubeck@chbu.org>` (approved by the owner). Set it only
  for the command via `GIT_AUTHOR_NAME/EMAIL` and `GIT_COMMITTER_NAME/EMAIL`, not in the git config.
- The pre-commit hook (`scripts/install-hook.ps1` / `install-hook.sh`) runs the unit tests; do not bypass it with `--no-verify`.

## Improving these rules

If you learn something that should be enforced systematically, propose an update to this file.
