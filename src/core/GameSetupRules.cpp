// SPDX-License-Identifier: MIT
#include "GameSetupRules.h"

#include <algorithm>
#include <iterator>

namespace bc::GameSetupRules {
namespace {

// StarCraft 1.16.1 exposes MELEE, FREE_FOR_ALL, and USE_MAP_SETTINGS in single
// player (GLUE_CREATE); ONE_ON_ONE, TOP_VS_BOTTOM, and TEAM_MELEE exist only
// in multiplayer (GLUE_CREATE_MULTI).
struct TypeRule {
  std::string_view id;
  bool hostOnly = false;
  bool hasExtra = false;
};

constexpr TypeRule kTypes[] = {{"MELEE"}, {"FREE_FOR_ALL"}, {"ONE_ON_ONE", true},
                               {"USE_MAP_SETTINGS"}, {"TOP_VS_BOTTOM", true, true},
                               {"TEAM_MELEE", true, true}};

bool allowed(Mode mode, const TypeRule& rule) { return mode == Mode::Host || !rule.hostOnly; }

}  // namespace

std::vector<std::string_view> allowedTypes(Mode mode) {
  std::vector<std::string_view> ids;
  for (const auto& rule : kTypes)
    if (allowed(mode, rule)) ids.push_back(rule.id);
  return ids;
}

Result normalize(Mode mode, std::string_view gameType, std::string_view gameTypeExtra,
                 std::string_view validatedExtra) {
  const auto* rule = std::find_if(kTypes, kTypes + std::size(kTypes), [&](const TypeRule& candidate) {
    return candidate.id == gameType && allowed(mode, candidate);
  });
  const bool typeCorrected = rule == kTypes + std::size(kTypes);
  const bool keepExtra = !typeCorrected && mode == Mode::Host && rule->hasExtra && gameTypeExtra == validatedExtra;
  return {std::string(typeCorrected ? kTypes[0].id : gameType),
          keepExtra ? std::string(gameTypeExtra) : std::string(), typeCorrected,
          !keepExtra && !gameTypeExtra.empty()};
}

}  // namespace bc::GameSetupRules
