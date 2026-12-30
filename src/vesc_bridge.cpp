#include "vesc_bridge.h"

#include <Arduino.h>
#include <errno.h>
#include <esp_attr.h>
#include <esp_system.h>
#include <lwip/sockets.h>
#include <atomic>
#include <new>

#include "beep.h"
#include "constants.h"
#include "ledBar.h"
#include "log.h"
#include "settings.h"
#include "vescBridgeLogic.h"
#include "wifi_manager.h"

static RTC_NOINIT_ATTR uint32_t s_bootFlag;
static std::atomic<bool> s_startRequested(false);

void vescBridgeRequestStart() {
  s_startRequested.store(true);
}

void vescBridgeHandleStart(bool motorIdle) {
  if (!s_startRequested.load())
    return;
  s_startRequested.store(false);
  if (motorIdle) {
    s_bootFlag = vescbridge::kBootMagic;
    ESP.restart();
  }
  log("VESC bridge cancelled: motor no longer idle");
}

bool vescBridgeRequested() {
  bool requested = vescbridge::shouldEnter(s_bootFlag, esp_reset_reason() == ESP_RST_SW);
  s_bootFlag = 0;
  return requested;
}

namespace {

constexpr uint32_t kBaudRate = 115200;
constexpr int kSerialRxBufferSize = 2048;
constexpr uint32_t kHttpTimeoutMs = 2000;
constexpr uint32_t kStopReplyGraceMs = 250;
constexpr uint32_t kUartQuietMs = 100;

struct Bridge {
  vescbridge::Session session;
  int tcpListener = -1;
  int httpListener = -1;
  int discovery = -1;
  int tcp = -1;
  int http = -1;
  IPAddress address;
  IPAddress mask;
  uint32_t lastDiscovery = 0;
  uint32_t httpStarted = 0;
  uint32_t headerEnd = 0;
  size_t headerLength = 0;
  char requestLine[80] = {};
  const char* response = nullptr;
  size_t responseRemaining = 0;
  uint32_t stopStarted = 0;
  bool stopRequested = false;
  uint8_t pending[1024];
  size_t pendingLength = 0;
  size_t pendingOffset = 0;
  uint32_t lastUnownedUartData = 0;
  int lastLedState = -1;
};

// No bridge buffers or sockets in the normal firmware.
Bridge* bridge = nullptr;

void closeSocket(int& fd) {
  if (fd >= 0) {
    close(fd);
    fd = -1;
  }
}

sockaddr_in socketAddress(uint32_t address, uint16_t port) {
  sockaddr_in result = {};
  result.sin_family = AF_INET;
  result.sin_port = htons(port);
  result.sin_addr.s_addr = address;
  return result;
}

int listenOn(IPAddress address, uint16_t port) {
  int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (fd < 0)
    return -1;
  int on = 1;
  sockaddr_in local = socketAddress(address, port);
  if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on)) != 0 ||
      bind(fd, reinterpret_cast<sockaddr*>(&local), sizeof(local)) != 0 || listen(fd, 1) != 0 ||
      fcntl(fd, F_SETFL, O_NONBLOCK) != 0) {
    closeSocket(fd);
  }
  return fd;
}

int acceptLocal(int listener) {
  if (listener < 0)
    return -1;
  sockaddr_in peer = {};
  socklen_t length = sizeof(peer);
  int fd = accept(listener, reinterpret_cast<sockaddr*>(&peer), &length);
  if (fd >= 0 && !vescbridge::localPeer(bridge->address, bridge->mask, peer.sin_addr.s_addr))
    closeSocket(fd);
  return fd;
}

bool retrySocket() {
  return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR || errno == ENOMEM ||
         errno == ENOBUFS;
}

void dropTcp(uint32_t now) {
  closeSocket(bridge->tcp);
  bridge->session.disconnectTcp(now);
  bridge->pendingLength = bridge->pendingOffset = 0;
  bridge->lastUnownedUartData = now;
}

void closeNetwork(uint32_t now) {
  if (bridge->tcp >= 0)
    dropTcp(now);
  closeSocket(bridge->tcpListener);
  closeSocket(bridge->http);
  closeSocket(bridge->httpListener);
  closeSocket(bridge->discovery);
}

void announce() {
  if (bridge->discovery < 0) {
    int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0)
      return;
    int on = 1;
    sockaddr_in local = socketAddress(bridge->address, 0);
    if (setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &on, sizeof(on)) != 0 ||
        bind(fd, reinterpret_cast<sockaddr*>(&local), sizeof(local)) != 0) {
      closeSocket(fd);
      return;
    }
    bridge->discovery = fd;
  }

  char message[48];
  int length =
      vescbridge::discoveryMessage(message, sizeof(message), bridge->address.toString().c_str());
  uint32_t broadcast =
      static_cast<uint32_t>(bridge->address) | ~static_cast<uint32_t>(bridge->mask);
  sockaddr_in destination = socketAddress(broadcast, vescbridge::kDiscoveryPort);
  if (length > 0 && static_cast<size_t>(length) < sizeof(message) &&
      sendto(bridge->discovery, message, length, MSG_DONTWAIT,
             reinterpret_cast<sockaddr*>(&destination), sizeof(destination)) < 0 &&
      !retrySocket()) {
    closeSocket(bridge->discovery);  // Recreate on the next announcement
  }
}

