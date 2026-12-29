#include <unity.h>
#include "../src/vescLinkLogic.h"
#include "../src/healthLogic.h"
#include "../src/leakAlarmLogic.h"
#include "../src/webApiLogic.h"

// --- VESC link ---

void test_vesc_link_unknown_until_first_reply() {
  vesclink::Monitor link;
  link.begin(1000);
  TEST_ASSERT_EQUAL(vesclink::kUnknown, link.status(1000));
  TEST_ASSERT_EQUAL(vesclink::kUnknown, link.status(2999));
  TEST_ASSERT_FALSE(vesclink::motorAllowed(link.status(1500)));
}

void test_vesc_link_ok_with_battery() {
  vesclink::Monitor link;
  link.begin(0);
  link.onReply(100, 48.0f, 13);
  TEST_ASSERT_EQUAL(vesclink::kOk, link.status(150));
  TEST_ASSERT_TRUE(vesclink::motorAllowed(link.status(150)));
}

void test_vesc_link_usb_power_is_no_battery() {
  // Battery disconnected, scooter on USB: the VESC answers with ~4 V
  vesclink::Monitor link;
  link.begin(0);
  link.onReply(100, 4.2f, 13);
  TEST_ASSERT_EQUAL(vesclink::kNoBattery, link.status(150));
  TEST_ASSERT_FALSE(vesclink::motorAllowed(link.status(150)));
  // Battery connected later: back to ok without a restart
  link.onReply(200, 47.5f, 13);
  TEST_ASSERT_EQUAL(vesclink::kOk, link.status(250));
}

void test_vesc_link_lost_after_timeout() {
  vesclink::Monitor link;
  link.begin(0);
  link.onReply(1000, 48.0f, 13);
  link.onFailure();
  link.onFailure();
  TEST_ASSERT_EQUAL(2u, link.consecutiveFailures());
  TEST_ASSERT_EQUAL(vesclink::kOk, link.status(1000 + vesclink::kLostAfterMs - 1));
  TEST_ASSERT_EQUAL(vesclink::kLost, link.status(1000 + vesclink::kLostAfterMs));
  TEST_ASSERT_FALSE(vesclink::motorAllowed(vesclink::kLost));
  link.onReply(5000, 48.0f, 13);
  TEST_ASSERT_EQUAL(0u, link.consecutiveFailures());
  TEST_ASSERT_EQUAL(vesclink::kOk, link.status(5001));
}

void test_vesc_link_lost_without_any_reply() {
  vesclink::Monitor link;
  link.begin(0);
  TEST_ASSERT_EQUAL(vesclink::kLost, link.status(vesclink::kLostAfterMs));
}

void test_vesc_link_survives_millis_rollover() {
  vesclink::Monitor link;
  link.begin(UINT32_MAX - 500);
  link.onReply(UINT32_MAX - 100, 48.0f, 13);
  TEST_ASSERT_EQUAL(vesclink::kOk, link.status(200));
  TEST_ASSERT_EQUAL(vesclink::kLost, link.status(vesclink::kLostAfterMs));
}

void test_vesc_link_battery_threshold() {
  // 13S: 26 V; empty 13S pack (~37 V) is still a battery
  TEST_ASSERT_TRUE(vesclink::batteryPresent(37.0f, 13));
  TEST_ASSERT_FALSE(vesclink::batteryPresent(25.9f, 13));
  TEST_ASSERT_FALSE(vesclink::batteryPresent(5.0f, 13));
  // Invalid cell count falls back to the absolute minimum
  TEST_ASSERT_FALSE(vesclink::batteryPresent(9.9f, 0));
  TEST_ASSERT_TRUE(vesclink::batteryPresent(10.0f, 0));
  TEST_ASSERT_TRUE(vesclink::batteryPresent(12.0f, 3));
}

void test_vesc_link_names() {
  TEST_ASSERT_EQUAL_STRING("ok", vesclink::name(vesclink::kOk));
  TEST_ASSERT_EQUAL_STRING("noBattery", vesclink::name(vesclink::kNoBattery));
  TEST_ASSERT_EQUAL_STRING("lost", vesclink::name(vesclink::kLost));
  TEST_ASSERT_EQUAL_STRING("unknown", vesclink::name(vesclink::kUnknown));
  TEST_ASSERT_TRUE(vesclink::isValidName("noBattery"));
  TEST_ASSERT_FALSE(vesclink::isValidName("offline"));
  TEST_ASSERT_FALSE(vesclink::isValidName(nullptr));
}

