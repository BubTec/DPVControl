#include <unity.h>
#include <vector>
#include "../src/vescProtocol.h"

namespace {

typedef std::vector<uint8_t> Bytes;

void appendInt(Bytes& out, int32_t value, int bytes) {
  for (int shift = (bytes - 1) * 8; shift >= 0; shift -= 8) {
    out.push_back(static_cast<uint8_t>(static_cast<uint32_t>(value) >> shift));
  }
}

Bytes frameOf(const Bytes& payload) {
  Bytes out = {0x02, static_cast<uint8_t>(payload.size())};
  out.insert(out.end(), payload.begin(), payload.end());
  uint16_t crc = vescproto::crc16(payload.data(), payload.size());
  out.push_back(static_cast<uint8_t>(crc >> 8));
  out.push_back(static_cast<uint8_t>(crc));
  out.push_back(0x03);
  return out;
}

// Field order of COMM_GET_VALUES in comm/commands.c of the VESC firmware
Bytes valuesPayload(float voltage = 50.4f, uint8_t fault = 0) {
  Bytes p = {4};
  appendInt(p, 255, 2);                                // MOSFET 25.5 degC
  appendInt(p, -35, 2);                                // Motor -3.5 degC
  appendInt(p, 1234, 4);                               // Motor current 12.34 A
  appendInt(p, -567, 4);                               // Input current -5.67 A
  appendInt(p, 111, 4);                                // id
  appendInt(p, 222, 4);                                // iq
  appendInt(p, -425, 2);                               // Duty cycle -0.425
  appendInt(p, -4087, 4);                              // eRPM
  appendInt(p, static_cast<int>(voltage * 10.0f + 0.5f), 2);
  appendInt(p, 15000, 4);                              // 1.5 Ah
  appendInt(p, 333, 4);                                // Charged Ah
  appendInt(p, 752500, 4);                             // 75.25 Wh
  appendInt(p, 444, 4);                                // Charged Wh
  appendInt(p, -99, 4);                                // Tachometer
  appendInt(p, 99, 4);                                 // Absolute tachometer
  p.push_back(fault);
  appendInt(p, 0, 4);  // PID position
  p.push_back(7);      // Controller id
  return p;
}

int feed(vescproto::ValuesPoller& poller, const Bytes& bytes, vescproto::Values& values) {
  int replies = 0;
  for (uint8_t b : bytes) {
    replies += poller.onByte(b, values) ? 1 : 0;
  }
  return replies;
}

void assertFrame(const Bytes& expected, const vescproto::CommandFrame& frame) {
  TEST_ASSERT_EQUAL(expected.size(), frame.length);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(expected.data(), frame.bytes, frame.length);
}

}  // namespace

void test_vesc_protocol_crc_reference_value() {
  const char* text = "123456789";
  TEST_ASSERT_EQUAL_HEX16(0x31C3,
                          vescproto::crc16(reinterpret_cast<const uint8_t*>(text), strlen(text)));
}

void test_vesc_protocol_command_frames() {
  assertFrame({0x02, 0x01, 0x04, 0x40, 0x84, 0x03}, vescproto::getValuesFrame());
  assertFrame(frameOf({8, 0x00, 0x00, 0x15, 0xFA}), vescproto::setRpmFrame(5626.0f));
  assertFrame(frameOf({8, 0xFF, 0xFF, 0xF4, 0x48}), vescproto::setRpmFrame(-3000.0f));
  assertFrame(frameOf({6, 0, 0, 0, 0}), vescproto::setCurrentFrame(0.0f));
  assertFrame(frameOf({6, 0x00, 0x00, 0x05, 0xDC}), vescproto::setCurrentFrame(1.5f));
}

