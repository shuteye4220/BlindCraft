// SPDX-License-Identifier: MIT
//
// StormLib's API takes TCHAR paths. It is built with STORM_UNICODE on MSVC
// (BC_STORM_UNICODE), where TCHAR is wchar_t; elsewhere it is char. Make
// this file see the same TCHAR StormLib was compiled with.
#ifndef BC_STORM_UNICODE
#undef UNICODE
#undef _UNICODE
#endif

#include "Mpq.h"

#include <StormLib.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <set>
#include <system_error>

#include "../core/Text.h"
#include "Win.h"

namespace bc {

namespace {

using TStr = std::basic_string<TCHAR>;

TStr toT(const std::string& utf8) {
#ifdef BC_STORM_UNICODE
  return widen(utf8);
#else
  // ANSI build (MinGW checks only): go through the ANSI code page.
  std::wstring w = widen(utf8);
  int n = WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
  std::string a(n > 0 ? static_cast<size_t>(n) : 1, '\0');
  if (n > 0) WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, &a[0], n, nullptr, nullptr);
  a.resize(std::strlen(a.c_str()));
  return a;
#endif
}

// Names inside MPQs use backslashes.
std::string mpqName(std::string n) {
  std::replace(n.begin(), n.end(), '/', '\\');
  return n;
}

bool isPseudoName(const std::string& n) {
  // File00000123.ext, with any extension StormLib guessed.
  if (n.size() < 13 || n.compare(0, 4, "File") != 0 || n[12] != '.') return false;
  for (size_t i = 4; i < 12; ++i)
    if (n[i] < '0' || n[i] > '9') return false;
  return true;
}

}  // namespace

bool MpqArchive::open(const std::string& path) {
  close();
  HANDLE h = nullptr;
  const TStr p = toT(path);
  if (!SFileOpenArchive(p.c_str(), 0, STREAM_FLAG_READ_ONLY, &h)) return false;
  handle_ = h;
  return true;
}

void MpqArchive::close() {
  if (handle_) SFileCloseArchive(static_cast<HANDLE>(handle_));
  handle_ = nullptr;
}

bool MpqArchive::has(const std::string& name) const {
  return handle_ && SFileHasFile(static_cast<HANDLE>(handle_), mpqName(name).c_str());
}

std::vector<unsigned> MpqArchive::locales(const std::string& name) const {
  std::vector<unsigned> out;
  if (!handle_) return out;
  static const unsigned kTry[] = {0,     0x409, 0x809, 0x1009, 0xc09, 0x407, 0x40a, 0x40c, 0x410,
                                  0x416, 0x412, 0x404, 0x804,  0x411, 0x405, 0x415, 0x419};
  for (unsigned lc : kTry) {
    SFileSetLocale(lc);
    HANDLE f = nullptr;
    if (SFileOpenFileEx(static_cast<HANDLE>(handle_), mpqName(name).c_str(), SFILE_OPEN_FROM_MPQ, &f)) {
      LCID got = 0;
      SFileGetFileInfo(f, SFileInfoLocale, &got, sizeof(got), nullptr);
      SFileCloseFile(f);
      if (std::find(out.begin(), out.end(), static_cast<unsigned>(got)) == out.end()) out.push_back(got);
    }
  }
  SFileSetLocale(0);
  return out;
}

bool MpqArchive::extractLocale(const std::string& name, unsigned lcid, const std::string& destPath) const {
  SFileSetLocale(lcid);
  const bool ok = extract(name, destPath, nullptr);
  SFileSetLocale(0);
  return ok;
}

std::vector<std::string> MpqArchive::list(const std::vector<std::string>& extraNames) const {
  std::vector<std::string> out;
  if (!handle_) return out;
  std::set<std::string> seen;
  SFILE_FIND_DATA fd;
  HANDLE find = SFileFindFirstFile(static_cast<HANDLE>(handle_), "*", &fd, nullptr);
  if (find) {
    do {
      std::string n = fd.cFileName;
      // Entries without a real name show up as File00001234.xxx; unnamed()
      // lists those.
      if (isPseudoName(n)) continue;
      if (seen.insert(toLower(n)).second) out.push_back(n);
      if (out.size() > 20000) break;
    } while (SFileFindNextFile(find, &fd));
    SFileFindClose(find);
  }
  for (const auto& n : extraNames)
    if (has(n) && seen.insert(toLower(n)).second) out.push_back(n);
  return out;
}

std::vector<std::string> MpqArchive::unnamed() const {
  std::vector<std::string> out;
  if (!handle_) return out;
  SFILE_FIND_DATA fd;
  HANDLE find = SFileFindFirstFile(static_cast<HANDLE>(handle_), "*", &fd, nullptr);
  if (!find) return out;
  do {
    if (isPseudoName(fd.cFileName)) out.push_back(fd.cFileName);
    if (out.size() > 20000) break;
  } while (SFileFindNextFile(find, &fd));
  SFileFindClose(find);
  return out;
}

