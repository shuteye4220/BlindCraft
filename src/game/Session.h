// BlindCraft - everything that happens during one match.
// SPDX-License-Identifier: MIT
#pragma once

#include <BWAPI.h>

#include <array>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "../core/EventBatcher.h"
#include "../core/KeyMap.h"
#include "Context.h"
#include "Describe.h"
#include "Menu.h"
#include "UnitVoices.h"

namespace bc {

class Session {
 public:
  explicit Session(Context& ctx);
  ~Session() { silenceMovement(); }
  Session(const Session&) = delete;
  Session& operator=(const Session&) = delete;

  void onStart();
  void onFrame();
  // F10: BlindCraft's spoken replacement for StarCraft's game menu.
  void openGameMenu();
  // Set when the player chose "Exit StarCraft"; main() closes it.
  bool exitRequested() const { return exitRequested_; }
  void setRtsControls(bool on);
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
  // Zerg: morph up to `count` larvae at once (as many as you can afford),
  // from the commanded Hatcheries first, like selecting several larvae.
  void trainFromLarvae(BWAPI::UnitType type, int count);
  std::vector<BWAPI::Unit> freeLarvae() const;
  // Why `t` can't be made right now ("needs a Machine Shop on this Factory,
  // not enough gas"), or "" if it can. `producer` may be null.
  std::string whyUnavailable(BWAPI::UnitType t, BWAPI::Unit producer) const;
  // Transports: a transport or Bunker of yours with room for `u`, nearest first.
  BWAPI::Unit transportFor(BWAPI::Unit u) const;
  Menu actionMenu(const std::vector<BWAPI::Unit>& units);
  void openBuildMenu();
  MenuPage buildPage();
  void openProductionMenu();
  void openMenu(Menu m) { menus_.push(std::move(m)); }
  BWAPI::Unit pickWorker(BWAPI::UnitType building) const;
  void placeBuilding(BWAPI::Unit worker, BWAPI::UnitType type);
  void train(BWAPI::UnitType type);
  void research(BWAPI::TechType tech);
  void upgrade(BWAPI::UpgradeType up);
  void useTech(BWAPI::TechType tech);
  void reportResult(bool ok, const std::string& okText);
  // A sentence for the journal: BWAPI's last error, in its own words.
  static std::string bwapiError();

  // ---- information keys (Info.cpp)
  void speakResources();
  void speakProduction();
  void speakEnemies();
  void speakLocation();
  void togglePause();
  void changeSpeed(int dir);
  void cycleLanguage();
  void writeMissingTranslations();

  // ---- custom keys (KeyBindings.cpp), Sound RTS controls only
  struct Binding {
    int group;          // menu page
    std::string label;  // already translated
    uint32_t def;       // default KeyCombo code
  };
  std::vector<Binding> rtsBindings() const;
  void loadKeyRemap();
  void saveKeyRemap();
  uint32_t physicalFor(uint32_t logical) const;  // the key that does this action now
  void openKeyBindings(size_t page = 0, size_t item = 0);
  bool captureKey(const KeyEvent& k);  // true while waiting for a new key
  void applyRemap(KeyEvent& k) const;
  std::map<uint32_t, uint32_t> remap_;  // key pressed -> the default key it acts as
  bool capturing_ = false;
  uint32_t captureFor_ = 0;
  std::string captureLabel_;
  size_t capturePage_ = 0, captureItem_ = 0;

  // Where a unit really is: a loaded unit is where its transport is.
  static BWAPI::TilePosition placeOf(BWAPI::Unit u);

  // ---- fog of war memory (Tracking.cpp), as StarCraft shows it: resources
  // on explored ground, and enemy buildings where you last saw them.
  struct Remembered {
    BWAPI::UnitType type;
    BWAPI::TilePosition tile;
    int resources = 0;
    bool enemy = false;
  };
  std::map<int, Remembered> remembered_;  // unit id -> last sight
  void updateFogMemory();
  // Things remembered on the square that can't be seen right now.
  std::vector<Remembered> rememberedOnSquare(int sx, int sy) const;

