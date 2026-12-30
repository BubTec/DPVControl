#define ARDUINOJSON_ENABLE_PROGMEM 0
#define ARDUINOJSON_ENABLE_FLASH_STRING 0
#include <unity.h>
#include "ArduinoJson_config.h"
#include "ArduinoJson.h"
#include "mock_arduino.h"
#include "mock_spiffs.h"
#include "mock_dhtesp.h"
#include "mock_webserver.h"
#include "mock_hardware.h"
#include "../src/webserver.h"
#include "../src/ota_update.h"
#include "../src/auto_update.h"
#include "../src/humidityLogic.h"
#include "../src/vescLinkLogic.h"
#include "../src/vescFault.h"
#include "../src/healthLogic.h"
#include <vector>
#include <string>

// Mock client for testing
class MockClient {
public:
  String response;
  String method;
  String url;

  void setMethod(const char* m) { method = m; }
  void setUrl(const char* u) { url = u; }
  void print(const char* str) { response = response + String(str); }
  void println(const char* str) { response = response + String(str) + "\n"; }
};

void setUp(void) {
  mockResponse = "";
}

void tearDown(void) {
  mockResponse = "";
}

void test_api_status() {
  handleApiStatus();
  JsonDocument doc;
  deserializeJson(doc, mockResponse);
  TEST_ASSERT_TRUE(doc["status"].is<const char*>());
  TEST_ASSERT_TRUE(doc["motor"].is<bool>());
  TEST_ASSERT_TRUE(doc["lamp"].is<bool>());
  TEST_ASSERT_TRUE(doc["beeper"].is<bool>());

  // Extended status fields
  TEST_ASSERT_TRUE(doc["beeperEnabled"].is<bool>());
  TEST_ASSERT_TRUE(doc["beeperActive"].is<bool>());
  TEST_ASSERT_TRUE(doc["batteryLevel"].is<int>());
  TEST_ASSERT_TRUE(doc["leakAlarmPersistent"].is<bool>());
  TEST_ASSERT_TRUE(doc["leakAlarmFrontPersistent"].is<bool>());
  TEST_ASSERT_TRUE(doc["leakAlarmBackPersistent"].is<bool>());

  // Check new uptime fields
  TEST_ASSERT_TRUE_MESSAGE(doc.containsKey("uptime"), "Missing uptime field in status API");
  TEST_ASSERT_TRUE_MESSAGE(doc.containsKey("totalUptime"),
                           "Missing totalUptime field in status API");
  TEST_ASSERT_TRUE(doc["uptime"].is<unsigned long>());
  TEST_ASSERT_TRUE(doc["totalUptime"].is<unsigned long>());
}

void test_api_motor() {
  handleApiMotor();
  TEST_ASSERT_EQUAL_STRING("{\"success\":true}", mockResponse.c_str());
}

void test_api_lamp() {
  handleApiLamp();
  TEST_ASSERT_EQUAL_STRING("{\"success\":true}", mockResponse.c_str());
}

void test_api_beeper() {
  handleApiBeeper();
  TEST_ASSERT_EQUAL_STRING("{\"success\":true}", mockResponse.c_str());
}

void test_api_settings() {
  handleApiSettings();
  JsonDocument doc;
  deserializeJson(doc, mockResponse);
  TEST_ASSERT_TRUE(doc["motorEnabled"].is<bool>());
  TEST_ASSERT_TRUE(doc["lampEnabled"].is<bool>());
  TEST_ASSERT_TRUE(doc["beeperEnabled"].is<bool>());
  TEST_ASSERT_TRUE(doc["motorDuration"].is<int>());
  TEST_ASSERT_TRUE(doc["lampDuration"].is<int>());
  TEST_ASSERT_TRUE(doc["beeperDuration"].is<int>());

  // STA/AP fields
  TEST_ASSERT_TRUE(doc["staSSID"].is<const char*>());
  TEST_ASSERT_TRUE(doc["staPassword"].is<const char*>());
  TEST_ASSERT_TRUE(doc["apAutoOffMinutes"].is<int>());
  TEST_ASSERT_TRUE(doc["apManualOverride"].is<bool>());

  TEST_ASSERT_TRUE(doc["logLevel"].is<int>());

  // Tail humidity warning
  TEST_ASSERT_TRUE(doc["humidityWarnPercent"].is<int>());
  TEST_ASSERT_TRUE(humidity::isValidWarnPercent(doc["humidityWarnPercent"].as<int>()));
  TEST_ASSERT_TRUE(doc["humidityWarnDelaySeconds"].is<int>());
  TEST_ASSERT_TRUE(humidity::isValidDelaySeconds(doc["humidityWarnDelaySeconds"].as<int>()));
}

