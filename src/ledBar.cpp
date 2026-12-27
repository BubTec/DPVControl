#include "ledBar.h"
#include <Adafruit_NeoPixel.h>
#include "constants.h"
#include "motor.h"
#include "settings.h"
#include "log.h"
#include "battery.h"
#include "flash_guard.h"
#include "ledBarLogic.h"
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

/**
* Code that controls the two led strips.
*
* The setBar* functions only change the pixel buffer. The buffer is sent to the LEDs
* exclusively by ledBarLoop() in the main loop (core 1): after changes (rate limited) and
* periodically, so a frame corrupted on the data line is repaired within about a second.
*/

/*
*  CONSTANTS
*/
const int LEDBar_Brightness = 15;

/*
* GLOBAL VARIABLES 
*/
// Sized for the default length here, resized to the configured length in ledBarSetup().
Adafruit_NeoPixel strip = Adafruit_NeoPixel(ledbar::totalPixels(ledbar::kDefaultStrip1Pixels),
                                            PIN_LEDBAR, NEO_GRB + NEO_KHZ800);

// Length of strip 1 the pixel buffer is currently sized for. Only changed in the main loop.
static int activeLedBarNum = ledbar::kDefaultStrip1Pixels;

// Variables to track last displayed state to prevent unnecessary updates
static int lastDisplayedSpeed = -1;
static int lastDisplayedMotorState = -1;
static int lastDisplayedBattery = -1;

// Protects the pixel buffer: setBar* may be called from other tasks, show() runs in the main loop.
static SemaphoreHandle_t pixelMutex = nullptr;
static const TickType_t PIXEL_LOCK_TIMEOUT = pdMS_TO_TICKS(50);

static ledbar::ShowScheduler showScheduler;
static volatile bool ledBarUpdateRequested = false;
static volatile bool ledBarSettingsRequested = false;

// Frame description for the debug log, one line per strip: "LEDBAR S1=PPP......." / "LEDBAR S2=RRGGGGGGGG"
static const int FRAME_TEXT_SIZE = 16 + ledbar::kMaxStrip1Pixels;
static char lastLoggedStrip1[FRAME_TEXT_SIZE] = "";
static char lastLoggedStrip2[FRAME_TEXT_SIZE] = "";

// Forward declaration for special reverse pattern
static void setBarReversePattern();

static bool lockPixels() {
  if (pixelMutex == nullptr) {
    return true; // Setup phase, no other task running yet
  }
  if (xSemaphoreTake(pixelMutex, PIXEL_LOCK_TIMEOUT) == pdTRUE) {
    return true;
  }
  logError("ERROR: LED bar pixel buffer lock timeout");
  return false;
}

static void unlockPixels() {
  if (pixelMutex != nullptr) {
    xSemaphoreGive(pixelMutex);
  }
}

void requestLedBarUpdate() {
    ledBarUpdateRequested = true;
}

// Helper function to safely get LED strip boundaries
static void getStripBoundaries(int stripNumber, int& startIndex, int& endIndex) {
    if (stripNumber == 1) {
        startIndex = 0;
        endIndex = activeLedBarNum;
    } else if (stripNumber == 2) {
        startIndex = activeLedBarNum;
        endIndex = activeLedBarNum + LedBar2_Num;
    } else {
        // Invalid strip number
        startIndex = 0;
        endIndex = 0;
    }
}

// Sets one pixel in the buffer and marks the frame dirty if the color changed.
// Caller must hold the pixel lock.
static void setPixel(int index, uint32_t color) {
    if (index < 0 || index >= (int)strip.numPixels()) {
        return;
    }
    if (strip.getPixelColor(index) != color) {
        strip.setPixelColor(index, color);
        showScheduler.markDirty();
    }
}

// Resizes the pixel buffer to the configured strip 1 length. Main loop / setup only.
static void resizeStrip(int ledBarNum) {
    int strip1Pixels = ledbar::clampStrip1Pixels(ledBarNum);
    if (!lockPixels()) {
        return;
    }
    uint16_t total = (uint16_t)ledbar::totalPixels(strip1Pixels);
    if (strip.numPixels() != total) {
        strip.updateLength(total); // Reallocates and clears the buffer
    }
    activeLedBarNum = strip1Pixels;
    showScheduler.markDirty();
    unlockPixels();
}

