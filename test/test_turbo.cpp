#include <unity.h>
#include "../src/turboLogic.h"

static const int kSteps = 10;
static const double kMin = 0.38;

void test_turbo_full_speed_without_overload() {
  TEST_ASSERT_EQUAL_FLOAT(1.0, turbolimit::targetSpeed(0, kSteps, kMin));
  TEST_ASSERT_EQUAL_INT(kSteps, turbolimit::limitStep(0, kSteps));
}

void test_turbo_overload_limits_to_lower_steps() {
  // Session 0027: 46 A in turbo with a 40 A limit. Each timeout limits the turbo by one step.
  int reduction = turbolimit::reduce(0, kSteps);
  TEST_ASSERT_EQUAL_INT(9, turbolimit::limitStep(reduction, kSteps));
  // Same speed as normal step 9
  double step9 = kMin + (9.0 - 1) / (kSteps - 1) * (1 - kMin);
  TEST_ASSERT_EQUAL_FLOAT(step9, turbolimit::targetSpeed(reduction, kSteps, kMin));
  reduction = turbolimit::reduce(reduction, kSteps);
  TEST_ASSERT_EQUAL_INT(8, turbolimit::limitStep(reduction, kSteps));
  TEST_ASSERT_TRUE(turbolimit::targetSpeed(reduction, kSteps, kMin) < step9);
}

void test_turbo_limit_never_below_step_one() {
  int reduction = 0;
  for (int i = 0; i < 30; i++) {
    reduction = turbolimit::reduce(reduction, kSteps);
  }
  TEST_ASSERT_EQUAL_INT(1, turbolimit::limitStep(reduction, kSteps));
  TEST_ASSERT_EQUAL_INT(kSteps - 1, reduction);
  TEST_ASSERT_EQUAL_FLOAT(kMin, turbolimit::targetSpeed(reduction, kSteps, kMin));
}

void test_turbo_single_step_setting_is_safe() {
  TEST_ASSERT_EQUAL_FLOAT(1.0, turbolimit::targetSpeed(3, 1, kMin));  // No division by zero
  TEST_ASSERT_EQUAL_INT(1, turbolimit::limitStep(3, 1));
}

void runTurboTests() {
  RUN_TEST(test_turbo_full_speed_without_overload);
  RUN_TEST(test_turbo_overload_limits_to_lower_steps);
  RUN_TEST(test_turbo_limit_never_below_step_one);
  RUN_TEST(test_turbo_single_step_setting_is_safe);
}
