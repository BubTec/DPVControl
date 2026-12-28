#ifndef flash_guard_h
#define flash_guard_h

#include <stdint.h>

/**
 * Keeps LittleFS writes and the LED strip output apart.
 *
 * While the SPI flash is written, the cache of both cores is disabled and the RMT interrupt
 * that refills the WS2812 data stream cannot run. A strip.show() at that moment sends
 * garbage bits (wrong LED colors). Flash writers hold the guard, the LED output only sends
 * when it can take the guard without waiting and otherwise retries in the next loop.
 */
void flashGuardInit();                    // Call once in setup() before any task is started
bool flashGuardTryTake();                 // Non-blocking, for the LED output
bool flashGuardTake(uint32_t timeoutMs);  // Blocking with timeout, for flash writers
void flashGuardGive();

// Holds the guard for the lifetime of the object. Writes go ahead even if the guard
// could not be taken in time: logging must never block on the LEDs.
class FlashWriteGuard {
public:
  FlashWriteGuard() : taken_(flashGuardTake(200)) {}
  ~FlashWriteGuard() {
    if (taken_)
      flashGuardGive();
  }
  FlashWriteGuard(const FlashWriteGuard&) = delete;
  FlashWriteGuard& operator=(const FlashWriteGuard&) = delete;

private:
  bool taken_;
};

#endif
