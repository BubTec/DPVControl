#include <unity.h>
#include "../src/standbyLogic.h"

namespace {

const uint32_t kSecond = 1000;
const uint32_t kMinute = 60 * kSecond;
const int kStandbyDelay = 60;  // Default settings
const int kSosStart = 15;
const int kSosInterval = 10;

// Number of SOS signals between two times after the last lever press, checked every 100 ms
int countSos(uint32_t lastAction, uint32_t fromMs, uint32_t toMs) {
  uint32_t lastBlink = 0;
  int count = 0;
  for (uint32_t t = 0; t < toMs; t += 100) {
    uint32_t now = lastAction + t;
    if (standbylogic::shouldBlinkSos(now, lastAction, lastBlink, kSosStart, kSosInterval)) {
      lastBlink = now;
      if (t >= fromMs)
        count++;
    }
  }
  return count;
}

}  // namespace

void test_standby_starts_after_delay() {
  uint32_t last = 5 * kMinute;
  TEST_ASSERT_FALSE(standbylogic::shouldEnterStandby(last, last, kStandbyDelay));
  TEST_ASSERT_FALSE(standbylogic::shouldEnterStandby(last + 60 * kSecond - 1, last, kStandbyDelay));
  TEST_ASSERT_TRUE(standbylogic::shouldEnterStandby(last + 60 * kSecond, last, kStandbyDelay));
}

void test_standby_not_early_at_counter_overflow() {
  // Lever press 10 s before the overflow: last + delay wraps around to a small number
  uint32_t last = 0u - 10 * kSecond;
  TEST_ASSERT_FALSE(standbylogic::shouldEnterStandby(last + 1, last, kStandbyDelay));
  TEST_ASSERT_FALSE(standbylogic::shouldEnterStandby(0, last, kStandbyDelay));
  TEST_ASSERT_FALSE(standbylogic::shouldEnterStandby(50 * kSecond - 1, last, kStandbyDelay));
  TEST_ASSERT_TRUE(standbylogic::shouldEnterStandby(50 * kSecond, last, kStandbyDelay));
}

void test_sos_starts_after_delay_and_repeats() {
  uint32_t last = 2 * kMinute;
  TEST_ASSERT_EQUAL(0, countSos(last, 0, 15 * kMinute));
  TEST_ASSERT_EQUAL(6, countSos(last, 15 * kMinute, 16 * kMinute));
}

void test_sos_continues_beyond_72_minutes() {
  // micros() overflowed after 71.6 min, then the SOS stopped for 15 min
  uint32_t last = 2 * kMinute;
  for (uint32_t minute = 70; minute < 180; minute += 10) {
    TEST_ASSERT_EQUAL(60, countSos(last, minute * kMinute, (minute + 10) * kMinute));
  }
}

void test_sos_continues_at_counter_overflow() {
  uint32_t last = 0u - 20 * kMinute;  // The counter overflows 5 min after the SOS started
  TEST_ASSERT_EQUAL(0, countSos(last, 0, 15 * kMinute));
  TEST_ASSERT_EQUAL(90, countSos(last, 15 * kMinute, 30 * kMinute));
}

void test_sos_lever_press_restarts_delay() {
  uint32_t press = 100 * kMinute;  // The SOS was active until this lever press
  uint32_t lastBlink = press - 5 * kSecond;
  TEST_ASSERT_FALSE(standbylogic::shouldBlinkSos(press + 15 * kMinute - 1, press, lastBlink,
                                                 kSosStart, kSosInterval));
  TEST_ASSERT_TRUE(standbylogic::shouldBlinkSos(press + 15 * kMinute, press, lastBlink, kSosStart,
                                                kSosInterval));
}

void test_sos_longest_start_delay() {
  uint32_t last = kMinute;
  TEST_ASSERT_FALSE(standbylogic::shouldBlinkSos(last + 60 * kMinute - 1, last, 0, 60, 10));
  TEST_ASSERT_TRUE(standbylogic::shouldBlinkSos(last + 60 * kMinute, last, 0, 60, 10));
}

void runStandbyTests() {
  RUN_TEST(test_standby_starts_after_delay);
  RUN_TEST(test_standby_not_early_at_counter_overflow);
  RUN_TEST(test_sos_starts_after_delay_and_repeats);
  RUN_TEST(test_sos_continues_beyond_72_minutes);
  RUN_TEST(test_sos_continues_at_counter_overflow);
  RUN_TEST(test_sos_lever_press_restarts_delay);
  RUN_TEST(test_sos_longest_start_delay);
}
