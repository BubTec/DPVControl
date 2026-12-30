#include "wifi_manager.h"

#include "log.h"
#include "settings.h"
#include "vescBridgeLogic.h"

#include <WiFi.h>
#include <esp_wifi.h>

static volatile bool g_staConnected = false;
static volatile bool g_requestDisableAp = false;
static volatile bool g_requestWifiOff = false;
static volatile bool g_wifiStarted = false;  // WiFi is started late, from the webserver task
static uint32_t g_bridgeStaStartedMs = 0;
static bool g_bridgeStaWaiting = false;

static unsigned long g_lastStaConnectedMs = 0;
static unsigned long g_lastStaDisconnectedMs = 0;

static void onWifiEvent(WiFiEvent_t event) {
  switch (event) {
    case ARDUINO_EVENT_WIFI_STA_GOT_IP:
#ifdef DPV_SIM_QEMU
      log("STA got IP");
#endif
      g_staConnected = true;
      g_lastStaConnectedMs = millis();
      g_lastStaDisconnectedMs = 0;
      if (!getApManualOverride()) {
        g_requestDisableAp = true;
      }
      break;
    case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
      g_staConnected = false;
      g_lastStaDisconnectedMs = millis();
      break;
    default:
      break;
  }
}

static bool startAccessPoint() {
  IPAddress ap(4, 3, 2, 1);
  if (!WiFi.softAPConfig(ap, ap, IPAddress(255, 255, 255, 0)) ||
      !WiFi.softAP(getWifiSSID(), getWifiPassword())) {
    WiFi.enableAP(false);
    return false;
  }
  log(("AP started: " + WiFi.softAPIP().toString()).c_str());
  return true;
}

static bool bridgeApConfigured() {
  return *getWifiSSID() &&
         vescbridge::privateApPassword(getWifiPassword(), getDefaultWifiPassword());
}

static bool bridgeStaConfigured() {
  return *getStaSSID() && strlen(getStaPassword()) >= 8;
}

bool bridgeWifiConfigured() {
  return bridgeApConfigured() || bridgeStaConfigured();
}

void updateBridgeWifi(IPAddress& address, IPAddress& mask, IPAddress clientAddress) {
  address = IPAddress();
  mask = IPAddress();
  // Do not tear down an AP session if the router comes back during a VESC operation.
  bool apInUse = static_cast<uint32_t>(clientAddress) != 0 && (WiFi.getMode() & WIFI_AP) &&
                 clientAddress == WiFi.softAPIP();
  wifi_ap_record_t sta = {};
  if (!apInUse && bridgeStaConfigured() && WiFi.status() == WL_CONNECTED &&
      esp_wifi_sta_get_ap_info(&sta) == ESP_OK && sta.authmode >= WIFI_AUTH_WPA2_PSK) {
    g_bridgeStaWaiting = false;
    if (WiFi.getMode() & WIFI_AP)
      WiFi.enableAP(false);
    address = WiFi.localIP();
    mask = WiFi.subnetMask();
    return;
  }
  if (!bridgeApConfigured())
    return;
  if (g_bridgeStaWaiting && millis() - g_bridgeStaStartedMs < 8000)
    return;
  g_bridgeStaWaiting = false;
  wifi_config_t ap = {};
  if (!(WiFi.getMode() & WIFI_AP) || esp_wifi_get_config(WIFI_IF_AP, &ap) != ESP_OK ||
      ap.ap.authmode != WIFI_AUTH_WPA2_PSK) {
    if (!startAccessPoint())
      return;
  }
  address = WiFi.softAPIP();
  mask = WiFi.softAPSubnetMask();
}

