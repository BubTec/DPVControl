#ifndef storageLogic_h
#define storageLogic_h

#include <stddef.h>
#include <stdint.h>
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

// A long session is split into parts of this size. The current part is never deleted, so it has
// to stay well below the data partition (384 KiB): older parts can then be rotated out.
const size_t kMaxSessionPartBytes = 64 * 1024;
const int kMaxSessionSplit = 99;  // Split suffix has two digits (see sessionOrderKey)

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
  if (!isSessionFile(name))
    return 0;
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

// Delta compression skips unchanged rows. A row is still saved at least this often, so the last row
// of a session marks its end (session duration) within this interval.
const uint32_t kHeartbeatMs = 60000;

inline bool heartbeatDue(uint32_t nowMs, uint32_t lastSavedMs) {
  return nowMs - lastSavedMs >= kHeartbeatMs;  // Unsigned arithmetic handles millis() overflow
}

// Session number of "session_0003-02.bin" -> 3, 0 if name is not a session file.
inline int sessionNumber(const char* name) {
  return isSessionFile(name) ? static_cast<int>(sessionOrderKey(name) / 100) : 0;
}

// True if appending a row of rowBytes would grow the current part beyond kMaxSessionPartBytes.
inline bool sessionPartFull(size_t partBytes, size_t rowBytes) {
  return partBytes + rowBytes > kMaxSessionPartBytes;
}

/**
 * Finds the oldest deletable and the newest session while iterating a directory once, so there is
 * no limit on the number of files and no shared list buffer.
 */
class SessionScan {
public:
  explicit SessionScan(const char* current) {
    copy(currentBase_, current ? baseName(current) : "");
  }

  void add(const char* name) {
    if (!isSessionFile(name))
      return;
    const char* base = baseName(name);
    if (strlen(base) >= kNameSize)
      return;
    long key = sessionOrderKey(base);
    if (newest_[0] == '\0' || key > newestKey_) {
      copy(newest_, base);
      newestKey_ = key;
    }
    if (strcmp(base, currentBase_) != 0 && (oldest_[0] == '\0' || key < oldestKey_)) {
      copy(oldest_, base);
      oldestKey_ = key;
    }
  }

  // Base names, "" if none
  const char* oldestDeletable() const { return oldest_; }
  const char* newest() const { return newest_; }

private:
  static const size_t kNameSize = 40;
  static void copy(char* dst, const char* src) {
    strncpy(dst, src, kNameSize - 1);
    dst[kNameSize - 1] = '\0';
  }
  char currentBase_[kNameSize] = {0};
  char oldest_[kNameSize] = {0};
  char newest_[kNameSize] = {0};
  long oldestKey_ = 0;
  long newestKey_ = 0;
};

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
