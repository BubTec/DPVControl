#ifndef storage_h
#define storage_h

#include <Arduino.h>

// Deletes LittleFS copies of web files that are embedded in the firmware (left over from older
// versions). Call once at startup after LittleFS is mounted.
void storageRemoveLegacyWebFiles();

// Deletes data files of older firmware versions (trip_log.bin, recent_light.bin).
void storageRemoveLegacyDataFiles();

// Deletes the oldest session files (never currentSession) until storage::kReserveBytes are free.
// Returns true if there is room for at least minBytes afterwards.
bool storageEnsureFree(const String& currentSession, size_t minBytes);

// Base name of the newest session file in /datalog ("" if none), no limit on the file count.
String storageNewestSession();

size_t storageTotalBytes();
size_t storageUsedBytes();

// Writes path + ".tmp", verifies it and renames it to path: a power loss leaves either the old
// or the new content, never a half written file.
bool storageWriteAtomic(const char* path, const String& content);

// Reads path, or the verified temp copy if a write was interrupted after removing path.
// False if neither exists.
bool storageReadRecovered(const char* path, String& content);

#endif
