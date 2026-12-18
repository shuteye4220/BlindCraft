// BlindCraft - which voice lines StarCraft plays for each unit type.
// SPDX-License-Identifier: MIT
//
// arr\units.dat (StarCraft 1.16.1, 19876 bytes) holds, per unit type,
// ranges of sound ids: "what" (selected), "yes" (order acknowledged) and
// "pissed" (clicked too often). Only the first 106 types (the units, not
// the buildings) have yes and pissed lines. arr\sfxdata.dat maps a sound id
// to a line of arr\sfxdata.tbl, a path under "sound\".
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace bc {

struct SoundRange {
  uint16_t first = 0, last = 0;
  bool empty() const { return first == 0 || last < first; }
};

class UnitSounds {
 public:
  // False (and `error` set) when the files don't look like 1.16.1's.
  bool load(const std::string& unitsDat, const std::string& sfxDat, const std::string& sfxTbl, std::string& error);
  bool loaded() const { return !paths_.empty(); }

  SoundRange what(int unitType) const;
  SoundRange yes(int unitType) const;
  SoundRange pissed(int unitType) const;
  // "sound\Terran\MARINE\TMaYes00.wav", or "" for an unknown id.
  std::string path(int soundId) const;

  static constexpr int kUnitTypes = 228;
  static constexpr int kWithYes = 106;

 private:
  std::vector<SoundRange> what_, yes_, pissed_;
  std::vector<std::string> paths_;  // by sound id
};

} // namespace bc
