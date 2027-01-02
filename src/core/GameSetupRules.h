// BlindCraft - portable game-type compatibility rules for GameSetup and BWAPI.
// SPDX-License-Identifier: MIT
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace bc::GameSetupRules {

// The two launcher modes that configure StarCraft's game type via BWAPI.
enum class Mode { Custom, Host };

// Normalized BWAPI values and flags telling whether original inputs had to be
// corrected so callers can inform the user and log the adjustment.
struct Result {
  std::string gameType;
  std::string gameTypeExtra;
  bool typeCorrected = false;
  bool extraCorrected = false;
};

// BWAPI identifiers in menu order, with MELEE first as the safe default.
std::vector<std::string_view> allowedTypes(Mode mode);

// Reject unavailable values: BWAPI's AutoMenuManager retries unavailable
// selections in GLUE_CREATE / GLUE_CREATE_MULTI forever instead of moving on.
// A Host extra is kept only when it matches an option the caller verified for
// this type and map; otherwise BWAPI uses StarCraft's default for the map.
Result normalize(Mode mode, std::string_view gameType, std::string_view gameTypeExtra,
                 std::string_view validatedExtra = {});

}  // namespace bc::GameSetupRules
