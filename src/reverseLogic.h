#ifndef reverseLogic_h
#define reverseLogic_h

/**
 * Direction handling in reverse mode, header only for the native unit tests.
 *
 * In reverse mode the left lever drives backward and the right lever forward, both at the lowest
 * speed step. The direction of the motor is never flipped while it is turning: a change is first
 * ramped down to standstill and applied only when the measured rpm is close to zero as well.
 * Reversing a still spinning propeller would look like a jam to the jam detection.
 */
namespace reverselogic {

// Measured rpm (fraction of max rpm) below which the motor counts as stopped.
const double STANDSTILL_RPM_FRACTION = 0.05;

// Direction the levers ask for: true = backward. Keeps the last direction if no single lever is held.
inline bool requestedReverse(bool current, bool leftHeld, bool rightHeld) {
  if (leftHeld && !rightHeld)
    return true;
  if (rightHeld && !leftHeld)
    return false;
  return current;
}

inline bool atStandstill(double currentSpeed, double rpmFraction) {
  return currentSpeed <= 0.0 && rpmFraction <= STANDSTILL_RPM_FRACTION;
}

// Direction that is actually applied to the motor.
inline bool appliedReverse(bool applied, bool wanted, double currentSpeed, double rpmFraction) {
  return (applied != wanted && atStandstill(currentSpeed, rpmFraction)) ? wanted : applied;
}

// True while the motor has to stop first before the direction can change.
inline bool mustStopFirst(bool applied, bool wanted, double currentSpeed, double rpmFraction) {
  return applied != wanted && !atStandstill(currentSpeed, rpmFraction);
}

}  // namespace reverselogic

#endif
