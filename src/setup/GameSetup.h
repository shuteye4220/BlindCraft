// BlindCraft - accessible game setup (map, race, opponents, LAN).
// SPDX-License-Identifier: MIT
//
// StarCraft's own menus can't be read by a screen reader and its map list
// needs the mouse. Instead, BlindCraft asks the questions itself and writes
// the answers into the [auto_menu] section of bwapi-data\bwapi.ini; BWAPI
// then clicks through StarCraft's menus to start exactly that game.
// BWAPI reads those settings when StarCraft starts and after every match.
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "../game/Context.h"
#include "../game/Menu.h"

namespace bc {

struct MapEntry {
  std::string relPath;  // relative to the StarCraft folder, backslashes, e.g. maps\BroodWar\(2)Boxer.scm
  std::string folder;   // display folder, e.g. "BroodWar"
  std::string name;     // display name, e.g. "Boxer"
  int players = 0;      // from the "(N)" prefix; 0 if unknown
};

struct GameChoice {
  enum class Mode { Custom, Host, Join, Manual, Campaign };
  Mode mode = Mode::Custom;
  std::string map;           // relPath, or a wildcard like maps\BroodWar\*.sc?
  std::string mapLabel;
  std::string race = "Random";
  int enemies = 1;
  std::string enemyRace = "Random";
  std::string gameType = "MELEE";
  std::string gameTypeExtra;
  int minPlayers = 2;
  bool autoRestart = false;
  int campaign = 1;         // 1 Rebel Yell ... 6 The Queen of Blades

  // True when BWAPI's [auto_menu] drives StarCraft's Create / CreateMulti screen.
  bool usesCreateAutoMenu() const { return mode == Mode::Custom || mode == Mode::Host; }
};

// Lists *.scm and *.scx under <scDir>\maps (not replays), sorted by folder
// then name. At most 5000 maps and 6 folder levels.
std::vector<MapEntry> findMaps(const std::string& scDir);
// "(4)Lost Temple.scm" -> 4
int playersFromFileName(const std::string& fileName);

class GameSetup {
 public:
  GameSetup(Context& ctx, std::string scDir);

  // Opens the setup menu. `inStarCraft` is true when opened with F9 from
  // StarCraft's menus rather than before StarCraft starts.
  void open(bool inStarCraft, bool recoverAutoMenu = false);
  bool isOpen() const { return menus_.isOpen(); }
  void key(const KeyEvent& k) { menus_.key(k); }

  // Called with the finished choice after it has been written to bwapi.ini.
  std::function<void(const GameChoice&)> onStart;
  // Called when the player leaves the setup menu without starting.
  std::function<void()> onCancel;

  // Writes the [auto_menu] section for `c`. Returns false on failure.
  bool writeBwapiIni(const GameChoice& c) const;
  GameChoice lastChoice() const;
  std::string describe(const GameChoice& c) const;

 private:
  // Read a normalized snapshot without rewriting the saved setup. The caller
  // may request a notice to announce when it presents "Play again".
  GameChoice loadChoice(std::string* notice) const;
  void normalizeChoice(GameChoice& c, std::string* notice) const;
  void chooseCampaign();
  void chooseMap(std::shared_ptr<GameChoice> c);
  void chooseRace(std::shared_ptr<GameChoice> c);
  void chooseEnemies(std::shared_ptr<GameChoice> c);
  void chooseEnemyRace(std::shared_ptr<GameChoice> c);
  void chooseGameType(std::shared_ptr<GameChoice> c);
  void choosePlayers(std::shared_ptr<GameChoice> c);
  void confirm(std::shared_ptr<GameChoice> c, bool onToggle = false);
  void finish(const GameChoice& c, bool saveChoice = true);
  void remember(const GameChoice& c);
  std::string raceLabel(const std::string& race) const;
  void appendLog(const std::string& line) const;

  Context& ctx_;
  std::string scDir_;
  MenuStack menus_;
  std::vector<MapEntry> maps_;
  mutable std::string lastWriteError_;
};

} // namespace bc
