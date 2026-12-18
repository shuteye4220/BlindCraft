// BlindCraft - reading Blizzard MPQ archives (the CDs' INSTALL.EXE).
// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace bc {

class MpqArchive {
 public:
  MpqArchive() = default;
  ~MpqArchive() { close(); }
  MpqArchive(const MpqArchive&) = delete;
  MpqArchive& operator=(const MpqArchive&) = delete;

  // Opens read-only. `path` is UTF-8.
  bool open(const std::string& path);
  void close();
  bool isOpen() const { return handle_ != nullptr; }

  bool has(const std::string& name) const;
  // Language tags (LCIDs, 0 = neutral) the archive holds `name` under.
  // Storm, like StormLib, only finds a tagged file when asked for that tag.
  std::vector<unsigned> locales(const std::string& name) const;
  // Extract the copy stored under one language tag.
  bool extractLocale(const std::string& name, unsigned lcid, const std::string& destPath) const;
  // Names from the archive's internal (listfile) plus any of `extraNames`
  // that exist. Old archives may have no listfile, so callers pass the
  // names they expect.
  std::vector<std::string> list(const std::vector<std::string>& extraNames) const;
  int64_t size(const std::string& name) const;
  // Entries the archive has no name for. StormLib calls them
  // "File00000123.xxx" and can open them by that name.
  std::vector<std::string> unnamed() const;
  // Reads a whole (small) file into memory. False if missing or too big.
  bool read(const std::string& name, size_t maxBytes, std::string& out) const;
  // Extracts to `destPath` (UTF-8), writing a .part file first. `progress`
  // gets bytes done; return false from it to cancel.
  bool extract(const std::string& name, const std::string& destPath,
               const std::function<bool(int64_t done, int64_t total)>& progress) const;

 private:
  void* handle_ = nullptr;
};

// Adds files to an existing archive, uncompressed so any version of
// Blizzard's Storm can read them. `files` pairs a local path (UTF-8) with
// the name to store it under. Grows the archive's file table if needed.
// On failure returns false with a reason in `error`.
bool addFilesToArchive(const std::string& archive, const std::vector<std::pair<std::string, std::string>>& files,
                       std::string& error);

} // namespace bc
