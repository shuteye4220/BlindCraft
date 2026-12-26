// SPDX-License-Identifier: MIT
//
// Orders, the action menu (Enter), the build menu (B) and the production
// menu (F).
#include <algorithm>
#include <climits>
#include <map>
#include <set>

#include "../core/Direction.h"
#include "Session.h"

using namespace BWAPI;

namespace bc {

namespace {

Position tileCentre(TilePosition t) { return Position(t.x * 32 + 16, t.y * 32 + 16); }

bool isZergMorphFrom(UnitType from, UnitType to) {
  // Lair/Hive, Greater Spire, Sunken/Spore, Lurker, Guardian/Devourer.
  // Infested Command Centers train Infested Terrans rather than morphing.
  return to.whatBuilds().first == from && from.getRace() == Races::Zerg && !from.isWorker() &&
         from != UnitTypes::Zerg_Larva && from != UnitTypes::Zerg_Infested_Command_Center;
}

// Mirrors StarCraft: Brood War's split between Build (B) and Advanced Build (V)
// so basic and advanced buildings can keep their official non-colliding hotkeys.
bool isAdvancedBuilding(UnitType t) {
  switch (t.getID()) {
    // Terran advanced
    case UnitTypes::Enum::Terran_Factory:
    case UnitTypes::Enum::Terran_Starport:
    case UnitTypes::Enum::Terran_Science_Facility:
    case UnitTypes::Enum::Terran_Armory:
    // Zerg advanced
    case UnitTypes::Enum::Zerg_Spire:
    case UnitTypes::Enum::Zerg_Queens_Nest:
    case UnitTypes::Enum::Zerg_Nydus_Canal:
    case UnitTypes::Enum::Zerg_Ultralisk_Cavern:
    case UnitTypes::Enum::Zerg_Defiler_Mound:
    // Protoss advanced
    case UnitTypes::Enum::Protoss_Robotics_Facility:
    case UnitTypes::Enum::Protoss_Stargate:
    case UnitTypes::Enum::Protoss_Citadel_of_Adun:
    case UnitTypes::Enum::Protoss_Robotics_Support_Bay:
    case UnitTypes::Enum::Protoss_Fleet_Beacon:
    case UnitTypes::Enum::Protoss_Templar_Archives:
    case UnitTypes::Enum::Protoss_Observatory:
    case UnitTypes::Enum::Protoss_Arbiter_Tribunal:
      return true;
    default:
      return false;
  }
}

// Unit abilities that act immediately without requiring a target tile or unit.
bool isImmediateTech(TechType tech) {
  return tech == TechTypes::Stim_Packs || tech == TechTypes::Archon_Warp ||
         tech == TechTypes::Dark_Archon_Meld;
}

}  // namespace

void Session::voiceYes() {
  auto units = commandUnits();
  if (!units.empty() && voices_.available()) {
    Unit u = units.front();
    voices_.yes(u->getType().getID(), panOf(u->getTilePosition()));
    lastVoiced_ = nullptr;  // an order resets the "clicked too often" count
  } else {
    ctx_.audio.commandOk();
  }
}

void Session::voiceWhat(Unit u) {
  if (!u || !u->exists() || u->getPlayer() != Broodwar->self() || !voices_.available()) return;
  // Choosing the same unit over and over gets StarCraft's annoyed lines.
  if (u == lastVoiced_ && ctx_.nowMs - lastVoicedMs_ < 3000) ++voicedTimes_;
  else voicedTimes_ = 1;
  lastVoiced_ = u;
  lastVoicedMs_ = ctx_.nowMs;
  const float pan = panOf(u->getTilePosition());
  if (voicedTimes_ >= 6) voices_.pissed(u->getType().getID(), pan);
  else voices_.what(u->getType().getID(), pan);
}

void Session::reportResult(bool ok, const std::string& okText) {
  ctx_.note("result", ok ? "ok" : "refused: " + bwapiError());
  if (ok) {
    voiceYes();
    ctx_.sayText(okText);
  } else {
    ctx_.audio.error();
    ctx_.sayText(d_.lastError());
  }
}

void Session::command(char which, bool queue) {
  queue = queue || queueNext_;
  pruneSelection();
  auto units = commandUnits();
  if (units.empty()) {
    ctx_.audio.error();
    ctx_.say("NO_UNITS_SELECTED");
    return;
  }
  const Position pos = tileCentre(cursor_);
  Unit target = unitAtCursor();
  const bool enemyTarget = target && d_.kindOf(target) == ObjectKind::Enemy;
  // Workers you send somewhere yourself are left alone by the worker
  // autopilot until you put them back on minerals or gas (or to building).
  const bool toWork = which == 'G' && target &&
                      (target->getType().isMineralField() || target->getType().isRefinery() ||
                       target->getType().isResourceDepot());
  noteManual(units, !toWork);
  // Going to a place (not a unit): each unit gets its own spot, spread over
  // your square (or around the tile, zoomed in), biggest units nearest the
  // middle, so a group doesn't jam on one point.
  const bool toPlace = (which == 'M' || which == 'P' || (which == 'A' && !enemyTarget) || (which == 'G' && !target));
  std::vector<Position> spots(units.size(), pos);
  if (toPlace && units.size() > 1) {
    const bool square = rts_ && !zoom_;
    spots = spreadSpots(units, square ? squareCentre(squareX_, squareY_) : cursor_, square ? squareSize() / 2 : 4);
  }
  // Any order ends the follow-up of an earlier move for these units
  // (a move or attack-move starts a new one below).
  for (auto& j : moveJobs_)
    j.units.erase(std::remove_if(j.units.begin(), j.units.end(),
                                 [&](const std::pair<int, Position>& e) {
                                   return std::any_of(units.begin(), units.end(), [&](Unit u) { return u->getID() == e.first; });
                                 }),
                  j.units.end());
  cancelDropJobs(units);  // a new order replaces getting out somewhere
  // Ground units with no way there on foot are told so, not sent.
  std::vector<std::string> noPath;
  int accepted = 0, droppingOff = 0;
  std::vector<Unit> sent;
  std::vector<Position> sentSpots;
  std::string refused;  // for the journal: who StarCraft turned down, and why
  for (size_t i = 0; i < units.size(); ++i) {
    Unit u = units[i];
    const Position to = spots[i];
    // Still in a transport: it takes them there and lets them out, then they go on.
    if (toPlace && u->isLoaded() && (which == 'M' || which == 'A' || which == 'G' || which == 'P')) {
      if (dropOff(u, to, which == 'A' ? Then::Attack : Then::Move, UnitTypes::None, TilePositions::Invalid, to)) {
        ++accepted;
        ++droppingOff;
      }
      continue;
    }
    if (toPlace && !u->isFlying() && !u->getType().isBuilding() && !u->hasPath(to)) {
      if (noPath.size() < 6) noPath.push_back(unitName(u));
      continue;
    }
    bool ok = false;
    switch (which) {
      case 'A': ok = enemyTarget ? u->attack(target, queue) : u->attack(to, queue); break;
      case 'M': ok = u->move(to, queue); break;
      case 'P': ok = u->patrol(to, queue); break;
      case 'S': ok = u->stop(queue); break;
      case 'D': ok = u->holdPosition(queue); break;
      case 'G': ok = target ? u->rightClick(target, queue) : u->rightClick(to, queue); break;
      default: break;
    }
    if (ok) {
      ++accepted;
      sent.push_back(u);
      sentSpots.push_back(to);
    } else if (refused.size() < 300) {
      refused += " " + unitLabel(u) + " (" + bwapiError() + ")";
    }
  }
  ctx_.note("order", std::string("order ") + which + (queue ? " queued" : "") + " to " + d_.where(cursor_) + ": " +
                         std::to_string(accepted) + " of " + std::to_string(units.size()) + " accepted" +
                         (droppingOff ? ", " + std::to_string(droppingOff) + " getting out of transports first" : "") +
                         (noPath.empty() ? "" : ", no ground path for " + std::to_string(noPath.size())) +
                         (refused.empty() ? "" : ", refused:" + refused));
  if (!noPath.empty()) {
    std::string who;
    for (const auto& n : noPath) who += (who.empty() ? "" : ", ") + n;
    ctx_.audio.error();
    ctx_.announce("NO_GROUND_PATH", {who, d_.where(cursor_)});
  }
  if ((which == 'M' || (which == 'A' && !enemyTarget) || (which == 'G' && !target)) && !sent.empty() && !queue)
    trackMove(sent, sentSpots, rts_ && !zoom_ ? squareName(squareX_, squareY_) : d_.where(cursor_));
  if (accepted == 0) {
    if (!noPath.empty()) return;  // already said why
    ctx_.audio.error();
    ctx_.sayText(d_.lastError());
    return;
  }
  voiceYes();
  const std::string count = arg(accepted);
  const std::string place = d_.where(cursor_);
  switch (which) {
    case 'A':
      if (enemyTarget) ctx_.say("ORDER_ATTACK_UNIT", {count, d_.name(target->getType())});
      else ctx_.say("ORDER_ATTACK_MOVE", {count, place});
      break;
    case 'M': ctx_.say("ORDER_MOVE", {count, place}); break;
    case 'P': ctx_.say("ORDER_PATROL", {count, place}); break;
    case 'S': ctx_.say("ORDER_STOP", {count}); break;
    case 'D': ctx_.say("ORDER_HOLD", {count}); break;
    case 'G':
      if (target) ctx_.say("ORDER_SMART_UNIT", {count, d_.name(target->getType())});
      else ctx_.say("ORDER_MOVE", {count, place});
      break;
    default: break;
  }
  if (queue) ctx_.announce("QUEUED");
}

// --------------------------------------------------------------- action menu

void Session::openActionMenu() {
  pruneSelection();
  auto units = commandUnits();
  if (units.empty()) {
    ctx_.audio.error();
    ctx_.say("NO_UNITS_SELECTED");
    return;
  }
  openMenu(actionMenu(units));
}

Menu Session::actionMenu(const std::vector<Unit>& units) {
  Player me = Broodwar->self();
  Menu menu;
  menu.title = units.size() == 1 ? d_.name(units.front()->getType())
                                 : ctx_.t("SELECTED_COUNT", {arg(static_cast<int>(units.size()))});

  // ---- page 1: orders that apply to the whole selection
  MenuPage orders{ctx_.t("PAGE_ORDERS"), {}};
  auto any = [&](auto pred) { return std::any_of(units.begin(), units.end(), pred); };
  // Units inside a Bunker or transport: let them out (the transport does it).
  std::map<Unit, int> inside;
  for (Unit u : units)
    if (u->isLoaded() && u->getTransport()) ++inside[u->getTransport()];
  for (const auto& in : inside) {
    Unit t = in.first;
    orders.items.push_back({ctx_.t("ACTION_UNLOAD_FROM", {unitName(t)}),
                            [this, units, t] {
                              // Out onto open ground near the transport (a flyer over a
                              // cliff or water moves to the nearest), followed up till out.
                              int n = 0;
                              for (Unit u : units)
                                if (u->exists() && u->isLoaded() && u->getTransport() == t &&
                                    dropOff(u, t->getPosition(), Then::Nothing))
                                  ++n;
                              if (n == 0) return;  // dropOff said why
                              voiceYes();
                              ctx_.say("UNLOADING", {arg(n)});
                            },
                            false, "act.unload_from", QuickLayer::Actions, true});
  }
  const bool mobile = any([](Unit u) { return !u->getType().isBuilding() || u->isLifted(); });
  if (mobile) {
    orders.items.push_back({ctx_.t("ACTION_MOVE"), [this] { command('M', false); }, false,
                            "act.move", QuickLayer::Actions, false});
    orders.items.push_back({ctx_.t("ACTION_ATTACK"), [this] { command('A', false); }, false,
                            "act.attack", QuickLayer::Actions, false});
    orders.items.push_back({ctx_.t("ACTION_PATROL"), [this] { command('P', false); }, false,
                            "act.patrol", QuickLayer::Actions, false});
    orders.items.push_back({ctx_.t("ACTION_HOLD"), [this] { command('D', false); }, false,
                            "act.hold", QuickLayer::Actions, true});
  }
  orders.items.push_back({ctx_.t("ACTION_STOP"), [this] { command('S', false); }, false,
                          "act.stop", QuickLayer::Actions, true});
  orders.items.push_back({ctx_.t("ACTION_SMART"), [this] { command('G', false); }, false,
                          "act.smart", QuickLayer::Actions, false});
  if (any([](Unit u) { return u->getType().isWorker(); })) {
    orders.items.push_back({ctx_.t("ACTION_BUILD"), [this] { openBuildMenu(); }});
    orders.items.push_back({ctx_.t("ACTION_RETURN_CARGO"), [this, units] {
      int n = 0;
      for (Unit u : units)
        if (u->exists() && u->canReturnCargo() && u->returnCargo()) ++n;
      reportResult(n > 0, ctx_.t("ORDER_RETURN", {arg(n)}));
    }, false, "act.return_cargo", QuickLayer::Actions, true});
  }
  auto addAll = [&](const char* key, const char* orderId, bool immediate, auto can, auto act, const char* okKey) {
    if (!any(can)) return;
    orders.items.push_back({ctx_.t(key), [this, units, can, act, okKey] {
      int n = 0;
      for (Unit u : units)
        if (u->exists() && can(u) && act(u)) ++n;
      reportResult(n > 0, ctx_.t(okKey, {arg(n)}));
    }, false, orderId, QuickLayer::Actions, immediate});
  };
  addAll("ACTION_SIEGE", "act.siege", true, [](Unit u) { return u->canSiege(); }, [](Unit u) { return u->siege(); }, "ORDER_DONE");
  addAll("ACTION_UNSIEGE", "act.unsiege", true, [](Unit u) { return u->canUnsiege(); }, [](Unit u) { return u->unsiege(); }, "ORDER_DONE");
  addAll("ACTION_BURROW", "act.burrow", true, [](Unit u) { return u->canBurrow(); }, [](Unit u) { return u->burrow(); }, "ORDER_DONE");
  addAll("ACTION_UNBURROW", "act.unburrow", true, [](Unit u) { return u->canUnburrow(); }, [](Unit u) { return u->unburrow(); }, "ORDER_DONE");
  addAll("ACTION_CLOAK", "act.cloak", true, [](Unit u) { return u->canCloak(); }, [](Unit u) { return u->cloak(); }, "ORDER_DONE");
  addAll("ACTION_DECLOAK", "act.decloak", true, [](Unit u) { return u->canDecloak(); }, [](Unit u) { return u->decloak(); }, "ORDER_DONE");
  addAll("ACTION_UNLOAD_ALL", "act.unload_all", true, [](Unit u) { return u->canUnloadAll(); }, [](Unit u) { return u->unloadAll(); }, "ORDER_DONE");
  // ---- SCVs repair machines and Terran buildings (yours or an ally's)
  if (any([](Unit u) { return u->getType() == UnitTypes::Terran_SCV; })) {
    orders.items.push_back({ctx_.t("ACTION_REPAIR"), [this, units] {
      std::vector<Unit> candidates;
      if (target_ && target_->exists()) candidates.push_back(target_);
      for (Unit u : rts_ && !zoom_ ? squareUnits(squareX_, squareY_) : d_.unitsOnTile(cursor_)) candidates.push_back(u);
      // Most damaged first, after the Tab target.
      std::stable_sort(candidates.begin() + (target_ && target_->exists() ? 1 : 0), candidates.end(),
                       [](Unit a, Unit b) {
                         return a->getHitPoints() * b->getType().maxHitPoints() <
                                b->getHitPoints() * a->getType().maxHitPoints();
                       });
      for (Unit t : candidates) {
        if (t->getHitPoints() >= t->getType().maxHitPoints()) continue;
        int n = 0;
        for (Unit u : units)
          if (u->exists() && u->getType() == UnitTypes::Terran_SCV && u->canRepair(t) && u->repair(t)) ++n;
        if (n > 0) {
          noteManual(units, true);  // the autopilot leaves repairers alone until you send them back
          reportResult(true, ctx_.t("REPAIRING", {arg(n), unitName(t)}));
          return;
        }
      }
      ctx_.audio.error();
      ctx_.say("NOTHING_TO_REPAIR");
    }, false, "act.repair", QuickLayer::Actions, false});
  }
  // ---- loading, like SoundRTS's load and unload orders
  const bool transports = any([](Unit u) { return u->getType().spaceProvided() > 0 && u->isCompleted(); });
  // Overlords carry nothing until Ventral Sacs is researched.
  const bool noSacs = Broodwar->self() && Broodwar->self()->getUpgradeLevel(UpgradeTypes::Ventral_Sacs) == 0 &&
                      !any([](Unit u) { return u->getType().spaceProvided() > 0 && u->getType() != UnitTypes::Zerg_Overlord; });
  if (transports && noSacs) {
    orders.items.push_back({ctx_.t("ACTION_LOAD_TARGET") + ", " + ctx_.t("NEEDS_VENTRAL_SACS"), [this] {
      ctx_.audio.error();
      ctx_.say("OVERLORD_NEEDS_SACS");
    }, false, "act.load_target", QuickLayer::Actions, false});
  } else if (transports) {
    // Just the Tab target: one unit of yours, chosen with Tab.
    orders.items.push_back({ctx_.t("ACTION_LOAD_TARGET"), [this, units] {
      if (!target_ || !target_->exists() || target_->getPlayer() != Broodwar->self()) {
        ctx_.audio.error();
        ctx_.say("LOAD_NEEDS_TARGET");
        return;
      }
      for (Unit t : units)
        if (t->exists() && t->getType().spaceProvided() > 0 && t->canLoad(target_) && t->load(target_)) {
          reportResult(true, ctx_.t("LOADING_ONE", {unitName(target_), unitName(t)}));
          return;
        }
      ctx_.audio.error();
      ctx_.say("CANT_LOAD_TARGET", {unitName(target_)});
    }, false, "act.load_target", QuickLayer::Actions, false});
    // Everyone of yours on the square (zoomed in: on the tile).
    orders.items.push_back({ctx_.t("ACTION_LOAD_HERE"), [this, units] {
      std::vector<Unit> wanted = rts_ && !zoom_ ? squareUnits(squareX_, squareY_) : d_.unitsOnTile(cursor_);
      int n = 0;
      for (Unit t : units) {
        if (!t->exists() || t->getType().spaceProvided() == 0) continue;
        bool first = true;
        for (Unit u : wanted) {
          if (u == t || u->isLoaded() || u->getPlayer() != Broodwar->self() || !t->canLoad(u)) continue;
          if (t->load(u, !first)) {
            ++n;
            first = false;
          }
        }
      }
      reportResult(n > 0, ctx_.t("LOADING", {arg(n)}));
    }, false, "act.load_here", QuickLayer::Actions, false});
    // Flying transports: go to the square (or target) and let everyone out there.
    if (any([](Unit u) { return u->getType().spaceProvided() > 0 && u->getType().isFlyer(); })) {
      orders.items.push_back({ctx_.t("ACTION_UNLOAD_THERE"), [this, units] {
        // The Tab target's place (not a unit inside a transport, which has
        // none of its own), else the cursor; then the nearest open ground.
        const bool targetHere = target_ && target_->exists() && !target_->isLoaded();
        const Position wanted = tileCentre(targetHere ? target_->getTilePosition() : cursor_);
        const Position at = dropSpot(wanted);
        if (!at.isValid()) {
          ctx_.note("drop", "unload there: no open ground near " + d_.where(cursor_));
          ctx_.audio.error();
          ctx_.say("DROP_NO_GROUND", {ctx_.t("WHAT_UNITS")});
          return;
        }
        int n = 0;
        for (Unit t : units) {
          if (!t->exists() || !t->getType().isFlyer() || t->getLoadedUnits().empty()) continue;
          const Unitset inside = t->getLoadedUnits();
          const bool ok = t->unloadAll(at);
          ctx_.note("order", unitLabel(t) + " unload all at (" + std::to_string(at.x / 32) + "," +
                                 std::to_string(at.y / 32) + "): " + (ok ? "accepted" : bwapiError()));
          if (!ok) continue;
          ++n;
          // Follow each one up until it's out (StarCraft can stop short).
          for (Unit p : inside) dropOff(p, at, Then::Nothing, UnitTypes::None, TilePositions::Invalid,
                                        Positions::Invalid, false);  // unloadAll is flying it there
        }
        reportResult(n > 0, ctx_.t("UNLOADING_THERE", {d_.where(TilePosition(at))}));
      }, false, "act.unload_there", QuickLayer::Actions, false});
    }
  }
  const bool passengers = any([](Unit u) {
    return !u->isLoaded() && !u->getType().isBuilding() && !u->getType().isFlyer() && u->getType().spaceRequired() <= 8;
  });
  if (passengers) {
    orders.items.push_back({ctx_.t("ACTION_GET_IN"), [this, units] {
      int n = 0;
      std::string into;
      for (Unit u : units) {
        if (!u->exists() || u->isLoaded()) continue;
        Unit t = (target_ && target_->exists() && target_->getPlayer() == Broodwar->self() &&
                  target_->getType().spaceProvided() > 0 && target_->canLoad(u))
                     ? target_
                     : transportFor(u);
        if (t && u->rightClick(t)) {
          ++n;
          into = unitName(t);
        }
      }
      if (n > 0) reportResult(true, ctx_.t("GETTING_IN", {arg(n), into}));
      else {
        ctx_.audio.error();
        ctx_.say("NO_TRANSPORT_ROOM");
      }
    }, false, "act.get_in", QuickLayer::Actions, false});
  }
  addAll("ACTION_LIFT", "act.lift", true, [](Unit u) { return u->canLift(); }, [](Unit u) { return u->lift(); }, "ORDER_DONE");
  {
    const TilePosition c = cursor_;
    addAll("ACTION_LAND", "act.land", false, [](Unit u) { return u->canLand(); },
           [c](Unit u) {
             const UnitType t = u->getType();
             return u->land(TilePosition(c.x - t.tileWidth() / 2, c.y - t.tileHeight() / 2));
           },
           "ORDER_DONE");
    addAll("ACTION_RALLY", "act.rally", false, [](Unit u) { return u->canSetRallyPosition(); },
           [c](Unit u) { return u->setRallyPoint(tileCentre(c)); }, "ORDER_RALLY");
  }
  addAll("ACTION_CANCEL", "act.cancel", true,
         [](Unit u) {
           return u->canCancelTrain() || u->canCancelConstruction() || u->canCancelResearch() ||
                  u->canCancelUpgrade() || u->canCancelMorph() || u->canCancelAddon();
         },
         [](Unit u) {
           if (u->canCancelConstruction()) return u->cancelConstruction();
           if (u->canCancelMorph()) return u->cancelMorph();
           if (u->canCancelAddon()) return u->cancelAddon();
           if (u->canCancelTrain()) return u->cancelTrain(-2);  // the last one queued
           if (u->canCancelResearch()) return u->cancelResearch();
           return u->cancelUpgrade();
         },
         "ORDER_CANCELLED");
  menu.pages.push_back(std::move(orders));

  // ---- one page per producing type in the selection
  std::set<int> typesDone;
  for (Unit producer : units) {
    const UnitType pt = producer->getType();
    if (!typesDone.insert(pt.getID()).second) continue;
    MenuPage page{d_.name(pt), {}};
    for (UnitType t : UnitTypes::allUnitTypes()) {
      if (t.isHero() || t.getRace() != pt.getRace()) continue;
      const bool fromLarva = pt.producesLarva() && t.whatBuilds().first == UnitTypes::Zerg_Larva;
      const bool direct = t.whatBuilds().first == pt;
      if (!fromLarva && !direct) continue;
      if (pt.isWorker()) continue;  // workers build through the build menu
      std::string label = d_.name(t) + ", " + d_.cost(t);
      if (!Broodwar->canMake(t, fromLarva ? nullptr : producer))
        label += ", " + whyUnavailable(t, fromLarva ? nullptr : producer);
      if (fromLarva) {
        const int larvae = static_cast<int>(freeLarvae().size());
        label += ", " + (larvae == 1 ? ctx_.t("ONE_LARVA_FREE") : ctx_.t("LARVAE_FREE", {arg(larvae)}));
        if (larvae >= 2 && Broodwar->canMake(t))
          page.items.push_back({ctx_.t("EVERY_LARVA_ITEM", {d_.name(t), arg(larvae)}),
                                [this, t] { trainFromLarvae(t, 99); }, true});
      }
      if (t.isAddon()) {
        page.items.push_back({ctx_.t("ADDON_ITEM", {label}), [this, units, t, pt] {
          for (Unit u : units)
            if (u->exists() && u->getType() == pt && u->canBuildAddon(t)) {
              reportResult(u->buildAddon(t), ctx_.t("ADDON_STARTED", {d_.name(t)}));
              return;
            }
          ctx_.audio.error();
          ctx_.sayText(d_.lastError());
        }, false, "addon." + t.getName(), QuickLayer::Produce, true});
      } else if (isZergMorphFrom(pt, t) || (t.isBuilding() && direct && pt.isBuilding())) {
        page.items.push_back({ctx_.t("MORPH_ITEM", {label}), [this, units, t, pt] {
          int n = 0;
          for (Unit u : units)
            if (u->exists() && u->getType() == pt && u->canMorph(t) && u->morph(t)) {
              ++n;
              if (t.isBuilding()) break;  // one Lair, not three
            }
          reportResult(n > 0, ctx_.t("MORPH_STARTED", {d_.counted(t, n)}));
        }, false, "morph." + t.getName(), QuickLayer::Produce, true});
      } else {
        page.items.push_back({label, [this, t] { train(t); }, true,
                              "train." + t.getName(), QuickLayer::Produce, true});
        if (helperOn("produce")) {
          bool already = false;
          for (Unit u : units) {
            auto k = keepTraining_.find(u->getID());
            if (u->getType() == pt && k != keepTraining_.end() && k->second == t) already = true;
          }
          page.items.push_back({ctx_.t(already ? "KEEP_TRAINING_STOP_ITEM" : "KEEP_TRAINING_ITEM", {d_.name(t)}),
                                [this, units, t, pt] { toggleKeepTraining(pt, t, units); }});
        }
      }
    }
    for (TechType tech : TechTypes::allTechTypes()) {
      if (tech.whatResearches() != pt || !me || me->hasResearched(tech) || !me->isResearchAvailable(tech))
        continue;
      std::string label = ctx_.t("RESEARCH_ITEM", {d_.name(tech), d_.cost(tech.mineralPrice(), tech.gasPrice(), 0)});
      if (me->isResearching(tech)) label += ", " + ctx_.t("IN_PROGRESS");
      page.items.push_back({label, [this, tech] { research(tech); }, false,
                            "research." + tech.getName(), QuickLayer::Produce, true});
    }
    for (UpgradeType up : UpgradeTypes::allUpgradeTypes()) {
      if (up.whatUpgrades() != pt || !me) continue;
      const int level = me->getUpgradeLevel(up);
      if (level >= me->getMaxUpgradeLevel(up)) continue;
      std::string label = ctx_.t("UPGRADE_ITEM", {d_.name(up), arg(level + 1), arg(me->getMaxUpgradeLevel(up)),
                                                  d_.cost(up.mineralPrice(level + 1), up.gasPrice(level + 1), 0)});
      if (me->isUpgrading(up)) label += ", " + ctx_.t("IN_PROGRESS");
      page.items.push_back({label, [this, up] { upgrade(up); }, false,
                            "upgrade." + up.getName(), QuickLayer::Produce, true});
    }
    menu.pages.push_back(std::move(page));
  }

  // ---- abilities (spells and toggles that need research or energy)
  MenuPage spells{ctx_.t("PAGE_ABILITIES"), {}};
  std::set<int> techsDone;
  for (Unit u : units) {
    const UnitType ut = u->getType();
    for (TechType tech : ut.abilities()) {
      if (!techsDone.insert(tech.getID()).second) continue;
      // Toggles already have their own items above.
      if (tech == TechTypes::Tank_Siege_Mode || tech == TechTypes::Burrowing ||
          tech == TechTypes::Cloaking_Field || tech == TechTypes::Personnel_Cloaking)
        continue;
      const bool usable = any([&](Unit v) {
        return v->canUseTechWithoutTarget(tech) || v->canUseTechPosition(tech) || v->canUseTechUnit(tech);
      });
      std::string label = d_.name(tech);
      if (tech.energyCost() > 0) label += ", " + ctx_.t("ENERGY_COST", {arg(tech.energyCost())});
      if (!usable) label += ", " + ctx_.t("UNAVAILABLE");
      spells.items.push_back({label, [this, tech] { useTech(tech); }, false,
                              "tech." + tech.getName(), QuickLayer::Actions, isImmediateTech(tech)});
    }
  }
  menu.pages.push_back(std::move(spells));
  return menu;
}

void Session::useTech(TechType tech) {
  pruneSelection();
  auto units = commandUnits();
  const Position pos = tileCentre(cursor_);
  // Archons: pair the commanded Templars with each other (nearest first),
  // or one commanded Templar with the nearest other of yours.
  if (tech == TechTypes::Archon_Warp || tech == TechTypes::Dark_Archon_Meld) {
    const UnitType kind = tech == TechTypes::Archon_Warp ? UnitTypes::Protoss_High_Templar
                                                         : UnitTypes::Protoss_Dark_Templar;
    std::vector<Unit> pool;
    for (Unit u : units)
      if (u->exists() && u->getType() == kind && u->isCompleted()) pool.push_back(u);
    if (pool.size() == 1 && Broodwar->self()) {
      Unit partner = nullptr;
      int bestD = INT_MAX;
      for (Unit o : Broodwar->self()->getUnits()) {
        if (o == pool[0] || o->getType() != kind || !o->isCompleted() || o->isLoaded()) continue;
        const int d = o->getDistance(pool[0]);
        if (d < bestD) {
          bestD = d;
          partner = o;
        }
      }
      if (partner) pool.push_back(partner);
    }
    int merging = 0;
    std::vector<bool> used(pool.size(), false);
    for (size_t i = 0; i < pool.size(); ++i) {
      if (used[i]) continue;
      size_t best = pool.size();
      int bestD = INT_MAX;
      for (size_t j = i + 1; j < pool.size(); ++j) {
        if (used[j] || !pool[i]->canUseTechUnit(tech, pool[j])) continue;
        const int d = pool[i]->getDistance(pool[j]);
        if (d < bestD) {
          bestD = d;
          best = j;
        }
      }
      if (best == pool.size()) continue;
      if (pool[i]->useTech(tech, pool[best])) {
        used[i] = used[best] = true;
        ++merging;
      }
    }
    const int left = static_cast<int>(std::count(used.begin(), used.end(), false));
    if (merging == 0) {
      ctx_.audio.error();
      ctx_.say(pool.size() < 2 ? "ARCHON_NO_PARTNER" : "ARCHON_CANT", {d_.name(kind)});
      return;
    }
    voiceYes();
    const UnitType result = tech == TechTypes::Archon_Warp ? UnitTypes::Protoss_Archon : UnitTypes::Protoss_Dark_Archon;
    std::string text = ctx_.t("ARCHONS_MERGING", {d_.counted(result, merging)});
    if (left > 0) text += " " + ctx_.t("ARCHON_LEFT_OVER", {d_.counted(kind, left)});
    ctx_.sayText(text);
    return;
  }
  if (!tech.targetsPosition() && !tech.targetsUnit()) {
    int n = 0;
    for (Unit u : units)
      if (u->canUseTechWithoutTarget(tech) && u->useTech(tech)) ++n;
    reportResult(n > 0, ctx_.t("TECH_USED", {d_.name(tech), arg(n)}));
    return;
  }
  // Targeted spells: one caster, the one with the most energy.
  Unit caster = nullptr;
  for (Unit u : units) {
    const bool can = tech.targetsUnit() ? u->canUseTechUnit(tech) : u->canUseTechPosition(tech);
    if (can && (!caster || u->getEnergy() > caster->getEnergy())) caster = u;
  }
  if (!caster) {
    ctx_.audio.error();
    ctx_.sayText(d_.lastError());
    return;
  }
  if (tech.targetsUnit()) {
    // The Tab target first, then the tile you're on, then (on a square)
    // anything on the square: enemies first, nearest the caster.
    std::vector<Unit> candidates;
    if (target_ && target_->exists()) candidates.push_back(target_);
    for (Unit u : d_.unitsOnTile(cursor_)) candidates.push_back(u);
    if (rts_ && !zoom_) {
      auto sq = squareUnits(squareX_, squareY_);
      Player me = Broodwar->self();
      std::stable_sort(sq.begin(), sq.end(), [&](Unit a, Unit b) {
        const bool ea = me && a->getPlayer() && a->getPlayer()->isEnemy(me);
        const bool eb = me && b->getPlayer() && b->getPlayer()->isEnemy(me);
        if (ea != eb) return ea;
        return a->getDistance(caster) < b->getDistance(caster);
      });
      candidates.insert(candidates.end(), sq.begin(), sq.end());
    }
    for (Unit target : candidates) {
      if (target != caster && caster->canUseTechUnit(tech, target)) {
        reportResult(caster->useTech(tech, target),
                     ctx_.t("TECH_ON_UNIT", {d_.name(tech), d_.unitLine(target, false).substr(0, d_.unitLine(target, false).find(", "))}));
        return;
      }
    }
    if (!tech.targetsPosition()) {
      ctx_.audio.error();
      ctx_.say("NEED_TARGET_UNIT");
      return;
    }
  }
  reportResult(caster->useTech(tech, pos), ctx_.t("TECH_AT", {d_.name(tech), d_.where(cursor_)}));
}

// ------------------------------------------------------------------- building

Unit Session::pickWorker(UnitType building) const {
  const UnitType workerType = building.whatBuilds().first;
  const Position at = tileCentre(cursor_);
  Unit best = nullptr;
  int bestDist = INT_MAX;
  auto consider = [&](Unit u, bool strict) {
    if (!u->exists() || u->getType() != workerType || !u->isCompleted()) return;
    if (u->isConstructing() || u->getOrder() == Orders::PlaceBuilding) return;  // busy building
    if (u->isLoaded() && !strict && std::find(selection_.begin(), selection_.end(), u) == selection_.end())
      return;  // one in a transport only when you chose it
    if (u->isLoaded() && strict) return;
    if (strict && !(u->isIdle() || (u->isGatheringMinerals() && !u->isCarryingMinerals()))) return;
    const int dist = u->getDistance(at);
    if (dist < bestDist) {
      bestDist = dist;
      best = u;
    }
  };
  // Prefer a selected worker; otherwise borrow the nearest free one.
  for (Unit u : selection_) consider(u, false);
  if (best || !Broodwar->self()) return best;
  for (Unit u : Broodwar->self()->getUnits()) consider(u, true);
  if (best) return best;
  for (Unit u : Broodwar->self()->getUnits()) consider(u, false);
  return best;
}

void Session::placeBuilding(Unit worker, UnitType type) {
  // A worker in a transport can't be asked whether it fits, or build; the
  // spot is found without it, then it's dropped off there first.
  const bool inside = worker->isLoaded();
  Unit builder = inside ? nullptr : worker;
  TilePosition spot = TilePositions::Invalid;
  if (type.isRefinery()) {
    int bestDist = INT_MAX;
    for (Unit g : Broodwar->getGeysers()) {
      const TilePosition p = g->getTilePosition();
      const int dist = p.getApproxDistance(cursor_);
      if (dist < bestDist && dist <= 15 && Broodwar->canBuildHere(p, type, builder)) {
        bestDist = dist;
        spot = p;
      }
    }
  } else if (rts_ && !zoom_ && !(target_ && target_->exists())) {
    // Sound RTS controls on a square: the best spot on the square, else
    // spiral out from its centre below.
    spot = fitOnSquare(type, squareX_, squareY_, nullptr, builder);
  }
  if (!spot.isValid() && !type.isRefinery()) {
    // Centre the footprint on the cursor, then spiral outwards.
    const TilePosition origin(cursor_.x - type.tileWidth() / 2, cursor_.y - type.tileHeight() / 2);
    for (int r = 0; r <= 12 && !spot.isValid(); ++r) {
      for (int dy = -r; dy <= r && !spot.isValid(); ++dy) {
        for (int dx = -r; dx <= r; ++dx) {
          if (std::max(std::abs(dx), std::abs(dy)) != r) continue;  // ring only
          const TilePosition p(origin.x + dx, origin.y + dy);
          if (p.isValid() && Broodwar->canBuildHere(p, type, builder)) {
            spot = p;
            break;
          }
        }
      }
    }
  }
  if (!spot.isValid()) {
    ctx_.audio.error();
    if (rts_ && !zoom_) {
      std::string why;
      fitOnSquare(type, squareX_, squareY_, &why, builder);
      ctx_.sayText(ctx_.t("BUILD_DOESNT_FIT", {d_.name(type), why}) + ". " + ctx_.t("BUILD_PRESS_B"));
    } else {
      ctx_.say("CANNOT_BUILD_NEAR", {d_.name(type)});
    }
    return;
  }
  if (inside) {
    const Position centre(spot.x * 32 + type.tileWidth() * 16, spot.y * 32 + type.tileHeight() * 16);
    const std::string from = unitName(worker->getTransport());
    if (!dropOff(worker, centre, Then::Build, type, spot)) return;  // it said why
    noteManual({worker}, false);
    voiceYes();
    ctx_.say("BUILD_AFTER_DROP", {unitName(worker), from, d_.name(type),
                                  squareName(spot.x / squareSize(), spot.y / squareSize())});
    return;
  }
  const bool built = worker->build(type, spot);
  ctx_.note("order", unitLabel(worker) + " build " + type.getName() + " at (" + std::to_string(spot.x) + "," +
                         std::to_string(spot.y) + "): " + (built ? "accepted" : bwapiError()));
  if (!built) {
    ctx_.audio.error();
    ctx_.sayText(d_.lastError());
    return;
  }
  noteManual({worker}, false);
  trackBuild(worker, type, spot);
  playPlacedSound(type, spot);
  const Bearing b = bearing(cursor_.x, cursor_.y, spot.x + type.tileWidth() / 2,
                            spot.y + type.tileHeight() / 2, 1);
  const std::string offset = b.dir == Compass::Here
                                 ? ctx_.t("AT_CURSOR")
                                 : ctx_.t("FROM_CURSOR", {arg(b.distance), ctx_.t(compassKey(b.dir))});
  voiceYes();
  ctx_.say("BUILD_ORDERED", {unitName(worker), d_.name(type), offset,
                             squareName(spot.x / squareSize(), spot.y / squareSize())});
}

void Session::openBuildMenu() {
  if (!Broodwar->self()) return;
  Menu menu;
  menu.title = ctx_.t("MENU_BUILD");
  menu.pages.push_back(buildPage());
  openMenu(std::move(menu));
}

MenuPage Session::buildPage() {
  Player me = Broodwar->self();
  if (!me) return {};
  // Every kind of worker you command (a Mind Controlled SCV or Drone
  // builds its own race's buildings); with none, your race's worker.
  std::set<int> workers;
  for (Unit u : selection_)
    if (u->exists() && u->getType().isWorker()) workers.insert(u->getType().getID());
  if (workers.empty()) workers.insert(me->getRace().getWorker().getID());
  MenuPage page{ctx_.t("MENU_BUILD"), {}};
  for (UnitType t : UnitTypes::allUnitTypes()) {
    if (!workers.count(t.whatBuilds().first.getID()) || !t.isBuilding() || t.isAddon() || t.isHero()) continue;
    std::string label = d_.name(t) + ", " + d_.cost(t);
    if (!Broodwar->canMake(t)) label += ", " + whyUnavailable(t, nullptr);
    page.items.push_back({label, [this, t] {
      Unit w = pickWorker(t);
      if (!w) {
        ctx_.audio.error();
        ctx_.say("NEED_WORKER");
        return;
      }
      placeBuilding(w, t);
    }, false, "build." + t.getName(), isAdvancedBuilding(t) ? QuickLayer::BuildAdvanced : QuickLayer::Build, false});
  }
  return page;
}

// ----------------------------------------------------------------- production

void Session::train(UnitType type) {
  Player me = Broodwar->self();
  if (!me) return;
  const bool larva = type.whatBuilds().first == UnitTypes::Zerg_Larva;
  Unit best = nullptr;
  size_t bestQueue = SIZE_MAX;
  for (Unit u : me->getUnits()) {
    if (!u->isCompleted()) continue;
    if (larva) {
      if (!u->getType().producesLarva() || u->getLarva().empty()) continue;
      const size_t spare = 3 - std::min<size_t>(3, u->getLarva().size());  // most larva first
      if (spare < bestQueue && u->canTrain(type)) {
        bestQueue = spare;
        best = u;
      }
      continue;
    }
    if (u->getType() != type.whatBuilds().first) continue;
    const size_t q = u->getTrainingQueue().size();
    // Prefer selected buildings, then the shortest queue.
    const bool selected = std::find(selection_.begin(), selection_.end(), u) != selection_.end();
    const size_t score = q * 2 + (selected ? 0 : 1);
    if (q < 5 && score < bestQueue && u->canTrain(type)) {
      bestQueue = score;
      best = u;
    }
  }
  if (!best) {
    ctx_.audio.error();
    // Say what is missing, which is more useful than "can't".
    for (const auto& req : type.requiredUnits()) {
      if (me->completedUnitCount(req.first) == 0 && req.first != UnitTypes::Zerg_Larva) {
        ctx_.say("REQUIRES", {d_.name(type), d_.name(req.first)});
        return;
      }
    }
    if (me->minerals() < type.mineralPrice()) {
      ctx_.say("NEED_MINERALS", {arg(type.mineralPrice() - me->minerals())});
      return;
    }
    if (me->gas() < type.gasPrice()) {
      ctx_.say("NEED_GAS", {arg(type.gasPrice() - me->gas())});
      return;
    }
    if (type.supplyRequired() > 0 &&
        me->supplyUsed(type.getRace()) + type.supplyRequired() > me->supplyTotal(type.getRace())) {
      ctx_.say("NEED_SUPPLY");
      return;
    }
    ctx_.say(larva ? "NO_LARVA" : "NO_PRODUCER", {d_.name(type)});
    return;
  }
  reportResult(best->train(type), ctx_.t("TRAINING_STARTED", {d_.name(type), d_.name(best->getType())}));
}

void Session::research(TechType tech) {
  if (!Broodwar->self()) return;
  for (Unit u : Broodwar->self()->getUnits()) {
    if (u->getType() == tech.whatResearches() && u->isCompleted() && u->canResearch(tech)) {
      reportResult(u->research(tech), ctx_.t("RESEARCH_STARTED", {d_.name(tech)}));
      return;
    }
  }
  ctx_.audio.error();
  ctx_.sayText(d_.lastError());
}

void Session::upgrade(UpgradeType up) {
  if (!Broodwar->self()) return;
  for (Unit u : Broodwar->self()->getUnits()) {
    if (u->getType() == up.whatUpgrades() && u->isCompleted() && u->canUpgrade(up)) {
      reportResult(u->upgrade(up), ctx_.t("UPGRADE_STARTED", {d_.name(up)}));
      return;
    }
  }
  ctx_.audio.error();
  ctx_.sayText(d_.lastError());
}

void Session::openProductionMenu() {
  Player me = Broodwar->self();
  if (!me) return;
  std::set<int> owned;
  bool hasLarvaProducer = false;
  for (Unit u : me->getUnits()) {
    if (!u->isCompleted()) continue;
    owned.insert(u->getType().getID());
    if (u->getType().producesLarva()) hasLarvaProducer = true;
  }
  Menu menu;
  menu.title = ctx_.t("MENU_PRODUCTION");
  MenuPage units{ctx_.t("PAGE_UNITS"), {}}, techs{ctx_.t("PAGE_RESEARCH"), {}}, ups{ctx_.t("PAGE_UPGRADES"), {}};
  for (UnitType t : UnitTypes::allUnitTypes()) {
    if (t.isHero() || t.isBuilding() || t.getRace() != me->getRace()) continue;
    const UnitType from = t.whatBuilds().first;
    const bool larva = from == UnitTypes::Zerg_Larva;
    if (larva ? !hasLarvaProducer : !owned.count(from.getID())) continue;
    if (!larva && from.getRace() == Races::Zerg && !from.isBuilding()) continue;  // Lurker etc.: morphs
    if (t == UnitTypes::Protoss_Interceptor || t == UnitTypes::Protoss_Scarab) continue;
    std::string label = d_.name(t) + ", " + d_.cost(t);
    if (!Broodwar->canMake(t)) label += ", " + whyUnavailable(t, nullptr);
    units.items.push_back({label, [this, t] { train(t); }, true});
  }
  for (TechType tech : TechTypes::allTechTypes()) {
    if (!owned.count(tech.whatResearches().getID()) || me->hasResearched(tech) ||
        !me->isResearchAvailable(tech))
      continue;
    std::string label = ctx_.t("RESEARCH_ITEM", {d_.name(tech), d_.cost(tech.mineralPrice(), tech.gasPrice(), 0)});
    if (me->isResearching(tech)) label += ", " + ctx_.t("IN_PROGRESS");
    techs.items.push_back({label, [this, tech] { research(tech); }});
  }
  for (UpgradeType up : UpgradeTypes::allUpgradeTypes()) {
    if (!owned.count(up.whatUpgrades().getID())) continue;
    const int level = me->getUpgradeLevel(up);
    if (level >= me->getMaxUpgradeLevel(up)) continue;
    std::string label = ctx_.t("UPGRADE_ITEM", {d_.name(up), arg(level + 1), arg(me->getMaxUpgradeLevel(up)),
                                                d_.cost(up.mineralPrice(level + 1), up.gasPrice(level + 1), 0)});
    if (me->isUpgrading(up)) label += ", " + ctx_.t("IN_PROGRESS");
    ups.items.push_back({label, [this, up] { upgrade(up); }});
  }
  menu.pages = {std::move(units), std::move(techs), std::move(ups)};
  openMenu(std::move(menu));
}

std::string Session::whyUnavailable(UnitType t, Unit producer) const {
  Player me = Broodwar->self();
  if (!me) return ctx_.t("UNAVAILABLE");
  std::vector<std::string> why;
  const UnitType from = t.whatBuilds().first;
  for (const auto& req : t.requiredUnits()) {
    const UnitType r = req.first;
    if (r == from) continue;  // the building or worker making it
    if (r.isAddon() && r.whatBuilds().first == from) {
      // Needs the add-on on the very building that makes it.
      const bool has = producer ? (producer->getAddon() && producer->getAddon()->getType() == r &&
                                   producer->getAddon()->isCompleted())
                                : me->completedUnitCount(r) > 0;
      if (!has)
        why.push_back(producer ? ctx_.t("NEEDS_ADDON_ON", {d_.name(r), d_.name(from)})
                               : ctx_.t("NEEDS_ADDON", {d_.name(r), d_.name(from)}));
    } else if (me->completedUnitCount(r) == 0) {
      why.push_back(ctx_.t("NEEDS_A", {d_.name(r)}));
    }
  }
  if (me->completedUnitCount(from) == 0 && from != UnitTypes::Zerg_Larva && !from.isWorker())
    why.push_back(ctx_.t("NEEDS_A", {d_.name(from)}));
  if (t.requiredTech() != TechTypes::None && !me->hasResearched(t.requiredTech()))
    why.push_back(ctx_.t("NEEDS_RESEARCH", {d_.name(t.requiredTech())}));
  if (me->minerals() < t.mineralPrice()) why.push_back(ctx_.t("NOT_ENOUGH_MINERALS_SHORT"));
  if (me->gas() < t.gasPrice()) why.push_back(ctx_.t("NOT_ENOUGH_GAS_SHORT"));
  // Supply is kept per race: Zerg units need Zerg supply, even for a Protoss player.
  if (t.supplyRequired() > 0 && me->supplyUsed(t.getRace()) + t.supplyRequired() > me->supplyTotal(t.getRace()))
    why.push_back(me->getRace() == t.getRace() ? ctx_.t("NOT_ENOUGH_SUPPLY_SHORT")
                                               : ctx_.t("NOT_ENOUGH_RACE_SUPPLY", {d_.name(t.getRace()),
                                                                                  d_.name(t.getRace().getSupplyProvider())}));
  if (why.empty()) return ctx_.t("UNAVAILABLE");
  std::string out;
  for (const auto& w : why) out += (out.empty() ? "" : ", ") + w;
  return out;
}

Unit Session::transportFor(Unit u) const {
  Player me = Broodwar->self();
  if (!me) return nullptr;
  Unit best = nullptr;
  int bestD = 3 * squareSize() * 32;  // within about three squares
  for (Unit t : me->getUnits()) {
    if (!t->isCompleted() || t->getType().spaceProvided() == 0 || !t->canLoad(u)) continue;
    const int d = u->getDistance(t);
    if (d < bestD) {
      bestD = d;
      best = t;
    }
  }
  return best;
}

std::vector<Unit> Session::freeLarvae() const {
  std::vector<Unit> out, later;
  Player me = Broodwar->self();
  if (!me) return out;
  for (Unit h : me->getUnits()) {
    if (!h->isCompleted() || !h->getType().producesLarva()) continue;
    const bool chosen = std::find(selection_.begin(), selection_.end(), h) != selection_.end();
    for (Unit l : h->getLarva())
      if (l->exists() && l->getType() == UnitTypes::Zerg_Larva) (chosen ? out : later).push_back(l);
  }
  out.insert(out.end(), later.begin(), later.end());
  return out;
}

void Session::trainFromLarvae(UnitType type, int count) {
  Player me = Broodwar->self();
  if (!me) return;
  // How many can be paid for: minerals, gas and supply (a Zergling egg
  // holds two, so it needs supply for both).
  const int eggSupply = type.supplyRequired() * (type.isTwoUnitsInOneEgg() ? 2 : 1);
  int afford = count;
  if (type.mineralPrice() > 0) afford = std::min(afford, me->minerals() / type.mineralPrice());
  if (type.gasPrice() > 0) afford = std::min(afford, me->gas() / type.gasPrice());
  if (eggSupply > 0)
    afford = std::min(afford, (me->supplyTotal(type.getRace()) - me->supplyUsed(type.getRace())) / eggSupply);
  const auto larvae = freeLarvae();
  int n = 0;
  for (Unit l : larvae) {
    if (n >= afford) break;
    if (l->train(type)) ++n;  // each order goes to a different larva, so they start together
  }
  if (n == 0) {
    ctx_.audio.error();
    ctx_.sayText(d_.name(type) + ", " + whyUnavailable(type, nullptr));
    return;
  }
  voiceYes();
  std::string text = ctx_.t("LARVAE_STARTED", {arg(n), d_.counted(type, n * (type.isTwoUnitsInOneEgg() ? 2 : 1))});
  if (n < static_cast<int>(larvae.size()) && n < count) text += " " + ctx_.t("LARVAE_LEFT_UNPAID", {arg(static_cast<int>(larvae.size()) - n)});
  ctx_.sayText(text);
}

std::vector<Position> Session::spreadSpots(const std::vector<Unit>& units, TilePosition centre, int radius) const {
  std::vector<Position> out(units.size(), Position(centre.x * 32 + 16, centre.y * 32 + 16));
  // Candidate tiles, nearest the middle first.
  std::vector<TilePosition> tiles;
  for (int dy = -radius; dy <= radius; ++dy)
    for (int dx = -radius; dx <= radius; ++dx) {
      const TilePosition t(centre.x + dx, centre.y + dy);
      if (t.isValid()) tiles.push_back(t);
    }
  std::sort(tiles.begin(), tiles.end(), [&](TilePosition a, TilePosition b) {
    return a.getApproxDistance(centre) < b.getApproxDistance(centre);
  });
  auto walkable = [](TilePosition t) {
    for (int y = 0; y < 4; ++y)
      for (int x = 0; x < 4; ++x)
        if (!Broodwar->isWalkable(t.x * 4 + x, t.y * 4 + y)) return false;
    return true;
  };
  // Biggest first, so they get the open middle.
  std::vector<size_t> order(units.size());
  for (size_t i = 0; i < order.size(); ++i) order[i] = i;
  std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
    return units[a]->getType().width() * units[a]->getType().height() >
           units[b]->getType().width() * units[b]->getType().height();
  });
  std::set<std::pair<int, int>> takenGround, takenAir;
  for (size_t idx : order) {
    Unit u = units[idx];
    const bool air = u->isFlying();
    auto& taken = air ? takenAir : takenGround;
    const int k = std::max(1, (std::max(u->getType().width(), u->getType().height()) + 31) / 32);
    for (TilePosition t : tiles) {
      bool ok = true;
      for (int y = 0; y < k && ok; ++y)
        for (int x = 0; x < k && ok; ++x) {
          const TilePosition c(t.x + x, t.y + y);
          if (!c.isValid() || taken.count({c.x, c.y}) || (!air && !walkable(c))) ok = false;
        }
      if (!ok) continue;
      for (int y = 0; y < k; ++y)
        for (int x = 0; x < k; ++x) taken.insert({t.x + x, t.y + y});
      out[idx] = Position(t.x * 32 + k * 16, t.y * 32 + k * 16);
      break;
    }
  }
  return out;
}

} // namespace bc
