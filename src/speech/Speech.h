// BlindCraft - speech output.
// SPDX-License-Identifier: MIT
//
// Backends, tried in this order when speech = auto:
//   nvda     NVDA, through nvdaControllerClient.dll (speech + braille)
//   jaws     JAWS, through its FreedomSci.JawsApi COM interface
//   tolk     Tolk.dll if present (JAWS, NVDA, Window-Eyes, SuperNova, ...)
//   zdsr     ZDSR screen reader (ZDSRAPI.dll)
//   boy      Boy screen reader (BoyCtrl.dll)
//   speechd  speech-dispatcher on the Linux host, when running under Wine
//            (so Orca users hear the same voice they already use)
//   sapi     Windows SAPI 5 voices, only when none of the above is running.
//            In auto mode a screen reader started later replaces SAPI.
// Messages are also printed to the console window when no screen reader is
// in use (setting console_echo = auto | on | off).
#pragma once

#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace bc {

class SpeechBackend {
 public:
  virtual ~SpeechBackend() = default;
  virtual const char* id() const = 0;       // "nvda", "sapi", ...
  virtual const char* label() const = 0;    // spoken name
  // Tries to start. Cheap to call again; returns whether it is usable now.
  virtual bool init() = 0;
  // True when the backend was chosen automatically and its screen reader
  // is actually running (e.g. NVDA started). SAPI is always "present".
  virtual bool present() = 0;
  virtual void speak(const std::string& utf8, bool interrupt) = 0;
  virtual void stop() = 0;
  virtual void braille(const std::string&) {}
  // One line for BlindCraft.log: why this backend is or isn't usable.
  virtual std::string status() { return present() ? "available" : "not available"; }
  virtual void shutdown() {}
};

class Speech {
 public:
  Speech();
  ~Speech();

  // `preferred` is an id from the list above or "auto".
  void start(const std::string& preferred);
  void shutdown();

  void say(const std::string& utf8, bool interrupt = true);
  void stop();
  // Repeat the last message (F2) and step back through history (Shift+F2).
  void repeatLast();
  void previous();

  // Switches to the next backend that initialises; returns its label.
  std::string cycle();
  // Per-backend detection results, for BlindCraft.log.
  std::string diagnostics();
  std::string currentId() const;
  std::string currentLabel() const;

  enum class Echo { Auto, On, Off };
  void setEcho(Echo e) { echo_ = e; }
  // Also send messages to the braille display (NVDA and Tolk only).
  void setBraille(bool on) { braille_ = on; }
  // Told every message said (for the bug-report journal), if set.
  std::function<void(const std::string&)> onSay;

 private:
  void sayRaw(const std::string& text, bool interrupt);
  bool recheck();
  bool auto_ = true;
  unsigned long lastRecheck_ = 0;
  std::vector<std::unique_ptr<SpeechBackend>> backends_;
  SpeechBackend* current_ = nullptr;
  std::deque<std::string> history_;
  size_t historyPos_ = 0;
  Echo echo_ = Echo::Auto;
  bool braille_ = true;
};

} // namespace bc
