#include "motor.h"
#include "constants.h"
#include "beep.h"
#include "log.h"
#include "ledBar.h"
#include "button.h"
#include "ledLamp.h"
#include "battery.h"
#include "settings.h"
#include "vesc_task.h"  // Include VESC task interface
#include "turboLogic.h"
#include "reverseLogic.h"
#include "remoteControl.h"
#include "vescFault.h"

/**
*
* Methods that control motor and speed.
*/

MotorState motorState = standby;
bool remoteControlActive = false;     // Flag for remote control override
const bool HAS_MOTOR = true;          // Indicates that we have an actual motor plugged in.
bool reverseModeActive = false;       // Reverse drive mode flag
static bool reverseRequested = true;  // Direction asked for by the levers in reverse mode
static bool driveReverse = false;     // Direction currently applied to the motor

/*
*  CONSTANTS
*/
const int SPEED_STEPS = 10;                           // Number speed steps
const int STANDBY_DELAY_US = 60 /*s*/ * 1000 * 1000;  // Time until the motor goes into standby.
const int BATTERY_POWER_MAX = 40;                     // in Ampere
const unsigned long MAX_DELTA_US =
    30 /*microseconds*/ * 1000;  // Maximum time from last run to consider for smooth acceleration
const double MIN_SPEED_PERCENT = 0.38;  // Speed on lowest setting in percent of max.
// Minimum speed (fraction of max) sent during soft acceleration. Kept low: a large first step
// switches the VESC output stage on hard, which made the front lamp flash at motor start.
// Jam detection only starts at jamMin (>= 0.05), so it is not affected.
const double MIN_SPEED_SOFT = 0.03;
const double MAX_SPEED_RPM = 15800;  // Maximum speed in rpm. Speed of 100%
const int SPEED_UP_TIME_US =
    3 /*s*/ * 1000 * 1000;  // time we want to take to  speed the motor from 0 to  full power.
const int SPEED_DOWN_TIME_US =
    500 /*ms*/ * 1000;  // time we want to take to  speed the motor from full power to 0.
const long MAX_TIME_OVERLOADED =
    5 /*s*/ * 1000;  // Maximum time in ms that we overload the battery before lowering motor power.

const float JAM_MIN = 0.2;                  // The minumum speed in % for jam detection
const float JAM_DETECTION_THRESHOLD = 0.5;  // Percentage of target speed
// that we must be under for a jam to be detected.

/*
* VARIABLES 
*/
double currentMotorSpeed = 0;  // Speed the motor is currently running at(0.0-1.0)
int currentMotorStep =
    3;  // The current speed setting. stays the same, even if motor is turned off.
// Goes from 1(very slow) to SPEED_STEPS(max)
int overloadSpeedThrottle =
    NEVER;  // Either NEVER or the maximum speed setting before we would overload the battery.
int turboReduction = 0;  // Steps the turbo is limited by after overload, reset when leaving turbo
unsigned long currentMotorTime =
    micros();                   // Time in microseconds when we last changed the currentMotorSpeed
double targetMotorSpeed = 0.0;  // The desired motor speed. In Percent of max-power.
double lastTargetMotorSpeed = targetMotorSpeed;
double lastPrintedMotorSpeed = -1;
unsigned long overLoadedSince = NEVER;  // microsecond timestamp.
unsigned long lastStandbyBeepTime = 0;
static volatile bool motorRamping = false;    // Read by the datalogger task (core 0)
static remotectl::Mailbox remoteMailbox;      // Web remote commands, core 0 -> core 1
static remotectl::Heartbeat remoteHeartbeat;  // Refreshed by the webserver task (core 0)

void motorSetup() {
  // VESC initialization is now handled in vescTask (vesc_task.cpp)
  log("Motor setup complete (VESC handled by task)");
}

void toggleReverseMode() {
  reverseModeActive = !reverseModeActive;
  reverseRequested = true;  // Start backward until a lever says otherwise
  if (reverseModeActive) {
    log("Reverse mode enabled", 0);
    beep("2");  // Long beep for reverse enabled
  } else {
    log("Reverse mode disabled", 0);
    beep("1");  // Short beep for reverse disabled
  }
  // Force LED bar to refresh to show or hide reverse indication
  forceRefreshLedBar();
  setBarSpeed(currentMotorStep);
}

bool isReverseModeActive() {
  return reverseModeActive;
}

void updateReverseDirection(bool leftHeld, bool rightHeld) {
  if (reverseModeActive) {
    reverseRequested = reverselogic::requestedReverse(reverseRequested, leftHeld, rightHeld);
  }
}

bool isMotorRamping() {
  return motorRamping;
}

