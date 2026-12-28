#ifndef reverseLogic_h
#define reverseLogic_h

/**
 * Direction handling in reverse mode, header only for the native unit tests.
 *
 * In reverse mode the left lever drives backward and the right lever forward, both at the lowest
 * speed step. The direction of the motor is never flipped while it is turning: a change is first
 * ramped down to standstill and applied there.
 */
namespace reverselogic {

// Direction the levers ask for: true = backward. Keeps the last direction if no single lever is held.
inline bool requestedReverse(bool current, bool leftHeld, bool rightHeld) {
  if (leftHeld && !rightHeld)
    return true;
  if (rightHeld && !leftHeld)
    return false;
  return current;
}

// Direction that is actually applied to the motor.
inline bool appliedReverse(bool applied, bool wanted, double currentSpeed) {
  return (applied != wanted && currentSpeed <= 0.0) ? wanted : applied;
}

// True while the motor has to stop first before the direction can change.
inline bool mustStopFirst(bool applied, bool wanted, double currentSpeed) {
  return applied != wanted && currentSpeed > 0.0;
}

}  // namespace reverselogic

#endif
