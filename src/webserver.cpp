// Copyright 2025 BubTec
#include "webserver.h"
#include "log.h"
#include "data_upload.h"
#include "datalog.h"      // Include datalogger headers
#include "constants.h"    // For PIN definitions
#include "beep.h"         // For beeper settings
#include "settings.h"     // For DPV settings system
#include "motor.h"        // For motor control functions
#include "ledLamp.h"      // For lamp control functions
#include "ledBar.h"       // For LED bar functions
#include <LittleFS.h>     // Add missing LittleFS include
#include <ArduinoJson.h>  // For JSON parsing
#include "motorCommand.h"
#include "button.h"
#include <algorithm>  // For min() and max()
#include <climits>
#include <memory>
#include <WiFi.h>
#include <WebServer.h>
#include "main.h"                // For dhtSensor global variable
#include "battery.h"             // For batteryLevel global variable
#include "embedded_webserver.h"  // For embedded file serving
#include "other.h"               // For leak alarm functions
#include "vesc_task.h"           // Include VESC task interface
#include "ota_update.h"
#include "auto_update.h"
#include "flash_guard.h"
#include "wifi_manager.h"
#include "vesc_bridge.h"
#include "vescBridgeLogic.h"
#include "vescFault.h"
#include "storage.h"
#include "storageLogic.h"
#include "webApiLogic.h"
#include "sessionDataLogic.h"
#include "envLogic.h"
#include "leakAlarmLogic.h"
#include "system_health.h"

#ifndef UNITTEST
#include <Update.h>
#endif

// Include embedded files registry if available
#ifdef __has_include
#if __has_include("generated/embedded_files_registry.h")
#include "generated/embedded_files_registry.h"
#define HAS_EMBEDDED_FILES
#endif
#endif

// External variables
extern int LED_State;                 // From ledLamp.cpp
extern int currentMotorStep;          // From motor.cpp
extern MotorState motorState;         // From motor.cpp
extern unsigned long lastActionTime;  // From main.cpp
extern bool remoteControlActive;      // From motor.cpp - for remote control mode

// External function declarations
extern void wakeUp();                             // From motor.cpp
extern void setBarSpeed(int speed);               // From ledBar.cpp
extern void setLEDState(int state);               // From ledLamp.cpp
extern void setBarLED(int level);                 // From ledBar.cpp
extern int getTotalDataPoints(String timeRange);  // From datalog.cpp
extern String* listSessionFiles(int* count);      // From datalog.cpp
extern String getCurrentSessionFile();            // From datalog.cpp
extern unsigned long getTotalUptime();            // From datalog.cpp

// Task handle for the webserver task
TaskHandle_t webserverTaskHandle = NULL;

// DNS Server for captive portal
const byte DNS_PORT = 53;
// Delay before WiFi and the web server start, so the vehicle is ready first
static const uint32_t WEB_START_DELAY_MS = 2000;
IPAddress apIP(4, 3, 2, 1);
DNSServer dnsServer;
WiFiServer server(80);

// Flag to check if SPIFFS is mounted
bool spiffsInitialized = false;

// Ambient temperature/humidity without a valid DHT reading: empty CSV field, JSON null
static String envCsv(float value, bool valid) {
  return valid ? String(value, 1) : String("");
}

static String envJson(float value, bool valid) {
  return valid ? String(value) : String("null");
}

// Appends "key":value to a JSON object under construction. Calls to these small functions need
// much less flash than concatenating the strings at every place.
static void addField(String& json, const char* key, const String& value) {
  if (json[json.length() - 1] != '{')
    json += ',';
  json += '"';
  json += key;
  json += "\":";
  json += value;
}

template <class T>
static void __attribute__((noinline)) addNumber(String& json, const char* key, T value) {
  addField(json, key, String(value));
}

static void addBool(String& json, const char* key, bool value) {
  addField(json, key, value ? "true" : "false");
}

static void addText(String& json, const char* key, const String& value) {
  addField(json, key, "\"" + value + "\"");
}

// Appends one CSV cell with its separator
static void addCell(String& row, const String& value) {
  row += value;
  row += ',';
}

static void addCell(String& row, int value) {
  addCell(row, String(value));
}

static void addCell(String& row, float value, int decimals) {
  addCell(row, String(value, decimals));
}

/**
 * Generate JSON list of all available sessions sorted with newest first.
 * Every part is listed with its time span; the web UI joins the parts of a session.
 * Reads only the RAM session index: opening every file here blocked the main loop for seconds.
 */
String generateSessionListJson() {
  const int kMax = storage::SessionIndex::kMaxSessions + 1;  // + current session without rows
  std::unique_ptr<storage::SessionSpan[]> spans(new (std::nothrow) storage::SessionSpan[kMax]);
  if (!spans)
    return "[]";
  int count = sessionIndexCopy(spans.get(), kMax - 1);

  String current = getCurrentSessionFile();
  const char* currentBase = storage::baseName(current.c_str());
  bool currentListed = false;
  for (int i = 0; i < count; i++) {
    currentListed = currentListed || strcmp(spans[i].name, currentBase) == 0;
  }
  // The current session file does not exist until its first row is written
  if (!currentListed && storage::isSessionFile(currentBase)) {
    storage::SessionSpan& s = spans[count++];
    strncpy(s.name, currentBase, sizeof(s.name) - 1);
    s.name[sizeof(s.name) - 1] = '\0';
    s.startMs = 0;
    s.endMs = 0;
    s.rows = 0;
  }

  // Current session first, then newest first (session number, then split part)
  auto rank = [currentBase](const storage::SessionSpan& s) {
    return strcmp(s.name, currentBase) == 0 ? LONG_MAX : storage::sessionOrderKey(s.name);
  };
  storage::SessionSpan* firstSpan = spans.get();
  std::sort(firstSpan, firstSpan + count,
            [&rank](const storage::SessionSpan& a, const storage::SessionSpan& b) {
              return rank(a) > rank(b);
            });

  String json;
  json.reserve(count * 200 + 2);
  json += "[";
  for (int i = 0; i < count; i++) {
    char entry[384];
    const storage::SessionSpan& s = spans[i];
    if (webapi::sessionInfoJson(entry, sizeof(entry), s.name, strcmp(s.name, currentBase) == 0,
                                s.startMs, s.endMs, s.rows) < 0)
      continue;
    if (json.length() > 1)
      json += ",";
    json += entry;
  }
  json += "]";
  return json;
}

/**
 * Stream the chart data of one session (GET /api/sessions/{file}/data) to the client.
 * Written point by point with pauses, see sessionDataLogic.h.
 */
void streamSessionDataJson(WiFiClient& client, const String& sessionFile) {
  String fullPath = sessionFile;
  if (!sessionFile.startsWith("/datalog/")) {
    fullPath = "/datalog/" + sessionFile;
  }
  log(("Session data request - File: " + sessionFile + ", Full path: " + fullPath).c_str());

  File file = LittleFS.exists(fullPath) ? LittleFS.open(fullPath, "r") : File();
  if (!file) {
    log("Session file not found or not readable");
    sendHttpResponse(client, 200, "application/json",
                     "{\"data\":[],\"meta\":{\"error\":\"File not found\"}}");
    return;
  }

  client.println("HTTP/1.1 200 OK");
  client.println("Content-Type: application/json");
  client.println("Connection: close");
  client.println();

  int totalRows = file.size() / sizeof(LogdataRow);
  auto readRow = [&file](int index, LogdataRow& row) {
    size_t offset = index * sizeof(LogdataRow);
    return (file.position() == offset || file.seek(offset)) &&
           file.read(reinterpret_cast<uint8_t*>(&row), sizeof(LogdataRow)) == sizeof(LogdataRow);
  };
  auto write = [&client](const char* text, size_t length) {
    client.write(reinterpret_cast<const uint8_t*>(text), length);
  };
  auto pause = []() { vTaskDelay(1); };
  int points = sessiondata::writeSessionData<LogdataRow>(totalRows, readRow, write, pause);
  file.close();

  log(("Session data sent - Rows: " + String(totalRows) + ", Data points: " + String(points))
          .c_str());
}

