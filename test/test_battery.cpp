#include <unity.h>
#include "../src/batteryLogic.h"

using battery::VoltageHistory;

// Guards placed around the buffer catch writes past its end.
struct GuardedHistory {
  float before = 1.0;
  VoltageHistory<4> history;
  float after = 1.0;
};

void test_battery_history_empty_average_is_zero() {
  VoltageHistory<4> history;
  TEST_ASSERT_EQUAL_FLOAT(0.0, history.average());
}

void test_battery_history_ignores_empty_slots() {
  VoltageHistory<4> history;
  history.record(50.0);
  history.record(52.0);
  TEST_ASSERT_EQUAL_FLOAT(51.0, history.average());
}

void test_battery_history_wraps_without_overflow() {
  GuardedHistory guarded;
  for (int i = 0; i < 9; i++) {
    guarded.history.record(40.0 + i);
    TEST_ASSERT_TRUE(guarded.history.index() >= 0 && guarded.history.index() < 4);
  }
  TEST_ASSERT_EQUAL_FLOAT(1.0, guarded.before);
  TEST_ASSERT_EQUAL_FLOAT(1.0, guarded.after);
  // Last four values: 45, 46, 47, 48
  TEST_ASSERT_EQUAL_FLOAT(46.5, guarded.history.average());
}

void test_battery_history_clear_resets() {
  VoltageHistory<4> history;
  history.record(50.0);
  history.clear();
  TEST_ASSERT_EQUAL_FLOAT(0.0, history.average());
  TEST_ASSERT_EQUAL_INT(0, history.index());
}

void test_battery_soc_limits() {
  TEST_ASSERT_EQUAL_INT(100, battery::stateOfCharge(13 * 4.20, 13));
  TEST_ASSERT_EQUAL_INT(0, battery::stateOfCharge(13 * 2.80, 13));
  TEST_ASSERT_EQUAL_INT(0, battery::stateOfCharge(48.0, 0));
}

void test_battery_soc_table_points_and_interpolation() {
  // Result is truncated, so a float exactly on a table point may land one percent lower
  TEST_ASSERT_INT_WITHIN(1, 58, battery::stateOfCharge(13 * 3.77, 13));
  TEST_ASSERT_INT_WITHIN(1, 20, battery::stateOfCharge(13 * 3.42, 13));
  // Halfway between 3.58 V (34 %) and 3.77 V (58 %)
  int soc = battery::stateOfCharge(13 * 3.675, 13);
  TEST_ASSERT_TRUE(soc >= 45 && soc <= 46);
}

void test_battery_level_starts_with_raw_value() {
  battery::LevelFilter filter;
  TEST_ASSERT_EQUAL_INT(96, filter.update(96, 0.0, 1000));
}

void test_battery_level_follows_drops_immediately() {
  battery::LevelFilter filter;
  filter.update(96, 0.0, 0);
  TEST_ASSERT_EQUAL_INT(83, filter.update(83, 9.0, 1000));  // Sag under load (session 0008)
  TEST_ASSERT_EQUAL_INT(10, filter.update(10, 30.0, 2000));
}

void test_battery_level_does_not_jump_up_after_release() {
  // Session 0008: 96 -> 83 under load, 90 a minute after releasing the throttle
  battery::LevelFilter filter;
  filter.update(96, 0.0, 0);
  filter.update(83, 9.0, 1000);
  TEST_ASSERT_EQUAL_INT(83, filter.update(90, 0.0, 2000));
  TEST_ASSERT_EQUAL_INT(83, filter.update(90, 0.0, 1000 + battery::kRiseIntervalMs - 1));
  TEST_ASSERT_EQUAL_INT(84, filter.update(90, 0.0, 1000 + battery::kRiseIntervalMs));
  TEST_ASSERT_EQUAL_INT(84, filter.update(90, 0.0, 1000 + battery::kRiseIntervalMs + 1000));
  TEST_ASSERT_EQUAL_INT(85, filter.update(90, 0.0, 1000 + 2 * battery::kRiseIntervalMs));
}

void test_battery_level_never_rises_under_load() {
  battery::LevelFilter filter;
  filter.update(50, 0.0, 0);
  filter.update(40, 10.0, 1000);
  for (uint32_t t = 2000; t < 600000; t += 1000) {
    TEST_ASSERT_EQUAL_INT(40, filter.update(60, 10.0, t));
  }
  // Rest must last a full interval after the load
  TEST_ASSERT_EQUAL_INT(40, filter.update(60, 0.5, 600000 + battery::kRiseIntervalMs - 1001));
  TEST_ASSERT_EQUAL_INT(41, filter.update(60, 0.5, 600000 + battery::kRiseIntervalMs));
}