  // ---- following and markers (RtsControls.cpp)
  bool follow_ = false;  // Space: the view follows who you command, like SoundRTS
  uint64_t lastFollowMs_ = 0;
  void followGroup();
  std::array<BWAPI::TilePosition, 4> markers_{{BWAPI::TilePositions::Invalid, BWAPI::TilePositions::Invalid,
                                               BWAPI::TilePositions::Invalid, BWAPI::TilePositions::Invalid}};

  // ---- unit numbers and build orders (Tracking.cpp)
  // Each of your units keeps a number for its type, like SoundRTS's
  // "zealot1": the lowest free one when it appears, so a new Zealot takes
  // the number of one that died.
  static int numberFamily(BWAPI::UnitType t);
  void assignNumbers();
  int unitNumber(BWAPI::Unit u);
  std::string unitName(BWAPI::Unit u);
  std::map<int, int> unitNum_, unitFamily_;   // unit id -> number, number family
  std::map<int, std::set<int>> usedNums_;     // family -> numbers in use
  // Build orders followed until the building starts or the worker gives up.
  struct BuildJob {
    int worker = 0;
    BWAPI::UnitType type;
    BWAPI::TilePosition spot;
    uint64_t sinceMs = 0;
    std::string who;  // "Probe 12", as it was when ordered
  };
  std::vector<BuildJob> buildJobs_;
  void trackBuild(BWAPI::Unit worker, BWAPI::UnitType type, BWAPI::TilePosition spot);
  bool buildStarted(BWAPI::Unit building);  // true if it answered a tracked order
  void checkBuildJobs();
  bool hasBuildJob(int workerId) const;
  void workerReport();
  std::map<int, int> gasHome_;  // worker id -> the refinery it works
  std::map<int, int> carried_;  // transport id -> how many it held last second
  // Groups sent somewhere get a spot each, spread over the square, so big
  // units don't crowd one point; the order is then followed until they stop.
  std::vector<BWAPI::Position> spreadSpots(const std::vector<BWAPI::Unit>& units, BWAPI::TilePosition centre,
                                           int radius) const;
  struct MoveJob {
    std::vector<std::pair<int, BWAPI::Position>> units;  // unit id, its spot
    std::string where;
    uint64_t sinceMs = 0;
  };
  std::vector<MoveJob> moveJobs_;
  void trackMove(const std::vector<BWAPI::Unit>& units, const std::vector<BWAPI::Position>& spots,
                 const std::string& where);
  void checkMoveJobs();
  void helperMerge();
  void checkTransports();

  // ---- getting units out of transports (Transports.cpp)
  // Where a passenger can stand if let out near `around`: walkable ground with
  // no building on it, nearest first within 10 tiles; Invalid if none.
  BWAPI::Position dropSpot(BWAPI::Position around) const;
  enum class Then { Nothing, Build, Move, Attack };
  struct DropJob {
    int unit = 0, transport = 0;
    BWAPI::Position drop;
    Then then = Then::Nothing;
    BWAPI::UnitType build;
    BWAPI::TilePosition buildAt;
    BWAPI::Position goTo;
    uint64_t sinceMs = 0, arrivedMs = 0, triedMs = 0;
    int tries = 0, moves = 0;
    std::string who, from;  // "Probe 3", "Shuttle 1", as they were when ordered
  };
  std::vector<DropJob> dropJobs_;
  // Lets loaded `u` out near `around` (a flying transport carries it there
  // first), then builds, moves or attack-moves if asked, and says how it
  // went. False (and says why) if it can't start.
  bool dropOff(BWAPI::Unit u, BWAPI::Position around, Then then,
               BWAPI::UnitType build = BWAPI::UnitTypes::None,
               BWAPI::TilePosition buildAt = BWAPI::TilePositions::Invalid,
               BWAPI::Position goTo = BWAPI::Positions::Invalid, bool sendTransport = true);
  void cancelDropJobs(const std::vector<BWAPI::Unit>& units);
  void checkDropJobs();  // a few times a second

  // ---- footsteps and engine sounds (Movement.cpp)
  void movementSounds();   // every other frame
  void silenceMovement();  // fades out the hums (game over, sounds off)
  void openMovementSounds(size_t at = 0, bool reopen = false);  // reopen: quietly, after a change
  int nextStepFrame_[2][5] = {};  // [who you command, enemies][gait]: when the next step falls

