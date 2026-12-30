#ifndef vescProtocol_h
#define vescProtocol_h

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/**
 * VESC UART protocol, limited to what the scooter needs. Pure logic, unit tested natively.
 *
 * Frame: 0x02 <length> <payload> <crc16 high> <crc16 low> 0x03, numbers big endian. The first
 * payload byte is the command. The requests here only expect short frames.
 * Reference: comm/commands.c and datatypes.h of https://github.com/vedderb/bldc
 */
namespace vescproto {

constexpr uint8_t kStartByte = 0x02;
constexpr uint8_t kEndByte = 0x03;
constexpr size_t kMaxPayload = 255;
constexpr size_t kFrameOverhead = 5;

enum CommandId : uint8_t { kGetValues = 4, kSetCurrent = 6, kSetRpm = 8 };

// Telemetry, reply to kGetValues
struct Values {
  float tempMosfet = 0;
  float tempMotor = 0;
  float avgMotorCurrent = 0;
  float avgInputCurrent = 0;
  float dutyCycleNow = 0;
  float rpm = 0;
  float inpVoltage = 0;
  float ampHours = 0;
  float wattHours = 0;
  uint8_t fault = 0;  // See vescFault.h
};

// CRC-16/XMODEM
inline uint16_t crc16(const uint8_t* data, size_t length) {
  uint16_t crc = 0;
  for (size_t i = 0; i < length; i++) {
    crc ^= static_cast<uint16_t>(data[i] << 8);
    for (int bit = 0; bit < 8; bit++) {
      crc = static_cast<uint16_t>((crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1);
    }
  }
  return crc;
}

// A command to the VESC, ready to be written to the UART
struct CommandFrame {
  uint8_t bytes[5 + kFrameOverhead];
  size_t length;
};

template <size_t payloadLength>
CommandFrame makeFrame(const uint8_t (&payload)[payloadLength]) {
  static_assert(payloadLength > 0 && payloadLength <= 5, "Unsupported command size");
  CommandFrame frame{};
  uint16_t crc = crc16(payload, payloadLength);
  size_t n = 0;
  frame.bytes[n++] = kStartByte;
  frame.bytes[n++] = payloadLength;
  memcpy(&frame.bytes[n], payload, payloadLength);
  n += payloadLength;
  frame.bytes[n++] = static_cast<uint8_t>(crc >> 8);
  frame.bytes[n++] = static_cast<uint8_t>(crc);
  frame.bytes[n++] = kEndByte;
  frame.length = n;
  return frame;
}

inline CommandFrame makeInt32Frame(CommandId command, int32_t value) {
  uint32_t v = static_cast<uint32_t>(value);
  const uint8_t payload[5] = {command, static_cast<uint8_t>(v >> 24), static_cast<uint8_t>(v >> 16),
                              static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v)};
  return makeFrame(payload);
}

inline CommandFrame setRpmFrame(float erpm) {
  return makeInt32Frame(kSetRpm, static_cast<int32_t>(erpm));
}

inline CommandFrame setCurrentFrame(float ampere) {
  return makeInt32Frame(kSetCurrent, static_cast<int32_t>(ampere * 1000));
}

inline CommandFrame getValuesFrame() {
  const uint8_t payload[1] = {kGetValues};
  return makeFrame(payload);
}

inline int16_t readInt16(const uint8_t* p) {
  return static_cast<int16_t>((p[0] << 8) | p[1]);
}

inline int32_t readInt32(const uint8_t* p) {
  return static_cast<int32_t>((static_cast<uint32_t>(p[0]) << 24) |
                              (static_cast<uint32_t>(p[1]) << 16) |
                              (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]));
}

// Up to and including the fault code. Newer VESC firmware appends fields, which are ignored.
constexpr size_t kMinValuesLength = 54;

