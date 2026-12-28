#ifndef healthLogic_h
#define healthLogic_h

#include <stddef.h>
#include <stdint.h>

/**
 * Hardware independent parts of the system health monitor (reset reasons, heap and stack
 * limits, stable boot). Header only so the native unit tests can use it.
 */
namespace health {

// Mirrors esp_reset_reason_t; mapped in system_health.cpp
enum ResetReason {
  kResetUnknown,
  kResetPowerOn,
  kResetExternal,
  kResetSoftware,
  kResetPanic,
  kResetIntWdt,
  kResetTaskWdt,
  kResetOtherWdt,
  kResetDeepSleep,
  kResetBrownout,
  kResetSdio
};

inline const char* resetReasonName(ResetReason reason) {
  switch (reason) {
    case kResetPowerOn:
      return "powerOn";
    case kResetExternal:
      return "external";
    case kResetSoftware:
      return "software";
    case kResetPanic:
      return "panic";
    case kResetIntWdt:
      return "interruptWatchdog";
    case kResetTaskWdt:
      return "taskWatchdog";
    case kResetOtherWdt:
      return "otherWatchdog";
    case kResetDeepSleep:
      return "deepSleep";
    case kResetBrownout:
      return "brownout";
    case kResetSdio:
      return "sdio";
    default:
      return "unknown";
  }
}

// Crashes, watchdogs and supply dips. Power-on, reboots by the firmware or the user are expected.
inline bool isUnexpectedReset(ResetReason reason) {
  return reason == kResetPanic || reason == kResetIntWdt || reason == kResetTaskWdt ||
         reason == kResetOtherWdt || reason == kResetBrownout;
}

// After this uptime the firmware counts as working: a pending OTA image is confirmed.
constexpr uint32_t kStableUptimeMs = 30000;

constexpr uint32_t kReportIntervalMs = 60000;
constexpr uint32_t kMinStackBytes = 512;        // Warn below this stack high water mark
constexpr size_t kCriticalLargestBlock = 8192;  // Heap fragmented: larger allocations fail
constexpr uint32_t kCriticalHoldMs = 60000;     // Heap must stay critical this long
constexpr uint32_t kControlGapWarnMs = 50;      // VESC command gap worth a log line

inline bool stackLow(uint32_t highWaterMarkBytes) {
  return highWaterMarkBytes < kMinStackBytes;
}

/**
 * Restarts the device in a controlled way when the heap stays critical. Only in standby: a
 * restart must never stop the motor or happen while the diver might start it any moment.
 */
class HeapGuard {
public:
  bool shouldRestart(uint32_t now, size_t largestFreeBlock, bool motorInStandby) {
    if (largestFreeBlock >= kCriticalLargestBlock) {
      critical_ = false;
      return false;
    }
    if (!critical_) {
      critical_ = true;
      since_ = now;
    }
    return motorInStandby && now - since_ >= kCriticalHoldMs;
  }

  bool critical() const { return critical_; }

private:
  bool critical_ = false;
  uint32_t since_ = 0;
};

}  // namespace health

#endif
