// SPDX-License-Identifier: MIT
//
// Key handling. The full key list is in docs/KEYS.md; keep the two in step.
#include "Session.h"

#include <cctype>

#include <algorithm>

#include "../core/Direction.h"
#include "../core/KeyCombo.h"
#include "../platform/Win.h"

using namespace BWAPI;

namespace bc {

Session::Session(Context& ctx) : ctx_(ctx), d_(ctx), menus_(ctx) {
  d_.numberOf = [this](Unit u) { return unitNumber(u); };
  loadKeyRemap();
  reloadQuickKeyMap();
  loadCueSounds();
  rts_ = ctx_.config.getString("controls", "soundrts") != "classic";
  ctx_.keys.setRtsControls(rts_);
}

void Session::setRtsControls(bool on) {
  rts_ = on;
  zoom_ = false;
  target_ = nullptr;
  quickLayer_ = QuickLayer::None;
  ctx_.keys.setRtsControls(on);
  ctx_.config.set("controls", on ? "soundrts" : "classic");
  ctx_.saveConfig();
  ctx_.audio.modeChange();
  ctx_.say(on ? "CONTROLS_RTS" : "CONTROLS_CLASSIC");
  if (on) setSquare(cursor_.x / squareSize(), cursor_.y / squareSize(), false);
}

void Session::onStart() {
  assignNumbers();
  // Journal lines get the game time: "12:34".
  ctx_.clock = [] {
    if (!Broodwar->isInGame()) return std::string();
    const int s = Broodwar->getFrameCount() / 24;
    return std::to_string(s / 60) + (s % 60 < 10 ? ":0" : ":") + std::to_string(s % 60);
  };
  ctx_.note("game", "started on " + Broodwar->mapFileName());
  // Without this flag BWAPI blocks the player's own mouse and keyboard.
  Broodwar->enableFlag(Flag::UserInput);
  mapW_ = Broodwar->mapWidth();
  mapH_ = Broodwar->mapHeight();
  Player me = Broodwar->self();

  std::string line = ctx_.t("GAME_START", {Broodwar->mapName()});
  if (me && !Broodwar->isReplay()) {
    std::string vs;
    for (Player p : Broodwar->enemies()) {
      if (!vs.empty()) vs += ", ";
      vs += d_.name(p->getRace());
    }
    line += " " + ctx_.t("MATCHUP", {d_.name(me->getRace()), vs.empty() ? "?" : vs});
    // Did StarCraft give you the race you chose? (A reported problem; the
    // log line says which game type and races were involved.)
    const std::string chosen = ctx_.config.getString("setup_race", "Random");
    const std::string mode = ctx_.config.getString("setup_mode", "");
    auto lower = [](std::string x) {
      for (char& ch : x) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
      return x;
    };
    if (mode != "manual" && lower(chosen).rfind("random", 0) != 0 && lower(chosen) != lower(me->getRace().getName())) {
      line += " " + ctx_.t("RACE_MISMATCH", {d_.name(me->getRace()), chosen});
      if (ctx_.log)
        ctx_.log("Race mismatch: chose " + chosen + ", got " + me->getRace().getName() + "; enemy race chosen " +
                 ctx_.config.getString("setup_enemy_race", "?") + ", game type " +
                 ctx_.config.getString("setup_game_type", "?") + ", map " + Broodwar->mapFileName() +
                 ", enemies " + vs);
    }
    const TilePosition home = me->getStartLocation();
    if (home.isValid()) {
      const Compass area = mapArea(home.x, home.y, mapW_, mapH_);
      line += " " + (area == Compass::Here ? ctx_.t("BASE_AREA_CENTRE")
                                           : ctx_.t("BASE_AREA", {ctx_.t(compassKey(area))}));
      cursor_ = TilePosition(home.x + 2, home.y + 1);
    }
    for (UpgradeType u : UpgradeTypes::allUpgradeTypes())
      upgradeLevels_[u.getID()] = me->getUpgradeLevel(u);
    for (TechType t : TechTypes::allTechTypes())
      if (me->hasResearched(t)) researched_.insert(t.getID());
  }
  if (rts_) {
    setSquare(cursor_.x / squareSize(), cursor_.y / squareSize(), false);
    line += " " + ctx_.t("START_SQUARE", {squareName(squareX_, squareY_)});
    ctx_.say("PRESS_F1_FOR_HELP_AFTER", {line});
  } else {
    ctx_.say("PRESS_H_FOR_HELP_AFTER", {line});
  }
  followCamera();
}

void Session::onEnd(bool isWinner) {
  silenceMovement();
  quickLayer_ = QuickLayer::None;
  flushBatches();
  ctx_.say(isWinner ? "VICTORY" : "DEFEAT", {}, false);
}

void Session::onFrame() {
  if (rts_) followGroup();
  watchUnits();
  if (Broodwar->getFrameCount() % 2 == 0) movementSounds();
  if (!dropJobs_.empty() && Broodwar->getFrameCount() % 6 == 0) checkDropJobs();
  if (ctx_.nowMs - lastTickMs_ >= 1000) {
    lastTickMs_ = ctx_.nowMs;
    tick();
  }
  flushBatches();
}

void Session::setMode(Mode m) {
  mode_ = m;
  ctx_.audio.modeChange();
  if (m == Mode::Navigate) {
    ctx_.say("MODE_NAVIGATION");
  } else {
    buildCategories();
    ctx_.say("MODE_SELECTION");
    speakCategoryUnit();
  }
}

void Session::onKey(const KeyEvent& k) {
  switch (k.kind) {
    case KeyEvent::Kind::PassthroughOn: quickLayer_ = QuickLayer::None; ctx_.say("KEYS_TO_STARCRAFT"); return;
    case KeyEvent::Kind::PassthroughOff: ctx_.say("KEYS_TO_BLINDCRAFT"); return;
    case KeyEvent::Kind::ChatStarted: quickLayer_ = QuickLayer::None; ctx_.say("CHAT_OPEN"); return;
    case KeyEvent::Kind::ChatEnded: ctx_.say("CHAT_CLOSED"); return;
    case KeyEvent::Kind::Key: break;
  }
  if (!k.repeat) {
    const std::string name = KeyCombo{k.vk, k.ctrl, k.shift, k.alt}.name();
    ctx_.note("key", name.empty() ? "key " + std::to_string(k.vk) : name);
  }
  // Ctrl+Shift+F2: a bug report of the last few minutes, from anywhere.
  if (k.vk == VK_F2 && k.ctrl && k.shift) {
    if (!k.repeat) writeReport();
    return;
  }
  // F10 is StarCraft's game menu key; StarCraft's own menu doesn't read, so
  // BlindCraft's spoken one opens instead, over anything else.
  if (k.vk == VK_F10 && !k.repeat) {
    quickLayer_ = QuickLayer::None;
    menus_.clear();
    openGameMenu();
    return;
  }
  if (captureKey(k)) return;  // waiting for a new key in the key bindings menu
  if (k.vk == VK_F1 && k.ctrl && k.shift) {
    setRtsControls(!rts_);
    return;
  }
  if (menus_.isOpen()) {
    menus_.key(k);
    return;
  }
  if (k.vk == VK_PAUSE) {
    quickLayer_ = QuickLayer::None;
    togglePause();
    return;
  }
  if (rts_) {
    // Quick-command layers are evaluated on the raw physical key before the
    // legacy rts_keys remap so personal keys.ini bindings are never distorted.
    if (handleQuickKey(k)) return;
    if (tryTriggerQuickLayer(k)) return;
    KeyEvent key = k;
    applyRemap(key);  // custom keys act as the default key of their action
    const bool ordersKey = key.vk == 'A' || key.vk == VK_RETURN || key.vk == VK_BACK;
    if ((!Broodwar->self() || Broodwar->isReplay()) && ordersKey) {
      ctx_.audio.error();
      ctx_.say("NOT_IN_REPLAY");
      return;
    }
    rtsKey(key);
    return;
  }
  // Replays and observer slots have no player of our own: allow looking
  // around (cursor, I, L, E, help, speech keys) but no orders or menus.
  if (!Broodwar->self() || Broodwar->isReplay()) {
    switch (k.vk) {
      case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN: case 'N':
      case VK_PRIOR: case VK_NEXT: navigateKey(k); return;
      case 'I': case 'L': case 'E': case 'W': case 'H': case VK_F1: case VK_F2: case VK_F12:
      case VK_ESCAPE: case 'J': globalKey(k); return;
      default: ctx_.audio.error(); ctx_.say("NOT_IN_REPLAY"); return;
    }
  }
  if (globalKey(k)) return;
  if (mode_ == Mode::Select) selectKey(k);
  else navigateKey(k);
}

bool Session::globalKey(const KeyEvent& k) {
  const int vk = k.vk;
  if (k.ctrl && vk >= '0' && vk <= '9') { setGroup(vk - '0'); return true; }
  if (k.shift && vk >= '0' && vk <= '9') { addToGroup(vk - '0'); return true; }
  if (vk >= '0' && vk <= '9') { recallGroup(vk - '0'); return true; }

  switch (vk) {
    case VK_F1: help(); return true;
    case 'H': help(); return true;
    case VK_F2:
      if (k.shift) ctx_.speech.previous();
      else ctx_.speech.repeatLast();
      return true;
    case VK_F12: {
      std::string label = ctx_.speech.cycle();
      ctx_.config.set("speech", ctx_.speech.currentId());
      ctx_.saveConfig();
      ctx_.say("SPEECH_SWITCHED", {label});
      return true;
    }
    case VK_TAB:
      setMode(mode_ == Mode::Navigate ? Mode::Select : Mode::Navigate);
      return true;
    case VK_RETURN:
      if (k.ctrl) togglePause();
      else openActionMenu();
      return true;
    case VK_BACK: clearSelection(); return true;
    case VK_HOME: {
      const TilePosition home = d_.home();
      if (home.isValid()) setCursor(TilePosition(home.x + 2, home.y + 1), true, true);
      return true;
    }
    case VK_OEM_PLUS: case VK_ADD:
      if (k.ctrl) { changeSpeed(+1); return true; }
      return false;
    case VK_OEM_MINUS: case VK_SUBTRACT:
      if (k.ctrl) { changeSpeed(-1); return true; }
      return false;
    case VK_PRIOR: case VK_NEXT:
      if (k.ctrl) {
        ctx_.audio.setVolume(ctx_.audio.volume() + (vk == VK_PRIOR ? 0.1f : -0.1f));
        ctx_.config.set("volume", std::to_string(ctx_.audio.volume()));
        ctx_.saveConfig();
        ctx_.say("VOLUME", {arg(static_cast<int>(ctx_.audio.volume() * 100 + 0.5f))});
        ctx_.audio.menuMove();
        return true;
      }
      return false;
    default: break;
  }

  if (k.ctrl) {
    switch (vk) {
      case 'L': cycleLanguage(); return true;
      case 'G': writeMissingTranslations(); return true;
      case 'M': {
        const bool on = !ctx_.audio.enabled();
        ctx_.audio.setEnabled(on);
        ctx_.config.setBool("sounds", on);
        ctx_.saveConfig();
        ctx_.say(on ? "SOUNDS_ON" : "SOUNDS_OFF");
        return true;
      }
      case 'K': {
        const bool on = !ctx_.config.getBool("speak_coordinates", false);
        ctx_.config.setBool("speak_coordinates", on);
        ctx_.saveConfig();
        ctx_.say(on ? "COORDS_ON" : "COORDS_OFF");
        return true;
      }
      case 'T': case 'Y': case 'U': {
        const int i = vk == 'T' ? 0 : vk == 'Y' ? 1 : 2;
        bookmarks_[i] = cursor_;
        bookmarkSet_[i] = true;
        ctx_.say("BOOKMARK_SET", {arg(i + 1)});
        return true;
      }
      default: return false;  // Ctrl+arrows etc. belong to the modes
    }
  }

  switch (vk) {
    case 'C': setMode(Mode::Navigate); return true;
    case 'X': setMode(Mode::Select); return true;
    case 'R': speakResources(); return true;
    case 'Q': speakProduction(); return true;
    case 'E': speakEnemies(); return true;
    case 'L': speakLocation(); return true;
    case 'I': describeCursor(true); return true;
    case 'V': speakSelection(); return true;
    case 'B': openBuildMenu(); return true;
    case 'F': openProductionMenu(); return true;
    case 'W': cycleFilter(); return true;
    case 'J':
      if (lastAlert_.isValid()) setCursor(lastAlert_, true, true);
      else ctx_.say("NO_ALERT");
      return true;
    case 'T': case 'Y': case 'U': {
      const int i = vk == 'T' ? 0 : vk == 'Y' ? 1 : 2;
      if (bookmarkSet_[i]) {
        ctx_.say("BOOKMARK_JUMP", {arg(i + 1)});
        setCursor(bookmarks_[i], true, true);
      } else {
        ctx_.say("BOOKMARK_NOT_SET", {arg(i + 1)});
      }
      return true;
    }
    case 'A': case 'M': case 'S': case 'P': case 'G': case 'D':
      command(static_cast<char>(vk), k.shift);
      return true;
    case VK_ESCAPE:
      if (mode_ != Mode::Navigate) setMode(Mode::Navigate);
      else ctx_.speech.stop();
      return true;
    default: return false;
  }
}

void Session::navigateKey(const KeyEvent& k) {
  int dx = 0, dy = 0;
  switch (k.vk) {
    case VK_LEFT: dx = -1; break;
    case VK_RIGHT: dx = 1; break;
    case VK_UP: dy = -1; break;
    case VK_DOWN: dy = 1; break;
    case VK_SPACE:
      if (k.ctrl) selectSameTypeNearCursor();
      else toggleSelect(unitAtCursor());
      return;
    case 'N': cycleUnitAtCursor(k.shift ? -1 : 1); return;
    case VK_PRIOR: cycleFilterList(-1); return;
    case VK_NEXT: cycleFilterList(1); return;
    default: return;
  }
  if (k.ctrl) jumpInDirection(dx, dy);
  else if (filter_ != Filter::Map && !k.shift) jumpInDirection(dx, dy);
  else moveCursor(dx, dy, k.shift ? 8 : 1);
}

void Session::selectKey(const KeyEvent& k) {
  if (categories_.empty()) {
    if (k.vk == VK_UP || k.vk == VK_DOWN || k.vk == VK_LEFT || k.vk == VK_RIGHT)
      ctx_.say("NO_UNITS_AVAILABLE");
    return;
  }
  switch (k.vk) {
    case VK_LEFT: case VK_RIGHT: {
      buildCategories();  // refresh: units die and get built all the time
      if (categories_.empty()) return;
      if (catIndex_ >= categories_.size()) catIndex_ = 0;
      catIndex_ = (catIndex_ + (k.vk == VK_RIGHT ? 1 : categories_.size() - 1)) % categories_.size();
      unitIndex_ = 0;
      ctx_.audio.menuMove();
      speakCategoryUnit();
      return;
    }
    case VK_UP: case VK_DOWN: {
      auto& units = categories_[catIndex_].units;
      if (units.empty()) return;
      const size_t before = unitIndex_;
      unitIndex_ = (unitIndex_ + (k.vk == VK_DOWN ? 1 : units.size() - 1)) % units.size();
      if ((k.vk == VK_DOWN && unitIndex_ < before) || (k.vk == VK_UP && unitIndex_ > before))
        ctx_.audio.menuWrap();
      else
        ctx_.audio.menuMove();
      speakCategoryUnit();
      return;
    }
    case VK_SPACE: {
      auto& units = categories_[catIndex_].units;
      if (unitIndex_ < units.size()) toggleSelect(units[unitIndex_]);
      return;
    }
    case 'A':
      if (k.ctrl) {
        int added = 0;
        for (Unit u : categories_[catIndex_].units) {
          if (u->exists() &&
              std::find(selection_.begin(), selection_.end(), u) == selection_.end()) {
            selection_.push_back(u);
            ++added;
          }
        }
        ctx_.audio.select();
        ctx_.say("CATEGORY_ADDED", {arg(added), categories_[catIndex_].label,
                                    arg(static_cast<int>(selection_.size()))});
      }
      return;
    default: return;
  }
}

void Session::help() {
  if (mode_ == Mode::Select) ctx_.say("HELP_SELECTION");
  else ctx_.say("HELP_NAVIGATION");
  ctx_.announce("HELP_GLOBAL");
  ctx_.announce("HELP_REPORT");
}

} // namespace bc