void updateNetwork(uint32_t now) {
  if (now - bridge->lastDiscovery < vescbridge::kDiscoveryIntervalMs)
    return;
  bridge->lastDiscovery = now;
  IPAddress address, mask;
  updateBridgeWifi(address, mask, bridge->tcp >= 0 ? bridge->address : IPAddress());
  if (!(address == bridge->address) || !(mask == bridge->mask)) {
    closeNetwork(now);
    bridge->address = address;
    bridge->mask = mask;
  }
  if (static_cast<uint32_t>(address) == 0 || static_cast<uint32_t>(mask) == 0)
    return;
  if (bridge->tcpListener < 0)
    bridge->tcpListener = listenOn(address, vescbridge::kTcpPort);
  if (bridge->httpListener < 0)
    bridge->httpListener = listenOn(address, 80);
  if (bridge->tcpListener >= 0)
    announce();
}

bool uartReadyForHost(uint32_t now) {
  // Drain a disconnected client's remaining UART bytes before granting a new session.
  return Serial1.available() == 0 && now - bridge->lastUnownedUartData >= kUartQuietMs;
}

void acceptTcp(uint32_t now) {
  if (bridge->session.owner() == vescbridge::kNone && !uartReadyForHost(now))
    return;
  int fd = acceptLocal(bridge->tcpListener);
  if (fd < 0)
    return;
  if (bridge->tcp >= 0 || !bridge->session.claim(vescbridge::kTcp)) {
    closeSocket(fd);
    return;
  }
  int on = 1, idle = 5, interval = 2, count = 3;
  setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
  if (setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &on, sizeof(on)) != 0 ||
      setsockopt(fd, IPPROTO_TCP, TCP_KEEPIDLE, &idle, sizeof(idle)) != 0 ||
      setsockopt(fd, IPPROTO_TCP, TCP_KEEPINTVL, &interval, sizeof(interval)) != 0 ||
      setsockopt(fd, IPPROTO_TCP, TCP_KEEPCNT, &count, sizeof(count)) != 0) {
    bridge->session.disconnectTcp(millis());
    closeSocket(fd);
    return;
  }
  bridge->tcp = fd;
}

void pumpToVesc(uint32_t now) {
  uint8_t bytes[128];
  size_t room = min(sizeof(bytes), static_cast<size_t>(Serial1.availableForWrite()));
  if (bridge->tcp >= 0) {
    if (room > 0) {
      int received = recv(bridge->tcp, bytes, room, MSG_DONTWAIT);
      if (received > 0)
        Serial1.write(bytes, received);
      else if (received == 0 || !retrySocket())
        dropTcp(now);
    }
    // Keep competing USB bytes out of this session and the next.
    Serial.read(bytes, min(sizeof(bytes), static_cast<size_t>(Serial.available())));
    return;
  }
  if (room > 0 && Serial.available() > 0 &&
      (bridge->session.owner() == vescbridge::kUsb || uartReadyForHost(now))) {
    size_t received = Serial.read(bytes, min(room, static_cast<size_t>(Serial.available())));
    if (received > 0) {
      bridge->session.claim(vescbridge::kUsb);
      bridge->session.activity(now);
      Serial1.write(bytes, received);
    }
  }
}

void pumpFromVesc(uint32_t now) {
  if (bridge->pendingOffset == bridge->pendingLength) {
    bridge->pendingLength = Serial1.read(
        bridge->pending, min(sizeof(bridge->pending), static_cast<size_t>(Serial1.available())));
    bridge->pendingOffset = 0;
  }
  size_t remaining = bridge->pendingLength - bridge->pendingOffset;
  if (remaining == 0)
    return;
  const uint8_t* data = bridge->pending + bridge->pendingOffset;
  switch (bridge->session.owner()) {
    case vescbridge::kTcp: {
      int sent = send(bridge->tcp, data, remaining, MSG_DONTWAIT);
      if (sent > 0)
        bridge->pendingOffset += sent;
      else if (sent < 0 && !retrySocket())
        dropTcp(now);
      break;
    }
    case vescbridge::kUsb: {
      size_t sent = Serial.write(data, min(remaining, size_t(Serial.availableForWrite())));
      if (sent > 0) {
        bridge->pendingOffset += sent;
        bridge->session.activity(now);
      }
      break;
    }
    case vescbridge::kNone:
      bridge->pendingOffset = bridge->pendingLength;
      bridge->lastUnownedUartData = now;
      break;
  }
}

