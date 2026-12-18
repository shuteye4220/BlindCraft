// BlindCraft - CRC-32 (the zlib / PKZIP polynomial, as Blizzard's patches use)
// SPDX-License-Identifier: MIT
#pragma once

#include <cstddef>
#include <cstdint>

namespace bc {

// Continue a CRC-32 over more bytes: crc32(data, size, previous).
uint32_t crc32(const void* data, size_t size, uint32_t previous = 0);

}  // namespace bc
