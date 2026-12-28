// Copyright 2025 BubTec
#include "battery.h"
#include "batteryLogic.h"
#include "log.h"
#include "beep.h"
#include "ledBar.h"
#include "settings.h"
#include <string>

/*
 * Manages the battery
 */

// Battery
std::atomic<int> batteryLevel(0);  // 0 to 100% state of charge.
static std::atomic<bool> batteryLevelKnown(false);

bool isBatteryLevelKnown() {
  return batteryLevelKnown.load();
}

/*
 * CONSTANTS
 */

const int MEASUREMENTS = 60;
const int MEASUREMENT_INTERVAL = 1000;  // Time between measurements in ms

/*
 * GLOBAL VARIABLES
 */
battery::VoltageHistory<MEASUREMENTS> voltageHistory;
battery::VoltageHistory<MEASUREMENTS> restVoltageHistory;  // Sag under load removed
battery::LevelFilter levelFilter;
unsigned long lastMeasurement = 0;  // ms timestamp of last measurement
int batteryAlerted = 0;

void batterySetup() {
  voltageHistory.clear();
  restVoltageHistory.clear();
}

/**
 * Read the state of the main-battery
 */
void outputBatteryInfo() {
  if (!isBatteryLevelKnown()) {
    log("battery info: unknown");
    beep("111");  // No battery voltage (USB power only or VESC not answering)
    return;
  }
  int level = batteryLevel.load();
  log("battery info", level);
  if (level < 10) {
    beep("1");
  } else {
    // Determine how many full 10% steps have been reached
    int steps = (level + 5) / 10;
    steps = constrain(steps, 0, 10);

    // Generate a string with '1' for each full 10% step
    String beepSequence = "";
    for (int i = 0; i < steps; i++) {
      beepSequence += '2';
    }

    // If steps are present, call up the beep function
    if (steps > 0) {
      beep(beepSequence);
    }
  }
}

void BatteryLevelAlert() {
  if (!isBatteryLevelKnown())
    return;                         // 0 % before the first reading is not an empty battery
  int level = batteryLevel.load();  // One snapshot, the VESC task updates it
  if (level <= 30 && level >= 21 && batteryAlerted != 30) {
    beep("222");  // Three long beeps at 30%
    log("BatteryAlert", level, true);
    batteryAlerted = 30;  // Sets the status to 30%

  } else if (level <= 20 && level >= 11 && batteryAlerted != 20) {
    beep("22");  // Beep twice at 20%
    log("BatteryAlert", level, true);
    batteryAlerted = 20;  // Sets the status to 20%

  } else if (level <= 10 && batteryAlerted != 10) {
    beep("2");  // One beep at 10%
    log("BatteryAlert", level, true);
    batteryAlerted = 10;  // Sets the status to 10%
  }
}

int calculateStateOfCharge(float voltage) {
  return battery::stateOfCharge(voltage, getCellsInSeries());
}

void recordVoltage(float voltage, float inputCurrent) {
  if (voltage <= 0.0)
    return;  // No valid reading
  // The first reading is taken at once, so the level is known right after boot
  if (voltageHistory.empty() || millis() - lastMeasurement >= MEASUREMENT_INTERVAL) {
    lastMeasurement = millis();
    voltageHistory.record(voltage);  // As measured, for the log and the status API
    restVoltageHistory.record(battery::restVoltage(voltage, inputCurrent));  // For the level
  }
}

float getAvergageVoltage() {
  return voltageHistory.average();
}

/**
 * Returns the current battery voltage
 * Uses the average voltage if available, or returns a default value
 */
float getBatteryVoltage() {
  float voltage = getAvergageVoltage();
  // If we don't have any measurements yet, return a default value
  if (voltage <= 0.1) {
    return 48.0;  // Default battery voltage for 13S Li-ion battery
  }
  return voltage;
}

void updateBatteryLevel(float voltage, float inputCurrent) {
  recordVoltage(voltage, inputCurrent);
  if (restVoltageHistory.empty())
    return;  // Do not start the filter with 0 % before the first valid voltage
  batteryLevel = levelFilter.update(calculateStateOfCharge(restVoltageHistory.average()),
                                    inputCurrent, millis());
  batteryLevelKnown = true;
  // NO LED update here! This function is called from VESC task (Core 0).
  // LED updates must happen on Core 1 to prevent conflicts.
}

void updateBatteryDisplay(bool forceRefresh) {
  static unsigned long lastDisplayUpdateMs = 0;
  static int lastDisplayedSteps = -1;
  const unsigned long BATTERY_DISPLAY_INTERVAL_MS = 30000;  // 30 seconds

  // This function should be called from the main loop (Core 1)
  int steps = (batteryLevel.load() + 5) / LedBar2_Num;
  steps = constrain(steps, 0, LedBar2_Num);

  unsigned long now = millis();
  bool intervalElapsed = (now - lastDisplayUpdateMs) >= BATTERY_DISPLAY_INTERVAL_MS;
  bool stepChanged = (steps != lastDisplayedSteps);

  if (forceRefresh || stepChanged || intervalElapsed) {
    setBarBattery(steps);
    lastDisplayedSteps = steps;
    lastDisplayUpdateMs = now;
  }
}

/*
 * TESTING
 */

// Checks that the two battery calculation functions work the same.
void testBattery() {
  for (int i = 0; i < 40; i++) {
    float voltage = 35.0 + i * 0.5;
    int soc = calculateStateOfCharge(voltage);
    log(String(voltage) + "V " + String(soc) + "% SOC");
  }
}
