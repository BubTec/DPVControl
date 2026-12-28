// Copyright 2025 BubTec
#pragma once

// Device-side firmware auto-update.
//
// The web UI asks the device to download the official firmware over HTTPS and flash it.
//
// The pure helpers (URL validation, request parsing) live here so they can be unit-tested
// natively. The HTTPS download itself is implemented in auto_update.cpp (firmware only).

#include <Arduino.h>
#include <ArduinoJson.h>
#include <string>

namespace autoupdate {

inline bool firmwareUrlIsValid(const String& url) {
  constexpr char prefix[] = "https://github.com/BubTec/DPVControl/releases/download/v";
  const char* version = url.c_str();
  if (strncmp(version, prefix, sizeof(prefix) - 1) != 0)
    return false;
  version += sizeof(prefix) - 1;
  unsigned long parts[3];
  for (int component = 0; component < 3; ++component) {
    size_t digits = strspn(version, "0123456789");
    if (digits == 0 || digits > 5)
      return false;
    parts[component] = strtoul(version, nullptr, 10);
    version += digits;
    if (component < 2 && *version++ != '.')
      return false;
  }
  // Older releases either lack the dual-slot layout or shipped the unverified updater.
  const bool supported = parts[0] > 3 || (parts[0] == 3 && (parts[1] > 0 || parts[2] >= 5));
  return supported && strcmp(version, "/firmware.bin") == 0;
}

inline bool releaseAssetRedirectIsValid(const char* url) {
  constexpr char prefix[] = "https://release-assets.githubusercontent.com/";
  return strncmp(url, prefix, sizeof(prefix) - 1) == 0;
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
