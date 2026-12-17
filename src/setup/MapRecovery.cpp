// SPDX-License-Identifier: MIT
#include "MapRecovery.h"

#include <filesystem>
#include <set>
#include <system_error>

#include "../core/ChkInfo.h"
#include "../core/Text.h"
#include "../platform/Mpq.h"
#include "../platform/Win.h"

namespace bc {

namespace fs = std::filesystem;

int recoverMaps(const MpqArchive& mpq, const std::string& mapsDir, const LogFn& log) {
  const auto unnamed = mpq.unnamed();
  if (log) log("Unnamed entries in the archive: " + std::to_string(unnamed.size()));
  if (unnamed.empty()) return 0;
  std::error_code ec;
  fs::create_directories(pathFromUtf8(mapsDir), ec);
  const std::string probe = joinPath(mapsDir, "BlindCraft-probe.tmp");
  std::set<std::string> used;
  int found = 0, checked = 0;
  for (const auto& name : unnamed) {
    // StormLib guesses an extension from the content: maps look like MPQ
    // archives (".mpq"); unknown content is ".xxx". Sounds (.wav), videos
    // (.smk) and the rest can't be maps, so they aren't unpacked.
    const std::string guessed = toLower(name.substr(name.size() - 4));
    if (guessed != ".mpq" && guessed != ".xxx") continue;
    const int64_t size = mpq.size(name);
    // Maps are a few kilobytes to a few megabytes; music and videos are bigger.
    if (size < 512 || size > 8 * 1024 * 1024 || checked >= 2000) continue;
    ++checked;
    if (!mpq.extract(name, probe, nullptr)) continue;
    std::string chk;
    {
      MpqArchive map;
      if (!map.open(probe) || !map.read("staredit\\scenario.chk", 8 * 1024 * 1024, chk)) chk.clear();
    }  // closed before the file is moved
    const ChkInfo info = chk.empty() ? ChkInfo{} : parseChk(chk);
    if (!info.valid) {
      DeleteFileW(widen(probe).c_str());
      continue;
    }
    std::string file = mapFileName(info, "Map " + std::to_string(found + 1));
    // Two maps with the same title get "2", "3" ... before the extension.
    const std::string stem = file.substr(0, file.size() - 4), ext = file.substr(file.size() - 4);
    for (int n = 2; !used.insert(toLower(file)).second && n < 100; ++n) file = stem + " " + std::to_string(n) + ext;
    const std::string target = joinPath(mapsDir, file);
    if (MoveFileExW(widen(probe).c_str(), widen(target).c_str(), MOVEFILE_REPLACE_EXISTING)) {
      ++found;
      if (log) log("  map: " + file + " (from " + name + ")");
    } else {
      DeleteFileW(widen(probe).c_str());
    }
  }
  DeleteFileW(widen(probe).c_str());
  if (log) log("Maps recovered: " + std::to_string(found) + " of " + std::to_string(checked) + " entries checked");
  return found;
}

int recoverMapsInGameFolder(const std::string& scDir, const LogFn& log) {
  int total = 0;
  for (const auto& pair : {std::make_pair("StarCraft.mpq", "StarCraft"), std::make_pair("BroodWar.mpq", "BroodWar")}) {
    const std::string archive = joinPath(scDir, pair.first);
    if (!fileExists(archive)) continue;
    MpqArchive mpq;
    if (!mpq.open(archive)) {
      if (log) log("Can't open " + archive);
      continue;
    }
    if (log) log("Looking for maps in " + archive);
    total += recoverMaps(mpq, joinPath(joinPath(scDir, "maps"), pair.second), log);
  }
  return total;
}

} // namespace bc
