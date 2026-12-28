#define ARDUINOJSON_ENABLE_PROGMEM 0
#define ARDUINOJSON_ENABLE_FLASH_STRING 0
#include <unity.h>
#include "ArduinoJson_config.h"
#include "ArduinoJson.h"
#include "../src/motorCommand.h"

using motorcmd::Command;

void test_motor_command_set_speed() {
  Command c = motorcmd::parse("{\"enabled\":true,\"speed\":50}");
  TEST_ASSERT_EQUAL(motorcmd::kSetSpeed, c.kind);
  TEST_ASSERT_EQUAL(50, c.speedPercent);
}

void test_motor_command_tolerates_whitespace() {
  Command c = motorcmd::parse("{ \"enabled\": true, \"speed\": 20 }");
  TEST_ASSERT_EQUAL(motorcmd::kSetSpeed, c.kind);
  TEST_ASSERT_EQUAL(20, c.speedPercent);
}

void test_motor_command_speed_is_clamped() {
  TEST_ASSERT_EQUAL(100, motorcmd::parse("{\"enabled\":true,\"speed\":250}").speedPercent);
}

void test_motor_command_disabled_stops() {
  TEST_ASSERT_EQUAL(motorcmd::kStop, motorcmd::parse("{\"enabled\":false,\"speed\":0}").kind);
  TEST_ASSERT_EQUAL(motorcmd::kStop, motorcmd::parse("{\"enabled\":false,\"speed\":50}").kind);
}

void test_motor_command_enabled_without_speed_stops() {
  TEST_ASSERT_EQUAL(motorcmd::kStop, motorcmd::parse("{\"enabled\":true}").kind);
  TEST_ASSERT_EQUAL(motorcmd::kStop, motorcmd::parse("{\"enabled\":true,\"speed\":0}").kind);
}

void test_motor_command_stop_actions() {
  TEST_ASSERT_EQUAL(motorcmd::kStop,
                    motorcmd::parse("{\"enabled\":true,\"action\":\"stop\"}").kind);
  TEST_ASSERT_EQUAL(motorcmd::kStop,
                    motorcmd::parse("{\"enabled\":false,\"action\":\"emergency_stop\"}").kind);
  // emergency_stop wins even if the client claims enabled
  TEST_ASSERT_EQUAL(motorcmd::kStop,
                    motorcmd::parse("{\"enabled\":true,\"action\":\"emergency_stop\"}").kind);
}

void test_motor_command_step_actions() {
  TEST_ASSERT_EQUAL(motorcmd::kStepUp,
                    motorcmd::parse("{\"enabled\":true,\"action\":\"speed_up\"}").kind);
  TEST_ASSERT_EQUAL(motorcmd::kStepDown,
                    motorcmd::parse("{\"enabled\":true,\"action\":\"speed_down\"}").kind);
}

void test_motor_command_step_action_ignores_speed() {
  Command c = motorcmd::parse("{\"enabled\":true,\"speed\":80,\"action\":\"speed_up\"}");
  TEST_ASSERT_EQUAL(motorcmd::kStepUp, c.kind);
}

void test_motor_command_step_action_disabled_stops() {
  TEST_ASSERT_EQUAL(motorcmd::kStop,
                    motorcmd::parse("{\"enabled\":false,\"action\":\"speed_up\"}").kind);
}

void test_motor_command_invalid_requests() {
  TEST_ASSERT_EQUAL(motorcmd::kInvalid, motorcmd::parse("").kind);
  TEST_ASSERT_EQUAL(motorcmd::kInvalid, motorcmd::parse("not json").kind);
  TEST_ASSERT_EQUAL(motorcmd::kInvalid, motorcmd::parse("[]").kind);
  TEST_ASSERT_EQUAL(motorcmd::kInvalid, motorcmd::parse("{\"speed\":50}").kind);
  TEST_ASSERT_EQUAL(motorcmd::kInvalid, motorcmd::parse("{\"enabled\":\"yes\"}").kind);
  TEST_ASSERT_EQUAL(motorcmd::kInvalid,
                    motorcmd::parse("{\"enabled\":true,\"action\":\"fly\"}").kind);
  TEST_ASSERT_EQUAL(motorcmd::kInvalid, motorcmd::parse("{\"enabled\":true,\"action\":5}").kind);
  TEST_ASSERT_EQUAL(motorcmd::kInvalid, motorcmd::parse(nullptr).kind);
}

void test_motor_command_percent_to_step() {
  TEST_ASSERT_EQUAL(1, motorcmd::percentToStep(1, 10));
  TEST_ASSERT_EQUAL(1, motorcmd::percentToStep(10, 10));
  TEST_ASSERT_EQUAL(5, motorcmd::percentToStep(50, 10));
  TEST_ASSERT_EQUAL(10, motorcmd::percentToStep(100, 10));
  TEST_ASSERT_EQUAL(10, motorcmd::percentToStep(100, 10));
}

void runMotorCommandTests() {
  RUN_TEST(test_motor_command_set_speed);
  RUN_TEST(test_motor_command_tolerates_whitespace);
  RUN_TEST(test_motor_command_speed_is_clamped);
  RUN_TEST(test_motor_command_disabled_stops);
  RUN_TEST(test_motor_command_enabled_without_speed_stops);
  RUN_TEST(test_motor_command_stop_actions);
  RUN_TEST(test_motor_command_step_actions);
  RUN_TEST(test_motor_command_step_action_ignores_speed);
  RUN_TEST(test_motor_command_step_action_disabled_stops);
  RUN_TEST(test_motor_command_invalid_requests);
  RUN_TEST(test_motor_command_percent_to_step);
}