void speedUp() {
  int maxSteps = getSpeedSteps();
  if (currentMotorStep == maxSteps) {
    beep("1");
  } else if (overloadSpeedThrottle != NEVER && currentMotorStep + 1 >= overloadSpeedThrottle) {
    log("No speedup because overloaded.");
    beep("111");
  } else {
    log("speed up", currentMotorStep);
    currentMotorStep++;
  }
  setBarSpeed(currentMotorStep);
}

void speedDown() {
  if (currentMotorStep > 1) {
    currentMotorStep--;
  } else {
    beep("1");
  }
  log("speed down", currentMotorStep);
  setBarSpeed(currentMotorStep);
}

// Function to control standby mode
void controlStandby() {
  if (motorState == off) {
    unsigned long standbyDelayUs =
        (unsigned long)getStandbyDelay() * 1000UL * 1000UL;  // Convert seconds to microseconds
    if (lastActionTime + standbyDelayUs < micros()) {
      standBy();
    }
  }

  if (motorState == standby && micros() - lastStandbyBeepTime >= (1 * 60 * 1000000)) {
    beep("1");
    log("still in standby");
    lastStandbyBeepTime = micros();
  }
}

void wakeUp() {
  motorState = off;
  lastActionTime = micros();
  log("leaving standby");
  beep("2");
  setBarSpeed(currentMotorStep);
}

void standBy() {
  log("going to standby");
  motorState = standby;
  lastStandbyBeepTime =
      micros();  // Avoid the regular beep to be triggered just hwen going to standby
  beep("11");
  setBarStandby();
}

/**
* Slowly changes the motor speed to targetMotorSpeed.
*
**/
void setSoftMotorSpeed() {
  float timePassedSinceLastChange = min(micros() - currentMotorTime, MAX_DELTA_US);

  // Get timing settings from configuration
  unsigned long speedUpTimeUs =
      (unsigned long)getSpeedUpTime() * 1000UL;  // Convert ms to microseconds
  unsigned long speedDownTimeUs =
      (unsigned long)getSpeedDownTime() * 1000UL;  // Convert ms to microseconds

  if (currentMotorSpeed < targetMotorSpeed) {
    // Speed up
    float maxChange = timePassedSinceLastChange / static_cast<float>(speedUpTimeUs);
    currentMotorSpeed += maxChange;
    currentMotorSpeed =
        // Do not go lower than minimal setting.
        max(MIN_SPEED_SOFT,
            // Do not overshoot the actual targetMotorSpeed
            min(currentMotorSpeed, targetMotorSpeed));
  } else if (currentMotorSpeed > targetMotorSpeed) {
    // Speed down
    float maxChange = timePassedSinceLastChange / static_cast<float>(speedDownTimeUs);
    currentMotorSpeed -= maxChange;
    currentMotorSpeed = max(currentMotorSpeed, targetMotorSpeed);
  }
  double effectiveSpeed = currentMotorSpeed * getMaxSpeedRpm();
  if (driveReverse) {
    effectiveSpeed = -effectiveSpeed;
  }

  if (!setVescTargetRpm(effectiveSpeed)) {
    currentMotorSpeed = 0.0;
    targetMotorSpeed = 0.0;
    remoteControlActive = false;
    motorRamping = false;
    standBy();
    log("Motor target timeout; motor released");
  }
  motorRamping = (currentMotorSpeed != targetMotorSpeed);

  currentMotorTime = micros();

  if (EnableDebugLog && abs(currentMotorSpeed - lastPrintedMotorSpeed) >= 0.01) {
    log("eRPM: " + String(effectiveSpeed, 0) + " (" + String(currentMotorSpeed * 100, 0) + "%)");
    lastPrintedMotorSpeed = currentMotorSpeed;
  }
}

void controlMotor() {
  if (motorState == standby || motorState == off || motorState == jammed) {
    // Motor is off
    targetMotorSpeed = 0.0;
  } else if (motorState == on || motorState == cruise || motorState == turbo) {
    float minSpeedPercent = getMinSpeedPercent();
    int speedSteps = getSpeedSteps();
    if (reverseModeActive) {
      // In reverse mode both directions run with the first speed step
      targetMotorSpeed = minSpeedPercent;
    } else if (motorState == turbo) {
      targetMotorSpeed = turbolimit::targetSpeed(turboReduction, speedSteps, minSpeedPercent);
    } else {
      targetMotorSpeed = minSpeedPercent + (static_cast<double>(currentMotorStep) - 1) /
                                               (speedSteps - 1) * (1 - minSpeedPercent);
    }
  } else {
    log("Unhandled motorstate: " + String(motorState));
  }
  // Direction only changes at standstill: stop first, then reverse.
  bool wantReverse = reverseModeActive && reverseRequested;
  double rpmFraction = fabs(getVescData().rpm) / getMaxSpeedRpm();
  if (reverselogic::mustStopFirst(driveReverse, wantReverse, currentMotorSpeed, rpmFraction)) {
    targetMotorSpeed = 0.0;
  }
  driveReverse =
      reverselogic::appliedReverse(driveReverse, wantReverse, currentMotorSpeed, rpmFraction);
  if (EnableDebugLog && abs(lastTargetMotorSpeed - targetMotorSpeed) >= 0.01) {
    log("targetMotorSpeed: " + String(targetMotorSpeed));
  }
  setSoftMotorSpeed();
  lastTargetMotorSpeed = targetMotorSpeed;
}

