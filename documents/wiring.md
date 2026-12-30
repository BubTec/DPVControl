# Wiring

Overview of the power and signal wiring. Replaces the former `Schaltplan.vsdx`.

> **Check against the real scooter before building from this page.** The GPIO assignment comes from the firmware
> (`src/constants.h`). The power wiring comes from the old drawing and was not measured on the device.
> Open points are listed [below](#open-points).

## Power

```mermaid
flowchart LR
    BAT["Battery<br/>48 V Li-ion, 13S"] -->|"+48 V"| FUSE["Main fuse"]
    FUSE -->|"+48 V"| RELAY["Relay contact"]
    SW["Main switch"] -.->|"switches the relay coil to GND"| RELAY
    RELAY -->|"+48 V switched"| VESC["VESC<br/>Mini FSESC6.7"]
    RELAY -->|"+48 V switched"| DRV["Lamp driver"]
    VESC ==>|"3 phases A, B, C"| MOTOR["Brushless motor"]
    MOTOR -.->|"Hall sensors"| VESC
    DRV -->|"constant current"| LED["Lamp LED"]
    VESC -->|"5 V"| ESP["ESP32"]
```

The negative side of the battery is the common ground (GND) of the VESC, lamp driver, ESP32, levers, leak sensors and
main switch.

## Signals

```mermaid
flowchart LR
    LL["Left lever"] -->|"GPIO 26"| ESP["ESP32"]
    RL["Right lever"] -->|"GPIO 27"| ESP
    LF["Leak sensor front"] -->|"GPIO 32"| ESP
    LB["Leak sensor back"] -->|"GPIO 33"| ESP
    DHT["DHT22"] -->|"GPIO 14"| ESP
    ESP -->|"GPIO 25, PWM"| DRV["Lamp driver"]
    ESP -->|"GPIO 12"| BAR["LED bar"]
    ESP -->|"GPIO 18"| BEEP["Beeper"]
    ESP <-->|"GPIO 22 and 23, UART"| VESC["VESC"]
```

| GPIO | Function | Direction | Connection |
|---:|---|---|---|
| 12 | LED bar data | Out | WS2812B strips, strip 1 first, then strip 2 |
| 13 | Power bank relay | - | Reserved, the firmware does not use this pin |
| 14 | DHT22 data | In/Out | Temperature and humidity inside the housing |
| 18 | Beeper | Out | HIGH = on |
| 22 | UART RX | In | VESC COMM connector, **TX** |
| 23 | UART TX | Out | VESC COMM connector, **RX** |
| 25 | Lamp | Out | Dimming input of the lamp driver, 960 Hz PWM by default |
| 26 | Left lever | In | Reed switch to GND, external 10 kOhm pull-up |
| 27 | Right lever | In | Reed switch to GND, external 10 kOhm pull-up |
| 32 | Leak sensor front | In | Contact to GND, internal pull-up, LOW = water |
| 33 | Leak sensor back | In | Contact to GND, internal pull-up, LOW = water |

Details: [lever circuit](button-schematic.md), [VESC connectors](VESC/README.md#connectors),
[ESP32 pinout](../ESP32.png).

GPIO 12 is a boot strapping pin of the ESP32. It must not be pulled HIGH while the ESP32 starts.

## Motor cables

The VESC drives the motor with three phase cables. Two further thin wires supply the Hall sensors and three carry
their signals. The colors are from the
[connection plan of the motor supplier](es16-206_brushless_anschlussplan.pdf):

| Motor cable | Colors |
|---|---|
| Phases (3 thick wires) | Green, blue, yellow |
| Hall sensors (5 thin wires) | Red, black (supply); yellow, blue, green (signals) |

That plan is for the original scooter controller, not for the VESC. With the VESC, run the motor detection in the
VESC Tool after connecting the cables; it finds the Hall sensor order and the direction can be changed there.

## Lamp

The folder contains the datasheet of the
[Mean Well NLDD-1050HW](de_Datenblatt_Meanwell_NLDD-1050HW_1050mA_Konstantstromquelle.pdf), a constant current driver
with a dimming input. Its values fit the rest of the system:

| Value | NLDD-1050HW | DPVControl |
|---|---|---|
| Input voltage | 10 to 56 V, 59 V maximum | 13S battery, 54.6 V when full |
| Output | 1050 mA, 6 to 52 V | |
| Dimming frequency | 100 to 1000 Hz | 960 Hz default |
| Dimming level | on above 2.5 V, off below 0.8 V | 3.3 V / 0 V |

| Wire (W version) | Connection |
|---|---|
| Red | +48 V switched |
| Black | GND. Never connect it to the LED (blue wire). |
| White | GPIO 25 |
| Yellow | LED + |
| Blue | LED - |

- An **open** dimming input means **on**. While the ESP32 resets, GPIO 25 does not drive the pin, so the lamp can
  light up briefly.
- The PWM frequency can be changed in the settings. Keep it at or below 1000 Hz for this driver.

The parts list contains an IRFZ44N MOSFET instead. It is not a logic-level type: 3.3 V from the ESP32 does not switch it
on fully, so it needs a gate driver.

## Corrections compared with the old drawing

| Old drawing | Now |
|---|---|
| PWM wire and +48 V on the same lamp terminal. Built like this, 48 V would destroy the ESP32. | Separate dimming input on the lamp driver |
| Motor with two wires on +48 V and GND | Three phases from the VESC, plus Hall sensors |
| Both leak sensors on one shared wire | One GPIO per sensor, as the firmware needs it |
| UART as a single line | RX and TX, crossed |
| Beeper, DHT22 and LED bar missing | Added |

## Open points

1. Which lamp driver is installed: the NLDD-1050HW or a MOSFET? The firmware estimates up to 3.9 A for the lamp in its
   overload protection (`getLedLampPower()` in `src/ledLamp.cpp`); one NLDD-1050HW takes 1.1 A at most.
2. Fuse rating and relay type.
3. Supply of the relay coil. The old drawing shows only the switched GND side.
4. Supply of the LED bar, beeper and DHT22.
5. Purpose of the adjustable voltage converter on the [board photo](../buildprocess/board.jpg).
