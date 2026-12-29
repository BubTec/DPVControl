#ifndef remoteControl_h
#define remoteControl_h

#include <stdint.h>
#include <atomic>
#include "motorCommand.h"

/**
 * Hand-over of web remote control commands from the webserver task (core 0) to the main loop
 * (core 1), and the remote control heartbeat. Pure logic without hardware access, so it can be
 * unit tested natively.
 *
 * Only the main loop changes the motor state. The webserver posts a command; the main loop takes
 * and executes it. A newer command replaces one that was not taken yet.
 *
 * While the web remote control drives the motor, the client has to confirm the connection
 * (any motor command or the keepalive action). Without confirmation for kHeartbeatTimeoutMs
 * the main loop stops the motor.
 */
namespace remotectl {

const uint32_t kHeartbeatTimeoutMs = 5000;

class Mailbox {
public:
  void post(const motorcmd::Command& cmd) {
    // Kind and speed in one atomic value, so the reader never sees a mixed command
    slot_.store(static_cast<int>(cmd.kind) * kKindFactor + cmd.speedPercent);
  }

  bool take(motorcmd::Command& cmd) {
    int value = slot_.exchange(kEmpty);
    if (value == kEmpty) {
      return false;
    }
    cmd.kind = static_cast<motorcmd::Kind>(value / kKindFactor);
    cmd.speedPercent = value % kKindFactor;
    cmd.enabled = cmd.kind != motorcmd::kStop;
    return true;
  }

  bool pending() const { return slot_.load() != kEmpty; }

private:
  static const int kKindFactor = 1000;  // speedPercent is 0..100
  static const int kEmpty = 0;          // motorcmd::kInvalid is never posted
  std::atomic<int> slot_{kEmpty};
};

class Heartbeat {
public:
  void refresh(uint32_t nowMs) {
    lastMs_.store(nowMs);
    armed_.store(true);
  }

  void disarm() { armed_.store(false); }

  // The other core can refresh after the caller reads millis(). A timestamp
  // slightly ahead of nowMs is fresh, not an elapsed interval near UINT32_MAX.
  bool expired(uint32_t nowMs) const {
    if (!armed_.load())
      return false;
    const uint32_t elapsed = nowMs - lastMs_.load();
    return elapsed >= kHeartbeatTimeoutMs && elapsed <= UINT32_MAX / 2;
  }

private:
  std::atomic<uint32_t> lastMs_{0};
  std::atomic<bool> armed_{false};
};

}  // namespace remotectl

#endif
