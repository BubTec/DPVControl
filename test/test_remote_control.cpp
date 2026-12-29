#define ARDUINOJSON_ENABLE_PROGMEM 0
#define ARDUINOJSON_ENABLE_FLASH_STRING 0
#include <unity.h>
#include "ArduinoJson_config.h"
#include "ArduinoJson.h"
#include "../src/remoteControl.h"
#include "../src/leakAlarmLogic.h"

static motorcmd::Command makeCommand(motorcmd::Kind kind, int speed) {
  motorcmd::Command cmd;
  cmd.kind = kind;
  cmd.speedPercent = speed;
  cmd.enabled = kind != motorcmd::kStop;
  return cmd;
}

void test_remote_mailbox_empty_until_posted() {
  remotectl::Mailbox mailbox;
  motorcmd::Command cmd;
  TEST_ASSERT_FALSE(mailbox.pending());
  TEST_ASSERT_FALSE(mailbox.take(cmd));
}

void test_remote_mailbox_hands_over_command_once() {
  remotectl::Mailbox mailbox;
  mailbox.post(makeCommand(motorcmd::kSetSpeed, 70));
  TEST_ASSERT_TRUE(mailbox.pending());

  motorcmd::Command cmd;
  TEST_ASSERT_TRUE(mailbox.take(cmd));
  TEST_ASSERT_EQUAL(motorcmd::kSetSpeed, cmd.kind);
  TEST_ASSERT_EQUAL(70, cmd.speedPercent);
  TEST_ASSERT_TRUE(cmd.enabled);
  TEST_ASSERT_FALSE(mailbox.pending());
  TEST_ASSERT_FALSE(mailbox.take(cmd));
}

void test_remote_mailbox_keeps_full_speed_range() {
  remotectl::Mailbox mailbox;
  motorcmd::Command cmd;
  mailbox.post(makeCommand(motorcmd::kSetSpeed, 100));
  TEST_ASSERT_TRUE(mailbox.take(cmd));
  TEST_ASSERT_EQUAL(100, cmd.speedPercent);
  mailbox.post(makeCommand(motorcmd::kSetSpeed, 1));
  TEST_ASSERT_TRUE(mailbox.take(cmd));
  TEST_ASSERT_EQUAL(1, cmd.speedPercent);
}

void test_remote_mailbox_newer_command_replaces_pending() {
  remotectl::Mailbox mailbox;
  mailbox.post(makeCommand(motorcmd::kSetSpeed, 50));
  mailbox.post(makeCommand(motorcmd::kStop, 0));

  motorcmd::Command cmd;
  TEST_ASSERT_TRUE(mailbox.take(cmd));
  TEST_ASSERT_EQUAL(motorcmd::kStop, cmd.kind);
  TEST_ASSERT_FALSE(cmd.enabled);
  TEST_ASSERT_FALSE(mailbox.take(cmd));
}

void test_remote_mailbox_step_actions() {
  remotectl::Mailbox mailbox;
  motorcmd::Command cmd;
  mailbox.post(makeCommand(motorcmd::kStepUp, 0));
  TEST_ASSERT_TRUE(mailbox.take(cmd));
  TEST_ASSERT_EQUAL(motorcmd::kStepUp, cmd.kind);
  mailbox.post(makeCommand(motorcmd::kStepDown, 0));
  TEST_ASSERT_TRUE(mailbox.take(cmd));
  TEST_ASSERT_EQUAL(motorcmd::kStepDown, cmd.kind);
}

void test_remote_heartbeat_not_armed_never_expires() {
  remotectl::Heartbeat heartbeat;
  TEST_ASSERT_FALSE(heartbeat.expired(0));
  TEST_ASSERT_FALSE(heartbeat.expired(1000000));
}

void test_remote_heartbeat_expires_after_timeout() {
  remotectl::Heartbeat heartbeat;
  heartbeat.refresh(1000);
  TEST_ASSERT_FALSE(heartbeat.expired(1000 + remotectl::kHeartbeatTimeoutMs - 1));
  TEST_ASSERT_TRUE(heartbeat.expired(1000 + remotectl::kHeartbeatTimeoutMs));
}

void test_remote_heartbeat_refresh_extends() {
  remotectl::Heartbeat heartbeat;
  heartbeat.refresh(1000);
  heartbeat.refresh(4000);
  TEST_ASSERT_FALSE(heartbeat.expired(1000 + remotectl::kHeartbeatTimeoutMs));
  TEST_ASSERT_TRUE(heartbeat.expired(4000 + remotectl::kHeartbeatTimeoutMs));
}

void test_remote_heartbeat_disarm_stops_expiry() {
  remotectl::Heartbeat heartbeat;
  heartbeat.refresh(1000);
  heartbeat.disarm();
  TEST_ASSERT_FALSE(heartbeat.expired(1000 + 10 * remotectl::kHeartbeatTimeoutMs));
}

