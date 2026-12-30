---
description: Run the native unit tests (scripts/test.sh or test.ps1)
---
Run `./scripts/test.sh $ARGUMENTS` (Linux/macOS) or `./scripts/test.ps1 $ARGUMENTS` (Windows) from the repo root.

Report briefly: number of passed/failed tests. On failure list the failing test cases with the assertion message.
Exit code 2 means the g++ toolchain is missing: point to `./scripts/setup.sh` or `./scripts/setup.ps1`.
