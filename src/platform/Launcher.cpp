// SPDX-License-Identifier: MIT
#include "Launcher.h"

#include <cstring>

#include <algorithm>
#include <cstdint>

#include <tlhelp32.h>

#include <vector>

namespace bc {

namespace {

bool hasStarCraft(const std::string& dir) {
  return !dir.empty() && fileExists(joinPath(dir, "StarCraft.exe"));
}

std::string parentDir(const std::string& dir) {
  size_t slash = dir.find_last_of("\\/");
  return slash == std::string::npos ? std::string() : dir.substr(0, slash);
}

std::string registryInstallPath(HKEY root) {
  const wchar_t* subkeys[] = {L"Software\\Blizzard Entertainment\\Starcraft",
                              L"Software\\WOW6432Node\\Blizzard Entertainment\\Starcraft"};
  for (const wchar_t* sub : subkeys) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, sub, 0, KEY_READ | KEY_WOW64_32KEY, &key) != ERROR_SUCCESS) continue;
    wchar_t buf[MAX_PATH * 2] = {};
    DWORD size = sizeof(buf) - sizeof(wchar_t);
    DWORD type = 0;
    LONG rc = RegQueryValueExW(key, L"InstallPath", nullptr, &type,
                               reinterpret_cast<BYTE*>(buf), &size);
    RegCloseKey(key);
    if (rc == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ)) {
      buf[size / sizeof(wchar_t)] = L'\0';  // registry strings need not be terminated
      std::string path = narrow(buf);
      while (!path.empty() && (path.back() == '\\' || path.back() == '/')) path.pop_back();
      if (hasStarCraft(path)) return path;
    }
  }
  return {};
}

}  // namespace

std::string findStarCraftDir(const std::string& configured) {
  if (hasStarCraft(configured)) return configured;
  const std::string here = exeDir();
  if (hasStarCraft(here)) return here;
  if (hasStarCraft(parentDir(here))) return parentDir(here);
  std::string reg = registryInstallPath(HKEY_CURRENT_USER);
  if (reg.empty()) reg = registryInstallPath(HKEY_LOCAL_MACHINE);
  return reg;
}

ExeVersion starCraftVersions(const std::string& scDir) {
  ExeVersion v;
  const std::wstring exe = widen(joinPath(scDir, "StarCraft.exe"));
  DWORD handle = 0;
  DWORD size = GetFileVersionInfoSizeW(exe.c_str(), &handle);
  if (size == 0 || size > 1024 * 1024) return v;
  std::vector<BYTE> data(size);
  if (!GetFileVersionInfoW(exe.c_str(), 0, size, data.data())) return v;
  VS_FIXEDFILEINFO* info = nullptr;
  UINT len = 0;
  if (!VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &len) || !info ||
      len < sizeof(VS_FIXEDFILEINFO))
    return v;
  auto text = [](DWORD ms, DWORD ls) {
    return std::to_string(HIWORD(ms)) + "." + std::to_string(LOWORD(ms)) + "." + std::to_string(HIWORD(ls)) +
           "." + std::to_string(LOWORD(ls));
  };
  v.file = text(info->dwFileVersionMS, info->dwFileVersionLS);
  v.product = text(info->dwProductVersionMS, info->dwProductVersionLS);
  return v;
}

namespace {
bool is1161(const std::string& v) { return v == "1.16.1" || v.rfind("1.16.1.", 0) == 0; }
}  // namespace

bool isBwapiVersion(const ExeVersion& v) { return is1161(v.file) && is1161(v.product); }

std::string starCraftVersion(const std::string& scDir) { return starCraftVersions(scDir).product; }

