// SPDX-License-Identifier: MIT
#include "Wav.h"

#include <cstring>

namespace bc {

namespace {
uint32_t le32(const unsigned char* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (uint32_t(p[3]) << 24); }
uint16_t le16(const unsigned char* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
}  // namespace

bool decodeWav(const std::string& bytes, uint32_t rate, std::vector<float>& out) {
  out.clear();
  const auto* d = reinterpret_cast<const unsigned char*>(bytes.data());
  const size_t n = bytes.size();
  if (rate == 0 || n < 12 || std::memcmp(d, "RIFF", 4) != 0 || std::memcmp(d + 8, "WAVE", 4) != 0) return false;
  uint16_t format = 0, channels = 0, bits = 0;
  uint32_t srcRate = 0;
  const unsigned char* data = nullptr;
  size_t dataLen = 0;
  for (size_t pos = 12; pos + 8 <= n;) {
    const uint32_t len = le32(d + pos + 4);
    const size_t body = pos + 8;
    if (len > n - body) {
      // Some files claim more data than they hold: take what is there.
      if (std::memcmp(d + pos, "data", 4) == 0) {
        data = d + body;
        dataLen = n - body;
      }
      break;
    }
    if (std::memcmp(d + pos, "fmt ", 4) == 0 && len >= 16) {
      format = le16(d + body);
      channels = le16(d + body + 2);
      srcRate = le32(d + body + 4);
      bits = le16(d + body + 14);
    } else if (std::memcmp(d + pos, "data", 4) == 0) {
      data = d + body;
      dataLen = len;
    }
    pos = body + len + (len & 1);
  }
  if (format != 1 || !data || (bits != 8 && bits != 16) || channels < 1 || channels > 2 || srcRate < 4000 ||
      srcRate > 192000)
    return false;
  const size_t frameBytes = static_cast<size_t>(channels) * (bits / 8);
  const size_t frames = dataLen / frameBytes;
  if (frames == 0) return false;
  auto sample = [&](size_t f) {
    float s = 0;
    for (uint16_t c = 0; c < channels; ++c) {
      const unsigned char* p = data + f * frameBytes + c * (bits / 8);
      s += bits == 8 ? (static_cast<float>(*p) - 128.0f) / 128.0f
                     : static_cast<float>(static_cast<int16_t>(le16(p))) / 32768.0f;
    }
    return s / channels;
  };
  const double step = static_cast<double>(srcRate) / rate;
  size_t outFrames = static_cast<size_t>(frames / step);
  const size_t cap = static_cast<size_t>(rate) * 10;
  if (outFrames > cap) outFrames = cap;
  out.resize(outFrames);
  for (size_t i = 0; i < outFrames; ++i) {
    const double x = i * step;
    const size_t a = static_cast<size_t>(x);
    const size_t b = a + 1 < frames ? a + 1 : a;
    const float t = static_cast<float>(x - a);
    out[i] = sample(a) * (1 - t) + sample(b) * t;
  }
  return !out.empty();
}

} // namespace bc
