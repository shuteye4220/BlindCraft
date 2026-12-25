// SPDX-License-Identifier: MIT
//
// Bug reports. The journal (core/Journal.h) keeps what was said, the keys
// BlindCraft handled and the orders it gave; this file adds what the units
// you commanded actually did, and writes it all out, with a snapshot of the
// game, when you press Ctrl+Shift+F2. The report is in BWAPI's own words
// (order and unit type names), for whoever reads it to debug.
#include <algorithm>
#include <cstdio>
#include <ctime>
#include <fstream>

#include "../core/Text.h"
#include "../platform/Win.h"
#include "Session.h"

using namespace BWAPI;

namespace bc {

namespace {

constexpr uint64_t kWatchMs = 5 * 60 * 1000;  // watch a unit this long after you last commanded it
constexpr size_t kMaxWatched = 60;

std::string tileText(TilePosition t) {
  return t.isValid() ? "(" + std::to_string(t.x) + "," + std::to_string(t.y) + ")" : "(none)";
}

bool copyToClipboard(const std::string& utf8) {
  const std::wstring w = widen(utf8);
  if (!OpenClipboard(nullptr)) return false;
  bool ok = false;
  if (EmptyClipboard()) {
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t));
    if (mem) {
      if (void* p = GlobalLock(mem)) {
        std::copy(w.c_str(), w.c_str() + w.size() + 1, static_cast<wchar_t*>(p));
        GlobalUnlock(mem);
        ok = SetClipboardData(CF_UNICODETEXT, mem) != nullptr;
      }
      if (!ok) GlobalFree(mem);  // the clipboard owns it only on success
    }
  }
  CloseClipboard();
  return ok;
}

}  // namespace

std::string Session::bwapiError() { return Broodwar->getLastError().getName(); }

void Session::watch(Unit u) const {
  if (!u || !u->exists() || u->getPlayer() != Broodwar->self()) return;
  watched_[u->getID()] = ctx_.nowMs + kWatchMs;
  if (watched_.size() <= kMaxWatched) return;
  // Too many: forget the one watched longest ago.
  auto oldest = std::min_element(watched_.begin(), watched_.end(),
                                 [](const auto& a, const auto& b) { return a.second < b.second; });
  watched_.erase(oldest);
}

std::string Session::unitLabel(Unit u) {
  if (!u) return "nobody";
  return unitName(u) + " #" + std::to_string(u->getID());
}

std::string Session::unitState(Unit u) {
  if (!u || !u->exists()) return "gone";
  std::string s = u->getType().getName() + " at " + tileText(placeOf(u));
  if (rts_) s += " square " + squareName(placeOf(u).x / squareSize(), placeOf(u).y / squareSize());
  s += ", order " + u->getOrder().getName();
  if (Unit t = u->getOrderTarget()) s += " on " + unitLabel(t);
  else if (u->getOrderTargetPosition().isValid() && u->getOrderTargetPosition() != Positions::None)
    s += " to " + tileText(TilePosition(u->getOrderTargetPosition()));
  if (u->getSecondaryOrder() != Orders::Nothing) s += ", secondary " + u->getSecondaryOrder().getName();
  if (u->isLoaded()) s += ", inside " + unitLabel(u->getTransport());
  const Unitset loaded = u->getLoadedUnits();
  if (u->getType().spaceProvided() > 0) {
    int used = 0;
    std::string who;
    for (Unit p : loaded) {
      used += p->getType().spaceRequired();
      who += (who.empty() ? "" : ", ") + unitLabel(p);
    }
    s += ", carrying " + std::to_string(used) + "/" + std::to_string(u->getType().spaceProvided());
    if (!who.empty()) s += " [" + who + "]";
  }
  if (u->isMoving()) s += ", moving";
  if (u->isIdle()) s += ", idle";
  if (u->isStuck()) s += ", stuck";
  if (u->isConstructing()) s += ", constructing";
  const UnitCommand c = u->getLastCommand();
  if (c.getType() != UnitCommandTypes::None) {
    s += ", last command " + c.getType().getName();
    if (Unit t = c.getTarget()) s += " on " + unitLabel(t);
    else if (c.getTargetPosition().isValid() && c.getTargetPosition() != Positions::None)
      s += " at " + tileText(TilePosition(c.getTargetPosition()));
  }
  return s;
}

