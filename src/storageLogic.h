#ifndef storageLogic_h
#define storageLogic_h

#include <stddef.h>
#include <string.h>

/**
 * Hardware independent parts of the LittleFS housekeeping.
 * Header only so the native unit tests can use it without Arduino or LittleFS.
 *
 * The datalogger stops writing when the file system is full. To keep logging, the oldest session
 * files are deleted while less than kReserveBytes are free. The current session is never deleted.
 */
namespace storage {

const size_t kReserveBytes = 64 * 1024;  // 16 LittleFS blocks
const int kMaxDeletesPerCheck = 8;       // Bounds the time spent deleting in one call

// Bytes that have to be freed to get back to the reserve (0 if enough is free).
inline size_t bytesToFree(size_t totalBytes, size_t usedBytes, size_t reserveBytes) {
  size_t freeBytes = totalBytes > usedBytes ? totalBytes - usedBytes : 0;
  return freeBytes >= reserveBytes ? 0 : reserveBytes - freeBytes;
}

// "session_0001.bin" or "session_0001-02.bin", with or without directory.
inline bool isSessionFile(const char* name) {
  if (name == nullptr)
    return false;
  const char* slash = strrchr(name, '/');
  const char* base = slash ? slash + 1 : name;
  size_t len = strlen(base);
  return strncmp(base, "session_", 8) == 0 && len > 12 && strcmp(base + len - 4, ".bin") == 0;
}

inline const char* baseName(const char* name) {
  const char* slash = strrchr(name, '/');
  return slash ? slash + 1 : name;
}

/**
 * Chronological order key of a session file: number * 100 + split part.
 * "session_0003.bin" -> 300, "session_0003-02.bin" -> 302 (written after part 0).
 */
inline long sessionOrderKey(const char* name) {
  const char* p = baseName(name) + 8;  // Skip "session_"
  long number = 0;
  while (*p >= '0' && *p <= '9') {
    number = number * 10 + (*p - '0');
    p++;
  }
  long split = 0;
  if (*p == '-') {
    p++;
    while (*p >= '0' && *p <= '9') {
      split = split * 10 + (*p - '0');
      p++;
    }
  }
  return number * 100 + split;
}

/**
 * Index of the oldest session file in names[] that is not the current session, -1 if none.
 */
inline int oldestDeletableSession(const char* const names[], int count, const char* current) {
  const char* currentBase = current ? baseName(current) : "";
  int oldest = -1;
  for (int i = 0; i < count; i++) {
    if (!isSessionFile(names[i]))
      continue;
    if (strcmp(baseName(names[i]), currentBase) == 0)
      continue;
    if (oldest < 0 || sessionOrderKey(names[i]) < sessionOrderKey(names[oldest]))
      oldest = i;
  }
  return oldest;
}

/**
 * Index of the newest session file in names[], -1 if none.
 */
inline int newestSession(const char* const names[], int count) {
  int newest = -1;
  for (int i = 0; i < count; i++) {
    if (!isSessionFile(names[i]))
      continue;
    if (newest < 0 || sessionOrderKey(names[i]) > sessionOrderKey(names[newest]))
      newest = i;
  }
  return newest;
}

const unsigned long kMaxPlausibleUptimeS = 315360000UL;  // 10 years

/**
 * Total uptime to continue from after a boot. runtime.txt is only saved every minute (and not
 * during motor ramps), so after a power-off the last logged session row can be newer.
 */
inline unsigned long recoveredUptime(unsigned long savedUptimeS, unsigned long lastLoggedUptimeS) {
  if (lastLoggedUptimeS > kMaxPlausibleUptimeS)
    return savedUptimeS;  // Corrupted row
  return lastLoggedUptimeS > savedUptimeS ? lastLoggedUptimeS : savedUptimeS;
}

}  // namespace storage

#endif
