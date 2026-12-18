// BlindCraft - reading the PCM WAV files StarCraft keeps in its archives.
// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace bc {

// Decodes 8- or 16-bit PCM WAV (mono or stereo) to mono floats at `rate`
// (linear resampling). False for anything else or a damaged file. Output is
// capped at 10 seconds.
bool decodeWav(const std::string& bytes, uint32_t rate, std::vector<float>& out);

} // namespace bc
