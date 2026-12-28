// Copyright 2025 BubTec
#include "auto_update.h"

#include <WiFi.h>
#include <esp_http_client.h>
#include <time.h>

// Arduino also ships a header named esp_crt_bundle.h; use the ESP-IDF SDK bundle.
extern "C" esp_err_t esp_crt_bundle_attach(void* config);

namespace autoupdate {
namespace {

esp_err_t captureLocation(esp_http_client_event_t* event) {
  if (event->event_id == HTTP_EVENT_ON_HEADER && strcasecmp(event->header_key, "Location") == 0) {
    *static_cast<String*>(event->user_data) = event->header_value;
  }
  return ESP_OK;
}

bool openReleaseAsset(esp_http_client_handle_t http, String& location) {
  // The official GitHub download URL responds with one redirect to the release asset CDN.
  if (esp_http_client_open(http, 0) != ESP_OK)
    return false;
  esp_http_client_fetch_headers(http);
  const int status = esp_http_client_get_status_code(http);
  if (status == 200)
    return true;
  esp_http_client_close(http);
  if (status != 302 || !releaseAssetRedirectIsValid(location.c_str()))
    return false;
  if (esp_http_client_set_url(http, location.c_str()) != ESP_OK ||
      esp_http_client_open(http, 0) != ESP_OK)
    return false;
  return esp_http_client_fetch_headers(http) >= 0 && esp_http_client_get_status_code(http) == 200;
}

bool writeImage(esp_http_client_handle_t http, ota::IUpdateWriter& writer, String& error) {
  const int size = esp_http_client_get_content_length(http);
  if (size < static_cast<int>(ota::kMinFirmwareSizeBytes) ||
      esp_http_client_is_chunked_response(http)) {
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
  while (remaining > 0 && millis() - started < 180000) {
    const int count = esp_http_client_read(
        http, reinterpret_cast<char*>(buffer), std::min<int>(remaining, sizeof(buffer)));
    if (count <= 0)
      break;
    if (writer.write(buffer, count) != static_cast<size_t>(count) || writer.hasError()) {
      error = "Could not write firmware";
      writer.abort();
      return false;
    }
    remaining -= count;
    delay(1);
  }
  if (remaining != 0 || !esp_http_client_is_complete_data_received(http)) {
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
  String location;
  esp_http_client_config_t config = {};
  config.url = url.c_str();
  config.timeout_ms = 12000;
  config.disable_auto_redirect = true;
  config.crt_bundle_attach = esp_crt_bundle_attach;
  config.event_handler = captureLocation;
  config.user_data = &location;
  esp_http_client_handle_t http = esp_http_client_init(&config);
  if (!http) {
    error = "Could not initialize HTTPS";
    return false;
  }
  bool success = false;
  if (openReleaseAsset(http, location)) {
    success = writeImage(http, writer, error);
  } else {
    error = "Could not download firmware over verified HTTPS";
  }
  esp_http_client_cleanup(http);
  return success;
}

}  // namespace autoupdate
