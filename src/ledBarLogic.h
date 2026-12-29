#ifndef ledBarLogic_h
#define ledBarLogic_h

#include <stdint.h>
#include <math.h>

/**
 * Hardware independent parts of the LED bar: when to send the strip and how to describe a frame.
 * Header only so the native unit tests can use it without Arduino or FreeRTOS.
 */
namespace ledbar {

const int kStrip2Pixels = 10;         // Battery strip (strip 2), fixed length
const int kDefaultStrip1Pixels = 10;  // Default ledBarNum
const int kMaxStrip1Pixels = 50;      // Upper limit of the ledBarNum setting

inline bool validBrightness(int value) {
  return value >= 0 && value <= 255;
}

inline int correctedBrightness(int red, int green, int blue, int brightness) {
  if (brightness <= 0)
    return 0;
  int channels = (red > 25) + (green > 25) + (blue > 25);
  if (channels == 0)
    return brightness;
  float factor = 1.0 / sqrt(channels);
  int corrected = static_cast<int>(brightness * factor);
  if (corrected < 1)
    return 1;
  return corrected > 100 ? 100 : corrected;
}

// A changed frame is sent at most this often.
const uint32_t kMinShowIntervalMs = 100;
// Periodically restore the display in case electrical noise corrupts the data line.
const uint32_t kRefreshIntervalMs = 250;

inline int clampStrip1Pixels(int ledBarNum) {
  if (ledBarNum <= 0)
    return kDefaultStrip1Pixels;
  if (ledBarNum > kMaxStrip1Pixels)
    return kMaxStrip1Pixels;
  return ledBarNum;
}

inline int totalPixels(int ledBarNum) {
  return clampStrip1Pixels(ledBarNum) + kStrip2Pixels;
}

/**
 * Decides when the pixel buffer has to be sent to the LEDs.
 */
class ShowScheduler {
public:
  void markDirty() { dirty_ = true; }
  bool dirty() const { return dirty_; }

  bool due(uint32_t nowMs) const {
    if (!hasShown_)
      return true;
    uint32_t elapsed = nowMs - lastShowMs_;  // Unsigned arithmetic handles millis() overflow
    return elapsed >= (dirty_ ? kMinShowIntervalMs : kRefreshIntervalMs);
  }

  void shown(uint32_t nowMs) {
    lastShowMs_ = nowMs;
    hasShown_ = true;
    dirty_ = false;
  }

private:
  bool dirty_ = true;
  bool hasShown_ = false;
  uint32_t lastShowMs_ = 0;
};

/**
 * One character per pixel for log output: '.' off, R/G/B single channel, O = red+green (orange),
 * P = red+blue (pink), C = green+blue, W = all channels. A channel counts when it reaches
 * a third of the brightest channel.
 */
inline char colorCode(uint32_t color) {
  uint8_t r = (uint8_t)(color >> 16);
  uint8_t g = (uint8_t)(color >> 8);
  uint8_t b = (uint8_t)color;
  uint8_t maxChannel = r > g ? (r > b ? r : b) : (g > b ? g : b);
  if (maxChannel == 0)
    return '.';
  bool rOn = r * 3 >= maxChannel;
  bool gOn = g * 3 >= maxChannel;
  bool bOn = b * 3 >= maxChannel;
  if (rOn && gOn && bOn)
    return 'W';
  if (rOn && gOn)
    return 'O';
  if (rOn && bOn)
    return 'P';
  if (gOn && bOn)
    return 'C';
  if (rOn)
    return 'R';
  if (gOn)
    return 'G';
  return 'B';
}

}  // namespace ledbar

#endif
