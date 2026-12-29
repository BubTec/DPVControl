#include "other.h"

#include "main.h"
#include "constants.h"
#include "beep.h"
#include "log.h"
#include "motor.h"
#include "battery.h"
#include "ledBar.h"
#include "ledLamp.h"
#include "settings.h"
#include "datalog.h"  // For getLatestEnvSample()
#include "flash_guard.h"
#include "humidityLogic.h"
#include "leakAlarmLogic.h"
#include "storage.h"
#include <atomic>
#include <LittleFS.h>  // For persistent leak alarm storage

/**
* For code that I did not find a better place for.
*/

int FromTimeToTimeIntervall = 50;

static leakalarm::SaveRequest leakAlarmSave;
static const uint32_t LEAK_SAVE_RETRY_MS = 1000;

static bool writeLeakAlarmFile(leakalarm::State state) {
  String content = String(state.global()) + "\n" + String(state.front) + "\n" +
                   String(state.back) + "\n";
  if (!storageWriteAtomic("/leak_alarm.txt", content)) {
    logError("ERROR: Failed to save persistent leak alarm");
    return false;
  }
  String saveMsg = "Saved persistent leak alarm - Global: " + String(state.global()) +
                   ", Front: " + String(state.front) + ", Back: " + String(state.back);
  log(saveMsg.c_str());
  return true;
}

/**
 * Save persistent leak alarm state to file. The alarm itself is already set in RAM; the file is
 * written by the datalogger task (leakAlarmSaveLoop), so the main loop is not blocked by LittleFS.
 */
void savePersistentLeakAlarm() {
  leakalarm::State state = {leakAlarmFrontPersistent, leakAlarmBackPersistent};
  if (isDataloggerRunning) {
    leakAlarmSave.request(state);
  } else {
    writeLeakAlarmFile(state);  // No writer task (start-up failed): write directly
  }
}

// Datalogger task only: writes a requested leak alarm state, retries a failed write
void leakAlarmSaveLoop() {
  static uint32_t lastFailMs = 0;
  static bool failed = false;
  if (failed && millis() - lastFailMs < LEAK_SAVE_RETRY_MS) {
    return;
  }
  leakalarm::State state = {0, 0};
  if (!leakAlarmSave.take(state)) {
    return;
  }
  failed = !writeLeakAlarmFile(state);
  if (failed) {
    lastFailMs = millis();
    leakAlarmSave.retry(state);
  }
}

/**
 * Load persistent leak alarm state from file (called at startup)
 */
void loadPersistentLeakAlarm() {
  String content;
  if (!storageReadRecovered("/leak_alarm.txt", content)) {
    leakAlarmPersistent = 0;  // Default to no alarm
    leakAlarmFrontPersistent = 0;
    leakAlarmBackPersistent = 0;
    log("No persistent leak alarm file found - starting with clean state");
    return;
  }

  leakalarm::State state = {0, 0};
  if (!leakalarm::parseStored(content.c_str(), state)) {
    // A stored alarm must never get lost: a damaged file counts as alarm
    state = leakalarm::failSafeState();
    logError("Leak alarm file damaged - assuming LEAK ALARM");
  }
  leakAlarmFrontPersistent = state.front;
  leakAlarmBackPersistent = state.back;
  leakAlarmPersistent = state.global();

  String loadMsg = "Loaded persistent leak alarm - Global: " + String(leakAlarmPersistent) +
                   ", Front: " + String(leakAlarmFrontPersistent) +
                   ", Back: " + String(leakAlarmBackPersistent);
  log(loadMsg.c_str());

  if (leakAlarmPersistent == 1) {
    log("PERSISTENT LEAK ALARM restored from file - WATER INTRUSION DETECTED!");
  }
}

/**
 * Clear persistent leak alarm (for web GUI reset function)
 */
void clearPersistentLeakAlarm() {
  leakAlarmPersistent = 0;
  leakAlarmFrontPersistent = 0;
  leakAlarmBackPersistent = 0;
  savePersistentLeakAlarm();
  log("ALL persistent leak alarms CLEARED by user");
}

/**
 * Debug function to print current leak alarm states
 */
void debugLeakAlarmStates() {
  String debugMsg = "=== LEAK ALARM DEBUG === Current: Front=" + String(leakSensorFront) +
                    ", Back=" + String(leakSensorBack) +
                    " | Persistent: Front=" + String(leakAlarmFrontPersistent) +
                    ", Back=" + String(leakAlarmBackPersistent) +
                    ", Global=" + String(leakAlarmPersistent);
  log(debugMsg.c_str());
}

static leakalarm::ResetRequest leakAlarmResetRequest;
static leakalarm::LeakBarDisplay leakBarDisplay;
static leakalarm::StoredAlarmReminder storedAlarmReminder;

void requestLeakAlarmReset(int mask) {
  leakAlarmResetRequest.request(mask);
}

bool isLeakAlarmResetPending() {
  return leakAlarmResetRequest.pending();
}

// Main loop only: executes a reset requested by the web UI
static void applyLeakAlarmResetRequest() {
  int mask = leakAlarmResetRequest.take();
  if (mask == 0) {
    return;
  }
  leakalarm::State state = {leakAlarmFrontPersistent, leakAlarmBackPersistent};
  state = leakalarm::applyReset(state, mask);
  leakAlarmFrontPersistent = state.front;
  leakAlarmBackPersistent = state.back;
  leakAlarmPersistent = state.global();
  savePersistentLeakAlarm();
  log("Stored leak alarm reset by user, mask", mask);
}

