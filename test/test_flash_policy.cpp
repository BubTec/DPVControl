#include <unity.h>
#include "../src/flashWritePolicy.h"

using flashpolicy::RampDeferral;

void test_flash_policy_writes_allowed_without_ramp() {
  RampDeferral deferral;
  TEST_ASSERT_TRUE(deferral.allowed(false, 0));
  TEST_ASSERT_TRUE(deferral.allowed(false, 5000));
}

void test_flash_policy_writes_deferred_during_ramp() {
  RampDeferral deferral;
  TEST_ASSERT_FALSE(deferral.allowed(true, 1000));
  TEST_ASSERT_FALSE(deferral.allowed(true, 3000));
  TEST_ASSERT_TRUE(deferral.allowed(false, 3100));  // Ramp finished: write now
}

void test_flash_policy_deferral_is_limited() {
  RampDeferral deferral;
  TEST_ASSERT_FALSE(deferral.allowed(true, 1000));
  TEST_ASSERT_FALSE(deferral.allowed(true, 1000 + flashpolicy::kMaxDeferMs - 1));
  TEST_ASSERT_TRUE(deferral.allowed(true, 1000 + flashpolicy::kMaxDeferMs));
}

void test_flash_policy_new_ramp_restarts_limit() {
  RampDeferral deferral;
  deferral.allowed(true, 0);
  deferral.allowed(false, 2000);
  TEST_ASSERT_FALSE(deferral.allowed(true, 20000));
  TEST_ASSERT_FALSE(deferral.allowed(true, 20000 + flashpolicy::kMaxDeferMs - 1));
}

void test_flash_policy_survives_millis_overflow() {
  RampDeferral deferral;
  TEST_ASSERT_FALSE(deferral.allowed(true, 0xFFFFF000u));
  TEST_ASSERT_FALSE(deferral.allowed(true, 0x00000100u));  // 0x1100 ms later
  TEST_ASSERT_TRUE(deferral.allowed(true, 0xFFFFF000u + flashpolicy::kMaxDeferMs));
}

void runFlashPolicyTests() {
  RUN_TEST(test_flash_policy_writes_allowed_without_ramp);
  RUN_TEST(test_flash_policy_writes_deferred_during_ramp);
  RUN_TEST(test_flash_policy_deferral_is_limited);
  RUN_TEST(test_flash_policy_new_ramp_restarts_limit);
  RUN_TEST(test_flash_policy_survives_millis_overflow);
}
