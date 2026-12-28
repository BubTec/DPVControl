// Wokwi custom chip: minimal VESC motor controller for the DPVControl simulation.
//
// Speaks the VESC UART protocol used by the VescUart library (short frames only):
//   0x02 <len> <payload...> <crc16 hi> <crc16 lo> 0x03
// Handles:
//   COMM_SET_RPM (8)    -> stores the commanded eRPM
//   COMM_GET_VALUES (4) -> replies with simulated telemetry
// Everything else is ignored. Values can be changed live via the chip controls.
// responding = 0 drops the telemetry replies (broken UART link).
//
// STEP/DIR drive an A4988 + stepper motor in the diagram to visualize the motor: the step rate
// follows the simulated rpm (motorStepsPerSec at maxRpm), DIR follows its sign.

#include "wokwi-api.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define COMM_GET_VALUES 4
#define COMM_SET_RPM 8
#define MAX_PAYLOAD 64
#define STEP_TICK_US 500  // One STEP edge per tick: at most 1000 steps/s

typedef enum { WAIT_START, READ_LEN, READ_PAYLOAD, READ_CRC_HI, READ_CRC_LO, READ_END } rx_state_t;

typedef struct {
  uart_dev_t uart;
  rx_state_t state;
  uint8_t len;
  uint8_t pos;
  uint8_t payload[MAX_PAYLOAD];
  uint16_t crc;

  uint32_t attr_voltage;
  uint32_t attr_load;
  uint32_t attr_max_current;
  uint32_t attr_max_rpm;
  uint32_t attr_temp_mosfet;
  uint32_t attr_temp_motor;
  uint32_t attr_fault;
  uint32_t attr_steps_per_sec;
  uint32_t attr_responding;

  pin_t step;
  pin_t dir;
  bool step_high;
  double step_phase;
  double last_step_ns;

  float target_rpm;
  float rpm;
  float amp_hours;
  float watt_hours;
  double tachometer;
  double last_update_ns;

  uint8_t tx[128];
} chip_state_t;

static uint16_t crc16(const uint8_t *buf, uint32_t len) {
  // CRC-16/XMODEM (poly 0x1021, init 0), same as the VESC firmware.
  uint16_t crc = 0;
  for (uint32_t i = 0; i < len; i++) {
    crc ^= (uint16_t)buf[i] << 8;
    for (int b = 0; b < 8; b++) {
      crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
    }
  }
  return crc;
}

static void put_int16(uint8_t *buf, int *index, int16_t value) {
  buf[(*index)++] = (uint8_t)(value >> 8);
  buf[(*index)++] = (uint8_t)value;
}

static void put_int32(uint8_t *buf, int *index, int32_t value) {
  buf[(*index)++] = (uint8_t)(value >> 24);
  buf[(*index)++] = (uint8_t)(value >> 16);
  buf[(*index)++] = (uint8_t)(value >> 8);
  buf[(*index)++] = (uint8_t)value;
}

static int32_t get_int32(const uint8_t *buf) {
  return (int32_t)(((uint32_t)buf[0] << 24) | ((uint32_t)buf[1] << 16) | ((uint32_t)buf[2] << 8) |
                   (uint32_t)buf[3]);
}

static float input_current(chip_state_t *chip) {
  // Propeller load: power grows roughly with the cube of the speed.
  float max_rpm = attr_read_float(chip->attr_max_rpm);
  if (max_rpm < 1.0f) {
    return 0.0f;
  }
  float ratio = chip->rpm / max_rpm;
  if (ratio < 0) {
    ratio = -ratio;
  }
  return attr_read_float(chip->attr_max_current) * ratio * ratio * ratio;
}

static void update_motor(chip_state_t *chip) {
  double now = get_sim_nanos_d();
  double dt = (now - chip->last_update_ns) / 1e9;
  chip->last_update_ns = now;
  if (dt <= 0) {
    return;
  }

  // The motor reaches loadPercent of the commanded speed. 0 % simulates a jammed propeller.
  float load = attr_read_float(chip->attr_load) / 100.0f;
  float goal = chip->target_rpm * load;
  float alpha = (float)(dt / 0.05);  // ~50 ms time constant, like the VESC speed PID
  if (alpha > 1.0f) {
    alpha = 1.0f;
  }
  chip->rpm += (goal - chip->rpm) * alpha;

  float current = input_current(chip);
  float voltage = attr_read_float(chip->attr_voltage);
  chip->amp_hours += current * (float)(dt / 3600.0);
  chip->watt_hours += current * voltage * (float)(dt / 3600.0);
  chip->tachometer += chip->rpm / 60.0 * dt * 6.0;  // 6 tacho steps per electrical revolution
}

