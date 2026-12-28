#pragma once

// OTA firmware update helpers.
//
// Design goals:
// - Stream multipart uploads in small chunks (no full firmware in RAM)
// - Keep parsing logic testable (UNITTEST build)

#include <Arduino.h>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace ota {

static constexpr size_t kDefaultChunkSize = 4096;
static constexpr size_t kMinFirmwareSizeBytes = 100 * 1024;

class IUpdateWriter {
public:
  virtual ~IUpdateWriter() = default;
  virtual bool begin(size_t size) = 0;
  virtual size_t write(const uint8_t* data, size_t len) = 0;
  virtual bool end(bool evenIfRemaining) = 0;
  virtual void abort() = 0;
  virtual bool hasError() const = 0;
};

struct MultipartUploadResult {
  bool success = false;
  String error;
  size_t bytesWritten = 0;
  String filename;
};

inline bool filenameLooksLikeBin(const String& filename) {
  const char* s = filename.c_str();
  if (!s)
    return false;
  size_t n = strlen(s);
  if (n < 4)
    return false;
  const char* suffix = s + (n - 4);
  return (suffix[0] == '.' && (suffix[1] == 'b' || suffix[1] == 'B') &&
          (suffix[2] == 'i' || suffix[2] == 'I') && (suffix[3] == 'n' || suffix[3] == 'N'));
}

inline int indexOfSubstring(const String& haystack, const char* needle) {
  if (!needle)
    return -1;
  const std::string hs(haystack.c_str());
  const std::string nd(needle);
  size_t pos = hs.find(nd);
  return pos == std::string::npos ? -1 : static_cast<int>(pos);
}

inline int indexOfSubstring(const String& haystack, const String& needle) {
  const std::string hs(haystack.c_str());
  const std::string nd(needle.c_str());
  size_t pos = hs.find(nd);
  return pos == std::string::npos ? -1 : static_cast<int>(pos);
}

inline void trimInPlace(String& s) {
  std::string str(s.c_str());
  size_t start = str.find_first_not_of(" \t\r\n");
  size_t end = str.find_last_not_of(" \t\r\n");
  if (start == std::string::npos) {
    s = "";
    return;
  }
  s = str.substr(start, end - start + 1).c_str();
}

inline bool startsWithIgnoreCase(const String& s, const char* prefixLowercase) {
  const char* c = s.c_str();
  if (!c || !prefixLowercase)
    return false;
  while (*prefixLowercase) {
    char a = *c++;
    char b = *prefixLowercase++;
    if (a >= 'A' && a <= 'Z')
      a = static_cast<char>(a - 'A' + 'a');
    if (a != b)
      return false;
  }
  return true;
}

inline void appendChar(String& s, char c) {
  char tmp[2] = {c, 0};
  s += tmp;
}

inline String extractBoundaryFromContentType(const String& contentType) {
  // Example: multipart/form-data; boundary=----WebKitFormBoundary7MA4YWxkTrZu0gW
  int idx = indexOfSubstring(contentType, "boundary=");
  if (idx < 0) {
    return String();
  }
  String boundary = contentType.substring(idx + 9);
  trimInPlace(boundary);
  const char* b = boundary.c_str();
  if (b && boundary.length() >= 2 && b[0] == '"' && b[boundary.length() - 1] == '"') {
    boundary = boundary.substring(1, boundary.length() - 1);
  }
  return boundary;
}

template <typename Client>
inline bool readLineCRLF(Client& client, String& outLine, uint32_t timeoutMs = 5000) {
  outLine = "";
  uint32_t deadline = millis() + timeoutMs;
  while (millis() < deadline) {
    while (client.available()) {
      char c = static_cast<char>(client.read());
      if (c == '\n') {
        const char* s = outLine.c_str();
        if (s && outLine.length() > 0 && s[outLine.length() - 1] == '\r') {
          outLine = outLine.substring(0, outLine.length() - 1);
        }
        return true;
      }
      appendChar(outLine, c);
      if (outLine.length() > 1024) {
        return false;
      }
    }
    delay(1);
  }
  return false;
}

// Finds the first occurrence of `needle` (binary-safe) in `haystack`. Returns
// std::string::npos when not found. Firmware bodies are raw bytes and may contain NULs
// and arbitrary byte sequences, so this search must never go through a C string.
inline size_t findBytes(const std::vector<uint8_t>& haystack, const std::string& needle) {
  if (needle.empty() || haystack.size() < needle.size()) {
    return std::string::npos;
  }
  const uint8_t* n = reinterpret_cast<const uint8_t*>(needle.data());
  size_t limit = haystack.size() - needle.size();
  for (size_t i = 0; i <= limit; ++i) {
    if (memcmp(haystack.data() + i, n, needle.size()) == 0) {
      return i;
    }
  }
  return std::string::npos;
}

