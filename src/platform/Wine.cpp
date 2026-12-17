// SPDX-License-Identifier: MIT
#include "Wine.h"

#include "Win.h"

namespace bc {

namespace {
using WineGetVersion = const char*(__cdecl*)();
using WineGetDosFileName = WCHAR*(__cdecl*)(const char*);

WineGetVersion wineGetVersionFn() {
  HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
  if (!ntdll) return nullptr;
  return reinterpret_cast<WineGetVersion>(
      reinterpret_cast<void*>(GetProcAddress(ntdll, "wine_get_version")));
}
}  // namespace

bool isWine() { return wineGetVersionFn() != nullptr; }

std::string wineVersion() {
  auto fn = wineGetVersionFn();
  const char* v = fn ? fn() : nullptr;
  return v ? std::string(v) : std::string();
}

std::string wineDosPath(const std::string& unixPath) {
  if (!isWine() || unixPath.empty() || unixPath[0] != '/') return {};
  HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
  if (!k32) return {};
  auto fn = reinterpret_cast<WineGetDosFileName>(
      reinterpret_cast<void*>(GetProcAddress(k32, "wine_get_dos_file_name")));
  if (!fn) return {};
  WCHAR* dos = fn(unixPath.c_str());
  if (!dos) return {};
  std::string out = narrow(dos);
  HeapFree(GetProcessHeap(), 0, dos);  // Wine allocates it from the process heap
  return out;
}

} // namespace bc
