#include "flash_guard.h"

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

// Recursive, so nested writers in the same task cannot deadlock.
static SemaphoreHandle_t flashGuardMutex = nullptr;

void flashGuardInit() {
  if (flashGuardMutex == nullptr) {
    flashGuardMutex = xSemaphoreCreateRecursiveMutex();
  }
}

bool flashGuardTryTake() {
  if (flashGuardMutex == nullptr)
    return true;
  return xSemaphoreTakeRecursive(flashGuardMutex, 0) == pdTRUE;
}

bool flashGuardTake(uint32_t timeoutMs) {
  if (flashGuardMutex == nullptr)
    return false;
  return xSemaphoreTakeRecursive(flashGuardMutex, pdMS_TO_TICKS(timeoutMs)) == pdTRUE;
}

void flashGuardGive() {
  if (flashGuardMutex != nullptr) {
    xSemaphoreGiveRecursive(flashGuardMutex);
  }
}
