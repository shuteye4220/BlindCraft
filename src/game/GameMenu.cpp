// SPDX-License-Identifier: MIT
//
// F10: a spoken game menu standing in for StarCraft's, which a screen
// reader can't see. Everything here goes through BWAPI or BlindCraft's own
// settings. StarCraft's menu, for saving and loading, is one of the items;
// MenuReader reads it.
#include <algorithm>
#include <cstdlib>

#include "Session.h"

#include "../platform/Launcher.h"
#include "../platform/NativeInput.h"

using namespace BWAPI;

namespace bc {

void Session::confirm(const std::string& question, std::function<void()> yes) {
  Menu m;
  m.title = question;
  m.pages.push_back({question, {{ctx_.t("NO_GO_BACK"), [this] { openGameMenu(); }},
                                {ctx_.t("YES"), std::move(yes)}}});
  openMenu(std::move(m));
}

namespace {
// StarCraft's own volume (0..100): BlindCraft's saved choice, else what
// StarCraft last saved, else its default (music 25, effects 50, set in
// fcn.004bc450 of 1.16.1).
int starCraftVolume(Context& ctx, const char* opt) {
  const std::string v = ctx.config.getString(std::string("starcraft_") + opt, "");
  if (!v.empty()) return std::max(0, std::min(100, std::atoi(v.c_str())));
  DWORD d = 0;
  if (getStarCraftOption(opt, d) && d <= 100) return static_cast<int>(d);
  return std::string(opt) == "music" ? 25 : 50;
}
}  // namespace

void Session::openGameMenu() {
  const bool multi = Broodwar->isMultiplayer();
  const bool replay = Broodwar->isReplay();
  Menu menu;
  menu.title = ctx_.t("GAME_MENU");
  MenuPage game{ctx_.t("GAME_MENU"), {}};

  game.items.push_back({ctx_.t("GM_RETURN"), [this] { ctx_.say("GAME_MENU_CLOSED"); }});
  game.items.push_back({ctx_.t("MAP_ABOUT"), [this] { openMapInfo(); }});
  if (!replay) game.items.push_back({ctx_.t("HELPERS"), [this] { openHelpersMenu(); }});
  if (!multi && !replay) game.items.push_back({ctx_.t("PRACTICE"), [this] { openPracticeMenu(); }});
  game.items.push_back({Broodwar->isPaused() ? ctx_.t("GM_RESUME") : ctx_.t("GM_PAUSE"), [this] { togglePause(); }});
  if (!multi) {
    game.items.push_back({ctx_.t("GM_FASTER"), [this] { changeSpeed(+1); }, true});
    game.items.push_back({ctx_.t("GM_SLOWER"), [this] { changeSpeed(-1); }, true});
  }
  if (!replay) {
    game.items.push_back({ctx_.t("GM_STARCRAFT_MENU"), [this] {
      if (!NativeInput::openNativeGameMenu(ctx_.keys.gameWindow(), ctx_.keys.inGame())) {
        ctx_.audio.error();
        ctx_.say("SCREEN_UNAVAILABLE");
      }
    }});
  }
  if (!multi && !replay) {
    game.items.push_back({ctx_.t("GM_RESTART"), [this] {
      confirm(ctx_.t("GM_RESTART_SURE"), [this] {
        ctx_.say("GM_RESTARTING");
        Broodwar->restartGame();
      });
    }});
  }
  game.items.push_back({multi && !replay ? ctx_.t("GM_SURRENDER") : ctx_.t("GM_QUIT_MISSION"), [this, multi, replay] {
    confirm(multi && !replay ? ctx_.t("GM_SURRENDER_SURE") : ctx_.t("GM_QUIT_SURE"), [this] {
      ctx_.say("GM_LEAVING");
      Broodwar->leaveGame();
    });
  }});
  game.items.push_back({ctx_.t("GM_EXIT"), [this] {
    confirm(ctx_.t("GM_EXIT_SURE"), [this] {
      ctx_.say("GM_EXITING");
      exitRequested_ = true;
    });
  }});
  menu.pages.push_back(std::move(game));

  MenuPage settings{ctx_.t("GM_SETTINGS"), {}};
  settings.items.push_back({ctx_.t("GM_VOLUME_UP"), [this] {
    ctx_.audio.setVolume(ctx_.audio.volume() + 0.1f);
    ctx_.config.set("volume", std::to_string(ctx_.audio.volume()));
    ctx_.saveConfig();
    ctx_.say("VOLUME", {arg(static_cast<int>(ctx_.audio.volume() * 100 + 0.5f))});
  }, true});
  settings.items.push_back({ctx_.t("GM_VOLUME_DOWN"), [this] {
    ctx_.audio.setVolume(ctx_.audio.volume() - 0.1f);
    ctx_.config.set("volume", std::to_string(ctx_.audio.volume()));
    ctx_.saveConfig();
    ctx_.say("VOLUME", {arg(static_cast<int>(ctx_.audio.volume() * 100 + 0.5f))});
  }, true});
  for (const char* opt : {"music", "sfx"}) {
    const std::string what = ctx_.t(std::string(opt) == "music" ? "SC_MUSIC" : "SC_SFX");
    settings.items.push_back({ctx_.t("GM_SC_VOLUME", {what, arg(starCraftVolume(ctx_, opt))}), [this, opt, what] {
      Menu m;
      m.title = what;
      MenuPage page{what, {}};
      const int now = starCraftVolume(ctx_, opt);
      for (int v = 0; v <= 100; v += 10) {
        page.items.push_back({arg(v) + (v == now ? ", " + ctx_.t("CURRENT") : std::string()), [this, opt, what, v] {
          ctx_.config.setInt(std::string("starcraft_") + opt, v);
          ctx_.saveConfig();
          setStarCraftOption(opt, static_cast<DWORD>(v));
          ctx_.say("SC_VOLUME_SAVED", {what, arg(v)});
        }});
        if (v == now) m.item = page.items.size() - 1;
      }
      m.pages.push_back(std::move(page));
      openMenu(std::move(m));
    }});
  }
  settings.items.push_back({ctx_.config.getBool("unit_voices", true) ? ctx_.t("GM_VOICES_OFF") : ctx_.t("GM_VOICES_ON"), [this] {
    const bool on = !ctx_.config.getBool("unit_voices", true);
    ctx_.config.setBool("unit_voices", on);
    ctx_.saveConfig();
    ctx_.say(on ? "VOICES_ON" : "VOICES_OFF");
  }});
  settings.items.push_back({ctx_.t(ctx_.config.getBool("screen_text", true) ? "GM_SCREEN_TEXT_OFF" : "GM_SCREEN_TEXT_ON"), [this] {
    const bool on = !ctx_.config.getBool("screen_text", true);
    ctx_.config.setBool("screen_text", on);
    ctx_.saveConfig();
    ctx_.say(on ? "SCREEN_TEXT_ON" : "SCREEN_TEXT_OFF");
  }});
  settings.items.push_back({ctx_.t("SOUNDS_MENU"), [this] { openSoundPicker(); }});
  // Key bindings are available in both Sound RTS and Classic modes;
  // openKeyBindings() builds the appropriate pages from ActionRegistry.
  settings.items.push_back({ctx_.t("KEY_BINDINGS"), [this] { openKeyBindings(); }});
  settings.items.push_back({rts_ ? ctx_.t("GM_USE_CLASSIC") : ctx_.t("GM_USE_RTS"), [this] { setRtsControls(!rts_); }});
  settings.items.push_back({ctx_.t("GM_KEYS_TO_STARCRAFT"), [this] {
    ctx_.keys.setPassthrough(true);
    ctx_.say("KEYS_TO_STARCRAFT");
  }});
  menu.pages.push_back(std::move(settings));
  openMenu(std::move(menu));
}

void Session::openPracticeMenu(size_t at) {
  // StarCraft's single-player cheat codes. Most are switches: sending the
  // code again turns it off, so BlindCraft remembers which are on this game.
  struct Cheat {
    const char* code;
    const char* label;
    bool toggle;
  };
  static const Cheat cheats[] = {
      {"power overwhelming", "CHEAT_INVINCIBLE", true},
      {"operation cwal", "CHEAT_FAST", true},
      {"food for thought", "CHEAT_SUPPLY", true},
      {"show me the money", "CHEAT_MONEY", false},
      {"black sheep wall", "CHEAT_REVEAL", true},
      {"noglues", "CHEAT_NOGLUES", true},
  };
  Menu m;
  m.title = ctx_.t("PRACTICE");
  MenuPage page{ctx_.t("PRACTICE"), {}};
  for (size_t i = 0; i < sizeof(cheats) / sizeof(cheats[0]); ++i) {
    const Cheat c = cheats[i];
    const bool on = cheatsOn_.count(c.code) > 0;
    std::string label = ctx_.t(c.label);
    if (c.toggle) label += ", " + ctx_.t(on ? "ON" : "OFF");
    page.items.push_back({label, [this, c, i] {
      if (Broodwar->isMultiplayer() || Broodwar->isReplay()) return;
      Broodwar->sendText("%s", c.code);
      if (c.toggle) {
        const bool now = !cheatsOn_.count(c.code);
        if (now) cheatsOn_.insert(c.code);
        else cheatsOn_.erase(c.code);
        ctx_.say("HELPER_SWITCHED", {ctx_.t(c.label), ctx_.t(now ? "ON" : "OFF")});
      } else {
        ctx_.say("CHEAT_DONE", {ctx_.t(c.label)});
      }
      openPracticeMenu(i + 1);
    }});
  }
  page.items.push_back({ctx_.t("PRACTICE_NOTE"), nullptr});
  m.item = at ? std::min(at - 1, page.items.size() - 1) : 0;
  m.pages.push_back(std::move(page));
  menus_.clear();
  if (at == 0) openMenu(std::move(m));
  else menus_.pushQuiet(std::move(m));
}

} // namespace bc
