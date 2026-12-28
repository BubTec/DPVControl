#include <unity.h>
#include "../src/vescCommand.h"

void test_vesc_command_standstill_releases_motor() {
  TEST_ASSERT_EQUAL(vesccmd::kReleaseCurrent, vesccmd::forTargetRpm(0.0f));
  TEST_ASSERT_EQUAL(vesccmd::kReleaseCurrent, vesccmd::forTargetRpm(-0.0f));
}

void test_vesc_command_driving_uses_rpm() {
  TEST_ASSERT_EQUAL(vesccmd::kRpm, vesccmd::forTargetRpm(1.0f));
  TEST_ASSERT_EQUAL(vesccmd::kRpm, vesccmd::forTargetRpm(5626.0f));
  TEST_ASSERT_EQUAL(vesccmd::kRpm, vesccmd::forTargetRpm(119.0f));  // last soft-stop step
}

void test_vesc_command_reverse_uses_rpm() {
  TEST_ASSERT_EQUAL(vesccmd::kRpm, vesccmd::forTargetRpm(-3000.0f));
}

void test_vesc_watchdog_releases_and_rejects_resumed_thrust() {
  vesccmd::TargetWatchdog target;
  TEST_ASSERT_TRUE(target.publish(5000, 100));
  TEST_ASSERT_EQUAL_FLOAT(5000, target.read(349));
  TEST_ASSERT_EQUAL(vesccmd::kReleaseCurrent, vesccmd::forTargetRpm(target.read(350)));
  TEST_ASSERT_EQUAL_FLOAT(0, target.read(500));
  TEST_ASSERT_FALSE(target.publish(5000, 501));
  TEST_ASSERT_EQUAL_FLOAT(0, target.read(502));
  TEST_ASSERT_TRUE(target.publish(0, 503));
  TEST_ASSERT_TRUE(target.publish(600, 800));
  TEST_ASSERT_EQUAL_FLOAT(600, target.read(801));
}

void test_vesc_watchdog_checks_expiry_before_overwriting_target() {
  vesccmd::TargetWatchdog target;
  TEST_ASSERT_TRUE(target.publish(-3000, 0));
  TEST_ASSERT_FALSE(target.publish(-3000, 250));
  TEST_ASSERT_EQUAL_FLOAT(0, target.read(251));
}

void test_vesc_watchdog_refreshes_constant_reverse_across_rollover() {
  vesccmd::TargetWatchdog target;
  TEST_ASSERT_TRUE(target.publish(-3000, UINT32_MAX - 200));
  TEST_ASSERT_TRUE(target.publish(-3000, UINT32_MAX - 99));
  TEST_ASSERT_EQUAL_FLOAT(-3000, target.read(149));
  TEST_ASSERT_EQUAL_FLOAT(0, target.read(150));
  TEST_ASSERT_FALSE(target.publish(0, 151));
}

void test_vesc_watchdog_idle_never_trips() {
  vesccmd::TargetWatchdog target;
  TEST_ASSERT_EQUAL_FLOAT(0, target.read(5000));
  TEST_ASSERT_TRUE(target.publish(1000, 5001));
  TEST_ASSERT_TRUE(target.publish(0, 5010));
  TEST_ASSERT_TRUE(target.publish(1000, 9000));
}

void runVescCommandTests() {
  RUN_TEST(test_vesc_command_standstill_releases_motor);
  RUN_TEST(test_vesc_command_driving_uses_rpm);
  RUN_TEST(test_vesc_command_reverse_uses_rpm);
  RUN_TEST(test_vesc_watchdog_releases_and_rejects_resumed_thrust);
  RUN_TEST(test_vesc_watchdog_checks_expiry_before_overwriting_target);
  RUN_TEST(test_vesc_watchdog_refreshes_constant_reverse_across_rollover);
  RUN_TEST(test_vesc_watchdog_idle_never_trips);
}
