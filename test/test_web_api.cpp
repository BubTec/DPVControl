#define ARDUINOJSON_ENABLE_PROGMEM 0
#define ARDUINOJSON_ENABLE_FLASH_STRING 0
#include <unity.h>
#include <math.h>
#include <string.h>
#include "ArduinoJson_config.h"
#include "ArduinoJson.h"
#include "../src/webApiLogic.h"
#include "../src/envLogic.h"

void test_api_unknown_paths_are_api_paths() {
  TEST_ASSERT_TRUE(webapi::isApiPath("/api/session-csv?session=session_0001.bin"));
  TEST_ASSERT_TRUE(webapi::isApiPath("/api/motor"));
  TEST_ASSERT_FALSE(webapi::isApiPath("/"));
  TEST_ASSERT_FALSE(webapi::isApiPath("/apifoo"));
  TEST_ASSERT_FALSE(webapi::isApiPath("/generate_204"));
  TEST_ASSERT_FALSE(webapi::isApiPath(nullptr));
}

void test_api_unknown_endpoint_returns_404_json() {
  webapi::Reply reply = webapi::notFoundReply();
  TEST_ASSERT_EQUAL(404, reply.status);
  JsonDocument doc;
  TEST_ASSERT_FALSE(deserializeJson(doc, reply.body));
  TEST_ASSERT_TRUE(doc["success"].is<bool>());
  TEST_ASSERT_FALSE(doc["success"].as<bool>());
  TEST_ASSERT_EQUAL_STRING("Unknown API endpoint", doc["error"].as<const char*>());
}

void test_api_csv_footer_empty_when_complete() {
  char buf[160];
  webapi::csvFooter(buf, sizeof(buf), 229, 0, 229, 10000);
  TEST_ASSERT_EQUAL_STRING("", buf);
}

void test_api_csv_footer_reports_skipped_rows() {
  // Old firmware wrote one fake row with 12.5 V into each session ("Exported 0 of 1")
  char buf[160];
  webapi::csvFooter(buf, sizeof(buf), 0, 1, 1, 10000);
  TEST_ASSERT_EQUAL_STRING("# Skipped 1 invalid rows\r\n", buf);
}

void test_api_csv_footer_reports_limit() {
  char buf[160];
  webapi::csvFooter(buf, sizeof(buf), 10000, 2, 12000, 10000);
  TEST_ASSERT_EQUAL_STRING(
      "# Skipped 2 invalid rows\r\n# Export limited to 10000 rows, 1998 rows not exported\r\n",
      buf);
}

static void parseSessionInfo(JsonDocument& doc, const char* name, bool current, long startMs,
                             long endMs, long datapoints) {
  char buf[384];
  TEST_ASSERT_TRUE(
      webapi::sessionInfoJson(buf, sizeof(buf), name, current, startMs, endMs, datapoints) > 0);
  TEST_ASSERT_FALSE(deserializeJson(doc, buf));
  const char* fields[] = {"filename", "displayName", "sessionNumber", "splitInfo"};
  for (const char* field : fields) {
    TEST_ASSERT_TRUE(doc[field].is<const char*>());
  }
  TEST_ASSERT_TRUE(doc["isCurrent"].is<bool>());
  const char* numbers[] = {"startMs", "endMs", "durationSeconds", "datapoints"};
  for (const char* field : numbers) {
    TEST_ASSERT_TRUE(doc[field].is<long>());
    TEST_ASSERT_TRUE(doc[field].as<long>() >= 0);
  }
}

