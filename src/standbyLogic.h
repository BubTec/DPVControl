#ifndef standbyLogic_h
#define standbyLogic_h

#include <stdint.h>

/**
 * Standby and SOS timing, header only for the native unit tests.
 *
 * All times come from millis(). Only differences are compared, so the result stays correct when the
 * 32 bit counter overflows (every 49.7 days). With micros() it overflowed every 71.6 minutes: the
 * SOS stopped for the whole start delay and the standby could start too early.
 */
namespace standbylogic {

inline bool elapsed(uint32_t now, uint32_t since, uint32_t delayMs) {
  return now - since >= delayMs;
}

// Motor off: go to standby after delaySeconds without a lever press.
inline bool shouldEnterStandby(uint32_t now, uint32_t lastAction, int delaySeconds) {
  return elapsed(now, lastAction, static_cast<uint32_t>(delaySeconds) * 1000);
}

// In standby: SOS every intervalSeconds, starting startMinutes after the last lever press.
inline bool shouldBlinkSos(uint32_t now, uint32_t lastAction, uint32_t lastBlink, int startMinutes,
                           int intervalSeconds) {
  return elapsed(now, lastAction, static_cast<uint32_t>(startMinutes) * 60 * 1000) &&
         elapsed(now, lastBlink, static_cast<uint32_t>(intervalSeconds) * 1000);
}

}  // namespace standbylogic

#endif
