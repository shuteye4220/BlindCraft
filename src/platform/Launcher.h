// BlindCraft - finding, starting and injecting StarCraft 1.16.1.
// SPDX-License-Identifier: MIT
#pragma once

#include <string>
#include <vector>

#include "Win.h"

namespace bc {

struct LaunchResult {
  bool ok = false;
  std::string errorKey;     // lang key describing what went wrong
  std::string errorDetail;  // Win32 text, path, etc. (not translated)
  HANDLE process = nullptr; // on success: the StarCraft we started (caller closes)
  DWORD pid = 0;
};

// Folder holding StarCraft.exe: the configured path if it is valid, else
// BlindCraft's own folder, its parent, or the install path in the registry.
// Returns "" when nothing is found.
std::string findStarCraftDir(const std::string& configured);

// "1.16.1.1" etc. from StarCraft.exe's version resource, or "" if unknown.
std::string starCraftVersion(const std::string& scDir);

// The StarCraft window, if StarCraft is running.
HWND findStarCraftWindow();
bool isStarCraftRunning();

// Starts StarCraft suspended, loads bwapi-data\BWAPI.dll into it, then lets
// it run. Never touches a StarCraft that is already running.
LaunchResult launchWithBwapi(const std::string& scDir);

// Closes a StarCraft that BlindCraft itself started (never any other
// process): asks its window to close, then ends it if it doesn't within
// `waitMs`. Used only between matches, to restart with new game settings.
void closeOwnStarCraft(HANDLE process, DWORD waitMs = 5000);

// Ends running programs named `exeName` (e.g. L"StarCraft.exe") whose file
// lives inside `dir`. Used by the install assistant to stop what Blizzard's
// patcher starts afterwards. Returns how many were ended.
int endProgramsInFolder(const std::string& dir, const wchar_t* exeName);
// Process ids of running programs whose file lives inside `dir`.
std::vector<DWORD> programsInFolder(const std::string& dir);

} // namespace bc
