#include "vesc_task.h"
#include <atomic>
#include <esp_task_wdt.h>
#include "constants.h"
#include "log.h"
#include "battery.h"  // For updateBatteryLevel
#include "settings.h"
#include "vescCommand.h"

// Global VESC instance (only accessed by this task).
// getVescValues() busy-waits for the reply (~80 bytes, < 15 ms at 115200 baud). The library
// default of 100 ms would stop the speed commands that long whenever the VESC does not answer.
static const uint32_t VESC_REPLY_TIMEOUT_MS = 30;
VescUart UART(VESC_REPLY_TIMEOUT_MS);

// Above the webserver and datalogger (1) so web traffic cannot delay the speed commands.
// The WiFi/lwIP tasks on core 0 still run above it.
static const UBaseType_t VESC_TASK_PRIORITY = 3;

// Thread-safe data storage
SemaphoreHandle_t vescDataMutex = NULL;
VescData protectedVescData;
static portMUX_TYPE targetMux = portMUX_INITIALIZER_UNLOCKED;
static vesccmd::TargetWatchdog target;
static vesclink::Monitor linkMonitor;
static std::atomic<int> linkStatus(vesclink::kUnknown);
static std::atomic<uint32_t> maxCommandGapMs(0);

// Task handle
TaskHandle_t vescTaskHandle = NULL;

// Helper to copy data from VescUart::dataPackage to VescData
void updateProtectedData() {
  if (xSemaphoreTake(vescDataMutex, 10 / portTICK_PERIOD_MS) == pdTRUE) {
    protectedVescData.avgMotorCurrent = UART.data.avgMotorCurrent;
    protectedVescData.avgInputCurrent = UART.data.avgInputCurrent;
    protectedVescData.dutyCycleNow = UART.data.dutyCycleNow;
    protectedVescData.rpm = UART.data.rpm;
    protectedVescData.inpVoltage = UART.data.inpVoltage;
    protectedVescData.ampHours = UART.data.ampHours;
    protectedVescData.ampHoursCharged = UART.data.ampHoursCharged;
    protectedVescData.wattHours = UART.data.wattHours;
    protectedVescData.wattHoursCharged = UART.data.wattHoursCharged;
    protectedVescData.tachometer = UART.data.tachometer;
    protectedVescData.tachometerAbs = UART.data.tachometerAbs;
    protectedVescData.tempMosfet = UART.data.tempMosfet;
    protectedVescData.tempMotor = UART.data.tempMotor;
    protectedVescData.pidPos = UART.data.pidPos;
    protectedVescData.id = UART.data.id;
    protectedVescData.error = UART.data.error;
    xSemaphoreGive(vescDataMutex);
  }
}

// Link lost: speed and currents are no longer known. Stale values would feed the jam, overload
// and reverse logic, so they are cleared. Voltage and temperatures keep their last value.
static void clearLiveData() {
  if (xSemaphoreTake(vescDataMutex, 10 / portTICK_PERIOD_MS) == pdTRUE) {
    protectedVescData.avgMotorCurrent = 0;
    protectedVescData.avgInputCurrent = 0;
    protectedVescData.dutyCycleNow = 0;
    protectedVescData.rpm = 0;
    xSemaphoreGive(vescDataMutex);
  }
}

// Standstill: current 0 releases the motor and stops the output stage switching (see vescCommand.h)
static void sendControlCommand() {
  portENTER_CRITICAL(&targetMux);
  float rpm = target.read(millis());
  portEXIT_CRITICAL(&targetMux);
  if (vesccmd::forTargetRpm(rpm) == vesccmd::kRpm) {
    UART.setRPM(rpm);
  } else {
    UART.setCurrent(0.0f);
  }
}

static void updateLinkStatus(uint32_t now) {
  vesclink::Status status = linkMonitor.status(now);
  vesclink::Status previous = static_cast<vesclink::Status>(linkStatus.exchange(status));
  if (status != previous && status == vesclink::kLost) {
    clearLiveData();
  }
}

