#ifndef turboLogic_h
#define turboLogic_h

/**
 * Overload protection in turbo mode, header only for the native unit tests.
 *
 * Turbo runs at 100 % regardless of the selected speed step. When the battery current stays above
 * the limit for maxTimeOverloadedMs, the turbo is limited to the speed of one step lower, then one
 * more after each further timeout. The limit stays until the turbo is left; the selected normal
 * step is not changed.
 */
namespace turbolimit {

// Speed step the turbo is limited to (speedSteps = no limit, never below step 1).
inline int limitStep(int reduction, int speedSteps) {
  int step = speedSteps - reduction;
  return step < 1 ? 1 : step;
}

// Reduction after one more overload timeout.
inline int reduce(int reduction, int speedSteps) {
  return limitStep(reduction + 1, speedSteps) == limitStep(reduction, speedSteps) ? reduction
                                                                                  : reduction + 1;
}

// Target speed (0.0-1.0) in turbo mode. Uses the same step formula as the normal speed steps.
inline double targetSpeed(int reduction, int speedSteps, double minSpeedPercent) {
  if (reduction <= 0 || speedSteps <= 1)
    return 1.0;
  int step = limitStep(reduction, speedSteps);
  return minSpeedPercent +
         (static_cast<double>(step) - 1) / (speedSteps - 1) * (1 - minSpeedPercent);
}

}  // namespace turbolimit

#endif
