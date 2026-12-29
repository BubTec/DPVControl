#ifndef webApiLogic_h
#define webApiLogic_h

#include <stdio.h>
#include <string.h>
#include "storageLogic.h"

/**
 * Hardware independent parts of the REST API routing, unit tested natively.
 */
namespace webapi {

struct Reply {
  int status;
  const char* body;
};

// API clients must get an error for unknown endpoints, not the captive portal redirect.
inline bool isApiPath(const char* path) {
  return path != nullptr && strncmp(path, "/api/", 5) == 0;
}

inline Reply notFoundReply() {
  return {404, "{\"success\":false,\"error\":\"Unknown API endpoint\"}"};
}

// Firmware updates write the flash for seconds: only with the motor off or in standby.
// Checked before the upload starts, not only before the new image is activated.
inline Reply firmwareUpdateMotorReply(bool motorIdle) {
  if (motorIdle)
    return {200, ""};
  return {400, "{\"success\":false,\"error\":\"Stop the motor before updating\"}"};
}

inline const char* firmwareUploadMotorError(bool motorIdle) {
  return motorIdle ? nullptr : "Update failed: Stop the motor before updating\n";
}

/**
 * Comment lines appended to a session CSV export. Empty if every row was exported.
 * Rows are either exported, skipped as corrupted, or not read because the limit was reached.
 */
inline void csvFooter(char* buf, size_t size, int exported, int skipped, int total, int limit) {
  if (size == 0)
    return;
  buf[0] = '\0';
  size_t used = 0;
  if (skipped > 0) {
    int n = snprintf(buf, size, "# Skipped %d invalid rows\r\n", skipped);
    used = n > 0 ? static_cast<size_t>(n) : 0;
  }
  int notRead = total - exported - skipped;
  if (exported >= limit && notRead > 0 && used < size) {
    snprintf(buf + used, size - used, "# Export limited to %d rows, %d rows not exported\r\n",
             limit, notRead);
  }
}

// Seconds between the first and the last row of a session file (0 if empty or inconsistent)
inline long sessionDurationSeconds(long startMs, long endMs) {
  return endMs > startMs ? (endMs - startMs) / 1000 : 0;
}

/**
 * One entry of the /api/sessions list. name is the base file name ("session_0003-02.bin"),
 * startMs/endMs are the timestamps (ms since boot) of its first and last row, 0 if it is empty.
 * Parts of one session share sessionNumber; the web UI shows them as one session.
 * Returns the JSON length, or -1 if buf is too small.
 */
inline int sessionInfoJson(char* buf, size_t size, const char* name, bool isCurrent, long startMs,
                           long endMs, long datapoints) {
  char number[16] = "";
  char split[16] = "";
  char display[64];
  if (storage::isSessionFile(name)) {
    const char* p = storage::baseName(name) + 8;  // Skip "session_"
    size_t n = strcspn(p, "-.");
    snprintf(number, sizeof(number), "%.*s", static_cast<int>(n), p);
    if (p[n] == '-') {
      const char* s = p + n + 1;
      snprintf(split, sizeof(split), "%.*s", static_cast<int>(strcspn(s, ".")), s);
    }
    if (split[0] != '\0') {
      snprintf(display, sizeof(display), "Session %s (Part %s)%s", number, split,
               isCurrent ? " (Current)" : "");
    } else {
      snprintf(display, sizeof(display), "Session %s%s", number, isCurrent ? " (Current)" : "");
    }
  } else {
    snprintf(display, sizeof(display), "%s", name ? name : "");
  }
  if (datapoints <= 0) {
    startMs = 0;
    endMs = 0;
    datapoints = 0;
  }
  int n = snprintf(buf, size,
                   "{\"filename\":\"%s\",\"displayName\":\"%s\",\"sessionNumber\":\"%s\","
                   "\"splitInfo\":\"%s\",\"isCurrent\":%s,\"startMs\":%ld,\"endMs\":%ld,"
                   "\"durationSeconds\":%ld,\"datapoints\":%ld}",
                   name ? name : "", display, number, split, isCurrent ? "true" : "false", startMs,
                   endMs, sessionDurationSeconds(startMs, endMs), datapoints);
  return n >= 0 && static_cast<size_t>(n) < size ? n : -1;
}

}  // namespace webapi

#endif