// HTML files are now served from LittleFS data directory instead of embedded code

// Helper function to send a HTTP response
void sendHttpResponse(WiFiClient& client, int statusCode, const char* contentType,
                      const char* content) {
  client.print("HTTP/1.1 ");
  client.print(statusCode);
  client.print(" ");

  // Status message based on code
  switch (statusCode) {
    case 200:
      client.println("OK");
      break;
    case 302:
      client.println("Found");
      break;
    case 400:
      client.println("Bad Request");
      break;
    case 404:
      client.println("Not Found");
      break;
    default:
      client.println("OK");
  }

  client.print("Content-Type: ");
  client.println(contentType);

  if (statusCode == 302) {
    client.print("Location: http://");
    client.println(apIP.toString());
    client.println("Cache-Control: no-cache, no-store, must-revalidate");
    client.println("Pragma: no-cache");
    client.println("Expires: -1");
  }

  client.print("Content-Length: ");
  client.println(strlen(content));
  client.println("Connection: close");
  client.println();
  client.println(content);
}

static void sendJson(WiFiClient& client, int statusCode, const char* json) {
  sendHttpResponse(client, statusCode, "application/json", json);
}

static void sendJson(WiFiClient& client, int statusCode, const String& json) {
  sendJson(client, statusCode, json.c_str());
}

static void sendJsonError(WiFiClient& client, int statusCode, const String& error) {
  sendJson(client, statusCode, "{\"success\":false,\"error\":\"" + error + "\"}");
}

// Captive portal check of a phone or computer: open the web UI
static void sendPortalRedirect(WiFiClient& client) {
  sendHttpResponse(client, 302, "text/html",
                   "<html><head><meta http-equiv='refresh' content='0; "
                   "URL=http://4.3.2.1/'></head><body>Redirecting...</body></html>");
}

/**
 * Reads the request body. Without Content-Length it takes what arrives within fallbackDelayMs.
 * Returns an empty string if the length is invalid or reaches the limit.
 */
static String readBody(WiFiClient& client, const String& contentLength, int limit,
                       unsigned long timeoutMs, unsigned long fallbackDelayMs) {
  String body;
  if (contentLength.length() == 0) {
    delay(fallbackDelayMs);
    while (client.available()) {
      body += static_cast<char>(client.read());
    }
    return body;
  }

  int length = contentLength.toInt();
  if (length <= 0 || length >= limit) {
    log("Request body: invalid Content-Length or too large");
    return body;
  }
  body.reserve(length);
  unsigned long start = millis();
  while (static_cast<int>(body.length()) < length && client.connected() &&
         millis() - start < timeoutMs) {
    if (client.available()) {
      body += static_cast<char>(client.read());
    } else {
      delay(1);
    }
  }
  log("Request body: read " + String(body.length()) + " of " + String(length) + " bytes");
  return body;
}

// The main loop (core 1) executes motor and leak alarm requests. Wait briefly so the reply and
// the next status request show the new state.
static void waitForMainLoop(bool (*pending)(), unsigned long timeoutMs) {
  unsigned long start = millis();
  while (pending() && millis() - start < timeoutMs) {
    delay(1);
  }
  if (pending()) {
    log("Main loop did not take the request in time");
  }
}

static void resetLeakAlarm(WiFiClient& client, int which, const char* reply) {
  requestLeakAlarmReset(which);
  waitForMainLoop(isLeakAlarmResetPending, 500);
  sendJson(client, 200, reply);
}

// Helper function to load file from embedded storage or SPIFFS fallback
bool loadFromEmbeddedOrSPIFFS(WiFiClient& client, const String& path) {
  // First try to load from embedded files
  if (serveEmbeddedFile(client, path.c_str())) {
    return true;
  }

  // Fallback to SPIFFS for backward compatibility
  log("Embedded file not found, trying SPIFFS fallback");
  return loadFromSPIFFS(client, path);
}

// Helper function to load file from SPIFFS and send to client (legacy function)
bool loadFromSPIFFS(WiFiClient& client, const String& path) {
  String dataType = "text/plain";

  // Set the correct dataType based on file extension
  if (path.endsWith(".html"))
    dataType = "text/html";
  else if (path.endsWith(".css"))
    dataType = "text/css";
  else if (path.endsWith(".js"))
    dataType = "application/javascript";
  else if (path.endsWith(".png"))
    dataType = "image/png";
  else if (path.endsWith(".jpg"))
    dataType = "image/jpeg";
  else if (path.endsWith(".ico"))
    dataType = "image/x-icon";

  // Open the file
  File dataFile = LittleFS.open(path.c_str(), "r");

  if (!dataFile) {
    log("Failed to open file");
    return false;
  }

  // HTTP response header
  client.println("HTTP/1.1 200 OK");
  client.print("Content-Type: ");
  client.println(dataType);
  client.println("Connection: close");
  client.println();

  // Stream file to client
  byte buffer[64];
  int bytesRead;

  while ((bytesRead = dataFile.read(buffer, sizeof(buffer))) > 0) {
    client.write(buffer, bytesRead);
  }

  // Close the file
  dataFile.close();
  return true;
}

// Helper function to generate JSON data from datalogger data
String generateDataLoggerJson(int count, String timeRange = "recent") {
  log("generateDataLoggerJson called");
  String countMsg = "Requested count: " + String(count) + ", range: " + timeRange +
                    ", available: " + String(getTotalDataPoints(timeRange));
  log(countMsg.c_str());

  int returnedCount = count;
  const auto dataPoints = getLatestDataPoints(returnedCount);

  // If no data available, return empty array
  if (!dataPoints || getTotalDataPoints(timeRange) == 0) {
    log("No data available, returning empty array");
    return "[]";
  }

  log("Building JSON from real data");
  String json = "[";
  int actualCount = min(returnedCount, getTotalDataPoints(timeRange));

  String actualCountMsg =
      "Building JSON with " + String(actualCount) + " data points from " + timeRange + " range";
  log(actualCountMsg.c_str());

  for (int i = 0; i < actualCount; i++) {
    if (i > 0)
      json += ",";
    const LogdataRow& p = dataPoints[i];
    bool envValid = env::isValidReading(p.temperature, p.humidity);
    json += "{";
    addNumber(json, "timestamp", p.timestamp);
    addNumber(json, "tempMotor", p.tempMotor);
    addNumber(json, "tempMosfet", p.tempMosfet);
    addNumber(json, "batteryVoltage", p.batteryVoltage);
    addNumber(json, "current", p.current);
    addNumber(json, "avgMotorCurrent", p.avgMotorCurrent);
    addNumber(json, "erpm", p.erpm);
    addNumber(json, "dutyCycle", p.dutyCycle);
    addField(json, "temperature", envJson(p.temperature, envValid));
    addField(json, "humidity", envJson(p.humidity, envValid));
    addNumber(json, "batteryLevel", p.batteryLevel);
    addNumber(json, "leakSensorFront", p.leakSensorFront);
    addNumber(json, "leakSensorBack", p.leakSensorBack);
    addNumber(json, "leakAlarmPersistent", p.leakAlarmPersistent);
    addNumber(json, "ledBrightness", p.ledBrightness);
    addNumber(json, "leftButton", p.leftButton);
    addNumber(json, "rightButton", p.rightButton);
    addNumber(json, "beeperEnabled", p.beeperEnabled);
    addNumber(json, "beeperActive", p.beeperActive);
    addNumber(json, "totalUptime", p.totalUptime);
    addNumber(json, "vescFault", p.vescFault);
    json += "}";
  }
  json += "]";

  String jsonLengthMsg = "Generated JSON length: " + String(json.length());
  log(jsonLengthMsg.c_str());

  return json;
}

