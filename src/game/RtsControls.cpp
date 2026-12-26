// SPDX-License-Identifier: MIT
//
// The default controls, modelled on SoundRTS (res/ui/bindings.txt), which
// many blind RTS players know: the map is a grid of squares, Tab picks a
// target on the square, letter keys choose who you command, A steps through
// orders and Enter gives the chosen one. docs/KEYS.md has the full list;
// keep the two in step. The older BlindCraft keys ("classic") are still in
// Session.cpp, switched with Ctrl+Shift+F1.
#include <algorithm>
#include <climits>
#include <map>
#include <set>

#include "../core/Direction.h"
#include "../core/Sonify.h"
#include "../platform/Win.h"
#include "Session.h"

using namespace BWAPI;

namespace bc {

namespace {

// Units nobody commands or targets one by one.
bool isClutter(UnitType t) {
  return t == UnitTypes::Zerg_Larva || t == UnitTypes::Zerg_Egg || t == UnitTypes::Zerg_Lurker_Egg ||
         t == UnitTypes::Protoss_Interceptor || t == UnitTypes::Protoss_Scarab ||
         t == UnitTypes::Terran_Vulture_Spider_Mine || t == UnitTypes::Zerg_Cocoon ||
         t == UnitTypes::Terran_Nuclear_Missile || t.isSpell();
}

bool isResource(UnitType t) {
  return t.isMineralField() || t == UnitTypes::Resource_Vespene_Geyser;
}

// What the key said before the first comma: "Build Pylon, 100 minerals" -> "Build Pylon".
std::string orderName(const std::string& label) { return label.substr(0, label.find(", ")); }

}  // namespace

TilePosition Session::placeOf(Unit u) {
  if (u->isLoaded()) {
    Unit t = u->getTransport();
    if (t && t->exists()) return t->getTilePosition();
  }
  return u->getTilePosition();
}

// ------------------------------------------------------------------ squares

int Session::squareSize() const {
  const int s = std::atoi(ctx_.config.getString("square_size", "8").c_str());
  return std::max(4, std::min(s, 32));
}
int Session::squaresX() const { return (mapW_ + squareSize() - 1) / squareSize(); }
int Session::squaresY() const { return (mapH_ + squareSize() - 1) / squareSize(); }

TilePosition Session::squareCentre(int sx, int sy) const {
  const int s = squareSize();
  return TilePosition(std::min(sx * s + s / 2, mapW_ - 1), std::min(sy * s + s / 2, mapH_ - 1));
}

// Like SoundRTS: letters west to east, numbers south to north, so "a1" is
// the south-west corner.
std::string Session::squareName(int sx, int sy) const {
  std::string col;
  int n = sx;
  do {
    col.insert(col.begin(), char('a' + n % 26));
    n = n / 26 - 1;
  } while (n >= 0);
  return col + std::to_string(squaresY() - sy);
}

std::vector<Unit> Session::squareUnits(int sx, int sy) const {
  const int s = squareSize();
  std::vector<Unit> out;
  Player me = Broodwar->self();
  for (Unit u : Broodwar->getAllUnits()) {
    if (!u->exists() || isClutter(u->getType())) continue;
    // Your own units inside a transport count on the transport's square.
    const bool ownLoaded = u->isLoaded() && u->getPlayer() == me;
    if (!u->isVisible() && !ownLoaded) continue;
    if (u->isLoaded() && !ownLoaded) continue;
    const TilePosition p = placeOf(u);
    // Buildings count where their centre is.
    const int cx = p.x + u->getType().tileWidth() / 2, cy = p.y + u->getType().tileHeight() / 2;
    if (cx / s == sx && cy / s == sy) out.push_back(u);
  }
  return out;
}

void Session::setSquare(int sx, int sy, bool speak) {
  squareX_ = std::max(0, std::min(sx, squaresX() - 1));
  squareY_ = std::max(0, std::min(sy, squaresY() - 1));
  target_ = nullptr;
  cursor_ = squareCentre(squareX_, squareY_);
  stackIndex_ = 0;
  followCamera();
  ctx_.audio.cursorStep(d_.terrain(cursor_), rowToHz(cursor_.y, mapH_), panOf(cursor_));
  if (ctx_.config.getBool("build_layer", true) && Broodwar->self() && !Broodwar->isReplay() &&
      readyTilesInSquare(squareX_, squareY_) > 0)
    ctx_.audio.buildable(panOf(cursor_));
  if (speak) describeSquare(false);
}

void Session::moveSquare(int dx, int dy, int step) {
  const int nx = squareX_ + dx * step, ny = squareY_ + dy * step;
  if ((dx && (nx < 0 || nx >= squaresX()) && (squareX_ == 0 || squareX_ == squaresX() - 1)) ||
      (dy && (ny < 0 || ny >= squaresY()) && (squareY_ == 0 || squareY_ == squaresY() - 1))) {
    ctx_.audio.edge(panOf(cursor_));
    ctx_.say("MAP_EDGE");
    return;
  }
  setSquare(nx, ny, true);
}

// "c4: your 5 Probes, Nexus; enemy 2 Zealots; 8 Mineral Fields". With full,
// every object is listed with its details and the terrain is named.
void Session::describeSquare(bool full) {
  Player me = Broodwar->self();
  const std::string name = squareName(squareX_, squareY_);
  if (!Broodwar->isExplored(cursor_)) {
    ctx_.sayText(ctx_.t("SQUARE_UNEXPLORED", {name}));
    return;
  }
  std::map<std::string, std::pair<UnitType, int>> mine, enemy, other, res;
  std::vector<std::string> orderMine, orderEnemy, orderOther, orderRes;
  auto add = [](auto& m, auto& order, UnitType t) {
    auto& e = m[t.getName()];
    if (e.second++ == 0) {
      e.first = t;
      order.push_back(t.getName());
    }
  };
  auto units = squareUnits(squareX_, squareY_);
  for (Unit u : units) {
    const UnitType t = u->getType();
    if (isResource(t)) add(res, orderRes, t);
    else if (u->getPlayer() == me) add(mine, orderMine, t);
    else if (me && u->getPlayer() && u->getPlayer()->isEnemy(me)) add(enemy, orderEnemy, t);
    else add(other, orderOther, t);
  }
  auto list = [&](auto& m, auto& order) {
    std::string out;
    for (const auto& key : order) {
      if (!out.empty()) out += ", ";
      out += d_.counted(m[key].first, m[key].second);
    }
    return out;
  };
  std::string text = name;
  if (!mine.empty()) text += ", " + ctx_.t("SQUARE_YOURS", {list(mine, orderMine)});
  if (!enemy.empty()) text += ", " + ctx_.t("SQUARE_ENEMY", {list(enemy, orderEnemy)});
  if (!other.empty()) text += ", " + list(other, orderOther);
  if (!res.empty()) text += ", " + list(res, orderRes);
  // Under the fog of war: what was seen here before (it may have changed).
  const auto memory = rememberedOnSquare(squareX_, squareY_);
  if (!memory.empty()) {
    std::map<std::string, std::pair<UnitType, int>> seen;
    std::vector<std::string> order;
    int minerals = 0;
    for (const auto& r : memory) {
      const std::string key = (r.enemy ? "e" : "n") + r.type.getName();
      auto& e = seen[key];
      if (e.second++ == 0) {
        e.first = r.type;
        order.push_back(key);
      }
      minerals += r.resources;
    }
    std::string list;
    for (const auto& k : order) {
      std::string item = d_.counted(seen[k].first, seen[k].second);
      if (k[0] == 'e') item = ctx_.t("ENEMY_PREFIX", {item});
      list += (list.empty() ? "" : ", ") + item;
    }
    text += ", " + ctx_.t("SQUARE_SEEN_EARLIER", {list});
    if (full && minerals > 0) text += ", " + ctx_.t("SQUARE_SEEN_RESOURCES", {arg(minerals)});
  }
  if (units.empty() && memory.empty()) text += ", " + d_.terrainName(cursor_);
  else if (full) text += ". " + d_.terrainName(cursor_);
  if (!Broodwar->isVisible(cursor_) && units.empty()) text += ", " + ctx_.t("SQUARE_FOGGED");
  const std::string build = squareBuildNote(squareX_, squareY_);
  if (!build.empty()) text += ", " + build;
  if (full) {
    for (Unit u : units) {
      if (isResource(u->getType())) continue;
      text += ". " + d_.unitLine(u, false);
    }
  }
  ctx_.sayText(text);
}

// Page Up/Down and their modifiers step through squares with something of
// one kind: 0 yours, 1 enemies (Ctrl), 2 resources (Shift), 3 unexplored (Alt).
void Session::cycleSquares(int dir, int kind) {
  Player me = Broodwar->self();
  std::set<std::pair<int, int>> wanted;
  const int s = squareSize();
  if (kind == 3) {
    for (int sy = 0; sy < squaresY(); ++sy)
      for (int sx = 0; sx < squaresX(); ++sx)
        if (!Broodwar->isExplored(squareCentre(sx, sy))) wanted.insert({sy, sx});
  } else {
    if (kind == 1 || kind == 2)  // remembered under the fog of war too
      for (const auto& e : remembered_) {
        if ((kind == 1) != e.second.enemy) continue;
        const Remembered& r = e.second;
        wanted.insert({(r.tile.y + r.type.tileHeight() / 2) / s, (r.tile.x + r.type.tileWidth() / 2) / s});
      }
    for (Unit u : Broodwar->getAllUnits()) {
      if (!u->exists() || !u->isVisible() || isClutter(u->getType())) continue;
      const bool match = kind == 0   ? u->getPlayer() == me
                         : kind == 1 ? (me && u->getPlayer() && u->getPlayer()->isEnemy(me))
                                     : isResource(u->getType());
      if (!match) continue;
      const TilePosition p = u->getTilePosition();
      wanted.insert({(p.y + u->getType().tileHeight() / 2) / s, (p.x + u->getType().tileWidth() / 2) / s});
    }
  }
  if (wanted.empty()) {
    ctx_.audio.error();
    ctx_.say(kind == 0 ? "NO_SQUARES_YOURS" : kind == 1 ? "NO_SQUARES_ENEMY" : kind == 2 ? "NO_SQUARES_RESOURCES"
                                                                                   : "NO_SQUARES_UNEXPLORED");
    return;
  }
  // Nearest to your base first, like the classic Page Up/Down lists.
  std::vector<std::pair<int, int>> list(wanted.begin(), wanted.end());
  const TilePosition home = d_.home();
  std::stable_sort(list.begin(), list.end(), [&](auto a, auto b) {
    const TilePosition pa = squareCentre(a.second, a.first), pb = squareCentre(b.second, b.first);
    return home.isValid() && pa.getApproxDistance(home) < pb.getApproxDistance(home);
  });
  squareCycle_ = (squareCycle_ + dir + static_cast<int>(list.size())) % static_cast<int>(list.size());
  if (squareCycle_ < 0) squareCycle_ = 0;
  zoom_ = false;
  setSquare(list[static_cast<size_t>(squareCycle_)].second, list[static_cast<size_t>(squareCycle_)].first, true);
}

void Session::toggleZoom() {
  zoom_ = !zoom_;
  ctx_.audio.modeChange();
  if (zoom_) {
    ctx_.say("ZOOM_ON");
    speakTile(true);
  } else {
    const int s = squareSize();
    ctx_.say("ZOOM_OFF");
    setSquare(cursor_.x / s, cursor_.y / s, true);
  }
}

// ------------------------------------------------------------------ targets

void Session::cycleTarget(int dir, bool usefulOnly) {
  Player me = Broodwar->self();
  auto units = squareUnits(squareX_, squareY_);
  // Enemies first (nearest the centre), then resources, then the rest.
  const TilePosition centre = squareCentre(squareX_, squareY_);
  auto rank = [&](Unit u) {
    if (me && u->getPlayer() && u->getPlayer()->isEnemy(me)) return 0;
    if (isResource(u->getType())) return 1;
    if (u->getPlayer() == me) return u->getType().isBuilding() ? 3 : 4;
    return 2;
  };
  // Units inside a transport can't be targeted; the transport can.
  units.erase(std::remove_if(units.begin(), units.end(), [](Unit u) { return u->isLoaded(); }), units.end());
  if (usefulOnly)
    units.erase(std::remove_if(units.begin(), units.end(), [&](Unit u) { return rank(u) > 1; }), units.end());
  std::stable_sort(units.begin(), units.end(), [&](Unit a, Unit b) {
    if (rank(a) != rank(b)) return rank(a) < rank(b);
    return a->getTilePosition().getApproxDistance(centre) < b->getTilePosition().getApproxDistance(centre);
  });
  if (units.empty()) {
    ctx_.audio.error();
    ctx_.say("NO_TARGETS");
    return;
  }
  size_t i = 0;
  auto it = std::find(units.begin(), units.end(), target_);
  if (it == units.end()) i = dir > 0 ? 0 : units.size() - 1;
  else i = (static_cast<size_t>(it - units.begin()) + units.size() + static_cast<size_t>(dir)) % units.size();
  target_ = units[i];
  cursor_ = target_->getTilePosition();
  ctx_.audio.objectHere(d_.kindOf(target_), panOf(cursor_));
  ctx_.sayText(d_.unitLine(target_, false));
}

void Session::clearTarget() {
  target_ = nullptr;
  if (!zoom_) cursor_ = squareCentre(squareX_, squareY_);
  ctx_.say("TARGET_SQUARE", {squareName(squareX_, squareY_)});
}

// Ctrl on its own: everything about the target, or the whole square.
void Session::examine() {
  if (target_ && target_->exists() && target_->isVisible()) {
    ctx_.sayText(d_.unitLine(target_, true));
    return;
  }
  if (zoom_) describeCursor(true);
  else describeSquare(true);
}

// ------------------------------------------------------------------ control

bool Session::isSoldier(Unit u) const {
  const UnitType t = u->getType();
  return u->getPlayer() == Broodwar->self() && u->isCompleted() && !t.isBuilding() && !t.isWorker() &&
         !isClutter(t);
}

// R..P: each key is one kind of soldier, the same for every race, so the
// keys never move around: 0 basic infantry, 1 second infantry, 2 special
// units and spellcasters, 3 heavy ground, 4 light air, 5 heavy air,
// 6 transports and detectors. docs/KEYS.md has the table.
int Session::soldierSlot(UnitType t) {
  using namespace UnitTypes;
  static const std::map<int, int> slots = {
      {Terran_Marine, 0}, {Protoss_Zealot, 0}, {Zerg_Zergling, 0},
      {Terran_Firebat, 1}, {Protoss_Dragoon, 1}, {Zerg_Hydralisk, 1}, {Zerg_Lurker, 1},
      {Terran_Medic, 2}, {Terran_Ghost, 2}, {Protoss_High_Templar, 2}, {Protoss_Dark_Templar, 2},
      {Protoss_Dark_Archon, 2}, {Zerg_Defiler, 2}, {Zerg_Queen, 2}, {Zerg_Infested_Terran, 2},
      {Terran_Vulture, 3}, {Terran_Siege_Tank_Tank_Mode, 3}, {Terran_Siege_Tank_Siege_Mode, 3},
      {Terran_Goliath, 3}, {Protoss_Reaver, 3}, {Protoss_Archon, 3}, {Zerg_Ultralisk, 3},
      {Terran_Wraith, 4}, {Terran_Valkyrie, 4}, {Protoss_Scout, 4}, {Protoss_Corsair, 4},
      {Zerg_Mutalisk, 4}, {Zerg_Scourge, 4},
      {Terran_Battlecruiser, 5}, {Protoss_Carrier, 5}, {Protoss_Arbiter, 5}, {Zerg_Guardian, 5},
      {Zerg_Devourer, 5},
      {Terran_Dropship, 6}, {Terran_Science_Vessel, 6}, {Protoss_Shuttle, 6}, {Protoss_Observer, 6},
      {Zerg_Overlord, 6},
  };
  auto it = slots.find(t.getID());
  if (it != slots.end()) return it->second;
  // Campaign heroes and anything else: by what it is.
  if (t.isFlyer()) return (t.isDetector() || t.spaceProvided() > 0) ? 6 : (t.supplyRequired() >= 8 ? 5 : 4);
  if (t.isSpellcaster() || (t.groundWeapon() == WeaponTypes::None && t.airWeapon() == WeaponTypes::None)) return 2;
  if (t.size() == UnitSizeTypes::Large || t.isMechanical()) return 3;
  return t.groundWeapon().maxRange() > 32 ? 1 : 0;
}

void Session::controlOne(int dir, const std::string& key, const UnitPred& pred, bool local, const std::string& what) {
  typeCycleKey_.clear();
  Player me = Broodwar->self();
  if (!me) return;
  std::vector<Unit> list;
  const auto inSquare = local ? squareUnits(squareX_, squareY_) : std::vector<Unit>();
  for (Unit u : me->getUnits()) {
    if (!u->exists() || isClutter(u->getType()) || !pred(u)) continue;
    if (local && std::find(inSquare.begin(), inSquare.end(), u) == inSquare.end()) continue;
    list.push_back(u);
  }
  // In number order within each type: Zealot 1, Zealot 2, ...
  std::sort(list.begin(), list.end(), [this](Unit a, Unit b) {
    if (a->getType() != b->getType()) return a->getType().getID() < b->getType().getID();
    return unitNumber(a) < unitNumber(b);
  });
  if (list.empty()) {
    ctx_.audio.error();
    ctx_.say(local ? "NONE_HERE" : "NONE_AT_ALL", {what});
    return;
  }
  if (controlKey_ != key) {
    controlKey_ = key;
    controlIndex_ = dir > 0 ? 0 : list.size() - 1;
    // Start from the unit already commanded, if it's in this list.
    if (selection_.size() == 1) {
      auto it = std::find(list.begin(), list.end(), selection_.front());
      if (it != list.end())
        controlIndex_ = (static_cast<size_t>(it - list.begin()) + list.size() + static_cast<size_t>(dir)) % list.size();
    }
  } else {
    controlIndex_ = (controlIndex_ + list.size() + static_cast<size_t>(dir)) % list.size();
  }
  if (controlIndex_ >= list.size()) controlIndex_ = 0;
  Unit u = list[controlIndex_];
  selection_ = {u};
  ctx_.audio.select();
  voiceWhat(u);
  const TilePosition p = placeOf(u);
  const int s = squareSize();
  std::string text = unitName(u);
  const std::string st = d_.status(u);
  if (!st.empty()) text += ", " + st;
  if (!local) text += ", " + squareName(p.x / s, p.y / s);
  ctx_.sayText(text);
}

void Session::controlAll(const UnitPred& pred, bool local, const std::string& what) {
  typeCycleKey_.clear();
  Player me = Broodwar->self();
  if (!me) return;
  const auto inSquare = local ? squareUnits(squareX_, squareY_) : std::vector<Unit>();
  std::vector<Unit> list;
  for (Unit u : me->getUnits()) {
    if (!u->exists() || isClutter(u->getType()) || !pred(u)) continue;
    if (local && std::find(inSquare.begin(), inSquare.end(), u) == inSquare.end()) continue;
    list.push_back(u);
  }
  controlKey_.clear();
  if (list.empty()) {
    ctx_.audio.error();
    ctx_.say(local ? "NONE_HERE" : "NONE_AT_ALL", {what});
    return;
  }
  selection_ = list;
  ctx_.audio.select();
  voiceWhat(list.front());
  std::map<std::string, int> counts;
  std::vector<UnitType> order;
  for (Unit u : list)
    if (counts[u->getType().getName()]++ == 0) order.push_back(u->getType());
  std::string text = ctx_.t("CONTROLLING", {arg(static_cast<int>(list.size()))});
  for (UnitType t : order) text += ", " + d_.counted(t, counts[t.getName()]);
  ctx_.sayText(text);
}

void Session::cycleTypeInSlot(int slot, bool local, const std::string& key) {
  Player me = Broodwar->self();
  if (!me) return;
  // The types of this kind you have (on the square, or anywhere), most first.
  const auto inSquare = local ? squareUnits(squareX_, squareY_) : std::vector<Unit>();
  std::map<int, int> counts;
  for (Unit u : me->getUnits()) {
    if (!isSoldier(u) || soldierSlot(u->getType()) != slot) continue;
    if (local && std::find(inSquare.begin(), inSquare.end(), u) == inSquare.end()) continue;
    ++counts[u->getType().getID()];
  }
  const std::string what = ctx_.t("SLOT_" + std::to_string(slot));
  if (counts.empty()) {
    ctx_.audio.error();
    ctx_.say(local ? "NONE_HERE" : "NONE_AT_ALL", {what});
    return;
  }
  std::vector<std::pair<int, int>> types(counts.begin(), counts.end());
  std::stable_sort(types.begin(), types.end(), [](auto a, auto b) { return a.second > b.second; });
  // One stop per type, then the whole kind (when there's more than one type).
  const size_t stops = types.size() > 1 ? types.size() + 1 : 1;
  if (typeCycleKey_ != key) typeCycleIndex_ = 0;
  else typeCycleIndex_ = (typeCycleIndex_ + 1) % stops;
  const std::string keepKey = key;
  if (typeCycleIndex_ < types.size()) {
    const UnitType t(types[typeCycleIndex_].first);
    controlAll([this, t](Unit u) { return isSoldier(u) && u->getType() == t; }, local, d_.counted(t, 2));
  } else {
    controlAll([this, slot](Unit u) { return isSoldier(u) && soldierSlot(u->getType()) == slot; }, local, what);
  }
  typeCycleKey_ = keepKey;  // controlAll cleared it, like every other way of choosing units
}

// ------------------------------------------------------------------- orders

// Everything the commanded units can do, as one list: the action menu's
// orders, production, research and abilities, and for workers the build list.
std::vector<MenuItem> Session::currentOrders() {
  pruneSelection();
  std::vector<MenuItem> out;
  auto units = commandUnits();
  if (units.empty()) return out;
  Menu m = actionMenu(units);
  const std::string buildLabel = ctx_.t("ACTION_BUILD");
  for (auto& page : m.pages)
    for (auto& item : page.items)
      if (item.run && item.label != buildLabel) out.push_back(item);
  if (std::any_of(units.begin(), units.end(), [](Unit u) { return u->getType().isWorker(); })) {
    for (auto& item : buildPage().items) {
      item.label = ctx_.t("BUILD_ORDER", {item.label});
      out.push_back(std::move(item));
    }
  }
  return out;
}

void Session::setOrderFocus(const MenuItem& item) {
  orderKey_ = orderName(item.label);
  lastRunOrder_ = orderKey_;
}

void Session::announceSelectedOrder(const MenuItem& item) {
  orderKey_ = orderName(item.label);
  ctx_.audio.menuMove();
  std::string text = item.label;
  // Build orders: say straight away whether it fits where you are.
  const UnitType b = chosenBuilding();
  if (b != UnitTypes::None && !zoom_ && !target_) {
    std::string why;
    text += ". " + (fitOnSquare(b, squareX_, squareY_, &why).isValid() ? ctx_.t("BUILD_FITS_HERE")
                                                                        : why + ". " + ctx_.t("BUILD_PRESS_B"));
  } else if (b != UnitTypes::None) {
    const TilePosition p(cursor_.x - b.tileWidth() / 2, cursor_.y - b.tileHeight() / 2);
    text += ". " + (Broodwar->canBuildHere(p, b) ? ctx_.t("BUILD_FITS_HERE") : ctx_.t("BUILD_NOT_HERE_NEARBY"));
  }
  ctx_.sayText(text);
}

void Session::cycleOrder(int dir) {
  auto orders = currentOrders();
  if (orders.empty()) {
    ctx_.audio.error();
    ctx_.say(selection_.empty() ? "NO_UNITS_SELECTED" : "NO_ORDERS");
    return;
  }
  size_t i = 0;
  auto it = std::find_if(orders.begin(), orders.end(), [&](const MenuItem& o) { return orderName(o.label) == orderKey_; });
  if (it == orders.end()) i = dir > 0 ? 0 : orders.size() - 1;
  else i = (static_cast<size_t>(it - orders.begin()) + orders.size() + static_cast<size_t>(dir)) % orders.size();
  announceSelectedOrder(orders[i]);
}

void Session::runOrder(bool queue, bool previous) {
  const std::string& want = previous ? lastRunOrder_ : orderKey_;
  if (want.empty()) {
    ctx_.audio.error();
    ctx_.say(previous ? "NO_PREVIOUS_ORDER" : "CHOOSE_ORDER");
    return;
  }
  auto orders = currentOrders();
  auto it = std::find_if(orders.begin(), orders.end(), [&](const MenuItem& o) { return orderName(o.label) == want; });
  if (it == orders.end()) {
    ctx_.audio.error();
    ctx_.say("ORDER_NOT_AVAILABLE", {want});
    return;
  }
  lastRunOrder_ = want;
  queueNext_ = queue;
  it->run();
  queueNext_ = false;
}

// ------------------------------------------------------------- information

void Session::sayGameTime() {
  const int s = Broodwar->elapsedTime();
  ctx_.say("GAME_TIME", {arg(s / 60), arg(s % 60)});
}

void Session::sayHealth() {
  pruneSelection();
  if (selection_.empty()) {
    ctx_.say("NO_UNITS_SELECTED");
    return;
  }
  if (selection_.size() == 1) {
    ctx_.sayText(d_.name(selection_.front()->getType()) + ", " + d_.health(selection_.front()));
    return;
  }
  int hp = 0, maxHp = 0, hurt = 0;
  for (Unit u : selection_) {
    const UnitType t = u->getType();
    hp += u->getHitPoints() + u->getShields();
    maxHp += t.maxHitPoints() + t.maxShields();
    if (u->getHitPoints() * 2 < t.maxHitPoints()) ++hurt;
  }
  ctx_.say("GROUP_HEALTH", {arg(maxHp ? hp * 100 / maxHp : 0), arg(hurt), arg(static_cast<int>(selection_.size()))});
}

void Session::rtsHelp() {
  ctx_.say(zoom_ ? "HELP_RTS_ZOOM" : "HELP_RTS");
  ctx_.announce("HELP_REPORT");
}

// ---------------------------------------------------------------- following

// Space turned it on: keep the view on the first unit you command as it
// moves, quietly naming each new square, until you move the view yourself.
void Session::followGroup() {
  if (!follow_ || ctx_.nowMs - lastFollowMs_ < 250) return;
  lastFollowMs_ = ctx_.nowMs;
  pruneSelection();
  if (selection_.empty()) {
    follow_ = false;
    return;
  }
  const TilePosition p = placeOf(selection_.front());
  if (zoom_) {
    if (p != cursor_) {
      cursor_ = p;
      followCamera();
    }
    return;
  }
  const int sx = p.x / squareSize(), sy = p.y / squareSize();
  if (sx != squareX_ || sy != squareY_) {
    setSquare(sx, sy, false);
    ctx_.announce("FOLLOW_SQUARE", {squareName(sx, sy)});
  }
}

// --------------------------------------------------------------------- keys

bool Session::rtsKey(const KeyEvent& k) {
  Player me = Broodwar->self();
  const int vk = k.vk;
  const bool ctrl = k.ctrl, shift = k.shift, alt = k.alt;

  // Moving the view yourself, or choosing an order, stops following (Space).
  const bool movesView = vk == VK_LEFT || vk == VK_RIGHT || vk == VK_UP || vk == VK_DOWN || vk == VK_PRIOR ||
                         vk == VK_NEXT || vk == VK_TAB || vk == VK_F8 || vk == 'B' || vk == VK_OEM_3 ||
                         (vk == 'A' && !alt) || (vk == VK_HOME && ctrl) || (vk == 'M' && shift && !ctrl) ||
                         (vk >= '2' && vk <= '5' && !ctrl);
  if (movesView && follow_) {
    follow_ = false;
    ctx_.say("FOLLOW_OFF");
  }

  // ---- markers: 2 to 5 go, Ctrl+2 to 5 set (like Ctrl+Home for your base)
  if (vk >= '2' && vk <= '5' && !alt && !shift) {
    auto& m = markers_[static_cast<size_t>(vk - '2')];
    const std::string n(1, static_cast<char>(vk));
    if (ctrl) {
      m = zoom_ ? cursor_ : squareCentre(squareX_, squareY_);
      ctx_.audio.commandOk();
      ctx_.say("MARKER_SET", {n, squareName(m.x / squareSize(), m.y / squareSize())});
    } else if (!m.isValid()) {
      ctx_.audio.error();
      ctx_.say("MARKER_NONE", {n});
    } else if (zoom_) {
      target_ = nullptr;
      setCursor(m, true, true);
    } else {
      setSquare(m.x / squareSize(), m.y / squareSize(), true);
    }
    return true;
  }

  // ---- map
  if (vk == VK_LEFT || vk == VK_RIGHT || vk == VK_UP || vk == VK_DOWN) {
    const int dx = vk == VK_LEFT ? -1 : vk == VK_RIGHT ? 1 : 0;
    const int dy = vk == VK_UP ? -1 : vk == VK_DOWN ? 1 : 0;  // north is up
    if (zoom_) {
      target_ = nullptr;
      moveCursor(dx, dy, shift ? 5 : 1);
    } else {
      moveSquare(dx, dy, shift ? 5 : 1);
    }
    return true;
  }
  if (vk == VK_PRIOR || vk == VK_NEXT) {
    const int dir = vk == VK_NEXT ? 1 : -1;
    cycleSquares(dir, ctrl ? 1 : shift ? 2 : alt ? 3 : 0);
    return true;
  }
  if (vk == VK_F8) {
    toggleZoom();
    return true;
  }

  // ---- information
  if (vk == VK_OEM_2) {  // slash: SoundRTS uses Ctrl alone, which screen readers use to stop speech
    examine();
    return true;
  }
  if (!ctrl && !alt) {
    switch (vk) {
      case 'Z': if (me) ctx_.say("MINERALS_COUNT", {arg(me->minerals())}); return true;
      case 'X': if (me) ctx_.say("GAS_COUNT", {arg(me->gas())}); return true;
      case 'C':
        if (me) {
          // Each race has its own supply; say all that you have.
          std::string text;
          for (Race r : {me->getRace(), Races::Protoss, Races::Terran, Races::Zerg}) {
            if (me->supplyTotal(r) == 0 && me->supplyUsed(r) == 0) continue;
            if (text.find(d_.name(r)) != std::string::npos) continue;
            const std::string one = ctx_.t("SUPPLY_COUNT", {arg((me->supplyUsed(r) + 1) / 2), arg(me->supplyTotal(r) / 2)});
            text += (text.empty() ? "" : ". ") + d_.name(r) + " " + one;
          }
          if (text.find(". ") == std::string::npos)  // only one race: as before
            text = ctx_.t("SUPPLY_COUNT", {arg((me->supplyUsed() + 1) / 2), arg(me->supplyTotal() / 2)});
          ctx_.sayText(text);
        }
        return true;
      case 'V': sayHealth(); return true;
      case VK_SPACE:
        // Like SoundRTS: say who you command, go to them, and follow them.
        speakSelection();
        pruneSelection();
        if (!selection_.empty()) {
          follow_ = true;
          lastFollowMs_ = 0;
          followGroup();
        }
        return true;
      default: break;
    }
  }

  // ---- targets
  if (vk == VK_TAB) {
    cycleTarget(shift ? -1 : 1, ctrl);
    return true;
  }

  // ---- orders
  if (vk == 'A' && !alt) {
    cycleOrder(shift ? -1 : 1);
    return true;
  }
  if (vk == VK_RETURN) {
    runOrder(shift, false);
    return true;
  }
  if (vk == VK_BACK) {
    queueNext_ = shift;
    command('G', shift);
    queueNext_ = false;
    return true;
  }
  if (alt && vk == 'R') {
    if (lastRunOrder_.empty()) {
      ctx_.say("NO_PREVIOUS_ORDER");
    } else {
      orderKey_ = lastRunOrder_;
      ctx_.sayText(orderKey_);
    }
    return true;
  }
  if (alt && vk == 'G') {
    runOrder(shift, true);
    return true;
  }

  // ---- who you command
  auto own = [me](Unit u) { return u->getPlayer() == me; };
  auto building = [own](Unit u) { return own(u) && u->getType().isBuilding(); };
  // Buildings you give orders to: anything that trains, morphs, researches,
  // upgrades, builds an add-on (all of which show up as "what builds" some
  // type) or has an ability, like the Comsat Station's Scanner Sweep.
  static const std::set<int> makers = [] {
    std::set<int> m;
    for (UnitType t : UnitTypes::allUnitTypes()) m.insert(t.whatBuilds().first.getID());
    return m;
  }();
  auto producer = [building](Unit u) {
    const UnitType t = u->getType();
    return building(u) && (t.canProduce() || makers.count(t.getID()) || !t.researchesWhat().empty() ||
                           !t.upgradesWhat().empty() || !t.abilities().empty());
  };
  auto worker = [own](Unit u) { return own(u) && u->getType().isWorker() && u->isCompleted(); };
  auto idleWorker = [worker](Unit u) { return worker(u) && u->isIdle(); };
  auto soldier = [this](Unit u) { return isSoldier(u); };
  const std::string tWorkers = ctx_.t("WHAT_WORKERS"), tIdle = ctx_.t("WHAT_IDLE_WORKERS"),
                    tSoldiers = ctx_.t("WHAT_SOLDIERS"), tBuildings = ctx_.t("WHAT_BUILDINGS"),
                    tUnits = ctx_.t("WHAT_UNITS");
  const int dir = shift ? -1 : 1;

  if (vk == 'Q') {
    if (ctrl) controlOne(dir, "Q*", [own](Unit u) { return own(u); }, false, tUnits);
    else controlOne(dir, "Q", [own](Unit u) { return own(u); }, true, tUnits);
    return true;
  }
  if (vk == 'W') {
    if (alt) controlOne(dir, "W!", [producer](Unit u) { return producer(u) && u->isIdle(); }, false, tBuildings);
    else if (ctrl) controlOne(dir, "W*", building, false, tBuildings);
    else controlOne(dir, "W", producer, false, tBuildings);
    return true;
  }
  if (vk == 'E' && ctrl && shift && !alt) {
    workerReport();
    return true;
  }
  if (vk == 'E' || vk == VK_OEM_7) {  // E, and ' for idle workers
    const bool idle = alt || vk == VK_OEM_7;
    if (ctrl && idle) controlAll(idleWorker, false, tIdle);
    else if (ctrl) controlAll(worker, false, tWorkers);
    else if (idle) controlOne(dir, "E!", idleWorker, false, tIdle);
    else controlOne(dir, "E", worker, false, tWorkers);
    return true;
  }
  if (vk == 'D') {
    if (ctrl && alt) controlAll(idleWorker, false, tIdle);
    else if (ctrl) controlAll(worker, false, tWorkers);
    else if (alt) controlAll(idleWorker, true, tIdle);
    else controlAll(worker, true, tWorkers);
    return true;
  }
  if (vk == 'S') {
    auto both = [worker, soldier](Unit u) { return worker(u) || soldier(u); };
    if (shift || alt) controlAll(both, !ctrl, ctx_.t("WHAT_WORKERS_AND_SOLDIERS"));
    else controlAll(soldier, !ctrl, tSoldiers);
    return true;
  }
  // R T Y U I O P: one soldier of type 1..7; Ctrl: all of them.
  // F G H J K L ;: all of type 1..7 on the square; Ctrl: on the map.
  static const int kOne[] = {'R', 'T', 'Y', 'U', 'I', 'O', 'P'};
  static const int kAll[] = {'F', 'G', 'H', 'J', 'K', 'L', VK_OEM_1};
  for (int slot = 0; slot < 7; ++slot) {
    const bool one = vk == kOne[slot], all = vk == kAll[slot];
    if (!one && !all) continue;
    if (alt) return false;
    // Narrowing to one unit type of the kind: Ctrl+Shift on R..P (anywhere),
    // Shift on F..; (this square). Each press moves to the next type, then
    // back to the whole kind.
    if ((one && ctrl && shift) || (all && shift && !ctrl)) {
      cycleTypeInSlot(slot, all, std::string(one ? "type*" : "type") + char('0' + slot));
      return true;
    }
    auto ofType = [soldier, slot](Unit u) { return soldier(u) && soldierSlot(u->getType()) == slot; };
    const std::string what = ctx_.t("SLOT_" + std::to_string(slot));
    if (one && !ctrl) controlOne(dir, std::string(1, char(vk)), ofType, false, what);
    else controlAll(ofType, all && !ctrl, what);
    return true;
  }
  if (vk == '1') {  // all units of the commanded types, on the square (Ctrl: map)
    pruneSelection();
    std::set<int> types;
    for (Unit u : selection_) types.insert(u->getType().getID());
    if (types.empty()) {
      ctx_.say("NO_UNITS_SELECTED");
      return true;
    }
    controlAll([own, types](Unit u) { return own(u) && types.count(u->getType().getID()); }, !ctrl, tUnits);
    return true;
  }
  if (vk == '0') {
    clearSelection();
    return true;
  }
  if (vk >= '6' && vk <= '9') {
    if (ctrl) setGroup(vk - '0');
    else if (shift) addToGroup(vk - '0');
    else recallGroup(vk - '0');
    return true;
  }

  // ---- rally square (helper)
  if (vk == 'M' && !alt && !(ctrl && !shift)) {
    if (ctrl && shift) {
      setRally(TilePositions::Invalid);
    } else if (shift) {
      if (!rally_.isValid()) {
        ctx_.audio.error();
        ctx_.say("RALLY_NONE");
      } else {
        zoom_ = false;
        setSquare(rally_.x / squareSize(), rally_.y / squareSize(), true);
      }
    } else {
      setRally(target_ && target_->exists() ? target_->getTilePosition() : cursor_);
    }
    return true;
  }

  // ---- building layer
  if (vk == 'B' && !ctrl && !alt) {
    findBuildSquare(shift ? -1 : 1);
    return true;
  }
  if (vk == 'N' && !alt) {
    if (ctrl) {
      const bool on = !ctx_.config.getBool("build_layer", true);
      ctx_.config.setBool("build_layer", on);
      ctx_.saveConfig();
      ctx_.say(on ? "BUILD_LAYER_ON" : "BUILD_LAYER_OFF");
    } else {
      speakBuildStatus();
    }
    return true;
  }

  // ---- everything else
  switch (vk) {
    case VK_ESCAPE:
      if (target_) clearTarget();
      else if (zoom_) toggleZoom();
      else if (chosenBuilding() != UnitTypes::None) {
        orderKey_.clear();
        ctx_.say("BUILD_ORDER_CLEARED");
      } else ctx_.speech.stop();
      return true;
    case VK_F1: rtsHelp(); return true;
    case VK_F2: if (shift) ctx_.speech.previous(); else ctx_.speech.repeatLast(); return true;
    case VK_F3: sayGameTime(); return true;
    case VK_F4: speakProduction(); return true;
    case VK_F5: ctx_.speech.previous(); return true;
    case VK_F6: ctx_.speech.repeatLast(); return true;
    case VK_F9:  // like SoundRTS's F9 (objectives): what this game is about
      if (shift) speakEnemies();
      else openMapInfo();
      return true;
    case VK_PAUSE: togglePause(); return true;
    case VK_HOME:
      if (ctrl) {
        const TilePosition home = d_.home();
        if (home.isValid()) {
          zoom_ = false;
          setSquare(home.x / squareSize(), home.y / squareSize(), true);
        }
        return true;
      }
      [[fallthrough]];
    case VK_END: case VK_ADD: case VK_SUBTRACT: {
      const bool up = vk == VK_HOME || vk == VK_ADD;
      ctx_.audio.setVolume(ctx_.audio.volume() + (up ? 0.1f : -0.1f));
      ctx_.config.set("volume", std::to_string(ctx_.audio.volume()));
      ctx_.saveConfig();
      ctx_.say("VOLUME", {arg(static_cast<int>(ctx_.audio.volume() * 100 + 0.5f))});
      return true;
    }
    case VK_OEM_3:  // backquote: the last alert
      if (lastAlert_.isValid()) {
        zoom_ = false;
        setSquare(lastAlert_.x / squareSize(), lastAlert_.y / squareSize(), true);
      } else {
        ctx_.say("NO_ALERT");
      }
      return true;
    case VK_OEM_PLUS: if (ctrl) { changeSpeed(+1); return true; } return false;
    case VK_OEM_MINUS: if (ctrl) { changeSpeed(-1); return true; } return false;
    case VK_F12:
      if (ctrl && shift) {
        writeMissingTranslations();
      } else if (ctrl) {
        cycleLanguage();
      } else {
        std::string label = ctx_.speech.cycle();
        ctx_.config.set("speech", ctx_.speech.currentId());
        ctx_.saveConfig();
        ctx_.say("SPEECH_SWITCHED", {label});
      }
      return true;
    case 'M':
      if (ctrl) {
        const bool on = !ctx_.audio.enabled();
        ctx_.audio.setEnabled(on);
        ctx_.config.setBool("sounds", on);
        ctx_.saveConfig();
        ctx_.say(on ? "SOUNDS_ON" : "SOUNDS_OFF");
        return true;
      }
      return false;
    default: return false;
  }
}

} // namespace bc
