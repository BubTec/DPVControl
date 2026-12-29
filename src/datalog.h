#ifndef datalog_h
#define datalog_h

#include <FS.h>
#include <atomic>
#include <memory>
// Note: Using LittleFS instead of SPIFFS
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "motor.h"
#include "main.h"

// Session management
extern String currentSessionFile;
extern int currentSessionSplit;
void createNewSession(bool forceNewSession = true);
String generateSessionFilename(int splitPart = 0);
String getCurrentSessionFile();
String* listSessionFiles(int* count);

// Task handle for the datalogger
extern TaskHandle_t dataloggerTaskHandle;

struct LogdataRow {
  long timestamp;
  float tempMotor;
  float tempMosfet;
  float batteryVoltage;
  float current;
  float avgMotorCurrent;
  float erpm;
  float dutyCycle;
  float temperature;
  float humidity;
  // Both share the 32 bits of the former int batteryLevel, so the row size stays the same and
  // older session files remain readable (their upper half is 0 = no fault).
  int16_t batteryLevel;
  int16_t vescFault;        // Latest VESC fault code since the previous row (0=none)
  int leakSensorFront;      // Front leak sensor state (0=OK, 1=LEAK)
  int leakSensorBack;       // Back leak sensor state (0=OK, 1=LEAK)
  int leakAlarmPersistent;  // Persistent leak alarm flag (survives reboots)
  int ledBrightness;        // LED brightness as percentage (0-100%)
  int leftButton;           // Left button state (0=released, 1=pressed)
  int rightButton;          // Right button state (0=released, 1=pressed)
  int beeperEnabled;        // Beeper status (0=disabled, 1=enabled)
  int beeperActive;         // Beeper currently beeping (0=silent, 1=active)
  unsigned long totalUptime;
};
static_assert(sizeof(LogdataRow) == 80, "Session files are stored with this row size");
static_assert(offsetof(LogdataRow, vescFault) == 42, "Fault code takes the old battery upper half");

// Latest DHT22 reading. Only the datalogger task reads the sensor (every 30 s), everybody else
// uses this copy so two tasks never talk to the DHT22 at the same time.
struct EnvSample {
  float temperature;
  float humidity;
  bool valid;
  uint32_t sequence;  // Incremented with every reading attempt
};
EnvSample getLatestEnvSample();

// Delta compression thresholds for simplified system
#define TEMP_THRESHOLD 0.5f      // Temperature change threshold in °C
#define VOLTAGE_THRESHOLD 0.1f   // Voltage change threshold in V
#define CURRENT_THRESHOLD 0.2f   // Current change threshold in A
#define RPM_THRESHOLD 50.0f      // eRPM change threshold
#define DUTY_THRESHOLD 1.0f      // Duty cycle threshold in %
#define HUMIDITY_THRESHOLD 1.0f  // Humidity threshold in %

// Optimized logging system with longer sessions
#define MAX_RECENT_POINTS 200  // RAM buffer for live display
// All data is immediately written to LittleFS for persistence

extern LogdataRow recentData[MAX_RECENT_POINTS];  // RAM buffer for live display

extern int recentIndex;
extern int totalRecentPoints;

// Persistence tracking
extern unsigned long lastHourlySave;
extern unsigned long lastHistoricalSave;

// Simple runtime tracking (like HeatControl)
extern unsigned long bootTimeSeconds;
extern bool isDataloggerRunning;
extern std::atomic<bool> sessionLogWriteOk;  // false while session data cannot be written

// Funktionsdeklarationen
void datalogSetup();
void datalogLoop();
void dataloggerTask(void* pvParameters);
void listLogFiles();
String getNewestLogFile();
String getLogFileContent(String filename);

// Multi-level data access functions
std::unique_ptr<LogdataRow[]> getLatestDataPoints(int& count);
int getTotalDataPoints(String timeRange = "recent");

// Delta compression functions (simplified)
bool shouldSaveDatapoint(const LogdataRow& newData, const LogdataRow& lastData);
LogdataRow* interpolateData(const LogdataRow* rawData, int rawCount, int targetCount);
void appendToTripLogCompressed(const LogdataRow& datapoint);

// Optimized logging functions with multi-interval support
LogdataRow createOptimizedDatapoint(unsigned long currentTime);
void addToRecentData(const LogdataRow& datapoint);
bool appendToTripLog(const LogdataRow& datapoint);
void logStorageStats();

// Legacy functions
void deleteOldestLogFile();
int countLogFiles();
void saveTotalUptime();
void loadTotalUptime();
unsigned long lastLoggedTotalUptime();
unsigned long getTotalUptime();

#endif