namespace {
struct WindowScan {
  const std::vector<DWORD>* pids;
  std::vector<std::string> texts;
};

void appendWindowText(HWND h, std::string& text) {
  wchar_t buf[512];
  const int n = GetWindowTextW(h, buf, 512);
  if (n > 0) {
    if (!text.empty()) text += ". ";
    text += narrow(std::wstring(buf, static_cast<size_t>(n)));
  }
}

BOOL CALLBACK scanChildWindow(HWND child, LPARAM lp) {
  if (IsWindowVisible(child)) appendWindowText(child, *reinterpret_cast<std::string*>(lp));
  return TRUE;
}

BOOL CALLBACK scanTopWindow(HWND w, LPARAM lp) {
  auto* c = reinterpret_cast<WindowScan*>(lp);
  DWORD pid = 0;
  GetWindowThreadProcessId(w, &pid);
  if (!IsWindowVisible(w) || std::find(c->pids->begin(), c->pids->end(), pid) == c->pids->end())
    return TRUE;
  std::string text;
  appendWindowText(w, text);
  EnumChildWindows(w, &scanChildWindow, reinterpret_cast<LPARAM>(&text));
  if (!text.empty() && c->texts.size() < 20) c->texts.push_back(text);
  return TRUE;
}
}  // namespace

std::vector<std::string> windowTextsOf(const std::vector<DWORD>& pids) {
  WindowScan c{&pids, {}};
  EnumWindows(&scanTopWindow, reinterpret_cast<LPARAM>(&c));
  return c.texts;
}

HWND findStarCraftWindow() { return FindWindowW(L"SWarClass", nullptr); }

bool isStarCraftRunning() {
  if (findStarCraftWindow()) return true;
  HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snap == INVALID_HANDLE_VALUE) return false;
  PROCESSENTRY32W pe{};
  pe.dwSize = sizeof(pe);
  bool found = false;
  for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) {
    if (lstrcmpiW(pe.szExeFile, L"StarCraft.exe") == 0) {
      found = true;
      break;
    }
  }
  CloseHandle(snap);
  return found;
}

namespace {

// StarCraft keeps one "disc" archive open, StarCraft.mpq or BroodWar.mpq, and
// picks it by looking for a screen layout inside: rez\glucmpgn.bin for the
// original campaigns, rez\gluexpcmpgn.bin for Brood War's. BWAPI's hook on
// SFileOpenFileEx searches every open archive instead of the one StarCraft
// asks about, and patch_rt.mpq holds both layouts, so the check always
// passes: StarCraft stays on BroodWar.mpq, doesn't find the original
// missions and drops back to the campaign screen without a word.
// Each disc's intro film is in that disc's archive only, so StarCraft is
// pointed at those names instead. They are used for nothing but this check.
bool fixDiscCheck(HANDLE process) {
  struct Marker {
    uint32_t address;  // in StarCraft.exe 1.16.1, which has no relocations
    char before[20], after[20];
  };
  static const Marker kMarkers[] = {
      {0x004FFECC, "rez\\glucmpgn.bin", "smk\\starintr.smk"},
      {0x004FFEE0, "rez\\gluexpcmpgn.bin", "smk\\starXintr.smk"},
  };
  for (const Marker& m : kMarkers) {
    void* at = reinterpret_cast<void*>(static_cast<uintptr_t>(m.address));
    char now[sizeof(m.before)] = {};
    SIZE_T n = 0;
    if (!ReadProcessMemory(process, at, now, sizeof(now), &n) || n != sizeof(now) ||
        std::memcmp(now, m.before, sizeof(now)) != 0)
      return false;  // not the program file we know: leave it alone
    DWORD old = 0;
    if (!VirtualProtectEx(process, at, sizeof(now), PAGE_READWRITE, &old)) return false;
    const bool ok = WriteProcessMemory(process, at, m.after, sizeof(m.after), &n) && n == sizeof(m.after);
    VirtualProtectEx(process, at, sizeof(now), old, &old);
    if (!ok) return false;
  }
  return true;
}

}  // namespace

