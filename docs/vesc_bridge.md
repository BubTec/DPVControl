# VESC bridge maintenance mode

Use the bridge on land to configure the VESC without opening the scooter. Normal driving controls,
buttons, leak detection, logging and the normal task watchdog are suspended during maintenance.

## Use

1. Configure a password-protected home WLAN or set a separate password of at least eight characters
   for the scooter's Wi-Fi access point. The maintenance AP does not accept the factory password.
2. Select **Settings → VESC Bridge** and confirm. Start is allowed while the motor is off or in
   standby and has finished ramping down. After the restart, cyan blinking means waiting; steady
   cyan means the UART is in use. The battery strip stays off.
3. Join the same WLAN as the scooter. The bridge prefers the configured home WLAN (WPA2 or later).
   If it cannot connect within about eight seconds or loses the home WLAN, it opens its own secured
   AP at `4.3.2.1`, provided a separate AP password is configured. An active AP client keeps its
   connection if the home WLAN comes back.
4. In VESC Tool, select **DPVControl VESC** if discovered, or connect by TCP to the scooter's IP
   and port `65102`. For USB, use the ESP's serial port at `115200` baud. USB owns the UART once it
   sends data; for a change from USB to TCP, end maintenance and start it again.
5. To return to normal mode, open `http://<scooter-ip>/` and select **End maintenance**, or power
   the scooter off and on. After a TCP disconnect, the bridge gives the tool 20 seconds to reconnect.
   The initial wait for a client and the USB inactivity limit are both five minutes.

The bridge accepts TCP peers in the subnet of the active WLAN. Use it on a trusted WLAN and
leave port forwarding disabled. The bridge does not add authentication to the VESC protocol.

All VESC commands are passed through, including motor commands (motor detection spins the
propeller). VESC firmware updates over Wi-Fi have not been validated; a dropped connection during
the upload can leave the VESC recoverable only via USB/SWD. Over the ESP USB port it works
(tested before these changes: 6.06 → 7.00 on a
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
- The bridge (`src/vesc_bridge.cpp`) is the only user of `Serial1` (115200 baud, 8N1).
  It forwards the byte stream in chunks, retaining partial socket writes. A connected TCP client
  keeps ownership during long VESC operations. Further clients are refused until it disconnects.
- `DPVControl VESC::<ip>::65102` is broadcast every 1 s to UDP port `65109` on the active
  WLAN subnet. The IP follows the active interface. See the official
  [VESC Tool Android listener](https://github.com/vedderb/vesc_tool/blob/6a6a37ff5e3129d6acffddab60f0a1a1f5503c1a/mobile/ConnectScreen.qml#L730-L764)
  and [VESC Express sender](https://github.com/vedderb/vesc_express/blob/c3b60968f4a0a87050a9270d36e7742a33d8d3bb/main/comm_wifi.c#L329-L357).
- The bridge allocates its buffers only in maintenance mode and closes the sockets before
  restarting into normal mode. It uses the existing Arduino ESP32 UART and Wi-Fi stack.

## Resources

- `esp32dev` build comparison: flash 1,295,113 → 1,298,709 bytes (+3,596 bytes);
  static RAM 66,688 → 66,656 bytes (−32 bytes). The firmware fits the existing 1.75 MiB OTA slots.
- Maintenance allocations include a 1 KB buffer for UART replies, two 2 KB UART RX buffers,
  and the TCP, HTTP and UDP sockets. The normal VESC, datalogger and webserver tasks are not started.

## Hardware validation

- On Android, verify discovery and connection on both the secured AP and the home WLAN. On Windows
  and Linux, connect manually by TCP and check telemetry and motor/app configuration read, write
  and read-back.
- Check that a second client cannot interrupt the current one and that a slow reply reaches it.
  Disconnect, reconnect during the grace period, then let it expire and verify normal startup.
  Repeat using **End maintenance** and verify that the bridge port and announcements disappear.
- Wi-Fi VESC firmware uploads require separate validation. For a firmware update procedure via
  USB, see the [README](../README.md#vesc-configuration-and-firmware-update-via-the-bridge).
