#define ARDUINOJSON_ENABLE_PROGMEM 0
#define ARDUINOJSON_ENABLE_FLASH_STRING 0
#include <unity.h>
#include <math.h>
#include <string>
#include <vector>
#include "ArduinoJson_config.h"
#include "ArduinoJson.h"
#include "../src/sessionDataLogic.h"
#include "../src/recentRow.h"

namespace {

// Same fields as LogdataRow in src/datalog.h
struct Row {
  long timestamp;
  float tempMotor;
  float tempMosfet;
  float batteryVoltage;
  float current;
  float avgMotorCurrent;
  float erpm;
  float dutyCycle;
  float temperature;
  float humidity;
  int16_t batteryLevel;
  int16_t vescFault;
  int leakSensorFront;
  int leakSensorBack;
  int leakAlarmPersistent;
  int ledBrightness;
  int leftButton;
  int rightButton;
  int beeperEnabled;
  int beeperActive;
  unsigned long totalUptime;
};

std::vector<Row> makeRows(int count, long intervalMs) {
  std::vector<Row> rows;
  for (int i = 0; i < count; i++) {
    Row r = {};
    r.timestamp = 5000 + i * intervalMs;
    r.tempMotor = 20.5f + i * 0.01f;
    r.tempMosfet = 25.25f;
    r.batteryVoltage = 54.0f - i * 0.005f;
    r.current = 3.3f;
    r.avgMotorCurrent = 4.1f;
    r.erpm = 1000.0f + i;
    r.dutyCycle = 0.42f;
    r.temperature = i % 7 == 0 ? NAN : 21.0f;  // Some failed DHT22 readings
    r.humidity = 45.0f;
    r.batteryLevel = 80;
    r.vescFault = i == 0 ? 5 : 0;
    r.ledBrightness = 70;
    r.leftButton = i % 2;
    r.beeperEnabled = 1;
    r.totalUptime = 1000 + i;
    if (i % 11 == 5)
      r.leftButton = 7;  // Corrupted row
    rows.push_back(r);
  }
  return rows;
}

struct Output {
  std::string json;
  int pauses = 0;
  int points = 0;
};

Output run(const std::vector<Row>& rows, int failAt = -1) {
  Output out;
  auto readRow = [&rows, failAt](int index, Row& row) {
    if (index < 0 || index >= static_cast<int>(rows.size()) || index == failAt)
      return false;
    row = rows[index];
    return true;
  };
  auto write = [&out](const char* text, size_t length) { out.json.append(text, length); };
  auto pause = [&out]() { out.pauses++; };
  out.points =
      sessiondata::writeSessionData<Row>(static_cast<int>(rows.size()), readRow, write, pause);
  return out;
}

}  // namespace

void test_session_data_chart_plan() {
  sessiondata::ChartPlan p = sessiondata::chartPlan(0, 0);
  TEST_ASSERT_EQUAL(500, p.targetPoints);
  TEST_ASSERT_EQUAL(1, p.skipInterval);
  p = sessiondata::chartPlan(12, 5);  // Short session: at least 10 points
  TEST_ASSERT_EQUAL(10, p.targetPoints);
  TEST_ASSERT_EQUAL(1, p.skipInterval);
  p = sessiondata::chartPlan(600, 1200);  // One point per 3 s
  TEST_ASSERT_EQUAL(200, p.targetPoints);
  TEST_ASSERT_EQUAL(6, p.skipInterval);
  p = sessiondata::chartPlan(7200, 1440);  // 2 h at 5 s: capped
  TEST_ASSERT_EQUAL(500, p.targetPoints);
  TEST_ASSERT_EQUAL(3, p.skipInterval);
}

void test_session_data_spans_entire_session() {
  std::vector<Row> rows = makeRows(1200, 500);  // Stress ride: 10 min at 0.5 s
  Output out = run(rows);
  JsonDocument doc;
  TEST_ASSERT_FALSE(deserializeJson(doc, out.json));
  TEST_ASSERT_EQUAL(rows.front().timestamp, doc["meta"]["realStartTimestamp"].as<long>());
  TEST_ASSERT_EQUAL(rows.back().timestamp, doc["meta"]["realEndTimestamp"].as<long>());
  TEST_ASSERT_EQUAL(1200, doc["meta"]["totalDatapoints"].as<int>());
  TEST_ASSERT_EQUAL(599, doc["meta"]["realDurationSeconds"].as<int>());
  TEST_ASSERT_EQUAL(199, doc["meta"]["chartDatapoints"].as<int>());
  TEST_ASSERT_EQUAL(7, doc["meta"]["skipInterval"].as<int>());
  JsonArray data = doc["data"].as<JsonArray>();
  TEST_ASSERT_EQUAL(out.points, static_cast<int>(data.size()));
  TEST_ASSERT_EQUAL(172, out.points);
  TEST_ASSERT_EQUAL(rows.front().timestamp, data[0]["timestamp"].as<long>());
  TEST_ASSERT_EQUAL(rows.back().timestamp, data[data.size() - 1]["timestamp"].as<long>());
  for (JsonObject p : data) {
    TEST_ASSERT_TRUE(p["leftButton"].as<int>() == 0 || p["leftButton"].as<int>() == 1);
    TEST_ASSERT_TRUE(p["temperature"].isNull() || p["temperature"].is<float>());
    TEST_ASSERT_TRUE(p["batteryVoltage"].as<float>() > 20.0f);
  }
}

