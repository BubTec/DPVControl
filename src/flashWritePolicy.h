#ifndef flashWritePolicy_h
#define flashWritePolicy_h

#include <stdint.h>

/**
 * When the datalogger may write to the flash.
 *
 * A flash write disables the cache of both cores for milliseconds. During a motor ramp that
 * stalls the main loop and the speed setpoint stops for that time, then jumps (felt as a
 * short stutter). Writes are therefore deferred while the motor ramps, but never longer
 * than kMaxDeferMs so logging and runtime saving cannot starve.
 * Header only so the native unit tests can use it.
 */
namespace flashpolicy {

const uint32_t kMaxDeferMs = 10000;

class RampDeferral {
 public:
  bool allowed(bool motorRamping, uint32_t nowMs) {
    if (!motorRamping) {
      deferring_ = false;
      return true;
    }
    if (!deferring_) {
      deferring_ = true;
      sinceMs_ = nowMs;
    }
    return nowMs - sinceMs_ >= kMaxDeferMs;  // Unsigned arithmetic handles millis() overflow
  }

 private:
  bool deferring_ = false;
  uint32_t sinceMs_ = 0;
};

}  // namespace flashpolicy

#endif