void checkForLeak() {
  applyLeakAlarmResetRequest();

  // Read current sensor states; a reading counts after kDebounceMs unchanged (filters spikes)
  static leakalarm::Debouncer frontDebouncer;
  static leakalarm::Debouncer backDebouncer;
  uint32_t now = millis();
  bool frontWet = frontDebouncer.update(digitalRead(PIN_LEAK_FRONT) == LOW, now);
  bool backWet = backDebouncer.update(digitalRead(PIN_LEAK_BACK) == LOW, now);

  // Update individual sensor states (0=OK, 1=LEAK detected)
  leakSensorFront = frontWet ? 1 : 0;
  leakSensorBack = backWet ? 1 : 0;

  // Trigger persistent alarm for specific sensors
  if (leakSensorFront && leakAlarmFrontPersistent == 0) {
    leakAlarmFrontPersistent = 1;
    leakAlarmPersistent = 1;    // Keep global for compatibility
    savePersistentLeakAlarm();  // Save to file for persistence across reboots

    String alarmMsg = "PERSISTENT FRONT LEAK ALARM TRIGGERED";
    log(alarmMsg.c_str());
  }

  if (leakSensorBack && leakAlarmBackPersistent == 0) {
    leakAlarmBackPersistent = 1;
    leakAlarmPersistent = 1;    // Keep global for compatibility
    savePersistentLeakAlarm();  // Save to file for persistence across reboots

    String alarmMsg = "PERSISTENT BACK LEAK ALARM TRIGGERED";
    log(alarmMsg.c_str());
  }

  // Leak display has the highest priority, also during lamp sequences. A stored alarm of a
  // sensor that is dry again is repeated as a short reminder.
  bool wet = leakSensorFront || leakSensorBack;
  bool reminder = storedAlarmReminder.update(leakAlarmPersistent == 1, wet, now);
  switch (leakBarDisplay.update(wet || reminder)) {
    case leakalarm::BarAction::Show:
      if (wet) {
        setBarLeak(leakSensorFront != 0, leakSensorBack != 0);
      } else {
        setBarLeak(leakAlarmFrontPersistent != 0, leakAlarmBackPersistent != 0);
      }
      break;
    case leakalarm::BarAction::Restore:
      // A running lamp sequence restores the bar itself when it ends
      if (!isLampSequenceActive()) {
        restoreRegularBarDisplay();
      }
      break;
    case leakalarm::BarAction::None:
      break;
  }

  // Debug logging for sensor states (only when changed)
  static int lastFrontState = -1;
  static int lastBackState = -1;
  static int lastFrontPersistent = -1;
  static int lastBackPersistent = -1;

  if (leakSensorFront != lastFrontState || leakSensorBack != lastBackState ||
      leakAlarmFrontPersistent != lastFrontPersistent ||
      leakAlarmBackPersistent != lastBackPersistent) {
    String sensorMsg = "Leak sensors - Front: " + String(leakSensorFront) +
                       " (persistent: " + String(leakAlarmFrontPersistent) + "), " +
                       "Back: " + String(leakSensorBack) +
                       " (persistent: " + String(leakAlarmBackPersistent) + "), " +
                       "Global persistent: " + String(leakAlarmPersistent);
    log(sensorMsg.c_str());
    lastFrontState = leakSensorFront;
    lastBackState = leakSensorBack;
    lastFrontPersistent = leakAlarmFrontPersistent;
    lastBackPersistent = leakAlarmBackPersistent;
  }
}

static humidity::Warning humidityWarning;
static std::atomic<bool> humidityWarningActive(false);

bool isHumidityWarningActive() {
  return humidityWarningActive.load();
}

void checkHumidity() {
  static uint32_t lastSequence = 0;
  static bool shown = false;

  EnvSample sample = getLatestEnvSample();
  if (sample.sequence != lastSequence) {
    lastSequence = sample.sequence;
    bool wasActive = humidityWarning.active();
    humidityWarning.update(millis(), sample.humidity, sample.valid, getHumidityWarnPercent(),
                           static_cast<uint32_t>(getHumidityWarnDelaySeconds()) * 1000UL);
    if (humidityWarning.active() != wasActive) {
      log((String(humidityWarning.active() ? "Humidity warning ON" : "Humidity warning OFF") +
           " (" + String(sample.humidity, 1) + " %RH)")
              .c_str());
    }
    humidityWarningActive = humidityWarning.active();
  }

  // A real leak (steady blue, highest priority) and the lamp level display take precedence
  bool leakShown = leakBarDisplay.shown();
  if (humidityWarningActive.load() && !leakShown && !isLampSequenceActive()) {
    static bool lastPhase = false;
    bool phase = humidity::blinkOn(millis());
    if (!shown || phase != lastPhase) {
      setBarHumidityWarning(phase);
      lastPhase = phase;
      shown = true;
    }
  } else if (shown) {
    shown = false;
    if (!leakShown && !isLampSequenceActive()) {
      setBarHumidityWarning(false);  // Back to the regular display
    }
  }
}

void FromTimeToTimeExecution() {
  if (loopCount % FromTimeToTimeIntervall == 0) {
    // Enhanced leak beep that considers persistent alarm
    if (leakAlarmPersistent == 1) {
      BeepForLeak();  // Keep beeping as long as persistent alarm is active
    }
    BlinkForLongStandby();
    BatteryLevelAlert();
  }
}