void test_vesc_protocol_decodes_values() {
  Bytes p = valuesPayload(50.4f, 5);
  vescproto::Values v;
  TEST_ASSERT_TRUE(vescproto::decodeValues(p.data(), p.size(), v));
  TEST_ASSERT_EQUAL_FLOAT(25.5f, v.tempMosfet);
  TEST_ASSERT_EQUAL_FLOAT(-3.5f, v.tempMotor);
  TEST_ASSERT_EQUAL_FLOAT(12.34f, v.avgMotorCurrent);
  TEST_ASSERT_EQUAL_FLOAT(-5.67f, v.avgInputCurrent);
  TEST_ASSERT_EQUAL_FLOAT(-0.425f, v.dutyCycleNow);
  TEST_ASSERT_EQUAL_FLOAT(-4087.0f, v.rpm);
  TEST_ASSERT_EQUAL_FLOAT(50.4f, v.inpVoltage);
  TEST_ASSERT_EQUAL_FLOAT(1.5f, v.ampHours);
  TEST_ASSERT_EQUAL_FLOAT(75.25f, v.wattHours);
  TEST_ASSERT_EQUAL(5, v.fault);
}

void test_vesc_protocol_ignores_appended_fields() {
  Bytes p = valuesPayload();
  p.resize(p.size() + 15, 0xAA);  // MOSFET 1-3, vd, vq and status of newer VESC firmware
  vescproto::Values v;
  TEST_ASSERT_TRUE(vescproto::decodeValues(p.data(), p.size(), v));
  TEST_ASSERT_EQUAL_FLOAT(50.4f, v.inpVoltage);
}

void test_vesc_protocol_rejects_short_or_other_payload() {
  Bytes p = valuesPayload();
  vescproto::Values v;
  v.inpVoltage = 1.0f;
  TEST_ASSERT_FALSE(vescproto::decodeValues(p.data(), vescproto::kMinValuesLength - 1, v));
  TEST_ASSERT_FALSE(vescproto::decodeValues(p.data(), 0, v));
  p[0] = 47;
  TEST_ASSERT_FALSE(vescproto::decodeValues(p.data(), p.size(), v));
  TEST_ASSERT_EQUAL_FLOAT(1.0f, v.inpVoltage);
}

void test_vesc_protocol_reader_rejects_damaged_frames() {
  const Bytes good = frameOf(valuesPayload());
  for (size_t damaged = 2; damaged < good.size(); damaged++) {
    Bytes bad = good;
    bad[damaged] ^= 0x10;
    vescproto::FrameReader reader;
    for (uint8_t b : bad) {
      TEST_ASSERT_FALSE(reader.push(b));
    }
  }
}

void test_vesc_protocol_reader_survives_long_garbage() {
  // The VescUart library wrote behind its 256 byte buffer here
  vescproto::FrameReader reader;
  for (int i = 0; i < 5000; i++) {
    TEST_ASSERT_FALSE(reader.push(0xFF));
  }
  Bytes longest(vescproto::kMaxPayload, 0x55);
  int frames = 0;
  for (uint8_t b : frameOf(longest)) {
    frames += reader.push(b) ? 1 : 0;
  }
  TEST_ASSERT_EQUAL(1, frames);
  TEST_ASSERT_EQUAL(vescproto::kMaxPayload, reader.length());
  TEST_ASSERT_EQUAL_UINT8_ARRAY(longest.data(), reader.payload(), longest.size());
}

void test_vesc_poller_reply_in_pieces() {
  vescproto::ValuesPoller poller;
  vescproto::Values v;
  TEST_ASSERT_TRUE(poller.requestDue(5));  // First request at once
  poller.onRequestSent(5);
  TEST_ASSERT_FALSE(poller.requestDue(6));

  Bytes frame = frameOf(valuesPayload());
  Bytes head(frame.begin(), frame.begin() + 30);
  Bytes tail(frame.begin() + 30, frame.end());
  TEST_ASSERT_EQUAL(0, feed(poller, head, v));
  TEST_ASSERT_FALSE(poller.timedOut(15));
  TEST_ASSERT_EQUAL(1, feed(poller, tail, v));
  TEST_ASSERT_EQUAL_FLOAT(50.4f, v.inpVoltage);
  TEST_ASSERT_FALSE(poller.timedOut(500));
  TEST_ASSERT_FALSE(poller.requestDue(104));
  TEST_ASSERT_TRUE(poller.requestDue(105));
}

