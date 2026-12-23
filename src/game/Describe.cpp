// SPDX-License-Identifier: MIT
#include "Describe.h"

#include "../core/Plural.h"

#include <algorithm>

#include "../core/Direction.h"
#include "../core/Names.h"

using namespace BWAPI;

namespace bc {

std::string Describer::name(UnitType t) const {
  const std::string id = t.getName();
  return ctx_.tr.trOr("unit." + id, prettyTypeName(id));
}

std::string Describer::name(TechType t) const {
  const std::string id = t.getName();
  return ctx_.tr.trOr("tech." + id, prettyTypeName(id));
}

std::string Describer::name(UpgradeType t) const {
  const std::string id = t.getName();
  return ctx_.tr.trOr("upgrade." + id, prettyTypeName(id));
}

std::string Describer::name(Race r) const {
  return ctx_.tr.trOr("race." + r.getName(), r.getName());
}

std::string Describer::counted(const std::string& singular, int count) const {
  if (count == 1) return singular;
  if (ctx_.tr.trOr("PLURAL_RULE", "") == "none") return ctx_.t("COUNTED", {arg(count), singular});
  std::string plural = singular;
  if (ctx_.tr.trOr("PLURAL_RULE", "") == "en" && !plural.empty()) {
    const auto ends = [&](const char* suf) {
      const std::string s(suf);
      return plural.size() >= s.size() && plural.compare(plural.size() - s.size(), s.size(), s) == 0;
    };
    if (ends("Larva")) plural += "e";
    else if (ends("s") || ends("x") || ends("sh") || ends("ch")) plural += "es";
    else if (ends(")")) {}  // "Jim Raynor (hero)" stays as it is
    else plural += "s";
  }
  return ctx_.t("COUNTED", {arg(count), plural});
}

std::string Describer::counted(UnitType t, int count) const {
  // The language's plural rule picks the form: plural.<Type> for most
  // counts, plural_few.<Type> for Polish and Russian 2-4, and the singular
  // where the language uses it (1; 21 in Russian; always in Chinese).
  const std::string rule = ctx_.tr.trOr("PLURAL_RULE", "");
  if (rule != "en") {
    if (count == 1) return name(t);
    const PluralForm f = pluralForm(rule, count);
    std::string form = name(t);
    if (f == PluralForm::Few && ctx_.tr.primary().has("plural_few." + t.getName()))
      form = ctx_.t("plural_few." + t.getName());
    else if (f != PluralForm::One && ctx_.tr.primary().has("plural." + t.getName()))
      form = ctx_.t("plural." + t.getName());
    return ctx_.t("COUNTED", {arg(count), form});
  }
  const std::string key = "plural." + t.getName();
  if (count != 1 && ctx_.tr.primary().has(key)) return ctx_.t("COUNTED", {arg(count), ctx_.t(key)});
  return counted(name(t), count);
}

std::string Describer::cost(int minerals, int gas, int supplyHalves) const {
  std::string s = ctx_.t("COST_MINERALS", {arg(minerals)});
  if (gas) s += ", " + ctx_.t("COST_GAS", {arg(gas)});
  if (supplyHalves) {
    // Supply is stored doubled so zerglings can cost half.
    std::string sup = supplyHalves % 2 ? std::to_string(supplyHalves / 2) + ".5"
                                       : std::to_string(supplyHalves / 2);
    s += ", " + ctx_.t("COST_SUPPLY", {sup});
  }
  return s;
}

std::string Describer::cost(UnitType t) const {
  return cost(t.mineralPrice(), t.gasPrice(), t.supplyRequired());
}

std::string Describer::health(Unit u) const {
  const UnitType t = u->getType();
  std::string s;
  if (t.maxHitPoints() > 0)
    s = ctx_.t("HEALTH", {arg(u->getHitPoints()), arg(t.maxHitPoints())});
  if (t.maxShields() > 0) s += ", " + ctx_.t("SHIELDS", {arg(u->getShields()), arg(t.maxShields())});
  if (t.isSpellcaster() && u->getPlayer() == Broodwar->self())
    s += ", " + ctx_.t("ENERGY", {arg(u->getEnergy())});
  if (t.isResourceContainer() && u->getResources() > 0)
    s = ctx_.t("RESOURCES_LEFT", {arg(u->getResources())});
  return s;
}

namespace {
// Space used inside a transport.
int spaceUsed(Unit t) {
  int used = 0;
  for (Unit p : t->getLoadedUnits()) used += p->getType().spaceRequired();
  return used;
}
}  // namespace

std::string Describer::status(Unit u) const {
  std::string s = baseStatus(u);
  // Transports and Bunkers of yours: what they hold and how much room is left.
  const UnitType t = u->getType();
  if (t.spaceProvided() > 0 && u->getPlayer() == Broodwar->self() && u->isCompleted()) {
    if (t == UnitTypes::Zerg_Overlord && Broodwar->self()->getUpgradeLevel(UpgradeTypes::Ventral_Sacs) == 0)
      return s;  // can't carry anything yet; the load orders say why
    const int n = static_cast<int>(u->getLoadedUnits().size());
    const int room = t.spaceProvided() - spaceUsed(u);
    const std::string c = n > 0 ? ctx_.t("STATUS_CARRYING_ROOM", {arg(n), arg(room)}) : ctx_.t("STATUS_EMPTY_ROOM", {arg(room)});
    s = s.empty() ? c : s + ", " + c;
  }
  return s;
}

std::string Describer::baseStatus(Unit u) const {
  // Inside a Bunker, Dropship, Shuttle or Overlord: say which.
  if (u->isLoaded()) {
    Unit t = u->getTransport();
    if (!t) return ctx_.t("STATUS_LOADED");
    std::string carrier = name(t->getType());
    if (numberOf && t->getPlayer() == u->getPlayer()) {
      const int n = numberOf(t);
      if (n > 0) carrier += " " + std::to_string(n);
    }
    return ctx_.t("STATUS_IN", {carrier});
  }
  if (!u->isCompleted() || u->isBeingConstructed()) {
    const int total = u->getType().buildTime();
    const int left = u->getRemainingBuildTime();
    if (total > 0) return ctx_.t("STATUS_UNDER_CONSTRUCTION", {arg(100 - left * 100 / total)});
    return ctx_.t("STATUS_UNDER_CONSTRUCTION", {"?"});
  }
  if (u->isConstructing() && u->getBuildType() != UnitTypes::None)
    return ctx_.t("STATUS_BUILDING", {name(u->getBuildType())});
  if (u->isMorphing() && u->getBuildType() != UnitTypes::None)
    return ctx_.t("STATUS_MORPHING", {name(u->getBuildType())});
  if (u->isTraining()) {
    auto q = u->getTrainingQueue();
    if (!q.empty())
      return ctx_.t("STATUS_TRAINING", {name(q.front()), arg(static_cast<int>(q.size()))});
  }
  if (u->isResearching()) return ctx_.t("STATUS_RESEARCHING", {name(u->getTech())});
  if (u->isUpgrading()) return ctx_.t("STATUS_UPGRADING", {name(u->getUpgrade())});
  if (u->isLifted()) return ctx_.t("STATUS_LIFTED");
  if (u->isSieged()) return ctx_.t("STATUS_SIEGED");
  if (u->isBurrowed()) return ctx_.t("STATUS_BURROWED");
  if (u->isGatheringMinerals()) return ctx_.t("STATUS_GATHERING_MINERALS");
  if (u->isGatheringGas()) return ctx_.t("STATUS_GATHERING_GAS");
  if (u->isCarryingMinerals() || u->isCarryingGas()) return ctx_.t("STATUS_RETURNING");
  if (u->isRepairing()) return ctx_.t("STATUS_REPAIRING");
  if (u->isAttacking()) return ctx_.t("STATUS_ATTACKING");
  if (u->isPatrolling()) return ctx_.t("STATUS_PATROLLING");
  if (u->isHoldingPosition()) return ctx_.t("STATUS_HOLDING");
  if (u->isMoving()) return ctx_.t("STATUS_MOVING");
  if (u->getType().producesLarva() && u->getPlayer() == Broodwar->self()) {
    const int n = static_cast<int>(u->getLarva().size());
    return n == 1 ? ctx_.t("STATUS_ONE_LARVA") : ctx_.t("STATUS_LARVAE", {arg(n)});
  }
  if (u->getType().isBuilding()) return {};
  if (u->isIdle()) return ctx_.t("STATUS_IDLE");
  return {};
}

std::string Describer::unitLine(Unit u, bool withPlace) const {
  std::string s = name(u->getType());
  Player p = u->getPlayer();
  if (p && p == Broodwar->self() && numberOf) {
    const int n = numberOf(u);
    if (n > 0) s += " " + std::to_string(n);
  }
  if (p && p->isEnemy(Broodwar->self())) s = ctx_.t("ENEMY_PREFIX", {s});
  else if (p && p->isAlly(Broodwar->self()) && p != Broodwar->self()) s = ctx_.t("ALLY_PREFIX", {s});
  const std::string rest = unitDetails(u, withPlace);
  return rest.empty() ? s : s + ", " + rest;
}

std::string Describer::unitDetails(Unit u, bool withPlace) const {
  std::vector<std::string> parts;
  Player p = u->getPlayer();
  const std::string h = health(u);
  if (!h.empty()) parts.push_back(h);
  if (p == Broodwar->self() || u->isVisible()) {
    const std::string st = status(u);
    if (!st.empty()) parts.push_back(st);
  }
  if (p == Broodwar->self() && u->getType().producesLarva()) {
    const int larva = static_cast<int>(u->getLarva().size());
    // Pass the UnitType directly so counted() can resolve plural.Zerg_Larva in non-English languages.
    parts.push_back(counted(UnitTypes::Zerg_Larva, larva));
  }
  if ((u->isCloaked() || u->isBurrowed()) && p != Broodwar->self()) parts.push_back(ctx_.t("HIDDEN"));
  if (withPlace) parts.push_back(where(u->getTilePosition()));
  std::string result;
  for (const auto& part : parts) {
    if (!result.empty()) result += ", ";
    result += part;
  }
  return result;
}

TilePosition Describer::home() const {
  Player me = Broodwar->self();
  return me ? me->getStartLocation() : TilePositions::Invalid;
}

std::string Describer::coordinates(TilePosition p) const {
  return ctx_.t("COORDS", {arg(p.x), arg(p.y)});
}

std::string Describer::where(TilePosition p) const {
  std::string result;
  const TilePosition base = home();
  if (base.isValid() && p.isValid()) {
    // Measure from the centre of the 4x3 main building.
    Bearing b = bearing(base.x + 2, base.y + 1, p.x, p.y, 6);
    if (b.dir == Compass::Here) result = ctx_.t("AT_YOUR_BASE");
    else result = ctx_.t("FROM_BASE", {arg(b.distance), ctx_.t(compassKey(b.dir))});
  }
  if (ctx_.config.getBool("speak_coordinates", false) || result.empty()) {
    if (!result.empty()) result += ", ";
    result += coordinates(p);
  }
  return result;
}

Terrain Describer::terrain(TilePosition p) const {
  if (!Broodwar->isExplored(p)) return Terrain::Unexplored;
  int walkable = 0;
  for (int dy = 0; dy < 4; ++dy)
    for (int dx = 0; dx < 4; ++dx)
      if (Broodwar->isWalkable(p.x * 4 + dx, p.y * 4 + dy)) ++walkable;
  if (walkable < 4) return Terrain::Unwalkable;
  return Broodwar->getGroundHeight(p) >= 2 ? Terrain::High : Terrain::Low;
}

std::string Describer::terrainName(TilePosition p) const {
  switch (terrain(p)) {
    case Terrain::Unexplored: return ctx_.t("TERRAIN_UNEXPLORED");
    case Terrain::Unwalkable: return ctx_.t("TERRAIN_BLOCKED");
    case Terrain::High:
      return Broodwar->getGroundHeight(p) >= 4 ? ctx_.t("TERRAIN_VERY_HIGH") : ctx_.t("TERRAIN_HIGH");
    case Terrain::Low: break;
  }
  return ctx_.t("TERRAIN_LOW");
}

ObjectKind Describer::kindOf(Unit u) const {
  Player me = Broodwar->self();
  Player p = u->getPlayer();
  if (p == me) return ObjectKind::Own;
  if (u->getType().isResourceContainer() || u->getType().isMineralField())
    return ObjectKind::Resource;
  if (p && me && p->isEnemy(me)) return ObjectKind::Enemy;
  if (p && me && p->isAlly(me)) return ObjectKind::Ally;
  return ObjectKind::Neutral;
}

std::vector<Unit> Describer::unitsOnTile(TilePosition p) const {
  std::vector<Unit> result;
  for (Unit u : Broodwar->getUnitsOnTile(p)) {
    const UnitType t = u->getType();
    if (t == UnitTypes::Zerg_Larva || t == UnitTypes::Protoss_Interceptor ||
        t == UnitTypes::Protoss_Scarab || t.isSpell())
      continue;
    result.push_back(u);
  }
  auto rank = [&](Unit u) {
    switch (kindOf(u)) {
      case ObjectKind::Enemy: return 0;
      case ObjectKind::Own: return 1;
      case ObjectKind::Ally: return 2;
      case ObjectKind::Resource: return 3;
      default: return 4;
    }
  };
  std::stable_sort(result.begin(), result.end(), [&](Unit a, Unit b) { return rank(a) < rank(b); });
  return result;
}

std::string Describer::lastError() const {
  const Error e = Broodwar->getLastError();
  std::string id = e.getName();
  return ctx_.tr.trOr("error." + id, prettyTypeName(id));
}

} // namespace bc
