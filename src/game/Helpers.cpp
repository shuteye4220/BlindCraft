// SPDX-License-Identifier: MIT
//
// Optional helpers that take routine work off a player who can't glance at
// the screen. Each is off unless switched on (game menu, F10, Helpers page;
// `helper_*` in blindcraft.ini). They only use what the player could see or
// do themselves: no hidden information, so they are fair in multiplayer.
//
//   workers  idle workers near a base go mining; gas buildings get 3 workers
//   produce  buildings keep training what the player chose
//   supply   warn before supply runs out ("warn"), or also build it ("build")
//   rally    new soldiers walk to the rally square (on while one is set)
//   battles  one running report per fight instead of separate alerts
//   defend   idle soldiers go after enemies that come close or attack
//            their neighbours, instead of standing still
#include <algorithm>
#include <climits>
#include <map>
#include <set>

#include "Session.h"

using namespace BWAPI;

namespace bc {

namespace {

bool isClutterType(UnitType t) {
  return t == UnitTypes::Zerg_Larva || t == UnitTypes::Zerg_Egg || t == UnitTypes::Zerg_Lurker_Egg ||
         t == UnitTypes::Zerg_Cocoon || t == UnitTypes::Protoss_Interceptor || t == UnitTypes::Protoss_Scarab ||
         t == UnitTypes::Terran_Vulture_Spider_Mine || t == UnitTypes::Terran_Nuclear_Missile || t.isSpell();
}

// Rough fighting worth: what it cost, scaled by how healthy it is. Buildings
// only count if they shoot (or, for Bunkers, hold units).
int worth(Unit u) {
  const UnitType t = u->getType();
  if (isClutterType(t)) return 0;
  if (t.isBuilding() && t.groundWeapon() == WeaponTypes::None && t.airWeapon() == WeaponTypes::None &&
      t != UnitTypes::Terran_Bunker)
    return 0;
  const int maxHp = t.maxHitPoints() + t.maxShields();
  const int hp = u->getHitPoints() + u->getShields();
  const int cost = t.mineralPrice() + t.gasPrice() * 2 + (t.isWorker() ? 0 : 25);
  return maxHp > 0 ? cost * hp / maxHp : 0;
}

}  // namespace

bool Session::helperOn(const char* name) const {
  return ctx_.config.getBool(std::string("helper_") + name, false);
}

void Session::runHelpers() {
  Player me = Broodwar->self();
  if (!me || Broodwar->isReplay() || Broodwar->isPaused()) return;
  if (helperOn("workers")) helperWorkers();
  if (helperOn("produce")) helperProduce();
  if (ctx_.config.getString("helper_supply", "off") != "off") helperSupply();
  if (helperOn("battles")) helperBattles();
  if (helperOn("defend")) helperDefend();
  if (helperOn("merge")) helperMerge();
}

void Session::noteManual(const std::vector<Unit>& units, bool manual) {
  for (Unit u : units) {
    if (!u) continue;
    // Any order of yours gives a soldier a new home spot for Defend, and
    // replaces a builder's tracked build order (placeBuilding tracks the new one).
    defendHome_.erase(u->getID());
    buildJobs_.erase(std::remove_if(buildJobs_.begin(), buildJobs_.end(),
                                    [&](const BuildJob& j) { return j.worker == u->getID(); }),
                     buildJobs_.end());
    if (!u->getType().isWorker()) continue;
    gasSent_.erase(u->getID());
    if (manual) manual_.insert(u->getID());
    else manual_.erase(u->getID());
  }
  if (manual_.size() > 500) manual_.clear();
}

// ------------------------------------------------------------- 1. workers

void Session::helperWorkers() {
  Player me = Broodwar->self();
  std::vector<Unit> depots, workers, refineries;
  for (Unit u : me->getUnits()) {
    const UnitType t = u->getType();
    if (!u->isCompleted()) continue;
    if (t.isResourceDepot()) depots.push_back(u);
    else if (t.isRefinery()) refineries.push_back(u);
    else if (t.isWorker()) workers.push_back(u);
  }
  if (depots.empty()) return;
  auto nearestDepot = [&](Unit w) {
    Unit best = nullptr;
    int bestD = INT_MAX;
    for (Unit d : depots) {
      const int dist = w->getDistance(d);
      if (dist < bestD) {
        bestD = dist;
        best = d;
      }
    }
    return std::make_pair(best, bestD);
  };
  // Who mines what, so new workers spread over the fields.
  std::map<Unit, int> load;
  for (Unit w : workers) {
    if (!w->isGatheringMinerals()) continue;
    Unit target = w->getTarget() ? w->getTarget() : w->getOrderTarget();
    if (target && target->getType().isMineralField()) ++load[target];
  }
  int sent = 0;
  for (Unit w : workers) {
    // Workers you sent somewhere yourself (scouts included) are left alone;
    // any other idle worker goes back to work, however far away it is
    // (a builder that finished, or gave up, far from home).
    if (!w->isIdle() || manual_.count(w->getID()) || hasBuildJob(w->getID())) continue;
    const auto nd = nearestDepot(w);
    if (!nd.first) continue;
    if (w->isCarryingMinerals() || w->isCarryingGas()) {
      w->returnCargo();
      continue;
    }
    Unit best = nullptr;
    int bestScore = INT_MAX;
    for (Unit m : Broodwar->getMinerals()) {
      const int dist = m->getDistance(nd.first);
      if (dist > 12 * 32) continue;
      const int score = load[m] * 1000 + dist;
      if (score < bestScore) {
        bestScore = score;
        best = m;
      }
    }
    if (best && w->gather(best)) {
      ++load[best];
      ++sent;
    }
  }
  if (sent && chatterCooldown_.allow(ctx_.nowMs, "autoworkers"))
    ctx_.announce("AUTO_WORKERS", {arg(sent)});

  // Gas: top each finished refinery up to the chosen number (helper_gas,
  // 3 unless set; 0 leaves gas to you), one worker per refinery per second.
  // A gas worker counts for its nearest refinery whether it's walking there,
  // inside it, or carrying gas home (its target is then the depot, which is
  // why counting by target alone sent everyone to gas). Workers sent in the
  // last 15 seconds count too, until they've arrived.
  const int perRefinery = std::max(0, std::min(3, ctx_.config.getInt("helper_gas", 3, 0, 3)));
  if (perRefinery == 0 || refineries.empty()) return;
  auto nearestRefinery = [&](Unit w) {
    Unit best = nullptr;
    int bestD = INT_MAX;
    for (Unit r : refineries) {
      const int d = w->getDistance(r);
      if (d < bestD) {
        bestD = d;
        best = r;
      }
    }
    return best;
  };
  // Each gas worker counts for the refinery it last worked (remembered while
  // it carries gas home and its target is the depot), else the nearest.
  std::map<Unit, int> onGas;
  std::set<int> counted;
  for (Unit w : workers) {
    if (w->isGatheringGas() || w->isCarryingGas()) {
      Unit target = w->getTarget() ? w->getTarget() : w->getOrderTarget();
      Unit r = nullptr;
      if (target && target->getType().isRefinery()) {
        r = target;
        gasHome_[w->getID()] = r->getID();
      } else if (gasHome_.count(w->getID())) {
        r = Broodwar->getUnit(gasHome_[w->getID()]);
        if (r && (!r->exists() || r->getPlayer() != me)) r = nullptr;
      }
      if (!r) r = nearestRefinery(w);
      if (r) ++onGas[r];
      counted.insert(w->getID());
    } else {
      gasHome_.erase(w->getID());
    }
  }
  if (gasHome_.size() > 1000) gasHome_.clear();
  for (auto it = gasSent_.begin(); it != gasSent_.end();) {
    Unit w = Broodwar->getUnit(it->first);
    if (!w || !w->exists() || ctx_.nowMs - it->second.second > 15000 || counted.count(it->first)) {
      it = gasSent_.erase(it);
      continue;
    }
    if (Unit r = Broodwar->getUnit(it->second.first)) ++onGas[r];
    ++it;
  }
  for (Unit r : refineries) {
    if (onGas[r] >= perRefinery) continue;
    Unit best = nullptr;
    int bestD = 16 * 32;
    for (Unit w : workers) {
      if (!w->isGatheringMinerals() || w->isCarryingMinerals() || manual_.count(w->getID()) ||
          gasSent_.count(w->getID()))
        continue;
      const int dist = w->getDistance(r);
      if (dist < bestD) {
        bestD = dist;
        best = w;
      }
    }
    if (best && best->gather(r)) gasSent_[best->getID()] = {r->getID(), ctx_.nowMs};
  }
  // Too many on one refinery (you added some, or the setting went down):
  // send the extra back to minerals, one per second.
  for (Unit r : refineries) {
    if (onGas[r] <= perRefinery) continue;
    for (Unit w : workers) {
      const auto home = gasHome_.find(w->getID());
      const bool worksHere = home != gasHome_.end() ? home->second == r->getID() : nearestRefinery(w) == r;
      if (!w->isGatheringGas() || w->isCarryingGas() || manual_.count(w->getID()) || !worksHere || !w->isVisible())
        continue;
      Unit m = nullptr;
      int bestD = INT_MAX;
      for (Unit f : Broodwar->getMinerals()) {
        const int d = f->getDistance(w);
        if (d < bestD && d < 14 * 32) {
          bestD = d;
          m = f;
        }
      }
      if (m) w->gather(m);
      break;
    }
  }
}

// ------------------------------------------------------------- 2. produce

void Session::toggleKeepTraining(UnitType producer, UnitType t, const std::vector<Unit>& units) {
  int on = 0, off = 0;
  for (Unit u : units) {
    if (!u->exists() || u->getType() != producer) continue;
    auto it = keepTraining_.find(u->getID());
    if (it != keepTraining_.end() && it->second == t) {
      keepTraining_.erase(it);
      ++off;
    } else {
      keepTraining_[u->getID()] = t;
      ++on;
    }
  }
  ctx_.audio.commandOk();
  if (on) ctx_.say(helperOn("produce") ? "KEEP_TRAINING_ON" : "KEEP_TRAINING_ON_HELPER_OFF",
                   {d_.counted(producer, on), d_.name(t)});
  else if (off) ctx_.say("KEEP_TRAINING_OFF", {d_.counted(producer, off), d_.name(t)});
}

void Session::helperProduce() {
  Player me = Broodwar->self();
  for (auto it = keepTraining_.begin(); it != keepTraining_.end();) {
    Unit b = Broodwar->getUnit(it->first);
    if (!b || !b->exists() || b->getPlayer() != me) {
      it = keepTraining_.erase(it);
      continue;
    }
    const UnitType t = it->second;
    ++it;
    if (!b->isCompleted()) continue;
    const bool larva = t.whatBuilds().first == UnitTypes::Zerg_Larva;
    // One in the queue at a time, so money isn't tied up in long queues.
    if (larva ? b->getLarva().empty() : !b->getTrainingQueue().empty()) continue;
    if (b->canTrain(t)) b->train(t);
  }
}

// -------------------------------------------------------------- 3. supply

TilePosition Session::autoSpot(UnitType type, TilePosition around, Unit worker) const {
  // Rings around the base, keeping clear of the mineral line and geysers so
  // workers aren't walled off.
  std::vector<TilePosition> res;
  for (Unit m : Broodwar->getStaticMinerals()) res.push_back(m->getInitialTilePosition());
  for (Unit g : Broodwar->getStaticGeysers()) res.push_back(g->getInitialTilePosition());
  for (int r = 3; r <= 14; ++r)
    for (int dy = -r; dy <= r; ++dy)
      for (int dx = -r; dx <= r; ++dx) {
        if (std::max(std::abs(dx), std::abs(dy)) != r) continue;
        const TilePosition p(around.x + dx, around.y + dy);
        if (!p.isValid()) continue;
        bool clear = true;
        for (TilePosition q : res)
          if (q.getApproxDistance(p) <= 4) {
            clear = false;
            break;
          }
        if (clear && Broodwar->canBuildHere(p, type, worker)) return p;
      }
  return TilePositions::Invalid;
}

// StarCraft keeps supply per race (a Mind Controlled Drone's units need Zerg
// supply), so the helper looks after each race you have supply in.
void Session::helperSupply() {
  Player me = Broodwar->self();
  for (Race r : {Races::Protoss, Races::Terran, Races::Zerg})
    if (me->supplyTotal(r) > 0) helperSupplyFor(r);
}

void Session::helperSupplyFor(Race race) {
  Player me = Broodwar->self();
  if (me->supplyTotal(race) >= 400) return;  // 200, the most StarCraft allows
  int producers = 0, pending = 0;
  for (Unit u : me->getUnits()) {
    const UnitType t = u->getType();
    if (t.getRace() != race) continue;
    if (u->isCompleted() && t.isBuilding() && (t.canProduce() || t.producesLarva())) ++producers;
    if (!u->isCompleted() && t.supplyProvided() > 0) pending += t.supplyProvided();
    if (t == UnitTypes::Zerg_Egg && u->getBuildType().supplyProvided() > 0) pending += u->getBuildType().supplyProvided();
    if (t.isWorker() && u->getBuildType().supplyProvided() > 0 && !u->isConstructing())
      pending += u->getBuildType().supplyProvided();  // walking to build one
  }
  // Supply counts in halves internally: keep 4 spare, plus 2 per producer.
  const int want = std::max(8, producers * 4);
  const int spare = me->supplyTotal(race) - me->supplyUsed(race);
  const bool low = spare + pending < want;
  bool& warned = supplyWarned_[race.getID()];
  uint64_t& lastBuild = lastSupplyBuildMs_[race.getID()];
  if (!low) {
    warned = false;
    return;
  }
  const UnitType provider = race.getSupplyProvider();
  const bool build = ctx_.config.getString("helper_supply", "off") == "build";
  if (!build || pending > 0) {
    if (!warned && pending == 0) {
      ctx_.audio.alert(0);
      ctx_.announce("SUPPLY_LOW_SOON", {arg((me->supplyUsed(race) + 1) / 2), arg(me->supplyTotal(race) / 2), d_.name(provider)});
    }
    warned = true;
    return;
  }
  if (ctx_.nowMs - lastBuild < 8000) return;
  if (me->minerals() < provider.mineralPrice()) {
    if (!warned) ctx_.announce("SUPPLY_SAVING", {d_.name(provider)});
    warned = true;
    return;
  }
  // Build it at the main base (the start location's depot if it stands).
  Unit depot = nullptr;
  for (Unit u : me->getUnits())
    if (u->isCompleted() && u->getType().isResourceDepot() && u->getType().getRace() == race &&
        (!depot || u->getTilePosition().getApproxDistance(me->getStartLocation()) <
                       depot->getTilePosition().getApproxDistance(me->getStartLocation())))
      depot = u;
  if (!depot) return;
  if (provider == UnitTypes::Zerg_Overlord) {
    for (Unit u : me->getUnits())
      if (u->isCompleted() && u->getType().producesLarva() && !u->getLarva().empty() && u->train(provider)) {
        lastBuild = ctx_.nowMs;
        ctx_.announce("AUTO_SUPPLY", {d_.name(provider)});
        return;
      }
    return;
  }
  Unit worker = nullptr;
  int bestD = INT_MAX;
  for (Unit w : me->getUnits()) {
    if (w->getType() != race.getWorker() || !w->isCompleted() || manual_.count(w->getID())) continue;
    if (!w->isGatheringMinerals() || w->isCarryingMinerals()) continue;
    const int dist = w->getDistance(depot);
    if (dist < bestD) {
      bestD = dist;
      worker = w;
    }
  }
  if (!worker) return;
  const TilePosition spot = autoSpot(provider, depot->getTilePosition(), worker);
  if (!spot.isValid()) {
    if (!warned) ctx_.announce("SUPPLY_NO_ROOM", {d_.name(provider)});
    warned = true;
    return;
  }
  if (worker->build(provider, spot)) {
    trackBuild(worker, provider, spot);
    lastBuild = ctx_.nowMs;
    const int s = squareSize();
    ctx_.announce("AUTO_SUPPLY_AT", {d_.name(provider), squareName(spot.x / s, spot.y / s)});
  }
}

// --------------------------------------------------------------- 4. rally

void Session::setRally(TilePosition p) {
  rally_ = p;
  if (!p.isValid()) {
    ctx_.say("RALLY_CLEARED");
    return;
  }
  const int s = squareSize();
  ctx_.audio.commandOk();
  ctx_.say("RALLY_SET", {squareName(p.x / s, p.y / s)});
}

void Session::rallyNewUnit(Unit u) {
  if (!rally_.isValid() || !u || Broodwar->isReplay()) return;
  const UnitType t = u->getType();
  if (t.isWorker() || t.isBuilding() || isClutterType(t) || t == UnitTypes::Zerg_Overlord || !t.canMove()) return;
  const Position to(rally_.x * 32 + 16, rally_.y * 32 + 16);
  // Fighters attack-move, so they fight anything they meet on the way.
  if (t.canAttack() || t == UnitTypes::Terran_Medic) u->attack(to);
  else u->move(to);
}

// ------------------------------------------------------------- 5. battles

std::string Session::battleList(const std::vector<Unit>& units) const {
  std::map<std::string, std::pair<UnitType, int>> counts;
  std::vector<std::string> order;
  for (Unit u : units) {
    auto& e = counts[u->getType().getName()];
    if (e.second++ == 0) {
      e.first = u->getType();
      order.push_back(u->getType().getName());
    }
  }
  std::sort(order.begin(), order.end(), [&](const std::string& a, const std::string& b) {
    return counts[a].second > counts[b].second;
  });
  std::string out;
  int others = 0;
  for (size_t i = 0; i < order.size(); ++i) {
    if (i >= 4) {
      others += counts[order[i]].second;
      continue;
    }
    if (!out.empty()) out += ", ";
    out += d_.counted(counts[order[i]].first, counts[order[i]].second);
  }
  if (others) out += ", " + ctx_.t("OTHERS", {arg(others)});
  return out;
}

bool Session::battleDeath(Unit u) {
  if (!helperOn("battles") || battles_.empty() || !u) return false;
  Player me = Broodwar->self();
  const TilePosition p = u->getTilePosition();
  const int s = squareSize();
  for (auto& b : battles_) {
    if (std::abs(p.x / s - b.sx) > 2 || std::abs(p.y / s - b.sy) > 2) continue;
    if (u->getPlayer() == me) ++b.lost;
    else if (me && u->getPlayer() && u->getPlayer()->isEnemy(me)) ++b.killed;
    else return false;
    return true;
  }
  return false;
}

void Session::helperBattles() {
  Player me = Broodwar->self();
  const int s = squareSize();
  // Squares where your units are fighting.
  std::vector<std::pair<int, int>> hot;
  for (Unit u : me->getUnits()) {
    if (isClutterType(u->getType()) || !(u->isUnderAttack() || u->isAttacking() || u->isAttackFrame())) continue;
    const TilePosition p = u->getTilePosition();
    hot.push_back({p.x / s, p.y / s});
  }
  // Group neighbouring hot squares into one fight; match to known battles.
  std::vector<bool> used(hot.size(), false);
  std::vector<std::pair<int, int>> centres;
  for (size_t i = 0; i < hot.size(); ++i) {
    if (used[i]) continue;
    long sx = 0, sy = 0;
    int n = 0;
    std::vector<size_t> todo{i};
    used[i] = true;
    while (!todo.empty()) {
      const size_t c = todo.back();
      todo.pop_back();
      sx += hot[c].first;
      sy += hot[c].second;
      ++n;
      for (size_t j = 0; j < hot.size(); ++j)
        if (!used[j] && std::abs(hot[j].first - hot[c].first) <= 1 && std::abs(hot[j].second - hot[c].second) <= 1) {
          used[j] = true;
          todo.push_back(j);
        }
    }
    centres.push_back({static_cast<int>(sx / n), static_cast<int>(sy / n)});
  }
  for (const auto& c : centres) {
    auto it = std::find_if(battles_.begin(), battles_.end(), [&](const Battle& b) {
      return std::abs(b.sx - c.first) <= 2 && std::abs(b.sy - c.second) <= 2;
    });
    if (it == battles_.end()) {
      if (battles_.size() >= 6) continue;
      Battle b;
      b.sx = c.first;
      b.sy = c.second;
      b.startMs = ctx_.nowMs;
      battles_.push_back(b);
      it = battles_.end() - 1;
    }
    it->activeMs = ctx_.nowMs;
  }
  // Report: when a fight starts, every 8 seconds while it lasts, and when it
  // has been quiet for 6 seconds.
  for (auto it = battles_.begin(); it != battles_.end();) {
    Battle& b = *it;
    const std::string where = squareName(b.sx, b.sy);
    const TilePosition centre = squareCentre(b.sx, b.sy);
    if (ctx_.nowMs - b.activeMs > 6000) {
      ctx_.announce("BATTLE_OVER", {where, arg(b.lost), arg(b.killed)});
      it = battles_.erase(it);
      continue;
    }
    const bool fresh = b.reportMs == 0;
    if (fresh || ctx_.nowMs - b.reportMs >= 8000) {
      std::vector<Unit> mine, theirs;
      int myWorth = 0, theirWorth = 0;
      for (Unit u : Broodwar->getAllUnits()) {
        if (!u->exists() || !u->isVisible() || isClutterType(u->getType())) continue;
        const TilePosition p = u->getTilePosition();
        if (std::abs(p.x / s - b.sx) > 1 || std::abs(p.y / s - b.sy) > 1) continue;
        const int w = worth(u);
        if (w == 0) continue;
        if (u->getPlayer() == me) {
          mine.push_back(u);
          myWorth += w;
        } else if (u->getPlayer() && u->getPlayer()->isEnemy(me)) {
          theirs.push_back(u);
          theirWorth += w;
        }
      }
      std::string verdict;
      if (theirs.empty()) verdict = ctx_.t("BATTLE_UNSEEN");
      else if (myWorth * 2 >= theirWorth * 3) verdict = ctx_.t("BATTLE_WINNING");
      else if (theirWorth * 2 >= myWorth * 3) verdict = ctx_.t("BATTLE_LOSING");
      else verdict = ctx_.t("BATTLE_EVEN");
      const std::string us = mine.empty() ? ctx_.t("BATTLE_NOTHING") : battleList(mine);
      const std::string them = theirs.empty() ? ctx_.t("BATTLE_NOTHING") : battleList(theirs);
      if (fresh) {
        ctx_.audio.alert(panRelative(centre));
        lastAlert_ = centre;
        ctx_.announce("BATTLE_START", {where, us, them, verdict});
      } else {
        ctx_.announce("BATTLE_UPDATE", {where, us, them, arg(b.lost), arg(b.killed), verdict});
      }
      b.reportMs = ctx_.nowMs;
    }
    ++it;
  }
}

// -------------------------------------------------------------- 6. defend

void Session::helperDefend() {
  Player me = Broodwar->self();
  constexpr int kSeeRange = 10 * 32;    // an enemy this close gets attacked
  constexpr int kHelpRange = 8 * 32;    // a friend under attack this close gets help
  constexpr int kReach = 14 * 32;       // but never chase further than this
  constexpr int kLeash = 12 * 32;       // nor after enemies this far from its home spot
  std::vector<Unit> enemies, hurtFriends;
  for (Unit u : Broodwar->getAllUnits()) {
    if (!u->exists() || !u->isVisible() || isClutterType(u->getType())) continue;
    if (u->getPlayer() == me) {
      if (u->isUnderAttack()) hurtFriends.push_back(u);
      continue;
    }
    if (!me->isEnemy(u->getPlayer()) || !u->isDetected()) continue;
    enemies.push_back(u);
  }
  std::map<std::pair<int, int>, int> engagedBySquare;
  const int s = squareSize();
  for (Unit u : me->getUnits()) {
    const UnitType t = u->getType();
    if (!isSoldier(u) || !u->isIdle() || u->isHoldingPosition() || u->isLoaded() || u->isBurrowed() ||
        u->isSieged() || u->isStasised() || u->isLockedDown() || u->isMaelstrommed())
      continue;
    const bool hitsGround = t.groundWeapon() != WeaponTypes::None || t == UnitTypes::Protoss_Reaver;
    const bool hitsAir = t.airWeapon() != WeaponTypes::None || t == UnitTypes::Protoss_Carrier;
    if (!hitsGround && !hitsAir) continue;  // medics, transports, casters stay put
    auto it = defendOrderedMs_.find(u->getID());
    if (it != defendOrderedMs_.end() && ctx_.nowMs - it->second < 3000) continue;
    // Home: where it stood when Defend first found it idle. It only takes on
    // enemies near home and walks back afterwards, so a string of small
    // fights can't lead it across the map.
    auto home = defendHome_.find(u->getID());
    if (home == defendHome_.end()) home = defendHome_.emplace(u->getID(), u->getTilePosition()).first;
    const Position homePos(home->second.x * 32 + 16, home->second.y * 32 + 16);
    bool friendNeedsHelp = false;
    for (Unit f : hurtFriends)
      if (f != u && u->getDistance(f) <= kHelpRange) {
        friendNeedsHelp = true;
        break;
      }
    Unit best = nullptr;
    int bestD = INT_MAX;
    for (Unit e : enemies) {
      if (e->isFlying() ? !hitsAir : !hitsGround) continue;
      const int d = u->getDistance(e);
      if (d > (friendNeedsHelp ? kReach : kSeeRange)) continue;
      if (e->getPosition().getApproxDistance(homePos) > kLeash) continue;
      // Prefer things that fight back over buildings and workers.
      const int score = d + (e->getType().isBuilding() ? 8 * 32 : 0) + (e->getType().isWorker() ? 4 * 32 : 0);
      if (score < bestD) {
        bestD = score;
        best = e;
      }
    }
    if (!best) {
      // Nothing to fight near home: go back there if it has drifted.
      if (u->getPosition().getApproxDistance(homePos) > 4 * 32 && u->move(homePos))
        defendOrderedMs_[u->getID()] = ctx_.nowMs;
      continue;
    }
    // Attack-move, so it fights whatever is in the way too.
    if (u->attack(best->getPosition())) {
      defendOrderedMs_[u->getID()] = ctx_.nowMs;
      const TilePosition p = best->getTilePosition();
      ++engagedBySquare[{p.x / s, p.y / s}];
    }
  }
  if (defendOrderedMs_.size() > 2000) defendOrderedMs_.clear();
  if (defendHome_.size() > 2000) defendHome_.clear();
  for (const auto& e : engagedBySquare) {
    const std::string key = "defend" + std::to_string(e.first.first) + "," + std::to_string(e.first.second);
    if (attackCooldown_.allow(ctx_.nowMs, key))
      ctx_.announce("DEFENDING", {arg(e.second), squareName(e.first.first, e.first.second)});
  }
}

// --------------------------------------------------------------- 7. merge

// Idle High Templar on the same square merge into Archons, and idle Dark
// Templar into Dark Archons, two by two.
void Session::helperMerge() {
  Player me = Broodwar->self();
  const int s = squareSize();
  for (TechType tech : {TechTypes::Archon_Warp, TechTypes::Dark_Archon_Meld}) {
    const UnitType kind = tech == TechTypes::Archon_Warp ? UnitTypes::Protoss_High_Templar : UnitTypes::Protoss_Dark_Templar;
    std::map<std::pair<int, int>, std::vector<Unit>> bySquare;
    for (Unit u : me->getUnits())
      if (u->getType() == kind && u->isCompleted() && u->isIdle() && !u->isLoaded()) {
        const TilePosition p = u->getTilePosition();
        bySquare[{p.x / s, p.y / s}].push_back(u);
      }
    for (auto& sq : bySquare) {
      auto& list = sq.second;
      int merging = 0;
      for (size_t i = 0; i + 1 < list.size(); i += 2)
        if (list[i]->canUseTechUnit(tech, list[i + 1]) && list[i]->useTech(tech, list[i + 1])) ++merging;
      if (merging > 0) {
        const UnitType result = tech == TechTypes::Archon_Warp ? UnitTypes::Protoss_Archon : UnitTypes::Protoss_Dark_Archon;
        ctx_.announce("AUTO_MERGE", {d_.counted(result, merging), squareName(sq.first.first, sq.first.second)});
      }
    }
  }
}

// ---------------------------------------------------------------- the menu

void Session::openHelpersMenu(size_t at) {
  Menu m;
  m.title = ctx_.t("HELPERS");
  MenuPage page{ctx_.t("HELPERS"), {}};
  auto onOff = [this](const char* name) { return ctx_.t(helperOn(name) ? "ON" : "OFF"); };
  auto toggle = [this](const char* name, const char* label, size_t pos) {
    return [this, name, label, pos] {
      const bool on = !helperOn(name);
      ctx_.config.setBool(std::string("helper_") + name, on);
      ctx_.saveConfig();
      ctx_.say("HELPER_SWITCHED", {ctx_.t(label), ctx_.t(on ? "ON" : "OFF")});
      openHelpersMenu(pos);
    };
  };
  page.items.push_back({ctx_.t("HELPER_WORKERS") + ", " + onOff("workers"), toggle("workers", "HELPER_WORKERS", 0)});
  {
    const int gas = std::max(0, std::min(3, ctx_.config.getInt("helper_gas", 3, 0, 3)));
    page.items.push_back({ctx_.t("HELPER_GAS", {gas ? arg(gas) : ctx_.t("HELPER_GAS_NONE")}), [this, gas] {
      const int next = gas == 0 ? 3 : gas - 1;
      ctx_.config.setInt("helper_gas", next);
      ctx_.saveConfig();
      ctx_.say("HELPER_GAS_SET", {next ? arg(next) : ctx_.t("HELPER_GAS_NONE")});
      openHelpersMenu(1);
    }});
  }
  page.items.push_back({ctx_.t("HELPER_PRODUCE") + ", " + onOff("produce"), toggle("produce", "HELPER_PRODUCE", 2)});
  const std::string supply = ctx_.config.getString("helper_supply", "off");
  const char* supplyKey = supply == "build" ? "SUPPLY_MODE_BUILD" : supply == "warn" ? "SUPPLY_MODE_WARN" : "OFF";
  page.items.push_back({ctx_.t("HELPER_SUPPLY") + ", " + ctx_.t(supplyKey), [this, supply] {
    const std::string next = supply == "off" ? "warn" : supply == "warn" ? "build" : "off";
    ctx_.config.set("helper_supply", next);
    ctx_.saveConfig();
    ctx_.say("HELPER_SWITCHED", {ctx_.t("HELPER_SUPPLY"),
                                 ctx_.t(next == "build" ? "SUPPLY_MODE_BUILD" : next == "warn" ? "SUPPLY_MODE_WARN" : "OFF")});
    openHelpersMenu(3);
  }});
  const int s = squareSize();
  page.items.push_back({rally_.isValid() ? ctx_.t("HELPER_RALLY_AT", {squareName(rally_.x / s, rally_.y / s)})
                                         : ctx_.t("HELPER_RALLY_NONE"),
                        [this] {
                          setRally(rally_.isValid() ? TilePositions::Invalid
                                   : (target_ && target_->exists()) ? target_->getTilePosition() : cursor_);
                        }});
  page.items.push_back({ctx_.t("HELPER_BATTLES") + ", " + onOff("battles"), toggle("battles", "HELPER_BATTLES", 5)});
  page.items.push_back({ctx_.t("HELPER_DEFEND") + ", " + onOff("defend"), toggle("defend", "HELPER_DEFEND", 6)});
  page.items.push_back({ctx_.t("HELPER_MERGE") + ", " + onOff("merge"), toggle("merge", "HELPER_MERGE", 7)});
  if (!keepTraining_.empty()) {
    page.items.push_back({ctx_.t("KEEP_TRAINING_STOP_ALL", {arg(static_cast<int>(keepTraining_.size()))}), [this] {
      keepTraining_.clear();
      ctx_.say("KEEP_TRAINING_ALL_STOPPED");
    }});
  }
  m.item = std::min(at, page.items.size() - 1);
  m.pages.push_back(std::move(page));
  menus_.clear();
  if (at == 0) {
    openMenu(std::move(m));
  } else {
    // Reopened after a change: stay on the same line without re-reading the title.
    menus_.pushQuiet(std::move(m));
  }
}

} // namespace bc