/**
 * Generate JSON for current DPV settings
 */
String generateSettingsJson() {
  log("generateSettingsJson called");

  JsonDocument doc;

  // Motor and speed settings
  doc["speedSteps"] = currentSettings.speedSteps;
  doc["standbyDelaySeconds"] = currentSettings.standbyDelaySeconds;
  doc["batteryPowerMax"] = currentSettings.batteryPowerMax;
  doc["minSpeedPercent"] = currentSettings.minSpeedPercent;
  doc["maxSpeedRpm"] = currentSettings.maxSpeedRpm;
  doc["speedUpTimeMs"] = currentSettings.speedUpTimeMs;
  doc["speedDownTimeMs"] = currentSettings.speedDownTimeMs;
  doc["maxTimeOverloadedMs"] = currentSettings.maxTimeOverloadedMs;

  // Jam detection
  doc["jamMin"] = currentSettings.jamMin;
  doc["jamDetectionThreshold"] = currentSettings.jamDetectionThreshold;

  // Battery settings
  doc["cellsInSeries"] = currentSettings.cellsInSeries;

  // LED Bar settings
  doc["ledBarNum"] = currentSettings.ledBarNum;
  doc["ledBarBrightness"] = currentSettings.ledBarBrightness;
  doc["ledBarBrightnessSecond"] = currentSettings.ledBarBrightnessSecond;
  doc["ledFrequency"] = currentSettings.ledFrequency;

  // Lamp settings
  doc["lampMaxLevels"] = currentSettings.lampMaxLevels;
  JsonArray lampBrightness = doc["lampBrightness"].to<JsonArray>();
  for (int i = 0; i < 10; i++) {
    lampBrightness.add(currentSettings.lampBrightness[i]);
  }

  // WiFi settings
  doc["wifiSSID"] = currentSettings.wifiSSID;
  doc["wifiPassword"] = currentSettings.wifiPassword;

  // Home network (STA) settings
  doc["staSSID"] = currentSettings.staSSID;
  doc["staPassword"] = currentSettings.staPassword;
  doc["apAutoOffMinutes"] = currentSettings.apAutoOffMinutes;
  doc["apManualOverride"] = currentSettings.apManualOverride;

  // System settings
  doc["beeperEnabled"] = currentSettings.beeperEnabled;
  doc["logLevel"] = currentSettings.logLevel;
  doc["debugLoggingEnabled"] = (currentSettings.logLevel >= 2);
  doc["standbyBlinkStartMinutes"] = currentSettings.standbyBlinkStartMinutes;
  doc["standbyBlinkDurationSeconds"] = currentSettings.standbyBlinkDurationSeconds;
  doc["humidityWarnPercent"] = currentSettings.humidityWarnPercent;
  doc["humidityWarnDelaySeconds"] = currentSettings.humidityWarnDelaySeconds;

  String jsonString;
  serializeJson(doc, jsonString);

  String jsonMsg = "Generated settings JSON, length: " + String(jsonString.length());
  log(jsonMsg.c_str());

  return jsonString;
}

// Takes over one setting if the JSON contains it with the right type
template <class T>
static void __attribute__((noinline)) updateSetting(const JsonDocument& doc, const char* key,
                                                    T& field, int& updated) {
  JsonVariantConst value = doc[key];
  if (!value.is<T>())
    return;
  String message = "Updated " + String(key) + ": " + String(field) + " -> ";
  field = value.as<T>();
  log(message + String(field));
  updated++;
}

// Same for texts. The value is not logged: it can be a password.
static void updateTextSetting(const JsonDocument& doc, const char* key, char* field, size_t size,
                              int& updated) {
  JsonVariantConst value = doc[key];
  if (!value.is<const char*>())
    return;
  strncpy(field, value.as<const char*>(), size - 1);
  field[size - 1] = '\0';
  log("Updated " + String(key));
  updated++;
}

/**
 * Update settings from JSON string
 */
