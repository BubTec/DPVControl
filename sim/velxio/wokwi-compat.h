// Wokwi chip API on top of the Velxio chip API (velxio-chip.h).
//
// make_project.py inlines this file in place of #include "wokwi-api.h", so the custom chips in
// sim/chips/ run unchanged in a self-hosted Velxio. Covers only the calls these chips use.

#include "velxio-chip.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#pragma clang diagnostic ignored "-Wunused-function"

#define LOW 0
#define HIGH 1
#define INPUT VX_INPUT
#define OUTPUT VX_OUTPUT
#define INPUT_PULLUP VX_INPUT_PULLUP
#define INPUT_PULLDOWN VX_INPUT_PULLDOWN
#define ANALOG VX_ANALOG
#define OUTPUT_LOW VX_OUTPUT_LOW
#define OUTPUT_HIGH VX_OUTPUT_HIGH
#define RISING VX_EDGE_RISING
#define FALLING VX_EDGE_FALLING
#define BOTH VX_EDGE_BOTH

typedef vx_pin pin_t;
#define NO_PIN ((pin_t)-1)
typedef int32_t uart_dev_t;
typedef int32_t timer_t;
typedef int32_t buffer_t;

typedef struct {
  void *user_data;
  uint32_t edge;
  void (*pin_change)(void *user_data, pin_t pin, uint32_t value);
} pin_watch_config_t;

typedef struct {
  void *user_data;
  pin_t rx;
  pin_t tx;
  uint32_t baud_rate;
  void (*rx_data)(void *user_data, uint8_t byte);
  void (*write_done)(void *user_data);
  uint32_t reserved[8];
} uart_config_t;

typedef struct {
  void *user_data;
  void (*callback)(void *user_data);
  uint32_t reserved[8];
} timer_config_t;

void chip_init(void);

void chip_setup(void) { chip_init(); }

static pin_t pin_init(const char *name, uint32_t mode) {
  return vx_pin_register(name, (vx_pin_mode)mode);
}
static uint32_t pin_read(pin_t pin) { return (uint32_t)vx_pin_read(pin); }
static void pin_write(pin_t pin, uint32_t value) { vx_pin_write(pin, (int)value); }
static void pin_mode(pin_t pin, uint32_t mode) { vx_pin_set_mode(pin, (vx_pin_mode)mode); }

// WebAssembly checks function signatures on indirect calls, so the Wokwi callback
// (uint32_t value) is called through a trampoline with the Velxio signature (int value).
typedef struct {
  void *user_data;
  void (*pin_change)(void *user_data, pin_t pin, uint32_t value);
} compat_watch_t;

static void compat_on_pin(void *user_data, vx_pin pin, int value) {
  compat_watch_t *w = (compat_watch_t *)user_data;
  w->pin_change(w->user_data, pin, (uint32_t)value);
}

static bool pin_watch(pin_t pin, const pin_watch_config_t *config) {
  compat_watch_t *w = (compat_watch_t *)malloc(sizeof(compat_watch_t));
  w->user_data = config->user_data;
  w->pin_change = config->pin_change;
  vx_pin_watch(pin, (vx_edge)config->edge, compat_on_pin, w);
  return true;
}

static uint32_t attr_init(const char *name, uint32_t default_value) {
  return (uint32_t)vx_attr_register(name, (double)default_value);
}
static uint32_t attr_init_float(const char *name, float default_value) {
  return (uint32_t)vx_attr_register(name, (double)default_value);
}
static uint32_t attr_read(uint32_t attr) { return (uint32_t)vx_attr_read((vx_attr)attr); }
static float attr_read_float(uint32_t attr) { return (float)vx_attr_read((vx_attr)attr); }

static uart_dev_t uart_init(const uart_config_t *config) {
  vx_uart_config c = {0};
  c.rx = config->rx;
  c.tx = config->tx;
  c.baud_rate = config->baud_rate;
  c.on_rx_byte = config->rx_data;
  c.on_tx_done = config->write_done;
  c.user_data = config->user_data;
  return vx_uart_attach(&c);
}
static bool uart_write(uart_dev_t uart, uint8_t *buffer, uint32_t count) {
  return vx_uart_write(uart, buffer, count);
}

static timer_t timer_init(const timer_config_t *config) {
  return vx_timer_create(config->callback, config->user_data);
}
static void timer_start(timer_t timer, uint32_t micros, bool repeat) {
  vx_timer_start(timer, (uint64_t)micros * 1000u, repeat);
}
static void timer_stop(timer_t timer) { vx_timer_stop(timer); }

static double get_sim_nanos_d(void) { return (double)vx_sim_now_nanos(); }
static uint64_t get_sim_nanos(void) { return vx_sim_now_nanos(); }

static buffer_t framebuffer_init(uint32_t *width, uint32_t *height) {
  return vx_framebuffer_init(width, height);
}
static void buffer_write(buffer_t buffer, uint32_t offset, void *data, uint32_t len) {
  vx_buffer_write(buffer, offset, data, len);
}