// Function to calculate brightness correction based on active RGB channels
// This ensures that all colors appear equally bright regardless of how many LEDs are active
static int calculateBrightnessCorrectedValue(int red, int green, int blue, int targetBrightness) {
    // Count how many channels are significantly active (above 10% of max)
    int activeChannels = 0;
    if (red > 25) activeChannels++;      // > 10% of 255
    if (green > 25) activeChannels++;    // > 10% of 255  
    if (blue > 25) activeChannels++;     // > 10% of 255
    
    // Avoid division by zero
    if (activeChannels == 0) return targetBrightness;
    
    // Reduce brightness proportionally to number of active channels
    // Single channel (R, G, or B): 100% brightness
    // Two channels (RG, RB, GB): ~71% brightness  
    // Three channels (RGB): ~58% brightness
    float correctionFactor = 1.0 / sqrt(activeChannels);
    
    int correctedBrightness = (int)(targetBrightness * correctionFactor);
    
    // Ensure we don't go below minimum threshold or above maximum
    if (correctedBrightness < 1) correctedBrightness = 1;
    if (correctedBrightness > 100) correctedBrightness = 100;
    
    return correctedBrightness;
}

// Builds the description of one strip. Caller must hold the pixel lock.
static void describeStrip(int stripNumber, char* text, int size) {
    int startIndex, endIndex;
    getStripBoundaries(stripNumber, startIndex, endIndex);
    int pos = snprintf(text, size, "LEDBAR S%d=", stripNumber);
    for (int i = startIndex; i < endIndex && pos < size - 1; i++) {
        text[pos++] = ledbar::colorCode(strip.getPixelColor(i));
    }
    text[pos] = '\0';
}

static void logIfChanged(const char* text, char* lastLogged, int size) {
    if (text[0] == '\0' || strcmp(text, lastLogged) == 0) {
        return;
    }
    strncpy(lastLogged, text, size - 1);
    lastLogged[size - 1] = '\0';
    logDebug(text);
}

// Re-applies the regular display (standby/speed on strip 1, battery on strip 2).
static void showRegularState() {
    forceRefreshLedBar();
    if (motorState == standby) {
        setBarStandby();
    } else {
        setBarSpeed(currentMotorStep);
    }
    int steps = (batteryLevel + 5) / LedBar2_Num;
    steps = constrain(steps, 0, LedBar2_Num);
    setBarBattery(steps);
}

static void applyLedBarSettingsNow() {
    resizeStrip(getLedBarNum());
    showRegularState();

    String settingsMsg = "LED bar settings applied - LEDs: " + String(getLedBarNum()) + 
                        ", Brightness: " + String(getLedBarBrightness()) + 
                        ", Brightness2: " + String(getLedBarBrightnessSecond());
    log(settingsMsg.c_str());
}

void ledBarLoop() {
    if (ledBarSettingsRequested) {
        ledBarSettingsRequested = false;
        applyLedBarSettingsNow();
    }

    if (ledBarUpdateRequested) {
        ledBarUpdateRequested = false;
        
        // Re-apply current state based on motor state
        // Note: motorState and currentMotorStep are externs available via motor.h
        if (motorState == standby) {
            setBarStandby();
        } else {
            setBarSpeed(currentMotorStep);
        }
    }

    uint32_t now = millis();
    if (!showScheduler.due(now)) {
        return;
    }
    // Never send while the flash is written; the next loop tries again.
    if (!flashGuardTryTake()) {
        return;
    }
    char strip1Text[FRAME_TEXT_SIZE] = "";
    char strip2Text[FRAME_TEXT_SIZE] = "";
    if (lockPixels()) {
        bool changed = showScheduler.dirty();
        strip.show();
        showScheduler.shown(now);
        if (changed) {
            describeStrip(1, strip1Text, sizeof(strip1Text));
            describeStrip(2, strip2Text, sizeof(strip2Text));
        }
        unlockPixels();
    }
    flashGuardGive();

    // Logged outside the locks: serial output is slow.
    logIfChanged(strip1Text, lastLoggedStrip1, sizeof(lastLoggedStrip1));
    logIfChanged(strip2Text, lastLoggedStrip2, sizeof(lastLoggedStrip2));
}

