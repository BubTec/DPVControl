# Lever input circuit

Circuit for one control lever (reed switch, closed by a magnet). Build it twice, once per lever.
Replaces the former `Button_Schematics.vsdx`.

```text
   3.3 V (ESP32)
     |
    +++
    | |  R = 10 kOhm (pull-up)
    +++
     |
     +---------------+--------------> GPIO (ESP32)
     |               |
      \             ===  C (debounce)
       \  Reed       |
     |    switch     |
     +---------------+
     |
    GND
```

| Lever | GPIO | Constant in `src/constants.h` |
|---|---:|---|
| Left | 26 | `PIN_LEFT_BUTTON` |
| Right | 27 | `PIN_RIGHT_BUTTON` |

## How it works

| Lever | Reed switch | GPIO level | Firmware |
|---|---|---|---|
| Released | open | HIGH (3.3 V through R) | `DEPRESSED` |
| Pulled | closed | LOW (GND) | `PRESSED` |

- **The 10 kOhm resistor is required.** The firmware sets both pins to `INPUT` without the internal pull-up
  (`src/main.cpp`). Without the resistor the input floats and the motor could start by itself.
- **Use 3.3 V, not 5 V.** The ESP32 inputs are not 5 V tolerant.
- The capacitor is connected across the switch and filters contact bounce. The firmware also debounces
  clicks for 20 ms (`DEBOUNCE_TIME` in `src/button.cpp`).

## Open point

The original drawing has no value for the capacitor. Read it from the board and add it here. As a guide: 100 nF with
10 kOhm gives a time constant of 1 ms, well below the 20 ms of the firmware.

What the levers do is described in [Firmware logic](logic.md#lever-controls).