void test_vesc_poller_reports_timeout_once() {
  vescproto::ValuesPoller poller;
  poller.onRequestSent(1000);
  TEST_ASSERT_FALSE(poller.timedOut(1000 + vescproto::kReplyTimeoutMs - 1));
  TEST_ASSERT_TRUE(poller.timedOut(1000 + vescproto::kReplyTimeoutMs));
  TEST_ASSERT_FALSE(poller.timedOut(1000 + vescproto::kReplyTimeoutMs + 1));
  TEST_ASSERT_TRUE(poller.requestDue(1000 + vescproto::kPollIntervalMs));
}

void test_vesc_poller_drops_late_reply() {
  // With the VescUart library a late reply answered the next request, and every later value was
  // one request old
  vescproto::ValuesPoller poller;
  vescproto::Values v;
  poller.onRequestSent(0);
  TEST_ASSERT_TRUE(poller.timedOut(60));
  TEST_ASSERT_EQUAL(0, feed(poller, frameOf(valuesPayload(54.0f)), v));
  poller.onRequestSent(100);
  TEST_ASSERT_EQUAL(1, feed(poller, frameOf(valuesPayload(48.0f)), v));
  TEST_ASSERT_EQUAL_FLOAT(48.0f, v.inpVoltage);
}

void test_vesc_poller_finds_reply_behind_noise() {
  vescproto::ValuesPoller poller;
  vescproto::Values v;
  poller.onRequestSent(0);
  Bytes stream(40, 0xFF);
  Bytes frame = frameOf(valuesPayload());
  stream.insert(stream.end(), frame.begin(), frame.end());
  TEST_ASSERT_EQUAL(1, feed(poller, stream, v));
}

void test_vesc_poller_starts_clean_after_cut_off_reply() {
  vescproto::ValuesPoller poller;
  vescproto::Values v;
  Bytes frame = frameOf(valuesPayload());
  poller.onRequestSent(0);
  TEST_ASSERT_EQUAL(0, feed(poller, Bytes(frame.begin(), frame.begin() + 20), v));
  TEST_ASSERT_TRUE(poller.timedOut(50));
  poller.onRequestSent(100);
  TEST_ASSERT_EQUAL(1, feed(poller, frame, v));
}

void test_vesc_poller_survives_millis_rollover() {
  vescproto::ValuesPoller poller;
  poller.onRequestSent(UINT32_MAX - 9);
  TEST_ASSERT_FALSE(poller.timedOut(39));
  TEST_ASSERT_TRUE(poller.timedOut(40));
  TEST_ASSERT_FALSE(poller.requestDue(89));
  TEST_ASSERT_TRUE(poller.requestDue(90));
}

void runVescProtocolTests() {
  RUN_TEST(test_vesc_protocol_crc_reference_value);
  RUN_TEST(test_vesc_protocol_command_frames);
  RUN_TEST(test_vesc_protocol_decodes_values);
  RUN_TEST(test_vesc_protocol_ignores_appended_fields);
  RUN_TEST(test_vesc_protocol_rejects_short_or_other_payload);
  RUN_TEST(test_vesc_protocol_reader_rejects_damaged_frames);
  RUN_TEST(test_vesc_protocol_reader_survives_long_garbage);
  RUN_TEST(test_vesc_poller_reply_in_pieces);
  RUN_TEST(test_vesc_poller_reports_timeout_once);
  RUN_TEST(test_vesc_poller_drops_late_reply);
  RUN_TEST(test_vesc_poller_finds_reply_behind_noise);
  RUN_TEST(test_vesc_poller_starts_clean_after_cut_off_reply);
  RUN_TEST(test_vesc_poller_survives_millis_rollover);
}