void test_remote_heartbeat_survives_millis_overflow() {
  remotectl::Heartbeat heartbeat;
  const uint32_t nearOverflow = 0xFFFFFFFFu - 1000u;
  heartbeat.refresh(nearOverflow);
  TEST_ASSERT_FALSE(heartbeat.expired(nearOverflow + 2000u));  // wrapped, 2 s later
  TEST_ASSERT_TRUE(heartbeat.expired(nearOverflow + remotectl::kHeartbeatTimeoutMs));
}

void test_remote_heartbeat_accepts_refresh_after_clock_snapshot() {
  remotectl::Heartbeat heartbeat;
  heartbeat.refresh(1001);
  TEST_ASSERT_FALSE(heartbeat.expired(1000));
  TEST_ASSERT_TRUE(heartbeat.expired(1001 + remotectl::kHeartbeatTimeoutMs));

  heartbeat.refresh(0);  // Keepalive crosses rollover after the caller reads millis().
  TEST_ASSERT_FALSE(heartbeat.expired(UINT32_MAX));
  TEST_ASSERT_TRUE(heartbeat.expired(remotectl::kHeartbeatTimeoutMs));
}

void test_motor_command_keepalive() {
  TEST_ASSERT_EQUAL(motorcmd::kKeepAlive,
                    motorcmd::parse("{\"enabled\":true,\"action\":\"keepalive\"}").kind);
  // With enabled false every request stops the motor
  TEST_ASSERT_EQUAL(motorcmd::kStop,
                    motorcmd::parse("{\"enabled\":false,\"action\":\"keepalive\"}").kind);
  TEST_ASSERT_EQUAL(motorcmd::kInvalid, motorcmd::parse("{\"action\":\"keepalive\"}").kind);
}

void test_leak_reset_front_keeps_back() {
  leakalarm::State state = {1, 1};
  state = leakalarm::applyReset(state, leakalarm::kResetFront);
  TEST_ASSERT_EQUAL(0, state.front);
  TEST_ASSERT_EQUAL(1, state.back);
  TEST_ASSERT_EQUAL(1, state.global());
}

void test_leak_reset_back_keeps_front() {
  leakalarm::State state = {1, 1};
  state = leakalarm::applyReset(state, leakalarm::kResetBack);
  TEST_ASSERT_EQUAL(1, state.front);
  TEST_ASSERT_EQUAL(0, state.back);
  TEST_ASSERT_EQUAL(1, state.global());
}

void test_leak_reset_all_clears_global() {
  leakalarm::State state = {1, 1};
  state = leakalarm::applyReset(state, leakalarm::kResetAll);
  TEST_ASSERT_EQUAL(0, state.front);
  TEST_ASSERT_EQUAL(0, state.back);
  TEST_ASSERT_EQUAL(0, state.global());
}

void test_leak_reset_request_combines_and_clears() {
  leakalarm::ResetRequest request;
  TEST_ASSERT_FALSE(request.pending());
  TEST_ASSERT_EQUAL(0, request.take());
  request.request(leakalarm::kResetFront);
  request.request(leakalarm::kResetBack);
  TEST_ASSERT_TRUE(request.pending());
  TEST_ASSERT_EQUAL(leakalarm::kResetAll, request.take());
  TEST_ASSERT_FALSE(request.pending());
  TEST_ASSERT_EQUAL(0, request.take());
}

void test_leak_reset_request_ignores_unknown_bits() {
  leakalarm::ResetRequest request;
  request.request(0x10);
  TEST_ASSERT_FALSE(request.pending());
}

void runRemoteControlTests() {
  RUN_TEST(test_remote_mailbox_empty_until_posted);
  RUN_TEST(test_remote_mailbox_hands_over_command_once);
  RUN_TEST(test_remote_mailbox_keeps_full_speed_range);
  RUN_TEST(test_remote_mailbox_newer_command_replaces_pending);
  RUN_TEST(test_remote_mailbox_step_actions);
  RUN_TEST(test_remote_heartbeat_not_armed_never_expires);
  RUN_TEST(test_remote_heartbeat_expires_after_timeout);
  RUN_TEST(test_remote_heartbeat_refresh_extends);
  RUN_TEST(test_remote_heartbeat_disarm_stops_expiry);
  RUN_TEST(test_remote_heartbeat_survives_millis_overflow);
  RUN_TEST(test_remote_heartbeat_accepts_refresh_after_clock_snapshot);
  RUN_TEST(test_motor_command_keepalive);
  RUN_TEST(test_leak_reset_front_keeps_back);
  RUN_TEST(test_leak_reset_back_keeps_front);
  RUN_TEST(test_leak_reset_all_clears_global);
  RUN_TEST(test_leak_reset_request_combines_and_clears);
  RUN_TEST(test_leak_reset_request_ignores_unknown_bits);
}