void ledBarSetup(){
  if (pixelMutex == nullptr) {
    pixelMutex = xSemaphoreCreateMutex();
  }
  resizeStrip(getLedBarNum());
  strip.begin();

  // Explicitly clear both strips first
  strip.clear();
  strip.show();

  // Run Knight Rider startup animation
  knightRiderStartup();

  // Regular display; ledBarLoop() sends it in the first loop
  showRegularState();
}


void setBar(int stripNumber, int numLEDsOn, uint32_t colorOn, int brightnessOn, uint32_t colorOff, int brightnessOff) {
  // Make sure that stripNumber is valid (1 for the first strip, 2 for the second strip)
  if (stripNumber != 1 && stripNumber != 2) {
    log("ERROR: Invalid stripNumber: " + String(stripNumber));
    return; // Unauthorized value, do nothing
  }

  if (!lockPixels()) {
    return;
  }

  // Get safe strip boundaries
  int startIndex, endIndex;
  getStripBoundaries(stripNumber, startIndex, endIndex);
  
  // Validate numLEDsOn against strip boundaries
  int maxLEDs = endIndex - startIndex;
  numLEDsOn = constrain(numLEDsOn, 0, maxLEDs);

  // Extract RGB from uint32_t
  int redOn = (uint8_t)(colorOn >> 16);
  int greenOn = (uint8_t)(colorOn >> 8);
  int blueOn = (uint8_t)colorOn;

  // Apply brightness correction for ON color
  int correctedBrightnessOn = calculateBrightnessCorrectedValue(redOn, greenOn, blueOn, brightnessOn);

  // Set the LEDs according to the specified brightness and colors
  for (int i = startIndex; i < startIndex + numLEDsOn; i++) {
    int dimmed_color_r = redOn * correctedBrightnessOn / 100;
    int dimmed_color_g = greenOn * correctedBrightnessOn / 100;
    int dimmed_color_b = blueOn * correctedBrightnessOn / 100;
    setPixel(i, strip.Color(dimmed_color_r, dimmed_color_g, dimmed_color_b));
  }

  // Extract RGB from uint32_t
  int redOff = (uint8_t)(colorOff >> 16);
  int greenOff = (uint8_t)(colorOff >> 8);
  int blueOff = (uint8_t)colorOff;

  // Apply brightness correction for OFF color
  int correctedBrightnessOff = calculateBrightnessCorrectedValue(redOff, greenOff, blueOff, brightnessOff);

  // Set the LEDs for the side that is switched off
  for (int i = startIndex + numLEDsOn; i < endIndex; i++) {
    setPixel(i, strip.Color(redOff * correctedBrightnessOff / 100, greenOff * correctedBrightnessOff / 100, blueOff * correctedBrightnessOff / 100));
  }

  unlockPixels();
}

void setBarStandby() {
    // Reset cache when entering special mode (only for Strip 1)
    lastDisplayedSpeed = -1;
    lastDisplayedMotorState = -1;
    // Don't reset lastDisplayedBattery as it's for Strip 2 and should not be affected
    
    int brightness = getLedBarBrightnessSecond();
    if (brightness == 0) brightness = 3; // Default brightness if settings are not loaded yet
    
    setBar(1, activeLedBarNum, 0xe38f09, brightness, 0x000000, 0);
}

void setBarSpeed(int num) {
    // Only update if speed or motor state has changed
    if (num != lastDisplayedSpeed || motorState != lastDisplayedMotorState) {
        lastDisplayedSpeed = num;
        lastDisplayedMotorState = motorState;
        
        if (isReverseModeActive()) {
            // In reverse mode we always show a dedicated pattern on strip 1
            setBarReversePattern();
        } else if (motorState == cruise) {
            setBarSpeedCruise(num);
        } else {
            setBar(1, num, 0xcb1bf2, getLedBarBrightness(), 0x000000, 0);
        }
    }
}