float getMotorPower() {
  // Use thread-safe data access
  return getVescData().avgInputCurrent;
}

/**
* Calculate how much power in Ampere the motor can
* drain without overloading the battery.
**/
float maxAvailablePowerForMotor() {
  return getBatteryPowerMax() - getLedLampPower();
}

void preventOverload() {
  bool overloaded = getMotorPower() >= maxAvailablePowerForMotor();
  if (overloaded) {
    if (overLoadedSince == NEVER) {
      if (EnableDebugLog) {
        log("Overloaded! getMotorPower(): " + String(getMotorPower()));
        log("maxAvailablePowerForMotor(): " + String(maxAvailablePowerForMotor()));
      }
      overLoadedSince = millis();
    } else if (millis() > overLoadedSince + getMaxTimeOverloaded()) {
      beep("12");
      if (motorState == turbo) {
        // Turbo ignores the selected step, so limit the turbo itself
        int speedSteps = getSpeedSteps();
        turboReduction = turbolimit::reduce(turboReduction, speedSteps);
        int step = turbolimit::limitStep(turboReduction, speedSteps);
        log("Overloaded for too long in turbo. Turbo limited to step", step);
        setBarSpeed(step);
      } else {
        log("Overloaded for too long. Lowering speed.");
        speedDown();
        overloadSpeedThrottle = currentMotorStep;
      }
      overLoadedSince = millis();  // causes us to wait again
      // and if necessary, reduce speed again.
    }
  } else if (overLoadedSince != NEVER) {
    overLoadedSince = NEVER;
    overloadSpeedThrottle = NEVER;
    beep("21");
    log("No longer overloaded", 0);
  }
}

void enterCruiseMode() {
  log("Entering cruise mode", 0);
  motorState = cruise;
  setBarSpeed(currentMotorStep);  // Update LED display for cruise mode
}

void leaveCruiseMode() {
  log("leaving cruise mode", 0);
  motorState = off;
  lastActionTime = micros();      // Prevent standby right after leaving cruise control
  setBarSpeed(currentMotorStep);  // Restore normal LED display
}

void enterTurboMode() {
  log("enter turbo mode", 0);
  motorState = turbo;
  turboReduction = 0;
  forceRefreshLedBar();
  setBarSpeed(getSpeedSteps());
  updateBatteryDisplay(true);
}

void leaveTurboMode() {
  log("leaving turbo mode", 0);
  motorState = off;
  turboReduction = 0;
  forceRefreshLedBar();
  setBarSpeed(currentMotorStep);
  updateBatteryDisplay(true);
  lastActionTime = micros();  // Prevent standby right after leaving turbo
}

/**
 * Try to detect if there is a jam. If so, shut down the motor. 
*/
void checkJam() {
  // Do not check for jam when running with no motor.
  if (!HAS_MOTOR)
    return;

  float jamMin = getJamMin();
  float jamThreshold = getJamDetectionThreshold();
  float maxSpeedRpm = getMaxSpeedRpm();

  // An old RPM can look like a jam as the target rises during a link drop.
  static vesclink::FreshSample jamSample;
  uint32_t sampleId = 0;
  float currentRpm = getVescData(&sampleId).rpm;
  bool fresh = jamSample.take(sampleId);
  float rpmEffective = fabs(currentRpm);

  // Without a valid VESC link the rpm is unknown (cleared to 0), which is no jam
  bool rpmValid = vesclink::motorAllowed(getVescLinkStatus());
  if (fresh && rpmValid && motorState != jammed && currentMotorSpeed >= jamMin &&
      rpmEffective / currentMotorSpeed / maxSpeedRpm < jamThreshold) {
    log("MOTOR JAMMED!");
    beep("211");
    motorState = jammed;
  }
  if (motorState == jammed && currentMotorSpeed < 0.0001) {
    log("motor stopped after being jammed. going standby.");
    standBy();
  }
}

// Called by the webserver task (core 0). The main loop executes the command.
void requestRemoteMotorCommand(const motorcmd::Command& cmd) {
  remoteHeartbeat.refresh(millis());
  remoteMailbox.post(cmd);
}

