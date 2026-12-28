#ifndef envLogic_h
#define envLogic_h

#include <math.h>

/**
 * Validity of the DHT22 readings (ambient temperature and humidity in the tail).
 * Header only so the native unit tests can use it.
 */
namespace env {

// Firmware up to 2.0.27 stored 0.0 / 0.0 for a failed reading. A real reading of exactly 0 %RH
// at 0 degC does not happen inside the hull, so that pair is treated as "no reading" as well.
inline bool isValidReading(float temperature, float humidity) {
  if (isnan(temperature) || isnan(humidity))
    return false;
  if (temperature == 0.0f && humidity == 0.0f)
    return false;
  return humidity >= 0.0f && humidity <= 100.0f && temperature > -40.0f && temperature < 80.0f;
}

// True if a logged value changed by more than threshold, counting valid <-> invalid as a change.
inline bool changed(float newValue, float oldValue, float threshold) {
  bool newValid = !isnan(newValue);
  bool oldValid = !isnan(oldValue);
  if (newValid != oldValid)
    return true;
  if (!newValid)
    return false;
  return fabsf(newValue - oldValue) > threshold;
}

}  // namespace env

#endif