LaunchResult launchWithBwapi(const std::string& scDir, const std::function<void(DWORD pid)>& whileLoading) {
  LaunchResult r;
  const std::string exePath = joinPath(scDir, "StarCraft.exe");
  const std::string dllPath = joinPath(joinPath(scDir, "bwapi-data"), "BWAPI.dll");
  if (!fileExists(exePath)) {
    r.errorKey = "ERR_NO_STARCRAFT";
    r.errorDetail = exePath;
    return r;
  }
  if (!fileExists(dllPath)) {
    r.errorKey = "ERR_NO_BWAPI";
    r.errorDetail = dllPath;
    return r;
  }

  const std::wstring wExe = widen(exePath);
  const std::wstring wDir = widen(scDir);
  std::wstring cmd = L"\"" + wExe + L"\"";
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(wExe.c_str(), &cmd[0], nullptr, nullptr, FALSE, CREATE_SUSPENDED, nullptr,
                      wDir.c_str(), &si, &pi)) {
    r.errorKey = "ERR_LAUNCH_FAILED";
    r.errorDetail = winErrorText(GetLastError());
    return r;
  }

  auto fail = [&](const char* key) {
    r.errorKey = key;
    const std::string why = winErrorText(GetLastError());
    r.errorDetail = r.errorDetail.empty() ? why : r.errorDetail + ": " + why;
    TerminateProcess(pi.hProcess, 1);  // our own suspended child, never another process
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return r;
  };

  // Write the DLL's full path into the child and have it call LoadLibraryW.
  const std::wstring wDll = widen(dllPath);
  const SIZE_T bytes = (wDll.size() + 1) * sizeof(wchar_t);
  void* remote = VirtualAllocEx(pi.hProcess, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
  if (!remote) return fail("ERR_INJECT_FAILED");
  SIZE_T written = 0;
  if (!WriteProcessMemory(pi.hProcess, remote, wDll.c_str(), bytes, &written) || written != bytes) {
    VirtualFreeEx(pi.hProcess, remote, 0, MEM_RELEASE);
    return fail("ERR_INJECT_FAILED");
  }
  // kernel32 is mapped at the same address in every 32-bit process of a
  // session, so our LoadLibraryW address is valid in the child too.
  auto loadLib = reinterpret_cast<LPTHREAD_START_ROUTINE>(
      reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW")));
  HANDLE thread = loadLib ? CreateRemoteThread(pi.hProcess, nullptr, 0, loadLib, remote, 0, nullptr)
                          : nullptr;
  if (!thread) {
    VirtualFreeEx(pi.hProcess, remote, 0, MEM_RELEASE);
    return fail("ERR_INJECT_FAILED");
  }
  // BWAPI checks the StarCraft version while loading and may show a message
  // box that waits for the player, so keep waiting while one is up.
  DWORD wait = WAIT_TIMEOUT;
  const std::vector<DWORD> self{pi.dwProcessId};
  uint64_t deadline = GetTickCount64() + 30000;
  const uint64_t hardLimit = GetTickCount64() + 10 * 60 * 1000;
  for (;;) {
    wait = WaitForSingleObject(thread, 200);
    if (wait != WAIT_TIMEOUT) break;
    if (whileLoading) whileLoading(pi.dwProcessId);
    const uint64_t now = GetTickCount64();
    if (!windowTextsOf(self).empty()) deadline = now + 30000;
    if (now >= deadline || now >= hardLimit) break;
  }
  DWORD module = 0;
  GetExitCodeThread(thread, &module);
  CloseHandle(thread);
  VirtualFreeEx(pi.hProcess, remote, 0, MEM_RELEASE);
  if (wait != WAIT_OBJECT_0) {
    SetLastError(ERROR_TIMEOUT);
    return fail("ERR_INJECT_FAILED");
  }
  if (module == 0) {
    // LoadLibraryW failed inside StarCraft: almost always a DLL that
    // BWAPI.dll itself needs. The child's error code can't be read here.
    SetLastError(ERROR_MOD_NOT_FOUND);
    r.errorDetail = dllPath;
    return fail("ERR_BWAPI_LOAD_FAILED");
  }

  r.discCheckFixed = fixDiscCheck(pi.hProcess);
  ResumeThread(pi.hThread);
  CloseHandle(pi.hThread);
  r.process = pi.hProcess;
  r.pid = pi.dwProcessId;
  r.ok = true;
  return r;
}

void closeOwnStarCraft(HANDLE process, DWORD waitMs) {
  if (!process) return;
  const DWORD pid = GetProcessId(process);
  // Ask nicely first: post WM_CLOSE to StarCraft's window if it is ours.
  HWND w = findStarCraftWindow();
  DWORD windowPid = 0;
  if (w) GetWindowThreadProcessId(w, &windowPid);
  if (w && windowPid == pid) PostMessageW(w, WM_CLOSE, 0, 0);
  if (WaitForSingleObject(process, waitMs) != WAIT_OBJECT_0) TerminateProcess(process, 0);
  WaitForSingleObject(process, 3000);
}

namespace {
std::wstring lowerW(std::wstring s) {
  CharLowerBuffW(&s[0], static_cast<DWORD>(s.size()));
  return s;
}

std::wstring imagePath(DWORD pid) {
  HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
  if (!p) return {};
  wchar_t buf[MAX_PATH * 2];
  DWORD n = MAX_PATH * 2;
  std::wstring out;
  if (QueryFullProcessImageNameW(p, 0, buf, &n)) out.assign(buf, n);
  CloseHandle(p);
  return out;
}

template <class Fn>
void forEachProcessIn(const std::string& dir, Fn fn) {
  std::wstring prefix = lowerW(widen(dir));
  if (prefix.empty()) return;
  if (prefix.back() != L'\\') prefix.push_back(L'\\');
  HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snap == INVALID_HANDLE_VALUE) return;
  PROCESSENTRY32W pe{};
  pe.dwSize = sizeof(pe);
  for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) {
    const std::wstring path = lowerW(imagePath(pe.th32ProcessID));
    if (path.size() > prefix.size() && path.compare(0, prefix.size(), prefix) == 0)
      fn(pe.th32ProcessID, pe.szExeFile);
  }
  CloseHandle(snap);
}
}  // namespace

