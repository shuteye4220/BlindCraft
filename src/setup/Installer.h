// BlindCraft - accessible install of StarCraft + Brood War from the CDs.
// SPDX-License-Identifier: MIT
//
// Blizzard's setup program draws its own buttons, so screen readers can't
// use it. It isn't needed: since patch 1.15.2 StarCraft runs from a folder
// holding a handful of files from the CDs' INSTALL.EXE archives, plus the
// INSTALL.EXE files themselves renamed to StarCraft.mpq and BroodWar.mpq.
// This assistant does exactly that, then runs Blizzard's own 1.16.1 patch
// and stops anything the patcher starts before it can update the game past
// 1.16.1. Everything is spoken; nothing needs the mouse.
#pragma once

#include <string>
#include <vector>

#include "../game/Context.h"
#include "../game/Menu.h"
#include "../platform/KeyWindow.h"

namespace bc {

class Installer {
 public:
  Installer(Context& ctx, KeyWindow& in);
  // Runs the whole assistant. Returns the StarCraft folder on success, ""
  // if the player cancelled or it failed.
  std::string run();
  // Checks, just before StarCraft starts, what BWAPI needs to load: its
  // DLL in <scDir>\bwapi-data (copied from BlindCraft's own bwapi-data if
  // missing) and Microsoft's 32-bit Visual C++ runtime, which it offers to
  // download from Microsoft and install. Logs to BlindCraft.log. Returns
  // false if something is still missing; what is missing has been spoken.
  bool prepareLaunch(const std::string& scDir);
  // Logs StarCraft.exe's versions to BlindCraft.log. If they aren't 1.16.1,
  // offers to run the 1.16.1 patch again, start anyway, or exit. Returns
  // false if the player chose to exit.
  bool checkVersion(const std::string& scDir);

 private:
  enum class Disc { None, StarCraft, BroodWar };
  struct DiscInfo {
    Disc kind = Disc::None;
    std::string root;     // folder holding the archive, e.g. "D:\" ("" for images)
    std::string archive;  // INSTALL.EXE: full path, or its path inside the image
    std::string image;    // disc image file (.iso/.bin/...), if this is one
    std::string label;    // image volume name, for logs
  };
  enum class Result { Ok, WrongDisc, Failed };

  // Blocking menu: returns the chosen index, or -1 for Escape.
  int ask(const std::string& title, const std::vector<std::string>& options, int initial = 0);
  bool askLine(const std::string& prompt, std::string& out);

  std::string chooseFolder();
  bool installDisc(Disc kind, const std::string& dir);
  DiscInfo findDisc(Disc wanted) const;
  DiscInfo identify(const std::string& root) const;
  DiscInfo identifyImage(const std::string& file) const;
  std::vector<DiscInfo> findImages(Disc wanted) const;
  Result installFrom(const DiscInfo& disc, Disc kind, const std::string& dir);
  bool extractFrom(const std::string& archive, Disc kind, const std::string& dir);
  bool copyArchive(const DiscInfo& disc, const std::string& target);
  void copyDiscMaps(const DiscInfo& disc, const std::string& dir);
  void copyImageMaps(const DiscInfo& disc, const std::string& dir);
  void writeRegistry(const std::string& dir);
  bool patch(const std::string& dir);
  std::string findPatch(const std::string& dir) const;
  bool downloadPatch(const std::string& dir, std::string& path);
  bool runPatcher(const std::string& patchPath, const std::string& dir);
  void preparePatchTargets(const std::string& dir);
  bool ensureMachineInstallPath(const std::string& dir);
  bool addRevertSources(const std::string& dir, const std::string& patchPath);
  void restoreRevertArchive(const std::string& dir);
  void logArchiveInventory(const std::string& scDir);
  void repairMissingFonts(const std::string& scDir);
  void repairStartupData(const std::string& scDir);
  bool ensureKeyFiles(const std::string& scDir);
  void speakDialogs(const std::vector<DWORD>& pids);
  bool installBwapi(const std::string& dir);
  bool installVcRuntime();
  void log(const std::string& line);

  Context& ctx_;
  KeyWindow& in_;
  MenuStack menus_;
  std::string logPath_;
  std::vector<std::string> spokenDialogs_;
};

} // namespace bc
