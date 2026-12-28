// Copyright 2025 BubTec
#pragma once

// Device-side firmware auto-update.
//
// The web UI asks the device to download a firmware `.bin` over HTTPS and flash it.
// Downloading on the device (instead of in the browser) avoids GitHub's missing CORS
// header on release assets, and also works when the browser is connected to the DPV
// access point without internet access of its own.
//
// The pure helpers (URL validation, request parsing) live here so they can be unit-tested
// natively. The HTTPS download itself is implemented in auto_update.cpp (firmware only).

#include <Arduino.h>
#include <ArduinoJson.h>
#include <string>

namespace autoupdate {

// Returns true if `url` is an https:// URL that ends in ".bin".
inline bool firmwareUrlIsValid(const String& url) {
  const std::string s(url.c_str());
  if (s.size() < 12 || s.size() > 512) {
    return false;
  }
  if (s.compare(0, 8, "https://") != 0) {
    return false;
  }
  // No embedded scheme in the middle of the URL.
  if (s.find("://", 8) != std::string::npos) {
    return false;
  }
  if (s.size() < 4) {
    return false;
  }
  const char* suffix = s.c_str() + (s.size() - 4);
  return (suffix[0] == '.' && (suffix[1] == 'b' || suffix[1] == 'B') &&
          (suffix[2] == 'i' || suffix[2] == 'I') && (suffix[3] == 'n' || suffix[3] == 'N'));
}

// Parses a JSON request body {"url":"..."}. On success returns true and fills `outUrl`;
// on failure returns false and sets a short, log-safe `error`.
inline bool parseFirmwareUpdateRequest(const String& json, String& outUrl, String& error) {
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, json);
  if (err) {
    error = "Invalid JSON: " + String(err.c_str());
    return false;
  }
  if (!doc["url"].is<const char*>()) {
    error = "Missing or invalid 'url'";
    return false;
  }
  outUrl = doc["url"].as<const char*>();
  if (!firmwareUrlIsValid(outUrl)) {
    error = "Invalid firmware URL";
    return false;
  }
  return true;
}

}  // namespace autoupdate

#ifndef UNITTEST

#include "ota_update.h"

namespace autoupdate {

// Downloads `url` over HTTPS and streams it into `writer`. Returns true on success; on
// failure returns false and sets a short, log-safe `error` message.
bool downloadFirmwareToUpdate(const String& url, ota::IUpdateWriter& writer, String& error);

}  // namespace autoupdate

#endif  // UNITTEST
