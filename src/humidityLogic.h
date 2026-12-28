#ifndef humidityLogic_h
#define humidityLogic_h

#include <math.h>
#include <stdint.h>

/**
 * Humidity warning for the tail section (DHT22), unit tested natively.
 *
 * Real rides (sessions 0001-0032) stayed between 34.6 and 55.1 %RH (median 46 %), also while
 * condensation formed on the cold hull. To avoid false alarms the warning needs the humidity to
 * stay at or above warnPercent for delayMs, and clears only after it stayed below
 * warnPercent - kHysteresisPercent for delayMs. It is not stored across reboots.
 */
namespace humidity {

const int kDefaultWarnPercent = 70;    // 15 points above the highest value seen in use
const int kDefaultDelaySeconds = 300;  // About 10 readings at the 30 s DHT interval
const int kMinWarnPercent = 50;        // 0 disables the warning
const int kMaxWarnPercent = 95;
const int kMinDelaySeconds = 60;
const int kMaxDelaySeconds = 1800;
const float kHysteresisPercent = 8.0f;
const uint32_t kStartupIgnoreMs = 180000;  // The DHT22 settles after power-on
const float kMaxJumpPercent = 20.0f;       // Larger single-step jumps need confirmation
const uint32_t kBlinkHalfPeriodMs = 500;   // 1 Hz blinking on the LED bar

inline bool isValidWarnPercent(int percent) {
  return percent == 0 || (percent >= kMinWarnPercent && percent <= kMaxWarnPercent);
}

inline bool isValidDelaySeconds(int seconds) {
  return seconds >= kMinDelaySeconds && seconds <= kMaxDelaySeconds;
}

// Tail half of the LED bar: on/off phase of the warning blink.
inline bool blinkOn(uint32_t nowMs) {
  return (nowMs / kBlinkHalfPeriodMs) % 2 == 0;
}

class Warning {
public:
  // Feed one DHT reading. valid = false for a failed reading (ignored).
  void update(uint32_t nowMs, float humidityPercent, bool valid, int warnPercent,
              uint32_t delayMs) {
    if (warnPercent <= 0) {
      reset();
      return;
    }
    if (!valid || isnan(humidityPercent) || humidityPercent < 0.0f || humidityPercent > 100.0f)
      return;
    if (!acceptReading(humidityPercent))
      return;
    if (!startupDone_) {
      if (nowMs < kStartupIgnoreMs)
        return;
      startupDone_ = true;  // Only after boot, not again after the millis() overflow
    }

    float warnLevel = static_cast<float>(warnPercent);
    if (!active_) {
      if (humidityPercent >= warnLevel) {
        if (!aboveSince_.set)
          aboveSince_ = {true, nowMs};
        if (nowMs - aboveSince_.ms >= delayMs) {
          active_ = true;
          belowSince_.set = false;
        }
      } else {
        aboveSince_.set = false;
      }
    } else {
      if (humidityPercent < warnLevel - kHysteresisPercent) {
        if (!belowSince_.set)
          belowSince_ = {true, nowMs};
        if (nowMs - belowSince_.ms >= delayMs) {
          active_ = false;
          aboveSince_.set = false;
        }
      } else {
        belowSince_.set = false;
      }
    }
  }

  bool active() const { return active_; }

  void reset() {
    active_ = false;
    aboveSince_.set = false;
    belowSince_.set = false;
    hasLast_ = false;
    hasCandidate_ = false;
  }

private:
  struct Since {
    bool set;
    uint32_t ms;
  };

  // A single jump of more than kMaxJumpPercent is a glitch unless the next reading confirms it.
  bool acceptReading(float value) {
    if (!hasLast_ || fabsf(value - last_) <= kMaxJumpPercent) {
      last_ = value;
      hasLast_ = true;
      hasCandidate_ = false;
      return true;
    }
    if (hasCandidate_ && fabsf(value - candidate_) <= kMaxJumpPercent) {
      last_ = value;
      hasCandidate_ = false;
      return true;
    }
    candidate_ = value;
    hasCandidate_ = true;
    return false;
  }

  bool startupDone_ = false;
  bool active_ = false;
  Since aboveSince_ = {false, 0};
  Since belowSince_ = {false, 0};
  bool hasLast_ = false;
  float last_ = 0.0f;
  bool hasCandidate_ = false;
  float candidate_ = 0.0f;
};

}  // namespace humidity

#endif
