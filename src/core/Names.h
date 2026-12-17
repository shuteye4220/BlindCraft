// BlindCraft - readable names for BWAPI type identifiers.
// SPDX-License-Identifier: MIT
#pragma once

#include <string>

namespace bc {

// Turns a BWAPI identifier such as "Terran_Siege_Tank_Tank_Mode" or
// "Zerg_Queens_Nest" into "Siege Tank Tank Mode" / "Queens Nest".
// Race and category prefixes (Terran_, Protoss_, Zerg_, Resource_, Critter_,
// Special_, Spell_, Powerup_, Neutral_) are dropped; "Hero_" becomes a
// trailing " (hero)". Used when no translation exists, so every unit in the
// game has a sensible spoken name.
std::string prettyTypeName(const std::string& bwapiName);

} // namespace bc
