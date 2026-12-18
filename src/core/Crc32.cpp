// BlindCraft - CRC-32
// SPDX-License-Identifier: MIT
#include "Crc32.h"

#include <array>

namespace bc {
namespace {
std::array<uint32_t, 256> makeTable() {
  std::array<uint32_t, 256> t{};
  for (uint32_t i = 0; i < 256; ++i) {
    uint32_t c = i;
    for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
    t[i] = c;
  }
  return t;
}
}  // namespace

uint32_t crc32(const void* data, size_t size, uint32_t previous) {
  static const std::array<uint32_t, 256> table = makeTable();
  const auto* p = static_cast<const unsigned char*>(data);
  uint32_t c = ~previous;
  for (size_t i = 0; i < size; ++i) c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
  return ~c;
}

}  // namespace bc
