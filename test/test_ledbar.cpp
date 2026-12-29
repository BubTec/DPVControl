#include <unity.h>
#include "../src/ledBarLogic.h"
#include "../src/ledBarWire.h"

using ledbar::ShowScheduler;

void test_ledbar_zero_brightness_is_off_for_all_colors() {
  TEST_ASSERT_EQUAL_INT(0, ledbar::correctedBrightness(255, 0, 0, 0));
  TEST_ASSERT_EQUAL_INT(0, ledbar::correctedBrightness(227, 143, 9, 0));
  TEST_ASSERT_EQUAL_INT(0, ledbar::correctedBrightness(255, 255, 255, 0));
  TEST_ASSERT_EQUAL_INT(1, ledbar::correctedBrightness(255, 255, 255, 1));
  TEST_ASSERT_EQUAL_INT(15, ledbar::correctedBrightness(255, 0, 0, 15));
}

void test_ledbar_brightness_api_range() {
  TEST_ASSERT_TRUE(ledbar::validBrightness(0));
  TEST_ASSERT_TRUE(ledbar::validBrightness(255));
  TEST_ASSERT_FALSE(ledbar::validBrightness(-1));
  TEST_ASSERT_FALSE(ledbar::validBrightness(256));
}

void test_ledbar_first_frame_is_sent_immediately() {
  ShowScheduler scheduler;
  TEST_ASSERT_TRUE(scheduler.due(0));
  TEST_ASSERT_TRUE(scheduler.due(12345));
}

void test_ledbar_unchanged_frame_is_resent_periodically() {
  ShowScheduler scheduler;
  scheduler.shown(1000);
  TEST_ASSERT_FALSE(scheduler.due(1000 + ledbar::kRefreshIntervalMs - 1));
  TEST_ASSERT_TRUE(scheduler.due(1000 + ledbar::kRefreshIntervalMs));
}

void test_ledbar_changed_frame_is_rate_limited() {
  ShowScheduler scheduler;
  scheduler.shown(1000);
  scheduler.markDirty();
  TEST_ASSERT_FALSE(scheduler.due(1000 + ledbar::kMinShowIntervalMs - 1));
  TEST_ASSERT_TRUE(scheduler.due(1000 + ledbar::kMinShowIntervalMs));
}

void test_ledbar_sending_clears_dirty_flag() {
  ShowScheduler scheduler;
  scheduler.markDirty();
  scheduler.shown(500);
  TEST_ASSERT_FALSE(scheduler.dirty());
  TEST_ASSERT_FALSE(scheduler.due(500 + ledbar::kMinShowIntervalMs));
}

// When the flash is busy the loop skips sending; the change must stay pending.
void test_ledbar_skipped_send_is_not_lost() {
  ShowScheduler scheduler;
  scheduler.shown(0);
  scheduler.markDirty();
  TEST_ASSERT_TRUE(scheduler.due(200));
  TEST_ASSERT_TRUE(scheduler.due(300));
  TEST_ASSERT_TRUE(scheduler.dirty());
  TEST_ASSERT_TRUE(scheduler.due(5000));
}

void test_ledbar_refresh_survives_millis_overflow() {
  ShowScheduler scheduler;
  scheduler.shown(0xFFFFFF9Cu);
  TEST_ASSERT_FALSE(scheduler.due(0x00000000u));  // 100 ms later, below the refresh interval
  TEST_ASSERT_TRUE(scheduler.due(0xFFFFFF9Cu + ledbar::kRefreshIntervalMs));
}

void test_ledbar_strip_length_matches_setting() {
  TEST_ASSERT_EQUAL_INT(20, ledbar::totalPixels(10));
  TEST_ASSERT_EQUAL_INT(15, ledbar::totalPixels(5));
  TEST_ASSERT_EQUAL_INT(60, ledbar::totalPixels(50));
  TEST_ASSERT_EQUAL_INT(60, ledbar::totalPixels(80));  // Clamped to the setting limit
  TEST_ASSERT_EQUAL_INT(20, ledbar::totalPixels(0));   // Settings not loaded: default
  TEST_ASSERT_EQUAL_INT(20, ledbar::totalPixels(-3));
}

