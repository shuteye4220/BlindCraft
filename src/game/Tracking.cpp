// SPDX-License-Identifier: MIT
//
// Unit numbers ("Zealot 3") and following build orders through, so the
// player hears when a building starts or why a worker gave up.
#include <algorithm>

#include "../core/Direction.h"
#include "Session.h"

using namespace BWAPI;

namespace bc {

namespace {
bool unnumbered(UnitType t) {
  return t == UnitTypes::Zerg_Larva || t == UnitTypes::Zerg_Egg || t == UnitTypes::Zerg_Lurker_Egg ||
         t == UnitTypes::Zerg_Cocoon || t == UnitTypes::Protoss_Interceptor || t == UnitTypes::Protoss_Scarab ||
         t == UnitTypes::Terran_Vulture_Spider_Mine || t == UnitTypes::Terran_Nuclear_Missile || t.isSpell();
}
}  // namespace

// Types that are one unit in different modes share their numbers.
int Session::numberFamily(UnitType t) {
  if (t == UnitTypes::Terran_Siege_Tank_Siege_Mode) return UnitTypes::Terran_Siege_Tank_Tank_Mode.getID();
  return t.getID();
}

void Session::assignNumbers() {
  Player me = Broodwar->self();
  if (!me) return;
  // Forget units that died or changed hands.
  for (auto it = unitNum_.begin(); it != unitNum_.end();) {
    Unit u = Broodwar->getUnit(it->first);
    if (!u || !u->exists() || u->getPlayer() != me) {
      usedNums_[unitFamily_[it->first]].erase(it->second);
      unitFamily_.erase(it->first);
      it = unitNum_.erase(it);
    } else {
      ++it;
    }
  }
  // Number new units in the order they were made (BWAPI ids grow).
  std::vector<Unit> own(me->getUnits().begin(), me->getUnits().end());
  std::sort(own.begin(), own.end(), [](Unit a, Unit b) { return a->getID() < b->getID(); });
  for (Unit u : own) unitNumber(u);
}

int Session::unitNumber(Unit u) {
  if (!u || u->getPlayer() != Broodwar->self() || unnumbered(u->getType())) return 0;
  const int id = u->getID(), fam = numberFamily(u->getType());
  auto it = unitNum_.find(id);
  if (it != unitNum_.end()) {
    if (unitFamily_[id] == fam) return it->second;
    // Morphed (Hydralisk into Lurker, Drone into a building): a new number.
    usedNums_[unitFamily_[id]].erase(it->second);
    unitNum_.erase(it);
  }
  auto& used = usedNums_[fam];
  int n = 1;
  while (used.count(n)) ++n;
  used.insert(n);
  unitNum_[id] = n;
  unitFamily_[id] = fam;
  return n;
}

std::string Session::unitName(Unit u) {
  const int n = unitNumber(u);
  return n > 0 ? d_.name(u->getType()) + " " + std::to_string(n) : d_.name(u->getType());
}

// --------------------------------------------------------------- building

void Session::trackBuild(Unit worker, UnitType type, TilePosition spot) {
  buildJobs_.erase(std::remove_if(buildJobs_.begin(), buildJobs_.end(),
                                  [&](const BuildJob& j) { return j.worker == worker->getID(); }),
                   buildJobs_.end());
  if (buildJobs_.size() >= 50) buildJobs_.erase(buildJobs_.begin());
  buildJobs_.push_back({worker->getID(), type, spot, ctx_.nowMs, unitName(worker)});
}

bool Session::hasBuildJob(int workerId) const {
  return std::any_of(buildJobs_.begin(), buildJobs_.end(), [&](const BuildJob& j) { return j.worker == workerId; });
}

// A building of ours appeared (or a Drone became one): if a tracked order
// asked for it, say so by name and place.
bool Session::buildStarted(Unit b) {
  if (!b || b->getPlayer() != Broodwar->self()) return false;
  const TilePosition p = b->getTilePosition();
  for (auto it = buildJobs_.begin(); it != buildJobs_.end(); ++it) {
    const bool same = it->type == b->getType() &&
                      (it->worker == b->getID() || p.getApproxDistance(it->spot) <= 2);
    if (!same) continue;
    const int s = squareSize();
    ctx_.announce("BUILD_STARTED_BY", {d_.name(it->type), squareName(p.x / s, p.y / s), it->who});
    buildJobs_.erase(it);
    return true;
  }
  return false;
}

// Once a second: a builder that stopped heading to its spot without
// starting gave up; say why as best we can.
void Session::checkBuildJobs() {
  Player me = Broodwar->self();
  if (!me) return;
  const int s = squareSize();
  for (auto it = buildJobs_.begin(); it != buildJobs_.end();) {
    const BuildJob& j = *it;
    const std::string where = squareName(j.spot.x / s, j.spot.y / s);
    Unit w = Broodwar->getUnit(j.worker);
    if (!w || !w->exists() || w->getPlayer() != me) {
      ctx_.announce("BUILD_WORKER_LOST", {j.who, d_.name(j.type), where});
      it = buildJobs_.erase(it);
      continue;
    }
    if (w->getType() == j.type) {  // a Drone that has become the building
      ++it;
      continue;
    }
    const bool stillGoing = w->getBuildType() == j.type || w->getOrder() == Orders::PlaceBuilding ||
                            w->getOrder() == Orders::CreateProtossBuilding || w->isConstructing();
    if (stillGoing && ctx_.nowMs - j.sinceMs < 120000) {
      ++it;
      continue;
    }
    std::string why;
    if (me->minerals() < j.type.mineralPrice()) why = ctx_.t("GAVE_UP_MINERALS");
    else if (me->gas() < j.type.gasPrice()) why = ctx_.t("GAVE_UP_GAS");
    else if (!Broodwar->canBuildHere(j.spot, j.type, w)) why = ctx_.t("GAVE_UP_BLOCKED");
    else why = ctx_.t("GAVE_UP_OTHER");
    ctx_.audio.error();
    ctx_.announce("BUILD_GAVE_UP", {j.who, d_.name(j.type), where, why});
    it = buildJobs_.erase(it);
  }
}

// Ctrl+Shift+E: what your workers are doing.
void Session::workerReport() {
  Player me = Broodwar->self();
  if (!me) return;
  int minerals = 0, gas = 0;
  std::vector<std::string> others;
  std::vector<Unit> workers;
  for (Unit u : me->getUnits())
    if (u->getType().isWorker() && u->isCompleted()) workers.push_back(u);
  std::sort(workers.begin(), workers.end(), [this](Unit a, Unit b) { return unitNumber(a) < unitNumber(b); });
  const int s = squareSize();
  for (Unit w : workers) {
    if (w->isGatheringMinerals()) {
      ++minerals;
      continue;
    }
    if (w->isGatheringGas()) {
      ++gas;
      continue;
    }
    const TilePosition p = w->getTilePosition();
    const std::string at = squareName(p.x / s, p.y / s);
    std::string doing;
    if (w->isConstructing() || w->getBuildType() != UnitTypes::None)
      doing = ctx_.t("WR_BUILDING", {d_.name(w->getBuildType() != UnitTypes::None ? w->getBuildType() : UnitTypes::None)});
    else if (w->isIdle()) doing = ctx_.t("WR_IDLE");
    else if (w->isAttacking()) doing = ctx_.t("WR_FIGHTING");
    else if (w->isMoving()) doing = ctx_.t("WR_MOVING");
    else doing = ctx_.t("WR_BUSY");
    if (manual_.count(w->getID())) doing += ", " + ctx_.t("WR_YOURS");
    others.push_back(unitName(w) + " " + doing + " " + ctx_.t("WR_AT", {at}));
  }
  std::string text = ctx_.t("WORKER_REPORT", {arg(static_cast<int>(workers.size())), arg(minerals), arg(gas)});
  for (const auto& o : others) text += ". " + o;
  ctx_.sayText(text);
}

// Once a second: say when one of your transports or Bunkers fills up or
// empties, so loading and unloading are heard as they happen.
void Session::checkTransports() {
  Player me = Broodwar->self();
  if (!me) return;
  std::map<int, int> now;
  for (Unit t : me->getUnits()) {
    if (!t->isCompleted() || t->getType().spaceProvided() == 0) continue;
    const int n = static_cast<int>(t->getLoadedUnits().size());
    now[t->getID()] = n;
    auto it = carried_.find(t->getID());
    const int before = it == carried_.end() ? 0 : it->second;
    if (n == before) continue;
    if (n == 0) ctx_.announce("TRANSPORT_EMPTY", {unitName(t)});
    else ctx_.announce("TRANSPORT_CARRYING", {unitName(t), arg(n)});
  }
  carried_ = std::move(now);
}

void Session::trackMove(const std::vector<Unit>& units, const std::vector<Position>& spots, const std::string& where) {
  // A new order for a unit replaces the one it had.
  for (auto& j : moveJobs_)
    j.units.erase(std::remove_if(j.units.begin(), j.units.end(),
                                 [&](const std::pair<int, Position>& e) {
                                   return std::any_of(units.begin(), units.end(), [&](Unit u) { return u->getID() == e.first; });
                                 }),
                  j.units.end());
  moveJobs_.erase(std::remove_if(moveJobs_.begin(), moveJobs_.end(), [](const MoveJob& j) { return j.units.empty(); }),
                  moveJobs_.end());
  if (moveJobs_.size() >= 20) moveJobs_.erase(moveJobs_.begin());
  MoveJob job;
  job.where = where;
  job.sinceMs = ctx_.nowMs;
  for (size_t i = 0; i < units.size() && i < spots.size(); ++i) job.units.push_back({units[i]->getID(), spots[i]});
  moveJobs_.push_back(std::move(job));
}

// Once a second: when everyone in a move order has stopped (or after a
// minute), say who got there and who stopped short, where, and why.
void Session::checkMoveJobs() {
  for (auto it = moveJobs_.begin(); it != moveJobs_.end();) {
    int arrived = 0, lost = 0, going = 0;
    std::vector<std::string> shortOf, busy;
    for (const auto& e : it->units) {
      Unit u = Broodwar->getUnit(e.first);
      if (!u || !u->exists() || u->getPlayer() != Broodwar->self()) {
        ++lost;
        continue;
      }
      const int d = u->getPosition().getApproxDistance(e.second);
      if (d <= 80) {
        ++arrived;
        continue;
      }
      const bool stopped = u->isIdle() || u->isHoldingPosition() || (!u->isMoving() && !u->isAttacking());
      if (!stopped) {
        ++going;
        if (u->isAttacking() || u->isUnderAttack()) busy.push_back(unitName(u));
        continue;
      }
      const Bearing b = bearing(e.second.x / 32, e.second.y / 32, u->getTilePosition().x, u->getTilePosition().y, 1);
      shortOf.push_back(ctx_.t("MOVE_SHORT_ONE", {unitName(u), arg(b.distance), ctx_.t(compassKey(b.dir))}));
    }
    const bool timeUp = ctx_.nowMs - it->sinceMs > 60000;
    if (going > 0 && !timeUp) {
      ++it;
      continue;
    }
    const int total = static_cast<int>(it->units.size());
    if (shortOf.empty() && going == 0) {
      // Everyone made it: a short confirmation, unless it's a single unit.
      if (total > 1 && arrived > 0) ctx_.announce("MOVE_ALL_ARRIVED", {arg(arrived), it->where});
    } else {
      std::string text = ctx_.t("MOVE_SOME_ARRIVED", {arg(arrived), arg(total), it->where});
      size_t listed = 0;
      for (const auto& sh : shortOf)
        if (listed++ < 5) text += " " + sh + ".";
      if (shortOf.size() > 5) text += " " + ctx_.t("OTHERS", {arg(static_cast<int>(shortOf.size() - 5))}) + ".";
      if (!shortOf.empty()) text += " " + ctx_.t("MOVE_WHY_SHORT");
      if (going > 0) text += " " + ctx_.t(busy.empty() ? "MOVE_STILL_GOING" : "MOVE_STILL_FIGHTING", {arg(going)});
      if (lost > 0) text += " " + ctx_.t("MOVE_LOST", {arg(lost)});
      ctx_.announce("RAW_TEXT", {text});
    }
    it = moveJobs_.erase(it);
  }
}

// Once a second. StarCraft keeps showing what you've seen under the fog of
// war: mineral fields and geysers on explored ground (as last seen), and
// enemy buildings where they stood, until you look again.
void Session::updateFogMemory() {
  Player me = Broodwar->self();
  if (!me) return;
  // What can be seen now replaces the memory of it.
  for (Unit u : Broodwar->getAllUnits()) {
    if (!u->exists() || !u->isVisible()) continue;
    const UnitType t = u->getType();
    const bool res = t.isMineralField() || t == UnitTypes::Resource_Vespene_Geyser;
    const bool enemyBuilding = t.isBuilding() && u->getPlayer() && me->isEnemy(u->getPlayer());
    if (!res && !enemyBuilding) continue;
    remembered_[u->getID()] = {t, u->getTilePosition(), u->getResources(), enemyBuilding};
  }
  // Resources on explored ground are known even before a unit looks at them
  // closely (StarCraft draws them once the ground is explored).
  for (const auto* list : {&Broodwar->getStaticMinerals(), &Broodwar->getStaticGeysers()})
    for (Unit u : *list) {
      if (remembered_.count(u->getID())) continue;
      const TilePosition p = u->getInitialTilePosition();
      if (Broodwar->isExplored(p)) remembered_[u->getID()] = {u->getInitialType(), p, u->getInitialResources(), false};
    }
  // Looked again and it's gone (mined out, destroyed, lifted off): forget it.
  for (auto it = remembered_.begin(); it != remembered_.end();) {
    Unit u = Broodwar->getUnit(it->first);
    const bool seenNow = u && u->exists() && u->isVisible();
    if (!seenNow && Broodwar->isVisible(it->second.tile)) it = remembered_.erase(it);
    else ++it;
  }
  if (remembered_.size() > 5000) remembered_.clear();
}

std::vector<Session::Remembered> Session::rememberedOnSquare(int sx, int sy) const {
  std::vector<Remembered> out;
  const int s = squareSize();
  for (const auto& e : remembered_) {
    Unit u = Broodwar->getUnit(e.first);
    if (u && u->exists() && u->isVisible()) continue;  // seen now: described as it is
    const Remembered& r = e.second;
    const int cx = r.tile.x + r.type.tileWidth() / 2, cy = r.tile.y + r.type.tileHeight() / 2;
    if (cx / s == sx && cy / s == sy) out.push_back(r);
  }
  return out;
}

} // namespace bc
