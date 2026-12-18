// SPDX-License-Identifier: MIT
#include "UnitSounds.h"

#include <algorithm>
#include <cctype>

namespace bc {

namespace {
constexpr size_t kUnitsDatSize = 19876;
// Byte offsets of the arrays in units.dat (1.16.1 layout).
constexpr size_t kHitPoints = 3156;    // u32[228], 8.8 fixed point
constexpr size_t kWhatStart = 9524;    // u16[228]
constexpr size_t kWhatEnd = 9980;      // u16[228]
constexpr size_t kPissStart = 10436;   // u16[106]
constexpr size_t kPissEnd = 10648;     // u16[106]
constexpr size_t kYesStart = 10860;    // u16[106]
constexpr size_t kYesEnd = 11072;      // u16[106]
constexpr size_t kSounds = 1144;       // entries in sfxdata.dat
constexpr size_t kSfxDatSize = kSounds * 9;

uint16_t u16(const std::string& s, size_t at) {
  return static_cast<uint16_t>(static_cast<unsigned char>(s[at]) | (static_cast<unsigned char>(s[at + 1]) << 8));
}
uint32_t u32(const std::string& s, size_t at) { return u16(s, at) | (static_cast<uint32_t>(u16(s, at + 2)) << 16); }

std::string lower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}
}  // namespace

bool UnitSounds::load(const std::string& units, const std::string& sfx, const std::string& tbl, std::string& error) {
  what_.clear();
  yes_.clear();
  pissed_.clear();
  paths_.clear();
  if (units.size() != kUnitsDatSize) {
    error = "units.dat is " + std::to_string(units.size()) + " bytes, expected " + std::to_string(kUnitsDatSize);
    return false;
  }
  // The Marine has 40 hit points: proves the layout before trusting it.
  if (u32(units, kHitPoints) != 40u << 8) {
    error = "units.dat layout not recognised";
    return false;
  }
  if (sfx.size() < kSfxDatSize) {
    error = "sfxdata.dat too short";
    return false;
  }
  if (tbl.size() < 2) {
    error = "sfxdata.tbl too short";
    return false;
  }
  const size_t count = u16(tbl, 0);
  if (tbl.size() < 2 + count * 2) {
    error = "sfxdata.tbl damaged";
    return false;
  }
  std::vector<std::string> lines(count);
  for (size_t i = 0; i < count; ++i) {
    const size_t off = u16(tbl, 2 + i * 2);
    if (off >= tbl.size()) continue;
    const size_t end = tbl.find('\0', off);
    lines[i] = tbl.substr(off, (end == std::string::npos ? tbl.size() : end) - off);
  }
  // sfxdata.dat's file field counts from 1 (0 = no file).
  std::vector<std::string> paths(kSounds);
  for (size_t id = 0; id < kSounds; ++id) {
    const uint32_t line = u32(sfx, id * 4);
    if (line == 0 || line > count || lines[line - 1].empty()) continue;
    paths[id] = "sound\\" + lines[line - 1];
  }
  for (int t = 0; t < kUnitTypes; ++t) {
    what_.push_back({u16(units, kWhatStart + t * 2u), u16(units, kWhatEnd + t * 2u)});
    if (t < kWithYes) {
      yes_.push_back({u16(units, kYesStart + t * 2u), u16(units, kYesEnd + t * 2u)});
      pissed_.push_back({u16(units, kPissStart + t * 2u), u16(units, kPissEnd + t * 2u)});
    }
  }
  // Second proof: the Marine's lines live in the Marine's folder.
  const SoundRange m = yes_[0];
  if (m.empty() || m.last >= kSounds || lower(paths[m.first]).find("marine") == std::string::npos) {
    what_.clear();
    yes_.clear();
    pissed_.clear();
    error = "sound tables don't match units.dat";
    return false;
  }
  paths_ = std::move(paths);
  return true;
}

SoundRange UnitSounds::what(int t) const {
  return t >= 0 && static_cast<size_t>(t) < what_.size() ? what_[static_cast<size_t>(t)] : SoundRange{};
}
SoundRange UnitSounds::yes(int t) const {
  return t >= 0 && static_cast<size_t>(t) < yes_.size() ? yes_[static_cast<size_t>(t)] : SoundRange{};
}
SoundRange UnitSounds::pissed(int t) const {
  return t >= 0 && static_cast<size_t>(t) < pissed_.size() ? pissed_[static_cast<size_t>(t)] : SoundRange{};
}
std::string UnitSounds::path(int id) const {
  return id >= 0 && static_cast<size_t>(id) < paths_.size() ? paths_[static_cast<size_t>(id)] : std::string();
}

} // namespace bc
