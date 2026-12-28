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

static const size_t kHostBufSize = 1024;
static const size_t kVescBufSize = 1024;
static const int kSerialRxBufferSize = 2048;
static const uint32_t kPeerCheckIntervalMs = 100;
static const uint32_t kBaudRate = 115200;

// Allocated only in bridge mode, so the normal firmware does not pay for them.
static WiFiServer* s_server = nullptr;
static WiFiClient* s_client = nullptr;
static uint8_t* s_hostBuf = nullptr;  // TCP/USB -> VESC
static uint8_t* s_vescBuf = nullptr;  // VESC -> TCP/USB, sent in parts
static size_t s_vescLen = 0;
static size_t s_vescPos = 0;
static vescbridge::Source s_vescBufOwner = vescbridge::kNone;
static vescbridge::SourceArbiter s_arbiter;
static bool s_linked = false;  // TCP client connected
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

static void dropClient() {
  if (!s_linked) {
    return;
  }
  s_client->stop();
  s_linked = false;
  s_arbiter.release(vescbridge::kTcp);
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
  dropClient();
  *s_client = incoming;
  s_client->setNoDelay(true);
  tuneSocket(s_client->fd());
  s_linked = true;
  s_lastPeerCheck = millis();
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

// Forwards host bytes to the VESC if the source owns it, otherwise drops them.
static bool forwardToVesc(vescbridge::Source from, size_t len) {
  if (!s_arbiter.accept(from, millis())) {
    return false;
  }
  Serial1.write(s_hostBuf, len);
  return true;
}

static bool pumpTcpToVesc() {
  if (!s_linked) {
    return false;
  }
  int avail = s_client->available();
  if (avail <= 0) {
    if (millis() - s_lastPeerCheck >= kPeerCheckIntervalMs) {
      s_lastPeerCheck = millis();
      if (s_client->fd() < 0 || peerClosed()) {
        dropClient();
      }
    }
    return false;
  }
  // Take only what the UART accepts now; the rest stays in the TCP window.
  int room = Serial1.availableForWrite();
  if (room <= 0) {
    return false;
  }
  size_t n = min(static_cast<size_t>(avail), min(static_cast<size_t>(room), kHostBufSize));
  int got = s_client->read(s_hostBuf, n);
  if (got <= 0) {
    return false;
  }
  return forwardToVesc(vescbridge::kTcp, got);
}

static bool pumpUsbToVesc() {
  int avail = Serial.available();
  if (avail <= 0) {
    return false;
  }
  int room = Serial1.availableForWrite();
  if (room <= 0) {
    return false;
  }
  size_t n = min(static_cast<size_t>(avail), min(static_cast<size_t>(room), kHostBufSize));
  size_t got = Serial.read(s_hostBuf, n);
  if (got == 0) {
    return false;
  }
  return forwardToVesc(vescbridge::kUsb, got);
}

// Sends the pending VESC bytes to `to`; returns the number of bytes taken, -1 on a TCP error.
static int sendToHost(vescbridge::Source to, const uint8_t* data, size_t len) {
  if (to == vescbridge::kTcp) {
    int sent = send(s_client->fd(), data, len, MSG_DONTWAIT);
    if (sent < 0) {
      bool retry = errno == EAGAIN || errno == EWOULDBLOCK || errno == ENOMEM || errno == EINTR;
      return retry ? 0 : -1;
    }
    return sent;
  }
  // USB: write only what fits into the TX FIFO, so the loop never blocks
  size_t room = Serial.availableForWrite();
  return static_cast<int>(Serial.write(data, min(len, room)));
}

static bool pumpVescToHost() {
  vescbridge::Source owner = s_arbiter.owner(millis());
  if (owner == vescbridge::kTcp && !s_linked) {
    owner = vescbridge::kNone;
  }
  if (owner != s_vescBufOwner) {
    s_vescLen = s_vescPos = 0;  // Never hand a partial reply to another host
    s_vescBufOwner = owner;
  }
  if (owner == vescbridge::kNone) {
    // Nobody listens: drop the bytes so the next host does not get stale replies.
    size_t n;
    while ((n = Serial1.available()) > 0) {
      Serial1.read(s_vescBuf, min(n, kVescBufSize));
    }
    return false;
  }
  if (s_vescPos >= s_vescLen) {
    size_t n = Serial1.available();
    if (n == 0) {
      return false;
    }
    s_vescLen = Serial1.read(s_vescBuf, min(n, kVescBufSize));
    s_vescPos = 0;
    if (s_vescLen == 0) {
      return false;
    }
  }
  int sent = sendToHost(owner, s_vescBuf + s_vescPos, s_vescLen - s_vescPos);
  if (sent < 0) {
    dropClient();
    return false;
  }
  s_vescPos += sent;
  return sent > 0;
}

static void updateLedBar() {
  bool connected = s_linked || s_arbiter.owner(millis()) == vescbridge::kUsb;
  int on = vescbridge::ledOn(connected, millis()) ? 1 : 0;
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
  log("VESC bridge: TCP port " + String(vescbridge::kTcpPort) + ", USB serial " +
      String(kBaudRate) + " baud. Log output ends here.");
  digitalWrite(PIN_LAMP, LOW);

  ledBarSetup();
  setBar(2, 0, 0x000000, 0, 0x000000, 0);  // No battery data: the VESC is not polled
  updateLedBar();
  beep("121");

  Serial1.setRxBufferSize(kSerialRxBufferSize);  // Must be set before begin()
  Serial1.begin(kBaudRate, SERIAL_8N1, VESCRX, VESCTX);

  // From here on Serial (USB) carries the VESC protocol
  Serial.flush();
  muteLogOutput();
  Serial.end();
  Serial.setRxBufferSize(kSerialRxBufferSize);
  Serial.begin(kBaudRate);

  s_hostBuf = new uint8_t[kHostBufSize];
  s_vescBuf = new uint8_t[kVescBufSize];
  s_client = new WiFiClient();
  s_server = new WiFiServer(vescbridge::kTcpPort);

  initWiFi();
  WiFi.setSleep(false);  // Modem sleep adds 100+ ms latency to every packet
  s_server->begin();
  s_server->setNoDelay(true);
}

void vescBridgeLoop() {
  acceptClient();
  bool busy = pumpTcpToVesc();
  busy |= pumpUsbToVesc();
  busy |= pumpVescToHost();

  updateLedBar();
  ledBarLoop();
  beepLoop();

  if (!busy) {
    delay(1);
  }
}
