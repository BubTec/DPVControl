#ifndef webApiLogic_h
#define webApiLogic_h

#include <stdio.h>
#include <string.h>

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

}  // namespace webapi

#endif
