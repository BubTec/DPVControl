#ifndef vescBridgeLogic_h
#define vescBridgeLogic_h

#include <stdint.h>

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
const uint32_t kColor = 0x00C8C8;        // Cyan, not used by any other LED bar state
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

struct StartReply {
  int status;
  const char* body;
};

// Reply of POST /api/vesc-bridge. Starting is only allowed while the motor does not run.
inline StartReply startReply(bool motorIdle) {
  if (!motorIdle) {
    return {409, "{\"success\":false,\"error\":\"Motor must be off\"}"};
  }
  return {200, "{\"success\":true,\"message\":\"VESC bridge starting\",\"port\":65102}"};
}

}  // namespace vescbridge

#endif