void test_status_api_humidity_warning_field() {
  handleApiStatus();
  JsonDocument doc;
  TEST_ASSERT_FALSE(deserializeJson(doc, mockResponse));
  TEST_ASSERT_TRUE(doc["humidityWarning"].is<bool>());
  TEST_ASSERT_TRUE(doc["humidity"].is<float>() || doc["humidity"].isNull());
}

void test_status_api_stability_fields() {
  handleApiStatus();
  JsonDocument doc;
  TEST_ASSERT_FALSE(deserializeJson(doc, mockResponse));
  TEST_ASSERT_TRUE(doc["vescLink"].is<const char*>());
  TEST_ASSERT_TRUE(vesclink::isValidName(doc["vescLink"].as<const char*>()));
  TEST_ASSERT_TRUE(doc["batteryLevelKnown"].is<bool>());
  TEST_ASSERT_TRUE(doc["resetReason"].is<const char*>());
  TEST_ASSERT_TRUE(doc["unexpectedResets"].is<unsigned int>());
  TEST_ASSERT_TRUE(doc["freeHeap"].is<unsigned int>());
  TEST_ASSERT_TRUE(doc["minFreeHeap"].is<unsigned int>());
  TEST_ASSERT_TRUE(doc["minFreeHeap"].as<unsigned int>() <= doc["freeHeap"].as<unsigned int>());
  // Every reason the firmware can report
  const char* reason = doc["resetReason"].as<const char*>();
  bool known = false;
  for (int r = health::kResetUnknown; r <= health::kResetSdio; r++) {
    known =
        known || strcmp(reason, health::resetReasonName(static_cast<health::ResetReason>(r))) == 0;
  }
  TEST_ASSERT_TRUE(known);
}

void test_status_api_vesc_fault_fields() {
  handleApiStatus();
  JsonDocument doc;
  TEST_ASSERT_FALSE(deserializeJson(doc, mockResponse));
  const char* fields[][2] = {{"vescFault", "vescFaultName"},
                             {"vescLastFault", "vescLastFaultName"}};
  for (auto& field : fields) {
    TEST_ASSERT_TRUE(doc[field[0]].is<uint8_t>());
    TEST_ASSERT_TRUE(doc[field[1]].is<const char*>());
    TEST_ASSERT_EQUAL_STRING(vescfault::name(doc[field[0]].as<uint8_t>()),
                             doc[field[1]].as<const char*>());
  }
}

void test_vesc_fault_names() {
  TEST_ASSERT_EQUAL_STRING("NONE", vescfault::name(0));
  TEST_ASSERT_EQUAL_STRING("ABS_OVER_CURRENT", vescfault::name(4));
  TEST_ASSERT_EQUAL_STRING("OVER_TEMP_FET", vescfault::name(5));
  TEST_ASSERT_EQUAL_STRING("OVER_TEMP_MOTOR", vescfault::name(6));
  TEST_ASSERT_EQUAL_STRING("PHASE_FILTER", vescfault::name(27));
  TEST_ASSERT_EQUAL_STRING("THROTTLE_RANGE", vescfault::name(34));
  TEST_ASSERT_EQUAL_STRING("UNKNOWN", vescfault::name(35));
  TEST_ASSERT_EQUAL_STRING("UNKNOWN", vescfault::name(255));
}

