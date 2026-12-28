#ifndef vescCommand_h
#define vescCommand_h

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

}  // namespace vesccmd

#endif
