#ifndef batteryLogic_h
#define batteryLogic_h

#include <stdint.h>

/**
 * Hardware independent parts of the battery handling: voltage averaging and state of charge.
 * Header only so the native unit tests can use it without Arduino or FreeRTOS.
 */
namespace battery {

struct VoltToSoc {
  float volt;
  int soc;
};

// Mapping of the voltage of one battery cell to its approximate state of charge.
const VoltToSoc kVoltToSoc[] = {{4.18, 100}, {4.1, 96},  {3.99, 82}, {3.85, 68},
                                {3.77, 58},  {3.58, 34}, {3.42, 20}, {3.33, 14},
                                {3.21, 8},   {3.00, 2},  {2.87, 0}};
const int kVoltToSocLength = sizeof(kVoltToSoc) / sizeof(kVoltToSoc[0]);

const float kEmptyVoltage = -3.0;  // Marks an unused slot in VoltageHistory

/**
 * State of charge (0-100 %) for a pack voltage, interpolated from kVoltToSoc.
 */
inline int stateOfCharge(float packVoltage, int cellsInSeries) {
  if (cellsInSeries <= 0)
    return 0;
  float voltagePerCell = packVoltage / cellsInSeries;
  // Move along the table until we find the row where we have a lower voltage
  int i = 0;
  while (i < kVoltToSocLength && voltagePerCell < kVoltToSoc[i].volt) {
    i++;
  }
  if (i == 0)
    return 100;  // Above the maximum
  if (i == kVoltToSocLength)
    return 0;  // Below the minimum

  VoltToSoc higher = kVoltToSoc[i - 1];
  VoltToSoc lower = kVoltToSoc[i];
  float interpolationFactor = (voltagePerCell - lower.volt) / (higher.volt - lower.volt);
  return lower.soc + interpolationFactor * (higher.soc - lower.soc);
}

/**
 * Ring buffer of the last N voltage measurements. Empty slots are ignored by average().
 */
template <int N>
class VoltageHistory {
public:
  VoltageHistory() { clear(); }

  void clear() {
    for (int i = 0; i < N; i++)
      values_[i] = kEmptyVoltage;
    index_ = 0;
  }

  void record(float voltage) {
    values_[index_] = voltage;
    index_ = (index_ + 1) % N;
  }

  // Average of all valid (positive) values, 0.0 if there are none.
  float average() const {
    float sum = 0.0;
    int count = 0;
    for (int i = 0; i < N; i++) {
      if (values_[i] > 0.0) {
        sum += values_[i];
        count++;
      }
    }
    return count == 0 ? 0.0 : sum / count;
  }

  // True until the first valid (positive) value was recorded.
  bool empty() const { return average() <= 0.0; }

  int index() const { return index_; }

private:
  float values_[N];
  int index_;
};

// Pack internal resistance used to remove the voltage sag under load. The rides showed about
// 80-95 mOhm (2.6 V at 27 A, 3.7 V at 46 A); a lower value under-corrects, so the level is never
// shown too high.
const float kLoadResistanceOhm = 0.06f;
const float kMaxCompensatedCurrentA = 80.0f;  // Ignore implausible current readings

/**
 * Estimated rest voltage for a pack voltage measured at inputCurrentA. Regeneration (negative
 * current) lowers the estimate, which is also on the safe side.
 */
inline float restVoltage(float packVoltage, float inputCurrentA) {
  if (inputCurrentA > kMaxCompensatedCurrentA || inputCurrentA < -kMaxCompensatedCurrentA)
    return packVoltage;
  return packVoltage + inputCurrentA * kLoadResistanceOhm;
}

const float kRestCurrentA = 1.5f;        // Below this input current the voltage is a rest voltage
const uint32_t kRiseIntervalMs = 30000;  // The shown level rises at most 1 % per interval

/**
 * Smooths the shown state of charge without ever showing more than the voltage based value.
 *
 * Under load the pack voltage sags (restVoltage() removes only part of it), so the voltage based
 * value drops and jumps back up when the
 * throttle is released (rides showed 96 -> 83 -> 90 % within minutes). The shown level follows
 * every drop immediately (low battery warnings never come later), but rises only at rest and by
 * at most 1 % per kRiseIntervalMs.
 */
class LevelFilter {
public:
  int update(int rawLevel, float inputCurrentA, uint32_t nowMs) {
    bool atRest = inputCurrentA > -kRestCurrentA && inputCurrentA < kRestCurrentA;
    if (!initialized_) {
      initialized_ = true;
      level_ = rawLevel;
      lastChangeMs_ = nowMs;
      return level_;
    }
    if (rawLevel <= level_) {
      if (rawLevel < level_)
        lastChangeMs_ = nowMs;
      level_ = rawLevel;
    } else if (!atRest) {
      lastChangeMs_ = nowMs;  // Rising needs a full interval at rest
    } else if (nowMs - lastChangeMs_ >= kRiseIntervalMs) {
      level_++;
      lastChangeMs_ = nowMs;
    }
    return level_;
  }

  int level() const { return level_; }

private:
  bool initialized_ = false;
  int level_ = 0;
  uint32_t lastChangeMs_ = 0;
};

}  // namespace battery

#endif
