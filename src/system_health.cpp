#include "system_health.h"

#include <Arduino.h>
#include <Preferences.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <esp_task_wdt.h>

#include "datalog.h"
#include "healthLogic.h"
#include "log.h"
#include "motor.h"
#include "vesc_task.h"
#include "webserver.h"

extern TaskHandle_t vescTaskHandle;  // vesc_task.cpp

static const uint32_t kWatchdogTimeoutS = 5;
static const uint32_t kHeapCheckIntervalMs = 1000;

static health::ResetReason resetReason = health::kResetUnknown;
static uint32_t unexpectedResets = 0;
static health::HeapGuard heapGuard;
static TaskHandle_t mainLoopTask = nullptr;

// New OTA images stay "pending" until healthLoop() confirms them after a stable uptime.
// A crash or watchdog reset before that makes the bootloader return to the previous image.
extern "C" bool verifyRollbackLater() {
  return true;
}

static health::ResetReason mapResetReason(esp_reset_reason_t reason) {
  switch (reason) {
    case ESP_RST_POWERON:
      return health::kResetPowerOn;
    case ESP_RST_EXT:
      return health::kResetExternal;
    case ESP_RST_SW:
      return health::kResetSoftware;
    case ESP_RST_PANIC:
      return health::kResetPanic;
    case ESP_RST_INT_WDT:
      return health::kResetIntWdt;
    case ESP_RST_TASK_WDT:
      return health::kResetTaskWdt;
    case ESP_RST_WDT:
      return health::kResetOtherWdt;
    case ESP_RST_DEEPSLEEP:
      return health::kResetDeepSleep;
    case ESP_RST_BROWNOUT:
      return health::kResetBrownout;
    case ESP_RST_SDIO:
      return health::kResetSdio;
    default:
      return health::kResetUnknown;
  }
}

void healthBootInit() {
  // setup() and loop() share this task. Capture it before starting the datalogger.
  mainLoopTask = xTaskGetCurrentTaskHandle();
  resetReason = mapResetReason(esp_reset_reason());

  Preferences prefs;
  if (prefs.begin("dpvhealth", false)) {
    unexpectedResets = prefs.getUInt("crashes", 0);
    if (health::isUnexpectedReset(resetReason)) {
      unexpectedResets++;
      prefs.putUInt("crashes", unexpectedResets);
    }
    prefs.end();
  }

  String msg = String("Reset reason: ") + health::resetReasonName(resetReason) +
               ", unexpected resets: " + String(unexpectedResets);
  if (health::isUnexpectedReset(resetReason)) {
    logError(msg);
  } else {
    log(msg);
  }
}

void healthStartWatchdog() {
  esp_task_wdt_init(kWatchdogTimeoutS, true);  // Panic = reset; the VESC task is added itself
  enableLoopWDT();                             // Arduino feeds it before every loop()
  log("Task watchdog active");
}

void healthConfirmFirmware() {
  const esp_partition_t* running = esp_ota_get_running_partition();
  esp_ota_img_states_t state;
  if (running != nullptr && esp_ota_get_state_partition(running, &state) == ESP_OK &&
      state == ESP_OTA_IMG_PENDING_VERIFY) {
    if (esp_ota_mark_app_valid_cancel_rollback() == ESP_OK) {
      logError("New firmware confirmed after stable start");
    } else {
      logError("ERROR: Could not confirm new firmware");
    }
  }
}

static uint32_t stackHighWater(TaskHandle_t task) {
  // ESP-IDF reports the stack high water mark in bytes
  return task != nullptr ? uxTaskGetStackHighWaterMark(task) : 0;
}

static void reportHealth() {
  uint32_t loopStack = stackHighWater(mainLoopTask);
  uint32_t vescStack = stackHighWater(vescTaskHandle);
  uint32_t webStack = stackHighWater(webserverTaskHandle);
  uint32_t logStack = stackHighWater(dataloggerTaskHandle);
  uint32_t gap = takeMaxVescCommandGapMs();

  log(String("Health: heap ") + String(ESP.getFreeHeap()) + " min " + String(ESP.getMinFreeHeap()) +
      " block " + String(ESP.getMaxAllocHeap()) + ", stack loop " + String(loopStack) + " vesc " +
      String(vescStack) + " web " + String(webStack) + " log " + String(logStack) +
      ", max cmd gap " + String(gap) + " ms");

  if (health::stackLow(loopStack) || (vescTaskHandle && health::stackLow(vescStack)) ||
      (webserverTaskHandle && health::stackLow(webStack)) ||
      (dataloggerTaskHandle && health::stackLow(logStack))) {
    logError("WARNING: task stack almost full");
  }
  if (gap > health::kControlGapWarnMs) {
    logError(String("WARNING: VESC command gap ") + String(gap) + " ms");
  }
}

void healthReportLoop(uint32_t now) {
  static uint32_t lastReport = 0;
  if (now - lastReport >= health::kReportIntervalMs) {
    lastReport = now;
    reportHealth();
  }
}

void healthLoop() {
  static bool stableHandled = false;
  static uint32_t lastHeapCheck = 0;
  uint32_t now = millis();

  if (!stableHandled && now >= health::kStableUptimeMs) {
    stableHandled = true;
    healthConfirmFirmware();
  }

  if (now - lastHeapCheck >= kHeapCheckIntervalMs) {
    lastHeapCheck = now;
    bool wasCritical = heapGuard.critical();
    if (heapGuard.shouldRestart(now, ESP.getMaxAllocHeap(), motorState == standby)) {
      logError("Heap critical in standby: controlled restart");
      delay(100);
      ESP.restart();
    }
    if (heapGuard.critical() && !wasCritical) {
      logError(String("WARNING: heap fragmented, largest block ") + String(ESP.getMaxAllocHeap()));
    }
  }
}

const char* healthResetReasonName() {
  return health::resetReasonName(resetReason);
}

uint32_t healthUnexpectedResetCount() {
  return unexpectedResets;
}

uint32_t healthFreeHeap() {
  return ESP.getFreeHeap();
}

uint32_t healthMinFreeHeap() {
  return ESP.getMinFreeHeap();
}
