#ifndef sessionDataLogic_h
#define sessionDataLogic_h

#include <ArduinoJson.h>
#include "envLogic.h"

/**
 * JSON of GET /api/sessions/{file}/data, hardware independent so the native unit tests can use it.
 *
 * The reply is written point by point instead of being built in RAM first: a large
 * JsonDocument plus its serialized String took about 100 KB of heap, and building them without
 * a pause kept the webserver task busy long enough for the task watchdog to reset the device
 * (found in the QEMU stress ride).
 */
namespace sessiondata {

const int kMaxChartPoints = 500;  // Keeps the reply small for long sessions
const int kYieldEveryRows = 10;   // Rows read between two pauses of the webserver task

struct ChartPlan {
  int targetPoints;
  int skipInterval;
};

// One chart point per 3 seconds of session, at least 10 and at most kMaxChartPoints
inline ChartPlan chartPlan(long durationSeconds, int totalRows) {
  int target = kMaxChartPoints;
  if (durationSeconds > 0) {
    target = durationSeconds / 3 < kMaxChartPoints ? static_cast<int>(durationSeconds / 3)
                                                   : kMaxChartPoints;
    if (target < 10)
      target = 10;
  }
  return {target, totalRows > target ? 1 + (totalRows - 1) / target : 1};
}

// Rows with an implausible voltage or non-boolean flags are corrupted and not shown
template <class Row>
bool rowValid(const Row& row) {
  return row.batteryVoltage > 20.0 && row.batteryVoltage < 100.0 &&
         (row.leftButton == 0 || row.leftButton == 1) &&
         (row.rightButton == 0 || row.rightButton == 1) &&
         (row.beeperEnabled == 0 || row.beeperEnabled == 1) &&
         (row.beeperActive == 0 || row.beeperActive == 1);
}

template <class Row>
void fillPoint(JsonObject point, const Row& row) {
  point["timestamp"] = row.timestamp;
  point["tempMotor"] = row.tempMotor;
  point["tempMosfet"] = row.tempMosfet;
  point["batteryVoltage"] = row.batteryVoltage;
  point["current"] = row.current;
  point["avgMotorCurrent"] = row.avgMotorCurrent;
  point["erpm"] = row.erpm;
  point["dutyCycle"] = row.dutyCycle;
  if (env::isValidReading(row.temperature, row.humidity)) {
    point["temperature"] = row.temperature;
    point["humidity"] = row.humidity;
  } else {
    point["temperature"] = nullptr;
    point["humidity"] = nullptr;
  }
  point["batteryLevel"] = row.batteryLevel;
  point["leakSensorFront"] = row.leakSensorFront;
  point["leakSensorBack"] = row.leakSensorBack;
  point["leakAlarmPersistent"] = row.leakAlarmPersistent;
  point["ledBrightness"] = row.ledBrightness;
  point["leftButton"] = row.leftButton;
  point["rightButton"] = row.rightButton;
  point["beeperEnabled"] = row.beeperEnabled;
  point["beeperActive"] = row.beeperActive;
  point["totalUptime"] = row.totalUptime;
  point["vescFault"] = row.vescFault;
}

/**
 * Writes {"meta":{...},"data":[...]} for a session file with totalRows rows.
 * readRow(index, row) reads one row and returns false on a read error, write(text, length)
 * sends a piece of the reply, pause() lets other tasks run. Returns the number of points.
 */
template <class Row, class ReadRow, class Write, class Pause>
int writeSessionData(int totalRows, ReadRow readRow, Write write, Pause pause) {
  Row first{};
  Row last{};
  long startMs = 0;
  long endMs = 0;
  long durationSeconds = 0;
  if (totalRows > 0 && readRow(0, first) && readRow(totalRows - 1, last)) {
    startMs = first.timestamp;
    endMs = last.timestamp;
    durationSeconds = (endMs - startMs) / 1000;
  }
  ChartPlan plan = chartPlan(durationSeconds, totalRows);

  char buf[1024];  // One point is about 450 characters
  {
    JsonDocument meta;
    meta["realStartTimestamp"] = startMs;
    meta["realEndTimestamp"] = endMs;
    meta["realDurationSeconds"] = durationSeconds;
    meta["totalDatapoints"] = totalRows;
    meta["chartDatapoints"] = plan.targetPoints;
    meta["skipInterval"] = plan.skipInterval;
    write("{\"meta\":", 8);
    size_t n = serializeJson(meta, buf, sizeof(buf));
    write(buf, n);
    write(",\"data\":[", 9);
  }

  int points = 0;
  for (int i = 0; i < totalRows;) {
    const int remaining = totalRows - i;
    const bool lastGroup = remaining <= plan.skipInterval;
    const int end = lastGroup ? totalRows : i + plan.skipInterval;
    Row sample{};
    bool hasSample = false;
    int16_t latestFault = 0;
    // Cover the whole session, retaining the last valid row at the end and
    // the most recent nonzero VESC fault from each group.
    while (i < end) {
      Row row;
      if (readRow(i, row) && rowValid(row)) {
        if (!hasSample || lastGroup)
          sample = row;
        hasSample = true;
        if (row.vescFault != 0)
          latestFault = row.vescFault;
      }
      if (++i % kYieldEveryRows == 0)
        pause();
    }
    if (hasSample) {
      sample.vescFault = latestFault;
      JsonDocument point;
      fillPoint(point.to<JsonObject>(), sample);
      if (points > 0)
        write(",", 1);
      size_t n = serializeJson(point, buf, sizeof(buf));
      write(buf, n);
      points++;
    }
  }
  write("]}", 2);
  return points;
}

}  // namespace sessiondata

#endif
