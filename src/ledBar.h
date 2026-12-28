#ifndef ledBar_h
#define ledBar_h

#include <Arduino.h>  // For uint32_t

const int LedBar2_Num = 10;  // (shared) Number of LEDs in the strip

// The setBar* functions only update the pixel buffer. ledBarLoop() (main loop, core 1)
// is the only place that sends the buffer to the LEDs.
void ledBarSetup();
void knightRiderStartup();
void setBarStandby();
void setBarSpeed(int num);
void setBarSpeedCruise(int num);
void setBarBattery(int num);
void setBarLeak(bool frontWet, bool backWet);
void restoreRegularBarDisplay();      // Standby/speed on strip 1, battery on strip 2
void setBarHumidityWarning(bool on);  // on: tail half blue, off: regular display
void setBarPowerBank(bool status);
void setBarLED(int num);
void setBarFlasher(bool status);
void forceRefreshLedBar();
void applyLedBarSettings();  // Thread-safe request to apply LED bar settings changes at runtime

// Helper to set bar with colors (now using uint32_t for efficiency/safety)
void setBar(int stripNumber, int numLEDsOn, uint32_t colorOn, int brightnessOn, uint32_t colorOff,
            int brightnessOff);

void requestLedBarUpdate();  // Thread-safe request to update LED bar (speed/standby)
void ledBarLoop();           // Main loop handler: applies requests and sends the strip

#endif
