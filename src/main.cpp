// BlindCraft - a screen-reader and audio layer for StarCraft: Brood War 1.16.1.
// SPDX-License-Identifier: MIT
//
// BlindCraft runs as its own program next to StarCraft and talks to it
// through BWAPI's client interface (shared memory), like the original
// Starcraft Access beta did. Flow:
//   1. load settings, start speech, sound and the keyboard hook
//   2. if StarCraft isn't running: game setup menu, then start StarCraft
//      with BWAPI injected
//   3. connect, then per frame: forward BWAPI events and keys to Session
//
// Command line:
//   --no-launch   never start StarCraft; wait for one started elsewhere
//                 (e.g. Chaoslauncher)
//   --setup       show the game setup menu even if StarCraft is running
//   --install     install StarCraft + Brood War from the CDs (also offered
//                 automatically when StarCraft can't be found)
#include <algorithm>
#include <BWAPI.h>
#include <BWAPI/Client.h>

#include <cstdio>
#include <exception>
#include <memory>
#include <string>

#include "game/Context.h"
#include "game/MenuReader.h"
#include "game/Session.h"
#include "platform/KeyWindow.h"
#include "platform/Launcher.h"
#include "platform/Wine.h"
#include "setup/GameSetup.h"
#include "setup/Installer.h"

using namespace bc;

namespace {

struct Options {
  bool noLaunch = false;
  bool forceSetup = false;
  bool install = false;
};

Options parseArgs(int argc, char** argv) {
  Options o;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--no-launch") o.noLaunch = true;
    else if (a == "--setup") o.forceSetup = true;
    else if (a == "--install") o.install = true;
  }
  return o;
}

uint64_t nowMs() { return GetTickCount64(); }

// BlindCraft.log next to the exe: what was detected at start-up, for bug
// reports. Rewritten on every start.
void writeStartupLog(Context& ctx, const std::string& base) {
  FILE* f = nullptr;
  if (_wfopen_s(&f, widen(joinPath(base, "BlindCraft.log")).c_str(), L"wb") != 0 || !f) return;
  std::string text = std::string("BlindCraft ") + BLINDCRAFT_VERSION + "\n";
  if (isWine()) text += "Wine " + wineVersion() + "\n";
  text += ctx.speech.diagnostics();
  {
    // StarCraft asks for font\font.gid (Korean/Chinese/Japanese fonts it
    // doesn't ship in other languages) when Windows' code page is multi-byte.
    CPINFO cp{};
    GetCPInfo(CP_ACP, &cp);
    wchar_t sys[LOCALE_NAME_MAX_LENGTH] = {}, user[LOCALE_NAME_MAX_LENGTH] = {};
    GetSystemDefaultLocaleName(sys, LOCALE_NAME_MAX_LENGTH);
    GetUserDefaultLocaleName(user, LOCALE_NAME_MAX_LENGTH);
    text += "Windows code page " + std::to_string(GetACP()) + " (up to " + std::to_string(cp.MaxCharSize) +
            " bytes a character), OEM " + std::to_string(GetOEMCP()) + ", system locale " + narrow(sys) +
            ", user locale " + narrow(user) + "\n";
  }
  std::fwrite(text.data(), 1, text.size(), f);
  std::fclose(f);
}

void appendToLog(const std::string& base, const std::string& line) {
  FILE* f = nullptr;
  if (_wfopen_s(&f, widen(joinPath(base, "BlindCraft.log")).c_str(), L"ab") != 0 || !f) return;
  const std::string text = line + "\n";
  std::fwrite(text.data(), 1, text.size(), f);
  std::fclose(f);
}

void waitForAnyKey(KeyWindow& in) {
  KeyEvent k;
  for (int i = 0; i < 600 && !in.poll(k, 100); ++i) {
  }
}

// Runs the setup menu in the console until the player starts or quits.
// Returns false if they quit.
bool runConsoleSetup(GameSetup& setup, KeyWindow& in, GameChoice& choice) {
  bool done = false, started = false;
  setup.onStart = [&](const GameChoice& c) {
    choice = c;
    started = true;
    done = true;
  };
  setup.onCancel = [&] { done = true; };
  setup.open(false);
  while (!done && setup.isOpen()) {
    KeyEvent k;
    if (in.poll(k, 100)) setup.key(k);
  }
  return started;
}

