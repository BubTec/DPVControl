---
description: Run the firmware in the Wokwi simulator (scripts/sim.ps1)
---
Run `./scripts/sim.ps1 $ARGUMENTS` from the repo root (see docs/simulation.md).
Without arguments it builds the `wokwi` env and runs the `boot` scenario.

Mind the free quota (50 simulation minutes per 30 days): only run the scenarios relevant to the change.

Report briefly: which scenarios passed/failed. For failures show the last relevant lines of
`.pio/wokwi/<scenario>.log` and the step that did not match.
