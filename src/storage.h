#ifndef storage_h
#define storage_h

#include <Arduino.h>

// Deletes LittleFS copies of web files that are embedded in the firmware (left over from older
// versions). Call once at startup after LittleFS is mounted.
void storageRemoveLegacyWebFiles();

// Deletes the oldest session files (never currentSession) until storage::kReserveBytes are free.
// Returns true if there is room for at least minBytes afterwards.
bool storageEnsureFree(const String& currentSession, size_t minBytes);

// Base name of the newest session file in /datalog ("" if none), no limit on the file count.
String storageNewestSession();

size_t storageTotalBytes();
size_t storageUsedBytes();

#endif
