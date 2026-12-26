// SPDX-License-Identifier: MIT
//
// Information keys (R, Q, E, L) and game controls (pause, speed, language).
#include <algorithm>
#include <fstream>
#include <map>

#include "Session.h"

using namespace BWAPI;

namespace bc {

void Session::speakResources() {
  Player me = Broodwar->self();
  if (!me) return;
  const int used = me->supplyUsed(), total = me->supplyTotal();
  // Supply is doubled internally; show it the way StarCraft does.
  ctx_.say("RESOURCES", {arg(me->minerals()), arg(me->gas()), arg((used + 1) / 2), arg(total / 2)});
}

void Session::speakProduction() {
  Player me = Broodwar->self();
  if (!me) return;
  std::vector<std::string> lines;
  int idleProducers = 0;
  for (Unit u : me->getUnits()) {
    const UnitType t = u->getType();
    if (!t.isBuilding() && !u->isMorphing()) continue;
    std::string st;
    if (!u->isCompleted()) {
      st = d_.status(u);
    } else if (u->isTraining() || u->isResearching() || u->isUpgrading() || u->isMorphing() ||
               (u->getAddon() && !u->getAddon()->isCompleted())) {
      st = d_.status(u);
    } else if (t.canProduce() && !t.producesLarva()) {
      ++idleProducers;
      continue;
    } else {
      continue;
    }
    if (!st.empty()) lines.push_back(d_.name(t) + ", " + st);
    if (lines.size() >= 12) break;
  }
  std::string text = lines.empty() ? ctx_.t("NOTHING_IN_PRODUCTION") : "";
  for (const auto& l : lines) {
    if (!text.empty()) text += ". ";
    text += l;
  }
  if (idleProducers) text += ". " + ctx_.t("IDLE_PRODUCERS", {arg(idleProducers)});
  ctx_.sayText(text);
}

void Session::speakEnemies() {
  Player me = Broodwar->self();
  if (!me) return;
  std::map<std::string, std::pair<UnitType, int>> counts;
  Unit nearest = nullptr;
  int nearestDist = 1 << 30;
  const TilePosition home = d_.home();
  for (Player p : Broodwar->enemies()) {
    for (Unit u : p->getUnits()) {
      if (!u->isVisible() || ignoredType(u->getType())) continue;
      auto& c = counts[u->getType().getName()];
      c.first = u->getType();
      ++c.second;
      const int dist = home.isValid() ? u->getTilePosition().getApproxDistance(home) : 0;
      if (dist < nearestDist) {
        nearestDist = dist;
        nearest = u;
      }
    }
  }
  if (counts.empty()) {
    ctx_.say("NO_ENEMIES_VISIBLE");
    return;
  }
  std::vector<std::pair<UnitType, int>> list;
  for (auto& kv : counts) list.push_back(kv.second);
  std::sort(list.begin(), list.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
  std::string text = ctx_.t("ENEMIES_VISIBLE");
  for (auto& e : list) text += ", " + d_.counted(e.first, e.second);
  if (nearest) text += ". " + ctx_.t("NEAREST_ENEMY", {d_.name(nearest->getType()), d_.where(nearest->getTilePosition())});
  ctx_.sayText(text);
}

void Session::speakLocation() {
  ctx_.sayText(d_.where(cursor_) + ", " + d_.coordinates(cursor_) + ", " + d_.terrainName(cursor_));
}

void Session::togglePause() {
  if (Broodwar->isPaused()) {
    Broodwar->resumeGame();
    ctx_.say("GAME_RESUMED");
  } else {
    Broodwar->pauseGame();
    ctx_.say("GAME_PAUSED");
  }
}

void Session::changeSpeed(int dir) {
  // StarCraft's named speeds, in milliseconds per frame.
  static const int speeds[] = {167, 111, 83, 67, 56, 48, 42};
  static const char* names[] = {"SPEED_SLOWEST", "SPEED_SLOWER", "SPEED_SLOW", "SPEED_NORMAL",
                                "SPEED_FAST",    "SPEED_FASTER", "SPEED_FASTEST"};
  if (Broodwar->isMultiplayer()) {
    ctx_.audio.error();
    ctx_.say("SPEED_MULTIPLAYER");
    return;
  }
  if (speedIndex_ == 0 && dir != 0) speedIndex_ = 7;  // first press starts from Fastest
  speedIndex_ = std::max(1, std::min(7, speedIndex_ + dir));
  Broodwar->setLocalSpeed(speeds[speedIndex_ - 1]);
  ctx_.say("SPEED_SET", {ctx_.t(names[speedIndex_ - 1])});
}

void Session::cycleLanguage() {
  auto langs = ctx_.availableLanguages();
  if (langs.empty()) {
    ctx_.say("NO_LANGUAGES");
    return;
  }
  auto it = std::find(langs.begin(), langs.end(), ctx_.langCode);
  const size_t next = it == langs.end() ? 0 : (static_cast<size_t>(it - langs.begin()) + 1) % langs.size();
  if (ctx_.loadLanguage(langs[next])) {
    reloadQuickKeyMap();
    ctx_.config.set("language", langs[next]);
    ctx_.saveConfig();
    const std::string& n = ctx_.tr.primary().name;
    ctx_.say("LANGUAGE_CHANGED", {n.empty() ? langs[next] : n});
  }
}

void Session::writeMissingTranslations() {
  if (ctx_.langCode == "en") {
    ctx_.say("MISSING_NONE_ENGLISH");
    return;
  }
  const std::string path = ctx_.langDir + "/missing_" + ctx_.langCode + ".txt";
  std::ofstream f(pathFromUtf8(path), std::ios::binary | std::ios::trunc);
  const std::string report = ctx_.tr.missingReport();
  f.write(report.data(), static_cast<std::streamsize>(report.size()));
  ctx_.say(f ? "MISSING_WRITTEN" : "MISSING_FAILED", {path});
}

} // namespace bc
