#define ARDUINOJSON_ENABLE_PROGMEM 0
#define ARDUINOJSON_ENABLE_FLASH_STRING 0
#include <unity.h>
#include "ArduinoJson_config.h"
#include "ArduinoJson.h"
#include "../src/vescBridgeLogic.h"

void test_vesc_bridge_requires_requested_software_reset() {
  TEST_ASSERT_TRUE(vescbridge::shouldEnter(vescbridge::kBootMagic, true));
  TEST_ASSERT_FALSE(vescbridge::shouldEnter(vescbridge::kBootMagic, false));
  TEST_ASSERT_FALSE(vescbridge::shouldEnter(0, true));
  TEST_ASSERT_FALSE(vescbridge::shouldEnter(vescbridge::kBootMagic ^ 1, true));
}

void test_vesc_bridge_led_blinks_only_while_waiting() {
  TEST_ASSERT_TRUE(vescbridge::ledOn(false, 499));
  TEST_ASSERT_FALSE(vescbridge::ledOn(false, 500));
  TEST_ASSERT_FALSE(vescbridge::ledOn(false, 999));
  TEST_ASSERT_TRUE(vescbridge::ledOn(false, 1000));
  TEST_ASSERT_TRUE(vescbridge::ledOn(true, 500));
}

void test_api_vesc_bridge_start_success() {
  vescbridge::StartReply reply = vescbridge::startReply(true, true);
  TEST_ASSERT_EQUAL(200, reply.status);
  JsonDocument doc;
  TEST_ASSERT_FALSE(deserializeJson(doc, reply.body));
  TEST_ASSERT_TRUE(doc["success"].is<bool>());
  TEST_ASSERT_TRUE(doc["success"].as<bool>());
  TEST_ASSERT_TRUE(doc["message"].is<const char*>());
  TEST_ASSERT_TRUE(doc["port"].is<int>());
  TEST_ASSERT_EQUAL(65102, doc["port"].as<int>());
}

static void checkStartError(vescbridge::StartReply reply, int status, const char* message) {
  TEST_ASSERT_EQUAL(status, reply.status);
  JsonDocument doc;
  TEST_ASSERT_FALSE(deserializeJson(doc, reply.body));
  TEST_ASSERT_TRUE(doc["success"].is<bool>());
  TEST_ASSERT_FALSE(doc["success"].as<bool>());
  TEST_ASSERT_TRUE(doc["error"].is<const char*>());
  TEST_ASSERT_EQUAL_STRING(message, doc["error"].as<const char*>());
  TEST_ASSERT_FALSE(doc["port"].is<int>());
}

void test_api_vesc_bridge_refused_while_motor_runs() {
  checkStartError(vescbridge::startReply(false, true), 409, "Motor must be off");
}

void test_api_vesc_bridge_requires_secured_wifi() {
  checkStartError(vescbridge::startReply(true, false), 403,
                  "Configure secured Wi-Fi for the VESC bridge");
}

void test_vesc_bridge_tcp_keeps_late_replies() {
  vescbridge::Session session;
  session.begin(100);
  TEST_ASSERT_TRUE(session.claim(vescbridge::kTcp));
  TEST_ASSERT_FALSE(session.expired(100 + vescbridge::kWaitForHostMs));
  TEST_ASSERT_FALSE(session.claim(vescbridge::kUsb));
  TEST_ASSERT_EQUAL(vescbridge::kTcp, session.owner());
}

void test_vesc_bridge_usb_keeps_late_replies() {
  vescbridge::Session session;
  session.begin(0);
  TEST_ASSERT_TRUE(session.claim(vescbridge::kUsb));
  TEST_ASSERT_FALSE(session.expired(12000));
  TEST_ASSERT_FALSE(session.claim(vescbridge::kTcp));
  TEST_ASSERT_EQUAL(vescbridge::kUsb, session.owner());
  session.activity(12000);
  TEST_ASSERT_FALSE(session.expired(12000 + vescbridge::kWaitForHostMs - 1));
  TEST_ASSERT_TRUE(session.expired(12000 + vescbridge::kWaitForHostMs));
}

