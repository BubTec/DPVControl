---
description: Run unit tests and firmware build (scripts/check.ps1)
---
Run `./scripts/check.ps1 $ARGUMENTS` from the repo root.

Report briefly: result per step (unit tests, firmware build, lint if requested), firmware version and size.
If something fails, show only the relevant error lines and propose a fix. Do not change code unless asked.
