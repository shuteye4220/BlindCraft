// SPDX-License-Identifier: MIT
#include "GameSetup.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <system_error>

#include "../core/GameSetupRules.h"
#include "../core/IniFile.h"
#include "../platform/Win.h"
#include "MapRecovery.h"

namespace bc {

namespace fs = std::filesystem;

namespace {
constexpr size_t kMaxMaps = 5000;
constexpr int kMaxDepth = 6;

std::string lowerExt(const fs::path& p) { return toLower(pathToUtf8(p.extension())); }

// bwapi.ini is read with the ANSI API and parsed line by line, so values
// must be one line and must not start or end with spaces or quotes.
bool safeIniValue(const std::string& v) {
  if (v.size() > 250) return false;
  for (unsigned char c : v)
    if (c < 0x20 || c == 0x7F) return false;
  return v.empty() || (v.front() != ' ' && v.back() != ' ' && v.front() != '"');
}

const char* kRaces[] = {"Terran", "Protoss", "Zerg", "Random"};

std::optional<GameSetupRules::Mode> rulesMode(GameChoice::Mode mode) {
  if (mode == GameChoice::Mode::Custom) return GameSetupRules::Mode::Custom;
  if (mode == GameChoice::Mode::Host) return GameSetupRules::Mode::Host;
  return std::nullopt;
}

GameSetupRules::Result normalizedType(const GameChoice& c) {
  const auto mode = rulesMode(c.mode);
  // No verified team split is available until the selected map is loaded.
  return mode ? GameSetupRules::normalize(*mode, c.gameType, c.gameTypeExtra)
              : GameSetupRules::Result{c.gameType, c.gameTypeExtra};
}

// Every choice in setup leads on to the next question, so menus stay open
// underneath: Escape goes back one step, and a step that can't open (no
// maps found) leaves you where you were instead of closing everything.
void stayOpen(Menu& m) {
  for (auto& page : m.pages)
    for (auto& item : page.items) item.keepOpen = true;
}
}  // namespace

int playersFromFileName(const std::string& fileName) {
  if (fileName.size() < 3 || fileName[0] != '(' || !std::isdigit(static_cast<unsigned char>(fileName[1])) ||
      fileName[2] != ')')
    return 0;
  const int n = fileName[1] - '0';
  return n >= 1 && n <= 8 ? n : 0;
}

std::vector<MapEntry> findMaps(const std::string& scDir) {
  std::vector<MapEntry> out;
  std::error_code ec;
  const fs::path root = pathFromUtf8(scDir);
  const fs::path mapsDir = root / "maps";
  fs::recursive_directory_iterator it(mapsDir, fs::directory_options::skip_permission_denied, ec), end;
  for (; !ec && it != end; it.increment(ec)) {
    if (it.depth() > kMaxDepth) {
      it.disable_recursion_pending();
      continue;
    }
    const fs::path& p = it->path();
    if (it->is_directory(ec)) {
      if (toLower(pathToUtf8(p.filename())) == "replays") it.disable_recursion_pending();
      continue;
    }
    const std::string ext = lowerExt(p);
    if (ext != ".scm" && ext != ".scx") continue;
    MapEntry m;
    m.relPath = pathToUtf8(p.lexically_relative(root).make_preferred());
    std::replace(m.relPath.begin(), m.relPath.end(), '/', '\\');
    const std::string file = pathToUtf8(p.filename());
    m.players = playersFromFileName(file);
    std::string stem = pathToUtf8(p.stem());
    if (m.players) stem = trim(stem.substr(3));
    m.name = stem.empty() ? file : stem;
    const fs::path parent = p.parent_path().lexically_relative(mapsDir);
    m.folder = parent.empty() || parent == "." ? "maps" : pathToUtf8(parent);
    // BWAPI reads the map path with ANSI functions: ASCII paths only.
    if (!safeIniValue(m.relPath) ||
        !std::all_of(m.relPath.begin(), m.relPath.end(), [](char ch) { return static_cast<unsigned char>(ch) < 0x80; }))
      continue;
    out.push_back(std::move(m));
    if (out.size() >= kMaxMaps) break;
  }
  std::sort(out.begin(), out.end(), [](const MapEntry& a, const MapEntry& b) {
    if (a.folder != b.folder) return toLower(a.folder) < toLower(b.folder);
    return toLower(a.name) < toLower(b.name);
  });
  return out;
}

GameSetup::GameSetup(Context& ctx, std::string scDir)
    : ctx_(ctx), scDir_(std::move(scDir)), menus_(ctx) {
  menus_.onCloseLast = [this] {
    if (onCancel) onCancel();
  };
}

std::string GameSetup::raceLabel(const std::string& race) const {
  return ctx_.tr.trOr("race." + race, race);
}

GameChoice GameSetup::lastChoice() const {
  return loadChoice(nullptr);
}

GameChoice GameSetup::loadChoice(std::string* notice) const {
  const Config& cfg = ctx_.config;
  GameChoice c;
  const std::string mode = cfg.getString("setup_mode", "");
  c.mode = mode == "host" ? GameChoice::Mode::Host
           : mode == "join" ? GameChoice::Mode::Join
           : mode == "manual" ? GameChoice::Mode::Manual
           : mode == "campaign" ? GameChoice::Mode::Campaign
                                : GameChoice::Mode::Custom;
  c.map = cfg.getString("setup_map", "");
  c.mapLabel = cfg.getString("setup_map_label", c.map);
  c.race = cfg.getString("setup_race", "Random");
  c.enemies = cfg.getInt("setup_enemies", 1, 1, 7);
  c.enemyRace = cfg.getString("setup_enemy_race", "Random");
  c.gameType = cfg.getString("setup_game_type", "MELEE");
  c.gameTypeExtra = cfg.getString("setup_game_type_extra", "");
  c.minPlayers = cfg.getInt("setup_min_players", 2, 2, 8);
  c.autoRestart = cfg.getBool("setup_auto_restart", false);
  c.campaign = cfg.getInt("setup_campaign", 1, 1, 6);
  normalizeChoice(c, notice);
  return c;
}

void GameSetup::normalizeChoice(GameChoice& c, std::string* notice) const {
  auto result = normalizedType(c);
  c.gameType = std::move(result.gameType);
  c.gameTypeExtra = std::move(result.gameTypeExtra);
  if (!notice) return;
  if (result.typeCorrected) *notice = ctx_.t("SETUP_TYPE_NORMALIZED", {ctx_.t("GAMETYPE_" + c.gameType)});
  else if (result.extraCorrected) *notice = ctx_.t("SETUP_EXTRA_NORMALIZED");
  else notice->clear();
}

void GameSetup::remember(const GameChoice& c) {
  Config& cfg = ctx_.config;
  const char* mode = c.mode == GameChoice::Mode::Host   ? "host"
                     : c.mode == GameChoice::Mode::Join ? "join"
                     : c.mode == GameChoice::Mode::Manual ? "manual"
                     : c.mode == GameChoice::Mode::Campaign ? "campaign"
                                                            : "custom";
  cfg.set("setup_mode", mode);
  cfg.set("setup_map", c.map);
  cfg.set("setup_map_label", c.mapLabel);
  cfg.set("setup_race", c.race);
  cfg.setInt("setup_enemies", c.enemies);
  cfg.set("setup_enemy_race", c.enemyRace);
  cfg.set("setup_game_type", c.gameType);
  cfg.set("setup_game_type_extra", c.gameTypeExtra);
  cfg.setInt("setup_min_players", c.minPlayers);
  cfg.setBool("setup_auto_restart", c.autoRestart);
  cfg.setInt("setup_campaign", c.campaign);
  ctx_.saveConfig();
}

std::string GameSetup::describe(const GameChoice& c) const {
  switch (c.mode) {
    case GameChoice::Mode::Custom:
      if (c.gameType == "USE_MAP_SETTINGS")
        return ctx_.t("SETUP_DESC_CUSTOM_UMS", {c.mapLabel, ctx_.t("GAMETYPE_" + c.gameType)});
      return ctx_.t("SETUP_DESC_CUSTOM", {c.mapLabel, raceLabel(c.race), arg(c.enemies), raceLabel(c.enemyRace),
                                          ctx_.t("GAMETYPE_" + c.gameType)});
    case GameChoice::Mode::Host:
      return ctx_.t("SETUP_DESC_HOST_TYPE", {c.mapLabel, raceLabel(c.race), arg(c.minPlayers),
                                            ctx_.t("GAMETYPE_" + c.gameType)});
    case GameChoice::Mode::Join:
      return ctx_.t("SETUP_DESC_JOIN", {raceLabel(c.race)});
    case GameChoice::Mode::Campaign:
      return ctx_.t("SETUP_DESC_CAMPAIGN", {ctx_.t("CAMPAIGN_" + std::to_string(c.campaign))});
    case GameChoice::Mode::Manual: break;
  }
  return ctx_.t("SETUP_MANUAL");
}

void GameSetup::open(bool inStarCraft, bool recoverAutoMenu) {
  maps_ = findMaps(scDir_);
  Menu m;
  m.title = ctx_.t(inStarCraft ? "SETUP_TITLE_RESTART" : "SETUP_TITLE");
  MenuPage page{m.title, {}};
  std::string notice;
  const GameChoice last = loadChoice(&notice);
  if (!ctx_.config.getString("setup_mode", "").empty()) {
    page.items.push_back({ctx_.t("SETUP_AGAIN", {describe(last)}), [this, last] { finish(last); }});
    if (!notice.empty()) {
      appendLog("Normalized saved game setup: " + last.gameType + ", using the default game type extra");
      m.title += ". " + notice;
    }
  }
  auto start = [this, last](GameChoice::Mode mode) {
    auto c = std::make_shared<GameChoice>(last);
    c->mode = mode;
    if (mode == GameChoice::Mode::Join) chooseRace(c);
    else chooseMap(c);
  };
  page.items.push_back({ctx_.t("SETUP_CAMPAIGN"), [this] { chooseCampaign(); }});
  page.items.push_back({ctx_.t("SETUP_CUSTOM"), [start] { start(GameChoice::Mode::Custom); }});
  page.items.push_back({ctx_.t("SETUP_HOST"), [start] { start(GameChoice::Mode::Host); }});
  page.items.push_back({ctx_.t("SETUP_JOIN"), [start] { start(GameChoice::Mode::Join); }});
  if (recoverAutoMenu) m.item = page.items.size();
  page.items.push_back({ctx_.t("SETUP_MANUAL"), [this, last, recoverAutoMenu] {
    GameChoice c = last;
    c.mode = GameChoice::Mode::Manual;
    finish(c, !recoverAutoMenu);
  }});
  m.pages.push_back(std::move(page));
  stayOpen(m);
  menus_.reset(std::move(m));
}

void GameSetup::chooseCampaign() {
  const GameChoice last = lastChoice();
  Menu m;
  m.title = ctx_.t("SETUP_CHOOSE_CAMPAIGN");
  MenuPage page{m.title, {}};
  for (int n = 1; n <= 6; ++n) {
    page.items.push_back({ctx_.t("CAMPAIGN_" + std::to_string(n)), [this, n] {
      GameChoice c = lastChoice();
      c.mode = GameChoice::Mode::Campaign;
      c.campaign = n;
      finish(c);
    }});
    if (n == last.campaign) m.item = page.items.size() - 1;
  }
  m.pages.push_back(std::move(page));
  stayOpen(m);
  menus_.push(std::move(m));
}

void GameSetup::chooseMap(std::shared_ptr<GameChoice> c) {
  if (maps_.empty()) {
    // Installs made from the CDs have the maps inside StarCraft.mpq and
    // BroodWar.mpq, without names. Get them out once, then look again.
    ctx_.say("SETUP_RECOVERING_MAPS");
    const std::string logPath = joinPath(scDir_, "BlindCraft-maps.log");
    std::ofstream logFile(pathFromUtf8(logPath), std::ios::binary | std::ios::trunc);
    const int found = recoverMapsInGameFolder(scDir_, [&logFile](const std::string& line) { logFile << line << "\n"; });
    logFile.close();
    maps_ = findMaps(scDir_);
    if (found > 0) ctx_.say("SETUP_MAPS_RECOVERED", {arg(found)});
  }
  if (maps_.empty()) {
    ctx_.audio.error();
    ctx_.say("SETUP_NO_MAPS", {joinPath(scDir_, "maps")});
    return;
  }
  Menu m;
  m.title = ctx_.t("SETUP_CHOOSE_MAP");
  // One page per folder, each starting with "random map from this folder".
  for (size_t i = 0; i < maps_.size();) {
    const std::string folder = maps_[i].folder;
    MenuPage page{folder, {}};
    const std::string dir = maps_[i].relPath.substr(0, maps_[i].relPath.find_last_of('\\') + 1);
    page.items.push_back({ctx_.t("SETUP_RANDOM_MAP"), [this, c, dir, folder] {
      c->map = dir + "*.sc?";
      c->mapLabel = ctx_.t("SETUP_RANDOM_FROM", {folder});
      chooseRace(c);
    }});
    for (; i < maps_.size() && maps_[i].folder == folder; ++i) {
      const MapEntry e = maps_[i];
      std::string label = e.name;
      if (e.players) label += ", " + ctx_.t("SETUP_PLAYERS", {arg(e.players)});
      page.items.push_back({label, [this, c, e] {
        c->map = e.relPath;
        c->mapLabel = e.name;
        if (e.players >= 2 && c->enemies > e.players - 1) c->enemies = e.players - 1;
        if (e.players >= 2 && c->minPlayers > e.players) c->minPlayers = e.players;
        chooseRace(c);
      }});
    }
    m.pages.push_back(std::move(page));
  }
  // Start on the folder of the last map played.
  for (size_t p = 0; p < m.pages.size(); ++p)
    for (size_t i = 0; i < m.pages[p].items.size(); ++i)
      if (m.pages[p].items[i].label.rfind(c->mapLabel, 0) == 0 && !c->mapLabel.empty()) {
        m.page = p;
        m.item = i;
      }
  stayOpen(m);
  menus_.push(std::move(m));
}

void GameSetup::chooseRace(std::shared_ptr<GameChoice> c) {
  Menu m;
  m.title = ctx_.t("SETUP_CHOOSE_RACE");
  MenuPage page{m.title, {}};
  for (const char* r : kRaces) {
    const std::string race = r;
    page.items.push_back({raceLabel(race), [this, c, race] {
      c->race = race;
      if (c->mode == GameChoice::Mode::Custom) chooseEnemies(c);
      else if (c->mode == GameChoice::Mode::Host) chooseGameType(c);
      else confirm(c);
    }});
    if (race == c->race) m.item = page.items.size() - 1;
  }
  m.pages.push_back(std::move(page));
  stayOpen(m);
  menus_.push(std::move(m));
}

void GameSetup::chooseEnemies(std::shared_ptr<GameChoice> c) {
  int maxEnemies = 7;
  for (const auto& e : maps_)
    if (e.relPath == c->map && e.players >= 2) maxEnemies = e.players - 1;
  Menu m;
  m.title = ctx_.t("SETUP_CHOOSE_ENEMIES");
  MenuPage page{m.title, {}};
  for (int n = 1; n <= maxEnemies; ++n) {
    page.items.push_back({ctx_.t("SETUP_ENEMY_COUNT", {arg(n)}), [this, c, n] {
      c->enemies = n;
      chooseEnemyRace(c);
    }});
    if (n == c->enemies) m.item = page.items.size() - 1;
  }
  m.pages.push_back(std::move(page));
  stayOpen(m);
  menus_.push(std::move(m));
}

void GameSetup::chooseEnemyRace(std::shared_ptr<GameChoice> c) {
  Menu m;
  m.title = ctx_.t("SETUP_CHOOSE_ENEMY_RACE");
  MenuPage page{m.title, {}};
  for (const char* r : kRaces) {
    const std::string race = r;
    page.items.push_back({raceLabel(race), [this, c, race] {
      c->enemyRace = race;
      chooseGameType(c);
    }});
    if (race == c->enemyRace) m.item = page.items.size() - 1;
  }
  m.pages.push_back(std::move(page));
  stayOpen(m);
  menus_.push(std::move(m));
}

void GameSetup::chooseGameType(std::shared_ptr<GameChoice> c) {
  const auto mode = rulesMode(c->mode);
  if (!mode) return;
  const auto initial = normalizedType(*c);  // switching modes may invalidate the saved type
  Menu m;
  m.title = ctx_.t("SETUP_CHOOSE_GAME_TYPE");
  MenuPage page{m.title, {}};
  for (const auto id : GameSetupRules::allowedTypes(*mode)) {
    const std::string type(id);
    page.items.push_back({ctx_.t("GAMETYPE_" + type), [this, c, type] {
      c->gameType = type;
      c->gameTypeExtra.clear();
      if (c->mode == GameChoice::Mode::Host) choosePlayers(c);
      else confirm(c);
    }});
    if (type == initial.gameType) m.item = page.items.size() - 1;
  }
  m.pages.push_back(std::move(page));
  stayOpen(m);
  menus_.push(std::move(m));
}

void GameSetup::choosePlayers(std::shared_ptr<GameChoice> c) {
  int maxPlayers = 8;
  for (const auto& e : maps_)
    if (e.relPath == c->map && e.players >= 2) maxPlayers = e.players;
  Menu m;
  m.title = ctx_.t("SETUP_CHOOSE_PLAYERS");
  MenuPage page{m.title, {}};
  for (int n = 2; n <= maxPlayers; ++n) {
    page.items.push_back({ctx_.t("SETUP_WAIT_PLAYERS", {arg(n)}), [this, c, n] {
      c->minPlayers = n;
      confirm(c);
    }});
    if (n == c->minPlayers) m.item = page.items.size() - 1;
  }
  m.pages.push_back(std::move(page));
  stayOpen(m);
  menus_.push(std::move(m));
}

void GameSetup::confirm(std::shared_ptr<GameChoice> c, bool onToggle) {
  Menu m;
  m.title = ctx_.t("SETUP_CONFIRM");
  MenuPage page{m.title, {}};
  page.items.push_back({ctx_.t("SETUP_START", {describe(*c)}), [this, c] { finish(*c); }});
  page.items.push_back({c->autoRestart ? ctx_.t("SETUP_AUTO_RESTART_ON") : ctx_.t("SETUP_AUTO_RESTART_OFF"),
                        [this, c] {
                          c->autoRestart = !c->autoRestart;
                          menus_.pop();
                          confirm(c, true);
                        },
                        true});
  m.pages.push_back(std::move(page));
  if (onToggle) {
    m.item = 1;
    stayOpen(m);
    menus_.pushQuiet(std::move(m));
    menus_.speak(false);
    return;
  }
  stayOpen(m);
  menus_.push(std::move(m));
}

void GameSetup::finish(const GameChoice& choice, bool saveChoice) {
  GameChoice c = choice;
  std::string notice;
  normalizeChoice(c, &notice);
  if (!writeBwapiIni(c)) {
    ctx_.audio.error();
    ctx_.say("SETUP_WRITE_FAILED", {joinPath(joinPath(scDir_, "bwapi-data"), "bwapi.ini"), lastWriteError_});
    return;
  }
  if (saveChoice) remember(c);
  menus_.clear();
  if (onStart) onStart(c);
  if (!notice.empty()) {
    appendLog("Normalized game setup before launch: " + c.gameType + ", using the default game type extra");
    ctx_.sayText(notice, false);
  }
}

bool GameSetup::writeBwapiIni(const GameChoice& c) const {
  lastWriteError_.clear();
  const std::string dataDir = joinPath(scDir_, "bwapi-data");
  const std::string path = joinPath(dataDir, "bwapi.ini");
  auto fail = [&](const std::string& why) {
    lastWriteError_ = why;
    appendLog("Could not write " + path + ": " + why);
    return false;
  };
  std::error_code ec;
  fs::create_directories(pathFromUtf8(dataDir), ec);
  if (ec) return fail(ec.message());

  std::string player = ctx_.config.getString("player_name", "FIRST");
  if (player.empty() || player.size() > 24 || !safeIniValue(player)) player = "FIRST";
  IniValues v;
  switch (c.mode) {
    case GameChoice::Mode::Manual:
    case GameChoice::Mode::Campaign:  // MenuReader goes through the menus
      v = {{"auto_menu", "OFF"}};
      break;
    case GameChoice::Mode::Custom:
      v = {{"auto_menu", "SINGLE_PLAYER"}, {"map", c.map}, {"game", ""},
           {"enemy_count", std::to_string(c.enemies)}, {"enemy_race", c.enemyRace}};
      for (int i = 1; i <= 7; ++i) v.push_back({"enemy_race_" + std::to_string(i), "Default"});
      break;
    case GameChoice::Mode::Host:
      v = {{"auto_menu", "LAN"}, {"map", c.map}, {"game", ""}, {"wait_for_min_players", std::to_string(c.minPlayers)},
           {"wait_for_max_players", "8"}, {"wait_for_time", "60000"}};
      break;
    case GameChoice::Mode::Join:
      v = {{"auto_menu", "LAN"}, {"map", ""}, {"game", "JOIN_FIRST"}};  // blank map = join
      break;
  }
  const bool ownMenus = c.mode == GameChoice::Mode::Manual || c.mode == GameChoice::Mode::Campaign;
  if (!ownMenus) {
    const auto type = normalizedType(c);
    v.push_back({"race", c.race});
    v.push_back({"game_type", type.gameType});
    v.push_back({"game_type_extra", type.gameTypeExtra});
    v.push_back({"character_name", player});
    v.push_back({"lan_mode", "Local Area Network (UDP)"});
    v.push_back({"mapiteration", "RANDOM"});
    v.push_back({"save_replay", "maps\\replays\\BlindCraft\\$Y $b $d\\%MAP%_$H$M$S.rep"});
  }
  v.push_back({"auto_restart", c.autoRestart && !ownMenus ? "ON" : "OFF"});
  for (const auto& kv : v)
    if (!safeIniValue(kv.second)) return fail("the value for " + kv.first + " can't go in an ini file: " + kv.second);

  // Read what is there, change only our keys, and write it back through a
  // temporary file so a crash can't leave half a settings file.
  std::string text;
  {
    std::ifstream in(pathFromUtf8(path), std::ios::binary);
    if (in) {
      text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
      if (text.size() > 1024 * 1024) return fail("bwapi.ini is unexpectedly large");
    }
  }
  text = iniSet(text, "auto_menu", v);
  // BlindCraft can only talk to BWAPI through shared memory.
  text = iniSet(text, "config", {{"shared_memory", "ON"}});
  const std::string tmp = path + ".tmp";
  {
    std::ofstream out(pathFromUtf8(tmp), std::ios::binary | std::ios::trunc);
    if (!out) return fail("can't create " + tmp);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!out) return fail("writing " + tmp + " failed (disk full?)");
  }
  const std::wstring wTmp = widen(tmp), wPath = widen(path);
  if (!MoveFileExW(wTmp.c_str(), wPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    DWORD err = GetLastError();
    // Files copied from a CD or a zip can be read-only.
    if (err == ERROR_ACCESS_DENIED && SetFileAttributesW(wPath.c_str(), FILE_ATTRIBUTE_NORMAL) &&
        MoveFileExW(wTmp.c_str(), wPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
      err = ERROR_SUCCESS;
    }
    if (err != ERROR_SUCCESS) {
      DeleteFileW(wTmp.c_str());
      return fail(winErrorText(err));
    }
  }
  appendLog("Wrote game settings to " + path + " (auto_menu = " + v.front().second + ", map = " + c.map + ")");
  return true;
}

void GameSetup::appendLog(const std::string& line) const {
  std::ofstream f(pathFromUtf8(joinPath(exeDir(), "BlindCraft.log")), std::ios::binary | std::ios::app);
  f << line << "\n";
}

} // namespace bc