bool connect(Context& ctx, KeyWindow& in, HANDLE ownProcess) {
  ctx.say("WAITING_FOR_STARCRAFT");
  const uint64_t start = nowMs();
  uint64_t lastHint = start;
  std::vector<std::string> seen;  // StarCraft's message boxes, logged once each
  const DWORD pid = ownProcess ? GetProcessId(ownProcess) : 0;
  while (!BWAPI::BWAPIClient.connect()) {
    if (pid) {
      for (const auto& t : windowTextsOf({pid})) {
        // Only dialogs with something to say, not the game window itself.
        if (t.size() < 40 || std::find(seen.begin(), seen.end(), t) != seen.end() || seen.size() >= 20) continue;
        seen.push_back(t);
        appendToLog(exeDir(), "StarCraft window: " + t);
      }
    }
    if (ownProcess && WaitForSingleObject(ownProcess, 0) == WAIT_OBJECT_0) {
      ctx.say("STARCRAFT_EXITED");
      return false;
    }
    if (nowMs() - lastHint > 20000) {
      lastHint = nowMs();
      ctx.announce("STILL_WAITING");
    }
    KeyEvent k;
    if (in.poll(k, 500) && k.vk == VK_ESCAPE) return false;
  }
  ctx.say("CONNECTED");
  return true;
}

}  // namespace