int endProgramsInFolder(const std::string& dir, const wchar_t* exeName) {
  int n = 0;
  forEachProcessIn(dir, [&](DWORD pid, const wchar_t* name) {
    if (lstrcmpiW(name, exeName) != 0) return;
    HANDLE p = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pid);
    if (!p) return;
    if (TerminateProcess(p, 0)) ++n;
    WaitForSingleObject(p, 3000);
    CloseHandle(p);
  });
  return n;
}

std::vector<DWORD> programsNamed(const wchar_t* exeName) {
  std::vector<DWORD> out;
  HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snap == INVALID_HANDLE_VALUE) return out;
  PROCESSENTRY32W pe{};
  pe.dwSize = sizeof(pe);
  for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe))
    if (lstrcmpiW(pe.szExeFile, exeName) == 0) out.push_back(pe.th32ProcessID);
  CloseHandle(snap);
  return out;
}

std::vector<DWORD> programsInFolder(const std::string& dir) {
  std::vector<DWORD> out;
  forEachProcessIn(dir, [&](DWORD pid, const wchar_t*) { out.push_back(pid); });
  return out;
}

namespace {
const wchar_t* kOptionsKey = L"Software\\Blizzard Entertainment\\Starcraft";
}

bool setStarCraftOption(const char* name, DWORD value) {
  HKEY key = nullptr;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, kOptionsKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) !=
      ERROR_SUCCESS)
    return false;
  const std::wstring n(name, name + std::strlen(name));
  const LONG r = RegSetValueExW(key, n.c_str(), 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
  RegCloseKey(key);
  return r == ERROR_SUCCESS;
}

bool getStarCraftOption(const char* name, DWORD& value) {
  const std::wstring n(name, name + std::strlen(name));
  DWORD type = 0, size = sizeof(value);
  return RegGetValueW(HKEY_CURRENT_USER, kOptionsKey, n.c_str(), RRF_RT_REG_DWORD, &type, &value, &size) ==
         ERROR_SUCCESS;
}

} // namespace bc