void test_vesc_jam_check_uses_each_sample_once() {
  vesclink::FreshSample sample;
  TEST_ASSERT_FALSE(sample.take(0));
  TEST_ASSERT_TRUE(sample.take(1));
  TEST_ASSERT_FALSE(sample.take(1));  // The target may rise while this RPM stays stale.
  TEST_ASSERT_FALSE(sample.take(0));  // A missed read must not re-enable the old sample.
  TEST_ASSERT_FALSE(sample.take(1));
  TEST_ASSERT_TRUE(sample.take(UINT32_MAX));
  TEST_ASSERT_TRUE(sample.take(1));  // The publisher skips zero when the counter wraps.
}

void test_vesc_link_block_notice_once_per_press() {
  vesclink::BlockNotice notice;
  TEST_ASSERT_TRUE(notice.update(true, vesclink::kNoBattery));
  TEST_ASSERT_FALSE(notice.update(true, vesclink::kNoBattery));  // Lever still held
  TEST_ASSERT_FALSE(notice.update(false, vesclink::kNoBattery));
  TEST_ASSERT_TRUE(notice.update(true, vesclink::kNoBattery));  // New press
  TEST_ASSERT_TRUE(notice.update(true, vesclink::kLost));       // Reason changed
  TEST_ASSERT_FALSE(notice.update(true, vesclink::kOk));        // Allowed: nothing to report
  TEST_ASSERT_TRUE(notice.update(true, vesclink::kLost));
}

// --- Health ---

void test_health_unexpected_resets() {
  TEST_ASSERT_TRUE(health::isUnexpectedReset(health::kResetPanic));
  TEST_ASSERT_TRUE(health::isUnexpectedReset(health::kResetTaskWdt));
  TEST_ASSERT_TRUE(health::isUnexpectedReset(health::kResetIntWdt));
  TEST_ASSERT_TRUE(health::isUnexpectedReset(health::kResetOtherWdt));
  TEST_ASSERT_TRUE(health::isUnexpectedReset(health::kResetBrownout));
  TEST_ASSERT_FALSE(health::isUnexpectedReset(health::kResetPowerOn));
  TEST_ASSERT_FALSE(health::isUnexpectedReset(health::kResetSoftware));
  TEST_ASSERT_FALSE(health::isUnexpectedReset(health::kResetExternal));
  TEST_ASSERT_FALSE(health::isUnexpectedReset(health::kResetUnknown));
}

void test_health_reset_reason_names() {
  TEST_ASSERT_EQUAL_STRING("powerOn", health::resetReasonName(health::kResetPowerOn));
  TEST_ASSERT_EQUAL_STRING("taskWatchdog", health::resetReasonName(health::kResetTaskWdt));
  TEST_ASSERT_EQUAL_STRING("brownout", health::resetReasonName(health::kResetBrownout));
  TEST_ASSERT_EQUAL_STRING("unknown",
                           health::resetReasonName(static_cast<health::ResetReason>(99)));
}

void test_health_heap_guard_restarts_only_in_standby_after_hold() {
  health::HeapGuard guard;
  size_t low = health::kCriticalLargestBlock - 1;
  TEST_ASSERT_FALSE(guard.shouldRestart(1000, low, true));
  TEST_ASSERT_TRUE(guard.critical());
  TEST_ASSERT_FALSE(guard.shouldRestart(1000 + health::kCriticalHoldMs - 1, low, true));
  // Motor not in standby: never restart
  TEST_ASSERT_FALSE(guard.shouldRestart(1000 + health::kCriticalHoldMs, low, false));
  TEST_ASSERT_TRUE(guard.shouldRestart(1000 + health::kCriticalHoldMs, low, true));
}

void test_health_heap_guard_recovers() {
  health::HeapGuard guard;
  size_t low = health::kCriticalLargestBlock - 1;
  TEST_ASSERT_FALSE(guard.shouldRestart(0, low, true));
  TEST_ASSERT_FALSE(guard.shouldRestart(30000, health::kCriticalLargestBlock, true));
  TEST_ASSERT_FALSE(guard.critical());
  // The hold time starts again
  TEST_ASSERT_FALSE(guard.shouldRestart(40000, low, true));
  TEST_ASSERT_FALSE(guard.shouldRestart(40000 + health::kCriticalHoldMs - 1, low, true));
}

void test_health_stack_low() {
  TEST_ASSERT_TRUE(health::stackLow(health::kMinStackBytes - 1));
  TEST_ASSERT_FALSE(health::stackLow(health::kMinStackBytes));
}

// --- Leak sensors ---

void test_leak_debounce_ignores_spike() {
  leakalarm::Debouncer d;
  TEST_ASSERT_FALSE(d.update(false, 0));
  TEST_ASSERT_FALSE(d.update(true, 10));
  TEST_ASSERT_FALSE(d.update(false, 20));  // Single spike
  TEST_ASSERT_FALSE(d.update(false, 500));
}

