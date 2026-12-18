// BlindCraft - development tool: looks inside an MPQ archive (including
// one appended to a self-extracting .exe, like Blizzard's patches).
//   mpqinspect archive                 list files with their first bytes
//   mpqinspect archive -x dir          extract every file into dir
// Not shipped.
// SPDX-License-Identifier: MIT
#include <StormLib.h>

#include <algorithm>
#include <map>
#include <set>
#include <cstdio>
#include <string>
#include <vector>

static std::vector<unsigned char> readAll(HANDLE mpq, const char* name, DWORD limit) {
  std::vector<unsigned char> buf;
  HANDLE f = nullptr;
  if (!SFileOpenFileEx(mpq, name, 0, &f)) return buf;
  DWORD size = SFileGetFileSize(f, nullptr);
  buf.resize(std::min(size, limit));
  DWORD got = 0;
  SFileReadFile(f, buf.data(), static_cast<DWORD>(buf.size()), &got, nullptr);
  buf.resize(got);
  SFileCloseFile(f);
  return buf;
}

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  HANDLE mpq = nullptr;
  if (!SFileOpenArchive(argv[1], 0, STREAM_FLAG_READ_ONLY, &mpq)) {
    std::printf("not an MPQ (error %u)\n", SErrGetLastError());
    return 1;
  }
  if (argc >= 4 && std::string(argv[2]) == "-h") {
    // Header bytes of named files: mpqinspect archive -h name...
    for (int i = 3; i < argc; ++i) {
      HANDLE f = nullptr;
      if (!SFileOpenFileEx(mpq, argv[i], 0, &f)) {
        std::printf("%s: not found\n", argv[i]);
        continue;
      }
      const DWORD size = SFileGetFileSize(f, nullptr);
      std::vector<unsigned char> buf(160);
      DWORD got = 0;
      SFileReadFile(f, buf.data(), static_cast<DWORD>(buf.size()), &got, nullptr);
      SFileCloseFile(f);
      std::printf("%s: %u bytes\n", argv[i], size);
      if (size < 4000) {
        HANDLE g = nullptr;
        if (SFileOpenFileEx(mpq, argv[i], 0, &g)) {
          std::vector<char> t(size + 1);
          DWORD n = 0;
          SFileReadFile(g, t.data(), size, &n, nullptr);
          SFileCloseFile(g);
          std::printf("----8<----\n%.*s\n---->8----\n", static_cast<int>(n), t.data());
        }
      }
      for (DWORD o = 0; o < got; o += 16) {
        std::printf("  %04x ", o);
        for (DWORD j = o; j < o + 16 && j < got; ++j) std::printf("%02x ", buf[j]);
        std::printf(" ");
        for (DWORD j = o; j < o + 16 && j < got; ++j) std::printf("%c", buf[j] >= 32 && buf[j] < 127 ? buf[j] : '.');
        std::printf("\n");
      }
    }
    SFileCloseArchive(mpq);
    return 0;
  }
  if (argc >= 4 && std::string(argv[2]) == "-n") {
    // Try every name in a text file (one per line) and report which exist,
    // with the start of their data: mpqinspect archive -n names.txt
    FILE* nf = std::fopen(argv[3], "rb");
    char line[1024];
    std::set<std::string> seen;
    while (nf && std::fgets(line, sizeof line, nf)) {
      std::string n = line;
      while (!n.empty() && (n.back() == '\n' || n.back() == '\r' || n.back() == ' ')) n.pop_back();
      if (n.empty() || !seen.insert(n).second) continue;
      HANDLE f = nullptr;
      if (!SFileOpenFileEx(mpq, n.c_str(), 0, &f)) continue;
      const DWORD size = SFileGetFileSize(f, nullptr);
      std::vector<unsigned char> buf(64);
      DWORD got = 0;
      SFileReadFile(f, buf.data(), 64, &got, nullptr);
      SFileCloseFile(f);
      std::string hex;
      for (DWORD i = 0; i < got; ++i) {
        char b[4];
        std::snprintf(b, sizeof b, "%02x", buf[i]);
        hex += b;
      }
      std::printf("HIT %-40s %9u %s\n", n.c_str(), size, hex.c_str());
    }
    if (nf) std::fclose(nf);
    SFileCloseArchive(mpq);
    return 0;
  }
  if (argc >= 4 && std::string(argv[2]) == "-L") {
    // Names under any common language tag: mpqinspect archive -L name...
    static const unsigned kTry[] = {0, 0x409, 0x809, 0x1009, 0x407, 0x40a, 0x40c, 0x410, 0x416, 0x412, 0x404, 0x804, 0x411};
    for (int i = 3; i < argc; ++i)
      for (unsigned lc : kTry) {
        SFileSetLocale(lc);
        HANDLE f = nullptr;
        if (SFileOpenFileEx(mpq, argv[i], 0, &f)) {
          LCID got = 0;
          SFileGetFileInfo(f, SFileInfoLocale, &got, sizeof(got), nullptr);
          std::printf("FOUND %s locale %04x size %u\n", argv[i], static_cast<unsigned>(got), SFileGetFileSize(f, nullptr));
          SFileCloseFile(f);
        }
      }
    SFileSetLocale(0);
    SFileCloseArchive(mpq);
    return 0;
  }
  if (argc >= 4 && std::string(argv[2]) == "-t") {
    // Print whole text files by name: mpqinspect archive -t name...
    for (int i = 3; i < argc; ++i) {
      const auto b = readAll(mpq, argv[i], 4 * 1024 * 1024);
      std::printf("===== %s (%zu bytes)\n%.*s\n", argv[i], b.size(), static_cast<int>(b.size()),
                  reinterpret_cast<const char*>(b.data()));
    }
    SFileCloseArchive(mpq);
    return 0;
  }
  if (argc >= 4 && std::string(argv[2]) == "-p") {
    // Full hex of some entries (first 512 bytes): mpqinspect archive -p name...
    for (int i = 3; i < argc; ++i) {
      const auto b = readAll(mpq, argv[i], 512);
      std::printf("== %s (%zu bytes shown)\n", argv[i], b.size());
      for (size_t o = 0; o < b.size(); o += 16) {
        std::printf("  %04zx ", o);
        for (size_t j = o; j < o + 16 && j < b.size(); ++j) std::printf("%02x ", b[j]);
        std::printf("\n");
      }
    }
    SFileCloseArchive(mpq);
    return 0;
  }
  if (argc >= 3 && std::string(argv[2]) == "-d") {
    // Locales, and the 24-byte headers of entries that aren't plain files.
    SFILE_FIND_DATA d;
    HANDLE h = SFileFindFirstFile(mpq, "*", &d, nullptr);
    std::map<unsigned, int> locales;
    for (bool ok = h != nullptr; ok; ok = SFileFindNextFile(h, &d)) {
      ++locales[d.lcLocale];
      const auto head = readAll(mpq, d.cFileName, 24);
      if (head.size() == 24 && head[0] == 0x18 && head[3] == 0) {
        auto u32 = [&](int o) { return head[o] | head[o + 1] << 8 | head[o + 2] << 16 | static_cast<unsigned>(head[o + 3]) << 24; };
        std::printf("type0 %s locale %04x size %u: crc %08x a %u b %u c %08x d %08x\n", d.cFileName, d.lcLocale, d.dwFileSize,
                    u32(4), u32(8), u32(12), u32(16), u32(20));
      }
    }
    if (h) SFileFindClose(h);
    for (auto [l, n] : locales) std::printf("locale %04x: %d files\n", l, n);
    for (unsigned lc : {0u, 0x409u, 0x407u, 0x40cu, 0x410u, 0x40au, 0x416u, 0x411u, 0x412u}) {
      SFileSetLocale(lc);
      for (const char* n : {"files\\battle.snp", "files\\BATTLE.snp", "files\\StarCraft.exe", "files\\STORM.DLL"}) {
        HANDLE f = nullptr;
        if (SFileOpenFileEx(mpq, n, 0, &f)) {
          std::printf("locale %04x has %s (%u bytes)\n", lc, n, SFileGetFileSize(f, nullptr));
          SFileCloseFile(f);
        }
      }
    }
    SFileSetLocale(0);
    SFileCloseArchive(mpq);
    return 0;
  }
  const bool extract = argc >= 4 && std::string(argv[2]) == "-x";
  SFILE_FIND_DATA fd;
  std::vector<std::pair<std::string, DWORD>> files;
  HANDLE find = SFileFindFirstFile(mpq, "*", &fd, nullptr);
  for (bool ok = find != nullptr; ok; ok = SFileFindNextFile(find, &fd)) files.push_back({fd.cFileName, fd.dwFileSize});
  if (find) SFileFindClose(find);
  std::sort(files.begin(), files.end());
  for (const auto& [name, size] : files) {
    if (extract) {
      std::string out = std::string(argv[3]) + "/" + name;
      SFileExtractFile(mpq, name.c_str(), out.c_str(), 0);
      continue;
    }
    const auto head = readAll(mpq, name.c_str(), 48);
    std::string hex, asc;
    for (unsigned char c : head) {
      char b[4];
      std::snprintf(b, sizeof b, "%02x", c);
      hex += b;
      asc += (c >= 32 && c < 127) ? static_cast<char>(c) : '.';
    }
    std::printf("%-22s %9u  %s  %s\n", name.c_str(), size, hex.substr(0, 32).c_str(), asc.c_str());
  }
  SFileCloseArchive(mpq);
  return 0;
}
