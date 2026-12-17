// SPDX-License-Identifier: MIT
#include "Names.h"

#include "Text.h"

namespace bc {

std::string prettyTypeName(const std::string& bwapiName) {
  std::string s = bwapiName;
  bool hero = false;
  if (startsWith(s, "Hero_")) {
    hero = true;
    s.erase(0, 5);
  }
  static const char* prefixes[] = {"Terran_", "Protoss_", "Zerg_",    "Resource_", "Critter_",
                                   "Special_", "Spell_",  "Powerup_", "Neutral_"};
  for (const char* p : prefixes) {
    if (startsWith(s, p)) {
      s.erase(0, std::char_traits<char>::length(p));
      break;
    }
  }
  for (auto& c : s)
    if (c == '_') c = ' ';
  s = trim(s);
  if (s.empty()) s = bwapiName;
  if (hero) s += " (hero)";
  return s;
}

} // namespace bc