  // ---- bug reports (Diagnostics.cpp)
  // Units you commanded lately, their transports and passengers: what they
  // do is noted in the journal whenever it changes.
  void watch(BWAPI::Unit u) const;
  void watchUnits();
  std::string unitLabel(BWAPI::Unit u);   // "Probe 3 #57"
  std::string unitState(BWAPI::Unit u);   // order, place, transport... in BWAPI's words
  std::string tileReport(BWAPI::TilePosition t) const;
  void writeReport();  // Ctrl+Shift+F2
  mutable std::map<int, uint64_t> watched_;  // unit id -> watch until (ms)
  std::map<int, std::string> watchState_;    // unit id -> its last noted state
  int lastWatchFrame_ = -1;

  // ---- StarCraft's own sounds for BlindCraft's cues (GameSounds.cpp)
  void loadCueSounds();
  void openSoundPicker(size_t at = 0);
  void openSoundFolders(int cue, size_t page = 0, size_t item = 0);
  std::string cueSetting(int cue) const;  // "" default, "tone", or a path
  // StarCraft's "building placed" sound for the building's race, when a
  // build order is accepted (before the worker gets there).
  void playPlacedSound(BWAPI::UnitType building, BWAPI::TilePosition spot);
  std::map<int, std::shared_ptr<const std::vector<float>>> placedByRace_;
  bool placedSearched_ = false;

  // ---- optional helpers (Helpers.cpp), all off unless switched on
  bool helperOn(const char* name) const;
  void runHelpers();
  void helperWorkers();
  void helperProduce();
  void helperSupply();
  void helperBattles();
  void helperDefend();
  std::map<int, uint64_t> defendOrderedMs_;  // unit id -> when Defend last sent it
  std::map<int, BWAPI::TilePosition> defendHome_;  // where Defend found it; it stays near
  std::map<int, std::pair<int, uint64_t>> gasSent_;  // worker id -> (refinery id, when sent)
  // A Battle-summary area containing this tile counts the death; true if
  // it did (then the usual lost/killed announcement is skipped).
  bool battleDeath(BWAPI::Unit u);
  void rallyNewUnit(BWAPI::Unit u);
  void setRally(BWAPI::TilePosition p);
  void toggleKeepTraining(BWAPI::UnitType producer, BWAPI::UnitType t, const std::vector<BWAPI::Unit>& units);
  BWAPI::TilePosition autoSpot(BWAPI::UnitType type, BWAPI::TilePosition around, BWAPI::Unit worker) const;
  void noteManual(const std::vector<BWAPI::Unit>& units, bool manual);
  void openHelpersMenu(size_t at = 0);
  // Practice (single player): StarCraft's own cheat codes, sent as chat.
  void openPracticeMenu(size_t at = 0);
  std::set<std::string> cheatsOn_;  // toggles StarCraft flips each time the code is sent
  std::string battleList(const std::vector<BWAPI::Unit>& units) const;
  std::set<int> manual_;                    // workers the player sent somewhere themselves
  std::map<int, BWAPI::UnitType> keepTraining_;  // building id -> what it keeps making
  void helperSupplyFor(BWAPI::Race race);
  std::map<int, bool> supplyWarned_;           // per race
  std::map<int, uint64_t> lastSupplyBuildMs_;  // per race
  BWAPI::TilePosition rally_ = BWAPI::TilePositions::Invalid;
  struct Battle {
    int sx = 0, sy = 0;
    uint64_t startMs = 0, reportMs = 0, activeMs = 0;
    int lost = 0, killed = 0;
  };
  std::vector<Battle> battles_;

  // ---- about this map (MapInfo.cpp)
  void openMapInfo();
  std::vector<std::string> mapInfoLines();
  std::vector<std::string> mapInfo_;  // worked out once per match
  std::vector<BWAPI::TilePosition> mapInfoGo_;  // per line: where Enter takes you (Invalid: nowhere)