bool updateSettingsFromJson(const String& jsonString) {
  log("updateSettingsFromJson called");
  String logMsg = "JSON length: " + String(jsonString.length());
  log(logMsg.c_str());

  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, jsonString);

  if (error) {
    String errorMsg = "Failed to parse settings JSON: " + String(error.c_str());
    log(errorMsg.c_str());
    return false;
  }

  log("JSON parsed successfully");

  // Create temporary settings structure
  DPVSettings newSettings = currentSettings;

  int updatedFields = 0;
  updateSetting(doc, "speedSteps", newSettings.speedSteps, updatedFields);
  updateSetting(doc, "standbyDelaySeconds", newSettings.standbyDelaySeconds, updatedFields);
  updateSetting(doc, "batteryPowerMax", newSettings.batteryPowerMax, updatedFields);
  updateSetting(doc, "minSpeedPercent", newSettings.minSpeedPercent, updatedFields);
  updateSetting(doc, "maxSpeedRpm", newSettings.maxSpeedRpm, updatedFields);
  updateSetting(doc, "speedUpTimeMs", newSettings.speedUpTimeMs, updatedFields);
  updateSetting(doc, "speedDownTimeMs", newSettings.speedDownTimeMs, updatedFields);
  updateSetting(doc, "maxTimeOverloadedMs", newSettings.maxTimeOverloadedMs, updatedFields);
  updateSetting(doc, "jamMin", newSettings.jamMin, updatedFields);
  updateSetting(doc, "jamDetectionThreshold", newSettings.jamDetectionThreshold, updatedFields);
  updateSetting(doc, "cellsInSeries", newSettings.cellsInSeries, updatedFields);
  updateSetting(doc, "ledBarNum", newSettings.ledBarNum, updatedFields);
  updateSetting(doc, "ledBarBrightness", newSettings.ledBarBrightness, updatedFields);
  updateSetting(doc, "ledBarBrightnessSecond", newSettings.ledBarBrightnessSecond, updatedFields);
  updateSetting(doc, "ledFrequency", newSettings.ledFrequency, updatedFields);
  updateSetting(doc, "lampMaxLevels", newSettings.lampMaxLevels, updatedFields);

  JsonArrayConst lampArray = doc["lampBrightness"];
  if (!lampArray.isNull()) {
    String values = "Updated lampBrightness:";
    for (size_t i = 0; i < 10; i++) {
      if (i < lampArray.size())
        newSettings.lampBrightness[i] = lampArray[i];
      values += " " + String(newSettings.lampBrightness[i]);
    }
    log(values);
    updatedFields++;
  }

  updateTextSetting(doc, "wifiSSID", newSettings.wifiSSID, sizeof(newSettings.wifiSSID),
                    updatedFields);
  updateTextSetting(doc, "wifiPassword", newSettings.wifiPassword, sizeof(newSettings.wifiPassword),
                    updatedFields);
  updateTextSetting(doc, "staSSID", newSettings.staSSID, sizeof(newSettings.staSSID),
                    updatedFields);
  updateTextSetting(doc, "staPassword", newSettings.staPassword, sizeof(newSettings.staPassword),
                    updatedFields);
  if (doc["apAutoOffMinutes"].is<int>()) {
    newSettings.apAutoOffMinutes = static_cast<uint16_t>(doc["apAutoOffMinutes"].as<int>());
    updatedFields++;
  }
  updateSetting(doc, "apManualOverride", newSettings.apManualOverride, updatedFields);
  updateSetting(doc, "beeperEnabled", newSettings.beeperEnabled, updatedFields);
  if (doc["logLevel"].is<int>()) {
    newSettings.logLevel = (uint8_t)doc["logLevel"].as<int>();
    if (newSettings.logLevel > 2)
      newSettings.logLevel = 2;
    newSettings.debugLoggingEnabled = (newSettings.logLevel >= 2);
    updatedFields++;
  } else if (doc["debugLoggingEnabled"].is<bool>()) {
    // Legacy mapping: true -> Info, false -> Error
    bool oldVal = newSettings.debugLoggingEnabled;
    bool legacy = doc["debugLoggingEnabled"].as<bool>();
    newSettings.logLevel = legacy ? 1 : 0;
    newSettings.debugLoggingEnabled = false;
    String msg = "Migrated debugLoggingEnabled: " + String(oldVal ? "true" : "false") +
                 " -> logLevel " + String(newSettings.logLevel);
    log(msg.c_str());
    updatedFields++;
  }
  updateSetting(doc, "standbyBlinkStartMinutes", newSettings.standbyBlinkStartMinutes,
                updatedFields);
  updateSetting(doc, "standbyBlinkDurationSeconds", newSettings.standbyBlinkDurationSeconds,
                updatedFields);
  updateSetting(doc, "humidityWarnPercent", newSettings.humidityWarnPercent, updatedFields);
  updateSetting(doc, "humidityWarnDelaySeconds", newSettings.humidityWarnDelaySeconds,
                updatedFields);

  String summaryMsg = "Total fields updated from JSON: " + String(updatedFields);
  log(summaryMsg.c_str());

  // Validate new settings
  log("Validating new settings...");
  if (!validateSettings(newSettings)) {
    log("ERROR: New settings failed validation!");
    return false;
  }
  log("Settings validation passed");

  // Apply new settings
  log("Applying new settings to currentSettings...");
  currentSettings = newSettings;

  // Call saveSettings()
  saveSettings();

  // Log the new effective lamp settings
  String lampInfo = "NEW LAMP SETTINGS APPLIED - MaxLevels: " + String(getLampMaxLevels());
  for (int i = 0; i <= getLampMaxLevels(); i++) {
    lampInfo += ", L" + String(i) + ":" + String(getLampBrightness(i));
  }
  log(lampInfo.c_str());

  // Log the new effective settings
  char line[160];
  snprintf(line, sizeof(line),
           "NEW MOTOR SETTINGS APPLIED - SpeedSteps: %d, StandbyDelay: %ds, BatteryMax: %dA, "
           "MinSpeed: %.2f, MaxRPM: %.0f",
           getSpeedSteps(), getStandbyDelay(), getBatteryPowerMax(), getMinSpeedPercent(),
           getMaxSpeedRpm());
  log(line);
  snprintf(line, sizeof(line), "MOTOR TIMING - SpeedUp: %dms, SpeedDown: %dms, MaxOverload: %ldms",
           getSpeedUpTime(), getSpeedDownTime(), getMaxTimeOverloaded());
  log(line);
  snprintf(line, sizeof(line), "JAM DETECTION - Min: %.2f, Threshold: %.2f", getJamMin(),
           getJamDetectionThreshold());
  log(line);
  snprintf(line, sizeof(line), "OTHER SETTINGS - Beeper: %s, Debug: %s, LEDBar: %d LEDs",
           getBeeperEnabled() ? "ON" : "OFF", getDebugLoggingEnabled() ? "ON" : "OFF",
           getLedBarNum());
  log(line);

  // Apply settings changes at runtime (no reboot required)
  log("Applying settings changes at runtime...");
  applyLampSettings();    // Update lamp PWM frequency and other lamp settings
  applyLedBarSettings();  // Update LED bar settings

  log("Settings updated and saved successfully - changes applied immediately");
  return true;
}

/**
 * Stream CSV data directly to client to avoid memory issues
 */
