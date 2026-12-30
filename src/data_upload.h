#ifndef DATA_UPLOAD_H
#define DATA_UPLOAD_H

// Note: Using LittleFS instead of SPIFFS

// Mount LittleFS (the web UI is embedded in the firmware, see embed_webfiles.py)
bool initializeFileSystem();

#endif  // DATA_UPLOAD_H
