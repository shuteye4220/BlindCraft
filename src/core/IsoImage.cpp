// SPDX-License-Identifier: MIT
#include "IsoImage.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <system_error>

#include "Text.h"

namespace bc {

namespace {
constexpr uint32_t kMaxDirBytes = 16 * 1024 * 1024;

uint32_t le32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 |
         static_cast<uint32_t>(p[3]) << 24;
}

// Joliet names are UCS-2 big-endian.
std::string ucs2be(const uint8_t* p, size_t bytes) {
  std::u16string w;
  for (size_t i = 0; i + 1 < bytes; i += 2) w.push_back(static_cast<char16_t>(p[i] << 8 | p[i + 1]));
  return utf16ToUtf8(w);
}

std::string cleanName(std::string n) {
  const size_t semi = n.find(';');
  if (semi != std::string::npos) n.resize(semi);   // version suffix ";1"
  if (!n.empty() && n.back() == '.') n.pop_back();  // "README." -> "README"
  return n;
}

// Names come from the image; keep only ones that are safe as path parts.
bool safeName(const std::string& n) {
  if (n.empty() || n == "." || n == ".." || n.size() > 255) return false;
  for (unsigned char c : n)
    if (c < 0x20 || c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' ||
        c == '>' || c == '|')
      return false;
  return true;
}
}  // namespace

bool looksLikeDiscImage(const std::string& fileName) {
  const std::string n = toLower(fileName);
  for (const char* ext : {".iso", ".bin", ".img", ".mdf"})
    if (n.size() > 4 && n.compare(n.size() - 4, 4, ext) == 0) return true;
  return false;
}

bool IsoImage::open(const std::string& path) {
  open_ = false;
  joliet_ = false;
  label_.clear();
  file_ = std::ifstream(pathFromUtf8(path), std::ios::binary);
  if (!file_) return false;
  file_.seekg(0, std::ios::end);
  fileSize_ = static_cast<uint64_t>(file_.tellg());
  // Cooked 2048-byte sectors, then raw mode 1, then raw mode 2 form 1.
  if (!probe(2048, 0) && !probe(2352, 16) && !probe(2352, 24)) return false;
  open_ = true;
  return true;
}

bool IsoImage::readSector(uint32_t lba, uint8_t* out) {
  const uint64_t pos = static_cast<uint64_t>(lba) * sectorSize_ + dataOffset_;
  if (pos + 2048 > fileSize_) return false;
  file_.clear();
  file_.seekg(static_cast<std::streamoff>(pos));
  file_.read(reinterpret_cast<char*>(out), 2048);
  return static_cast<size_t>(file_.gcount()) == 2048;
}

bool IsoImage::probe(uint32_t sectorSize, uint32_t dataOffset) {
  sectorSize_ = sectorSize;
  dataOffset_ = dataOffset;
  uint8_t s[2048];
  bool havePrimary = false;
  // Volume descriptors start at sector 16 and end with type 255.
  for (uint32_t lba = 16; lba < 16 + 32; ++lba) {
    if (!readSector(lba, s) || std::memcmp(s + 1, "CD001", 5) != 0) return havePrimary;
    const uint8_t type = s[0];
    if (type == 255) break;
    const uint8_t* root = s + 156;  // root directory record
    if (type == 1 && !havePrimary) {
      havePrimary = true;
      label_ = trim(std::string(reinterpret_cast<const char*>(s + 40), 32));
      rootLba_ = le32(root + 2);
      rootSize_ = le32(root + 10);
    } else if (type == 2 && s[88] == '%' && s[89] == '/' && (s[90] == '@' || s[90] == 'C' || s[90] == 'E')) {
      // Joliet supplementary descriptor: same files, long Unicode names.
      joliet_ = true;
      rootLba_ = le32(root + 2);
      rootSize_ = le32(root + 10);
      const std::string jl = trim(ucs2be(s + 40, 32));
      if (!jl.empty()) label_ = jl;
    }
  }
  return havePrimary;
}