// Called by the webserver task (core 0) for the keepalive action
void remoteControlKeepAlive() {
  remoteHeartbeat.refresh(millis());
}

bool isRemoteMotorCommandPending() {
  return remoteMailbox.pending();
}

static void applyRemoteMotorCommand(const motorcmd::Command& cmd) {
  if (cmd.kind == motorcmd::kStop) {
    // Disable remote control mode and stop motor (step setting is kept)
    remoteControlActive = false;
    remoteHeartbeat.disarm();
    motorState = off;
    lastActionTime = micros();  // Prevent immediate standby
    requestLedBarUpdate();
    log("Remote control stopped motor");
    return;
  }
  remoteControlActive = true;
  if (motorState == standby) {
    wakeUp();
  }
  if (cmd.kind == motorcmd::kSetSpeed) {
    currentMotorStep = motorcmd::percentToStep(cmd.speedPercent, getSpeedSteps());
  } else if (motorState == on) {
    // speedUp()/speedDown() respect the step limits and the overload throttle
    if (cmd.kind == motorcmd::kStepUp) {
      speedUp();
    } else {
      speedDown();
    }
  }
  // A step action on a stopped motor starts it at the current step
  motorState = on;
  lastActionTime = micros();  // Keep motor running (simulates button press)
  requestLedBarUpdate();
  log("Remote control set motor step", currentMotorStep);
}

// Runs in the main loop: executes web remote commands and stops the motor when the web
// remote control no longer confirms its connection.
static void remoteControlLoop() {
  motorcmd::Command cmd;
  if (remoteMailbox.take(cmd)) {
    applyRemoteMotorCommand(cmd);
  }
  if (remoteControlActive && remoteHeartbeat.expired(millis())) {
    remoteControlActive = false;
    remoteHeartbeat.disarm();
    if (motorState == on) {
      motorState = off;
      lastActionTime = micros();
      requestLedBarUpdate();
    }
    log("Remote control connection lost; motor stopped");
  }
}

static bool isDriving(MotorState state) {
  return state == on || state == cruise || state == turbo;
}

/**
 * Without telemetry (VESC not answering) or without a battery (USB power only) the motor must
 * not run: jam, overload and battery protection need the VESC data.
 * Returns true if the motor may run.
 */
static bool checkVescLink() {
  static vesclink::Status lastStatus = vesclink::kUnknown;
  static vesclink::BlockNotice blockNotice;

  vesclink::Status status = getVescLinkStatus();
  if (status != lastStatus) {
    logError(String("VESC link: ") + vesclink::name(status));
    lastStatus = status;
  }

  bool allowed = vesclink::motorAllowed(status);
  bool startRequested =
      isDriving(motorState) || leftButtonState == PRESSED || rightButtonState == PRESSED;
  // Reported once per lever press: 111 = no battery (USB power), 2222 = VESC not answering
  if (blockNotice.update(startRequested && motorState != standby, status)) {
    logError(String("Motor blocked: VESC link ") + vesclink::name(status));
    beep(status == vesclink::kNoBattery ? "111" : "2222");
  }
  if (!allowed && isDriving(motorState)) {
    remoteControlActive = false;
    remoteHeartbeat.disarm();
    if (motorState == turbo) {
      leaveTurboMode();
    } else if (motorState == cruise) {
      leaveCruiseMode();
    } else {
      motorState = off;
      lastActionTime = micros();
      requestLedBarUpdate();
    }
  }
  return allowed;
}

// Only reported; the VESC itself releases the motor on a fault
static void reportVescFault() {
  static uint8_t reported = vescfault::kNone;
  uint8_t fault = getVescFault();
  if (fault != reported) {
    logError(String("VESC fault: ") + vescfault::name(fault) + " (" + String(fault) + ")");
    reported = fault;
  }
}

void motorLoop() {
  reportVescFault();
  remoteControlLoop();
  if (checkVescLink()) {
    preventOverload();  // Needs the input current from the VESC
  }
  checkJam();
  controlStandby();
  controlMotor();
}

// Motor control functions
void setMotorSpeed(int speed) {
  // Convert percentage (0-100) to motor steps (0-maxSteps)
  int maxSteps = getSpeedSteps();
  currentMotorStep = (speed * maxSteps) / 100;

  // Update motor state
  if (speed > 0) {
    motorState = on;
  } else {
    motorState = off;
  }

  // Update LED bar
  setBarSpeed(currentMotorStep);

  // Update last action time
  lastActionTime = micros();
}

void updateMotorState() {
  // Check for standby timeout
  if (motorState == on && !remoteControlActive) {
    unsigned long currentTime = micros();
    if (currentTime - lastActionTime > getStandbyDelay() * 1000000) {
      motorState = standby;
      setBarStandby();
    }
  }
}
