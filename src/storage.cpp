#include "storage.h"

#include <LittleFS.h>
#include <atomic>
#include "datalog.h"
#include "flash_guard.h"
#include "log.h"
#include "storageLogic.h"
#include "embedded_webserver.h"

static std::atomic<size_t> cachedUsedBytes(0);

size_t storageTotalBytes() {
  return LittleFS.totalBytes();
}

size_t storageUsedBytes() {
  size_t used = LittleFS.usedBytes();  // Traverses the whole file system: slow
  cachedUsedBytes = used;
  return used;
}

size_t storageUsedBytesCached() {
  return cachedUsedBytes.load();
}

// Session index shared by the datalogger (core 0) and the web server (core 1)
static storage::SessionIndex sessionIndex;
static portMUX_TYPE sessionIndexMux = portMUX_INITIALIZER_UNLOCKED;

void sessionIndexBuild() {
  storage::SessionIndex scanned;
  File root = LittleFS.open("/datalog");
  if (root && root.isDirectory()) {
    File file = root.openNextFile();
    while (file) {
      if (!file.isDirectory() && storage::isSessionFile(file.name())) {
        long rows = static_cast<long>(file.size() / sizeof(LogdataRow));
        LogdataRow row;
        long startMs = 0;
        long endMs = 0;
        if (rows > 0 &&
            file.read(reinterpret_cast<uint8_t*>(&row), sizeof(LogdataRow)) == sizeof(LogdataRow)) {
          startMs = row.timestamp;
          endMs = row.timestamp;
          if (rows > 1 && file.seek((rows - 1) * sizeof(LogdataRow)) &&
              file.read(reinterpret_cast<uint8_t*>(&row), sizeof(LogdataRow)) ==
                  sizeof(LogdataRow)) {
            endMs = row.timestamp;
          }
        }
        scanned.set(file.name(), startMs, endMs, rows);
      }
      file.close();
      file = root.openNextFile();
    }
    root.close();
  }
  portENTER_CRITICAL(&sessionIndexMux);
  // Entries written meanwhile are newer than the scan (normally none: called before logging)
  for (int i = 0; i < sessionIndex.count(); i++) {
    const storage::SessionSpan& s = sessionIndex.at(i);
    scanned.set(s.name, s.startMs, s.endMs, s.rows);
  }
  sessionIndex = scanned;
  portEXIT_CRITICAL(&sessionIndexMux);
  log(("Session index: " + String(scanned.count()) + " files").c_str());
}

void sessionIndexAppend(const String& path, long timestampMs) {
  portENTER_CRITICAL(&sessionIndexMux);
  sessionIndex.append(path.c_str(), timestampMs);
  portEXIT_CRITICAL(&sessionIndexMux);
}

void sessionIndexRemove(const String& path) {
  portENTER_CRITICAL(&sessionIndexMux);
  sessionIndex.remove(path.c_str());
  portEXIT_CRITICAL(&sessionIndexMux);
}

void sessionIndexClear() {
  portENTER_CRITICAL(&sessionIndexMux);
  sessionIndex.clear();
  portEXIT_CRITICAL(&sessionIndexMux);
}

int sessionIndexCopy(storage::SessionSpan* out, int max) {
  portENTER_CRITICAL(&sessionIndexMux);
  int n = sessionIndex.copyTo(out, max);
  portEXIT_CRITICAL(&sessionIndexMux);
  return n;
}

bool storageWriteAtomic(const char* path, const String& content) {
  FlashWriteGuard guard;
  String tmp = String(path) + ".tmp";

  File file = LittleFS.open(tmp, "w");
  if (!file)
    return false;
  size_t written = file.print(content);
  file.close();

  bool verified = false;
  if (written == content.length()) {
    File check = LittleFS.open(tmp, "r");
    if (check) {
      verified = check.readString() == content;
      check.close();
    }
  }
  if (!verified) {
    LittleFS.remove(tmp);
    return false;
  }

  if (LittleFS.rename(tmp, path))
    return true;
  // Rename did not replace the old file: remove it first. Until the rename the complete .tmp
  // copy is found by storageReadRecovered().
  LittleFS.remove(path);
  return LittleFS.rename(tmp, path);
}