void test_settings_humidity_values_rejected_outside_range() {
  // POST /api/settings answers {"success":false} when validateSettings() rejects these
  TEST_ASSERT_FALSE(humidity::isValidWarnPercent(30));
  TEST_ASSERT_FALSE(humidity::isValidWarnPercent(100));
  TEST_ASSERT_FALSE(humidity::isValidDelaySeconds(0));
  TEST_ASSERT_FALSE(humidity::isValidDelaySeconds(3600));
}

void test_api_version() {
  handleApiVersion();
  JsonDocument doc;
  deserializeJson(doc, mockResponse);
  TEST_ASSERT_TRUE(doc["version"].is<const char*>());
}

void test_api_leak_alarm_reset_all() {
  handleApiLeakAlarmResetAll();
  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, mockResponse);
  TEST_ASSERT_FALSE(error);
  TEST_ASSERT_TRUE(doc["success"].is<bool>());
  TEST_ASSERT_TRUE(doc["success"]);
  TEST_ASSERT_TRUE(doc["message"].is<const char*>());
}

void test_api_leak_alarm_reset_front() {
  handleApiLeakAlarmResetFront();
  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, mockResponse);
  TEST_ASSERT_FALSE(error);
  TEST_ASSERT_TRUE(doc["success"].is<bool>());
  TEST_ASSERT_TRUE(doc["success"]);
  TEST_ASSERT_TRUE(doc["message"].is<const char*>());
}

void test_api_leak_alarm_reset_back() {
  handleApiLeakAlarmResetBack();
  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, mockResponse);
  TEST_ASSERT_FALSE(error);
  TEST_ASSERT_TRUE(doc["success"].is<bool>());
  TEST_ASSERT_TRUE(doc["success"]);
  TEST_ASSERT_TRUE(doc["message"].is<const char*>());
}

void test_status_api_uptime_fields() {
  // Test that status API includes uptime fields (prevents bug where uptime was
  // missing)
  setMockMillis(60000);  // 1 minute uptime
  bootTimeSeconds = 0;

  handleApiStatus();

  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, mockResponse);
  TEST_ASSERT_FALSE(error);

  // Check that uptime fields exist (this would have caught the missing uptime
  // bug)
  TEST_ASSERT_TRUE_MESSAGE(doc.containsKey("uptime"), "Status API missing uptime field");
  TEST_ASSERT_TRUE_MESSAGE(doc.containsKey("totalUptime"), "Status API missing totalUptime field");

  // Check that they are numeric
  TEST_ASSERT_TRUE(doc["uptime"].is<unsigned long>());
  TEST_ASSERT_TRUE(doc["totalUptime"].is<unsigned long>());
}

void test_status_api_all_required_fields() {
  // Test that all expected status fields are present
  handleApiStatus();

  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, mockResponse);
  TEST_ASSERT_FALSE(error);

  // Required fields that frontend expects
  const char* requiredFields[] = {"status", "uptime", "totalUptime", "motor",      "lamp",
                                  "beeper", "erpm",   "leftButton",  "rightButton"};

  for (int i = 0; i < 9; i++) {
    TEST_ASSERT_TRUE_MESSAGE(doc.containsKey(requiredFields[i]),
                             ("Missing required field: " + String(requiredFields[i])).c_str());
  }
}

void test_status_api_storage_fields() {
  handleApiStatus();
  JsonDocument doc;
  TEST_ASSERT_FALSE(deserializeJson(doc, mockResponse));
  TEST_ASSERT_TRUE(doc["loggingActive"].is<bool>());
  TEST_ASSERT_TRUE(doc["storageTotalBytes"].is<unsigned long>());
  TEST_ASSERT_TRUE(doc["storageUsedBytes"].is<unsigned long>());
  TEST_ASSERT_TRUE(doc["storageUsedBytes"].as<unsigned long>() <=
                   doc["storageTotalBytes"].as<unsigned long>());
}