template <typename Client>
inline MultipartUploadResult streamMultipartFirmwareToUpdate(Client& client, size_t contentLength,
                                                             const String& boundary,
                                                             IUpdateWriter& updateWriter,
                                                             size_t chunkSize = kDefaultChunkSize) {
  MultipartUploadResult result;
  (void)contentLength;
  if (boundary.length() == 0) {
    result.error = "Missing multipart boundary";
    return result;
  }

  // Boundary needles are kept as std::string (binary-safe) so the closing boundary can be
  // located inside the raw body without NUL truncation.
  const std::string startBoundaryLine = "--" + std::string(boundary.c_str());
  const std::string boundaryNeedle = "\r\n--" + std::string(boundary.c_str());
  const std::string finalBoundaryNeedle = boundaryNeedle + "--";

  // 1) Multipart start line (ASCII text).
  String line;
  if (!readLineCRLF(client, line)) {
    result.error = "Failed to read multipart start";
    return result;
  }
  trimInPlace(line);
  if (strcmp(line.c_str(), startBoundaryLine.c_str()) != 0) {
    result.error = "Invalid multipart start boundary";
    return result;
  }

  // 2) Part headers (ASCII text) up to the empty line.
  while (true) {
    if (!readLineCRLF(client, line)) {
      result.error = "Failed to read multipart headers";
      return result;
    }
    if (line.length() == 0) {
      break;
    }

    if (startsWithIgnoreCase(line, "content-disposition:")) {
      // Example: Content-Disposition: form-data; name="firmware"; filename="firmware.bin"
      int filenamePos = indexOfSubstring(line, "filename=");
      if (filenamePos >= 0) {
        const std::string ls(line.c_str());
        size_t quoteStart = ls.find('"', static_cast<size_t>(filenamePos));
        if (quoteStart != std::string::npos) {
          size_t quoteEnd = ls.find('"', quoteStart + 1);
          if (quoteEnd > quoteStart) {
            result.filename = ls.substr(quoteStart + 1, quoteEnd - quoteStart - 1).c_str();
          }
        }
      }
    }
  }

  if (!filenameLooksLikeBin(result.filename)) {
    result.error = "Only .bin files accepted";
    return result;
  }

  if (!updateWriter.begin(0)) {
    result.error = "Update.begin failed";
    return result;
  }

  if (chunkSize < 256) {
    chunkSize = 256;
  }
  if (chunkSize > 8192) {
    chunkSize = 8192;
  }

  // 3) Stream the raw body, flushing everything before the closing boundary to the update
  //    writer. A small tail is kept so a boundary split across two reads is still found.
  std::vector<uint8_t> pending;
  std::vector<uint8_t> readBuf(chunkSize);
  const size_t maxNeedle = finalBoundaryNeedle.size();
  bool foundEnd = false;

  while (client.connected() && !foundEnd) {
    int avail = client.available();
    if (avail <= 0) {
      delay(1);
      continue;
    }

    size_t toRead = static_cast<size_t>(avail);
    if (toRead > chunkSize) {
      toRead = chunkSize;
    }

    int readBytes = client.read(readBuf.data(), toRead);
    if (readBytes <= 0) {
      delay(1);
      continue;
    }

    pending.insert(pending.end(), readBuf.begin(), readBuf.begin() + readBytes);

    // The final boundary is a prefix-extension of the normal boundary, so check it first.
    size_t finalPos = findBytes(pending, finalBoundaryNeedle);
    size_t normalPos = findBytes(pending, boundaryNeedle);
    size_t boundaryPos = std::string::npos;
    if (finalPos != std::string::npos) {
      boundaryPos = finalPos;
      foundEnd = true;
    } else if (normalPos != std::string::npos) {
      boundaryPos = normalPos;
      foundEnd = true;
    }

    size_t bodyLen = 0;
    if (foundEnd) {
      bodyLen = boundaryPos;
    } else {
      // Keep a tail long enough to hold a partial closing boundary.
      size_t keep = maxNeedle - 1;
      if (keep > pending.size()) {
        keep = pending.size();
      }
      bodyLen = pending.size() - keep;
    }

    if (bodyLen > 0) {
      size_t written = updateWriter.write(pending.data(), bodyLen);
      result.bytesWritten += written;
      if (written != bodyLen || updateWriter.hasError()) {
        updateWriter.abort();
        result.error = "Update.write failed";
        return result;
      }
      pending.erase(pending.begin(), pending.begin() + static_cast<std::ptrdiff_t>(bodyLen));
    }

#ifndef UNITTEST
    yield();
    vTaskDelay(0);
#endif
  }

  if (!foundEnd) {
    updateWriter.abort();
    result.error = "Did not find multipart end boundary";
    return result;
  }

  if (result.bytesWritten < kMinFirmwareSizeBytes) {
    updateWriter.abort();
    result.error = "Firmware file too small";
    return result;
  }

  if (!updateWriter.end(true) || updateWriter.hasError()) {
    updateWriter.abort();
    result.error = "Update.end failed";
    return result;
  }

  result.success = true;
  return result;
}

}  // namespace ota
