// SPDX-License-Identifier: MIT
#include "ChkInfo.h"

#include <cstdint>
#include <cstring>

#include "Text.h"

namespace bc {

namespace {
uint32_t u32(const std::string& d, size_t at) {
  return static_cast<uint32_t>(static_cast<unsigned char>(d[at])) |
         static_cast<uint32_t>(static_cast<unsigned char>(d[at + 1])) << 8 |
         static_cast<uint32_t>(static_cast<unsigned char>(d[at + 2])) << 16 |
         static_cast<uint32_t>(static_cast<unsigned char>(d[at + 3])) << 24;
}
uint16_t u16(const std::string& d, size_t at) {
  return static_cast<uint16_t>(static_cast<unsigned char>(d[at]) | static_cast<unsigned char>(d[at + 1]) << 8);
}

// Map strings are Windows-1252-ish bytes with colour codes below 0x20.
std::string mapString(const std::string& raw) {
  std::u16string w;
  for (unsigned char c : raw) {
    if (c < 0x20 || c == 0x7F) continue;
    w.push_back(static_cast<char16_t>(c));  // Latin-1 is close enough for map names
  }
  return trim(utf16ToUtf8(w));
}
}  // namespace

ChkInfo parseChk(const std::string& d) {
  ChkInfo info;
  std::string sprp, str, ownr, ver;
  size_t pos = 0;
  int sections = 0;
  while (pos + 8 <= d.size() && sections < 10000) {
    const std::string tag = d.substr(pos, 4);
    // Sizes are signed in the format; protected maps use odd values.
    uint32_t size = u32(d, pos + 4);
    pos += 8;
    if (size > d.size() - pos) size = static_cast<uint32_t>(d.size() - pos);
    const std::string body = d.substr(pos, size);
    // Later copies of a section replace earlier ones, as in the game.
    if (tag == "SPRP") sprp = body;
    else if (tag == "STR ") str = body;
    else if (tag == "OWNR") ownr = body;
    else if (tag == "VER ") ver = body;
    pos += size;
    ++sections;
  }
  if (ver.size() >= 2) info.version = u16(ver, 0);
  if (ownr.size() >= 8)
    for (int i = 0; i < 8; ++i)
      if (static_cast<unsigned char>(ownr[static_cast<size_t>(i)]) == 6) ++info.players;
  // SPRP holds two 1-based string numbers (0 = none): name, description.
  auto lookup = [&](size_t at) -> std::string {
    if (sprp.size() < at + 2 || str.size() < 2) return {};
    const uint16_t index = u16(sprp, at);
    const uint16_t count = u16(str, 0);
    if (index < 1 || index > count || 2u + 2u * index > str.size()) return {};
    const uint16_t off = u16(str, 2 * index);
    if (off >= str.size()) return {};
    const size_t end = str.find('\0', off);
    return mapString(str.substr(off, (end == std::string::npos ? str.size() : end) - off));
  };
  info.name = lookup(0);
  info.description = lookup(2);
  info.valid = info.version != 0 || !info.name.empty() || info.players > 0;
  return info;
}

std::string mapFileName(const ChkInfo& info, const std::string& fallbackName) {
  std::string name = info.name.empty() ? fallbackName : info.name;
  // ASCII only: BWAPI reads the map path from bwapi.ini with the old ANSI
  // functions, so other characters wouldn't survive the trip.
  std::string clean;
  const std::u16string wide = utf8ToUtf16(name);
  for (char16_t ch : wide) {
    if (ch >= 0x80) {
      // Common accented letters to their plain form, the rest dropped.
      static const char16_t from[] = u"\u00e0\u00e1\u00e2\u00e4\u00e8\u00e9\u00ea\u00eb\u00ec\u00ed\u00ee\u00ef\u00f2\u00f3\u00f4\u00f6\u00f9\u00fa\u00fb\u00fc\u00e7\u00f1";
      static const char to[] = "aaaaeeeeiiiioooouuuucn";
      for (size_t i = 0; from[i]; ++i)
        if (ch == from[i]) clean.push_back(to[i]);
      continue;
    }
    const char c = static_cast<char>(ch);
    if (ch < 0x20 || std::strchr("\\/:*?\"<>|", c)) clean.push_back('-');
    else clean.push_back(c);
  }
  clean = trim(clean);
  while (!clean.empty() && (clean.back() == '.' || clean.back() == ' ')) clean.pop_back();  // Windows rule
  if (clean.size() > 70) clean = sanitizeForSpeech(clean, 70);  // cuts on a character boundary
  if (clean.empty()) clean = fallbackName;
  std::string out;
  if (info.players >= 1 && info.players <= 8) out = "(" + std::to_string(info.players) + ")";
  out += clean;
  out += info.broodWar() ? ".scx" : ".scm";
  return out;
}

} // namespace bc
