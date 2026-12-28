/*
 * Copyright (C) 2024 Christoph Bubeck <christoph.bubeck@gmail.com>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

// DPV Control - Main firmware for ESP32-based dive propulsion vehicle
// Test release notes generation
#include <Arduino.h>

#include "main.h"

#include "constants.h"
#include "Blinker.h"
#include "BlinkSequence.h"
#include "log.h"
#include "beep.h"
#include "other.h"
#include "button.h"
#include "datalog.h"
#include "webserver.h"    // Include webserver header
#include "data_upload.h"  // Include data upload header
#include "settings.h"     // Include DPV settings system
#include "vesc_task.h"    // Include VESC task
#include "wifi_manager.h"
#include "flash_guard.h"
#include "vesc_bridge.h"
#include "system_health.h"
#include <LittleFS.h>  // For settings storage

// Global variables
int leakSensorFront = 0;           // Current front leak sensor state (0=OK, 1=LEAK)
int leakSensorBack = 0;            // Current back leak sensor state (0=OK, 1=LEAK)
int leakAlarmPersistent = 0;       // Persistent leak alarm flag (survives reboots, 0=OK, 1=ALARM)
int leakAlarmFrontPersistent = 0;  // Persistent front sensor alarm (0=OK, 1=FRONT_ALARM)
int leakAlarmBackPersistent = 0;   // Persistent back sensor alarm (0=OK, 1=BACK_ALARM)
int loopCount = 0;                 // Counter for main loop iterations
int NormalLogOutputIntervall = 1000 * 10;  // Normal logging interval (10 seconds)

DHTesp dhtSensor;  // Temperature and humidity sensor

static bool vescBridgeMode = false;  // This boot runs only the VESC bridge (see vesc_bridge.h)

/**
 * System initialization
 * Sets up all hardware components and subsystems
 */
void setup() {
  vescBridgeMode = vescBridgeRequested();

  // Configure GPIO pins
  pinMode(PIN_LEFT_BUTTON, INPUT);        // Left control button
  pinMode(PIN_RIGHT_BUTTON, INPUT);       // Right control button
  pinMode(PIN_LEAK_FRONT, INPUT_PULLUP);  // Front leak sensor with pullup
  pinMode(PIN_LEAK_BACK, INPUT_PULLUP);   // Back leak sensor with pullup
  pinMode(PIN_LAMP, OUTPUT);              // Main LED lamp
  pinMode(PIN_BEEP, OUTPUT);              // Buzzer/beeper

  // Initialize serial communication
  Serial.begin(115200);

  // Keep essential startup messages unconditional for debugging
  log("Booting started...! (" + String(millis()) + " ms)");
  healthBootInit();

  // Must exist before any task writes to the flash or the LED bar is sent
  flashGuardInit();

  // Initialize LittleFS first for settings
  if (!LittleFS.begin(true)) {
    log("LittleFS initialization failed!");
  } else {
    log("LittleFS initialized for settings");
  }

  // Initialize settings system BEFORE hardware that depends on settings
  // (initializeSettings() already loads the settings file)
  initializeSettings();

  // VESC bridge mode (requested via web UI): only WiFi and the TCP <-> UART bridge run
  if (vescBridgeMode) {
    vescBridgeSetup();
    return;
  }

  // Initialize button control system
  buttonSetup();

  // DHT22: no wait here; the datalogger and web UI read it later (first read after 30 s)
  dhtSensor.setup(PIN_DHT, DHTesp::DHT22);

  // Initialize hardware subsystems (now with settings available)
  // Must be initialized BEFORE startVescTask because vescTask might use them (e.g. battery level updates)
  motorSetup();    // Motor control logic
  ledLampSetup();  // Main LED lamp PWM control
  ledBarSetup();   // LED status bar (now with proper settings)
  batterySetup();  // Battery monitoring

  // Start VESC communication task on Core 0
  // This handles all UART communication with the motor controller
  startVescTask();

  // Initialize datalogger (will re-initialize LittleFS if needed)
  datalogSetup();

  // Load persistent leak alarm state
  loadPersistentLeakAlarm();

  // Debug current alarm states at startup
  debugLeakAlarmStates();

  // Vehicle is ready: signal it first, WiFi and webserver follow in the background (Core 0)
  log("Booting finished! (" + String(millis()) + " ms)");
  beep("1");

  setupWebserver();

  // From now on a hanging loop() resets the device; the VESC releases the motor meanwhile
  healthStartWatchdog();
}

/**
 * Main system loop
 * Handles all real-time operations and system monitoring
 */
void loop() {
  if (vescBridgeMode) {
    vescBridgeLoop();
    return;
  }

  long loopStart = millis();
  loopCount++;

  // Core system operations
  buttonLoop();     // Process button inputs and actions
  motorLoop();      // Update motor control and speed
  checkForLeak();   // Monitor leak sensors
  checkHumidity();  // Tail humidity warning (blinks the tail half of the LED bar)
  // GetVESCValues();    // REMOVED: Now handled by background task
  logVehicleState();          // Log current system state
  FromTimeToTimeExecution();  // Periodic maintenance tasks
  beepLoop();                 // Handle beeper sequences
  ledLampLoop();              // Update LED lamp states
  ledBarLoop();               // Update LED bar states (handles requests from other cores)
  datalogLoop();              // Data logging operations

  // Update battery display on Core 1 (Main Loop)
  // This ensures LED hardware access is thread-safe and consistent
  updateBatteryDisplay();

  // WiFi lifetime handler (Core 1). Do not touch LED hardware here.
  handleWifiLifetime();

  healthLoop();  // Heap/stack report, OTA image confirmation

  // Performance monitoring
  long loopEnd = millis();
  long diff = loopEnd - loopStart;
  if (diff > 30) {
    log("Loop took", diff, true);  // Warn if loop takes too long
  }

  delay(1);  // Small delay to prevent watchdog issues
}