bool MpqArchive::read(const std::string& name, size_t maxBytes, std::string& out) const {
  out.clear();
  if (!handle_) return false;
  HANDLE f = nullptr;
  if (!SFileOpenFileEx(static_cast<HANDLE>(handle_), mpqName(name).c_str(), SFILE_OPEN_FROM_MPQ, &f)) return false;
  DWORD high = 0;
  const DWORD low = SFileGetFileSize(f, &high);
  if (low == SFILE_INVALID_SIZE || high != 0 || low > maxBytes) {
    SFileCloseFile(f);
    return false;
  }
  out.resize(low);
  DWORD got = 0;
  const bool ok = low == 0 || SFileReadFile(f, &out[0], low, &got, nullptr) || GetLastError() == ERROR_HANDLE_EOF;
  SFileCloseFile(f);
  if (!ok || got != low) {
    out.clear();
    return false;
  }
  return true;
}

int64_t MpqArchive::size(const std::string& name) const {
  if (!handle_) return -1;
  HANDLE f = nullptr;
  if (!SFileOpenFileEx(static_cast<HANDLE>(handle_), mpqName(name).c_str(), SFILE_OPEN_FROM_MPQ, &f))
    return -1;
  DWORD high = 0;
  DWORD low = SFileGetFileSize(f, &high);
  SFileCloseFile(f);
  if (low == SFILE_INVALID_SIZE) return -1;
  return (static_cast<int64_t>(high) << 32) | low;
}

bool MpqArchive::extract(const std::string& name, const std::string& destPath,
                         const std::function<bool(int64_t, int64_t)>& progress) const {
  if (!handle_) return false;
  HANDLE f = nullptr;
  if (!SFileOpenFileEx(static_cast<HANDLE>(handle_), mpqName(name).c_str(), SFILE_OPEN_FROM_MPQ, &f))
    return false;
  DWORD high = 0;
  const DWORD low = SFileGetFileSize(f, &high);
  const int64_t total = low == SFILE_INVALID_SIZE ? -1 : ((static_cast<int64_t>(high) << 32) | low);

  namespace fs = std::filesystem;
  const fs::path dest = pathFromUtf8(destPath);
  std::error_code ec;
  fs::create_directories(dest.parent_path(), ec);
  fs::path part = dest;
  part += ".part";
  FILE* out = nullptr;
  if (_wfopen_s(&out, part.wstring().c_str(), L"wb") != 0 || !out) {
    SFileCloseFile(f);
    return false;
  }
  std::vector<char> buf(1 << 20);
  int64_t done = 0;
  bool ok = true;
  for (;;) {
    DWORD got = 0;
    const bool r = SFileReadFile(f, buf.data(), static_cast<DWORD>(buf.size()), &got, nullptr);
    if (got && std::fwrite(buf.data(), 1, got, out) != got) { ok = false; break; }
    done += got;
    if (progress && !progress(done, total)) { ok = false; break; }
    if (!r) {
      ok = GetLastError() == ERROR_HANDLE_EOF;
      break;
    }
    if (got == 0) break;
  }
  ok = (std::fclose(out) == 0) && ok;
  SFileCloseFile(f);
  if (ok && total >= 0 && done != total) ok = false;
  if (!ok) {
    fs::remove(part, ec);
    return false;
  }
  fs::rename(part, dest, ec);
  if (ec) {
    fs::remove(dest, ec);
    fs::rename(part, dest, ec);
  }
  return !ec;
}

bool addFilesToArchive(const std::string& archive, const std::vector<std::pair<std::string, std::string>>& files,
                       std::string& error) {
  HANDLE mpq = nullptr;
  if (!SFileOpenArchive(toT(archive).c_str(), 0, 0, &mpq)) {
    error = "can't open " + archive + " for writing: " + winErrorText(SErrGetLastError());
    return false;
  }
  // Make room first: the CD archives' file tables are nearly full.
  DWORD count = 0, maxCount = 0;
  SFileGetFileInfo(mpq, SFileMpqNumberOfFiles, &count, sizeof(count), nullptr);
  SFileGetFileInfo(mpq, SFileMpqMaxFileCount, &maxCount, sizeof(maxCount), nullptr);
  const DWORD needed = count + static_cast<DWORD>(files.size()) + 16;
  if (maxCount && needed > maxCount * 3 / 4) {
    DWORD grown = maxCount;
    while (grown < needed * 2) grown *= 2;
    if (!SFileSetMaxFileCount(mpq, grown)) {
      error = "can't enlarge the file table of " + archive + ": " + winErrorText(SErrGetLastError());
      SFileCloseArchive(mpq);
      return false;
    }
  }
  for (const auto& [local, name] : files) {
    if (!SFileAddFileEx(mpq, toT(local).c_str(), mpqName(name).c_str(), MPQ_FILE_REPLACEEXISTING, 0, 0)) {
      error = "can't add " + name + " to " + archive + ": " + winErrorText(SErrGetLastError());
      SFileCloseArchive(mpq);
      return false;
    }
  }
  if (!SFileCloseArchive(mpq)) {
    error = "can't finish writing " + archive + ": " + winErrorText(SErrGetLastError());
    return false;
  }
  return true;
}

} // namespace bc