void test_api_responses_are_valid_json() {
  // Test that all API endpoints return valid JSON (prevents malformed
  // responses)

  // Test status API
  handleApiStatus();
  JsonDocument statusDoc;
  TEST_ASSERT_FALSE(deserializeJson(statusDoc, mockResponse));

  mockResponse = "";

  // Test motor API
  handleApiMotor();
  JsonDocument motorDoc;
  TEST_ASSERT_FALSE(deserializeJson(motorDoc, mockResponse));

  mockResponse = "";

  // Test lamp API
  handleApiLamp();
  JsonDocument lampDoc;
  TEST_ASSERT_FALSE(deserializeJson(lampDoc, mockResponse));

  mockResponse = "";

  // Test version API
  handleApiVersion();
  JsonDocument versionDoc;
  TEST_ASSERT_FALSE(deserializeJson(versionDoc, mockResponse));
}

class BufferClient {
public:
  explicit BufferClient(std::vector<uint8_t> data) : data_(std::move(data)) {}

  bool connected() { return pos_ < data_.size(); }
  int available() { return (int)(data_.size() - pos_); }

  int read() {
    if (pos_ >= data_.size())
      return -1;
    return data_[pos_++];
  }

  int read(uint8_t* buf, size_t size) {
    if (pos_ >= data_.size())
      return 0;
    size_t remaining = data_.size() - pos_;
    size_t toCopy = size < remaining ? size : remaining;
    memcpy(buf, data_.data() + pos_, toCopy);
    pos_ += toCopy;
    return (int)toCopy;
  }

private:
  std::vector<uint8_t> data_;
  size_t pos_ = 0;
};

class MockUpdateWriter : public ota::IUpdateWriter {
public:
  bool begin(size_t size) override {
    (void)size;
    begun = true;
    return true;
  }

  size_t write(const uint8_t* data, size_t len) override {
    written.insert(written.end(), data, data + len);
    return len;
  }

  bool end(bool evenIfRemaining) override {
    (void)evenIfRemaining;
    ended = true;
    return true;
  }

  void abort() override { aborted = true; }
  bool hasError() const override { return false; }

  bool begun = false;
  bool ended = false;
  bool aborted = false;
  std::vector<uint8_t> written;
};

static std::vector<uint8_t> buildMultipart(const std::string& boundary, const std::string& filename,
                                           size_t payloadBytes) {
  std::string body;
  body += "--" + boundary + "\r\n";
  body += "Content-Disposition: form-data; name=\"firmware\"; filename=\"" + filename + "\"\r\n";
  body += "Content-Type: application/octet-stream\r\n";
  body += "\r\n";
  body += std::string(payloadBytes, 'A');
  body += "\r\n--" + boundary + "--\r\n";

  return std::vector<uint8_t>(body.begin(), body.end());
}

void test_ota_multipart_success() {
  const std::string boundary = "BOUNDARY123";
  const auto data = buildMultipart(boundary, "firmware.bin", 110 * 1024);
  BufferClient client(data);
  MockUpdateWriter writer;

  ota::MultipartUploadResult res =
      ota::streamMultipartFirmwareToUpdate(client, data.size(), boundary.c_str(), writer);
  TEST_ASSERT_TRUE(res.success);
  TEST_ASSERT_TRUE(writer.begun);
  TEST_ASSERT_TRUE(writer.ended);
  TEST_ASSERT_FALSE(writer.aborted);
  TEST_ASSERT_EQUAL(110 * 1024, (int)writer.written.size());
}

void test_ota_reject_small_file() {
  const std::string boundary = "BOUNDARY123";
  const auto data = buildMultipart(boundary, "firmware.bin", 10 * 1024);
  BufferClient client(data);
  MockUpdateWriter writer;

  ota::MultipartUploadResult res =
      ota::streamMultipartFirmwareToUpdate(client, data.size(), boundary.c_str(), writer);
  TEST_ASSERT_FALSE(res.success);
  TEST_ASSERT_TRUE(writer.aborted);
}