void test_battery_level_never_above_raw() {
  battery::LevelFilter filter;
  int raw[] = {70, 72, 68, 75, 60, 61, 90, 30, 31, 32};
  float current[] = {0, 0, 12, 0, 25, 0, 0, 40, 0, 0};
  uint32_t t = 0;
  for (int i = 0; i < 10; i++) {
    for (int k = 0; k < 40; k++) {
      t += 1000;
      int shown = filter.update(raw[i], current[i], t);
      TEST_ASSERT_TRUE(shown <= raw[i]);
    }
  }
}

void test_battery_level_regen_counts_as_load() {
  battery::LevelFilter filter;
  filter.update(50, 0.0, 0);
  filter.update(45, 0.0, 1000);
  TEST_ASSERT_EQUAL_INT(45, filter.update(60, -3.0, 1000 + battery::kRiseIntervalMs));
}

void test_battery_history_empty_until_valid_voltage() {
  // updateBatteryLevel() skips the filter while empty, so it never starts at 0 %
  battery::VoltageHistory<60> history;
  TEST_ASSERT_TRUE(history.empty());
  history.record(0.0);
  TEST_ASSERT_TRUE(history.empty());
  history.record(51.2);
  TEST_ASSERT_FALSE(history.empty());
}

void test_battery_rest_voltage_removes_sag() {
  TEST_ASSERT_FLOAT_WITHIN(0.001, 51.2, battery::restVoltage(51.2, 0.0));
  TEST_ASSERT_FLOAT_WITHIN(0.001, 41.83 + 24.0 * battery::kLoadResistanceOhm,
                           battery::restVoltage(41.83, 24.0));
  // Regeneration lowers the estimate (safe side), implausible currents are ignored
  TEST_ASSERT_TRUE(battery::restVoltage(50.0, -5.0) < 50.0);
  TEST_ASSERT_FLOAT_WITHIN(0.001, 50.0, battery::restVoltage(50.0, 500.0));
}

void test_battery_sag_does_not_trigger_10_percent_alert() {
  // Session 0014: 24 A at 41.83 V showed 8 % and beeped the 10 % alert, rest voltage was 44.2 V
  TEST_ASSERT_TRUE(battery::stateOfCharge(41.83, 13) < 10);
  int corrected = battery::stateOfCharge(battery::restVoltage(41.83, 24.0), 13);
  TEST_ASSERT_TRUE(corrected > 10);
  // Still below the real rest value, never shown too high
  TEST_ASSERT_TRUE(corrected < battery::stateOfCharge(44.2, 13));
}

void test_battery_rest_voltage_under_corrects_measured_sag() {
  // Measured sag: 3.7 V at 46 A (session 0027), 2.6 V at 27 A (session 0014)
  TEST_ASSERT_TRUE(battery::restVoltage(50.0, 46.0) - 50.0 < 3.7f);
  TEST_ASSERT_TRUE(battery::restVoltage(42.0, 27.0) - 42.0 < 2.6f);
}

void runBatteryTests() {
  RUN_TEST(test_battery_rest_voltage_removes_sag);
  RUN_TEST(test_battery_sag_does_not_trigger_10_percent_alert);
  RUN_TEST(test_battery_rest_voltage_under_corrects_measured_sag);
  RUN_TEST(test_battery_history_empty_until_valid_voltage);
  RUN_TEST(test_battery_level_starts_with_raw_value);
  RUN_TEST(test_battery_level_follows_drops_immediately);
  RUN_TEST(test_battery_level_does_not_jump_up_after_release);
  RUN_TEST(test_battery_level_never_rises_under_load);
  RUN_TEST(test_battery_level_never_above_raw);
  RUN_TEST(test_battery_level_regen_counts_as_load);
  RUN_TEST(test_battery_history_empty_average_is_zero);
  RUN_TEST(test_battery_history_ignores_empty_slots);
  RUN_TEST(test_battery_history_wraps_without_overflow);
  RUN_TEST(test_battery_history_clear_resets);
  RUN_TEST(test_battery_soc_limits);
  RUN_TEST(test_battery_soc_table_points_and_interpolation);
}