  // ---- where you can build (BuildLayer.cpp)
  enum class BuildHere { Yes, NeedsPower, NeedsCreep, OnCreep, Blocked, Unexplored };
  BuildHere buildHere(BWAPI::TilePosition p) const;
  // Whose rules the building layer follows: the chosen building's race, else
  // the commanded worker's (a Mind Controlled Drone builds on creep), else yours.
  BWAPI::Race buildRace() const;
  // A word for the tile when its build status differs from the last tile's.
  std::string buildWord(BWAPI::TilePosition p);
  void buildChime(BWAPI::TilePosition p);
  int readyTilesInSquare(int sx, int sy) const;
  BWAPI::UnitType chosenBuilding() const;
  // Where `type` fits on the square (Invalid if nowhere) and, if nowhere, why.
  // `builder` (optional) is the worker, which doesn't block its own spot.
  BWAPI::TilePosition fitOnSquare(BWAPI::UnitType type, int sx, int sy, std::string* why,
                                  BWAPI::Unit builder = nullptr) const;
  std::string squareBuildNote(int sx, int sy) const;
  void findBuildSquare(int dir);
  void speakBuildStatus();
  BuildHere lastBuildHere_ = BuildHere::Unexplored;

  // ---- Sound RTS controls (RtsControls.cpp), the default scheme
  bool rtsKey(const KeyEvent& k);
  void rtsHelp();
  int squareSize() const;
  int squaresX() const;
  int squaresY() const;
  BWAPI::TilePosition squareCentre(int sx, int sy) const;
  std::string squareName(int sx, int sy) const;
  std::vector<BWAPI::Unit> squareUnits(int sx, int sy) const;
  void setSquare(int sx, int sy, bool speak);
  void moveSquare(int dx, int dy, int step);
  void describeSquare(bool full);
  void cycleSquares(int dir, int kind);
  void toggleZoom();
  void cycleTarget(int dir, bool usefulOnly);
  void clearTarget();
  void examine();
  using UnitPred = std::function<bool(BWAPI::Unit)>;
  void controlOne(int dir, const std::string& key, const UnitPred& pred, bool local, const std::string& what);
  void controlAll(const UnitPred& pred, bool local, const std::string& what);
  bool isSoldier(BWAPI::Unit u) const;
  static int soldierSlot(BWAPI::UnitType t);
  // Ctrl+Shift+R..P / Shift+F..;: one unit type of a kind at a time.
  void cycleTypeInSlot(int slot, bool local, const std::string& key);
  std::string typeCycleKey_;
  size_t typeCycleIndex_ = 0;
  std::vector<MenuItem> currentOrders();
  void setOrderFocus(const MenuItem& item);
  void announceSelectedOrder(const MenuItem& item);
  void cycleOrder(int dir);
  void runOrder(bool queue, bool previous);
  void sayGameTime();
  void sayHealth();

  // ---- quick-command shortcut layers (QuickCommands.cpp)
  void reloadQuickKeyMap();
  bool tryTriggerQuickLayer(const KeyEvent& k);
  bool handleQuickKey(const KeyEvent& k);
  void speakQuickLayerHelp(QuickLayer layer);
  KeyMap quickKeys_;
  QuickLayer quickLayer_ = QuickLayer::None;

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

  void confirm(const std::string& question, std::function<void()> yes);
  bool exitRequested_ = false;
  // Unit voices: "what?" when chosen, "yes, sir" when ordered.
  void voiceWhat(BWAPI::Unit u);
  void voiceYes();
  UnitVoices voices_{ctx_};
  BWAPI::Unit lastVoiced_ = nullptr;
  int voicedTimes_ = 0;
  uint64_t lastVoicedMs_ = 0;

  // Sound RTS controls
  bool rts_ = true;
  bool zoom_ = false;
  int squareX_ = 0, squareY_ = 0;
  BWAPI::Unit target_ = nullptr;
  std::string controlKey_;  // which Q/W/E/R... key the cycle below belongs to
  size_t controlIndex_ = 0;
  std::string orderKey_;      // the order A last chose (its label before the first comma)
  std::string lastRunOrder_;  // for Alt+R / Alt+G
  bool queueNext_ = false;    // Shift+Enter: queue the order
  int squareCycle_ = -1;      // Page Up/Down position
};

} // namespace bc
