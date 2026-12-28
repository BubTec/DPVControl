#include "vesc_bridge.h"

#include <Arduino.h>
#include <WiFi.h>
#include <errno.h>
#include <esp_attr.h>
#include <esp_system.h>
#include <lwip/sockets.h>

#include "beep.h"
#include "constants.h"
#include "ledBar.h"
#include "log.h"
#include "settings.h"
#include "vescBridgeLogic.h"
#include "wifi_manager.h"

// Survives a software restart, lost on power-off.
static RTC_NOINIT_ATTR uint32_t s_bootFlag;

static const size_t kNetBufSize = 1024;
static const size_t kUartBufSize = 1024;
static const int kUartRxBufferSize = 2048;
static const uint32_t kPeerCheckIntervalMs = 100;

// Allocated only in bridge mode, so the normal firmware does not pay for them.
static WiFiServer* s_server = nullptr;
static WiFiClient* s_client = nullptr;
static uint8_t* s_netBuf = nullptr;
static uint8_t* s_uartBuf = nullptr;
static size_t s_uartLen = 0;
static size_t s_uartPos = 0;
static bool s_linked = false;
static uint32_t s_lastPeerCheck = 0;
static int s_lastLedState = -1;

void vescBridgeRequestStart() {
  s_bootFlag = vescbridge::kBootMagic;
}

bool vescBridgeRequested() {
  bool requested = vescbridge::shouldEnter(s_bootFlag, esp_reset_reason() == ESP_RST_SW);
  s_bootFlag = 0;  // A second restart always returns to the normal firmware
  return requested;
}

static void dropClient(const char* why) {
  if (!s_linked) {
    return;
  }
  log(String("VESC bridge: client gone (") + why + ")");
  s_client->stop();
  s_linked = false;
  s_uartLen = s_uartPos = 0;
}

static void tuneSocket(int fd) {
  if (fd < 0) {
    return;
  }
  // Detect a client that went away (sleeping phone, closed laptop) within about 10 s
  int on = 1;
  setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &on, sizeof(on));
  int idle = 5, interval = 2, count = 3;
  setsockopt(fd, IPPROTO_TCP, TCP_KEEPIDLE, &idle, sizeof(idle));
  setsockopt(fd, IPPROTO_TCP, TCP_KEEPINTVL, &interval, sizeof(interval));
  setsockopt(fd, IPPROTO_TCP, TCP_KEEPCNT, &count, sizeof(count));
}

static void acceptClient() {
  if (!s_server->hasClient()) {
    return;
  }
  WiFiClient incoming = s_server->available();
  if (!incoming) {
    return;
  }
  // The VESC Tool opens a new socket on every reconnect: the newest connection wins.
  dropClient("replaced");
  *s_client = incoming;
  s_client->setNoDelay(true);
  tuneSocket(s_client->fd());
  s_linked = true;
  s_lastPeerCheck = millis();
  s_uartLen = s_uartPos = 0;
  log("VESC bridge: client " + s_client->remoteIP().toString());
}

// WiFiClient::connected() does not notice an orderly close, so peek at the socket.
static bool peerClosed() {
  uint8_t b;
  int r = recv(s_client->fd(), &b, 1, MSG_PEEK | MSG_DONTWAIT);
  if (r == 0) {
    return true;
  }
  return r < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR;
}

static bool pumpNetToUart() {
  if (!s_linked) {
    return false;
  }
  int avail = s_client->available();
  if (avail <= 0) {
    if (millis() - s_lastPeerCheck >= kPeerCheckIntervalMs) {
      s_lastPeerCheck = millis();
      if (s_client->fd() < 0 || peerClosed()) {
        dropClient("closed");
      }
    }
    return false;
  }
  // Take only what the UART accepts now; the rest stays in the TCP window.
  int room = Serial1.availableForWrite();
  if (room <= 0) {
    return false;
  }
  size_t n = min(static_cast<size_t>(avail), min(static_cast<size_t>(room), kNetBufSize));
  int got = s_client->read(s_netBuf, n);
  if (got <= 0) {
    return false;
  }
  Serial1.write(s_netBuf, got);
  return true;
}

static bool pumpUartToNet() {
  if (!s_linked) {
    // Nobody listens: drop the bytes so the next client does not get stale replies.
    size_t n;
    while ((n = Serial1.available()) > 0) {
      Serial1.read(s_uartBuf, min(n, kUartBufSize));
    }
    return false;
  }
  if (s_uartPos >= s_uartLen) {
    size_t n = Serial1.available();
    if (n == 0) {
      return false;
    }
    s_uartLen = Serial1.read(s_uartBuf, min(n, kUartBufSize));
    s_uartPos = 0;
    if (s_uartLen == 0) {
      return false;
    }
  }
  // Non-blocking: if the socket buffer is full, retry next loop (the UART driver buffers).
  int sent = send(s_client->fd(), s_uartBuf + s_uartPos, s_uartLen - s_uartPos, MSG_DONTWAIT);
  if (sent > 0) {
    s_uartPos += sent;
    return true;
  }
  if (sent < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != ENOMEM && errno != EINTR) {
    dropClient("send error");
  }
  return false;
}

static void updateLedBar() {
  int on = vescbridge::ledOn(s_linked, millis()) ? 1 : 0;
  if (on == s_lastLedState) {
    return;
  }
  s_lastLedState = on;
  int brightness = getLedBarBrightness();
  if (brightness == 0) {
    brightness = 15;
  }
  // numLEDsOn is clamped to the strip length
  setBar(1, on ? 100 : 0, vescbridge::kColor, brightness, 0x000000, 0);
}

void vescBridgeSetup() {
  log("VESC bridge mode (power off to return to normal mode)");
  digitalWrite(PIN_LAMP, LOW);

  ledBarSetup();
  setBar(2, 0, 0x000000, 0, 0x000000, 0);  // No battery data: the VESC is not polled
  updateLedBar();
  beep("121");

  Serial1.setRxBufferSize(kUartRxBufferSize);  // Must be set before begin()
  Serial1.begin(115200, SERIAL_8N1, VESCRX, VESCTX);

  s_netBuf = new uint8_t[kNetBufSize];
  s_uartBuf = new uint8_t[kUartBufSize];
  s_client = new WiFiClient();
  s_server = new WiFiServer(vescbridge::kTcpPort);

  initWiFi();
  WiFi.setSleep(false);  // Modem sleep adds 100+ ms latency to every packet
  s_server->begin();
  s_server->setNoDelay(true);
  log("VESC bridge: TCP port " + String(vescbridge::kTcpPort));
}

void vescBridgeLoop() {
  acceptClient();
  bool busy = pumpNetToUart();
  busy |= pumpUartToNet();

  updateLedBar();
  ledBarLoop();
  beepLoop();

  if (!busy) {
    delay(1);
  }
}
