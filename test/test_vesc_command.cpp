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

void runVescCommandTests() {
  RUN_TEST(test_vesc_command_standstill_releases_motor);
  RUN_TEST(test_vesc_command_driving_uses_rpm);
  RUN_TEST(test_vesc_command_reverse_uses_rpm);
}
