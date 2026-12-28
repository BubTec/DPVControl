#define ARDUINOJSON_ENABLE_PROGMEM 0
#define ARDUINOJSON_ENABLE_FLASH_STRING 0
#include <unity.h>
#include "ArduinoJson_config.h"
#include "ArduinoJson.h"
#include "../src/vescBridgeLogic.h"

void test_vesc_bridge_enters_after_requested_software_reset() {
  TEST_ASSERT_TRUE(vescbridge::shouldEnter(vescbridge::kBootMagic, true));
}

void test_vesc_bridge_power_on_starts_normal_firmware() {
  // Power-on: random RTC content and no software reset, even if it matches the magic
  TEST_ASSERT_FALSE(vescbridge::shouldEnter(vescbridge::kBootMagic, false));
  TEST_ASSERT_FALSE(vescbridge::shouldEnter(0x12345678, false));
}

void test_vesc_bridge_plain_restart_starts_normal_firmware() {
  // /api/reboot, OTA restart or a second restart in bridge mode (flag cleared)
  TEST_ASSERT_FALSE(vescbridge::shouldEnter(0, true));
  TEST_ASSERT_FALSE(vescbridge::shouldEnter(vescbridge::kBootMagic ^ 1, true));
}

void test_vesc_bridge_led_blinks_while_waiting() {
  TEST_ASSERT_TRUE(vescbridge::ledOn(false, 0));
  TEST_ASSERT_TRUE(vescbridge::ledOn(false, 499));
  TEST_ASSERT_FALSE(vescbridge::ledOn(false, 500));
  TEST_ASSERT_FALSE(vescbridge::ledOn(false, 999));
  TEST_ASSERT_TRUE(vescbridge::ledOn(false, 1000));
}

void test_vesc_bridge_led_steady_when_connected() {
  TEST_ASSERT_TRUE(vescbridge::ledOn(true, 0));
  TEST_ASSERT_TRUE(vescbridge::ledOn(true, 500));
  TEST_ASSERT_TRUE(vescbridge::ledOn(true, 999));
}

void test_api_vesc_bridge_start_success() {
  vescbridge::StartReply reply = vescbridge::startReply(true);
  TEST_ASSERT_EQUAL(200, reply.status);
  JsonDocument doc;
  TEST_ASSERT_FALSE(deserializeJson(doc, reply.body));
  TEST_ASSERT_TRUE(doc["success"].is<bool>());
  TEST_ASSERT_TRUE(doc["success"].as<bool>());
  TEST_ASSERT_TRUE(doc["message"].is<const char*>());
  TEST_ASSERT_TRUE(doc["port"].is<int>());
  TEST_ASSERT_EQUAL(vescbridge::kTcpPort, doc["port"].as<int>());
}

void test_api_vesc_bridge_refused_while_motor_runs() {
  vescbridge::StartReply reply = vescbridge::startReply(false);
  TEST_ASSERT_EQUAL(409, reply.status);
  JsonDocument doc;
  TEST_ASSERT_FALSE(deserializeJson(doc, reply.body));
  TEST_ASSERT_TRUE(doc["success"].is<bool>());
  TEST_ASSERT_FALSE(doc["success"].as<bool>());
  TEST_ASSERT_EQUAL_STRING("Motor must be off", doc["error"].as<const char*>());
  TEST_ASSERT_FALSE(doc["port"].is<int>());
}

void test_vesc_bridge_first_source_owns_vesc() {
  vescbridge::SourceArbiter arbiter;
  TEST_ASSERT_EQUAL(vescbridge::kNone, arbiter.owner(0));
  TEST_ASSERT_TRUE(arbiter.accept(vescbridge::kUsb, 100));
  TEST_ASSERT_EQUAL(vescbridge::kUsb, arbiter.owner(100));
  TEST_ASSERT_TRUE(arbiter.accept(vescbridge::kUsb, 200));
}

void test_vesc_bridge_second_source_is_rejected_while_owner_active() {
  vescbridge::SourceArbiter arbiter;
  arbiter.accept(vescbridge::kTcp, 1000);
  TEST_ASSERT_FALSE(arbiter.accept(vescbridge::kUsb, 1000 + vescbridge::kHandoverIdleMs - 1));
  TEST_ASSERT_EQUAL(vescbridge::kTcp, arbiter.owner(1000 + vescbridge::kHandoverIdleMs - 1));
}

void test_vesc_bridge_rejected_data_does_not_extend_ownership() {
  vescbridge::SourceArbiter arbiter;
  arbiter.accept(vescbridge::kTcp, 0);
  arbiter.accept(vescbridge::kUsb, 2000);
  TEST_ASSERT_EQUAL(vescbridge::kNone, arbiter.owner(vescbridge::kHandoverIdleMs));
}

void test_vesc_bridge_handover_after_idle() {
  vescbridge::SourceArbiter arbiter;
  arbiter.accept(vescbridge::kTcp, 0);
  TEST_ASSERT_EQUAL(vescbridge::kNone, arbiter.owner(vescbridge::kHandoverIdleMs));
  TEST_ASSERT_TRUE(arbiter.accept(vescbridge::kUsb, vescbridge::kHandoverIdleMs));
  TEST_ASSERT_EQUAL(vescbridge::kUsb, arbiter.owner(vescbridge::kHandoverIdleMs));
  TEST_ASSERT_FALSE(arbiter.accept(vescbridge::kTcp, vescbridge::kHandoverIdleMs + 1));
}

void test_vesc_bridge_tcp_disconnect_releases_vesc() {
  vescbridge::SourceArbiter arbiter;
  arbiter.accept(vescbridge::kTcp, 500);
  arbiter.release(vescbridge::kUsb);  // Not the owner: no effect
  TEST_ASSERT_EQUAL(vescbridge::kTcp, arbiter.owner(600));
  arbiter.release(vescbridge::kTcp);
  TEST_ASSERT_EQUAL(vescbridge::kNone, arbiter.owner(600));
  TEST_ASSERT_TRUE(arbiter.accept(vescbridge::kUsb, 600));
}

void test_vesc_bridge_arbiter_survives_millis_overflow() {
  vescbridge::SourceArbiter arbiter;
  arbiter.accept(vescbridge::kUsb, 0xFFFFFF00u);
  TEST_ASSERT_EQUAL(vescbridge::kUsb, arbiter.owner(0x00000100u));
  TEST_ASSERT_FALSE(arbiter.accept(vescbridge::kTcp, 0x00000100u));
}

void runVescBridgeTests() {
  RUN_TEST(test_vesc_bridge_first_source_owns_vesc);
  RUN_TEST(test_vesc_bridge_second_source_is_rejected_while_owner_active);
  RUN_TEST(test_vesc_bridge_rejected_data_does_not_extend_ownership);
  RUN_TEST(test_vesc_bridge_handover_after_idle);
  RUN_TEST(test_vesc_bridge_tcp_disconnect_releases_vesc);
  RUN_TEST(test_vesc_bridge_arbiter_survives_millis_overflow);
  RUN_TEST(test_vesc_bridge_enters_after_requested_software_reset);
  RUN_TEST(test_vesc_bridge_power_on_starts_normal_firmware);
  RUN_TEST(test_vesc_bridge_plain_restart_starts_normal_firmware);
  RUN_TEST(test_vesc_bridge_led_blinks_while_waiting);
  RUN_TEST(test_vesc_bridge_led_steady_when_connected);
  RUN_TEST(test_api_vesc_bridge_start_success);
  RUN_TEST(test_api_vesc_bridge_refused_while_motor_runs);
}
