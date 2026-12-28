# VESC bridge mode

Connects the original VESC Tool over WiFi or over the USB port of the ESP to the VESC, so the
VESC's own USB port is not needed for configuration.

## Use

1. Web UI → Settings → **VESC Bridge**, confirm. Only allowed while the motor is off or in standby.
2. The device restarts into the bridge mode: one beep sequence (short, long, short), LED bar strip 1
   cyan blinking = waiting for the VESC Tool, cyan steady = connected. Strip 2 is off.
3. VESC Tool → Connection, either
   - TCP: host `4.3.2.1` (device AP) or the STA IP in your home network, port `65102`, or
   - Serial: the COM port of the ESP (CP210x, the one used for flashing), 115200 baud.

   Only one of them talks to the VESC at a time: the first that sends owns it until it has been
   silent for 3 s (or the TCP client disconnects); data from the other one is dropped.
4. Switch the device off and on to return to the normal firmware.

## What runs

Only WiFi (same AP/STA settings as normal, AP stays on, no auto-off) and a transparent bridge from
TCP and USB to the VESC UART (115200 baud). There is no log output on USB in this mode. Motor
control, buttons, leak detection, datalogger, webserver and battery display are **not** running.
Use the mode on land only.

All VESC commands are passed through, including motor commands (motor detection spins the
propeller). Do not update the VESC firmware over WiFi: a dropped connection during the upload can
leave the VESC recoverable only via USB/SWD. Over the ESP USB port it works (tested 6.06 → 7.00 on a
Flipsky Mini FSESC6.7, hardware `60`, see the README for the steps); keep the ESP powered by USB so
a VESC reboot does not reset it. The VESC's own USB port remains the safest way. Back up the motor
and app configuration first: the update reset the motor configuration to defaults.

Opening the COM port may reset the ESP via DTR/RTS (auto-reset circuit of the dev board). The ESP
then starts the normal firmware; if that happens with your VESC Tool, use TCP instead.

## How it works

- `POST /api/vesc-bridge` stores a magic value in RTC memory (`RTC_NOINIT_ATTR`) and restarts.
- `setup()` enters the bridge only if the value matches **and** the reset was a software restart.
  The value is cleared on every boot, so power-off, a crash, a watchdog reset or another restart
  always start the normal firmware (`src/vescBridgeLogic.h`, tests in `test/test_vesc_bridge.cpp`).
- The bridge (`src/vesc_bridge.cpp`) runs in the main loop on core 1 and is the only user of
  `Serial1`; the VESC task is never started. Buffers are allocated only in bridge mode.
- One TCP client at a time; a new connection replaces the old one (TCP keepalive drops dead
  clients after about 10 s). `SourceArbiter` decides whether TCP or USB owns the VESC.

## Resources

- Flash: +8.7 KB in total (about 3.5 KB code, 5.2 KB larger embedded web UI), static RAM:
  +32 bytes. Measured against an unchanged build (1,495,709 → 1,504,445 bytes). USB support adds
  well under 1 KB.
- Bridge mode heap: 2 × 1 KB buffers + 2 × 2 KB UART RX buffers + one TCP socket. The VESC and
  webserver tasks (20 KB stack) are not created, so more heap is free than in normal mode.
- BLE was evaluated and rejected: NimBLE adds about 150 KB flash and does not fit the static DRAM
  (datalogger buffers) without a larger rework.