static void send_values(chip_state_t *chip) {
  update_motor(chip);

  float current = input_current(chip);
  float max_rpm = attr_read_float(chip->attr_max_rpm);
  float duty = max_rpm > 1.0f ? chip->rpm / max_rpm : 0.0f;

  uint8_t payload[MAX_PAYLOAD];
  int i = 0;
  payload[i++] = COMM_GET_VALUES;
  put_int16(payload, &i, (int16_t)(attr_read_float(chip->attr_temp_mosfet) * 10.0f));
  put_int16(payload, &i, (int16_t)(attr_read_float(chip->attr_temp_motor) * 10.0f));
  put_int32(payload, &i, (int32_t)(current * 1.2f * 100.0f));  // avgMotorCurrent
  put_int32(payload, &i, (int32_t)(current * 100.0f));         // avgInputCurrent
  put_int32(payload, &i, 0);                                   // avg id
  put_int32(payload, &i, 0);                                   // avg iq
  put_int16(payload, &i, (int16_t)(duty * 1000.0f));
  put_int32(payload, &i, (int32_t)chip->rpm);
  put_int16(payload, &i, (int16_t)(attr_read_float(chip->attr_voltage) * 10.0f));
  put_int32(payload, &i, (int32_t)(chip->amp_hours * 10000.0f));
  put_int32(payload, &i, 0);  // amp hours charged
  put_int32(payload, &i, (int32_t)(chip->watt_hours * 10000.0f));
  put_int32(payload, &i, 0);  // watt hours charged
  put_int32(payload, &i, (int32_t)chip->tachometer);
  put_int32(payload, &i, (int32_t)(chip->tachometer < 0 ? -chip->tachometer : chip->tachometer));
  payload[i++] = (uint8_t)attr_read(chip->attr_fault);
  put_int32(payload, &i, 0);  // pid pos
  payload[i++] = 0;           // controller id

  uint16_t crc = crc16(payload, (uint32_t)i);
  int n = 0;
  chip->tx[n++] = 0x02;
  chip->tx[n++] = (uint8_t)i;
  memcpy(&chip->tx[n], payload, (size_t)i);
  n += i;
  chip->tx[n++] = (uint8_t)(crc >> 8);
  chip->tx[n++] = (uint8_t)crc;
  chip->tx[n++] = 0x03;
  uart_write(chip->uart, chip->tx, (uint32_t)n);
}

static void handle_packet(chip_state_t *chip) {
  if (chip->len == 0) {
    return;
  }
  switch (chip->payload[0]) {
    case COMM_SET_RPM:
      if (chip->len >= 5) {
        update_motor(chip);
        chip->target_rpm = (float)get_int32(&chip->payload[1]);
      }
      break;
    case COMM_GET_VALUES:
      if (attr_read(chip->attr_responding)) {  // 0 simulates a broken UART link
        send_values(chip);
      }
      break;
    default:
      break;
  }
}

static void on_step_tick(void *user_data) {
  chip_state_t *chip = (chip_state_t *)user_data;
  update_motor(chip);

  double now = get_sim_nanos_d();
  double dt = (now - chip->last_step_ns) / 1e9;
  chip->last_step_ns = now;

  float max_rpm = attr_read_float(chip->attr_max_rpm);
  float ratio = max_rpm > 1.0f ? chip->rpm / max_rpm : 0.0f;
  if (ratio < 0) {
    ratio = -ratio;
  }
  chip->step_phase += ratio * attr_read_float(chip->attr_steps_per_sec) * dt;

  if (chip->step_high) {
    pin_write(chip->step, LOW);
    chip->step_high = false;
  } else if (chip->step_phase >= 1.0) {
    chip->step_phase -= 1.0;
    if (chip->step_phase > 1.0) {
      chip->step_phase = 1.0;  // Capped at the maximum tick rate.
    }
    pin_write(chip->dir, chip->rpm >= 0 ? HIGH : LOW);
    pin_write(chip->step, HIGH);
    chip->step_high = true;
  }
}

static void on_rx(void *user_data, uint8_t byte) {
  chip_state_t *chip = (chip_state_t *)user_data;
  switch (chip->state) {
    case WAIT_START:
      if (byte == 0x02) {
        chip->state = READ_LEN;
      }
      break;
    case READ_LEN:
      if (byte == 0 || byte > MAX_PAYLOAD) {
        chip->state = WAIT_START;
      } else {
        chip->len = byte;
        chip->pos = 0;
        chip->state = READ_PAYLOAD;
      }
      break;
    case READ_PAYLOAD:
      chip->payload[chip->pos++] = byte;
      if (chip->pos >= chip->len) {
        chip->state = READ_CRC_HI;
      }
      break;
    case READ_CRC_HI:
      chip->crc = (uint16_t)(byte << 8);
      chip->state = READ_CRC_LO;
      break;
    case READ_CRC_LO:
      chip->crc |= byte;
      chip->state = READ_END;
      break;
    case READ_END:
      if (byte == 0x03 && chip->crc == crc16(chip->payload, chip->len)) {
        handle_packet(chip);
      }
      chip->state = WAIT_START;
      break;
  }
}

void chip_init(void) {
  chip_state_t *chip = (chip_state_t *)calloc(1, sizeof(chip_state_t));

  chip->attr_voltage = attr_init_float("voltage", 50.0f);
  chip->attr_load = attr_init_float("loadPercent", 100.0f);
  chip->attr_max_current = attr_init_float("maxCurrent", 30.0f);
  chip->attr_max_rpm = attr_init_float("maxRpm", 15800.0f);
  chip->attr_temp_mosfet = attr_init_float("tempMosfet", 25.0f);
  chip->attr_temp_motor = attr_init_float("tempMotor", 22.0f);
  chip->attr_fault = attr_init("faultCode", 0);
  chip->attr_responding = attr_init("responding", 1);
  chip->last_update_ns = get_sim_nanos_d();

  const uart_config_t uart_config = {
      .user_data = chip,
      .rx = pin_init("RX", INPUT),
      .tx = pin_init("TX", INPUT_PULLUP),
      .baud_rate = 115200,
      .rx_data = on_rx,
      .write_done = NULL,
  };
  chip->uart = uart_init(&uart_config);

  chip->attr_steps_per_sec = attr_init_float("motorStepsPerSec", 600.0f);
  chip->step = pin_init("STEP", OUTPUT_LOW);
  chip->dir = pin_init("DIR", OUTPUT_HIGH);
  chip->last_step_ns = get_sim_nanos_d();
  const timer_config_t step_timer = {
      .user_data = chip,
      .callback = on_step_tick,
  };
  timer_start(timer_init(&step_timer), STEP_TICK_US, true);
}
