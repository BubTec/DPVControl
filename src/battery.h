#ifndef battery_h
#define battery_h

#include <atomic>

// Battery
extern std::atomic<int> batteryLevel;  // 0 to 100% state of charge. Written by the VESC task.

// False until the VESC reported a real battery voltage (not on USB power only)
bool isBatteryLevelKnown();

void batterySetup();

void outputBatteryInfo();

void BatteryLevelAlert();

// voltage: pack voltage, inputCurrent: VESC input current (A), used to detect rest phases
void updateBatteryLevel(float voltage, float inputCurrent);

// Update the LED display for battery level (call from main loop)
void updateBatteryDisplay(bool forceRefresh = false);

// Function to get the battery voltage
float getBatteryVoltage();

// Get average voltage from measurements
float getAvergageVoltage();

#endif
