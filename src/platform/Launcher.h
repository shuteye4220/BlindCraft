// BlindCraft - finding, starting and injecting StarCraft 1.16.1.
// SPDX-License-Identifier: MIT
#pragma once

#include <functional>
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
  bool discCheckFixed = false;  // the original campaigns can find their missions
};

// Folder holding StarCraft.exe: the configured path if it is valid, else
// BlindCraft's own folder, its parent, or the install path in the registry.
// Returns "" when nothing is found.
std::string findStarCraftDir(const std::string& configured);

// StarCraft.exe's version resource: the file version and the product
// version ("1.16.1.1" etc., "" if unknown). BWAPI checks the product one.
struct ExeVersion {
  std::string file;
  std::string product;
};
ExeVersion starCraftVersions(const std::string& scDir);
// True when both versions are 1.16.1 (any fourth number), as BWAPI needs.
bool isBwapiVersion(const ExeVersion& v);
// The product version, kept for messages.
std::string starCraftVersion(const std::string& scDir);

// Texts of the visible top-level windows (and their controls) that belong
// to any of `pids`, e.g. a message box. At most 20.
std::vector<std::string> windowTextsOf(const std::vector<DWORD>& pids);

// The StarCraft window, if StarCraft is running.
HWND findStarCraftWindow();
bool isStarCraftRunning();

// Starts StarCraft suspended, loads bwapi-data\BWAPI.dll into it, then lets
// it run. Never touches a StarCraft that is already running. While BWAPI
// loads, `whileLoading` (if set) is called about 5 times a second with
// StarCraft's process id, e.g. to log a message box BWAPI shows. Loading
// waits as long as StarCraft shows a window, else up to 30 seconds.
LaunchResult launchWithBwapi(const std::string& scDir,
                             const std::function<void(DWORD pid)>& whileLoading = {});

// Closes a StarCraft that BlindCraft itself started (never any other
// process): asks its window to close, then ends it if it doesn't within
// `waitMs`. Used only between matches, to restart with new game settings.
void closeOwnStarCraft(HANDLE process, DWORD waitMs = 5000);

// Ends running programs named `exeName` (e.g. L"StarCraft.exe") whose file
// lives inside `dir`. Used by the install assistant to stop what Blizzard's
// patcher starts afterwards. Returns how many were ended.
int endProgramsInFolder(const std::string& dir, const wchar_t* exeName);
// Process ids of running programs named `exeName`, wherever they live.
std::vector<DWORD> programsNamed(const wchar_t* exeName);
// Process ids of running programs whose file lives inside `dir`.
std::vector<DWORD> programsInFolder(const std::string& dir);

// StarCraft's own options, kept as DWORDs under the registry key
// HKCU\Software\Blizzard Entertainment\Starcraft (Storm's SRegLoadValue). StarCraft reads them at start
// and writes its copies back when it closes. Names and ranges come from its
// settings table at 0x519f68 in 1.16.1: music and sfx are 0..100.
bool setStarCraftOption(const char* name, DWORD value);
bool getStarCraftOption(const char* name, DWORD& value);

} // namespace bc
