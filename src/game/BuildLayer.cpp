// SPDX-License-Identifier: MIT
//
// The building layer: where your race can build. Protoss buildings need a
// pylon's power (except the Nexus, Pylon and Assimilator), Zerg buildings
// need creep (except the Hatchery and Extractor), and Terran ones can't go
// on creep. StarCraft shows this with colours; BlindCraft says it and plays
// a soft chime on tiles where you can build.
#include <algorithm>
#include <climits>

#include "../platform/Win.h"
#include "Session.h"

using namespace BWAPI;

namespace bc {

Race Session::buildRace() const {
  const UnitType b = chosenBuilding();
  if (b != UnitTypes::None) return b.getRace();
  for (Unit u : selection_)
    if (u->exists() && u->getType().isWorker()) return u->getType().getRace();
  Player me = Broodwar->self();
  return me ? me->getRace() : Races::None;
}

Session::BuildHere Session::buildHere(TilePosition p) const {
  if (!p.isValid() || !Broodwar->isExplored(p)) return BuildHere::Unexplored;
  if (!Broodwar->isBuildable(p, true)) return BuildHere::Blocked;
  const Race race = buildRace();
  const bool creep = Broodwar->hasCreep(p);
  if (race == Races::Zerg) return creep ? BuildHere::Yes : BuildHere::NeedsCreep;
  if (race == Races::Protoss)
    return Broodwar->hasPowerPrecise(p.x * 32 + 16, p.y * 32 + 16) ? BuildHere::Yes : BuildHere::NeedsPower;
  return creep ? BuildHere::OnCreep : BuildHere::Yes;
}

std::string Session::buildWord(TilePosition p) {
  const BuildHere now = buildHere(p);
  if (now == lastBuildHere_ || now == BuildHere::Unexplored) {
    lastBuildHere_ = now;
    return {};
  }
  lastBuildHere_ = now;
  switch (now) {
    case BuildHere::Yes: {
      const Race r = buildRace();
      return ctx_.t(r == Races::Zerg ? "BUILD_CREEP" : r == Races::Protoss ? "BUILD_POWERED" : "BUILD_CAN");
    }
    case BuildHere::NeedsPower: return ctx_.t("BUILD_NO_POWER");
    case BuildHere::NeedsCreep: return ctx_.t("BUILD_NO_CREEP");
    case BuildHere::OnCreep: return ctx_.t("BUILD_ON_CREEP");
    case BuildHere::Blocked: return ctx_.t("BUILD_CANT");
    default: return {};
  }
}

void Session::buildChime(TilePosition p) {
  if (ctx_.config.getBool("build_layer", true) && buildHere(p) == BuildHere::Yes) ctx_.audio.buildable(panOf(p));
}

int Session::readyTilesInSquare(int sx, int sy) const {
  const int s = squareSize();
  int n = 0;
  for (int y = sy * s; y < std::min((sy + 1) * s, mapH_); ++y)
    for (int x = sx * s; x < std::min((sx + 1) * s, mapW_); ++x)
      if (buildHere(TilePosition(x, y)) == BuildHere::Yes) ++n;
  return n;
}

// The building whose "Build ..." order A last chose, if any.
UnitType Session::chosenBuilding() const {
  if (orderKey_.empty()) return UnitTypes::None;
  for (UnitType t : UnitTypes::allUnitTypes()) {
    if (!t.isBuilding() || !t.whatBuilds().first.isWorker() || t.isAddon()) continue;
    if (ctx_.t("BUILD_ORDER", {d_.name(t)}) == orderKey_) return t;
  }
  return UnitTypes::None;
}

TilePosition Session::fitOnSquare(UnitType type, int sx, int sy, std::string* why, Unit builder) const {
  const int s = squareSize();
  const int x0 = sx * s, y0 = sy * s;
  const int x1 = std::min(x0 + s, mapW_), y1 = std::min(y0 + s, mapH_);
  // Refineries go on geysers; anything else tries every top-left corner on
  // the square, nearest the centre first.
  if (type.isRefinery()) {
    for (Unit g : Broodwar->getGeysers()) {
      const TilePosition p = g->getTilePosition();
      if (p.x >= x0 && p.x < x1 && p.y >= y0 && p.y < y1 && Broodwar->canBuildHere(p, type, builder)) return p;
    }
    if (why) *why = ctx_.t("BUILD_NEEDS_GEYSER");
    return TilePositions::Invalid;
  }
  const TilePosition centre(x0 + s / 2 - type.tileWidth() / 2, y0 + s / 2 - type.tileHeight() / 2);
  std::vector<TilePosition> spots;
  for (int y = y0; y + type.tileHeight() <= y1; ++y)
    for (int x = x0; x + type.tileWidth() <= x1; ++x) spots.push_back(TilePosition(x, y));
  std::sort(spots.begin(), spots.end(), [&](TilePosition a, TilePosition b) {
    return a.getApproxDistance(centre) < b.getApproxDistance(centre);
  });
  // Cheap ground checks first (every footprint tile buildable, and powered
  // or on creep when needed); canBuildHere also scans units, so it only
  // runs on spots that pass.
  auto groundOk = [&](TilePosition p) {
    for (int y = p.y; y < p.y + type.tileHeight(); ++y)
      for (int x = p.x; x < p.x + type.tileWidth(); ++x) {
        const TilePosition t(x, y);
        if (!Broodwar->isBuildable(t, true)) return false;
        if (type.requiresCreep() && !Broodwar->hasCreep(t)) return false;
      }
    return !type.requiresPsi() || Broodwar->hasPower(p, type);
  };
  for (TilePosition p : spots)
    if (groundOk(p) && Broodwar->canBuildHere(p, type, builder)) return p;
  if (why) {
    // Why not: say the thing the player can do something about.
    bool power = false, creep = false, ground = false;
    for (int y = y0; y < y1; ++y)
      for (int x = x0; x < x1; ++x) {
        const TilePosition p(x, y);
        if (!Broodwar->isBuildable(p, true)) continue;
        ground = true;
        if (Broodwar->hasPowerPrecise(x * 32 + 16, y * 32 + 16)) power = true;
        if (Broodwar->hasCreep(p)) creep = true;
      }
    if (!Broodwar->isExplored(squareCentre(sx, sy))) *why = ctx_.t("BUILD_UNEXPLORED");
    else if (!ground) *why = ctx_.t("BUILD_NO_GROUND");
    else if (type.requiresPsi() && !power) *why = ctx_.t("BUILD_NEEDS_POWER");
    else if (type.requiresCreep() && !creep) *why = ctx_.t("BUILD_NEEDS_CREEP");
    else if (type.getRace() == Races::Terran && creep && !type.requiresCreep()) *why = ctx_.t("BUILD_CREEP_IN_WAY");
    else *why = ctx_.t("BUILD_NO_ROOM");
  }
  return TilePositions::Invalid;
}

// For square summaries: "powered ground: 20 tiles", and whether the chosen
// building fits.
std::string Session::squareBuildNote(int sx, int sy) const {
  if (!ctx_.config.getBool("build_layer", true) || !Broodwar->self() || Broodwar->isReplay()) return {};
  std::string note;
  const Race race = buildRace();
  if (race == Races::Protoss || race == Races::Zerg) {
    const int n = readyTilesInSquare(sx, sy);
    if (n > 0) note = ctx_.t(race == Races::Protoss ? "SQUARE_POWERED" : "SQUARE_CREEP", {arg(n)});
  }
  const UnitType t = chosenBuilding();
  if (t != UnitTypes::None) {
    std::string why;
    const bool fits = fitOnSquare(t, sx, sy, &why).isValid();
    if (!note.empty()) note += ", ";
    note += fits ? ctx_.t("BUILD_FITS", {d_.name(t)}) : ctx_.t("BUILD_DOESNT_FIT", {d_.name(t), why});
  }
  return note;
}

// B / Shift+B: the nearest square (from yours) where the chosen building
// fits, or, with no building chosen, where your race can build at all.
void Session::findBuildSquare(int dir) {
  if (!Broodwar->self()) return;
  const UnitType t = chosenBuilding();
  std::vector<std::pair<int, int>> order;  // (distance, index)
  for (int sy = 0; sy < squaresY(); ++sy)
    for (int sx = 0; sx < squaresX(); ++sx) {
      if (sx == squareX_ && sy == squareY_ && dir != 0) continue;
      const int d = std::max(std::abs(sx - squareX_), std::abs(sy - squareY_)) * 1000 +
                    std::abs(sx - squareX_) + std::abs(sy - squareY_);
      order.push_back({d, sy * squaresX() + sx});
    }
  std::sort(order.begin(), order.end());
  if (dir < 0) {
    // Shift+B: back to your base side, i.e. search nearest your base instead.
    const TilePosition home = d_.home();
    if (home.isValid()) {
      const int hx = home.x / squareSize(), hy = home.y / squareSize();
      for (auto& o : order) {
        const int sx = o.second % squaresX(), sy = o.second / squaresX();
        o.first = std::max(std::abs(sx - hx), std::abs(sy - hy)) * 1000 + std::abs(sx - hx) + std::abs(sy - hy);
      }
      std::sort(order.begin(), order.end());
    }
  }
  int checked = 0;
  for (const auto& o : order) {
    const int sx = o.second % squaresX(), sy = o.second / squaresX();
    if (!Broodwar->isExplored(squareCentre(sx, sy))) continue;
    if (++checked > 400) break;  // a big map: stop after the nearest 400 explored squares
    const bool ok = t != UnitTypes::None ? fitOnSquare(t, sx, sy, nullptr).isValid() : readyTilesInSquare(sx, sy) >= 4;
    if (!ok) continue;
    zoom_ = false;
    setSquare(sx, sy, true);
    return;
  }
  ctx_.audio.error();
  if (t != UnitTypes::None) ctx_.say("BUILD_NOWHERE", {d_.name(t)});
  else ctx_.say("BUILD_NOWHERE_ANY");
}

// N: build status of the tile (zoomed in) or square.
void Session::speakBuildStatus() {
  const UnitType t = chosenBuilding();
  if (zoom_ || !rts_) {
    lastBuildHere_ = BuildHere::Unexplored;  // force a word
    std::string w = buildWord(cursor_);
    if (w.empty()) w = ctx_.t("BUILD_UNEXPLORED");
    if (t != UnitTypes::None) {
      const TilePosition p(cursor_.x - t.tileWidth() / 2, cursor_.y - t.tileHeight() / 2);
      w += ", " + (Broodwar->canBuildHere(p, t) ? ctx_.t("BUILD_FITS_TILE", {d_.name(t)})
                                                : ctx_.t("BUILD_DOESNT_FIT_TILE", {d_.name(t)}));
    }
    ctx_.sayText(w);
    return;
  }
  std::string note = squareBuildNote(squareX_, squareY_);
  if (note.empty()) note = ctx_.t("BUILD_NOTHING_READY");
  ctx_.sayText(squareName(squareX_, squareY_) + ", " + note);
}

} // namespace bc