void test_ota_reject_wrong_extension() {
  const std::string boundary = "BOUNDARY123";
  const auto data = buildMultipart(boundary, "firmware.txt", 110 * 1024);
  BufferClient client(data);
  MockUpdateWriter writer;

  ota::MultipartUploadResult res =
      ota::streamMultipartFirmwareToUpdate(client, data.size(), boundary.c_str(), writer);
  TEST_ASSERT_FALSE(res.success);
  TEST_ASSERT_FALSE(writer.begun);
}

// Builds a multipart body whose payload is raw binary (NULs and high bytes), which a
// String-based parser would corrupt. The payload alternates 0x00/0xFF and never contains
// the closing boundary bytes.
static std::vector<uint8_t> buildMultipartBinary(const std::string& boundary, size_t payloadBytes) {
  std::vector<uint8_t> body;
  auto append = [&](const char* s) { body.insert(body.end(), s, s + strlen(s)); };
  append(("--" + boundary + "\r\n").c_str());
  append("Content-Disposition: form-data; name=\"firmware\"; filename=\"firmware.bin\"\r\n");
  append("Content-Type: application/octet-stream\r\n");
  append("\r\n");
  for (size_t i = 0; i < payloadBytes; i++) {
    body.push_back((i % 2) == 0 ? 0x00 : 0xFF);
  }
  append(("\r\n--" + boundary + "--\r\n").c_str());
  return body;
}

void test_ota_multipart_binary_safe() {
  const std::string boundary = "BOUNDARY123";
  const size_t payloadBytes = 110 * 1024;
  const auto data = buildMultipartBinary(boundary, payloadBytes);
  BufferClient client(data);
  MockUpdateWriter writer;

  ota::MultipartUploadResult res =
      ota::streamMultipartFirmwareToUpdate(client, data.size(), boundary.c_str(), writer);
  TEST_ASSERT_TRUE(res.success);
  TEST_ASSERT_TRUE(writer.begun);
  TEST_ASSERT_TRUE(writer.ended);
  TEST_ASSERT_FALSE(writer.aborted);
  TEST_ASSERT_EQUAL((int)payloadBytes, (int)writer.written.size());

  // Byte-exact comparison: a String-based parser would truncate at the first NUL.
  std::vector<uint8_t> expected(payloadBytes);
  for (size_t i = 0; i < payloadBytes; i++) {
    expected[i] = (i % 2 == 0) ? 0x00 : 0xFF;
  }
  TEST_ASSERT_TRUE(writer.written == expected);
}

void test_firmware_url_validation() {
  TEST_ASSERT_TRUE(autoupdate::firmwareUrlIsValid(
      "https://github.com/BubTec/DPVControl/releases/download/v3.0.5/firmware.bin"));
  TEST_ASSERT_FALSE(autoupdate::firmwareUrlIsValid(
      "https://github.com/BubTec/DPVControl/releases/download/v3.0.4/firmware.bin"));
  TEST_ASSERT_FALSE(autoupdate::firmwareUrlIsValid(
      "https://github.com/Other/DPVControl/releases/download/v3.0.5/firmware.bin"));
  TEST_ASSERT_TRUE(
      autoupdate::releaseAssetRedirectIsValid("https://release-assets.githubusercontent.com/path"));
  TEST_ASSERT_FALSE(autoupdate::releaseAssetRedirectIsValid(
      "https://release-assets.githubusercontent.com.example.org/path"));
  TEST_ASSERT_FALSE(autoupdate::firmwareUrlIsValid(
      "http://github.com/BubTec/DPVControl/firmware.bin"));  // not https
  TEST_ASSERT_FALSE(autoupdate::firmwareUrlIsValid(
      "https://github.com/BubTec/DPVControl/firmware.txt"));  // wrong extension
  TEST_ASSERT_FALSE(autoupdate::firmwareUrlIsValid(""));      // too short
  TEST_ASSERT_FALSE(autoupdate::firmwareUrlIsValid("ftp://example.com/firmware.bin"));
  TEST_ASSERT_FALSE(autoupdate::firmwareUrlIsValid(
      "https://github.com/x/firmware.bin/extra"));  // does not end in .bin
}

