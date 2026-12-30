#ifndef recentRow_h
#define recentRow_h

#include <stdint.h>

/**
 * Compact copy of a LogdataRow for the live buffer in RAM: 52 instead of 80 bytes, without loss.
 * The on/off fields only hold 0 or 1 and take one bit each. Files keep the LogdataRow format.
 */
struct RecentRow {
  int32_t timestamp;
  uint32_t totalUptime;
  float tempMotor;
  float tempMosfet;
  float batteryVoltage;
  float current;
  float avgMotorCurrent;
  float erpm;
  float dutyCycle;
  float temperature;
  float humidity;
  int16_t batteryLevel;
  int16_t vescFault;
  uint8_t ledBrightness;  // 0-100 %
  uint8_t leakSensorFront : 1;
  uint8_t leakSensorBack : 1;
  uint8_t leakAlarmPersistent : 1;
  uint8_t leftButton : 1;
  uint8_t rightButton : 1;
  uint8_t beeperEnabled : 1;
  uint8_t beeperActive : 1;
};
static_assert(sizeof(RecentRow) == 52, "The live buffer keeps MAX_RECENT_POINTS of these in RAM");

// Copies the fields that have the same meaning in both directions
template <class To, class From>
void copyRowFields(To& to, const From& from) {
  to.timestamp = from.timestamp;
  to.totalUptime = from.totalUptime;
  to.tempMotor = from.tempMotor;
  to.tempMosfet = from.tempMosfet;
  to.batteryVoltage = from.batteryVoltage;
  to.current = from.current;
  to.avgMotorCurrent = from.avgMotorCurrent;
  to.erpm = from.erpm;
  to.dutyCycle = from.dutyCycle;
  to.temperature = from.temperature;
  to.humidity = from.humidity;
  to.batteryLevel = from.batteryLevel;
  to.vescFault = from.vescFault;
  to.ledBrightness = from.ledBrightness;
}

template <class Row>
RecentRow packRow(const Row& row) {
  RecentRow r;
  copyRowFields(r, row);
  r.leakSensorFront = row.leakSensorFront != 0;
  r.leakSensorBack = row.leakSensorBack != 0;
  r.leakAlarmPersistent = row.leakAlarmPersistent != 0;
  r.leftButton = row.leftButton != 0;
  r.rightButton = row.rightButton != 0;
  r.beeperEnabled = row.beeperEnabled != 0;
  r.beeperActive = row.beeperActive != 0;
  return r;
}

template <class Row>
Row unpackRow(const RecentRow& r) {
  Row row;
  copyRowFields(row, r);
  row.leakSensorFront = r.leakSensorFront;
  row.leakSensorBack = r.leakSensorBack;
  row.leakAlarmPersistent = r.leakAlarmPersistent;
  row.leftButton = r.leftButton;
  row.rightButton = r.rightButton;
  row.beeperEnabled = r.beeperEnabled;
  row.beeperActive = r.beeperActive;
  return row;
}

#endif
