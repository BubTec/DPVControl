#include "log.h"
#include <DHTesp.h>
#include <uptime_formatter.h>
#include "motor.h"
#include "battery.h"
#include "vesc_task.h"
#include "datalog.h"

// Set in the VESC bridge mode: Serial then carries the VESC protocol
static bool logMuted = false;

void muteLogOutput() {
  logMuted = true;
}

static bool shouldLogInfo() {
  return !logMuted && getLogLevel() >= 1;
}

static bool shouldLogDebug() {
  return !logMuted && getLogLevel() >= 2;
}

void log(const char* label, int value, bool doLog) {
  if (doLog && !logMuted) {
    Serial.print(" ");
    Serial.print(label);
    Serial.print(": ");
    Serial.print(value);
    Serial.println();
  }
}

void log(const char* label, int value) {
  log(label, value, shouldLogDebug());
}

void log(const char* label) {
  if (shouldLogInfo()) {
    Serial.println(label);
  }
}

void log(const String& message) {
  if (shouldLogInfo()) {
    Serial.println(message);
  }
}

void logDebug(const char* label) {
  if (shouldLogDebug()) {
    Serial.println(label);
  }
}

void logDebug(const String& message) {
  if (shouldLogDebug()) {
    Serial.println(message);
  }
}

// Errors are logged at every log level (unless muted)
void logError(const char* label) {
  if (!logMuted) {
    Serial.println(label);
  }
}

void logError(const String& message) {
  if (!logMuted) {
    Serial.println(message);
  }
}

void logVehicleState(uint32_t now) {
  static uint32_t lastReport = 0;
  constexpr uint32_t kReportIntervalMs = 10000;
  if (shouldLogDebug() && now - lastReport >= kReportIntervalMs) {
    lastReport = now;
    // Get VESC data safely
    VescData vescData = getVescData();

    Serial.println("---");
    Serial.print("bat lvl: ");
    Serial.println(batteryLevel.load());  // test battery level
    Serial.println("up " + uptime_formatter::getUptime());
    Serial.print("eRPM: ");
    Serial.println(vescData.rpm);
    Serial.print("inpVoltage: ");
    Serial.println(vescData.inpVoltage);
    Serial.print("ampHours: ");
    Serial.println(vescData.ampHours);
    Serial.print("tempMosfet: ");
    Serial.println(vescData.tempMosfet);
    Serial.print("tempMotor: ");
    Serial.println(vescData.tempMotor);
    Serial.print("wattHours: ");
    Serial.println(vescData.wattHours);
    Serial.print("avgInputCurrent: ");
    Serial.println(vescData.avgInputCurrent);
    Serial.print("avgMotorCurrent: ");
    Serial.println(vescData.avgMotorCurrent);
    Serial.print("dutyCycleNow: ");
    Serial.println(vescData.dutyCycleNow);

    EnvSample env = getLatestEnvSample();
    if (env.valid) {
      Serial.println("Temp: " + String(env.temperature, 2) + "°C");
      Serial.println("Humidity: " + String(env.humidity, 1) + "%");
    } else {
      Serial.println("Temp/Humidity: no valid reading");
    }

    Serial.println("---");
  }
}
