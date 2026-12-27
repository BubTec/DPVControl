// Wokwi custom chip: presses both levers at once (simulation helper, no real counterpart).
//
// IN has a pull-up; connect a push button from IN to GND. While IN is LOW, OUT1 and OUT2 pull
// their lines LOW (open drain); otherwise they are high impedance, so the normal lever buttons
// keep working.

#include "wokwi-api.h"
#include <stdlib.h>

typedef struct {
  pin_t in;
  pin_t out1;
  pin_t out2;
} chip_state_t;

static void apply(chip_state_t *chip, uint32_t value) {
  uint32_t mode = value == LOW ? OUTPUT_LOW : INPUT;
  pin_mode(chip->out1, mode);
  pin_mode(chip->out2, mode);
}

static void on_in_change(void *user_data, pin_t pin, uint32_t value) {
  (void)pin;
  apply((chip_state_t *)user_data, value);
}

void chip_init(void) {
  chip_state_t *chip = (chip_state_t *)calloc(1, sizeof(chip_state_t));
  chip->in = pin_init("IN", INPUT_PULLUP);
  chip->out1 = pin_init("OUT1", INPUT);
  chip->out2 = pin_init("OUT2", INPUT);

  const pin_watch_config_t watch = {
      .user_data = chip,
      .edge = BOTH,
      .pin_change = on_in_change,
  };
  pin_watch(chip->in, &watch);
  apply(chip, pin_read(chip->in));
}
