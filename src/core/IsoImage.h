// BlindCraft - reading files straight out of CD images (.iso, .bin, .img).
// SPDX-License-Identifier: MIT
//
// The StarCraft and Brood War CDs are plain ISO 9660 discs (with Joliet long
// names). Reading the image directly means no mounting, no admin rights and
// no virtual drive, and it works under Wine too. Supported layouts:
//   - 2048-byte sectors (.iso, most .img)
//   - raw 2352-byte sectors, mode 1 or mode 2 form 1 (.bin from bin/cue, .mdf)
#pragma once

#include <cstdint>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

namespace bc {

class IsoImage {
 public:
  struct Entry {
    std::string path;  // "Maps\(2)Lost Temple.scm" with backslashes, no ";1"
    bool directory = false;
    uint32_t lba = 0;
    uint32_t size = 0;
  };

  // Opens and checks the image. `path` is UTF-8.
  bool open(const std::string& path);
  bool isOpen() const { return open_; }
  const std::string& label() const { return label_; }  // volume name, e.g. "BROODWAR"
  bool joliet() const { return joliet_; }

  // Every file and folder, depth-first. Bounded: at most `maxEntries`
  // entries and `maxDepth` folder levels.
  std::vector<Entry> list(size_t maxEntries = 20000, int maxDepth = 8);
  // Case-insensitive lookup by path ("install.exe", "maps\x.scm").
  bool find(const std::string& path, Entry& out);
  // Copies a file out through a .part file. Return false from `progress` to stop.
  bool extract(const Entry& e, const std::string& destPath,
               const std::function<bool(uint64_t done, uint64_t total)>& progress);

 private:
  bool readSector(uint32_t lba, uint8_t* out2048);
  bool probe(uint32_t sectorSize, uint32_t dataOffset);
  void walk(uint32_t lba, uint32_t size, const std::string& prefix, int depth, size_t maxEntries,
            int maxDepth, std::vector<Entry>& out, std::vector<uint32_t>& seen);

  std::ifstream file_;
  uint64_t fileSize_ = 0;
  uint32_t sectorSize_ = 2048, dataOffset_ = 0;
  uint32_t rootLba_ = 0, rootSize_ = 0;
  std::string label_;
  bool joliet_ = false, open_ = false;
};

// True for file names that look like disc images BlindCraft can read.
bool looksLikeDiscImage(const std::string& fileName);

} // namespace bc
