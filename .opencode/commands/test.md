---
description: Run the native unit tests (scripts/test.ps1)
---
Run `./scripts/test.ps1 $ARGUMENTS` from the repo root.

Report briefly: number of passed/failed tests. On failure list the failing test cases with the assertion message.
Exit code 2 means the g++ toolchain is missing: point to `./scripts/setup.ps1`.
