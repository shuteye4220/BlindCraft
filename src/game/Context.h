// BlindCraft - services shared by the whole program.
// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "../audio/Audio.h"
#include "../core/Config.h"
#include "../core/Lang.h"
#include "../core/Text.h"
#include "../platform/Dialogs.h"
#include "../platform/KeyboardHook.h"
#include "../speech/Speech.h"

namespace bc {

struct Context {
  Config config;
  std::string configPath;
  std::string langDir;
  std::string langCode;  // e.g. "en"
  Translator tr;
  Speech speech;
  Audio audio;
  KeyboardHook keys;
  StarCraftMemory starcraft;  // StarCraft's own screens; attached by the main loop
  uint64_t nowMs = 0;  // updated once per loop iteration
  std::string scDir;   // StarCraft's folder, for reading its archives
  std::function<void(const std::string&)> log;  // a line in BlindCraft's log, if set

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