// False (values unchanged) if the payload is not a complete telemetry reply
inline bool decodeValues(const uint8_t* payload, size_t length, Values& values) {
  if (length < kMinValuesLength || payload[0] != kGetValues)
    return false;
  values.tempMosfet = readInt16(payload + 1) / 10.0f;
  values.tempMotor = readInt16(payload + 3) / 10.0f;
  values.avgMotorCurrent = readInt32(payload + 5) / 100.0f;
  values.avgInputCurrent = readInt32(payload + 9) / 100.0f;
  // 13: average id and iq
  values.dutyCycleNow = readInt16(payload + 21) / 1000.0f;
  values.rpm = static_cast<float>(readInt32(payload + 23));
  values.inpVoltage = readInt16(payload + 27) / 10.0f;
  values.ampHours = readInt32(payload + 29) / 10000.0f;
  // 33: charged Ah
  values.wattHours = readInt32(payload + 37) / 10000.0f;
  // 41: charged Wh, tachometer, absolute tachometer
  values.fault = payload[53];
  return true;
}

/**
 * Assembles frames from single bytes. Bytes that do not belong to a valid frame are dropped, so
 * noise or a cut-off frame never writes outside the buffer.
 */
class FrameReader {
public:
  void reset() { state_ = kStart; }

  // True if this byte completed a valid frame; payload() is valid until the next push()
  bool push(uint8_t byte) {
    switch (state_) {
      case kStart:
        if (byte == kStartByte)
          state_ = kLength;
        return false;
      case kLength:
        length_ = byte;
        position_ = 0;
        state_ = byte > 0 ? kPayload : kStart;
        return false;
      case kPayload:
        payload_[position_++] = byte;
        if (position_ >= length_)
          state_ = kCrcHigh;
        return false;
      case kCrcHigh:
        crc_ = static_cast<uint16_t>(byte << 8);
        state_ = kCrcLow;
        return false;
      case kCrcLow:
        crc_ |= byte;
        state_ = kEnd;
        return false;
      default:
        state_ = kStart;
        return byte == kEndByte && crc_ == crc16(payload_, length_);
    }
  }

  const uint8_t* payload() const { return payload_; }
  size_t length() const { return length_; }

private:
  enum State { kStart, kLength, kPayload, kCrcHigh, kCrcLow, kEnd };

  State state_ = kStart;
  size_t length_ = 0;
  size_t position_ = 0;
  uint16_t crc_ = 0;
  uint8_t payload_[kMaxPayload] = {};
};

constexpr uint32_t kPollIntervalMs = 100;
// Allow for UART transmission and 10 ms polling. Replies outside an open request are discarded.
// The protocol has no request ID: a reply overlapping the next request cannot be distinguished.
constexpr uint32_t kReplyTimeoutMs = 50;

/**
 * Requests the telemetry periodically without waiting for the reply, so the speed commands keep
 * their fixed cycle. Wrap-around safe.
 */
class ValuesPoller {
public:
  bool requestDue(uint32_t now) const {
    return !waiting_ && (!started_ || now - requestedAt_ >= kPollIntervalMs);
  }

  void onRequestSent(uint32_t now) {
    reader_.reset();
    requestedAt_ = now;
    started_ = true;
    waiting_ = true;
  }

  // True if this byte completed the expected reply. Bytes without an open request are dropped.
  bool onByte(uint8_t byte, Values& values) {
    if (!waiting_ || !reader_.push(byte) ||
        !decodeValues(reader_.payload(), reader_.length(), values))
      return false;
    waiting_ = false;
    return true;
  }

  // True once per request that was not answered in time
  bool timedOut(uint32_t now) {
    if (!waiting_ || now - requestedAt_ < kReplyTimeoutMs)
      return false;
    waiting_ = false;
    return true;
  }

private:
  FrameReader reader_;
  uint32_t requestedAt_ = 0;
  bool started_ = false;
  bool waiting_ = false;
};

}  // namespace vescproto

#endif
