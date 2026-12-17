// SPDX-License-Identifier: MIT
#include "Launcher.h"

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

std::string starCraftVersion(const std::string& scDir) {
  const std::wstring exe = widen(joinPath(scDir, "StarCraft.exe"));
  DWORD handle = 0;
  DWORD size = GetFileVersionInfoSizeW(exe.c_str(), &handle);
  if (size == 0 || size > 1024 * 1024) return {};
  std::vector<BYTE> data(size);
  if (!GetFileVersionInfoW(exe.c_str(), 0, size, data.data())) return {};
  VS_FIXEDFILEINFO* info = nullptr;
  UINT len = 0;
  if (!VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &len) || !info ||
      len < sizeof(VS_FIXEDFILEINFO))
    return {};
  return std::to_string(HIWORD(info->dwFileVersionMS)) + "." +
         std::to_string(LOWORD(info->dwFileVersionMS)) + "." +
         std::to_string(HIWORD(info->dwFileVersionLS)) + "." +
         std::to_string(LOWORD(info->dwFileVersionLS));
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

LaunchResult launchWithBwapi(const std::string& scDir) {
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
  const DWORD wait = WaitForSingleObject(thread, 30000);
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

std::vector<DWORD> programsInFolder(const std::string& dir) {
  std::vector<DWORD> out;
  forEachProcessIn(dir, [&](DWORD pid, const wchar_t*) { out.push_back(pid); });
  return out;
}

} // namespace bc
