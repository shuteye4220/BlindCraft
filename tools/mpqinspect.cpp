// BlindCraft - development tool: lists what is inside an MPQ archive
// (including one appended to a self-extracting .exe, like Blizzard's
// patches) and prints its small text files. Not shipped.
// SPDX-License-Identifier: MIT
#include <StormLib.h>

#include <cstdio>
#include <string>
#include <vector>

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: mpqinspect archive [file-to-extract out]...\n");
    return 2;
  }
  HANDLE mpq = nullptr;
  if (!SFileOpenArchive(argv[1], 0, STREAM_FLAG_READ_ONLY, &mpq)) {
    std::printf("not an MPQ (error %u)\n", SErrGetLastError());
    return 1;
  }
  for (int i = 2; i + 1 < argc; i += 2)
    std::printf("extract %s -> %s: %s\n", argv[i], argv[i + 1],
                SFileExtractFile(mpq, argv[i], argv[i + 1], 0) ? "ok" : "failed");
  SFILE_FIND_DATA fd;
  std::vector<std::string> texts;
  HANDLE find = SFileFindFirstFile(mpq, "*", &fd, nullptr);
  for (bool ok = find != nullptr; ok; ok = SFileFindNextFile(find, &fd)) {
    std::printf("%10u  %s\n", fd.dwFileSize, fd.cFileName);
    std::string n = fd.cFileName;
    std::string low;
    for (char c : n) low += static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
    auto ends = [&](const char* e) { return low.size() > std::string(e).size() && low.rfind(e) == low.size() - std::string(e).size(); };
    if (fd.dwFileSize < 20000 && (ends(".txt") || ends(".lst") || ends(".ini") || ends(".inf") || ends(".ins") || low.find("(listfile)") != std::string::npos || low.find("patch") != std::string::npos))
      texts.push_back(n);
  }
  if (find) SFileFindClose(find);
  for (const auto& n : texts) {
    HANDLE f = nullptr;
    if (!SFileOpenFileEx(mpq, n.c_str(), 0, &f)) continue;
    std::vector<char> buf(20000);
    DWORD got = 0;
    SFileReadFile(f, buf.data(), static_cast<DWORD>(buf.size()), &got, nullptr);
    SFileCloseFile(f);
    bool text = true;
    for (DWORD i = 0; i < got; ++i)
      if (static_cast<unsigned char>(buf[i]) < 9) text = false;
    if (!text) continue;
    std::printf("\n===== %s =====\n%.*s\n", n.c_str(), static_cast<int>(got), buf.data());
  }
  SFileCloseArchive(mpq);
  return 0;
}
