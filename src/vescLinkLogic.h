#ifndef vescLinkLogic_h
#define vescLinkLogic_h

#include <stdint.h>
#include <string.h>

/**
 * State of the UART link to the VESC. Pure logic, unit tested natively.
 *
 * The motor may only run while the VESC answers and reports a real battery: without telemetry
 * the jam, overload and battery protection are blind. On USB power only (battery disconnected)
 * the VESC still answers but reports about 4-5 V and cannot drive the motor.
 */
namespace vesclink {

enum Status { kUnknown, kOk, kNoBattery, kLost };

// No valid reply for this long: link lost (telemetry is read every 100 ms)
constexpr uint32_t kLostAfterMs = 2000;
// Below this a pack is not a battery (USB power reports ~4-5 V, 13S empty is ~37 V)
constexpr float kMinCellVoltage = 2.0f;
constexpr float kMinPackVoltage = 10.0f;

inline float minBatteryVoltage(int cellsInSeries) {
  float perCells = cellsInSeries > 0 ? cellsInSeries * kMinCellVoltage : 0.0f;
  return perCells > kMinPackVoltage ? perCells : kMinPackVoltage;
}

inline bool batteryPresent(float packVoltage, int cellsInSeries) {
  return packVoltage >= minBatteryVoltage(cellsInSeries);
}

inline bool motorAllowed(Status status) {
  return status == kOk;
}

inline const char* name(Status status) {
  switch (status) {
    case kOk:
      return "ok";
    case kNoBattery:
      return "noBattery";
    case kLost:
      return "lost";
    default:
      return "unknown";
  }
}

inline bool isValidName(const char* text) {
  return text != nullptr && (strcmp(text, "ok") == 0 || strcmp(text, "noBattery") == 0 ||
                             strcmp(text, "lost") == 0 || strcmp(text, "unknown") == 0);
}

/**
 * Fed by the VESC task with every telemetry read. Wrap-around safe.
 */
class Monitor {
public:
  void begin(uint32_t now) {
    lastReply_ = now;
    hasReply_ = false;
    battery_ = false;
    failures_ = 0;
  }

  void onReply(uint32_t now, float packVoltage, int cellsInSeries) {
    lastReply_ = now;
    hasReply_ = true;
    battery_ = batteryPresent(packVoltage, cellsInSeries);
    failures_ = 0;
  }

  void onFailure() {
    if (failures_ < UINT32_MAX)
      failures_++;
  }

  Status status(uint32_t now) const {
    if (now - lastReply_ >= kLostAfterMs)
      return kLost;
    if (!hasReply_)
      return kUnknown;
    return battery_ ? kOk : kNoBattery;
  }

  uint32_t consecutiveFailures() const { return failures_; }

private:
  uint32_t lastReply_ = 0;
  bool hasReply_ = false;
  bool battery_ = false;
  uint32_t failures_ = 0;
};

/**
 * Decides when the motor loop reports a blocked start: once per lever press (or link change),
 * not every loop while the lever is held.
 */
class BlockNotice {
public:
  // Returns true when the blocked start should be reported (beep/log) now.
  bool update(bool startRequested, Status status) {
    if (motorAllowed(status) || !startRequested) {
      reported_ = false;
      return false;
    }
    if (reported_ && status == reportedStatus_)
      return false;
    reported_ = true;
    reportedStatus_ = status;
    return true;
  }

private:
  bool reported_ = false;
  Status reportedStatus_ = kUnknown;
};

// Use each published telemetry snapshot only once. An invalid read must not make
// the previous snapshot eligible again.
class FreshSample {
 public:
  bool take(uint32_t id) {
    if (id == 0 || id == last_)
      return false;
    last_ = id;
    return true;
  }

 private:
  uint32_t last_ = 0;
};

}  // namespace vesclink

#endif
