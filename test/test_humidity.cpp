#include <unity.h>
#include <math.h>
#include "../src/humidityLogic.h"

using humidity::Warning;

static const int kWarn = 70;
static const uint32_t kDelay = 300000;
static const uint32_t kStart = humidity::kStartupIgnoreMs;
static const uint32_t kStep = 30000;  // DHT interval

// Feeds the same value every 30 s from `from` for `durationMs`, returns the time after the last
static uint32_t feed(Warning& w, uint32_t from, uint32_t durationMs, float value) {
  uint32_t t = from;
  for (; t <= from + durationMs; t += kStep) {
    w.update(t, value, true, kWarn, kDelay);
  }
  return t;
}

void test_humidity_normal_ride_never_warns() {
  // Range of all logged rides: 34.6-55.1 %RH, including the condensation dip in session 0026
  Warning w;
  const float ride[] = {45.6, 46.1, 46.6, 36.1, 35.2, 35.1, 37.5, 38.2, 46.3, 48.8, 52.1, 55.1};
  uint32_t t = 0;
  for (int round = 0; round < 20; round++) {
    for (float v : ride) {
      w.update(t, v, true, kWarn, kDelay);
      TEST_ASSERT_FALSE(w.active());
      t += kStep;
    }
  }
}

void test_humidity_warns_after_delay() {
  Warning w;
  feed(w, kStart, 0, 55.0);
  w.update(kStart + kStep, 72.0, true, kWarn, kDelay);
  TEST_ASSERT_FALSE(w.active());
  w.update(kStart + kStep + kDelay - 1, 72.0, true, kWarn, kDelay);
  TEST_ASSERT_FALSE(w.active());
  w.update(kStart + kStep + kDelay, 72.0, true, kWarn, kDelay);
  TEST_ASSERT_TRUE(w.active());
}

void test_humidity_works_across_millis_overflow() {
  // After 49.7 days millis() wraps to 0: no new 3 min startup pause
  Warning w;
  const uint32_t beforeWrap = 0xFFFFFFFFUL - 200000UL + 1;  // Wraps 200 s later
  w.update(kStart, 55.0, true, kWarn, kDelay);
  w.update(beforeWrap, 72.0, true, kWarn, kDelay);
  uint32_t t = beforeWrap;
  for (int i = 0; i < 11; i++) {
    t += kStep;
    w.update(t, 72.0, true, kWarn, kDelay);
  }
  TEST_ASSERT_TRUE(t < kStart);
  TEST_ASSERT_TRUE(w.active());
}

void test_humidity_short_peak_does_not_warn() {
  Warning w;
  uint32_t t = feed(w, kStart, 0, 60.0);
  t = feed(w, t, 4 * kStep, 75.0);  // 2 minutes above 70 %
  TEST_ASSERT_FALSE(w.active());
  feed(w, t, 0, 65.0);
  t = feed(w, t + kStep, kDelay, 75.0);  // Timer restarted after the dip
  TEST_ASSERT_TRUE(w.active());
}

void test_humidity_ignored_during_startup() {
  Warning w;
  feed(w, 0, kStart - kStep, 90.0);
  TEST_ASSERT_FALSE(w.active());
  feed(w, kStart, kDelay, 90.0);
  TEST_ASSERT_TRUE(w.active());
}

void test_humidity_hysteresis_and_clear_delay() {
  Warning w;
  uint32_t t = feed(w, kStart, kDelay, 80.0);
  TEST_ASSERT_TRUE(w.active());
  t = feed(w, t, kDelay, 65.0);  // Below 70 but above 62: stays on
  TEST_ASSERT_TRUE(w.active());
  w.update(t, 60.0, true, kWarn, kDelay);
  TEST_ASSERT_TRUE(w.active());
  w.update(t + kDelay - 1, 60.0, true, kWarn, kDelay);
  TEST_ASSERT_TRUE(w.active());
  w.update(t + kDelay, 60.0, true, kWarn, kDelay);
  TEST_ASSERT_FALSE(w.active());
}

