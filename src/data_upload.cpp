#include "data_upload.h"
#include "log.h"
#include <LittleFS.h>

// Mount the file system
bool initializeFileSystem() {
  // Initialize LittleFS
  if (!LittleFS.begin(true)) {
    log("An error occurred while mounting LittleFS");
    return false;
  }

  log("LittleFS mounted successfully");

  // Check available space
  size_t totalBytes = LittleFS.totalBytes();
  size_t usedBytes = LittleFS.usedBytes();
  String totalMsg = "LittleFS Total: " + String(totalBytes);
  log(totalMsg.c_str());
  String usedMsg = "LittleFS Used: " + String(usedBytes);
  log(usedMsg.c_str());

  // Longer delay for hardware operations
  delay(200);

  // The web UI is embedded in the firmware: LittleFS copies would only fill the data partition
  log("Web UI embedded, no LittleFS copies needed");
  return true;
}