void test_leak_debounce_reports_real_leak_fast() {
  leakalarm::Debouncer d;
  d.update(false, 0);
  TEST_ASSERT_FALSE(d.update(true, 10));
  TEST_ASSERT_FALSE(d.update(true, 10 + leakalarm::kDebounceMs - 1));
  TEST_ASSERT_TRUE(d.update(true, 10 + leakalarm::kDebounceMs));
  // Released only after a stable dry reading
  TEST_ASSERT_TRUE(d.update(false, 200));
  TEST_ASSERT_FALSE(d.update(false, 200 + leakalarm::kDebounceMs));
}

void test_leak_debounce_wet_at_boot() {
  leakalarm::Debouncer d;
  TEST_ASSERT_FALSE(d.update(true, 5000));
  TEST_ASSERT_TRUE(d.update(true, 5000 + leakalarm::kDebounceMs));
}

void test_leak_parse_valid_files() {
  leakalarm::State s = {9, 9};
  TEST_ASSERT_TRUE(leakalarm::parseStored("0\n0\n0\n", s));
  TEST_ASSERT_EQUAL(0, s.front);
  TEST_ASSERT_EQUAL(0, s.back);
  TEST_ASSERT_TRUE(leakalarm::parseStored("1\r\n0\r\n1\r\n", s));  // Old println() format
  TEST_ASSERT_EQUAL(0, s.front);
  TEST_ASSERT_EQUAL(1, s.back);
  TEST_ASSERT_EQUAL(1, s.global());
}

void test_leak_parse_global_only_keeps_alarm() {
  leakalarm::State s = {0, 0};
  TEST_ASSERT_TRUE(leakalarm::parseStored("1\n0\n0\n", s));
  TEST_ASSERT_EQUAL(1, s.global());
}

void test_leak_bar_display_restores_after_dry() {
  leakalarm::LeakBarDisplay bar;
  TEST_ASSERT_EQUAL(leakalarm::BarAction::Show, bar.update(true));
  TEST_ASSERT_EQUAL(leakalarm::BarAction::Show, bar.update(true));
  TEST_ASSERT_TRUE(bar.shown());
  TEST_ASSERT_EQUAL(leakalarm::BarAction::Restore, bar.update(false));
  TEST_ASSERT_FALSE(bar.shown());
  TEST_ASSERT_EQUAL(leakalarm::BarAction::None, bar.update(false));
  TEST_ASSERT_EQUAL(leakalarm::BarAction::Show, bar.update(true));
}

void test_leak_stored_alarm_reminder_repeats() {
  // Before: a stored alarm of a dry sensor was only beeped, the LED bar showed nothing
  leakalarm::StoredAlarmReminder r;
  TEST_ASSERT_FALSE(r.update(true, false, 1000));   // Sensor just dry: regular display first
  TEST_ASSERT_FALSE(r.update(true, false, 8999));
  TEST_ASSERT_TRUE(r.update(true, false, 9000));    // Last 2 s of every 10 s
  TEST_ASSERT_TRUE(r.update(true, false, 10999));
  TEST_ASSERT_FALSE(r.update(true, false, 11000));
  TEST_ASSERT_TRUE(r.update(true, false, 19500));
  TEST_ASSERT_FALSE(r.update(true, true, 19600));   // Wet: the live display is used instead
  TEST_ASSERT_FALSE(r.update(true, false, 20000));  // Dry again: counts from here
  TEST_ASSERT_TRUE(r.update(true, false, 28000));
  TEST_ASSERT_FALSE(r.update(false, false, 28500));  // Reset by the user
  TEST_ASSERT_FALSE(r.update(false, false, 39000));
}

void test_leak_stored_alarm_reminder_wraps_millis() {
  leakalarm::StoredAlarmReminder r;
  uint32_t start = 0xFFFFF000u;  // About 4 s before millis() wraps
  TEST_ASSERT_FALSE(r.update(true, false, start));
  TEST_ASSERT_TRUE(r.update(true, false, start + 9500));
  TEST_ASSERT_FALSE(r.update(true, false, start + 10500));
}

void test_leak_save_request_hands_over_newest_state() {
  // Before: the main loop wrote the file itself and stood still for up to seconds
  leakalarm::SaveRequest save;
  leakalarm::State out = {0, 0};
  TEST_ASSERT_FALSE(save.take(out));
  save.request({1, 0});
  save.request({1, 1});  // Back sensor too before the writer ran: only the newest is written
  TEST_ASSERT_TRUE(save.pending());
  TEST_ASSERT_TRUE(save.take(out));
  TEST_ASSERT_EQUAL(1, out.front);
  TEST_ASSERT_EQUAL(1, out.back);
  TEST_ASSERT_FALSE(save.pending());
  TEST_ASSERT_FALSE(save.take(out));
}