void test_humidity_invalid_readings_are_ignored() {
  Warning w;
  uint32_t t = feed(w, kStart, 0, 72.0);
  w.update(t, NAN, true, kWarn, kDelay);
  w.update(t + kStep, 0.0, false, kWarn, kDelay);
  w.update(t + 2 * kStep, 120.0, true, kWarn, kDelay);
  w.update(kStart + kDelay, 72.0, true, kWarn, kDelay);
  TEST_ASSERT_TRUE(w.active());  // Timer kept running across failed readings
}

void test_humidity_single_glitch_is_ignored() {
  Warning w;
  uint32_t t = feed(w, kStart, 0, 45.0);
  w.update(t, 99.0, true, kWarn, kDelay);  // Glitch
  t += kStep;
  t = feed(w, t, kDelay * 2, 45.0);
  TEST_ASSERT_FALSE(w.active());
}

void test_humidity_confirmed_jump_is_accepted() {
  // Water in the tail: the humidity jumps and stays high
  Warning w;
  uint32_t t = feed(w, kStart, 0, 45.0);
  w.update(t, 95.0, true, kWarn, kDelay);          // Not yet confirmed
  w.update(t + kStep, 95.0, true, kWarn, kDelay);  // Confirmed: timer starts here
  w.update(t + kDelay, 95.0, true, kWarn, kDelay);
  TEST_ASSERT_FALSE(w.active());
  w.update(t + kStep + kDelay, 95.0, true, kWarn, kDelay);
  TEST_ASSERT_TRUE(w.active());
}

void test_humidity_disabled_with_zero() {
  Warning w;
  for (uint32_t t = kStart; t < kStart + 2 * kDelay; t += kStep) {
    w.update(t, 95.0, true, 0, kDelay);
  }
  TEST_ASSERT_FALSE(w.active());
}

void test_humidity_settings_ranges() {
  TEST_ASSERT_TRUE(humidity::isValidWarnPercent(0));
  TEST_ASSERT_TRUE(humidity::isValidWarnPercent(humidity::kDefaultWarnPercent));
  TEST_ASSERT_TRUE(humidity::isValidWarnPercent(50));
  TEST_ASSERT_TRUE(humidity::isValidWarnPercent(95));
  TEST_ASSERT_FALSE(humidity::isValidWarnPercent(49));
  TEST_ASSERT_FALSE(humidity::isValidWarnPercent(96));
  TEST_ASSERT_FALSE(humidity::isValidWarnPercent(-1));
  TEST_ASSERT_TRUE(humidity::isValidDelaySeconds(humidity::kDefaultDelaySeconds));
  TEST_ASSERT_FALSE(humidity::isValidDelaySeconds(59));
  TEST_ASSERT_FALSE(humidity::isValidDelaySeconds(1801));
}

void test_humidity_blink_phase() {
  TEST_ASSERT_TRUE(humidity::blinkOn(0));
  TEST_ASSERT_TRUE(humidity::blinkOn(499));
  TEST_ASSERT_FALSE(humidity::blinkOn(500));
  TEST_ASSERT_TRUE(humidity::blinkOn(1000));
}

void runHumidityTests() {
  RUN_TEST(test_humidity_normal_ride_never_warns);
  RUN_TEST(test_humidity_warns_after_delay);
  RUN_TEST(test_humidity_works_across_millis_overflow);
  RUN_TEST(test_humidity_short_peak_does_not_warn);
  RUN_TEST(test_humidity_ignored_during_startup);
  RUN_TEST(test_humidity_hysteresis_and_clear_delay);
  RUN_TEST(test_humidity_invalid_readings_are_ignored);
  RUN_TEST(test_humidity_single_glitch_is_ignored);
  RUN_TEST(test_humidity_confirmed_jump_is_accepted);
  RUN_TEST(test_humidity_disabled_with_zero);
  RUN_TEST(test_humidity_settings_ranges);
  RUN_TEST(test_humidity_blink_phase);
}