void streamSessionCsvData(WiFiClient client, String sessionFile) {
  log(("Starting streaming CSV for session: " + sessionFile).c_str());

  // Ensure we have the full path
  String fullPath = sessionFile;
  if (!sessionFile.startsWith("/datalog/")) {
    fullPath = "/datalog/" + sessionFile;
  }

  String pathMsg = "CSV streaming - File: " + sessionFile + ", Full path: " + fullPath;
  log(pathMsg.c_str());

  // Try to open the session file
  File file = LittleFS.open(fullPath, "r");
  if (!file) {
    String errorMsg = "Failed to open session file: " + sessionFile + " at " + fullPath;
    log(errorMsg.c_str());
    String errorResponse =
        "HTTP/1.1 404 Not Found\r\nContent-Type: text/plain\r\n\r\nError: Could not open session "
        "file " +
        sessionFile;
    client.print(errorResponse);
    return;
  }

  // Calculate how many data points we have
  size_t fileSize = file.size();
  size_t dataPointCount = fileSize / sizeof(LogdataRow);

  String fileSizeMsg = "Session file size: " + String(fileSize) + " bytes, estimated " +
                       String(dataPointCount) + " data points";
  log(fileSizeMsg.c_str());

  // Send HTTP headers for CSV download
  client.print("HTTP/1.1 200 OK\r\n");
  client.print("Content-Type: text/csv\r\n");
  client.print("Content-Disposition: attachment; filename=\"" +
               sessionFile.substring(0, sessionFile.lastIndexOf('.')) + ".csv\"\r\n");
  client.print("Cache-Control: no-cache\r\n");
  client.print("\r\n");

  // Send CSV header
  client.print(
      "Total Uptime (s),Motor Temperature (degC),MOSFET Temperature (degC),Battery Voltage "
      "(V),Input Current (A),Motor Current (A),eRPM,Duty Cycle (%),Ambient Temperature "
      "(degC),Humidity (%),Battery Level (%),Leak Sensor Front,Leak Sensor Back,Leak Alarm "
      "Persistent,LED Brightness (%),Left Button,Right Button,Beeper Enabled,Beeper Active,VESC "
      "Fault Code\r\n");

  LogdataRow dataPoint;
  int exportedPoints = 0;
  int skippedPoints = 0;
  int maxPoints = 10000;  // Much higher limit since we're streaming

  // Stream each data point directly to client
  for (size_t i = 0; i < dataPointCount && exportedPoints < maxPoints; i++) {
    size_t bytesRead = file.read(reinterpret_cast<uint8_t*>(&dataPoint), sizeof(LogdataRow));

    if (bytesRead != sizeof(LogdataRow)) {
      String errorMsg = "Error reading data point " + String(i) + " from session " + sessionFile;
      log(errorMsg.c_str());
      break;
    }

    // Filter out corrupted data points with invalid boolean values
    if (sessiondata::rowValid(dataPoint)) {
      // Build and send CSV row directly (small string, immediately sent)
      bool envValid = env::isValidReading(dataPoint.temperature, dataPoint.humidity);
      String csvRow;
      addCell(csvRow, static_cast<float>(dataPoint.totalUptime), 1);  // Already in seconds
      addCell(csvRow, dataPoint.tempMotor, 1);
      addCell(csvRow, dataPoint.tempMosfet, 1);
      addCell(csvRow, dataPoint.batteryVoltage, 5);
      addCell(csvRow, dataPoint.current, 2);
      addCell(csvRow, dataPoint.avgMotorCurrent, 2);
      addCell(csvRow, dataPoint.erpm, 2);
      addCell(csvRow, dataPoint.dutyCycle * 100, 1);
      addCell(csvRow, envCsv(dataPoint.temperature, envValid));
      addCell(csvRow, envCsv(dataPoint.humidity, envValid));
      addCell(csvRow, dataPoint.batteryLevel);
      addCell(csvRow, dataPoint.leakSensorFront);
      addCell(csvRow, dataPoint.leakSensorBack);
      addCell(csvRow, dataPoint.leakAlarmPersistent);
      addCell(csvRow, dataPoint.ledBrightness);
      addCell(csvRow, dataPoint.leftButton);
      addCell(csvRow, dataPoint.rightButton);
      addCell(csvRow, dataPoint.beeperEnabled);
      addCell(csvRow, dataPoint.beeperActive);
      csvRow += String(dataPoint.vescFault) + "\r\n";

      // Send this row immediately
      client.print(csvRow);

      exportedPoints++;
    } else {
      skippedPoints++;
    }

    // Give other tasks time and check client connection
    if (i % 10 == 0) {
      vTaskDelay(1 / portTICK_PERIOD_MS);
      if (!client.connected()) {
        log("Client disconnected during CSV stream");
        break;
      }
    }

    // Progress logging
    if (exportedPoints % 100 == 0) {
      String progressMsg =
          "Streamed " + String(exportedPoints) + "/" + String(dataPointCount) + " CSV rows";
      log(progressMsg.c_str());
    }
  }

  file.close();

  // Summary footer: corrupted rows and the export limit are reported separately
  char footer[160];
  webapi::csvFooter(footer, sizeof(footer), exportedPoints, skippedPoints,
                    static_cast<int>(dataPointCount), maxPoints);
  client.print(footer);

  String resultMsg = "Completed streaming CSV for " + sessionFile + " with " +
                     String(exportedPoints) + "/" + String(dataPointCount) + " points";
  log(resultMsg.c_str());
}

// Setup the webserver task on Core 0
void setupWebserver() {
  log("Setting up webserver on Core 0");

  // WiFi and the file system are initialized inside the task, after a start delay,
  // so that the vehicle is ready before the web UI is.
  xTaskCreatePinnedToCore(webserverTask,         // Task function
                          "WebserverTask",       // Task name
                          12288,                 // Stack size (bytes)
                          NULL,                  // Task parameters
                          1,                     // Task priority (1 is low)
                          &webserverTaskHandle,  // Task handle
                          0);                    // Core ID (0)

  log("Webserver task created on Core 0");
}

/**
 * Parse HTTP request from client into structured format
 */
HttpRequest parseHttpRequest(WiFiClient& client) {
  HttpRequest request;

  // Wait for data to be available
  unsigned long timeout = millis() + 5000;  // 5 second timeout
  while (!client.available() && millis() < timeout) {
    delay(10);
  }

  // If no data, return empty request
  if (!client.available()) {
    return request;
  }

  // Read request line
  String line = client.readStringUntil('\n');

  // Extract method and path from first line
  int firstSpace = line.indexOf(' ');
  int secondSpace = line.indexOf(' ', firstSpace + 1);

  if (firstSpace != -1 && secondSpace != -1) {
    request.method = line.substring(0, firstSpace);
    request.path = line.substring(firstSpace + 1, secondSpace);
  }

  log(("Request: " + request.method + " " + request.path).c_str());

  // Read headers
  while (client.connected()) {
    line = client.readStringUntil('\n');
    line.trim();

    if (line.startsWith("Host: ")) {
      request.host = line.substring(6);
      log(("Host: " + request.host).c_str());
    }

    if (line.startsWith("Content-Length: ")) {
      request.contentLength = line.substring(16);
    }

    if (line.startsWith("Content-Type: ")) {
      request.contentType = line.substring(14);
    }

    // Empty line indicates end of headers
    if (line.length() == 0) {
      break;
    }
  }

  // Check if this is a captive portal detection request
  request.isCaptivePortalRequest =
      request.host.length() > 0 && !request.host.equals(apIP.toString()) &&
      !request.host.startsWith("4.3.2.") && !request.host.equals("localhost") &&
      !request.host.equals("captive.apple.com");

  return request;
}

#ifndef UNITTEST
class EspUpdateWriter : public ota::IUpdateWriter {
public:
  bool begin(size_t size) override { return Update.begin(size == 0 ? UPDATE_SIZE_UNKNOWN : size); }

  size_t write(const uint8_t* data, size_t len) override {
    FlashWriteGuard guard;
    return Update.write(const_cast<uint8_t*>(data), len);
  }

  bool end(bool evenIfRemaining) override {
    if (motorState != off && motorState != standby)
      return false;
    FlashWriteGuard guard;
    return Update.end(evenIfRemaining);
  }

  void abort() override { Update.abort(); }

  bool hasError() const override { return Update.hasError(); }
};
#endif

