#ifndef leakAlarmLogic_h
#define leakAlarmLogic_h

#include <atomic>
#include <stdint.h>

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

/**
 * Hands the stored alarm state from the main loop to the datalogger task, which writes the file.
 * Writing LittleFS took the main loop up to seconds (QEMU stress ride) while it reads the levers
 * and feeds the motor target. The newest state wins; a failed write is retried unless a newer
 * state was requested in the meantime.
 */
class SaveRequest {
public:
  void request(State state) { pending_.store(encode(state)); }

  // Returns the state to write and clears the request
  bool take(State& out) {
    int value = pending_.exchange(kNone);
    if (value == kNone)
      return false;
    out = decode(value);
    return true;
  }

  void retry(State state) {
    int expected = kNone;
    pending_.compare_exchange_strong(expected, encode(state));
  }

  bool pending() const { return pending_.load() != kNone; }

private:
  static constexpr int kNone = -1;
  static int encode(State s) { return (s.front ? 1 : 0) | (s.back ? 2 : 0); }
  static State decode(int v) { return {(v & 1) ? 1 : 0, (v & 2) ? 1 : 0}; }
  std::atomic<int> pending_{kNone};
};

// A sensor state counts only after it was read unchanged for this long (filters single spikes)
constexpr uint32_t kDebounceMs = 100;

class Debouncer {
public:
  // raw: true = sensor reports water. Returns the debounced state.
  bool update(bool raw, uint32_t now) {
    if (!started_) {
      started_ = true;
      candidate_ = raw;
      since_ = now;
      return stable_;
    }
    if (raw != candidate_) {
      candidate_ = raw;
      since_ = now;
    } else if (raw != stable_ && now - since_ >= kDebounceMs) {
      stable_ = raw;
    }
    return stable_;
  }

  bool state() const { return stable_; }

private:
  bool started_ = false;
  bool candidate_ = false;
  bool stable_ = false;
  uint32_t since_ = 0;
};

/**
 * Parses the stored alarm file: three lines "global", "front", "back", each "0" or "1".
 * Returns false for a damaged file; the caller must then assume an alarm (fail safe).
 */
inline bool parseStored(const char* text, State& out) {
  if (text == nullptr)
    return false;
  int values[3];
  int count = 0;
  const char* p = text;
  while (*p != '\0' && count < 3) {
    while (*p == ' ' || *p == '\r' || *p == '\n' || *p == '\t')
      p++;
    if (*p == '\0')
      break;
    if (*p != '0' && *p != '1')
      return false;
    values[count++] = *p - '0';
    p++;
    if (*p != '\0' && *p != '\r' && *p != '\n' && *p != ' ' && *p != '\t')
      return false;  // More than one character in the line
  }
  if (count != 3)
    return false;
  out.front = values[1];
  out.back = values[2];
  if (values[0] == 1 && out.global() == 0) {
    out.front = 1;  // Old file with only the global flag: keep the alarm
    out.back = 1;
  }
  return true;
}

inline State failSafeState() {
  return {1, 1};
}

// LED bar state for the leak sensors: the leak display stays while a sensor is wet and the
// regular display is restored once when it clears again.
enum class BarAction { None, Show, Restore };

class LeakBarDisplay {
public:
  BarAction update(bool leakActive) {
    if (leakActive) {
      shown_ = true;
      return BarAction::Show;
    }
    if (shown_) {
      shown_ = false;
      return BarAction::Restore;
    }
    return BarAction::None;
  }

  bool shown() const { return shown_; }

private:
  bool shown_ = false;
};

// A stored alarm whose sensor is dry again is shown on the LED bar for kReminderShowMs at the
// end of every kReminderPeriodMs, the same period as the leak beep (BeepForLeak).
constexpr uint32_t kReminderPeriodMs = 10000;
constexpr uint32_t kReminderShowMs = 2000;

class StoredAlarmReminder {
public:
  // Returns true while the reminder is to be shown
  bool update(bool stored, bool wet, uint32_t now) {
    if (!stored || wet) {
      running_ = false;  // The live leak display has priority; count again once dry
      return false;
    }
    if (!running_) {
      running_ = true;
      since_ = now;
    }
    return (now - since_) % kReminderPeriodMs >= kReminderPeriodMs - kReminderShowMs;
  }

private:
  bool running_ = false;
  uint32_t since_ = 0;
};

}  // namespace leakalarm

#endif