void vescTask(void* pvParameters) {
  log("VESC Task started on Core 0");

  // Initialize Serial1 for VESC
  // Note: We assume Serial1 pins are defined in constants.h as VESCRX and VESCTX
  Serial1.begin(115200, SERIAL_8N1, VESCRX, VESCTX);
  while (!Serial1) {
    vTaskDelay(10 / portTICK_PERIOD_MS);
  }

  UART.setSerialPort(&Serial1);

  // A hanging VESC task means no speed commands: let the task watchdog reset the device
  esp_task_wdt_add(NULL);

  unsigned long lastReadTime = 0;
  const unsigned long READ_INTERVAL = 100;  // Read every 100ms
  const TickType_t CONTROL_PERIOD = pdMS_TO_TICKS(10);
  TickType_t lastWake = xTaskGetTickCount();
  uint32_t lastCommandMs = millis();
  linkMonitor.begin(lastCommandMs);

  while (true) {
    esp_task_wdt_reset();

    // 1. Send Control Command (High Priority)
    // We send this every cycle to keep VESC alive and responsive
    uint32_t commandMs = millis();
    uint32_t gap = commandMs - lastCommandMs;
    if (gap > maxCommandGapMs.load()) {
      maxCommandGapMs = gap;
    }
    lastCommandMs = commandMs;
    sendControlCommand();

    // 2. Read Data (Lower Priority, periodic)
    unsigned long now = millis();
    if (now - lastReadTime >= READ_INTERVAL) {
      bool success = UART.getVescValues();

      if (success) {
        int cells = getCellsInSeries();
        linkMonitor.onReply(millis(), UART.data.inpVoltage, cells);
        // USB power only: ~4 V would show as an empty battery and stay in the level filter
        if (vesclink::batteryPresent(UART.data.inpVoltage, cells)) {
          updateBatteryLevel(UART.data.inpVoltage, UART.data.avgInputCurrent);
        }

        // Update protected data structure
        updateProtectedData();
      } else {
        linkMonitor.onFailure();
      }
      lastReadTime = now;

      // The read blocked while the main loop kept ramping the setpoint: send it right away,
      // otherwise the motor gets one larger speed step every read (felt as a 10 Hz stutter).
      lastCommandMs = millis();
      sendControlCommand();
      lastWake = xTaskGetTickCount();  // Next command 10 ms after this one, no catch-up burst
    }
    updateLinkStatus(millis());

    // 3. Fixed 10 ms cycle (~100 Hz) independent of the time spent above; lets the other
    // tasks on core 0 run (webserver, datalogger)
    vTaskDelayUntil(&lastWake, CONTROL_PERIOD);
  }
}

void startVescTask() {
  // Created before the task so getVescData() never sees a missing mutex
  if (vescDataMutex == NULL) {
    vescDataMutex = xSemaphoreCreateMutex();
  }
  // Create task on Core 0
  xTaskCreatePinnedToCore(vescTask, "VescTask",
                          8192,  // Increased stack size to prevent overflow
                          NULL, VESC_TASK_PRIORITY, &vescTaskHandle,
                          0);  // Core 0
}

VescData getVescData() {
  VescData dataCopy;  // All fields zero if the mutex is not ready

  if (vescDataMutex != NULL) {
    if (xSemaphoreTake(vescDataMutex, 5 / portTICK_PERIOD_MS) == pdTRUE) {
      dataCopy = protectedVescData;
      xSemaphoreGive(vescDataMutex);
    }
  }
  return dataCopy;
}

vesclink::Status getVescLinkStatus() {
  return static_cast<vesclink::Status>(linkStatus.load());
}

uint32_t takeMaxVescCommandGapMs() {
  return maxCommandGapMs.exchange(0);
}

bool setVescTargetRpm(float rpm) {
  portENTER_CRITICAL(&targetMux);
  bool accepted = target.publish(rpm, millis());
  portEXIT_CRITICAL(&targetMux);
  return accepted;
}