void test_ledbar_color_codes() {
  TEST_ASSERT_EQUAL_CHAR('.', ledbar::colorCode(0x000000));
  TEST_ASSERT_EQUAL_CHAR('O', ledbar::colorCode(0x7F5005));  // Standby orange, brightness 80
  TEST_ASSERT_EQUAL_CHAR('O', ledbar::colorCode(0x040200));  // Standby orange, brightness 3
  TEST_ASSERT_EQUAL_CHAR('P', ledbar::colorCode(0x730F89));  // Speed pink
  TEST_ASSERT_EQUAL_CHAR('R', ledbar::colorCode(0xB50808));  // Battery red
  TEST_ASSERT_EQUAL_CHAR('G', ledbar::colorCode(0x0A9E08));  // Battery green
  TEST_ASSERT_EQUAL_CHAR('B', ledbar::colorCode(0x000026));  // Leak blue
  TEST_ASSERT_EQUAL_CHAR('W', ledbar::colorCode(0x575757));  // Lamp level white
  TEST_ASSERT_EQUAL_CHAR('C', ledbar::colorCode(0x00A0A0));
}

void test_ledbar_wire_encodes_grb_msb_first() {
  const uint8_t grb[] = {0xFF, 0x80, 0x00};
  uint8_t frame[ledbar::wireFrameSize(sizeof(grb))];
  ledbar::encodeWireFrame(grb, sizeof(grb), frame);
  const uint8_t expected[] = {0xDB, 0x6D, 0xB6, 0xD2, 0x49, 0x24, 0x92, 0x49, 0x24};
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, frame + ledbar::kWireResetBytes, sizeof(expected));
}

void test_ledbar_wire_resets_at_both_ends_after_resizing() {
  const uint8_t grb[] = {0xFF, 0xFF, 0xFF};
  uint8_t frame[ledbar::wireFrameSize(180)];
  memset(frame, 0xFF, sizeof(frame));  // Leftover data from a longer frame
  ledbar::encodeWireFrame(grb, sizeof(grb), frame);
  size_t endOfData = ledbar::kWireResetBytes + 3 * sizeof(grb);
  size_t frameSize = ledbar::wireFrameSize(sizeof(grb));
  TEST_ASSERT_EQUAL_UINT(0, frameSize % 4);
  TEST_ASSERT_TRUE(frameSize - endOfData >= ledbar::kWireResetBytes);
  for (size_t i = 0; i < ledbar::kWireResetBytes; ++i) {
    TEST_ASSERT_EQUAL_HEX8(0, frame[i]);
  }
  for (size_t i = endOfData; i < frameSize; ++i) {
    TEST_ASSERT_EQUAL_HEX8(0, frame[i]);
  }
}

void runLedBarTests() {
  RUN_TEST(test_ledbar_zero_brightness_is_off_for_all_colors);
  RUN_TEST(test_ledbar_brightness_api_range);
  RUN_TEST(test_ledbar_first_frame_is_sent_immediately);
  RUN_TEST(test_ledbar_unchanged_frame_is_resent_periodically);
  RUN_TEST(test_ledbar_changed_frame_is_rate_limited);
  RUN_TEST(test_ledbar_sending_clears_dirty_flag);
  RUN_TEST(test_ledbar_skipped_send_is_not_lost);
  RUN_TEST(test_ledbar_refresh_survives_millis_overflow);
  RUN_TEST(test_ledbar_strip_length_matches_setting);
  RUN_TEST(test_ledbar_color_codes);
  RUN_TEST(test_ledbar_wire_encodes_grb_msb_first);
  RUN_TEST(test_ledbar_wire_resets_at_both_ends_after_resizing);
}
