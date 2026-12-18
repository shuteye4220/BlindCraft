// BlindCraft - development tool: looks inside an MPQ archive (including
// one appended to a self-extracting .exe, like Blizzard's patches).
//   mpqinspect archive                 list files with their first bytes
//   mpqinspect archive -x dir          extract every file into dir
// Not shipped.
// SPDX-License-Identifier: MIT
#include <StormLib.h>

#include <algorithm>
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
