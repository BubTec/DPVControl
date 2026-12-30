#ifndef vescBridgeLogic_h
#define vescBridgeLogic_h

#include <stdint.h>
#include <stdio.h>
#include <string.h>

/**
 * Pure logic of the VESC bridge mode (see vesc_bridge.h), unit tested natively.
 *
 * POST /api/vesc-bridge stores kBootMagic in RTC memory and restarts. The next boot runs only
 * WiFi and a transparent TCP <-> UART bridge for the VESC Tool. RTC memory is lost on power-off,
 * so switching the device off and on returns to the normal firmware.
 */
namespace vescbridge {

const uint32_t kBootMagic = 0x56455342;  // "VESB"
const uint16_t kTcpPort = 65102;         // VESC Tool default TCP port
const uint16_t kDiscoveryPort = 65109;
const uint32_t kDiscoveryIntervalMs = 1000;
const uint32_t kWaitForHostMs = 5 * 60 * 1000;
const uint32_t kReconnectMs = 20 * 1000;
const uint32_t kColor = 0x00C8C8;  // Cyan, not used by any other LED bar state
const uint32_t kBlinkHalfPeriodMs = 500;

// Only a deliberate software restart may enter the bridge. After a power-on the RTC memory holds
// random data, after a crash or watchdog reset the device must come up normally.
inline bool shouldEnter(uint32_t bootFlag, bool softwareReset) {
  return softwareReset && bootFlag == kBootMagic;
}

// Strip 1: blinks while waiting for the VESC Tool, steady while a client is connected.
inline bool ledOn(bool clientConnected, uint32_t nowMs) {
  return clientConnected || (nowMs / kBlinkHalfPeriodMs) % 2 == 0;
}

// The connected TCP client or the first USB sender owns the UART for the session. In
// particular, a quiet connection must still receive late VESC replies.
enum Source { kNone, kTcp, kUsb };

class Session {
public:
  void begin(uint32_t now) { lastActivity_ = now; }
  Source owner() const { return owner_; }
  bool claim(Source source) {
    if (owner_ == kNone)
      owner_ = source;
    return owner_ == source;
  }
  void activity(uint32_t now) { lastActivity_ = now; }
  void disconnectTcp(uint32_t now) {
    if (owner_ == kTcp) {
      owner_ = kNone;
      lastActivity_ = now;
      waitingMs_ = kReconnectMs;
    }
  }
  bool expired(uint32_t now) const {
    if (owner_ == kTcp)
      return false;
    return now - lastActivity_ >= (owner_ == kUsb ? kWaitForHostMs : waitingMs_);
  }

private:
  Source owner_ = kNone;
  uint32_t lastActivity_ = 0;
  uint32_t waitingMs_ = kWaitForHostMs;
};

inline bool privateApPassword(const char* password, const char* defaultPassword) {
  return strlen(password) >= 8 && strcmp(password, defaultPassword) != 0;
}

inline bool localPeer(uint32_t address, uint32_t mask, uint32_t peer) {
  return address != 0 && mask != 0 && peer != 0 && peer != address &&
         (address & mask) == (peer & mask);
}

inline int discoveryMessage(char* buffer, size_t size, const char* address) {
  return snprintf(buffer, size, "DPVControl VESC::%s::%u", address, unsigned(kTcpPort));
}

struct StartReply {
  int status;
  const char* body;
};

// Reply of POST /api/vesc-bridge. Starting is only allowed while the motor does not run.
inline StartReply startReply(bool motorIdle, bool secureWifiConfigured) {
  if (!motorIdle) {
    return {409, "{\"success\":false,\"error\":\"Motor must be off\"}"};
  }
  if (!secureWifiConfigured) {
    return {403, "{\"success\":false,\"error\":\"Configure secured Wi-Fi for the VESC bridge\"}"};
  }
  return {200, "{\"success\":true,\"message\":\"VESC bridge starting\",\"port\":65102}"};
}

}  // namespace vescbridge

#endif