void setBarSpeedCruise(int num) {
    if (num <= 0) {
        setBar(1, 0, 0x000000, 0, 0x000000, 0);
        return;
    }
    
    if (!lockPixels()) {
        return;
    }

    // Get strip boundaries for validation
    int startIndex, endIndex;
    getStripBoundaries(1, startIndex, endIndex);
    int maxLEDs = endIndex - startIndex;
    
    // Validate num against strip boundaries
    num = constrain(num, 1, maxLEDs);
    
    int correctedBrightness = calculateBrightnessCorrectedValue(203, 27, 242, getLedBarBrightness());
    int dimmed_r = 203 * correctedBrightness / 100;
    int dimmed_g = 27 * correctedBrightness / 100;
    int dimmed_b = 242 * correctedBrightness / 100;
    int correctedRedBrightness = calculateBrightnessCorrectedValue(255, 0, 0, getLedBarBrightness());
    int redValue = 255 * correctedRedBrightness / 100;

    // All LEDs except the last one pink, the last one red, the rest off
    int lastLEDIndex = startIndex + num - 1;
    for (int i = startIndex; i < endIndex; i++) {
        if (i < lastLEDIndex) {
            setPixel(i, strip.Color(dimmed_r, dimmed_g, dimmed_b));
        } else if (i == lastLEDIndex) {
            setPixel(i, strip.Color(redValue, 0, 0));
        } else {
            setPixel(i, strip.Color(0, 0, 0));
        }
    }
    
    unlockPixels();
}

void setBarBattery(int num) {
  // Only update if battery level has changed
  if (num != lastDisplayedBattery) {
    lastDisplayedBattery = num;
    int totalBatteryLeds = LedBar2_Num;
    int greenSegments = constrain(num, 0, totalBatteryLeds);
    int redSegments = totalBatteryLeds - greenSegments;
    setBar(2, redSegments, 0xe30b0b, getLedBarBrightnessSecond(), 0x0a9e08, getLedBarBrightness());
  }
}

void setBarLeak() {
    // Reset cache when entering special mode
    lastDisplayedSpeed = -1;
    lastDisplayedMotorState = -1;
    
    int frontLeakState = digitalRead(PIN_LEAK_FRONT);
    int backLeakState = digitalRead(PIN_LEAK_BACK);

    if (backLeakState == LOW && frontLeakState == LOW) {
      setBar(1, activeLedBarNum, 0x0000FF, getLedBarBrightness(), 0x0000FF, 0);
    } else if (backLeakState == LOW) {
      setBar(1, activeLedBarNum/2, 0x0000FF, getLedBarBrightness(), 0x0000FF, 0);
    } else if(frontLeakState == LOW) {
      setBar(1, activeLedBarNum/2, 0x0000FF, 0, 0x0000FF, getLedBarBrightness());
    }
}

void setBarPowerBank(bool status) {
  // Reset cache when entering special mode
  lastDisplayedSpeed = -1;
  lastDisplayedMotorState = -1;
  int numLeds = activeLedBarNum - 1;
  if (status){
      setBar(1, numLeds, 0x000000, 0, 0x036ffc, getLedBarBrightness());
  }
  else {
      setBar(1, numLeds, 0x000000, 0, 0xff0000, getLedBarBrightness());
  }  
}

void setBarLED(int num) {
    // Reset cache when entering special mode
    lastDisplayedSpeed = -1;
    lastDisplayedMotorState = -1;

    // For lamp levels: 0=OFF (0 LEDs), 1-4 = brightness levels (1-4 LEDs)
    // We want the LEDs to build up from right to left
    int numOn = num; // num is already the correct number of LEDs to show
    int numOff = activeLedBarNum - numOn;
    
    // Display: OFF LEDs on left (black), ON LEDs on right (white)
    // This makes the brightness build up from right to left
    setBar(1, numOff, 0x000000, 0, 0xFFFFFF, getLedBarBrightness());
}

void setBarFlasher(bool status) {
  // Reset cache when entering or leaving special mode to force refresh
  lastDisplayedSpeed = -1;
  lastDisplayedMotorState = -1;
  if (status) {
    setBar(1, activeLedBarNum, 0xFFFFFF, getLedBarBrightness(), 0x000000, 0); // All LEDs white
  }
  // When leaving, the status restoration is handled by the caller
}