void IsoImage::walk(uint32_t lba, uint32_t size, const std::string& prefix, int depth, size_t maxEntries,
                    int maxDepth, std::vector<Entry>& out, std::vector<uint32_t>& seen) {
  if (depth > maxDepth || size > kMaxDirBytes || out.size() >= maxEntries) return;
  if (std::find(seen.begin(), seen.end(), lba) != seen.end()) return;  // loops in a broken image
  seen.push_back(lba);
  std::vector<uint8_t> dir;
  const uint32_t sectors = (size + 2047) / 2048;
  dir.resize(static_cast<size_t>(sectors) * 2048);
  for (uint32_t i = 0; i < sectors; ++i)
    if (!readSector(lba + i, dir.data() + static_cast<size_t>(i) * 2048)) return;
  size_t pos = 0;
  std::vector<Entry> subdirs;
  while (pos < size && out.size() < maxEntries) {
    const uint8_t len = dir[pos];
    if (len == 0) {  // records never cross a sector; skip to the next one
      pos = (pos / 2048 + 1) * 2048;
      continue;
    }
    if (len < 34 || pos + len > dir.size()) break;
    const uint8_t* r = &dir[pos];
    const uint8_t nameLen = r[32];
    if (33u + nameLen > len) break;
    pos += len;
    if (nameLen == 1 && (r[33] == 0 || r[33] == 1)) continue;  // "." and ".."
    std::string name = joliet_ ? ucs2be(r + 33, nameLen) : std::string(reinterpret_cast<const char*>(r + 33), nameLen);
    name = cleanName(name);
    if (!safeName(name)) continue;
    Entry e;
    e.path = prefix.empty() ? name : prefix + "\\" + name;
    e.directory = (r[25] & 0x02) != 0;
    e.lba = le32(r + 2);
    e.size = le32(r + 10);
    out.push_back(e);
    if (e.directory) subdirs.push_back(e);
  }
  for (const Entry& d : subdirs) walk(d.lba, d.size, d.path, depth + 1, maxEntries, maxDepth, out, seen);
}

std::vector<IsoImage::Entry> IsoImage::list(size_t maxEntries, int maxDepth) {
  std::vector<Entry> out;
  if (!open_) return out;
  std::vector<uint32_t> seen;
  walk(rootLba_, rootSize_, "", 0, maxEntries, maxDepth, out, seen);
  return out;
}

bool IsoImage::find(const std::string& path, Entry& out) {
  std::string want = toLower(path);
  std::replace(want.begin(), want.end(), '/', '\\');
  for (const Entry& e : list()) {
    if (toLower(e.path) == want) {
      out = e;
      return true;
    }
  }
  return false;
}

bool IsoImage::extract(const Entry& e, const std::string& destPath,
                       const std::function<bool(uint64_t, uint64_t)>& progress) {
  if (!open_ || e.directory) return false;
  namespace fs = std::filesystem;
  const fs::path dest = pathFromUtf8(destPath);
  std::error_code ec;
  if (dest.has_parent_path()) fs::create_directories(dest.parent_path(), ec);
  fs::path part = dest;
  part += ".part";
  bool ok = true;
  {
    std::ofstream out(part, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    std::vector<uint8_t> buf(2048 * 64);
    uint64_t done = 0;
    uint32_t lba = e.lba;
    while (done < e.size) {
      // Read up to 64 sectors at a time (one at a time for raw images).
      uint32_t n = 0;
      while (n < 64 && done + static_cast<uint64_t>(n) * 2048 < e.size) {
        if (!readSector(lba + n, buf.data() + static_cast<size_t>(n) * 2048)) {
          ok = false;
          break;
        }
        ++n;
      }
      if (!ok || n == 0) {
        ok = false;
        break;
      }
      const uint64_t bytes = std::min<uint64_t>(static_cast<uint64_t>(n) * 2048, e.size - done);
      out.write(reinterpret_cast<const char*>(buf.data()), static_cast<std::streamsize>(bytes));
      if (!out) {
        ok = false;
        break;
      }
      done += bytes;
      lba += n;
      if (progress && !progress(done, e.size)) {
        ok = false;
        break;
      }
    }
  }
  if (!ok) {
    fs::remove(part, ec);
    return false;
  }
  fs::remove(dest, ec);
  fs::rename(part, dest, ec);
  return !ec;
}

} // namespace bc
