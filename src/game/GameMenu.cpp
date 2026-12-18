// SPDX-License-Identifier: MIT
//
// F10: a spoken game menu standing in for StarCraft's, which a screen
// reader can't see. Everything here goes through BWAPI or BlindCraft's own
// settings; nothing clicks around in StarCraft's dialogs.
#include <algorithm>
#include <cstdlib>

#include "Session.h"

#include "../platform/Launcher.h"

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
  game.items.push_back({Broodwar->isPaused() ? ctx_.t("GM_RESUME") : ctx_.t("GM_PAUSE"), [this] { togglePause(); }});
  if (!multi) {
    game.items.push_back({ctx_.t("GM_FASTER"), [this] { changeSpeed(+1); }, true});
    game.items.push_back({ctx_.t("GM_SLOWER"), [this] { changeSpeed(-1); }, true});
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
  settings.items.push_back({rts_ ? ctx_.t("GM_USE_CLASSIC") : ctx_.t("GM_USE_RTS"), [this] { setRtsControls(!rts_); }});
  settings.items.push_back({ctx_.t("GM_KEYS_TO_STARCRAFT"), [this] {
    ctx_.keys.setPassthrough(true);
    ctx_.say("KEYS_TO_STARCRAFT");
  }});
  menu.pages.push_back(std::move(settings));
  openMenu(std::move(menu));
}

} // namespace bc