// Special pattern to indicate reverse mode:
// All LEDs on strip 1 are lit with alternating red and blue.
static void setBarReversePattern() {
  if (!lockPixels()) {
    return;
  }

  int startIndex, endIndex;
  getStripBoundaries(1, startIndex, endIndex);

  int brightness = getLedBarBrightness();
  if (brightness == 0) brightness = LEDBar_Brightness;

  // Pre-compute brightness correction for red and blue
  int redCorrected = calculateBrightnessCorrectedValue(255, 0, 0, brightness);
  int blueCorrected = calculateBrightnessCorrectedValue(0, 0, 255, brightness);
  uint32_t red = strip.Color(255 * redCorrected / 100, 0, 0);
  uint32_t blue = strip.Color(0, 0, 255 * blueCorrected / 100);

  // Set alternating red/blue pattern across all LEDs on strip 1
  for (int i = startIndex; i < endIndex; i++) {
    setPixel(i, ((i - startIndex) % 2 == 0) ? red : blue);
  }

  unlockPixels();
}

// Function to force refresh of LED bar (invalidate cache)
void forceRefreshLedBar() {
  lastDisplayedSpeed = -1;
  lastDisplayedMotorState = -1;
  lastDisplayedBattery = -1;
}

// Thread-safe: may be called from the webserver task. The main loop applies the settings,
// because resizing the pixel buffer must not race with show().
void applyLedBarSettings() {
  log("Applying LED bar settings changes...");
  ledBarSettingsRequested = true;
}

// Knight Rider startup animation. Setup only: sends frames directly.
void knightRiderStartup() {
  const int delayTime = 30; // ms between steps 
  const int maxBrightness = 80; // Maximum brightness for the effect
  const uint32_t off = strip.Color(0, 0, 0);
  const uint32_t mainLed = strip.Color(maxBrightness, 0, 0);
  const uint32_t trail1 = strip.Color(maxBrightness / 3, 0, 0);
  const uint32_t trail2 = strip.Color(maxBrightness / 8, 0, 0);
  int ledBarNum = activeLedBarNum;
  int totalLEDs = ledBarNum + LedBar2_Num;

  if (!lockPixels()) {
    return;
  }

  // Run the effect 2 times
  for (int cycle = 0; cycle < 2; cycle++) {
    // Forward sweep: Strip 1 (left to right), Strip 2 (right to left)
    for (int pos = 0; pos < ledBarNum; pos++) {
      for (int i = 0; i < totalLEDs; i++) {
        setPixel(i, off);
      }

      // Strip 1 (lower strip): left to right (positions 0 to ledBarNum-1)
      setPixel(pos, mainLed);
      if (pos > 0) setPixel(pos - 1, trail1);
      if (pos > 1) setPixel(pos - 2, trail2);
      
      // Strip 2 (upper strip): right to left (positions ledBarNum to ledBarNum+LedBar2_Num-1)
      int strip2Pos = ledBarNum + (LedBar2_Num - 1 - pos);
      if (strip2Pos >= ledBarNum && strip2Pos < totalLEDs) {
        setPixel(strip2Pos, mainLed);
        if (pos > 0 && strip2Pos + 1 < totalLEDs) setPixel(strip2Pos + 1, trail1);
        if (pos > 1 && strip2Pos + 2 < totalLEDs) setPixel(strip2Pos + 2, trail2);
      }
      
      strip.show();
      delay(delayTime);
    }

    // Backward sweep: Strip 1 (right to left), Strip 2 (left to right)
    for (int pos = ledBarNum - 1; pos >= 0; pos--) {
      for (int i = 0; i < totalLEDs; i++) {
        setPixel(i, off);
      }

      setPixel(pos, mainLed);
      if (pos < ledBarNum - 1) setPixel(pos + 1, trail1);
      if (pos < ledBarNum - 2) setPixel(pos + 2, trail2);
      
      int strip2Pos = ledBarNum + (LedBar2_Num - 1 - pos);
      if (strip2Pos >= ledBarNum && strip2Pos < totalLEDs) {
        setPixel(strip2Pos, mainLed);
        if (pos < ledBarNum - 1 && strip2Pos - 1 >= ledBarNum) setPixel(strip2Pos - 1, trail1);
        if (pos < ledBarNum - 2 && strip2Pos - 2 >= ledBarNum) setPixel(strip2Pos - 2, trail2);
      }
      
      strip.show();
      delay(delayTime);
    }
  }

  // Clear all LEDs after animation
  for (int i = 0; i < totalLEDs; i++) {
    setPixel(i, off);
  }
  strip.show();
  
  unlockPixels();
}
