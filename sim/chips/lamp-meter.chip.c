// Wokwi custom chip: shows the lamp PWM duty cycle (simulation helper, no real counterpart).
//
// IN watches the lamp GPIO. The duty cycle is measured over complete PWM periods and shown as
// percent, as 8-bit PWM value (x/255, like ledcWrite) and as a bar. Without edges the line is
// constant, so the display shows 0 % or 100 % depending on the level.

#include "wokwi-api.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define WIDTH 84
#define HEIGHT 48
#define REFRESH_US 50000

#define COLOR_BG 0xFF101010u
#define COLOR_TEXT 0xFFFFFFFFu
#define COLOR_DIM 0xFF909090u
#define COLOR_FRAME 0xFF606060u

typedef struct {
  pin_t in;
  buffer_t fb;
  uint32_t pixels[WIDTH * HEIGHT];

  uint64_t last_rise_ns;
  uint64_t last_fall_ns;
  bool have_rise;
  bool have_fall;
  uint64_t high_sum_ns;
  uint64_t period_sum_ns;
  uint32_t edges;

  int shown_permille;
} chip_state_t;

// 5x7 glyphs, one byte per row, bit 4 = leftmost column.
static const uint8_t GLYPH_DIGITS[10][7] = {
    {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}, {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E},
    {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}, {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E},
    {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}, {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E},
    {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}, {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08},
    {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}, {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C},
};
static const uint8_t GLYPH_PERCENT[7] = {0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03};
static const uint8_t GLYPH_SLASH[7] = {0x00, 0x01, 0x02, 0x04, 0x08, 0x10, 0x00};

static const uint8_t *glyph_for(char c) {
  if (c >= '0' && c <= '9') return GLYPH_DIGITS[c - '0'];
  if (c == '%') return GLYPH_PERCENT;
  if (c == '/') return GLYPH_SLASH;
  return NULL;
}

static void fill_rect(chip_state_t *chip, int x, int y, int w, int h, uint32_t color) {
  for (int yy = y; yy < y + h; yy++) {
    if (yy < 0 || yy >= HEIGHT) continue;
    for (int xx = x; xx < x + w; xx++) {
      if (xx < 0 || xx >= WIDTH) continue;
      chip->pixels[yy * WIDTH + xx] = color;
    }
  }
}

static int text_width(const char *text, int scale) {
  int n = (int)strlen(text);
  return n > 0 ? n * 6 * scale - scale : 0;
}

static void draw_text(chip_state_t *chip, const char *text, int x, int y, int scale,
                      uint32_t color) {
  for (const char *p = text; *p; p++, x += 6 * scale) {
    const uint8_t *g = glyph_for(*p);
    if (!g) continue;
    for (int row = 0; row < 7; row++) {
      for (int col = 0; col < 5; col++) {
        if (g[row] & (0x10 >> col)) {
          fill_rect(chip, x + col * scale, y + row * scale, scale, scale, color);
        }
      }
    }
  }
}

static void format_uint(char *out, unsigned value, const char *suffix) {
  char tmp[8];
  int n = 0;
  do {
    tmp[n++] = (char)('0' + value % 10);
    value /= 10;
  } while (value && n < 7);
  int i = 0;
  while (n) out[i++] = tmp[--n];
  while (*suffix) out[i++] = *suffix++;
  out[i] = '\0';
}

static void render(chip_state_t *chip, int permille) {
  fill_rect(chip, 0, 0, WIDTH, HEIGHT, COLOR_BG);

  char line[16];
  format_uint(line, (unsigned)((permille + 5) / 10), "%");
  draw_text(chip, line, (WIDTH - text_width(line, 3)) / 2, 2, 3, COLOR_TEXT);

  format_uint(line, (unsigned)((permille * 255 + 500) / 1000), "/255");
  draw_text(chip, line, (WIDTH - text_width(line, 1)) / 2, 27, 1, COLOR_DIM);

  // Bar with a warm white fill whose brightness follows the duty cycle.
  const int bx = 3, by = 38, bw = WIDTH - 6, bh = 8;
  fill_rect(chip, bx, by, bw, bh, COLOR_FRAME);
  fill_rect(chip, bx + 1, by + 1, bw - 2, bh - 2, 0xFF000000u);
  int fill = ((bw - 2) * permille + 500) / 1000;
  uint32_t level = 80 + (uint32_t)(175 * permille / 1000);
  uint32_t blue = level * 3 / 4;
  uint32_t color = 0xFF000000u | (blue << 16) | (level << 8) | level;
  fill_rect(chip, bx + 1, by + 1, fill, bh - 2, color);

  buffer_write(chip->fb, 0, chip->pixels, sizeof(chip->pixels));
}

static void on_edge(void *user_data, pin_t pin, uint32_t value) {
  (void)pin;
  chip_state_t *chip = (chip_state_t *)user_data;
  uint64_t now = get_sim_nanos();
  chip->edges++;
  if (value == HIGH) {
    if (chip->have_rise && chip->have_fall && chip->last_fall_ns > chip->last_rise_ns) {
      chip->high_sum_ns += chip->last_fall_ns - chip->last_rise_ns;
      chip->period_sum_ns += now - chip->last_rise_ns;
    }
    chip->last_rise_ns = now;
    chip->have_rise = true;
  } else {
    chip->last_fall_ns = now;
    chip->have_fall = true;
  }
}

static void on_refresh(void *user_data) {
  chip_state_t *chip = (chip_state_t *)user_data;
  int permille;
  if (chip->period_sum_ns > 0) {
    permille = (int)((chip->high_sum_ns * 1000 + chip->period_sum_ns / 2) / chip->period_sum_ns);
  } else if (chip->edges == 0) {
    permille = pin_read(chip->in) == HIGH ? 1000 : 0;
  } else {
    permille = chip->shown_permille;  // Edges, but no complete period yet.
  }
  chip->high_sum_ns = 0;
  chip->period_sum_ns = 0;
  chip->edges = 0;

  if (permille != chip->shown_permille) {
    chip->shown_permille = permille;
    render(chip, permille);
  }
}

void chip_init(void) {
  chip_state_t *chip = (chip_state_t *)calloc(1, sizeof(chip_state_t));
  chip->in = pin_init("IN", INPUT);

  uint32_t width = 0;
  uint32_t height = 0;
  chip->fb = framebuffer_init(&width, &height);

  const pin_watch_config_t watch = {
      .user_data = chip,
      .edge = BOTH,
      .pin_change = on_edge,
  };
  pin_watch(chip->in, &watch);

  const timer_config_t timer = {
      .user_data = chip,
      .callback = on_refresh,
  };
  timer_start(timer_init(&timer), REFRESH_US, true);

  chip->shown_permille = 0;
  render(chip, 0);
}
