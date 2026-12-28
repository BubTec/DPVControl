#pragma once

#include <VescUart.h>
#include <Arduino.h>
#include "motorCommand.h"

// Motor states
enum MotorState { standby, on, off, cruise, turbo, jammed };

// External variables
extern MotorState motorState;
extern bool remoteControlActive;  // Flag for remote control override
extern int currentMotorStep;      // Current speed step (1 to speedSteps)
extern unsigned long lastActionTime;
extern bool reverseModeActive;  // true if reverse drive mode is enabled

extern const bool HAS_MOTOR;  // Indicates that we have an actual motor plugged in.

// Motor control functions
void setMotorSpeed(int speed);
void updateMotorState();
int getSpeedSteps();
int getStandbyDelay();
long getMaxTimeOverloaded();

void motorSetup();
void motorLoop();
void speedUp();
void speedDown();
void wakeUp();
void standBy();
void enterCruiseMode();
void leaveCruiseMode();
void enterTurboMode();
void leaveTurboMode();
void toggleReverseMode();
bool isReverseModeActive();
void updateReverseDirection(bool leftHeld, bool rightHeld);  // Left = backward, right = forward
bool isMotorRamping();  // Thread-safe: soft start/stop in progress (setpoint still moving)

// Web remote control, called by the webserver task (core 0). The main loop executes the
// command and stops the motor if no command or keepalive arrives for
// remotectl::kHeartbeatTimeoutMs.
void requestRemoteMotorCommand(const motorcmd::Command& cmd);
void remoteControlKeepAlive();
bool isRemoteMotorCommandPending();
