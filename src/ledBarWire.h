#ifndef ledBarWire_h
#define ledBarWire_h

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace ledbar {

constexpr int kWireClockHz = 2400000;
constexpr size_t kWireResetBytes = 96;  // 320 µs LOW before and after the pixel data

constexpr size_t wireFrameSize(size_t pixelBytes) {
  // DMA buffers and lengths are aligned to four bytes.
  return (2 * kWireResetBytes + 3 * pixelBytes + 3) & ~size_t{3};
}

// Each WS2812 bit is three SPI bits: 100 for zero, 110 for one. The existing pixel
// buffer is already GRB, with most-significant bit first within each color.
inline void encodeWireFrame(const uint8_t* pixels, size_t pixelBytes, uint8_t* frame) {
  memset(frame, 0, kWireResetBytes);
  size_t offset = kWireResetBytes;
  for (size_t i = 0; i < pixelBytes; ++i) {
    uint32_t encoded = 0;
    for (uint8_t mask = 0x80; mask != 0; mask >>= 1) {
      encoded = (encoded << 3) | ((pixels[i] & mask) ? 0b110 : 0b100);
    }
    frame[offset++] = static_cast<uint8_t>(encoded >> 16);
    frame[offset++] = static_cast<uint8_t>(encoded >> 8);
    frame[offset++] = static_cast<uint8_t>(encoded);
  }
  memset(frame + offset, 0, wireFrameSize(pixelBytes) - offset);
}

}  // namespace ledbar

#endif