void test_vesc_bridge_wait_for_first_host_survives_millis_overflow() {
  vescbridge::Session session;
  uint32_t start = UINT32_MAX - 100;
  session.begin(start);
  TEST_ASSERT_FALSE(session.expired(start + vescbridge::kWaitForHostMs - 1));
  TEST_ASSERT_TRUE(session.expired(start + vescbridge::kWaitForHostMs));
}

void test_vesc_bridge_tcp_has_reconnect_window() {
  vescbridge::Session session;
  TEST_ASSERT_TRUE(session.claim(vescbridge::kTcp));
  session.disconnectTcp(500);
  TEST_ASSERT_EQUAL(vescbridge::kNone, session.owner());
  uint32_t deadline = 500 + vescbridge::kReconnectMs;
  TEST_ASSERT_FALSE(session.expired(deadline - 1));
  TEST_ASSERT_TRUE(session.expired(deadline));
  TEST_ASSERT_TRUE(session.claim(vescbridge::kTcp));
  TEST_ASSERT_FALSE(session.expired(deadline));
}

void test_vesc_bridge_refuses_open_or_default_ap() {
  const char* factory = "factory-test";
  TEST_ASSERT_FALSE(vescbridge::privateApPassword("", factory));
  TEST_ASSERT_FALSE(vescbridge::privateApPassword("short", factory));
  TEST_ASSERT_FALSE(vescbridge::privateApPassword(factory, factory));
  TEST_ASSERT_TRUE(vescbridge::privateApPassword("configured-test", factory));
}

void test_vesc_bridge_accepts_only_peers_in_its_subnet() {
  const uint32_t address = 0xc0a80201;  // 192.168.2.1
  const uint32_t mask = 0xffffff00;
  TEST_ASSERT_TRUE(vescbridge::localPeer(address, mask, 0xc0a802fe));
  TEST_ASSERT_FALSE(vescbridge::localPeer(address, mask, 0xc0a80101));
  TEST_ASSERT_FALSE(vescbridge::localPeer(address, 0, 0xc0a80101));
}

void test_vesc_bridge_discovery_uses_current_interface_address() {
  char message[48];
  int length = vescbridge::discoveryMessage(message, sizeof(message), "4.3.2.1");
  TEST_ASSERT_EQUAL_STRING("DPVControl VESC::4.3.2.1::65102", message);
  TEST_ASSERT_EQUAL_UINT(strlen(message), length);
  vescbridge::discoveryMessage(message, sizeof(message), "192.168.2.47");
  TEST_ASSERT_EQUAL_STRING("DPVControl VESC::192.168.2.47::65102", message);
  TEST_ASSERT_EQUAL_UINT(65109, vescbridge::kDiscoveryPort);
  TEST_ASSERT_EQUAL_UINT(1000, vescbridge::kDiscoveryIntervalMs);
}

void runVescBridgeTests() {
  RUN_TEST(test_vesc_bridge_requires_requested_software_reset);
  RUN_TEST(test_vesc_bridge_led_blinks_only_while_waiting);
  RUN_TEST(test_api_vesc_bridge_start_success);
  RUN_TEST(test_api_vesc_bridge_refused_while_motor_runs);
  RUN_TEST(test_api_vesc_bridge_requires_secured_wifi);
  RUN_TEST(test_vesc_bridge_tcp_keeps_late_replies);
  RUN_TEST(test_vesc_bridge_usb_keeps_late_replies);
  RUN_TEST(test_vesc_bridge_wait_for_first_host_survives_millis_overflow);
  RUN_TEST(test_vesc_bridge_tcp_has_reconnect_window);
  RUN_TEST(test_vesc_bridge_refuses_open_or_default_ap);
  RUN_TEST(test_vesc_bridge_accepts_only_peers_in_its_subnet);
  RUN_TEST(test_vesc_bridge_discovery_uses_current_interface_address);
}