bool storageReadRecovered(const char* path, String& content) {
  if (LittleFS.exists(path)) {
    File file = LittleFS.open(path, "r");
    if (file) {
      content = file.readString();
      file.close();
      return true;
    }
  }
  String tmp = String(path) + ".tmp";
  if (LittleFS.exists(tmp)) {
    File file = LittleFS.open(tmp, "r");
    if (file) {
      content = file.readString();
      file.close();
      logError(("Recovered " + String(path) + " from interrupted write").c_str());
      return true;
    }
  }
  return false;
}

// Removes files in dir whose name is also embedded in the firmware. Returns the number removed.
static int removeEmbeddedCopies(const char* dir) {
  String paths[32];
  int count = 0;
  File root = LittleFS.open(dir);
  if (!root || !root.isDirectory())
    return 0;
  File file = root.openNextFile();
  while (file && count < 32) {
    if (!file.isDirectory() && findEmbeddedFile(file.name()) != nullptr) {
      paths[count++] = String(dir) + (String(dir).endsWith("/") ? "" : "/") + file.name();
    }
    file.close();
    file = root.openNextFile();
  }
  root.close();

  int removed = 0;
  for (int i = 0; i < count; i++) {
    if (LittleFS.remove(paths[i])) {
      removed++;
      log(("Removed stale web file copy: " + paths[i]).c_str());
    }
  }
  return removed;
}

void storageRemoveLegacyWebFiles() {
  if (findEmbeddedFile("/index.html") == nullptr)
    return;  // Web UI not embedded: the LittleFS copies are still needed

  FlashWriteGuard guard;
  size_t usedBefore = storageUsedBytes();
  int removed = removeEmbeddedCopies("/") + removeEmbeddedCopies("/backup");
  if (LittleFS.exists("/backup")) {
    LittleFS.rmdir("/backup");  // Only succeeds if the directory is empty
  }
  if (removed > 0) {
    size_t usedAfter = storageUsedBytes();
    size_t freed = usedBefore > usedAfter ? usedBefore - usedAfter : 0;
    log(("Removed " + String(removed) + " stale web files, freed " + String(freed / 1024) + " KB")
            .c_str());
  }
}

void storageRemoveLegacyDataFiles() {
  // Written by old firmware versions only, never read for the session log
  static const char* const kLegacyFiles[] = {"/trip_log.bin", "/trip_log_temp.bin",
                                             "/recent_light.bin"};
  FlashWriteGuard guard;
  for (const char* path : kLegacyFiles) {
    if (LittleFS.exists(path) && LittleFS.remove(path)) {
      log(("Removed legacy data file: " + String(path)).c_str());
    }
  }
}

static storage::SessionScan scanSessions(const char* currentSession) {
  storage::SessionScan scan(currentSession);
  File root = LittleFS.open("/datalog");
  if (!root || !root.isDirectory())
    return scan;
  File file = root.openNextFile();
  while (file) {
    if (!file.isDirectory())
      scan.add(file.name());
    file.close();
    file = root.openNextFile();
  }
  root.close();
  return scan;
}

String storageNewestSession() {
  return String(scanSessions(nullptr).newest());
}

bool storageEnsureFree(const String& currentSession, size_t minBytes) {
  size_t totalBytes = storageTotalBytes();
  if (totalBytes == 0)
    return false;  // File system not mounted

  // Fast path: the cached value is at most 30 s old, the margin covers the writes since then
  const size_t kCacheMargin = 16 * 1024;
  size_t cached = cachedUsedBytes.load();
  if (cached > 0 && cached < totalBytes &&
      totalBytes - cached >= storage::kReserveBytes + kCacheMargin + minBytes)
    return true;

  for (int deletes = 0; deletes < storage::kMaxDeletesPerCheck; deletes++) {
    if (storage::bytesToFree(totalBytes, storageUsedBytes(), storage::kReserveBytes) == 0)
      return true;

    storage::SessionScan scan = scanSessions(currentSession.c_str());
    if (scan.oldestDeletable()[0] == '\0')
      break;  // Only the current session is left

    String path = "/datalog/" + String(scan.oldestDeletable());
    if (!LittleFS.remove(path)) {
      log(("Failed to delete old session: " + path).c_str());
      break;
    }
    sessionIndexRemove(path);
    log(("Storage low, deleted oldest session: " + path).c_str());
  }

  size_t usedBytes = storageUsedBytes();
  return totalBytes > usedBytes && totalBytes - usedBytes >= minBytes;
}
