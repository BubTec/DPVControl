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

void runBatteryTests() {
  RUN_TEST(test_battery_history_empty_average_is_zero);
  RUN_TEST(test_battery_history_ignores_empty_slots);
  RUN_TEST(test_battery_history_wraps_without_overflow);
  RUN_TEST(test_battery_history_clear_resets);
  RUN_TEST(test_battery_soc_limits);
  RUN_TEST(test_battery_soc_table_points_and_interpolation);
}
