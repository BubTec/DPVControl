#include <unity.h>
#include "../src/reverseLogic.h"

void test_reverse_left_lever_backward_right_forward() {
  TEST_ASSERT_TRUE(reverselogic::requestedReverse(false, true, false));
  TEST_ASSERT_FALSE(reverselogic::requestedReverse(true, false, true));
}

void test_reverse_keeps_direction_without_single_lever() {
  TEST_ASSERT_TRUE(reverselogic::requestedReverse(true, false, false));
  TEST_ASSERT_FALSE(reverselogic::requestedReverse(false, false, false));
  TEST_ASSERT_TRUE(reverselogic::requestedReverse(true, true, true));
  TEST_ASSERT_FALSE(reverselogic::requestedReverse(false, true, true));
}

void test_reverse_direction_change_waits_for_standstill() {
  TEST_ASSERT_TRUE(reverselogic::mustStopFirst(true, false, 0.2, 0.2));
  TEST_ASSERT_TRUE(reverselogic::appliedReverse(true, false, 0.2, 0.2));  // Still backward
  TEST_ASSERT_FALSE(reverselogic::mustStopFirst(true, false, 0.0, 0.0));
  TEST_ASSERT_FALSE(reverselogic::appliedReverse(true, false, 0.0, 0.0));  // Now forward
}

void test_reverse_direction_change_waits_for_propeller_to_stop() {
  // Setpoint is at 0 but the propeller still spins: reversing now would look like a jam.
  TEST_ASSERT_TRUE(reverselogic::mustStopFirst(true, false, 0.0, 0.3));
  TEST_ASSERT_TRUE(reverselogic::appliedReverse(true, false, 0.0, 0.3));
  TEST_ASSERT_FALSE(reverselogic::appliedReverse(true, false, 0.0, 0.04));
}

void test_reverse_no_change_when_direction_matches() {
  TEST_ASSERT_FALSE(reverselogic::mustStopFirst(false, false, 0.5, 0.5));
  TEST_ASSERT_FALSE(reverselogic::appliedReverse(false, false, 0.5, 0.5));
}

void runReverseTests() {
  RUN_TEST(test_reverse_left_lever_backward_right_forward);
  RUN_TEST(test_reverse_keeps_direction_without_single_lever);
  RUN_TEST(test_reverse_direction_change_waits_for_standstill);
  RUN_TEST(test_reverse_direction_change_waits_for_propeller_to_stop);
  RUN_TEST(test_reverse_no_change_when_direction_matches);
}
