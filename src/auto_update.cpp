// Copyright 2025 BubTec
#include "auto_update.h"
#include "ota_trust_roots.h"

#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <time.h>

namespace autoupdate {
namespace {

bool openReleaseAsset(HTTPClient& http, WiFiClientSecure& client, const String& url,
                      String& error) {
  // The official GitHub download URL responds with one redirect to the release asset CDN.
  if (!http.begin(client, url)) {
    error = "Could not connect to GitHub over verified HTTPS";
    return false;
  }
  const int status = http.GET();
  if (status == 200)
    return true;
  if (status != 302) {
    error = "GitHub release request failed (HTTP " + String(status) + ")";
    return false;
  }
  // HTTPClient reads the complete Location line, even across TLS reads.
  const String location = http.getLocation();
  if (!releaseAssetRedirectIsValid(location.c_str())) {
    error = "Unexpected GitHub release redirect";
    return false;
  }
  http.end();
  if (!http.begin(client, location)) {
    error = "Could not connect to GitHub's release CDN over verified HTTPS";
    return false;
  }
  const int assetStatus = http.GET();
  if (assetStatus != 200) {
    error = "GitHub release CDN request failed (HTTP " + String(assetStatus) + ")";
    return false;
  }
  return true;
}

bool writeImage(HTTPClient& http, ota::IUpdateWriter& writer, String& error) {
  const int size = http.getSize();
  WiFiClient* stream = http.getStreamPtr();
  if (size < static_cast<int>(ota::kMinFirmwareSizeBytes) || !stream) {
    error = "Unexpected firmware response size";
    return false;
  }
  if (!writer.begin(static_cast<size_t>(size))) {
    error = "Cannot start OTA; check partition layout and firmware size";
    return false;
  }
  uint8_t buffer[2048];
  int remaining = size;
  const uint32_t started = millis();
  uint32_t lastRead = started;
  while (remaining > 0 && http.connected() && millis() - started < 180000 &&
         millis() - lastRead < 12000) {
    const int available = stream->available();
    const int count =
        available > 0
            ? stream->read(buffer,
                           std::min({remaining, available, static_cast<int>(sizeof(buffer))}))
            : 0;
    if (count <= 0) {
      delay(1);
      continue;
    }
    lastRead = millis();
    if (writer.write(buffer, count) != static_cast<size_t>(count) || writer.hasError()) {
      error = "Could not write firmware";
      writer.abort();
      return false;
    }
    remaining -= count;
    delay(1);
  }
  if (remaining != 0) {
    error = "Firmware download incomplete";
    writer.abort();
    return false;
  }
  if (!writer.end(false) || writer.hasError()) {
    error = "Firmware could not be activated";
    writer.abort();
    return false;
  }
  return true;
}

}  // namespace

bool downloadFirmwareToUpdate(const String& url, ota::IUpdateWriter& writer, String& error) {
  if (WiFi.status() != WL_CONNECTED) {
    error = "Connect the scooter to Wi-Fi with Internet access";
    return false;
  }
  constexpr time_t kMinTlsTime = 1704067200;  // 2024-01-01 UTC
  if (time(nullptr) < kMinTlsTime) {
    configTime(0, 0, "pool.ntp.org", "time.cloudflare.com");
    const uint32_t started = millis();
    while (time(nullptr) < kMinTlsTime && millis() - started < 12000)
      delay(100);
    if (time(nullptr) < kMinTlsTime) {
      error = "Could not synchronize the clock for HTTPS";
      return false;
    }
  }
  WiFiClientSecure client;
  client.setCACert(kReleaseTrustRoots);
  client.setHandshakeTimeout(12);
  HTTPClient http;
  http.useHTTP10(true);  // Request a fixed-length response for the raw firmware stream.
  http.setConnectTimeout(12000);
  http.setTimeout(12000);
  const bool success =
      openReleaseAsset(http, client, url, error) && writeImage(http, writer, error);
  http.end();
  return success;
}

}  // namespace autoupdate
