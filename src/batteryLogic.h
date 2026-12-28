#ifndef batteryLogic_h
#define batteryLogic_h

/**
 * Hardware independent parts of the battery handling: voltage averaging and state of charge.
 * Header only so the native unit tests can use it without Arduino or FreeRTOS.
 */
namespace battery {

struct VoltToSoc {
  float volt;
  int soc;
};

// Mapping of the voltage of one battery cell to its approximate state of charge.
const VoltToSoc kVoltToSoc[] = {{4.18, 100}, {4.1, 96},  {3.99, 82}, {3.85, 68},
                                {3.77, 58},  {3.58, 34}, {3.42, 20}, {3.33, 14},
                                {3.21, 8},   {3.00, 2},  {2.87, 0}};
const int kVoltToSocLength = sizeof(kVoltToSoc) / sizeof(kVoltToSoc[0]);

const float kEmptyVoltage = -3.0;  // Marks an unused slot in VoltageHistory

/**
 * State of charge (0-100 %) for a pack voltage, interpolated from kVoltToSoc.
 */
inline int stateOfCharge(float packVoltage, int cellsInSeries) {
  if (cellsInSeries <= 0)
    return 0;
  float voltagePerCell = packVoltage / cellsInSeries;
  // Move along the table until we find the row where we have a lower voltage
  int i = 0;
  while (i < kVoltToSocLength && voltagePerCell < kVoltToSoc[i].volt) {
    i++;
  }
  if (i == 0)
    return 100;  // Above the maximum
  if (i == kVoltToSocLength)
    return 0;  // Below the minimum

  VoltToSoc higher = kVoltToSoc[i - 1];
  VoltToSoc lower = kVoltToSoc[i];
  float interpolationFactor = (voltagePerCell - lower.volt) / (higher.volt - lower.volt);
  return lower.soc + interpolationFactor * (higher.soc - lower.soc);
}

/**
 * Ring buffer of the last N voltage measurements. Empty slots are ignored by average().
 */
template <int N>
class VoltageHistory {
public:
  VoltageHistory() { clear(); }

  void clear() {
    for (int i = 0; i < N; i++)
      values_[i] = kEmptyVoltage;
    index_ = 0;
  }

  void record(float voltage) {
    values_[index_] = voltage;
    index_ = (index_ + 1) % N;
  }

  // Average of all valid (positive) values, 0.0 if there are none.
  float average() const {
    float sum = 0.0;
    int count = 0;
    for (int i = 0; i < N; i++) {
      if (values_[i] > 0.0) {
        sum += values_[i];
        count++;
      }
    }
    return count == 0 ? 0.0 : sum / count;
  }

  int index() const { return index_; }

private:
  float values_[N];
  int index_;
};

}  // namespace battery

#endif
