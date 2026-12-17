// BlindCraft - everything that happens during one match.
// SPDX-License-Identifier: MIT
#pragma once

#include <BWAPI.h>

#include <array>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "../core/EventBatcher.h"
#include "Context.h"
#include "Describe.h"
#include "Menu.h"

namespace bc {

class Session {
 public:
  explicit Session(Context& ctx);

  void onStart();
  void onFrame();
  void onEnd(bool isWinner);
  void onEvent(const BWAPI::Event& e);
  void onKey(const KeyEvent& k);

 private:
  enum class Mode { Navigate, Select };
  enum class Filter { Map, OwnBuildings, OwnUnits, Enemies, Resources, IdleWorkers, Count };

  // ---- keys (Session.cpp)
  bool globalKey(const KeyEvent& k);
  void navigateKey(const KeyEvent& k);
  void selectKey(const KeyEvent& k);
  void help();
  void setMode(Mode m);

  // ---- cursor & navigation (Navigation.cpp)
  void moveCursor(int dx, int dy, int step);
  void setCursor(BWAPI::TilePosition p, bool speak, bool sound);
  void describeCursor(bool full);
  void speakTile(bool terrainChanged);
  void jumpInDirection(int dx, int dy);
  void cycleFilterList(int dir);
  void cycleFilter();
  bool matchesFilter(BWAPI::Unit u, Filter f) const;
  std::vector<BWAPI::Unit> filterUnits(Filter f) const;
  void cycleUnitAtCursor(int dir);
  BWAPI::Unit unitAtCursor() const;  // the focused one of the stack
  void followCamera();
  float panOf(BWAPI::TilePosition p) const;  // map-wide pan
  float panRelative(BWAPI::TilePosition p) const;  // relative to cursor

  // ---- selection (Selection.cpp)
  void toggleSelect(BWAPI::Unit u);
  void selectSameTypeNearCursor();
  void clearSelection();
  void pruneSelection();
  std::vector<BWAPI::Unit> commandUnits() const;  // selection, or unit at cursor
  void speakSelection();
  void setGroup(int g);
  void recallGroup(int g);
  void addToGroup(int g);
  void buildCategories();
  void speakCategoryUnit();

  // ---- commands & menus (Commands.cpp)
  void command(char which, bool queue);
  void openActionMenu();
  void openBuildMenu();
  void openProductionMenu();
  void openMenu(Menu m) { menus_.push(std::move(m)); }
  BWAPI::Unit pickWorker(BWAPI::UnitType building) const;
  void placeBuilding(BWAPI::Unit worker, BWAPI::UnitType type);
  void train(BWAPI::UnitType type);
  void research(BWAPI::TechType tech);
  void upgrade(BWAPI::UpgradeType up);
  void useTech(BWAPI::TechType tech);
  void reportResult(bool ok, const std::string& okText);

  // ---- information keys (Info.cpp)
  void speakResources();
  void speakProduction();
  void speakEnemies();
  void speakLocation();
  void togglePause();
  void changeSpeed(int dir);
  void cycleLanguage();
  void writeMissingTranslations();

  // ---- events & alerts (Events.cpp)
  void tick();  // about once a second
  void flushBatches();
  void checkUnderAttack();
  void checkSupply();
  void checkIdleWorkers();
  void checkResearch();
  void unitReady(BWAPI::Unit u);
  bool ignoredType(BWAPI::UnitType t) const;

  Context& ctx_;
  Describer d_;
  Mode mode_ = Mode::Navigate;
  Filter filter_ = Filter::Map;
  MenuStack menus_;

  BWAPI::TilePosition cursor_{0, 0};
  int mapW_ = 0, mapH_ = 0;
  size_t stackIndex_ = 0;      // which unit of a stack N has focused
  int filterListIndex_ = -1;   // PageUp/PageDown position

  std::vector<BWAPI::Unit> selection_;
  std::array<std::vector<BWAPI::Unit>, 10> groups_;
  std::array<BWAPI::TilePosition, 3> bookmarks_{};
  std::array<bool, 3> bookmarkSet_{};
  BWAPI::TilePosition lastAlert_ = BWAPI::TilePositions::Invalid;
  int lastGroupKey_ = -1;
  uint64_t lastGroupMs_ = 0;

  struct Category {
    std::string label;
    std::vector<BWAPI::Unit> units;
  };
  std::vector<Category> categories_;
  size_t catIndex_ = 0, unitIndex_ = 0;

  EventBatcher batcher_{1200};
  Cooldown attackCooldown_{15000};
  Cooldown chatterCooldown_{20000};
  std::set<int> seenEnemies_;
  std::set<std::pair<int, int>> announcedReady_;  // (unit id, type id)
  std::set<int> researched_;
  std::map<int, int> upgradeLevels_;
  int lastIdleWorkers_ = 0;
  bool supplyBlocked_ = false;
  uint64_t lastTickMs_ = 0;
  int speedIndex_ = 0;
};

} // namespace bc
