// BlindCraft - StarCraft's CD-key files (font\font.gid, font.clh, font.ccd)
// SPDX-License-Identifier: MIT
//
// Blizzard's CD installer writes three small encrypted files into the game's
// data archive: font.gid (the CD key), font.clh (the owner's name) and
// font.ccd (a marker that tells StarCraft Brood War is installed). StarCraft
// 1.16.1 needs all three to start with Brood War enabled. BlindCraft's
// install assistant writes them from the player's own CD key, the way
// Blizzard's installer did. See docs/KEYFILES.md for how the format was
// worked out and checked against StarCraft's own code.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace bc::starkey {

using Bytes = std::vector<uint8_t>;

// Encrypts `plain` with `key` (a C string; only up to the first NUL counts).
Bytes encrypt(const std::string& key, const std::string& plain);
// Decrypts; nullopt if the data is not valid for this key.
std::optional<std::string> decrypt(const std::string& key, const Bytes& data);

// The fixed key StarCraft decrypts font.gid and font.clh with.
std::string fileKey();

// The three files, as StarCraft expects them.
Bytes makeGid(const std::string& cdKey);
Bytes makeClh(const std::string& owner);
Bytes makeCcd(const std::string& cdKey);

// The CD key stored in a font.gid, if it decrypts.
std::optional<std::string> readGid(const Bytes& gid);
// True if `ccd` is the Brood War marker for the CD key in `gid`.
bool ccdMatches(const Bytes& gid, const Bytes& ccd);

// A CD key as typed (dashes and spaces removed, upper case), or "" if it
// isn't 13 digits (StarCraft / Brood War) or 26 letters and digits.
std::string normalizeCdKey(const std::string& typed);
// For a 13-digit key: whether its check digit is right (StarCraft's
// published key check). Other lengths: true.
bool cdKeyChecksumOk(const std::string& normalized);

}  // namespace bc::starkey