void test_session_data_keeps_short_faults_from_skipped_rows() {
  std::vector<Row> rows = makeRows(820, 5000);  // 500-point target, 2 rows per group.
  rows[700].vescFault = 5;
  rows[701].vescFault = 6;
  rows[817].vescFault = 7;  // After the previous end of the chart.
  rows[818].vescFault = 5;  // The final point uses the timestamp of row 819.
  rows[819].leftButton = 0;
  JsonDocument doc;
  TEST_ASSERT_FALSE(deserializeJson(doc, run(rows).json));
  JsonArray data = doc["data"].as<JsonArray>();
  TEST_ASSERT_EQUAL(410, data.size());
  TEST_ASSERT_EQUAL(6, data[350]["vescFault"].as<int>());
  TEST_ASSERT_EQUAL(0, data[351]["vescFault"].as<int>());
  TEST_ASSERT_EQUAL(7, data[408]["vescFault"].as<int>());
  TEST_ASSERT_EQUAL(5, data[409]["vescFault"].as<int>());
  TEST_ASSERT_EQUAL(rows.back().timestamp, data[409]["timestamp"].as<long>());
}

void test_session_data_vesc_fault() {
  std::vector<Row> rows = makeRows(20, 5000);
  JsonDocument doc;
  TEST_ASSERT_FALSE(deserializeJson(doc, run(rows).json));
  TEST_ASSERT_TRUE(doc["data"][0]["vescFault"].is<int>());
  TEST_ASSERT_EQUAL(5, doc["data"][0]["vescFault"].as<int>());
  TEST_ASSERT_EQUAL(0, doc["data"][1]["vescFault"].as<int>());
}

void test_session_data_reads_rows_of_older_firmware() {
  // batteryLevel was a 32 bit int before the fault code moved into its upper half
  const int32_t oldLevel = 85;
  Row row = {};
  memcpy(&row.batteryLevel, &oldLevel, sizeof(oldLevel));
  TEST_ASSERT_EQUAL(85, row.batteryLevel);
  TEST_ASSERT_EQUAL(0, row.vescFault);
}

void test_session_data_pauses_while_reading() {
  // Without pauses the webserver task starved the idle task and the watchdog reset the device
  std::vector<Row> rows = makeRows(1440, 5000);
  Output out = run(rows);
  TEST_ASSERT_EQUAL(rows.size() / sessiondata::kYieldEveryRows, out.pauses);
}

void test_session_data_empty_session() {
  std::vector<Row> rows;
  Output out = run(rows);
  TEST_ASSERT_EQUAL(0, out.points);
  JsonDocument doc;
  TEST_ASSERT_FALSE(deserializeJson(doc, out.json));
  TEST_ASSERT_EQUAL(0, doc["data"].as<JsonArray>().size());
  TEST_ASSERT_EQUAL(0, doc["meta"]["totalDatapoints"].as<int>());
}

void test_session_data_skips_unreadable_rows() {
  std::vector<Row> rows = makeRows(30, 1000);
  Output out = run(rows, 4);
  JsonDocument doc;
  TEST_ASSERT_FALSE(deserializeJson(doc, out.json));
  for (JsonObject p : doc["data"].as<JsonArray>()) {
    TEST_ASSERT_NOT_EQUAL(rows[4].timestamp, p["timestamp"].as<long>());
  }
  TEST_ASSERT_EQUAL(out.points, static_cast<int>(doc["data"].as<JsonArray>().size()));
}

void test_recent_row_keeps_all_values() {
  std::vector<Row> rows = makeRows(20, 5000);
  for (int bit = 0; bit < 7; bit++) {  // One flag at a time, so swapped fields are found
    Row& r = rows[bit];
    r.leakSensorFront = bit == 0;
    r.leakSensorBack = bit == 1;
    r.leakAlarmPersistent = bit == 2;
    r.leftButton = bit == 3;
    r.rightButton = bit == 4;
    r.beeperEnabled = bit == 5;
    r.beeperActive = bit == 6;
  }
  rows[1].current = -12.345f;
  rows[1].erpm = -15800.5f;
  rows[1].batteryLevel = -1;
  rows[1].ledBrightness = 100;
  rows[1].timestamp = 2147483647L;
  rows[1].totalUptime = 4294967295UL;

  std::vector<Row> unpacked;
  for (const Row& row : rows) {
    unpacked.push_back(unpackRow<Row>(packRow(row)));
  }
  rows[16].leftButton = 1;  // Was 7 (corrupted): every value except 0 counts as on
  for (size_t i = 0; i < rows.size(); i++) {
    JsonDocument before;
    JsonDocument after;
    sessiondata::fillPoint(before.to<JsonObject>(), rows[i]);
    sessiondata::fillPoint(after.to<JsonObject>(), unpacked[i]);
    std::string expected;
    std::string actual;
    serializeJson(before, expected);
    serializeJson(after, actual);
    TEST_ASSERT_EQUAL_STRING(expected.c_str(), actual.c_str());
  }
  TEST_ASSERT_TRUE(isnan(unpacked[0].temperature));  // Failed DHT22 reading
}

void runSessionDataTests() {
  RUN_TEST(test_session_data_chart_plan);
  RUN_TEST(test_session_data_spans_entire_session);
  RUN_TEST(test_session_data_keeps_short_faults_from_skipped_rows);
  RUN_TEST(test_session_data_vesc_fault);
  RUN_TEST(test_session_data_reads_rows_of_older_firmware);
  RUN_TEST(test_session_data_pauses_while_reading);
  RUN_TEST(test_session_data_empty_session);
  RUN_TEST(test_session_data_skips_unreadable_rows);
  RUN_TEST(test_recent_row_keeps_all_values);
}
