// BlindCraft - turning game state into words.
// SPDX-License-Identifier: MIT
#pragma once

#include <BWAPI.h>

#include <functional>
#include <string>
#include <vector>

#include "../audio/Audio.h"
#include "Context.h"

namespace bc {

class Describer {
 public:
  // Set by the session: a unit\'s fixed number ("Zealot 3"), 0 if none.
  std::function<int(BWAPI::Unit)> numberOf;
  explicit Describer(Context& ctx) : ctx_(ctx) {}

  std::string name(BWAPI::UnitType t) const;
  std::string name(BWAPI::TechType t) const;
  std::string name(BWAPI::UpgradeType t) const;
  std::string name(BWAPI::Race r) const;
  // "3 Marines" (English plural rules only when the language asks for them).
  std::string counted(BWAPI::UnitType t, int count) const;
  std::string counted(const std::string& singular, int count) const;

  std::string cost(int minerals, int gas, int supplyHalves) const;
  std::string cost(BWAPI::UnitType t) const;
  std::string health(BWAPI::Unit u) const;   // "45 of 60 HP, 20 shields"
  std::string status(BWAPI::Unit u) const;
  std::string baseStatus(BWAPI::Unit u) const;  // status without what a transport holds
  // "gathering minerals"
  // "Marine, 40 of 40 HP, attacking, 3 tiles north of your base"
  std::string unitLine(BWAPI::Unit u, bool withPlace = true) const;
  // The same without the name: "40 of 40 HP, attacking, ..."
  std::string unitDetails(BWAPI::Unit u, bool withPlace = true) const;

  // "at your base" / "12 tiles north-east of your base" (+ coordinates when
  // speak_coordinates is on).
  std::string where(BWAPI::TilePosition p) const;
  std::string coordinates(BWAPI::TilePosition p) const;

  Terrain terrain(BWAPI::TilePosition p) const;
  std::string terrainName(BWAPI::TilePosition p) const;

  ObjectKind kindOf(BWAPI::Unit u) const;

  // Error from the last failed command, in words.
  std::string lastError() const;

  // Units on a tile, most important first: enemies, own, allies, others.
  std::vector<BWAPI::Unit> unitsOnTile(BWAPI::TilePosition p) const;

  BWAPI::TilePosition home() const;  // our start location

 private:
  Context& ctx_;
};

} // namespace bc
