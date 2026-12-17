// BlindCraft - getting the multiplayer maps out of the CD archives.
// SPDX-License-Identifier: MIT
//
// The CDs' INSTALL.EXE archives (installed as StarCraft.mpq and
// BroodWar.mpq) hold the multiplayer maps without file names; only
// Blizzard's installer knew them. A map is itself a small MPQ archive with
// staredit\scenario.chk inside, so each unnamed entry is tested, and the
// maps found are named from their own title and player count, e.g.
// "(4)Lost Temple.scm".
#pragma once

#include <functional>
#include <string>

namespace bc {

class MpqArchive;

using LogFn = std::function<void(const std::string&)>;

// Saves the maps found in `mpq` into `mapsDir` (e.g. ...\maps\BroodWar).
// Returns how many were saved.
int recoverMaps(const MpqArchive& mpq, const std::string& mapsDir, const LogFn& log);

// Both archives in a StarCraft folder: StarCraft.mpq into maps\StarCraft,
// BroodWar.mpq into maps\BroodWar.
int recoverMapsInGameFolder(const std::string& scDir, const LogFn& log);

} // namespace bc
