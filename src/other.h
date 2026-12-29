#ifndef other_h
#define other_h
#include "main.h"
#include "constants.h"
#include "beep.h"
#include "log.h"
#include "motor.h"
#include "battery.h"
#include "ledBar.h"
#include "ledLamp.h"

/**
* For code that I did not find a better place for.
*/

void checkForLeak();
void checkHumidity();            // Tail humidity warning, main loop only (drives the LED bar)
bool isHumidityWarningActive();  // Safe to call from any task
void FromTimeToTimeExecution();

// Persistent leak alarm functions
void savePersistentLeakAlarm();  // Requests the write; the datalogger task writes the file
void leakAlarmSaveLoop();        // Datalogger task only: writes a requested leak alarm state
void loadPersistentLeakAlarm();
void clearPersistentLeakAlarm();
void debugLeakAlarmStates();
// Safe to call from any task: checkForLeak() in the main loop resets the stored alarms
void requestLeakAlarmReset(int mask);  // leakalarm::ResetMask
bool isLeakAlarmResetPending();

#endif
