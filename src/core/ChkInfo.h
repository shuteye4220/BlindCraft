// BlindCraft - reading a map's name and player count from scenario.chk.
// SPDX-License-Identifier: MIT
//
// A StarCraft map (.scm/.scx) is a small MPQ archive holding
// staredit\scenario.chk, a list of sections: 4-byte name, 4-byte size, data.
// The ones used here:
//   VER   map format (59 = StarCraft, 63 = StarCraft 1.04 hybrid,
//         205 = Brood War)
//   SPRP  string numbers of the scenario name and description
//   STR   the string table (16-bit count, then 16-bit offsets)
//   OWNR  12 slot owners; 6 = human player slot
#pragma once

#include <string>

namespace bc {

struct ChkInfo {
  bool valid = false;
  std::string name;  // UTF-8, colour codes removed
  std::string description;  // the scenario description, same treatment
  int players = 0;   // human slots
  int version = 0;
  bool broodWar() const { return version >= 200; }
};

ChkInfo parseChk(const std::string& data);

// "(4)Lost Temple.scm": safe on Windows, at most ~80 characters.
// `fallbackName` is used when the map has no usable name.
std::string mapFileName(const ChkInfo& info, const std::string& fallbackName);

} // namespace bc
