---
description: Run unit tests and firmware build (scripts/check.sh or check.ps1)
---
Run `./scripts/check.sh $ARGUMENTS` (Linux/macOS) or `./scripts/check.ps1 $ARGUMENTS` (Windows) from the repo root.

Report briefly: result per step (unit tests, firmware build, lint if requested), firmware version and size.
If something fails, show only the relevant error lines and propose a fix. Do not change code unless asked.
