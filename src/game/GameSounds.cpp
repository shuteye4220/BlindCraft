// SPDX-License-Identifier: MIT
//
// BlindCraft's interface cues played with StarCraft's own sounds, read from
// the player's archives (nothing is shipped). Each cue has a setting,
// sound_<cue> in blindcraft.ini: empty for the default below, "tone" for
// BlindCraft's own tone, or a path inside the archives. The picker on the
// game menu's Settings page lets you audition and choose by ear.
#include <algorithm>
#include <cctype>
#include <map>

#include "Session.h"

using namespace BWAPI;

namespace bc {

namespace {

struct CueInfo {
  Cue cue;
  const char* key;    // sound_<key>
  const char* label;  // translation key
  const char* def;    // default StarCraft sound, or nullptr for the tone
};

// Defaults only where the file is well known; the rest keep their tones
// until the player picks a sound.
const CueInfo kCues[] = {
    {Cue::MenuMove, "menu_move", "CUE_MENU_MOVE", "sound\\glue\\mouseover.wav"},
    {Cue::Select, "select", "CUE_SELECT", "sound\\glue\\mousedown2.wav"},
    {Cue::ModeChange, "mode", "CUE_MODE", "sound\\glue\\swishin.wav"},
    {Cue::MenuWrap, "menu_wrap", "CUE_MENU_WRAP", "sound\\glue\\swishout.wav"},
    {Cue::Error, "error", "CUE_ERROR", "sound\\misc\\buzz.wav"},
    {Cue::CommandOk, "order", "CUE_ORDER", nullptr},
    {Cue::Deselect, "deselect", "CUE_DESELECT", nullptr},
    {Cue::Alert, "alert", "CUE_ALERT", nullptr},
    {Cue::Complete, "done", "CUE_DONE", nullptr},
    {Cue::Buildable, "building", "CUE_BUILDING", nullptr},
    {Cue::Edge, "edge", "CUE_EDGE", nullptr},
    // Default: each race's own placement sound, found by name (see below).
    {Cue::Placed, "placed", "CUE_PLACED", nullptr},
};
constexpr int kCueCount = static_cast<int>(sizeof(kCues) / sizeof(kCues[0]));

std::string lower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

// A path as StarCraft's table spells it (case differs between discs), or
// the path itself if it isn't listed.
std::string listedPath(const std::vector<std::string>& all, const std::string& want) {
  const std::string w = lower(want);
  for (const auto& p : all)
    if (lower(p) == w) return p;
  return want;
}

}  // namespace

std::string Session::cueSetting(int i) const {
  return ctx_.config.getString(std::string("sound_") + kCues[i].key, "");
}

void Session::loadCueSounds() {
  const bool on = ctx_.config.getBool("starcraft_sounds", true);
  const auto all = on ? voices_.soundPaths() : std::vector<std::string>();
  std::string log;
  for (int i = 0; i < kCueCount; ++i) {
    std::string path = on ? cueSetting(i) : "tone";
    if (path.empty() && kCues[i].cue == Cue::Placed) {
      ctx_.audio.setCue(Cue::Placed, nullptr);  // the race's own sound, chosen when played
      continue;
    }
    if (path.empty()) path = kCues[i].def ? kCues[i].def : "tone";
    std::shared_ptr<const std::vector<float>> s;
    if (path != "tone") s = voices_.loadPath(listedPath(all, path));
    ctx_.audio.setCue(kCues[i].cue, s);
    if (path != "tone") log += std::string(" ") + kCues[i].key + (s ? "=ok" : "=missing");
  }
  if (ctx_.log && !log.empty()) ctx_.log("StarCraft sounds for cues:" + log);
}

void Session::openSoundPicker(size_t at) {
  Menu m;
  m.title = ctx_.t("SOUNDS_MENU");
  MenuPage page{ctx_.t("SOUNDS_MENU"), {}};
  const bool on = ctx_.config.getBool("starcraft_sounds", true);
  page.items.push_back({ctx_.t(on ? "SC_SOUNDS_ON" : "SC_SOUNDS_OFF"), [this, on] {
    ctx_.config.setBool("starcraft_sounds", !on);
    ctx_.saveConfig();
    loadCueSounds();
    openSoundPicker(1);
  }});
  page.items.push_back({ctx_.t("MOVE_SOUNDS"), [this] { openMovementSounds(); }});
  for (int i = 0; i < kCueCount; ++i) {
    std::string now = cueSetting(i);
    if (now.empty()) now = kCues[i].def ? kCues[i].def : (kCues[i].cue == Cue::Placed ? "race" : "tone");
    const std::string shown = now == "tone"   ? ctx_.t("CUE_TONE")
                              : now == "race" ? ctx_.t("CUE_RACE_SOUND")
                                              : now.substr(now.rfind('\\') + 1);
    page.items.push_back({ctx_.t(kCues[i].label) + ": " + shown, [this, i] { openSoundFolders(i); }});
  }
  m.item = std::min(at, page.items.size() - 1);
  m.pages.push_back(std::move(page));
  menus_.clear();
  if (at == 0) openMenu(std::move(m));
  else menus_.pushQuiet(std::move(m));
}

// StarCraft's sounds for one cue, a page per folder (Glue, Misc, Protoss...).
// Enter plays a sound and uses it; keep pressing Enter on others to compare.
void Session::openSoundFolders(int i, size_t pageAt, size_t itemAt) {
  const auto all = voices_.soundPaths();
  if (all.empty()) {
    ctx_.audio.error();
    ctx_.say("SC_SOUNDS_UNAVAILABLE");
    return;
  }
  std::map<std::string, std::vector<std::string>> folders;
  for (const auto& p : all) {
    // "sound\Glue\mouseover.wav": the folder after "sound\".
    const size_t a = p.find('\\');
    const size_t b = a == std::string::npos ? std::string::npos : p.find('\\', a + 1);
    const std::string folder = b == std::string::npos ? "" : p.substr(a + 1, b - a - 1);
    folders[lower(folder)].push_back(p);
  }
  Menu m;
  m.title = ctx_.t(kCues[i].label);
  MenuPage first{ctx_.t("CUE_PAGE_OWN"), {}};
  first.items.push_back({ctx_.t("CUE_USE_TONE"), [this, i] {
    ctx_.config.set(std::string("sound_") + kCues[i].key, "tone");
    ctx_.saveConfig();
    loadCueSounds();
    ctx_.say("CUE_SET_TONE", {ctx_.t(kCues[i].label)});
  }, true});
  if (kCues[i].cue == Cue::Placed)
    first.items.push_back({ctx_.t("CUE_USE_RACE_SOUND"), [this, i] {
      ctx_.config.set(std::string("sound_") + kCues[i].key, "");
      ctx_.saveConfig();
      loadCueSounds();
      ctx_.say("CUE_RACE_SOUND");
    }, true});
  if (kCues[i].def)
    first.items.push_back({ctx_.t("CUE_USE_DEFAULT", {std::string(kCues[i].def).substr(6)}), [this, i] {
      ctx_.config.set(std::string("sound_") + kCues[i].key, "");
      ctx_.saveConfig();
      loadCueSounds();
      if (auto s = voices_.loadPath(kCues[i].def)) ctx_.audio.playSound(s, 0, 0.6f);
    }, true});
  m.pages.push_back(std::move(first));
  // Interface folders first: they hold StarCraft's own menu and alert sounds.
  std::vector<std::string> order;
  for (const char* f : {"glue", "misc", "protoss", "terran", "zerg"})
    if (folders.count(f)) order.push_back(f);
  for (const auto& f : folders)
    if (std::find(order.begin(), order.end(), f.first) == order.end()) order.push_back(f.first);
  for (const auto& f : order) {
    MenuPage page{f.empty() ? ctx_.t("CUE_PAGE_OTHER") : f, {}};
    for (const auto& path : folders[f]) {
      page.items.push_back({path.substr(path.find('\\') + 1), [this, i, path] {
        auto s = voices_.loadPath(path);
        if (!s) {
          ctx_.audio.error();
          ctx_.say("CUE_CANT_READ");
          return;
        }
        ctx_.audio.playSound(s, 0, 0.6f);
        ctx_.config.set(std::string("sound_") + kCues[i].key, path);
        ctx_.saveConfig();
        ctx_.audio.setCue(kCues[i].cue, s);
      }, true});
    }
    m.pages.push_back(std::move(page));
  }
  m.page = std::min(pageAt, m.pages.size() - 1);
  m.item = std::min(itemAt, m.pages[m.page].items.size() - 1);
  openMenu(std::move(m));
}

void Session::playPlacedSound(UnitType building, TilePosition spot) {
  if (!ctx_.config.getBool("starcraft_sounds", true)) return;
  const float pan = panOf(spot);
  const std::string setting = ctx_.config.getString("sound_placed", "");
  if (setting == "tone") return;
  if (!setting.empty()) {  // a sound the player picked, for every race
    if (auto s = voices_.loadPath(setting)) ctx_.audio.playSound(s, pan, 0.5f);
    return;
  }
  // StarCraft's placement sounds, one per race, named like "...BldgPlc.wav"
  // with the race's letter first; found in its own sound list by name.
  if (!placedSearched_) {
    placedSearched_ = true;
    std::string log;
    for (const auto& p : voices_.soundPaths()) {
      const std::string name = lower(p.substr(p.rfind('\\') + 1));
      if (name.find("bldgplc") == std::string::npos && name.find("bldplc") == std::string::npos) continue;
      const Race r = name[0] == 't' ? Races::Terran : name[0] == 'p' ? Races::Protoss : name[0] == 'z' ? Races::Zerg : Races::None;
      if (r == Races::None || placedByRace_.count(r.getID())) continue;
      if (auto s = voices_.loadPath(p)) {
        placedByRace_[r.getID()] = s;
        log += " " + p;
      }
    }
    if (ctx_.log) ctx_.log("Building placed sounds:" + (log.empty() ? std::string(" none found") : log));
  }
  auto it = placedByRace_.find(building.getRace().getID());
  if (it != placedByRace_.end()) ctx_.audio.playSound(it->second, pan, 0.5f);
}

} // namespace bc
