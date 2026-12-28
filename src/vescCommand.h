#ifndef vescCommand_h
#define vescCommand_h

#include <stdint.h>

/**
 * Which command the VESC task sends for a target speed. Pure logic, unit tested natively.
 *
 * At standstill current 0 is sent instead of 0 eRPM: the VESC then releases the motor
 * (freewheel, turnable by hand) and its output stage stops switching. Holding 0 eRPM keeps
 * the output stage active after a ride, which made the front lamp glow faintly.
 * The command is still sent every cycle so the VESC never runs into its command timeout.
 */
namespace vesccmd {

enum Kind { kRpm, kReleaseCurrent };

inline Kind forTargetRpm(float rpm) {
  return rpm != 0.0f ? kRpm : kReleaseCurrent;
}

// Allow transient loop delays (warning at 30 ms). Checked before each UART command,
// including the first one after a blocking telemetry read.
constexpr uint32_t kTargetTimeoutMs = 250;

class TargetWatchdog {
 public:
  // Only the motor loop publishes. Reject its first update after a timeout so it
  // can enter standby without briefly restoring thrust, even if both tasks stalled.
  bool publish(float rpm, uint32_t now) {
    expire(now);
    if (expired_) {
      expired_ = false;
      return false;
    }
    rpm_ = rpm;
    updated_ = now;
    return true;
  }

  float read(uint32_t now) {
    expire(now);
    return rpm_;
  }

 private:
  void expire(uint32_t now) {
    if (rpm_ != 0.0f && now - updated_ >= kTargetTimeoutMs) {
      rpm_ = 0.0f;
      expired_ = true;
    }
  }

  float rpm_ = 0.0f;
  uint32_t updated_ = 0;
  bool expired_ = false;
};

}  // namespace vesccmd

#endif