// Process HTTP requests
void handleClient(WiFiClient client) {
  // Parse the HTTP request using structured approach
  HttpRequest request = parseHttpRequest(client);

  // If no valid request, close connection and return
  if (request.method.length() == 0) {
    client.stop();
    return;
  }

  // Extract variables for compatibility with existing code
  String method = request.method;
  String path = request.path;
  String host = request.host;
  String contentLength = request.contentLength;
  bool isCaptivePortalRequest = request.isCaptivePortalRequest;

  // Handle the request based on the path
  if (path == "/" || path == "/index.html" || path == "/info.html" || path == "/remote.html" ||
      path == "/settings.html" || (path == "/update" && method == "GET")) {
    // Pages: embedded files or LittleFS fallback
    String file = path == "/" ? String("/index.html") : path;
    if (path == "/update")
      file += ".html";
    if (loadFromEmbeddedOrSPIFFS(client, file)) {
      log("Served " + file);
    } else {
      sendHttpResponse(client, 404, "text/plain", "Page not found");
    }

  } else if (path == "/update" && method == "POST") {
#ifdef UNITTEST
    sendHttpResponse(client, 501, "text/plain", "OTA update not available in UNITTEST build");
#else
    const char* motorError =
        webapi::firmwareUploadMotorError(motorState == off || motorState == standby);
    if (motorError != nullptr) {
      sendHttpResponse(client, 400, "text/plain", motorError);
      return;
    }
    size_t len = static_cast<size_t>(contentLength.toInt());
    String boundary = ota::extractBoundaryFromContentType(request.contentType);
    EspUpdateWriter writer;

    ota::MultipartUploadResult uploadResult =
        ota::streamMultipartFirmwareToUpdate(client, len, boundary, writer);
    if (!uploadResult.success) {
      String msg = "Update failed: " + uploadResult.error + "\n";
      sendHttpResponse(client, 400, "text/plain", msg.c_str());
      return;
    }

    sendHttpResponse(client, 200, "text/plain", "Update OK. Rebooting...\n");
    client.stop();
    delay(500);
    ESP.restart();
#endif

  } else if (path == "/api/data" || path.startsWith("/api/data?")) {
    // API endpoint for datalogger data
    String range = "recent";
    int count = 100;

    // Parse query parameters
    if (path.indexOf("?") != -1) {
      String queryString = path.substring(path.indexOf("?") + 1);

      // Extract count parameter
      int countIndex = queryString.indexOf("count=");
      if (countIndex != -1) {
        String countStr = queryString.substring(countIndex + 6);
        int ampIndex = countStr.indexOf("&");
        if (ampIndex != -1) {
          countStr = countStr.substring(0, ampIndex);
        }
        count = countStr.toInt();
        if (count <= 0 || count > 1000)
          count = 100;  // Limit to reasonable range
      }

      // Extract range parameter
      int rangeIndex = queryString.indexOf("range=");
      if (rangeIndex != -1) {
        String rangeStr = queryString.substring(rangeIndex + 6);
        int ampIndex = rangeStr.indexOf("&");
        if (ampIndex != -1) {
          rangeStr = rangeStr.substring(0, ampIndex);
        }
        range = rangeStr;
      }
    }

    String jsonData = generateDataLoggerJson(count, range);
    sendJson(client, 200, jsonData);

  } else if (path == "/api/status") {
    // API endpoint for system status
    log("API /api/status called");

    // Get VESC data safely
    VescData vescData = getVescData();

    String json = "{";
    addText(json, "status", "ok");
    addNumber(json, "uptime", millis());
    addNumber(json, "totalUptime", getTotalUptime());
    addNumber(json, "dataPoints", getTotalDataPoints("recent"));
    addBool(json, "motor", motorState == on);
    addBool(json, "lamp", LED_State > 0);
    addNumber(json, "lampLevel", LED_State);
    addBool(json, "beeper", getBeeperEnabled());
    addBool(json, "beeperEnabled", getBeeperEnabled());
    addBool(json, "beeperActive", isBeeperActive());
    addNumber(json, "erpm", vescData.rpm);
    addBool(json, "leftButton", leftButtonState == PRESSED);
    addBool(json, "rightButton", rightButtonState == PRESSED);
    addBool(json, "waterSensorFront", leakSensorFront == 1);
    addBool(json, "waterSensorBack", leakSensorBack == 1);
    addBool(json, "leakAlarmPersistent", leakAlarmPersistent == 1);
    addBool(json, "leakAlarmFrontPersistent", leakAlarmFrontPersistent == 1);
    addBool(json, "leakAlarmBackPersistent", leakAlarmBackPersistent == 1);
    addBool(json, "loggingActive", sessionLogWriteOk.load());
    addNumber(json, "storageTotalBytes", storageTotalBytes());
    addNumber(json, "storageUsedBytes", storageUsedBytesCached());

    // Add sensor data for status display
    if (HAS_MOTOR) {
      addNumber(json, "batteryVoltage", vescData.inpVoltage);
      addNumber(json, "motorTemperature", vescData.tempMotor);
      addNumber(json, "mosfetTemperature", vescData.tempMosfet);
      addNumber(json, "current", vescData.avgInputCurrent);
      addNumber(json, "motorCurrent", vescData.avgMotorCurrent);
      addNumber(json, "dutyCycle", vescData.dutyCycleNow);
      addNumber(json, "erpm", vescData.rpm);
    } else {
      // Fallback values if no motor
      json +=
          ",\"batteryVoltage\":48.0,\"motorTemperature\":25.0,\"mosfetTemperature\":30.0,"
          "\"current\":0.0,\"motorCurrent\":0.0,\"dutyCycle\":0.0,\"erpm\":0";
    }

    // Add environmental sensor data
    EnvSample envData = getLatestEnvSample();
    bool envValid = envData.valid && env::isValidReading(envData.temperature, envData.humidity);
    addField(json, "temperature", envJson(envData.temperature, envValid));
    addField(json, "humidity", envJson(envData.humidity, envValid));
    addBool(json, "humidityWarning", isHumidityWarningActive());

    addNumber(json, "batteryLevel", batteryLevel.load());
    addBool(json, "batteryLevelKnown", isBatteryLevelKnown());

    // Stability diagnostics
    addText(json, "vescLink", vesclink::name(getVescLinkStatus()));
    uint8_t vescFault = getVescFault();
    uint8_t vescLastFault = getVescLastFault();
    addNumber(json, "vescFault", vescFault);
    addText(json, "vescFaultName", vescfault::name(vescFault));
    addNumber(json, "vescLastFault", vescLastFault);
    addText(json, "vescLastFaultName", vescfault::name(vescLastFault));
    addText(json, "resetReason", healthResetReasonName());
    addNumber(json, "unexpectedResets", healthUnexpectedResetCount());
    addNumber(json, "freeHeap", healthFreeHeap());
    addNumber(json, "minFreeHeap", healthMinFreeHeap());

    // WiFi status fields
    addText(json, "wifiMode", getWifiModeString());
    addText(json, "staStatus", getStaStatusString());
    addText(json, "apStatus", getApStatusString());
    addText(json, "staSSID", getStaSSID());
    addText(json, "staIP", getStaIpString());
    addText(json, "apIP", getApIpString());

    json += "}";

    sendJson(client, 200, json);

  } else if (path == "/api/sessions") {
    // API endpoint for session list
    log("API /api/sessions called");

    String sessionsJson = generateSessionListJson();
    String sessionsMsg = "Sessions JSON generated - Length: " + String(sessionsJson.length());
    log(sessionsMsg.c_str());

    sendJson(client, 200, sessionsJson);

  } else if (path.startsWith("/api/sessions/") && path.endsWith("/data") && method == "GET") {
    // API endpoint for session data
    String sessionFile = path.substring(14);                           // Remove "/api/sessions/"
    sessionFile = sessionFile.substring(0, sessionFile.length() - 5);  // Remove "/data"

    log(("API session data request for: " + sessionFile).c_str());

    streamSessionDataJson(client, sessionFile);

  } else if (path.startsWith("/api/sessions/") && path.endsWith("/csv") && method == "GET") {
    // API endpoint for session CSV download
    String sessionFile = path.substring(14);                           // Remove "/api/sessions/"
    sessionFile = sessionFile.substring(0, sessionFile.length() - 4);  // Remove "/csv"

    log(("API session CSV request for: " + sessionFile).c_str());

    // Stream CSV data directly to avoid memory issues
    streamSessionCsvData(client, sessionFile);
    return;  // streamSessionCsvData handles client connection

  } else if (path == "/api/settings" && method == "GET") {
    // API endpoint to get current settings
    log("API /api/settings GET called");

    String settingsJson = generateSettingsJson();
    sendJson(client, 200, settingsJson);

  } else if (path == "/api/settings" && method == "POST") {
    // API endpoint to save settings
    log("API /api/settings POST called");

    // The body is not logged: it contains the WiFi passwords
    String body = readBody(client, contentLength, 10240, 3000, 100);
    if (body.length() == 0) {
      log("Settings: Cannot save - empty body");
      const char* error = "No settings data received.";
      sendJsonError(client, 200, error);
    } else if (updateSettingsFromJson(body)) {
      sendJson(client, 200, "{\"success\":true}");
    } else {
      const char* error = "Settings validation or parsing failed. See device log for details.";
      sendJsonError(client, 200, error);
    }

  } else if (path == "/api/settings/restore" && method == "POST") {
    // API endpoint to restore default settings
    log("API /api/settings/restore called");

    restoreDefaultSettings();

    // Apply settings changes at runtime (no reboot required)
    log("Applying default settings at runtime...");
    applyLampSettings();    // Update lamp PWM frequency and other lamp settings
    applyLedBarSettings();  // Update LED bar settings

    sendJson(client, 200, "{\"success\":true}");

  } else if (path == "/api/reboot" && method == "POST") {
    // API endpoint to reboot the system
    log("API /api/reboot called");

    sendJson(client, 200, "{\"success\":true,\"message\":\"Reboot initiated\"}");

    // Close client connection properly before rebooting
    client.stop();

    // Wait a moment to ensure response is sent
    delay(500);

    // Reboot the ESP32
    log("System reboot requested via API - restarting now");
    healthConfirmFirmware();  // Web UI works: an intentional reboot must not roll back
    ESP.restart();

  } else if (path == "/api/vesc-bridge" && method == "POST") {
    // Restart into the VESC bridge mode; power-off returns to the normal firmware
    log("API /api/vesc-bridge called");
    bool motorIdle = (motorState == off || motorState == standby);
    vescbridge::StartReply reply = vescbridge::startReply(motorIdle);
    sendJson(client, reply.status, reply.body);
    if (reply.status != 200) {
      log("VESC bridge refused: motor running");
      return;
    }
    client.stop();
    delay(500);
    vescBridgeRequestStart();
    log("Restarting into VESC bridge mode");
    healthConfirmFirmware();
    ESP.restart();

  } else if (path == "/api/leak-alarm/reset" && method == "POST") {
    // API endpoint to reset ALL persistent leak alarms
    log("API /api/leak-alarm/reset called");

    resetLeakAlarm(client, leakalarm::kResetAll,
                   "{\"success\":true,\"message\":\"All persistent leak alarms cleared\"}");

  } else if (path == "/api/leak-alarm/reset-front" && method == "POST") {
    // API endpoint to reset front sensor persistent leak alarm
    log("API /api/leak-alarm/reset-front called");

    resetLeakAlarm(client, leakalarm::kResetFront,
                   "{\"success\":true,\"message\":\"Front sensor leak alarm cleared\"}");

  } else if (path == "/api/leak-alarm/reset-back" && method == "POST") {
    // API endpoint to reset back sensor persistent leak alarm
    log("API /api/leak-alarm/reset-back called");

    resetLeakAlarm(client, leakalarm::kResetBack,
                   "{\"success\":true,\"message\":\"Back sensor leak alarm cleared\"}");

  } else if (path == "/api/motor" && method == "POST") {
    // API endpoint for motor control
    log("API /api/motor called");

    String body = readBody(client, contentLength, 2048, 2000, 50);
    String bodyMsg = "Motor control body: " + body;
    log(bodyMsg.c_str());

    motorcmd::Command cmd = motorcmd::parse(body.c_str());
    if (cmd.kind == motorcmd::kInvalid) {
      log("Motor control: invalid request");
      sendJson(client, 400, "{\"success\":false,\"error\":\"Invalid motor command\"}");
      return;
    }

    // The main loop changes the motor state; this task only hands over the command
    bool enabled;
    if (cmd.kind == motorcmd::kKeepAlive) {
      remoteControlKeepAlive();
      enabled = remoteControlActive && motorState == on;
    } else {
      requestRemoteMotorCommand(cmd);
      waitForMainLoop(isRemoteMotorCommandPending, 500);
      enabled = cmd.kind != motorcmd::kStop;
    }

    int maxSteps = getSpeedSteps();
    int speedPercent = !enabled ? 0
                       : (cmd.kind == motorcmd::kSetSpeed)
                           ? cmd.speedPercent
                           : (maxSteps > 0 ? (currentMotorStep * 100) / maxSteps : 0);
    String response = "{\"success\":true,\"enabled\":" + String(enabled ? "true" : "false") +
                      ",\"speed\":" + String(speedPercent) +
                      ",\"motorStep\":" + String(currentMotorStep) + "}";
    sendJson(client, 200, response);
  } else if (path == "/api/lamp" && method == "POST") {
    // API endpoint for lamp control
    log("API /api/lamp called");

    String body = readBody(client, contentLength, 2048, 2000, 50);
    String bodyMsg = "Lamp control body: " + body;
    log(bodyMsg.c_str());

    // Extract level value (now direct level 0-maxLevels)
    int requestedLevel = 0;
    int levelIndex = body.indexOf("\"level\":");
    if (levelIndex != -1) {
      String levelStr = body.substring(levelIndex + 8);
      int endIndex = levelStr.indexOf(',');
      if (endIndex == -1)
        endIndex = levelStr.indexOf('}');
      if (endIndex != -1) {
        levelStr = levelStr.substring(0, endIndex);
        requestedLevel = levelStr.toInt();
      }
    }

    // Validate level against current settings
    int maxLevels = getLampMaxLevels();
    int actualLevel = requestedLevel;

    // Validate level range
    if (actualLevel < 0)
      actualLevel = 0;
    if (actualLevel >= maxLevels)
      actualLevel = maxLevels - 1;

    // Integrate with actual LED lamp functions
    String controlMsg = "Remote lamp control - Requested Level: " + String(requestedLevel) +
                        ", Actual Level: " + String(actualLevel);
    log(controlMsg.c_str());

    // Set level safely via request
    requestSetLampLevel(actualLevel);

    String levelMsg = "Remote control set lamp to level " + String(actualLevel) +
                      " (max: " + String(maxLevels - 1) + ")";
    log(levelMsg.c_str());

    String response = "{\"success\":true,\"level\":" + String(actualLevel) +
                      ",\"maxLevels\":" + String(maxLevels) + "}";
    sendJson(client, 200, response);

  } else if (path == "/api/version") {
    // API endpoint for version information
    log("API /api/version called");

    String version = "2.0.0";  // Default version

    // Try to read version from embedded file first, then LittleFS fallback
    bool versionFound = false;
#ifdef HAS_EMBEDDED_FILES
    const EmbeddedFile* versionFile = findEmbeddedFile("version.txt");
    if (versionFile != nullptr) {
      // Read from embedded file
      version = "";
      version.concat(reinterpret_cast<const char*>(versionFile->data), versionFile->size);
      version.trim();  // Remove whitespace
      log("Version read from embedded file");
      versionFound = true;
    }
#endif
    if (!versionFound && LittleFS.exists("/version.txt")) {
      // Fallback to LittleFS
      File versionFileFS = LittleFS.open("/version.txt", "r");
      if (versionFileFS) {
        version = versionFileFS.readString();
        version.trim();  // Remove whitespace
        versionFileFS.close();
        log("Version read from LittleFS");
      }
    }

    // Remove any control characters (newlines, carriage returns, etc.) from version string
    version.replace("\r", "");
    version.replace("\n", "");
    version.replace("\t", "");

    String jsonVersion = "{\"version\":\"" + version + "\"}";
    sendJson(client, 200, jsonVersion);

  } else if (path == "/api/delete-all-sessions" && method == "POST") {
    // API endpoint to delete all session files
    log("API /api/delete-all-sessions called");

    int deleteCount = 0;
    String errorMsg = "";
    bool success = true;

    try {
      // Directly iterate through datalog directory to find all .bin files
      // This avoids the 50-session limit from listSessionFiles()
      File root = LittleFS.open("/datalog");
      if (root && root.isDirectory()) {
        File file = root.openNextFile();
        while (file) {
          String fileName = String(file.name());
          if (!file.isDirectory() && fileName.endsWith(".bin")) {
            String fullPath = "/datalog/" + fileName;
            file.close();  // Close file handle before deletion

            if (LittleFS.exists(fullPath)) {
              FlashWriteGuard guard;
              if (LittleFS.remove(fullPath)) {
                deleteCount++;
                String delMsg = "Deleted session file: " + fullPath;
                log(delMsg.c_str());
              } else {
                errorMsg += "Failed to delete " + fileName + "; ";
                success = false;
              }
            } else {
              errorMsg += "File not found " + fileName + "; ";
            }
          } else {
            file.close();  // Close non-.bin files
          }
          file = root.openNextFile();
        }
        root.close();
        sessionIndexClear();

        // Force creation of new session starting from 0001 after deletion
        if (success && deleteCount > 0) {
          log("Forcing new session creation after delete-all to reset numbering");
          extern void createNewSession(bool forceNewSession);  // From datalog.cpp
          createNewSession(true);  // This will start from session_0001.bin
        }
      } else {
        errorMsg = "Could not open /datalog directory";
        success = false;
      }

      String resultMsg = "Deleted " + String(deleteCount) + " session files";
      log(resultMsg.c_str());
    } catch (...) {
      errorMsg = "Exception occurred during deletion";
      success = false;
    }

    String response;
    if (success && deleteCount > 0) {
      response = "{\"success\":true,\"deleted\":" + String(deleteCount) +
                 ",\"message\":\"Successfully deleted " + String(deleteCount) + " session files\"}";
    } else if (deleteCount == 0) {
      response =
          "{\"success\":true,\"deleted\":0,\"message\":\"No session files found to delete\"}";
    } else {
      response = "{\"success\":false,\"deleted\":" + String(deleteCount) + ",\"error\":\"" +
                 errorMsg + "\"}";
    }

    sendJson(client, 200, response);

  } else if (path == "/api/beeper" && method == "POST") {
    // API endpoint for beeper settings (legacy compatibility)
    log("API /api/beeper called");

    // Read POST body
    String body = "";
    while (client.available()) {
      body += static_cast<char>(client.read());
    }

    // Simple JSON parsing for {"enabled": true/false}
    bool newBeeperState = body.indexOf("\"enabled\":true") != -1;

    // Update beeper setting in both old and new systems
    currentSettings.beeperEnabled = newBeeperState;
    saveSettings();  // Save to unified settings system

    String response =
        "{\"success\":true,\"enabled\":" + String(getBeeperEnabled() ? "true" : "false") + "}";
    sendJson(client, 200, response);

    String beeperMsg =
        "Beeper setting updated: " + String(getBeeperEnabled() ? "enabled" : "disabled");
    log(beeperMsg.c_str());

  } else if (path == "/api/firmware/update" && method == "POST") {
    // Device-side auto-update: download a firmware .bin over HTTPS and flash it.
    log("API /api/firmware/update called");

    constexpr size_t kMaxRequestSize = 192;
    char body[kMaxRequestSize + 1];
    const int bodyLength = contentLength.toInt();
    if (request.contentType != "application/json" || bodyLength <= 0 ||
        bodyLength > static_cast<int>(kMaxRequestSize) ||
        client.readBytes(body, bodyLength) != static_cast<size_t>(bodyLength)) {
      sendJson(client, 400, "{\"success\":false,\"error\":\"Expected a complete JSON request\"}");
      return;
    }
    body[bodyLength] = '\0';

    String url;
    String parseError;
    if (!autoupdate::parseFirmwareUpdateRequest(body, url, parseError)) {
      sendJsonError(client, 400, parseError);
      return;
    }

    webapi::Reply motorReply =
        webapi::firmwareUpdateMotorReply(motorState == off || motorState == standby);
    if (motorReply.status != 200) {
      sendJson(client, motorReply.status, motorReply.body);
      return;
    }
    EspUpdateWriter writer;
    String downloadError;
    if (!autoupdate::downloadFirmwareToUpdate(url, writer, downloadError)) {
      sendJsonError(client, 500, downloadError);
      return;
    }

    log("Firmware update OK, rebooting");
    sendJson(client, 200, "{\"success\":true,\"message\":\"Update OK. Rebooting...\"}");
    client.stop();
    delay(500);
    ESP.restart();

  } else if (webapi::isApiPath(path.c_str())) {
    // Unknown API endpoint or wrong method
    log(("Unknown API request: " + method + " " + path).c_str());
    webapi::Reply reply = webapi::notFoundReply();
    sendJson(client, reply.status, reply.body);

  } else if (path == "/generate_204" || path == "/ncsi.txt" || path == "/connecttest.txt" ||
             path == "/redirect" || path == "/hotspot-detect.html" ||
             path.indexOf("success.txt") != -1 || path.indexOf("success.html") != -1) {
    // Android/Windows/iOS captive portal detection
    log("Captive portal check detected");
    sendPortalRedirect(client);

  } else if (serveEmbeddedFile(client, path.c_str())) {
    // Served from embedded files
    log("Served file from embedded storage");
  } else if (spiffsInitialized && LittleFS.exists(path)) {
    // Serve files from SPIFFS
    loadFromSPIFFS(client, path);
  } else if (isCaptivePortalRequest) {
    // Captive portal detection - redirect to our server
    log("Captive portal request detected");
    sendPortalRedirect(client);
  } else {
    // Default: redirect to root
    sendHttpResponse(client, 302, "text/plain", "Redirecting...");
  }

  // Close the connection
  client.stop();
}

// Webserver task that runs on Core 0
void webserverTask(void* pvParameters) {
  log("Webserver task started on Core 0");

  // The vehicle is more important than the web UI: let the main loop come up first.
  vTaskDelay(WEB_START_DELAY_MS / portTICK_PERIOD_MS);
  log("Boot: starting WiFi at " + String(millis()) + " ms");
  initWiFi();
  spiffsInitialized = initializeFileSystem();

  // Start DNS Server for captive portal - redirect all requests to our IP
  dnsServer.setErrorReplyCode(DNSReplyCode::NoError);
  dnsServer.start(DNS_PORT, "*", apIP);
  log("DNS Server started - redirecting all domains to captive portal");

  // Start server
  server.begin();
  log("HTTP server started");

  // Main loop for webserver task
  while (true) {
    // Process DNS requests for captive portal
    dnsServer.processNextRequest();

    // Check for HTTP clients
    WiFiClient client = server.available();
    if (client) {
      handleClient(client);
    }

    // Small delay to prevent watchdog trigger
    vTaskDelay(10 / portTICK_PERIOD_MS);
  }
}
