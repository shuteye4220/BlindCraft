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

#include "core/ChatPending.h"
#include "core/KeyCombo.h"
#include "core/KeyMap.h"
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
    if (in.poll(k, 500) && k.vk == vkey::Escape) return false;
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
  ctx.keymapsDir = joinPath(base, "keymaps");
  ctx.keysDir = joinPath(base, "keys");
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
  ctx.log = [&ctx](const std::string& line) {
    appendToLog(exeDir(), line);
    ctx.note("log", line);
  };
  ctx.speech.onSay = [&ctx](const std::string& text) { ctx.note("say", text); };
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
  PendingChatOpener pendingChat{KeyboardHook::kChatPendingTimeoutMs};
  uint32_t pendingChatToken = 0;
  bool pendingChatSentEnter = false;
  bool wasInGame = false;
  std::string result;    // of the match that ended at endedMs
  uint64_t endedMs = 0;  // 0: already said
  uint64_t lastWindowCheck = 0;
  for (;;) {
    BWAPI::BWAPIClient.update();
    ctx.nowMs = nowMs();
    if (!BWAPI::BWAPIClient.isConnected()) {
      screens.resetRecovery();
      pendingChat.cancel();
      pendingChatToken = 0;
      pendingChatSentEnter = false;
      ctx.keys.cancelChatPending();
      session.reset();
      screens.rest();
      ctx.keys.setInGame(false);
      if (ownProcess && WaitForSingleObject(ownProcess, 0) == WAIT_OBJECT_0) {
        ctx.say("STARCRAFT_EXITED");
        break;
      }
      ctx.say("CONNECTION_LOST");
      if (!connect(ctx, console, ownProcess)) break;
      lastWindowCheck = 0;
      continue;
    }
    if (lastWindowCheck == 0 || ctx.nowMs - lastWindowCheck > 1000) {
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
        ctx.starcraft.attach(w, ownProcess);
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
      pendingChat.cancel();
      pendingChatToken = 0;
      pendingChatSentEnter = false;
      ctx.keys.cancelChatPending();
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
    if (inGame != wasInGame) {
      screens.rest();
      screens.resetRecovery();
    }
    wasInGame = inGame;
    ctx.keys.setInGame(inGame && !setup.isOpen());
    if (session) {
      screens.gameFrame();
    } else if (!setup.isOpen()) {
      const bool automatic = chosen.mode != GameChoice::Mode::Manual && chosen.mode != GameChoice::Mode::Campaign;
      const bool canRecover = ownProcess && chosen.usesCreateAutoMenu();
      screens.menuFrame(automatic, canRecover);
    }

    console.pump();
    KeyEvent k;
    while (ctx.keys.poll(k)) {
      if (setup.isOpen()) {
        setup.key(k);
      } else if (k.kind == KeyEvent::Kind::ChatPending) {
        // Sound RTS F7: ignore stale queued events from an already-cancelled
        // attempt (prevents double SendInput(Enter) on F7 -> Esc -> F7 within
        // one frame); otherwise clear Session modal state, verify focus &
        // StarCraft memory before sending Enter, and wait for 0x0068C144 != 0.
        if (!session || ctx.keys.chatState() != KeyboardHook::ChatState::Pending ||
            k.token == 0 || k.token != ctx.keys.chatPendingToken()) {
          continue;
        }
        session->onKey(k);
        pendingChatToken = k.token;
        pendingChatSentEnter = false;
        switch (pendingChat.begin(ctx.nowMs, ctx.keys.isGameFocused(), ctx.starcraft.chatOpen())) {
          case PendingChatOpener::Decision::SendEnter:
            if (ctx.keys.typeKeyIfFocused(vkey::Return)) {
              pendingChatSentEnter = true;
            } else {
              pendingChat.cancel();
              if (ctx.keys.cancelChatPending(pendingChatToken)) ctx.audio.error();
              pendingChatToken = 0;
            }
            break;
          case PendingChatOpener::Decision::ConfirmOpen:
            if (ctx.keys.confirmChatOpen(pendingChatToken)) session->onKey(KeyEvent{KeyEvent::Kind::ChatStarted});
            pendingChatToken = 0;
            break;
          case PendingChatOpener::Decision::Cancel:
            if (ctx.keys.cancelChatPending(pendingChatToken)) ctx.audio.error();
            pendingChatToken = 0;
            break;
          case PendingChatOpener::Decision::None:
            break;
        }
      } else if (session && k.kind != KeyEvent::Kind::Key) {
        // PassthroughOn/Off and ChatStarted/Ended always reach Session, even
        // while a native StarCraft dialog is being read.
        session->onKey(k);
      } else if (session && k.vk == vkey::F2 && k.ctrl && k.shift && !k.alt) {
        // Global bug report (or KB_RESERVED while capturing in Key bindings),
        // taking precedence over native-dialog reading so it never re-reads
        // the screen as plain F2.
        session->onKey(k);
      } else if (session && screens.ownsInGameKey(k, ctx.keys.isCapturingKey())) {
        screens.key(k);
      } else if (session) {
        session->onKey(k);
      } else if (k.vk == vkey::F9) {
        const bool recover = screens.offerAutoMenuRecovery();
        screens.rest();
        ctx.keys.setCaptureAll(true);
        setup.open(true, recover);
      } else {
        screens.key(k);
      }
    }
    screens.afterKeys();
    if (pendingChat.active()) {
      const bool hookPending = ctx.keys.chatState() == KeyboardHook::ChatState::Pending &&
                               ctx.keys.chatPendingToken() == pendingChatToken;
      const auto chatOpen = ctx.starcraft.chatOpen();
      const bool focused = ctx.keys.isGameFocused();
      switch (pendingChat.poll(ctx.nowMs, inGame && session != nullptr && !setup.isOpen(), hookPending, focused,
                               chatOpen)) {
        case PendingChatOpener::Decision::ConfirmOpen:
          if (session && ctx.keys.confirmChatOpen(pendingChatToken))
            session->onKey(KeyEvent{KeyEvent::Kind::ChatStarted});
          pendingChatToken = 0;
          pendingChatSentEnter = false;
          break;
        case PendingChatOpener::Decision::Cancel: {
          const bool timedOutOrFailed = ctx.keys.cancelChatPending(pendingChatToken);
          // If Enter was already synthesized and StarCraft opened its chat box
          // right as the player cancelled with Escape (or on timeout), close
          // the orphaned chat box so StarCraft and BlindCraft stay in sync.
          if (pendingChatSentEnter && focused && chatOpen && *chatOpen) {
            ctx.keys.typeKeyIfFocused(vkey::Escape);
          }
          if (timedOutOrFailed) ctx.audio.error();
          pendingChatToken = 0;
          pendingChatSentEnter = false;
          break;
        }
        case PendingChatOpener::Decision::None:
        case PendingChatOpener::Decision::SendEnter:
          break;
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
      screens.resetRecovery();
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
