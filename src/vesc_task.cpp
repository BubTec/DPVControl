#include "vesc_task.h"
#include <atomic>
#include <esp_task_wdt.h>
#include "constants.h"
#include "log.h"
#include "battery.h"  // For updateBatteryLevel
#include "settings.h"
#include "vescCommand.h"
#include "vescFault.h"
#include "vescProtocol.h"

// Above the webserver and datalogger (1) so web traffic cannot delay the speed commands.
// The WiFi/lwIP tasks on core 0 still run above it.
static const UBaseType_t VESC_TASK_PRIORITY = 3;

// Thread-safe data storage
SemaphoreHandle_t vescDataMutex = NULL;
VescData protectedVescData;
static uint32_t publishedSampleId = 0;  // Protected by vescDataMutex
static portMUX_TYPE targetMux = portMUX_INITIALIZER_UNLOCKED;
static vesccmd::TargetWatchdog target;
static vesclink::Monitor linkMonitor;
static std::atomic<int> linkStatus(vesclink::kUnknown);
static std::atomic<uint32_t> maxCommandGapMs(0);
static std::atomic<uint8_t> currentFault(vescfault::kNone);
static std::atomic<uint8_t> lastFault(vescfault::kNone);
// Kept until the next log row: a fault can be much shorter than the logging interval
static std::atomic<uint8_t> unloggedFault(vescfault::kNone);

// Task handle
TaskHandle_t vescTaskHandle = NULL;

static void publishData(const VescData& data) {
  if (xSemaphoreTake(vescDataMutex, 10 / portTICK_PERIOD_MS) == pdTRUE) {
    static uint32_t nextSampleId = 0;
    if (++nextSampleId == 0)
      ++nextSampleId;
    protectedVescData = data;
    publishedSampleId = nextSampleId;
    xSemaphoreGive(vescDataMutex);
  }
}

static void sendFrame(const vescproto::CommandFrame& frame) {
  Serial1.write(frame.bytes, frame.length);
}

// Link lost: speed and currents are no longer known. Stale values would feed the jam, overload
// and reverse logic, so they are cleared. Voltage and temperatures keep their last value.
static void clearLiveData() {
  if (xSemaphoreTake(vescDataMutex, 10 / portTICK_PERIOD_MS) == pdTRUE) {
    protectedVescData.avgMotorCurrent = 0;
    protectedVescData.avgInputCurrent = 0;
    protectedVescData.dutyCycleNow = 0;
    protectedVescData.rpm = 0;
    publishedSampleId = 0;
    xSemaphoreGive(vescDataMutex);
  }
}

// Standstill: current 0 releases the motor and stops the output stage switching (see vescCommand.h)
static void sendControlCommand() {
  portENTER_CRITICAL(&targetMux);
  float rpm = target.read(millis());
  portEXIT_CRITICAL(&targetMux);
  if (vesccmd::forTargetRpm(rpm) == vesccmd::kRpm) {
    sendFrame(vescproto::setRpmFrame(rpm));
  } else {
    sendFrame(vescproto::setCurrentFrame(0.0f));
  }
}

static void updateLinkStatus(uint32_t now) {
  vesclink::Status status = linkMonitor.status(now);
  vesclink::Status previous = static_cast<vesclink::Status>(linkStatus.exchange(status));
  if (status != previous && status == vesclink::kLost) {
    clearLiveData();
  }
}

static void onTelemetry(const VescData& data) {
  int cells = getCellsInSeries();
  linkMonitor.onReply(millis(), data.inpVoltage, cells);
  // USB power only: ~4 V would show as an empty battery and stay in the level filter
  if (vesclink::batteryPresent(data.inpVoltage, cells)) {
    updateBatteryLevel(data.inpVoltage, data.avgInputCurrent);
  }
  publishData(data);
  if (data.fault != vescfault::kNone) {
    lastFault = data.fault;
    unloggedFault = data.fault;
  }
  currentFault = data.fault;
}

// Never waits for the VESC: takes the bytes received since the last cycle and sends the next
// request when it is due.
static void pollTelemetry() {
  static vescproto::ValuesPoller poller;
  static VescData data;

  const uint32_t now = millis();
  if (poller.timedOut(now)) {
    linkMonitor.onFailure();
  }

  // Process only the bytes already queued, so continuous input cannot delay motor commands.
  uint8_t buffer[64];
  int available = Serial1.available();
  while (available > 0) {
    size_t wanted = min(static_cast<size_t>(available), sizeof(buffer));
    size_t received = Serial1.read(buffer, wanted);
    if (received == 0)
      break;
    available -= static_cast<int>(received);
    for (size_t i = 0; i < received; i++) {
      if (poller.onByte(buffer[i], data)) {
        onTelemetry(data);
      }
    }
  }

  if (poller.requestDue(now)) {
    sendFrame(vescproto::getValuesFrame());
    poller.onRequestSent(now);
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

  // A hanging VESC task means no speed commands: let the task watchdog reset the device
  esp_task_wdt_add(NULL);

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

    // 2. Telemetry (every 100 ms). Does not block, so the setpoint keeps its fixed cycle; a gap
    // here is felt as a stutter of the motor.
    pollTelemetry();
    updateLinkStatus(millis());

    // 3. Fixed 10 ms cycle (~100 Hz) independent of the time spent above; lets the other
    // tasks on core 0 run (webserver, datalogger)
    if (xTaskGetTickCount() - lastWake > CONTROL_PERIOD) {
      lastWake = xTaskGetTickCount();  // Task was held up: no burst of catch-up commands
    }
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

VescData getVescData(uint32_t* sampleId) {
  VescData dataCopy;  // All fields zero if the mutex is not ready
  if (sampleId)
    *sampleId = 0;

  if (vescDataMutex != NULL) {
    if (xSemaphoreTake(vescDataMutex, 5 / portTICK_PERIOD_MS) == pdTRUE) {
      dataCopy = protectedVescData;
      if (sampleId)
        *sampleId = publishedSampleId;
      xSemaphoreGive(vescDataMutex);
    }
  }
  return dataCopy;
}

vesclink::Status getVescLinkStatus() {
  return static_cast<vesclink::Status>(linkStatus.load());
}

uint8_t getVescFault() {
  return currentFault.load();
}

uint8_t getVescLastFault() {
  return lastFault.load();
}

uint8_t takeVescFaultForDatalog() {
  return unloggedFault.exchange(vescfault::kNone);
}

void retryVescFaultForDatalog(uint8_t fault) {
  uint8_t empty = vescfault::kNone;
  unloggedFault.compare_exchange_strong(empty, fault);  // Keep any newer fault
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