void initWiFi(bool maintenance) {
  log("initWiFi() called");
  g_wifiStarted = true;

  WiFi.onEvent(onWifiEvent);

  const char* staSsid = getStaSSID();
  if (maintenance) {
    if (bridgeStaConfigured()) {
      WiFi.mode(WIFI_STA);
      WiFi.setMinSecurity(WIFI_AUTH_WPA2_PSK);
      WiFi.begin(staSsid, getStaPassword());
      WiFi.setSleep(false);
      g_bridgeStaStartedMs = millis();
      g_bridgeStaWaiting = true;
    }
    return;  // updateBridgeWifi() starts the fallback AP if needed
  }
  if (staSsid && strlen(staSsid) > 0) {
#ifdef DPV_SIM_QEMU
    // The emulated radio of the QEMU simulation only supports station mode.
    WiFi.mode(WIFI_STA);
    log(("STA connect: " + String(staSsid)).c_str());
    WiFi.begin(staSsid, getStaPassword());
    return;
#endif
    WiFi.mode(WIFI_AP_STA);
    startAccessPoint();
    log(("STA connect: " + String(staSsid)).c_str());
#if defined(DPV_SIMULATION) && !defined(DPV_SIM_QEMU)
    // Wokwi-GUEST is on channel 6; a fixed channel skips the scan (about 4 s faster).
    WiFi.begin(staSsid, getStaPassword(), 6);
#else
    WiFi.begin(staSsid, getStaPassword());
#endif
  } else {
    WiFi.mode(WIFI_AP);
    startAccessPoint();
  }
}

static void disableAccessPointIfRequested() {
  if (!g_requestDisableAp) {
    return;
  }

  if (getApManualOverride()) {
    g_requestDisableAp = false;
    return;
  }

  // Only disable AP if STA is connected.
  if (!g_staConnected) {
    return;
  }

  log("Disabling AP because STA is connected");
  WiFi.softAPdisconnect(true);
  g_requestDisableAp = false;
}

static void disableWifiIfRequested() {
  if (!g_requestWifiOff) {
    return;
  }

  log("Disabling WiFi (WIFI_OFF)");
  WiFi.mode(WIFI_OFF);
  g_requestWifiOff = false;
}

void handleWifiLifetime() {
  if (!g_wifiStarted) {
    return;
  }
  disableAccessPointIfRequested();
  disableWifiIfRequested();

  const uint16_t minutes = getApAutoOffMinutes();
  if (minutes == 0) {
    return;
  }

  const char* staSsid = getStaSSID();
  if (!staSsid || strlen(staSsid) == 0) {
    // No STA configured => keep AP as usual.
    return;
  }

  if (g_staConnected) {
    return;
  }

  if (g_lastStaDisconnectedMs == 0) {
    // If we never saw a disconnect event, use boot time as reference.
    g_lastStaDisconnectedMs = millis();
  }

  unsigned long elapsedMs = millis() - g_lastStaDisconnectedMs;
  unsigned long timeoutMs = (unsigned long)minutes * 60UL * 1000UL;
  if (elapsedMs >= timeoutMs) {
    g_requestWifiOff = true;
  }
}

String getWifiModeString() {
  wifi_mode_t mode = WiFi.getMode();
  switch (mode) {
    case WIFI_OFF:
      return "off";
    case WIFI_STA:
      return "sta";
    case WIFI_AP:
      return "ap";
    case WIFI_AP_STA:
      return "ap+sta";
    default:
      return "unknown";
  }
}

String getStaStatusString() {
  const char* staSsid = getStaSSID();
  if (!staSsid || strlen(staSsid) == 0) {
    return "disabled";
  }
  if (WiFi.status() == WL_CONNECTED) {
    return "connected";
  }
  return "disconnected";
}

String getApStatusString() {
  if (WiFi.getMode() == WIFI_OFF) {
    return "off";
  }
  if (WiFi.getMode() == WIFI_STA) {
    return "disabled";
  }

  // softAPIP is 0.0.0.0 when AP is not running.
  IPAddress ip = WiFi.softAPIP();
  if (ip[0] == 0 && ip[1] == 0 && ip[2] == 0 && ip[3] == 0) {
    return "disabled";
  }
  return "active";
}

String getStaIpString() {
  if (WiFi.status() != WL_CONNECTED) {
    return "";
  }
  return WiFi.localIP().toString();
}

String getApIpString() {
  IPAddress ip = WiFi.softAPIP();
  if (ip[0] == 0 && ip[1] == 0 && ip[2] == 0 && ip[3] == 0) {
    return "";
  }
  return ip.toString();
}
