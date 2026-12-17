// SPDX-License-Identifier: MIT
#include "Win.h"

#include <vector>

namespace bc {

std::wstring widen(const std::string& utf8) {
  if (utf8.empty()) return {};
  int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
  if (n <= 0) return {};
  std::wstring out(static_cast<size_t>(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), &out[0], n);
  return out;
}

std::string narrow(const std::wstring& wide) {
  if (wide.empty()) return {};
  int n = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0,
                              nullptr, nullptr);
  if (n <= 0) return {};
  std::string out(static_cast<size_t>(n), '\0');
  WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), &out[0], n, nullptr,
                      nullptr);
  return out;
}

std::string exeDir() {
  std::vector<wchar_t> buf(MAX_PATH);
  for (;;) {
    DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    if (n == 0) return ".";
    if (n < buf.size()) {
      std::wstring path(buf.data(), n);
      size_t slash = path.find_last_of(L"\\/");
      return narrow(slash == std::wstring::npos ? L"." : path.substr(0, slash));
    }
    if (buf.size() > 32768) return ".";
    buf.resize(buf.size() * 2);
  }
}

std::string joinPath(const std::string& a, const std::string& b) {
  if (a.empty()) return b;
  char last = a.back();
  if (last == '\\' || last == '/') return a + b;
  return a + "\\" + b;
}

bool fileExists(const std::string& utf8Path) {
  DWORD attr = GetFileAttributesW(widen(utf8Path).c_str());
  return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

HMODULE loadLocalLibrary(const char* fileName) {
  const std::wstring full = widen(joinPath(exeDir(), fileName));
  if (GetFileAttributesW(full.c_str()) == INVALID_FILE_ATTRIBUTES) return nullptr;
  // LOAD_WITH_ALTERED_SEARCH_PATH lets the DLL find its own dependencies next
  // to it (Tolk needs this) while the DLL itself comes from the full path.
  return LoadLibraryExW(full.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
}

std::string winErrorText(DWORD code) {
  wchar_t* msg = nullptr;
  DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                               FORMAT_MESSAGE_IGNORE_INSERTS,
                           nullptr, code, 0, reinterpret_cast<wchar_t*>(&msg), 0, nullptr);
  std::string out;
  if (n && msg) {
    out = narrow(std::wstring(msg, n));
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' '))
      out.pop_back();
  }
  if (msg) LocalFree(msg);
  if (out.empty()) out = "error " + std::to_string(code);
  return out;
}

} // namespace bc
