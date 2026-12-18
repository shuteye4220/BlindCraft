// SPDX-License-Identifier: MIT
//
// The map cursor. It is BlindCraft's own focus point, separate from the
// mouse; by default the StarCraft camera follows it so the game's own
// positional sounds come from around the cursor.
#include <algorithm>
#include <climits>

#include "../core/Direction.h"
#include "../core/Sonify.h"
#include "Session.h"

using namespace BWAPI;

namespace bc {

float Session::panOf(TilePosition p) const {
  if (mapW_ <= 1) return 0.0f;
  return static_cast<float>(p.x) / static_cast<float>(mapW_ - 1) * 2.0f - 1.0f;
}

float Session::panRelative(TilePosition p) const { return panFor(cursor_.x, p.x, 20); }

void Session::followCamera() {
  if (!ctx_.config.getBool("camera_follows_cursor", true)) return;
  // The playfield is 640x400 pixels above the console at 640x480.
  int x = cursor_.x * 32 + 16 - 320;
  int y = cursor_.y * 32 + 16 - 200;
  x = std::max(0, std::min(x, mapW_ * 32 - 640));
  y = std::max(0, std::min(y, mapH_ * 32 - 400));
  Broodwar->setScreenPosition(x, y);
}

void Session::setCursor(TilePosition p, bool speak, bool sound) {
  const Terrain before = d_.terrain(cursor_);
  p.x = std::max(0, std::min(p.x, mapW_ - 1));
  p.y = std::max(0, std::min(p.y, mapH_ - 1));
  cursor_ = p;
  stackIndex_ = 0;
  followCamera();
  const Terrain now = d_.terrain(cursor_);
  if (sound) {
    ctx_.audio.cursorStep(now, rowToHz(cursor_.y, mapH_), panOf(cursor_));
    auto units = d_.unitsOnTile(cursor_);
    if (!units.empty()) ctx_.audio.objectHere(d_.kindOf(units.front()), panOf(cursor_));
    if (Broodwar->self() && !Broodwar->isReplay()) buildChime(cursor_);
  }
  if (speak) speakTile(now != before);
}

void Session::moveCursor(int dx, int dy, int step) {
  TilePosition target(cursor_.x + dx * step, cursor_.y + dy * step);
  const bool clamped = target.x < 0 || target.y < 0 || target.x >= mapW_ || target.y >= mapH_;
  if (clamped && ((dx < 0 && cursor_.x == 0) || (dx > 0 && cursor_.x == mapW_ - 1) ||
                  (dy < 0 && cursor_.y == 0) || (dy > 0 && cursor_.y == mapH_ - 1))) {
    ctx_.audio.edge(panOf(cursor_));
    ctx_.say("MAP_EDGE");
    return;
  }
  setCursor(target, true, true);
}

void Session::speakTile(bool terrainChanged) {
  auto units = d_.unitsOnTile(cursor_);
  std::string text;
  if (!units.empty()) {
    text = d_.name(units.front()->getType());
    if (d_.kindOf(units.front()) == ObjectKind::Enemy) text = ctx_.t("ENEMY_PREFIX", {text});
    if (units.size() > 1) text += ", " + ctx_.t("AND_MORE", {arg(static_cast<int>(units.size() - 1))});
    if (terrainChanged) text += ", " + d_.terrainName(cursor_);
  } else if (terrainChanged || ctx_.config.getBool("speak_empty_tiles", false)) {
    text = d_.terrainName(cursor_);
  }
  if (ctx_.config.getBool("build_layer", true) && Broodwar->self() && !Broodwar->isReplay()) {
    const std::string w = buildWord(cursor_);
    if (!w.empty()) text += (text.empty() ? "" : ", ") + w;
  }
  if (ctx_.config.getBool("speak_coordinates", false)) {
    if (!text.empty()) text += ", ";
    text += d_.coordinates(cursor_);
  }
  if (!text.empty()) ctx_.sayText(text);
  else ctx_.speech.stop();  // a fast run of arrows should not queue stale speech
}

void Session::describeCursor(bool full) {
  auto units = d_.unitsOnTile(cursor_);
  std::string text;
  if (units.empty()) {
    text = ctx_.t("NOTHING_HERE");
  } else {
    for (size_t i = 0; i < units.size() && i < 6; ++i) {
      if (i) text += ". ";
      text += d_.unitLine(units[i], false);
    }
    if (units.size() > 6) text += ". " + ctx_.t("AND_MORE", {arg(static_cast<int>(units.size() - 6))});
  }
  if (full) {
    text += ". " + d_.terrainName(cursor_);
    if (Broodwar->isExplored(cursor_)) {
      if (Broodwar->isBuildable(cursor_, true)) text += ", " + ctx_.t("BUILDABLE");
      if (Broodwar->hasCreep(cursor_)) text += ", " + ctx_.t("CREEP");
      if (Broodwar->self() && Broodwar->self()->getRace() == Races::Protoss &&
          Broodwar->hasPower(cursor_, UnitTypes::Protoss_Gateway))
        text += ", " + ctx_.t("POWERED");
      if (!Broodwar->isVisible(cursor_)) text += ", " + ctx_.t("NOT_VISIBLE");
    }
    text += ". " + d_.where(cursor_);
  }
  ctx_.sayText(text);
}

void Session::cycleUnitAtCursor(int dir) {
  auto units = d_.unitsOnTile(cursor_);
  if (units.empty()) {
    ctx_.say("NOTHING_HERE");
    return;
  }
  stackIndex_ = (stackIndex_ + (dir > 0 ? 1 : units.size() - 1)) % units.size();
  ctx_.audio.menuMove();
  ctx_.sayText(ctx_.t("STACK_POSITION", {arg(static_cast<int>(stackIndex_ + 1)),
                                        arg(static_cast<int>(units.size()))}) +
               ", " + d_.unitLine(units[stackIndex_], false));
}

Unit Session::unitAtCursor() const {
  // Sound RTS controls: the Tab target is what orders act on.
  if (target_ && target_->exists() && target_->isVisible()) return target_;
  auto units = d_.unitsOnTile(cursor_);
  if (units.empty()) return nullptr;
  return units[stackIndex_ < units.size() ? stackIndex_ : 0];
}

bool Session::matchesFilter(Unit u, Filter f) const {
  Player me = Broodwar->self();
  const UnitType t = u->getType();
  switch (f) {
    case Filter::OwnBuildings: return u->getPlayer() == me && t.isBuilding();
    case Filter::OwnUnits:
      return u->getPlayer() == me && !t.isBuilding() && t != UnitTypes::Zerg_Larva &&
             t != UnitTypes::Zerg_Egg && !ignoredType(t);
    case Filter::Enemies: return me && u->getPlayer() && u->getPlayer()->isEnemy(me);
    case Filter::Resources: return t.isMineralField() || t == UnitTypes::Resource_Vespene_Geyser || t.isRefinery();
    case Filter::IdleWorkers:
      return u->getPlayer() == me && t.isWorker() && u->isCompleted() && u->isIdle();
    default: return true;
  }
}

std::vector<Unit> Session::filterUnits(Filter f) const {
  std::vector<Unit> result;
  Player me = Broodwar->self();
  const bool everyone = f == Filter::Enemies || f == Filter::Resources || !me;
  const Unitset& pool = everyone ? Broodwar->getAllUnits() : me->getUnits();
  for (Unit u : pool)
    if (u->exists() && matchesFilter(u, f)) result.push_back(u);
  return result;
}

void Session::cycleFilter() {
  filter_ = static_cast<Filter>((static_cast<int>(filter_) + 1) % static_cast<int>(Filter::Count));
  filterListIndex_ = -1;
  static const char* keys[] = {"FILTER_MAP", "FILTER_BUILDINGS", "FILTER_UNITS",
                               "FILTER_ENEMIES", "FILTER_RESOURCES", "FILTER_IDLE"};
  ctx_.audio.modeChange();
  const auto units = filterUnits(filter_);
  if (filter_ == Filter::Map) ctx_.say(keys[0]);
  else ctx_.say("FILTER_WITH_COUNT", {ctx_.t(keys[static_cast<int>(filter_)]),
                                      arg(static_cast<int>(units.size()))});
}

void Session::jumpInDirection(int dx, int dy) {
  const Filter f = filter_ == Filter::Map ? Filter::Count : filter_;  // Count = anything
  std::vector<Unit> units;
  if (f == Filter::Count) {
    for (Unit u : Broodwar->getAllUnits())
      if (u->exists() && !ignoredType(u->getType()) && u->getType() != UnitTypes::Zerg_Larva)
        units.push_back(u);
  } else {
    units = filterUnits(f);
  }
  Unit best = nullptr;
  long bestScore = LONG_MAX;
  for (Unit u : units) {
    const TilePosition p = u->getTilePosition();
    const int ax = p.x - cursor_.x, ay = p.y - cursor_.y;
    const int along = dx ? ax * dx : ay * dy;  // distance in the pressed direction
    const int across = dx ? std::abs(ay) : std::abs(ax);
    if (along <= 0 || across > along * 2) continue;  // in a 120-degree cone ahead
    const long score = static_cast<long>(along) * along + 4L * across * across;
    if (score < bestScore) {
      bestScore = score;
      best = u;
    }
  }
  if (!best) {
    ctx_.audio.edge(panOf(cursor_));
    ctx_.say("NOTHING_THAT_WAY");
    return;
  }
  setCursor(best->getTilePosition(), false, true);
  ctx_.sayText(d_.unitLine(best, true));
}

void Session::cycleFilterList(int dir) {
  const Filter f = filter_ == Filter::Map ? Filter::OwnBuildings : filter_;
  auto units = filterUnits(f);
  if (units.empty()) {
    ctx_.say("NOTHING_IN_FILTER");
    return;
  }
  // Nearest to home first, a stable order that doesn't depend on the cursor.
  const TilePosition home = d_.home();
  std::sort(units.begin(), units.end(), [&](Unit a, Unit b) {
    const TilePosition pa = a->getTilePosition(), pb = b->getTilePosition();
    const long da = static_cast<long>(pa.x - home.x) * (pa.x - home.x) + static_cast<long>(pa.y - home.y) * (pa.y - home.y);
    const long db = static_cast<long>(pb.x - home.x) * (pb.x - home.x) + static_cast<long>(pb.y - home.y) * (pb.y - home.y);
    return da != db ? da < db : a->getID() < b->getID();
  });
  const int n = static_cast<int>(units.size());
  filterListIndex_ = filterListIndex_ < 0 ? (dir > 0 ? 0 : n - 1) : ((filterListIndex_ + dir) % n + n) % n;
  Unit u = units[static_cast<size_t>(filterListIndex_)];
  setCursor(u->getTilePosition(), false, true);
  ctx_.sayText(ctx_.t("LIST_POSITION", {arg(filterListIndex_ + 1), arg(n)}) + ", " + d_.unitLine(u, true));
}

} // namespace bc
