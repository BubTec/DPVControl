#ifndef VESC_TASK_H
#define VESC_TASK_H

#include <Arduino.h>
#include <VescUart.h>
#include <datatypes.h>  // Ensure mc_fault_code is available

// Define a public struct that matches VescUart::dataPackage
// VescUart::dataPackage is private in the library, so we need our own definition
struct VescData {
  float avgMotorCurrent = 0;
  float avgInputCurrent = 0;
  float dutyCycleNow = 0;
  float rpm = 0;
  float inpVoltage = 0;
  float ampHours = 0;
  float ampHoursCharged = 0;
  float wattHours = 0;
  float wattHoursCharged = 0;
  long tachometer = 0;
  long tachometerAbs = 0;
  float tempMosfet = 0;
  float tempMotor = 0;
  float pidPos = 0;
  uint8_t id = 0;
  mc_fault_code error = FAULT_CODE_NONE;
};

// Start the VESC communication task
void startVescTask();

// Thread-safe access to VESC data
VescData getVescData();

// Motor loop only. False means the previous target expired; return to standby.
bool setVescTargetRpm(float rpm);

#endif