// What a tile is like: ground, height, what's on it.
std::string Session::tileReport(TilePosition t) const {
  if (!t.isValid()) return "(off the map)";
  int walk = 0;
  for (int dy = 0; dy < 4; ++dy)
    for (int dx = 0; dx < 4; ++dx)
      if (Broodwar->isWalkable(t.x * 4 + dx, t.y * 4 + dy)) ++walk;
  std::string s = tileText(t) + ": walkable " + std::to_string(walk) + "/16, height " +
                  std::to_string(Broodwar->getGroundHeight(t));
  if (Broodwar->isBuildable(t)) s += ", buildable";
  if (Broodwar->isBuildable(t, true) != Broodwar->isBuildable(t)) s += " (but something is on it)";
  if (Broodwar->hasCreep(t)) s += ", creep";
  if (Broodwar->self() && Broodwar->hasPower(t)) s += ", powered";
  s += Broodwar->isVisible(t) ? ", visible" : Broodwar->isExplored(t) ? ", explored" : ", unexplored";
  std::string on;
  for (Unit u : Broodwar->getUnitsOnTile(t)) on += (on.empty() ? "" : ", ") + u->getType().getName();
  if (!on.empty()) s += ", units: " + on;
  return s;
}

// A few times a second: note what each watched unit is doing when it
// changes, and watch the transports they ride in and the units they carry.
void Session::watchUnits() {
  const int frame = Broodwar->getFrameCount();
  if (lastWatchFrame_ >= 0 && frame - lastWatchFrame_ < 4) return;
  lastWatchFrame_ = frame;
  std::vector<Unit> more;
  for (auto it = watched_.begin(); it != watched_.end();) {
    Unit u = Broodwar->getUnit(it->first);
    if (!u || !u->exists() || ctx_.nowMs > it->second) {
      if (watchState_.count(it->first) && (!u || !u->exists())) ctx_.note("unit", "#" + std::to_string(it->first) + " is gone");
      watchState_.erase(it->first);
      it = watched_.erase(it);
      continue;
    }
    std::string state = unitState(u);
    auto& last = watchState_[it->first];
    if (state != last) {
      last = state;
      ctx_.note("unit", unitLabel(u) + ": " + state);
    }
    if (u->isLoaded() && u->getTransport()) more.push_back(u->getTransport());
    for (Unit p : u->getLoadedUnits()) more.push_back(p);
    ++it;
  }
  for (Unit u : more)
    if (!watched_.count(u->getID())) watch(u);
}

