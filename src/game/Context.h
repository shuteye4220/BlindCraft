// BlindCraft - services shared by the whole program.
// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "../audio/Audio.h"
#include "../core/Config.h"
#include "../core/Journal.h"
#include "../core/Lang.h"
#include "../core/Text.h"
#include "../platform/KeyboardHook.h"
#include "../speech/Speech.h"

namespace bc {

struct Context {
  Config config;
  std::string configPath;
  std::string langDir;
  std::string langCode;  // e.g. "en"
  std::string keymapsDir;
  std::string userKeysPath;  // personal key overrides (keys.ini)
  Translator tr;
  Speech speech;
  Audio audio;
  KeyboardHook keys;
  uint64_t nowMs = 0;  // updated once per loop iteration
  std::string scDir;   // StarCraft's folder, for reading its archives
  std::function<void(const std::string&)> log;  // a line in BlindCraft's log, if set
  // What just happened, for Ctrl+Shift+F2's bug report. `clock` labels each
  // line (the game time during a match).
  Journal journal;
  std::function<std::string()> clock;
  void note(const std::string& kind, const std::string& text) {
    journal.add(nowMs, clock ? clock() : std::string(), kind, text);
  }

  // Translate and speak. `interrupt` cuts off what is being said.
  void say(const std::string& key, const std::vector<std::string>& args = {},
           bool interrupt = true) {
    speech.say(tr.tr(key, args), interrupt);
  }
  // Queue after the current speech instead of interrupting it.
  void announce(const std::string& key, const std::vector<std::string>& args = {}) {
    speech.say(tr.tr(key, args), false);
  }
  void sayText(const std::string& text, bool interrupt = true) { speech.say(text, interrupt); }
  std::string t(const std::string& key, const std::vector<std::string>& args = {}) const {
    return tr.tr(key, args);
  }

  // Loads lang\<code>.lang over English. Returns false if the file is missing.
  bool loadLanguage(const std::string& code);
  // Codes of the .lang files in langDir, sorted.
  std::vector<std::string> availableLanguages() const;
  void saveConfig() { config.save(configPath); }
};

} // namespace bc
