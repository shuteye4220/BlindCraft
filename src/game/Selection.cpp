// SPDX-License-Identifier: MIT
//
// BlindCraft keeps its own selection (BWAPI clients can't change the game's
// selection box). Orders go to the selected units; with nothing selected
// they go to your unit under the cursor.
#include <algorithm>
#include <map>

#include "Session.h"

using namespace BWAPI;

namespace bc {

namespace {
constexpr size_t kMaxSelection = 255;  // far more than StarCraft's 12; we order units one by one
}

void Session::toggleSelect(Unit u) {
  if (!u || !u->exists()) {
    ctx_.audio.error();
    ctx_.say("NO_UNITS_HERE");
    return;
  }
  if (u->getPlayer() != Broodwar->self()) {
    ctx_.audio.error();
    ctx_.say("NOT_YOURS", {d_.name(u->getType())});
    return;
  }
  auto it = std::find(selection_.begin(), selection_.end(), u);
  if (it != selection_.end()) {
    selection_.erase(it);
    ctx_.audio.deselect();
    ctx_.say("UNIT_DESELECTED", {d_.name(u->getType()), arg(static_cast<int>(selection_.size()))});
    return;
  }
  if (selection_.size() >= kMaxSelection) {
    ctx_.audio.error();
    return;
  }
  selection_.push_back(u);
  ctx_.audio.select();
  voiceWhat(u);
  ctx_.say("UNIT_SELECTED", {d_.name(u->getType()), arg(static_cast<int>(selection_.size()))});
}

void Session::selectSameTypeNearCursor() {
  Unit pivot = unitAtCursor();
  if (!pivot || !Broodwar->self() || pivot->getPlayer() != Broodwar->self()) {
    ctx_.audio.error();
    ctx_.say("NO_UNITS_HERE");
    return;
  }
  const UnitType t = pivot->getType();
  const Position centre(cursor_.x * 32 + 16, cursor_.y * 32 + 16);
  int added = 0;
  for (Unit u : Broodwar->self()->getUnits()) {
    if (u->getType() != t || u->getDistance(centre) > 12 * 32) continue;
    if (std::find(selection_.begin(), selection_.end(), u) != selection_.end()) continue;
    if (selection_.size() >= kMaxSelection) break;
    selection_.push_back(u);
    ++added;
  }
  ctx_.audio.select();
  ctx_.say("TYPE_SELECTED", {d_.counted(t, added), arg(static_cast<int>(selection_.size()))});
}

void Session::clearSelection() {
  selection_.clear();
  ctx_.audio.deselect();
  ctx_.say("SELECTION_CLEARED");
}

void Session::pruneSelection() {
  auto dead = [](Unit u) { return !u || !u->exists() || u->getPlayer() != Broodwar->self(); };
  selection_.erase(std::remove_if(selection_.begin(), selection_.end(), dead), selection_.end());
  for (auto& g : groups_) g.erase(std::remove_if(g.begin(), g.end(), dead), g.end());
}

std::vector<Unit> Session::commandUnits() const {
  std::vector<Unit> result;
  for (Unit u : selection_)
    if (u->exists()) result.push_back(u);
  if (result.empty()) {
    Unit u = unitAtCursor();
    if (u && u->getPlayer() == Broodwar->self()) result.push_back(u);
  }
  // Whoever you command is watched for the bug report (the first few of a
  // big group are enough to see what went wrong).
  for (size_t i = 0; i < result.size() && i < 12; ++i) watch(result[i]);
  return result;
}

void Session::speakSelection() {
  pruneSelection();
  if (selection_.empty()) {
    ctx_.say("NO_UNITS_SELECTED");
    return;
  }
  if (selection_.size() == 1) {
    ctx_.sayText(d_.unitLine(selection_.front(), true));
    return;
  }
  std::map<std::string, int> counts;
  std::vector<UnitType> order;
  for (Unit u : selection_) {
    if (counts[u->getType().getName()]++ == 0) order.push_back(u->getType());
  }
  std::string text = ctx_.t("SELECTED_COUNT", {arg(static_cast<int>(selection_.size()))});
  for (UnitType t : order) text += ", " + d_.counted(t, counts[t.getName()]);
  ctx_.sayText(text);
}

void Session::setGroup(int g) {
  pruneSelection();
  auto units = commandUnits();
  if (units.empty()) {
    ctx_.audio.error();
    ctx_.say("NO_UNITS_SELECTED");
    return;
  }
  groups_[static_cast<size_t>(g)] = units;
  ctx_.audio.select();
  ctx_.say("GROUP_SET", {arg(g), arg(static_cast<int>(units.size()))});
}

void Session::addToGroup(int g) {
  pruneSelection();
  auto& group = groups_[static_cast<size_t>(g)];
  int added = 0;
  for (Unit u : commandUnits()) {
    if (std::find(group.begin(), group.end(), u) == group.end()) {
      group.push_back(u);
      ++added;
    }
  }
  ctx_.audio.select();
  ctx_.say("GROUP_ADDED", {arg(added), arg(g), arg(static_cast<int>(group.size()))});
}

void Session::recallGroup(int g) {
  pruneSelection();
  const auto& group = groups_[static_cast<size_t>(g)];
  if (group.empty()) {
    ctx_.audio.error();
    ctx_.say("GROUP_EMPTY", {arg(g)});
    return;
  }
  // Pressing the number twice quickly jumps the cursor to the group, like
  // double-tapping a group key in StarCraft centres the camera on it.
  const bool twice = lastGroupKey_ == g && ctx_.nowMs - lastGroupMs_ < 600;
  lastGroupKey_ = g;
  lastGroupMs_ = ctx_.nowMs;
  selection_ = group;
  ctx_.audio.select();
  voiceWhat(group.front());
  if (twice) {
    setCursor(group.front()->getTilePosition(), false, true);
    ctx_.sayText(ctx_.t("GROUP_JUMP", {arg(g)}) + ", " + d_.where(cursor_));
    return;
  }
  std::map<std::string, int> counts;
  std::vector<UnitType> order;
  for (Unit u : group)
    if (counts[u->getType().getName()]++ == 0) order.push_back(u->getType());
  std::string text = ctx_.t("GROUP_SELECTED", {arg(g)});
  for (UnitType t : order) text += ", " + d_.counted(t, counts[t.getName()]);
  ctx_.sayText(text);
}

void Session::buildCategories() {
  const std::string keep = catIndex_ < categories_.size() ? categories_[catIndex_].label : "";
  categories_.clear();
  Player me = Broodwar->self();
  if (!me) return;
  Category army{ctx_.t("CAT_ARMY"), {}}, workers{ctx_.t("CAT_WORKERS"), {}},
      idle{ctx_.t("CAT_IDLE_WORKERS"), {}};
  std::map<std::string, Category> units, buildings;
  for (Unit u : me->getUnits()) {
    const UnitType t = u->getType();
    if (ignoredType(t) || t == UnitTypes::Zerg_Larva) continue;
    const std::string label = d_.name(t);
    if (t.isBuilding()) {
      auto& c = buildings[label];
      c.label = label;
      c.units.push_back(u);
      continue;
    }
    if (t.isWorker()) {
      workers.units.push_back(u);
      if (u->isCompleted() && u->isIdle()) idle.units.push_back(u);
    } else if (u->isCompleted() && t != UnitTypes::Zerg_Egg && t != UnitTypes::Zerg_Cocoon &&
               t != UnitTypes::Zerg_Lurker_Egg && t != UnitTypes::Zerg_Overlord) {
      army.units.push_back(u);
    }
    auto& c = units[label];
    c.label = label;
    c.units.push_back(u);
  }
  // Within each category, nearest to home first.
  const TilePosition home = d_.home();
  auto byHome = [&](Category& c) {
    std::sort(c.units.begin(), c.units.end(), [&](Unit a, Unit b) {
      return a->getTilePosition().getApproxDistance(home) < b->getTilePosition().getApproxDistance(home);
    });
  };
  for (Category* c : {&army, &workers, &idle}) {
    if (!c->units.empty()) {
      byHome(*c);
      categories_.push_back(std::move(*c));
    }
  }
  for (auto& kv : units) {
    byHome(kv.second);
    categories_.push_back(std::move(kv.second));
  }
  for (auto& kv : buildings) {
    byHome(kv.second);
    categories_.push_back(std::move(kv.second));
  }
  catIndex_ = 0;
  for (size_t i = 0; i < categories_.size(); ++i)
    if (categories_[i].label == keep) catIndex_ = i;
  if (unitIndex_ >= (categories_.empty() ? 0 : categories_[catIndex_].units.size())) unitIndex_ = 0;
}

void Session::speakCategoryUnit() {
  if (categories_.empty()) {
    ctx_.say("NO_UNITS_AVAILABLE");
    return;
  }
  Category& c = categories_[catIndex_];
  // Drop units that died since the list was built.
  c.units.erase(std::remove_if(c.units.begin(), c.units.end(), [](Unit u) { return !u->exists(); }),
                c.units.end());
  if (c.units.empty()) {
    ctx_.say("CATEGORY_EMPTY", {c.label});
    return;
  }
  if (unitIndex_ >= c.units.size()) unitIndex_ = 0;
  Unit u = c.units[unitIndex_];
  // Moving through units moves the cursor with them.
  setCursor(u->getTilePosition(), false, false);
  const bool selected = std::find(selection_.begin(), selection_.end(), u) != selection_.end();
  std::string text = ctx_.t("CATEGORY_ITEM", {c.label, arg(static_cast<int>(unitIndex_ + 1)),
                                              arg(static_cast<int>(c.units.size()))});
  const std::string details = d_.unitDetails(u, true);
  if (!details.empty()) text += ", " + details;
  if (selected) text += ", " + ctx_.t("ALREADY_SELECTED");
  ctx_.sayText(text);
}

} // namespace bc
