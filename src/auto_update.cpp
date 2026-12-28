// Copyright 2025 BubTec
#include "auto_update.h"
#include "log.h"
#include "ota_update.h"

#include <HTTPClient.h>
#include <WiFiClientSecure.h>

#ifndef UNITTEST

namespace autoupdate {

bool downloadFirmwareToUpdate(const String& url, ota::IUpdateWriter& writer, String& error) {
  WiFiClientSecure client;
  // The firmware is public and the existing OTA path performs no signature verification,
  // so we skip TLS chain validation here. This keeps the flash footprint small and avoids
  // breaking the update when GitHub rotates its certificates. The connection is still
  // encrypted.
  client.setInsecure();
  client.setTimeout(15000);

  HTTPClient http;
  http.setConnectTimeout(8000);
  http.setTimeout(15000);
  if (!http.begin(client, url)) {
    error = "HTTP begin failed";
    return false;
  }
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);

  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    error = "Download failed (HTTP " + String(code) + ")";
    http.end();
    return false;
  }

  int total = http.getSize();
  if (total <= 0 || total < static_cast<int>(ota::kMinFirmwareSizeBytes)) {
    error = "Invalid firmware size (" + String(total) + ")";
    http.end();
    return false;
  }

  if (!writer.begin(static_cast<size_t>(total))) {
    error = "Update.begin failed";
    http.end();
    return false;
  }

  WiFiClient* stream = http.getStreamPtr();
  if (stream == nullptr) {
    writer.abort();
    error = "No download stream";
    http.end();
    return false;
  }

  const size_t kBufSize = 4096;
  uint8_t buffer[kBufSize];
  size_t written = 0;
  bool ok = true;

  while (http.connected() && written < static_cast<size_t>(total)) {
    int avail = stream->available();
    if (avail <= 0) {
      delay(1);
      continue;
    }
    size_t toRead = static_cast<size_t>(avail);
    if (toRead > kBufSize) {
      toRead = kBufSize;
    }
    int got = stream->read(buffer, toRead);
    if (got <= 0) {
      delay(1);
      continue;
    }
    size_t w = writer.write(buffer, static_cast<size_t>(got));
    written += w;
    if (w != static_cast<size_t>(got) || writer.hasError()) {
      writer.abort();
      error = "Update.write failed";
      ok = false;
      break;
    }
    yield();
  }

  http.end();

  if (!ok) {
    return false;
  }
  if (written != static_cast<size_t>(total)) {
    writer.abort();
    error = "Incomplete download (" + String(written) + "/" + String(total) + ")";
    return false;
  }
  if (!writer.end(true) || writer.hasError()) {
    writer.abort();
    error = "Update.end failed";
    return false;
  }
  return true;
}

}  // namespace autoupdate

#endif  // UNITTEST
