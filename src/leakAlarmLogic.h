#ifndef leakAlarmLogic_h
#define leakAlarmLogic_h

#include <atomic>

/**
 * Reset of the stored (persistent) leak alarms. The webserver task (core 0) only requests the
 * reset; the main loop (core 1), which also sets the alarms, executes it. Pure logic without
 * hardware access, so it can be unit tested natively.
 */
namespace leakalarm {

enum ResetMask { kResetFront = 1, kResetBack = 2, kResetAll = kResetFront | kResetBack };

struct State {
  int front;  // 0 = OK, 1 = stored front alarm
  int back;   // 0 = OK, 1 = stored back alarm
  int global() const { return (front || back) ? 1 : 0; }
};

inline State applyReset(State state, int mask) {
  if (mask & kResetFront) {
    state.front = 0;
  }
  if (mask & kResetBack) {
    state.back = 0;
  }
  return state;
}

class ResetRequest {
public:
  void request(int mask) { pending_.fetch_or(mask & kResetAll); }

  // Returns the requested sensors and clears the request
  int take() { return pending_.exchange(0); }

  bool pending() const { return pending_.load() != 0; }

private:
  std::atomic<int> pending_{0};
};

}  // namespace leakalarm

#endif