constexpr char kPage[] =
    "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
    "Connection: close\r\nCache-Control: no-store\r\n\r\n"
    "<!doctype html><meta charset=utf-8>"
    "<meta name=viewport content='width=device-width, initial-scale=1'>"
    "<title>DPVControl VESC Bridge</title><h1>DPVControl VESC Bridge</h1>"
    "<p>Maintenance only / Nur zur Wartung</p>"
    "<p>VESC Tool: TCP 65102 · USB 115200</p>"
    "<p>No VESC firmware updates over Wi-Fi / Keine VESC-Firmwareupdates per WLAN</p>"
    "<button id=stop>End maintenance / Wartung beenden</button><p id=status></p>"
    "<script>document.getElementById('stop').onclick=async function(){"
    "this.disabled=true;const status=document.getElementById('status');"
    "try{const reply=await fetch('/vesc-bridge/session',{method:'DELETE'});"
    "if(!reply.ok)throw Error();status.textContent='Restarting / Neustart';"
    "setTimeout(()=>location.replace('/'),6000);"
    "}catch(e){this.disabled=false;status.textContent='Try again / Erneut versuchen';}};</script>";

void prepareHttpReply(uint32_t now) {
  constexpr char stop[] = "DELETE /vesc-bridge/session HTTP/1.";
  if (strncmp(bridge->requestLine, stop, sizeof(stop) - 1) == 0) {
    bridge->stopRequested = true;
    bridge->stopStarted = now;
    bridge->response = "HTTP/1.1 204 No Content\r\nConnection: close\r\n\r\n";
  } else if (strncmp(bridge->requestLine, "GET / HTTP/1.", 13) == 0 ||
             strncmp(bridge->requestLine, "GET /settings.html HTTP/1.", 26) == 0) {
    bridge->response = kPage;
  } else {
    bridge->response = "HTTP/1.1 404 Not Found\r\nConnection: close\r\nContent-Length: 0\r\n\r\n";
  }
  bridge->responseRemaining = strlen(bridge->response);
}

void pumpHttp(uint32_t now) {
  if (bridge->http < 0) {
    if (bridge->stopRequested)
      return;
    bridge->http = acceptLocal(bridge->httpListener);
    if (bridge->http < 0)
      return;
    bridge->httpStarted = now;
    bridge->headerEnd = 0;
    bridge->headerLength = 0;
    bridge->requestLine[0] = '\0';
    bridge->response = nullptr;
  }
  if (now - bridge->httpStarted >= kHttpTimeoutMs) {
    closeSocket(bridge->http);
    return;
  }
  if (!bridge->response) {
    char bytes[128];
    int received = recv(bridge->http, bytes, sizeof(bytes), MSG_DONTWAIT);
    if (received <= 0) {
      if (received == 0 || !retrySocket())
        closeSocket(bridge->http);
      return;
    }
    for (int i = 0; i < received; ++i) {
      if (bridge->headerLength >= 2048) {
        closeSocket(bridge->http);
        return;
      }
      bridge->headerEnd = (bridge->headerEnd << 8) | uint8_t(bytes[i]);
      if (bridge->headerLength < sizeof(bridge->requestLine) - 1) {
        bridge->requestLine[bridge->headerLength] = bytes[i];
        bridge->requestLine[bridge->headerLength + 1] = '\0';
      }
      ++bridge->headerLength;
      if (bridge->headerEnd == 0x0d0a0d0a) {  // End of HTTP headers
        prepareHttpReply(now);
        break;
      }
    }
  }
  if (bridge->response) {
    int sent = send(bridge->http, bridge->response, bridge->responseRemaining, MSG_DONTWAIT);
    if (sent > 0) {
      bridge->response += sent;
      bridge->responseRemaining -= sent;
    }
    if (bridge->responseRemaining == 0 || (sent < 0 && !retrySocket()))
      closeSocket(bridge->http);
  }
}

void updateLedBar() {
  bool connected = bridge->session.owner() != vescbridge::kNone;
  int on = vescbridge::ledOn(connected, millis()) ? 1 : 0;
  if (on != bridge->lastLedState) {
    bridge->lastLedState = on;
    setBar(1, on ? 100 : 0, vescbridge::kColor, getLedBarBrightness(), 0, 0);
  }
}

}  // namespace

void vescBridgeSetup() {
  log("VESC bridge maintenance mode");
  bridge = new (std::nothrow) Bridge;
  if (!bridge)
    ESP.restart();

  digitalWrite(PIN_LAMP, LOW);
  ledBarSetup();
  setBar(2, 0, 0, 0, 0, 0);
  updateLedBar();
  beep("121");

  Serial1.setRxBufferSize(kSerialRxBufferSize);
  Serial1.begin(kBaudRate, SERIAL_8N1, VESCRX, VESCTX);

  initWiFi(true);
  Serial.flush();
  muteLogOutput();
  Serial.end();
  Serial.setRxBufferSize(kSerialRxBufferSize);
  Serial.begin(kBaudRate);
  bridge->session.begin(millis());
}

void vescBridgeLoop() {
  uint32_t now = millis();
  updateNetwork(now);
  pumpHttp(now);
  bool stopped =
      bridge->stopRequested && bridge->http < 0 && now - bridge->stopStarted >= kStopReplyGraceMs;
  if (bridge->session.expired(now) || stopped) {
    closeNetwork(now);
    ESP.restart();
  }
  if (!bridge->stopRequested) {
    pumpFromVesc(now);
    pumpToVesc(now);
    acceptTcp(now);
  }
  updateLedBar();
  ledBarLoop();
  beepLoop();
  delay(1);
}
