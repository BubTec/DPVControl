# VESC motor controller

Flipsky Mini FSESC6.7. Former purchase link:
[AliExpress](https://de.aliexpress.com/item/1005003432486308.html).

| Item | Value |
|---|---|
| Size | 67 x 39 x 18.7 mm |
| Hardware version in the VESC Tool | `60` |
| Tested VESC firmware | 6.06 and 7.00 |

![Dimensions](2.png)

## Connectors

![Connectors](3.png)

| No. | Connector | Pins (top to bottom in the picture) | Used for |
|---:|---|---|---|
| 1 | CAN | -, CAN L, CAN H, 5V | Not used |
| 2 | SENSE | -, H3, H2, H1, TMP, 5V | Hall sensors, motor temperature |
| 3 | COMM | ADC3, ADC2, TX, RX, ADC1, GND, 3.3V, 5V | ESP32, see below |
| 4 | SWD | 3.3V, SWCLK, GND, SWDIO, NRST | Not used (firmware recovery) |
| 5 | USB | | VESC Tool |

The picture labels the CAN pins "CAL" and "CAH".

| COMM pin | ESP32 |
|---|---|
| TX | GPIO 22 (RX) |
| RX | GPIO 23 (TX) |
| 5V | 5V |
| GND | GND |

The UART runs at 115200 baud. Set it to the same value in the app configuration of the VESC.

[Scope of delivery](1.png)

## Saved motor configuration

[`vesc_mcconf.xml`](vesc_mcconf.xml) is a motor configuration for the VESC Tool, last changed on 2025-05-23.
Important values:

| Setting | Key | Value |
|---|---|---:|
| Motor type | `motor_type` | 2 (FOC) |
| Sensor mode | `foc_sensor_mode` | 2 (Hall sensors) |
| Maximum motor current | `l_current_max` | 110 A |
| Maximum battery current | `l_in_current_max` | 50 A |
| Absolute maximum current | `l_abs_current_max` | 160 A |
| Maximum power | `l_watt_max` | 1800 W |
| Regeneration | `l_current_min`, `l_in_current_min` | -1 A (practically off) |
| Maximum input voltage | `l_max_vin` | 57 V |
| Battery cutoff, start / end | `l_battery_cut_start` / `_end` | 44.2 V / 39 V |
| MOSFET temperature limit, start / end | `l_temp_fet_start` / `_end` | 85 / 100 °C |
| Motor temperature limit, start / end | `l_temp_motor_start` / `_end` | 80 / 95 °C |
| Speed limit backward / forward | `l_min_erpm` / `l_max_erpm` | -4,000 / 140,000 eRPM |
| Maximum field weakening current | `foc_fw_current_max` | 30 A |
| Battery | `si_battery_cells`, `si_battery_ah` | 13S, 24 Ah |
| Motor poles | `si_motor_poles` | 6 |

The firmware has its own limits on top: 15,800 eRPM and 40 A battery current by default (web UI, Settings).

## Check before using the file

- **Reverse speed:** the file is older than the reverse mode of the firmware (December 2025). Reverse runs at
  about 6,000 eRPM by default (38 % of 15,800), but the file limits backward speed to 4,000 eRPM. Compare it with the
  configuration on your VESC.
- **Your motor:** resistance, inductance, flux linkage and Hall table belong to one specific motor. With another motor,
  run the motor detection instead of loading this file.
- **Firmware version:** the file was saved before the update to VESC firmware 7.00. Check all limits after loading it and
  export the current configuration again.

VESC Tool without opening the scooter: [VESC bridge mode](../../docs/vesc_bridge.md).