void test_leak_save_request_keeps_reset_to_zero() {
  leakalarm::SaveRequest save;
  leakalarm::State out = {1, 1};
  save.request({0, 0});  // Reset by the user is a state to write as well
  TEST_ASSERT_TRUE(save.take(out));
  TEST_ASSERT_EQUAL(0, out.global());
}

void test_leak_save_retry_does_not_overwrite_newer_state() {
  leakalarm::SaveRequest save;
  leakalarm::State out = {0, 0};
  save.request({1, 0});
  TEST_ASSERT_TRUE(save.take(out));
  save.retry(out);  // Write failed, nothing newer: retried
  TEST_ASSERT_TRUE(save.take(out));
  TEST_ASSERT_EQUAL(1, out.front);

  save.request({0, 0});  // Reset arrives while the failed write of {1, 0} is handled
  save.retry({1, 0});
  TEST_ASSERT_TRUE(save.take(out));
  TEST_ASSERT_EQUAL(0, out.global());
}

void test_leak_parse_damaged_files_fail() {
  leakalarm::State s = {0, 0};
  TEST_ASSERT_FALSE(leakalarm::parseStored("", s));
  TEST_ASSERT_FALSE(leakalarm::parseStored("0\n0\n", s));  // Truncated
  TEST_ASSERT_FALSE(leakalarm::parseStored("0\nx\n0\n", s));
  TEST_ASSERT_FALSE(leakalarm::parseStored("0\n10\n0\n", s));
  TEST_ASSERT_FALSE(leakalarm::parseStored(nullptr, s));
  TEST_ASSERT_EQUAL(1, leakalarm::failSafeState().global());
}

// --- Firmware update while driving ---

void test_firmware_update_allowed_with_motor_idle() {
  TEST_ASSERT_EQUAL(200, webapi::firmwareUpdateMotorReply(true).status);
  TEST_ASSERT_NULL(webapi::firmwareUploadMotorError(true));
}

void test_firmware_update_rejected_while_driving() {
  webapi::Reply reply = webapi::firmwareUpdateMotorReply(false);
  TEST_ASSERT_EQUAL(400, reply.status);
  TEST_ASSERT_NOT_NULL(strstr(reply.body, "\"success\":false"));
  TEST_ASSERT_NOT_NULL(strstr(reply.body, "Stop the motor"));
  TEST_ASSERT_NOT_NULL(webapi::firmwareUploadMotorError(false));
}

void runStabilityTests() {
  RUN_TEST(test_vesc_link_unknown_until_first_reply);
  RUN_TEST(test_vesc_link_ok_with_battery);
  RUN_TEST(test_vesc_link_usb_power_is_no_battery);
  RUN_TEST(test_vesc_link_lost_after_timeout);
  RUN_TEST(test_vesc_link_lost_without_any_reply);
  RUN_TEST(test_vesc_link_survives_millis_rollover);
  RUN_TEST(test_vesc_link_battery_threshold);
  RUN_TEST(test_vesc_link_names);
  RUN_TEST(test_vesc_link_block_notice_once_per_press);
  RUN_TEST(test_vesc_jam_check_uses_each_sample_once);
  RUN_TEST(test_health_unexpected_resets);
  RUN_TEST(test_health_reset_reason_names);
  RUN_TEST(test_health_heap_guard_restarts_only_in_standby_after_hold);
  RUN_TEST(test_health_heap_guard_recovers);
  RUN_TEST(test_health_stack_low);
  RUN_TEST(test_leak_debounce_ignores_spike);
  RUN_TEST(test_leak_debounce_reports_real_leak_fast);
  RUN_TEST(test_leak_debounce_wet_at_boot);
  RUN_TEST(test_leak_bar_display_restores_after_dry);
  RUN_TEST(test_leak_stored_alarm_reminder_repeats);
  RUN_TEST(test_leak_stored_alarm_reminder_wraps_millis);
  RUN_TEST(test_leak_save_request_hands_over_newest_state);
  RUN_TEST(test_leak_save_request_keeps_reset_to_zero);
  RUN_TEST(test_leak_save_retry_does_not_overwrite_newer_state);
  RUN_TEST(test_leak_parse_valid_files);
  RUN_TEST(test_leak_parse_global_only_keeps_alarm);
  RUN_TEST(test_leak_parse_damaged_files_fail);
  RUN_TEST(test_firmware_update_allowed_with_motor_idle);
  RUN_TEST(test_firmware_update_rejected_while_driving);
}
