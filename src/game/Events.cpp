// SPDX-License-Identifier: MIT
//
// Spoken announcements. Bursts are grouped ("3 Marines ready") and alerts
// have cooldowns so a big fight doesn't become a wall of speech.
#include <algorithm>
#include <map>

#include "../core/Direction.h"
#include "Session.h"

using namespace BWAPI;

namespace bc {

bool Session::ignoredType(UnitType t) const {
  return t == UnitTypes::Protoss_Interceptor || t == UnitTypes::Protoss_Scarab ||
         t == UnitTypes::Terran_Vulture_Spider_Mine || t == UnitTypes::Zerg_Larva ||
         t == UnitTypes::Zerg_Broodling || t.isSpell() || t.isPowerup() || t.isBeacon() ||
         t == UnitTypes::Unknown || t == UnitTypes::None;
}

void Session::onEvent(const Event& e) {
  Player me = Broodwar->self();
  switch (e.getType()) {
    case EventType::MatchStart: onStart(); break;
    case EventType::MatchEnd: onEnd(e.isWinner()); break;
    case EventType::SendText: {
      // In BWAPI client mode the player's own chat is held back until the
      // client forwards it; without this nobody would see what you type.
      const std::string text = e.getText();
      if (!text.empty()) Broodwar->sendText("%s", text.c_str());
      break;
    }
    case EventType::ReceiveText:
      if (e.getPlayer())
        ctx_.announce("PLAYER_SAID", {e.getPlayer()->getName(), sanitizeForSpeech(e.getText(), 300)});
      break;
    case EventType::PlayerLeft:
      if (e.getPlayer()) ctx_.announce("PLAYER_LEFT", {e.getPlayer()->getName()});
      break;
    case EventType::NukeDetect: {
      const Position p = e.getPosition();
      ctx_.audio.alert(0);
      if (p.isValid() && p != Positions::Unknown) {
        lastAlert_ = TilePosition(p);
        ctx_.say("NUKE_AT", {d_.where(lastAlert_)});
      } else {
        ctx_.say("NUKE");
      }
      break;
    }
    case EventType::SaveGame: ctx_.announce("GAME_SAVED"); break;
    case EventType::UnitComplete: {
      Unit u = e.getUnit();
      if (u && u->getPlayer() == me) unitReady(u);
      break;
    }
    case EventType::UnitMorph: {
      // Zerg units hatch by morphing out of an egg rather than completing,
      // and Drones become buildings by morphing.
      Unit u = e.getUnit();
      if (u && u->getPlayer() == me && u->isCompleted()) unitReady(u);
      else if (u && u->getPlayer() == me && u->getType().isBuilding() && !buildStarted(u))
        batcher_.add(ctx_.nowMs, "started", d_.name(u->getType()));
      break;
    }
    case EventType::UnitCreate: {
      Unit u = e.getUnit();
      if (u && u->getPlayer() == me && u->getType().isBuilding() && !u->isCompleted() && !buildStarted(u))
        batcher_.add(ctx_.nowMs, "started", d_.name(u->getType()));
      break;
    }
    case EventType::UnitDestroy: {
      Unit u = e.getUnit();
      if (!u || ignoredType(u->getType())) break;
      seenEnemies_.erase(u->getID());
      remembered_.erase(u->getID());
      if (battleDeath(u)) break;  // counted in the battle's report
      if (u->getPlayer() == me) {
        batcher_.add(ctx_.nowMs, "lost", d_.name(u->getType()), u->getTilePosition().x,
                     u->getTilePosition().y);
      } else if (me && u->getPlayer() && u->getPlayer()->isEnemy(me) &&
                 ctx_.config.getBool("announce_kills", true)) {
        batcher_.add(ctx_.nowMs, "killed", d_.name(u->getType()));
      }
      break;
    }
    case EventType::UnitDiscover:
    case EventType::UnitShow: {
      Unit u = e.getUnit();
      if (!u || !me || !u->getPlayer() || !u->getPlayer()->isEnemy(me) || ignoredType(u->getType()))
        break;
      if (!seenEnemies_.insert(u->getID()).second) break;  // first sighting only
      const TilePosition p = u->getTilePosition();
      batcher_.add(ctx_.nowMs, u->getType().isBuilding() ? "spotted_building" : "spotted",
                   d_.name(u->getType()), p.x, p.y);
      break;
    }
    default: break;
  }
}

void Session::unitReady(Unit u) {
  const UnitType t = u->getType();
  if (ignoredType(t) || t == UnitTypes::Zerg_Egg || t == UnitTypes::Zerg_Cocoon ||
      t == UnitTypes::Zerg_Lurker_Egg)
    return;
  if (!announcedReady_.insert({u->getID(), t.getID()}).second) return;
  rallyNewUnit(u);
  if (announcedReady_.size() > 20000) announcedReady_.clear();  // bounded in marathon games
  batcher_.add(ctx_.nowMs, t.isBuilding() ? "built" : "ready", d_.name(t));
}

void Session::flushBatches() {
  for (const Batch& b : batcher_.take(ctx_.nowMs)) {
    std::string list;
    // Map display names back to counts; the batch keeps first-seen order.
    for (const BatchItem& item : b.items) {
      if (!list.empty()) list += ", ";
      list += item.name == "*" ? ctx_.t("OTHERS", {arg(item.count)}) : d_.counted(item.name, item.count);
    }
    std::string where;
    if (b.hasLocation) where = d_.where(TilePosition(b.x, b.y));
    if (b.category == "ready") {
      ctx_.audio.complete();
      ctx_.announce("UNITS_READY", {list});
    } else if (b.category == "built") {
      ctx_.audio.complete();
      ctx_.announce("BUILDINGS_DONE", {list});
    } else if (b.category == "started") {
      ctx_.announce("CONSTRUCTION_STARTED", {list});
    } else if (b.category == "lost") {
      ctx_.announce("UNITS_LOST", {list, where});
    } else if (b.category == "killed") {
      ctx_.announce("ENEMIES_KILLED", {list});
    } else if (b.category == "spotted" || b.category == "spotted_building") {
      ctx_.audio.objectHere(ObjectKind::Enemy, panRelative(TilePosition(b.x, b.y)));
      ctx_.announce(b.category == "spotted" ? "ENEMY_SPOTTED" : "ENEMY_BUILDING_SPOTTED", {list, where});
      if (b.hasLocation) lastAlert_ = TilePosition(b.x, b.y);
    } else if (b.category == "attack") {
      ctx_.announce("UNDER_ATTACK", {list, where});
    }
  }
}

void Session::tick() {
  pruneSelection();
  assignNumbers();
  checkBuildJobs();
  checkTransports();
  checkMoveJobs();
  updateFogMemory();
  runHelpers();
  // Battle summaries replace the separate "under attack" alerts.
  if (!helperOn("battles")) checkUnderAttack();
  checkSupply();
  checkIdleWorkers();
  checkResearch();
}

void Session::checkUnderAttack() {
  Player me = Broodwar->self();
  if (!me) return;
  for (Unit u : me->getUnits()) {
    if (!u->isUnderAttack() || ignoredType(u->getType())) continue;
    const TilePosition p = u->getTilePosition();
    // One alert per 16x16-tile area per cooldown period.
    const std::string area = std::to_string(p.x / 16) + "," + std::to_string(p.y / 16);
    if (!attackCooldown_.allow(ctx_.nowMs, area)) continue;
    ctx_.audio.alert(panRelative(p));
    lastAlert_ = p;
    batcher_.add(ctx_.nowMs, "attack", d_.name(u->getType()), p.x, p.y);
  }
}

void Session::checkSupply() {
  Player me = Broodwar->self();
  if (!me) return;
  const bool blocked = me->supplyTotal() < 400 && me->supplyUsed() >= me->supplyTotal();
  if (blocked && !supplyBlocked_) {
    ctx_.audio.error();
    ctx_.announce("SUPPLY_BLOCKED");
  }
  supplyBlocked_ = blocked;
}

void Session::checkIdleWorkers() {
  Player me = Broodwar->self();
  if (!me || !ctx_.config.getBool("announce_idle_workers", true)) return;
  int idle = 0;
  for (Unit u : me->getUnits())
    if (u->getType().isWorker() && u->isCompleted() && u->isIdle()) ++idle;
  // Speak when the number goes up, at most every 20 seconds.
  if (idle > lastIdleWorkers_ && chatterCooldown_.allow(ctx_.nowMs, "idle"))
    ctx_.announce("IDLE_WORKERS", {arg(idle)});
  lastIdleWorkers_ = idle;
}

void Session::checkResearch() {
  Player me = Broodwar->self();
  if (!me) return;
  for (TechType t : TechTypes::allTechTypes()) {
    if (t.whatResearches() == UnitTypes::None) continue;
    if (me->hasResearched(t) && researched_.insert(t.getID()).second) {
      ctx_.audio.complete();
      ctx_.announce("RESEARCH_DONE", {d_.name(t)});
    }
  }
  for (UpgradeType u : UpgradeTypes::allUpgradeTypes()) {
    const int level = me->getUpgradeLevel(u);
    int& known = upgradeLevels_[u.getID()];
    if (level > known) {
      ctx_.audio.complete();
      ctx_.announce("UPGRADE_DONE", {d_.name(u), arg(level)});
    }
    known = level;
  }
}

} // namespace bc