int run(int argc, char** argv) {
  const Options opt = parseArgs(argc, argv);
  Context ctx;
  const std::string base = exeDir();
  ctx.configPath = joinPath(base, "blindcraft.ini");
  ctx.langDir = joinPath(base, "lang");
  ctx.config.load(ctx.configPath);

  if (!ctx.loadLanguage(ctx.config.getString("language", "en"))) ctx.loadLanguage("en");
  const std::string echo = toLower(ctx.config.getString("console_echo", "auto"));
  ctx.speech.setEcho(echo == "on" || echo == "1" ? Speech::Echo::On
                     : echo == "off" || echo == "0" ? Speech::Echo::Off
                                                     : Speech::Echo::Auto);
  ctx.speech.setBraille(ctx.config.getBool("braille", true));
  ctx.speech.start(ctx.config.getString("speech", "auto"));
  ctx.audio.setEnabled(ctx.config.getBool("sounds", true));
  ctx.audio.start(ctx.config.getFloat("volume", 0.6f, 0.0f, 1.0f));
  ctx.say("PROGRAM_START", {ctx.speech.currentLabel()});
  if (isWine()) ctx.announce("RUNNING_UNDER_WINE", {wineVersion()});

  // Menus outside a match take keys in BlindCraft's own window, not the
  // console (where NVDA would also read the console line on each arrow).
  KeyWindow console;
  console.create(L"BlindCraft");
  if (!isWine() && ctx.speech.currentId() != "sapi" && ctx.speech.currentId() != "none" &&
      !ctx.config.getBool("show_console", false)) {
    // A screen reader is speaking everything; the console is only a log.
    if (HWND con = GetConsoleWindow()) ShowWindow(con, SW_MINIMIZE);
    console.focus();
  }
  writeStartupLog(ctx, base);

  std::string scDir = findStarCraftDir(ctx.config.getString("starcraft_path", ""));
  if (opt.install || scDir.empty()) {
    if (!opt.install) {
      // No StarCraft found: offer the install assistant instead of giving up.
      bool chose = false, install = false;
      MenuStack menu(ctx);
      Menu m;
      m.title = ctx.t("NO_STARCRAFT_TITLE");
      m.pages.push_back({m.title,
                         {{ctx.t("NO_STARCRAFT_INSTALL"), [&] { chose = install = true; }},
                          {ctx.t("NO_STARCRAFT_EXIT"), [&] { chose = true; }}}});
      menu.onCloseLast = [&] { chose = true; };
      menu.reset(std::move(m));
      while (!chose) {
        KeyEvent k;
        if (console.poll(k, 100)) menu.key(k);
      }
      if (!install) {
        ctx.say("ERR_NO_STARCRAFT_DIR");
        waitForAnyKey(console);
        return 1;
      }
    }
    Installer installer(ctx, console);
    const std::string installed = installer.run();
    if (installed.empty()) {
      ctx.say("PROGRAM_SHUTDOWN");
      waitForAnyKey(console);
      return 1;
    }
    scDir = installed;
  }
  {
    Installer check(ctx, console);
    if (!check.checkVersion(scDir)) {
      ctx.say("PROGRAM_SHUTDOWN");
      Sleep(800);
      return 0;
    }
  }

  if (!ctx.keys.start()) ctx.announce("ERR_KEYBOARD_HOOK");

  ctx.scDir = scDir;
  ctx.log = [](const std::string& line) { appendToLog(exeDir(), line); };
  GameSetup setup(ctx, scDir);
  MenuReader screens(ctx);
  GameChoice chosen = setup.lastChoice();  // what StarCraft was last told to start
  HANDLE ownProcess = nullptr;

  auto launch = [&]() -> bool {
    {
      Installer check(ctx, console);
      if (!check.prepareLaunch(scDir)) return false;
    }
    // StarCraft saves its own volumes when it closes, so BlindCraft's choices
    // (game menu, F10) are put back before every start.
    for (const char* opt : {"music", "sfx"}) {
      const std::string v = ctx.config.getString(std::string("starcraft_") + opt, "");
      if (v.empty()) continue;
      const int n = std::max(0, std::min(100, std::atoi(v.c_str())));
      if (!setStarCraftOption(opt, static_cast<DWORD>(n)))
        appendToLog(exeDir(), std::string("Could not set StarCraft's ") + opt + " volume");
    }
    ctx.say("LAUNCHING");
    std::vector<std::string> seen;  // message boxes StarCraft shows while BWAPI loads
    LaunchResult r = launchWithBwapi(scDir, [&](DWORD pid) {
      for (const auto& t : windowTextsOf({pid})) {
        if (std::find(seen.begin(), seen.end(), t) != seen.end() || seen.size() >= 20) continue;
        seen.push_back(t);
        appendToLog(exeDir(), "StarCraft window while loading BWAPI: " + t);
      }
    });
    appendToLog(exeDir(), "Launch " + joinPath(scDir, "StarCraft.exe") + ": " +
                              (r.ok ? std::string("ok") : r.errorKey + " " + r.errorDetail));
    if (r.ok && !r.discCheckFixed)
      appendToLog(exeDir(), "Disc check not fixed: the original StarCraft campaigns may not start");
    if (!r.ok) {
      ctx.audio.error();
      ctx.say(r.errorKey, {r.errorDetail});
      return false;
    }
    if (ownProcess) CloseHandle(ownProcess);
    ownProcess = r.process;
    if (chosen.mode == GameChoice::Mode::Campaign) screens.startCampaign(chosen.campaign);
    return true;
  };

  if (!isStarCraftRunning() && !opt.noLaunch) {
    if (!runConsoleSetup(setup, console, chosen)) {
      ctx.say("PROGRAM_SHUTDOWN");
      Sleep(800);
      return 0;
    }
    if (!launch()) {
      waitForAnyKey(console);
      return 1;
    }
  } else if (opt.forceSetup) {
    GameChoice choice;
    runConsoleSetup(setup, console, choice);
    ctx.announce("SETUP_SAVED_RESTART");
  }

  if (!connect(ctx, console, ownProcess)) {
    waitForAnyKey(console);
    return 1;
  }

  // Setup reopened with F9 at StarCraft's menus (between matches).
  bool restartRequested = false;
  setup.onStart = [&](const GameChoice& c) {
    ctx.keys.setCaptureAll(false);
    chosen = c;
    if (ownProcess) {
      restartRequested = true;
    } else {
      ctx.say("SETUP_SAVED_RESTART");
    }
  };
  setup.onCancel = [&] {
    ctx.keys.setCaptureAll(false);
    ctx.say("SETUP_CLOSED");
  };

  std::unique_ptr<Session> session;
  bool wasInGame = false;
  std::string result;    // of the match that ended at endedMs
  uint64_t endedMs = 0;  // 0: already said
  uint64_t lastWindowCheck = 0;
  for (;;) {
    BWAPI::BWAPIClient.update();
    ctx.nowMs = nowMs();
    if (!BWAPI::BWAPIClient.isConnected()) {
      session.reset();
      screens.rest();
      ctx.keys.setInGame(false);
      if (ownProcess && WaitForSingleObject(ownProcess, 0) == WAIT_OBJECT_0) {
        ctx.say("STARCRAFT_EXITED");
        break;
      }
      ctx.say("CONNECTION_LOST");
      if (!connect(ctx, console, ownProcess)) break;
      continue;
    }
    if (ctx.nowMs - lastWindowCheck > 1000) {
      lastWindowCheck = ctx.nowMs;
      const HWND w = findStarCraftWindow();
      ctx.keys.setGameWindow(w);
      ctx.starcraft.attach(w, ownProcess);
      // The title tells which of the two StarCraft runs as. Once it has been
      // Brood War, the CD key files are good (Installer::ensureKeyFiles).
      wchar_t title[32] = {};
      if (w && GetWindowTextW(w, title, 32) && lstrcmpiW(title, L"Brood War") == 0 &&
          ctx.config.getString("brood_war_works", "") != scDir) {
        ctx.config.set("brood_war_works", scDir);
        ctx.saveConfig();
      }
    }

    const bool inGame = BWAPI::Broodwar->isInGame();
    if (inGame && !session) {
      session = std::make_unique<Session>(ctx);
      // StarCraft pauses a single-player game while its window is in the
      // background, and BlindCraft's window was in front while it loaded.
      if (HWND w = findStarCraftWindow()) {
        if (IsIconic(w)) ShowWindow(w, SW_RESTORE);
        SetForegroundWindow(w);
        ctx.keys.setGameWindow(w);
      }
      bool sawStart = false;
      for (const auto& e : BWAPI::Broodwar->getEvents())
        if (e.getType() == BWAPI::EventType::MatchStart) sawStart = true;
      // Joined mid-match (BlindCraft restarted): there is no start event.
      if (!sawStart) session->onStart();
    }
    if (session) {
      for (const auto& e : BWAPI::Broodwar->getEvents()) session->onEvent(e);
    }
    if (!inGame && wasInGame) {
      endedMs = ctx.nowMs;
      result = session ? session->result() : std::string();
      session.reset();
    }
    // Loading a saved game ends the match too, with another one right behind
    // it: that is no defeat, so wait until StarCraft shows its menus.
    if (inGame) {
      endedMs = 0;
    } else if (endedMs && (ctx.starcraft.mode() == GameMode::Menus || ctx.nowMs - endedMs > 3000)) {
      endedMs = 0;
      if (!result.empty()) ctx.announce(result);
      ctx.announce("BACK_AT_MENUS");
    }
    if (inGame != wasInGame) screens.rest();
    wasInGame = inGame;
    ctx.keys.setInGame(inGame && !setup.isOpen());
    if (session) {
      screens.gameFrame();
    } else if (!setup.isOpen()) {
      screens.menuFrame(chosen.mode != GameChoice::Mode::Manual && chosen.mode != GameChoice::Mode::Campaign);
    }

    console.pump();
    KeyEvent k;
    while (ctx.keys.poll(k)) {
      if (setup.isOpen()) {
        setup.key(k);
      } else if (session && screens.reading() && k.kind == KeyEvent::Kind::Key) {
        screens.key(k);
      } else if (session) {
        if (k.kind == KeyEvent::Kind::ChatStarted && k.vk == VK_F7) KeyboardHook::typeKey(VK_RETURN);
        session->onKey(k);
      } else if (k.vk == VK_F9) {
        screens.rest();
        ctx.keys.setCaptureAll(true);
        setup.open(true);
      } else {
        screens.key(k);
      }
    }
    if (session) session->onFrame();
    if (session && session->exitRequested()) {
      session.reset();
      ctx.keys.setInGame(false);
      if (!ownProcess) {
        // Attached to a StarCraft started elsewhere: close that one, since
        // the player asked to exit it.
        HWND w = findStarCraftWindow();
        DWORD pid = 0;
        if (w) GetWindowThreadProcessId(w, &pid);
        if (pid) ownProcess = OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
      }
      BWAPI::Broodwar->leaveGame();
      BWAPI::BWAPIClient.update();
      BWAPI::BWAPIClient.disconnect();
      closeOwnStarCraft(ownProcess);
      ctx.say("STARCRAFT_EXITED");
      break;
    }

    if (restartRequested) {
      restartRequested = false;
      ctx.say("RESTARTING_STARCRAFT");
      BWAPI::BWAPIClient.disconnect();
      closeOwnStarCraft(ownProcess);
      screens.rest();
      ctx.starcraft.close();
      if (!launch() || !connect(ctx, console, ownProcess)) break;
      lastWindowCheck = 0;
    }
  }

  ctx.keys.stop();
  ctx.say("PROGRAM_SHUTDOWN");
  Sleep(800);
  ctx.audio.shutdown();
  ctx.speech.shutdown();
  if (ownProcess) CloseHandle(ownProcess);
  return 0;
}

int main(int argc, char** argv) {
  // Take the current directory out of the DLL search path, so a stray DLL
  // in whatever folder BlindCraft was started from is never loaded.
  SetDllDirectoryW(L"");
  try {
    return run(argc, argv);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "BlindCraft: fatal error: %s\n", e.what());
    MessageBeep(MB_ICONERROR);
    return 2;
  }
}