void Session::writeReport() {
  std::string r = "BlindCraft " + std::string(BLINDCRAFT_VERSION) + " bug report\n";
  {
    std::time_t now = std::time(nullptr);
    char when[64] = {};
    std::strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", std::localtime(&now));
    r += std::string("Written ") + when + "\n";
  }
  r += "Language " + ctx_.langCode + ", speech " + ctx_.speech.currentId() + ", controls " +
       (rts_ ? "Sound RTS" : "classic") + (zoom_ ? " (zoomed in)" : "") + "\n";
  if (Broodwar->isInGame()) {
    const int frame = Broodwar->getFrameCount();
    r += "Map " + Broodwar->mapName() + " (" + Broodwar->mapFileName() + "), " + std::to_string(mapW_) + "x" +
         std::to_string(mapH_) + " tiles, frame " + std::to_string(frame) + " (" + std::to_string(frame / 24 / 60) +
         ":" + (frame / 24 % 60 < 10 ? "0" : "") + std::to_string(frame / 24 % 60) + " game time)" +
         (Broodwar->isPaused() ? ", paused" : "") + "\n";
    if (Player me = Broodwar->self())
      r += "You: " + me->getRace().getName() + ", minerals " + std::to_string(me->minerals()) + ", gas " +
           std::to_string(me->gas()) + "\n";
    r += "BWAPI's last error: " + bwapiError() + "\n";
    r += "\n== Where you are\n";
    if (rts_) r += "Square " + squareName(squareX_, squareY_) + " (size " + std::to_string(squareSize()) + " tiles)\n";
    r += "Cursor tile " + tileReport(cursor_) + "\n";
    if (target_ && target_->exists()) r += "Tab target: " + unitLabel(target_) + ", " + unitState(target_) + "\n";
    r += "\n== Who you command\n";
    const auto units = commandUnits();
    if (units.empty()) r += "Nobody\n";
    for (size_t i = 0; i < units.size() && i < 40; ++i) {
      Unit u = units[i];
      r += unitLabel(u) + ": " + unitState(u) + ", hp " + std::to_string(u->getHitPoints()) + "/" +
           std::to_string(u->getType().maxHitPoints());
      if (u->getType().maxShields() > 0) r += ", shields " + std::to_string(u->getShields());
      r += "\n  ground: " + tileReport(placeOf(u)) + "\n";
      if (u->isLoaded() && u->getTransport()) {
        Unit t = u->getTransport();
        r += "  its transport " + unitLabel(t) + ": " + unitState(t) + "\n";
      }
    }
    if (units.size() > 40) r += "... and " + std::to_string(units.size() - 40) + " more\n";
    r += "\n== What BlindCraft is following up\n";
    for (const auto& j : dropJobs_) {
      r += "Getting " + j.who + " #" + std::to_string(j.unit) + " out of " + j.from + " #" + std::to_string(j.transport) +
           " at " + tileText(TilePosition(j.drop)) + ", then " +
           (j.then == Then::Build ? "build " + j.build.getName() + " at " + tileText(j.buildAt)
            : j.then == Then::Move ? std::string("move")
            : j.then == Then::Attack ? std::string("attack-move")
                                    : std::string("nothing")) +
           ", " + std::to_string((ctx_.nowMs - j.sinceMs) / 1000) + " s so far, " + std::to_string(j.tries) +
           " unload tries, " + std::to_string(j.moves) + " moves\n";
    }
    for (const auto& j : buildJobs_)
      r += "Build: " + j.who + " #" + std::to_string(j.worker) + " to build " + j.type.getName() + " at " +
           tileText(j.spot) + ", " + std::to_string((ctx_.nowMs - j.sinceMs) / 1000) + " s ago\n";
    for (const auto& j : moveJobs_)
      r += "Move to " + j.where + ": " + std::to_string(j.units.size()) + " units, " +
           std::to_string((ctx_.nowMs - j.sinceMs) / 1000) + " s ago\n";
    if (dropJobs_.empty() && buildJobs_.empty() && moveJobs_.empty()) r += "Nothing\n";
  } else {
    r += "Not in a game\n";
  }
  r += "\n== The last five minutes (newest last; [-s] is seconds before this report)\n";
  r += ctx_.journal.text(ctx_.nowMs, 5 * 60 * 1000);

  // reports\BlindCraft-report-20261225-011500.txt next to BlindCraft.exe
  const std::string dir = joinPath(exeDir(), "reports");
  CreateDirectoryW(widen(dir).c_str(), nullptr);
  char stamp[32] = {};
  std::time_t now = std::time(nullptr);
  std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", std::localtime(&now));
  const std::string name = std::string("BlindCraft-report-") + stamp + ".txt";
  std::ofstream f(pathFromUtf8(joinPath(dir, name)), std::ios::binary);
  if (f) f.write(r.data(), static_cast<std::streamsize>(r.size()));
  if (!f) {
    ctx_.audio.error();
    ctx_.say("REPORT_FAILED", {joinPath(dir, name)});
    return;
  }
  f.close();
  ctx_.audio.complete();
  ctx_.say(copyToClipboard(r) ? "REPORT_SAVED" : "REPORT_SAVED_NO_CLIP", {name});
}

} // namespace bc