void test_api_session_info_part() {
  JsonDocument doc;
  // Part 02 of session 5: 64 KiB of rows over 70 minutes
  parseSessionInfo(doc, "session_0005-02.bin", false, 3600000, 7800000, 819);
  TEST_ASSERT_EQUAL_STRING("session_0005-02.bin", doc["filename"]);
  TEST_ASSERT_EQUAL_STRING("Session 0005 (Part 02)", doc["displayName"]);
  TEST_ASSERT_EQUAL_STRING("0005", doc["sessionNumber"]);
  TEST_ASSERT_EQUAL_STRING("02", doc["splitInfo"]);
  TEST_ASSERT_FALSE(doc["isCurrent"].as<bool>());
  TEST_ASSERT_EQUAL(3600000, doc["startMs"].as<long>());
  TEST_ASSERT_EQUAL(7800000, doc["endMs"].as<long>());
  TEST_ASSERT_EQUAL(4200, doc["durationSeconds"].as<long>());
  TEST_ASSERT_EQUAL(819, doc["datapoints"].as<long>());
}

void test_api_session_info_current_without_rows() {
  // The current session file does not exist until the first row is written
  JsonDocument doc;
  parseSessionInfo(doc, "session_0006.bin", true, 123, 456, 0);
  TEST_ASSERT_EQUAL_STRING("Session 0006 (Current)", doc["displayName"]);
  TEST_ASSERT_EQUAL_STRING("", doc["splitInfo"]);
  TEST_ASSERT_TRUE(doc["isCurrent"].as<bool>());
  TEST_ASSERT_EQUAL(0, doc["startMs"].as<long>());
  TEST_ASSERT_EQUAL(0, doc["durationSeconds"].as<long>());
}

void test_api_session_info_rejects_inconsistent_span() {
  JsonDocument doc;
  parseSessionInfo(doc, "session_0001.bin", false, 9000, 1000, 2);
  TEST_ASSERT_EQUAL(0, doc["durationSeconds"].as<long>());
}

void test_api_session_info_buffer_too_small() {
  char buf[16];
  TEST_ASSERT_EQUAL(
      -1, webapi::sessionInfoJson(buf, sizeof(buf), "session_0001.bin", false, 0, 1000, 1));
}

void test_env_valid_reading() {
  TEST_ASSERT_TRUE(env::isValidReading(21.5, 46.8));
  TEST_ASSERT_TRUE(env::isValidReading(-5.0, 30.0));
}

void test_env_invalid_readings() {
  TEST_ASSERT_FALSE(env::isValidReading(NAN, 46.8));
  TEST_ASSERT_FALSE(env::isValidReading(21.5, NAN));
  TEST_ASSERT_FALSE(env::isValidReading(0.0, 0.0));  // Failed reading of firmware <= 2.0.27
  TEST_ASSERT_FALSE(env::isValidReading(21.5, 101.0));
  TEST_ASSERT_FALSE(env::isValidReading(21.5, -1.0));
  TEST_ASSERT_FALSE(env::isValidReading(120.0, 40.0));
}

void test_env_change_detection() {
  TEST_ASSERT_TRUE(env::changed(48.0, 46.0, 1.0));
  TEST_ASSERT_FALSE(env::changed(46.5, 46.0, 1.0));
  TEST_ASSERT_TRUE(env::changed(46.0, NAN, 1.0));  // First valid reading after a failure
  TEST_ASSERT_TRUE(env::changed(NAN, 46.0, 1.0));
  TEST_ASSERT_FALSE(env::changed(NAN, NAN, 1.0));
}

void runWebApiTests() {
  RUN_TEST(test_api_unknown_paths_are_api_paths);
  RUN_TEST(test_api_unknown_endpoint_returns_404_json);
  RUN_TEST(test_api_csv_footer_empty_when_complete);
  RUN_TEST(test_api_csv_footer_reports_skipped_rows);
  RUN_TEST(test_api_csv_footer_reports_limit);
  RUN_TEST(test_api_session_info_part);
  RUN_TEST(test_api_session_info_current_without_rows);
  RUN_TEST(test_api_session_info_rejects_inconsistent_span);
  RUN_TEST(test_api_session_info_buffer_too_small);
  RUN_TEST(test_env_valid_reading);
  RUN_TEST(test_env_invalid_readings);
  RUN_TEST(test_env_change_detection);
}