void test_parse_firmware_update_request() {
  String url;
  String error;

  TEST_ASSERT_TRUE(autoupdate::parseFirmwareUpdateRequest(
      "{\"url\":\"https://github.com/BubTec/DPVControl/releases/download/v3.0.5/firmware.bin\"}",
      url, error));
  TEST_ASSERT_EQUAL_STRING(
      "https://github.com/BubTec/DPVControl/releases/download/v3.0.5/firmware.bin", url.c_str());

  TEST_ASSERT_FALSE(autoupdate::parseFirmwareUpdateRequest(
      "{\"url\":\"http://insecure/firmware.bin\"}", url, error));
  TEST_ASSERT_FALSE(autoupdate::parseFirmwareUpdateRequest(
      "{\"url\":\"https://github.com/x/firmware.txt\"}", url, error));
  TEST_ASSERT_FALSE(autoupdate::parseFirmwareUpdateRequest("not json", url, error));
  TEST_ASSERT_FALSE(autoupdate::parseFirmwareUpdateRequest("{}", url, error));
}

void runLedBarTests();        // test_ledbar.cpp
void runFlashPolicyTests();   // test_flash_policy.cpp
void runMotorCommandTests();  // test_motor_command.cpp
void runVescCommandTests();   // test_vesc_command.cpp
void runVescProtocolTests();  // test_vesc_protocol.cpp
void runVescBridgeTests();    // test_vesc_bridge.cpp
void runBatteryTests();       // test_battery.cpp
void runStorageTests();       // test_storage.cpp
void runWebApiTests();        // test_web_api.cpp
void runHumidityTests();      // test_humidity.cpp
void runTurboTests();         // test_turbo.cpp
void runReverseTests();       // test_reverse.cpp
void runStandbyTests();       // test_standby.cpp

void runRemoteControlTests();  // test_remote_control.cpp
void runStabilityTests();      // test_stability.cpp
void runLeverTests();          // test_lever.cpp
void runSessionDataTests();    // test_session_data.cpp

int main(int argc, char** argv) {
  UNITY_BEGIN();
  RUN_TEST(test_api_status);
  RUN_TEST(test_api_motor);
  RUN_TEST(test_api_lamp);
  RUN_TEST(test_api_beeper);
  RUN_TEST(test_api_settings);
  RUN_TEST(test_api_version);
  RUN_TEST(test_status_api_uptime_fields);
  RUN_TEST(test_status_api_all_required_fields);
  RUN_TEST(test_status_api_storage_fields);
  RUN_TEST(test_status_api_humidity_warning_field);
  RUN_TEST(test_status_api_stability_fields);
  RUN_TEST(test_status_api_vesc_fault_fields);
  RUN_TEST(test_vesc_fault_names);
  RUN_TEST(test_settings_humidity_values_rejected_outside_range);
  RUN_TEST(test_api_responses_are_valid_json);
  RUN_TEST(test_api_leak_alarm_reset_all);
  RUN_TEST(test_api_leak_alarm_reset_front);
  RUN_TEST(test_api_leak_alarm_reset_back);
  RUN_TEST(test_ota_multipart_success);
  RUN_TEST(test_ota_multipart_binary_safe);
  RUN_TEST(test_ota_reject_small_file);
  RUN_TEST(test_ota_reject_wrong_extension);
  RUN_TEST(test_firmware_url_validation);
  RUN_TEST(test_parse_firmware_update_request);
  runLedBarTests();
  runFlashPolicyTests();
  runMotorCommandTests();
  runVescCommandTests();
  runVescProtocolTests();
  runVescBridgeTests();
  runBatteryTests();
  runStorageTests();
  runWebApiTests();
  runHumidityTests();
  runTurboTests();
  runReverseTests();
  runStandbyTests();
  runRemoteControlTests();
  runStabilityTests();
  runLeverTests();
  runSessionDataTests();
  UNITY_END();
  return 0;
}
