// SPDX-License-Identifier: MIT
//
// Getting units out of Shuttles, Dropships, Overlords and Bunkers. StarCraft
// only lets a unit out onto open ground under the transport, and an order
// to a unit still inside does nothing, both without a word. So BlindCraft
// picks open ground near where you want the unit, has a flying transport
// take it there, lets it out, then gives it the order you meant (build that
// Pylon, move there), and says what happened, or why it couldn't.
#include <algorithm>
#include <cstdlib>

#include "Session.h"

using namespace BWAPI;

namespace bc {

namespace {

constexpr uint64_t kGiveUpMs = 60000;  // a long flight across the map fits

bool openGround(TilePosition t) {
  if (!t.isValid()) return false;
  for (int dy = 0; dy < 4; ++dy)
    for (int dx = 0; dx < 4; ++dx)
      if (!Broodwar->isWalkable(t.x * 4 + dx, t.y * 4 + dy)) return false;
  for (Unit u : Broodwar->getUnitsOnTile(t))
    if ((u->getType().isBuilding() && !u->isLifted()) || u->getType().isMineralField() ||
        u->getType() == UnitTypes::Resource_Vespene_Geyser)
      return false;
  return true;
}

Position centreOf(TilePosition t) { return Position(t.x * 32 + 16, t.y * 32 + 16); }

}  // namespace

Position Session::dropSpot(Position around) const {
  if (!around.isValid()) return Positions::Invalid;
  const TilePosition c(around);
  for (int r = 0; r <= 10; ++r)
    for (int dy = -r; dy <= r; ++dy)
      for (int dx = -r; dx <= r; ++dx) {
        if (std::max(std::abs(dx), std::abs(dy)) != r) continue;  // this ring only
        const TilePosition t(c.x + dx, c.y + dy);
        if (openGround(t)) return r == 0 ? around : centreOf(t);
      }
  return Positions::Invalid;
}

bool Session::dropOff(Unit u, Position around, Then then, UnitType build, TilePosition buildAt, Position goTo,
                      bool sendTransport) {
  Unit t = u ? u->getTransport() : nullptr;
  if (!u || !u->isLoaded() || !t || !t->exists()) return false;
  // A Bunker lets units out where it stands; a flyer goes to open ground.
  const Position drop = t->getType().isFlyer() ? dropSpot(around) : t->getPosition();
  if (!drop.isValid()) {
    ctx_.note("drop", unitLabel(u) + ": no open ground within 10 tiles of " + std::to_string(around.x / 32) + "," +
                          std::to_string(around.y / 32));
    ctx_.audio.error();
    ctx_.say("DROP_NO_GROUND", {unitName(u)});
    return false;
  }
  cancelDropJobs({u});
  DropJob j;
  j.unit = u->getID();
  j.transport = t->getID();
  j.drop = drop;
  j.then = then;
  j.build = build;
  j.buildAt = buildAt;
  j.goTo = goTo;
  j.sinceMs = ctx_.nowMs;
  j.who = unitName(u);
  j.from = unitName(t);
  if (sendTransport && t->getType().isFlyer() && t->getDistance(drop) > 24) {
    const bool ok = t->move(drop);
    ++j.moves;
    ctx_.note("drop", j.from + " to fly " + j.who + " to (" + std::to_string(drop.x / 32) + "," +
                          std::to_string(drop.y / 32) + "): " + (ok ? "moving" : "move refused, " + bwapiError()));
  } else if (sendTransport) {
    // Already over open ground (or a Bunker): out now. This also stops a
    // transport that was still flying somewhere.
    const bool ok = t->unload(u);
    j.tries = 1;
    j.triedMs = j.arrivedMs = ctx_.nowMs;
    ctx_.note("drop", j.from + " unload " + j.who + " here: " + (ok ? "accepted" : bwapiError()));
  }
  watch(u);
  watch(t);
  if (dropJobs_.size() >= 30) dropJobs_.erase(dropJobs_.begin());
  dropJobs_.push_back(j);
  return true;
}

void Session::cancelDropJobs(const std::vector<Unit>& units) {
  dropJobs_.erase(std::remove_if(dropJobs_.begin(), dropJobs_.end(),
                                 [&](const DropJob& j) {
                                   return std::any_of(units.begin(), units.end(), [&](Unit u) {
                                     return u && (u->getID() == j.unit || u->getID() == j.transport);
                                   });
                                 }),
                  dropJobs_.end());
}

void Session::checkDropJobs() {
  for (auto it = dropJobs_.begin(); it != dropJobs_.end();) {
    DropJob& j = *it;
    Unit u = Broodwar->getUnit(j.unit);
    if (!u || !u->exists()) {  // died (with its transport, say): its death is announced elsewhere
      ctx_.note("drop", j.who + " is gone before getting out");
      it = dropJobs_.erase(it);
      continue;
    }
    const std::string where = d_.where(placeOf(u));
    if (!u->isLoaded()) {
      // Out: now the order it was meant for.
      ctx_.note("drop", j.who + " is out of " + j.from + " at " + where);
      bool ok = true;
      switch (j.then) {
        case Then::Build:
          ok = u->build(j.build, j.buildAt);
          ctx_.note("drop", j.who + " build " + j.build.getName() + ": " + (ok ? "accepted" : bwapiError()));
          if (ok) {
            trackBuild(u, j.build, j.buildAt);
            playPlacedSound(j.build, j.buildAt);
            ctx_.announce("DROPPED_BUILDING", {j.who, j.from, d_.name(j.build)});
          } else {
            ctx_.audio.error();
            ctx_.announce("DROPPED_OFF", {j.who, j.from, where});
            ctx_.sayText(d_.lastError(), false);
          }
          break;
        case Then::Move:
        case Then::Attack:
          ok = j.then == Then::Move ? u->move(j.goTo) : u->attack(j.goTo);
          ctx_.note("drop", j.who + (j.then == Then::Move ? " move: " : " attack-move: ") + (ok ? "accepted" : bwapiError()));
          ctx_.announce("DROPPED_OFF", {j.who, j.from, where});
          break;
        case Then::Nothing:
          ctx_.announce("DROPPED_OFF", {j.who, j.from, where});
          break;
      }
      it = dropJobs_.erase(it);
      continue;
    }
    Unit t = u->getTransport();
    auto fail = [&](const std::string& why, const char* reasonKey) {
      ctx_.note("drop", j.who + " gave up getting out of " + j.from + ": " + why + "; " +
                            (t ? unitState(t) : std::string("no transport")));
      ctx_.audio.error();
      ctx_.announce("DROP_FAILED", {j.who, j.from, ctx_.t(reasonKey)});
    };
    if (!t || !t->exists()) {
      fail("no transport", "DROP_WHY_TIMEOUT");
      it = dropJobs_.erase(it);
      continue;
    }
    if (ctx_.nowMs - j.sinceMs > kGiveUpMs) {
      fail("timed out", "DROP_WHY_TIMEOUT");
      it = dropJobs_.erase(it);
      continue;
    }
    const bool flyer = t->getType().isFlyer();
    if (flyer && t->getDistance(j.drop) > 24) {
      // On the way. If it stopped short (blocked, or the player's own order
      // got in the way and ended), send it again, a few times at most.
      j.arrivedMs = 0;
      if (j.triedMs == 0) j.triedMs = j.sinceMs;  // the first order has its chance first
      if (!t->isMoving() && ctx_.nowMs - j.triedMs > 1500) {
        j.triedMs = ctx_.nowMs;
        if (++j.moves > 6) {
          fail("couldn't reach the drop spot", "DROP_WHY_TIMEOUT");
          it = dropJobs_.erase(it);
          continue;
        }
        const bool ok = t->move(j.drop);
        ctx_.note("drop", j.from + " stopped short; moving again: " + (ok ? "ok" : bwapiError()));
      }
      ++it;
      continue;
    }
    // There. Give StarCraft a moment (an "unload there" order may be letting
    // everyone out already), then let this one out, again if need be.
    if (j.arrivedMs == 0) j.arrivedMs = ctx_.nowMs;
    if (ctx_.nowMs - j.arrivedMs < 800 || ctx_.nowMs - j.triedMs < 900) {
      ++it;
      continue;
    }
    j.triedMs = ctx_.nowMs;
    ++j.tries;
    if (j.tries > 8) {
      fail("StarCraft wouldn't let it out", "DROP_WHY_REFUSED");
      it = dropJobs_.erase(it);
      continue;
    }
    // After a few single unloads, try "unload all here" instead.
    const bool ok = j.tries <= 4 ? t->unload(u) : (flyer ? t->unloadAll(j.drop) : t->unloadAll());
    ctx_.note("drop", j.from + (j.tries <= 4 ? " unload " + j.who : std::string(" unload all")) + ", try " +
                          std::to_string(j.tries) + ": " + (ok ? "accepted" : bwapiError()));
    ++it;
  }
}

} // namespace bc
