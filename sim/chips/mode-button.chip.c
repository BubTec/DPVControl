// Wokwi custom chip: one button per DPV mode for the simulation.
//
// Pressing IN plays a lever click pattern on OUT1 (left lever) and OUT2 (right lever), the same
// way a rider would press the levers. The pattern is selected with the attribute "mode":
//   0 wake up (right 2x), 1 lamp (right 3x), 2 speed up (right 2x), 3 speed down (left 2x),
//   4 flash (left 3x), 5 battery info (left 4x), 6 reverse (both 4x), 7 turbo (both 2x, hold)
// Open drain like both-levers: a line is pulled LOW while a click is active, otherwise it is high
// impedance, so the normal lever buttons keep working. A running pattern ignores further presses.
// Turbo keeps the levers pressed as long as IN is held.

#include "wokwi-api.h"
#include <stdlib.h>

#define LEVER_LEFT 1
#define LEVER_RIGHT 2
#define LEVER_BOTH 3

#define PRESS_US 100000  // Lever held down per click
#define GAP_US 150000    // Lever released between clicks

typedef struct {
  uint8_t levers;
  uint8_t clicks;
  uint8_t hold;  // 1: the levers stay pressed after the clicks while IN is held
} pattern_t;

static const pattern_t PATTERNS[] = {
    {LEVER_RIGHT, 2, 0}, {LEVER_RIGHT, 3, 0}, {LEVER_RIGHT, 2, 0}, {LEVER_LEFT, 2, 0},
    {LEVER_LEFT, 3, 0},  {LEVER_LEFT, 4, 0},  {LEVER_BOTH, 4, 0},  {LEVER_BOTH, 2, 1},
};
#define PATTERN_COUNT ((uint32_t)(sizeof(PATTERNS) / sizeof(PATTERNS[0])))

typedef struct {
  pin_t in;
  pin_t out1;
  pin_t out2;
  timer_t timer;
  pattern_t pattern;
  uint32_t step;
  bool running;
  bool in_pressed;
} chip_state_t;

static void set_levers(chip_state_t *chip, uint8_t levers) {
  pin_mode(chip->out1, (levers & LEVER_LEFT) ? OUTPUT_LOW : INPUT);
  pin_mode(chip->out2, (levers & LEVER_RIGHT) ? OUTPUT_LOW : INPUT);
}

static void finish(chip_state_t *chip) {
  set_levers(chip, 0);
  chip->running = false;
}

static uint32_t click_steps(const pattern_t *p) {
  return (uint32_t)p->clicks * 2;  // one press and one release per click
}

static void run_step(chip_state_t *chip) {
  const pattern_t *p = &chip->pattern;
  if (chip->step < click_steps(p)) {
    bool pressed = chip->step % 2 == 0;
    set_levers(chip, pressed ? p->levers : 0);
    timer_start(chip->timer, pressed ? PRESS_US : GAP_US, false);
  } else if (p->hold && chip->in_pressed) {
    set_levers(chip, p->levers);
  } else {
    finish(chip);
  }
}

static void on_timer(void *user_data) {
  chip_state_t *chip = (chip_state_t *)user_data;
  chip->step++;
  run_step(chip);
}

static void on_in_change(void *user_data, pin_t pin, uint32_t value) {
  (void)pin;
  chip_state_t *chip = (chip_state_t *)user_data;
  chip->in_pressed = value == LOW;
  if (chip->in_pressed) {
    if (!chip->running) {
      chip->running = true;
      chip->step = 0;
      run_step(chip);
    }
  } else if (chip->running && chip->pattern.hold && chip->step >= click_steps(&chip->pattern)) {
    finish(chip);
  }
}

void chip_init(void) {
  chip_state_t *chip = (chip_state_t *)calloc(1, sizeof(chip_state_t));
  uint32_t mode = attr_read(attr_init("mode", 0));
  if (mode >= PATTERN_COUNT) {
    mode = 0;
  }
  chip->pattern = PATTERNS[mode];

  chip->in = pin_init("IN", INPUT_PULLUP);
  chip->out1 = pin_init("OUT1", INPUT);
  chip->out2 = pin_init("OUT2", INPUT);

  const timer_config_t timer_config = {
      .user_data = chip,
      .callback = on_timer,
  };
  chip->timer = timer_init(&timer_config);

  const pin_watch_config_t watch = {
      .user_data = chip,
      .edge = BOTH,
      .pin_change = on_in_change,
  };
  pin_watch(chip->in, &watch);
  chip->in_pressed = pin_read(chip->in) == LOW;
  set_levers(chip, 0);
}
