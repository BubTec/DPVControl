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

void runVescBridgeTests() {
  RUN_TEST(test_vesc_bridge_enters_after_requested_software_reset);
  RUN_TEST(test_vesc_bridge_power_on_starts_normal_firmware);
  RUN_TEST(test_vesc_bridge_plain_restart_starts_normal_firmware);
  RUN_TEST(test_vesc_bridge_led_blinks_while_waiting);
  RUN_TEST(test_vesc_bridge_led_steady_when_connected);
  RUN_TEST(test_api_vesc_bridge_start_success);
  RUN_TEST(test_api_vesc_bridge_refused_while_motor_runs);
}
