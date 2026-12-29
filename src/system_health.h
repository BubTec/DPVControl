#ifndef system_health_h
#define system_health_h

#include <stdint.h>

/**
 * Watchdog, reset diagnostics, heap/stack monitoring and confirmation of OTA images.
 */

// Early in setup(): reads the reset reason and updates the stored crash counter
void healthBootInit();

// End of setup(): the task watchdog resets the device if loop() stops running
void healthStartWatchdog();

// Confirms a new OTA image. Called after a stable uptime and before intentional restarts,
// which would otherwise make the bootloader return to the previous image.
void healthConfirmFirmware();

// Datalogger task: stack scans and serial reporting can block the caller.
void healthReportLoop(uint32_t now);

// Main loop: controlled restart on a critical heap, OTA image confirmation
void healthLoop();

const char* healthResetReasonName();    // Reason of the last reset (see healthLogic.h)
uint32_t healthUnexpectedResetCount();  // Crashes, watchdogs and brownouts since first boot
uint32_t healthFreeHeap();
uint32_t healthMinFreeHeap();

#endif
