// SPDX-License-Identifier: MIT
#include "Installer.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <system_error>

#include "../platform/Download.h"
#include "../platform/Launcher.h"
#include "../platform/Mpq.h"
#include "../platform/Trust.h"
#include "../platform/Win.h"
#include "../platform/Wine.h"

namespace bc {

namespace fs = std::filesystem;

namespace {

// Blizzard's own 1.16.1 patch, as archived from ftp.blizzard.com by the
// Internet Archive (Blizzard took the FTP site down). "id_" asks for the
// original bytes rather than an archive page; a short timestamp makes the
// archive pick its nearest copy. Tried in order; the signature is checked
// before anything runs.
struct PatchSource {
  const wchar_t* url;
  const char* file;
};
const PatchSource kPatchSources[] = {
    {L"https://web.archive.org/web/20140908015808id_/http://ftp.blizzard.com/pub/starcraft/patches/PC/SC-1161.exe",
     "SC-1161.exe"},
    {L"https://web.archive.org/web/2014id_/http://ftp.blizzard.com/pub/starcraft/patches/PC/SC-1161.exe", "SC-1161.exe"},
    {L"https://web.archive.org/web/2014id_/http://ftp.blizzard.com/pub/broodwar/patches/PC/BW-1161.exe", "BW-1161.exe"},
};
constexpr int64_t kMaxPatchBytes = 64LL * 1024 * 1024;
const char* kPatchNames[] = {"SC-1161.exe", "BW-1161.exe"};

// Files StarCraft needs next to StarCraft.exe. Matched by file name
// anywhere in the archive, because the folder layout inside INSTALL.EXE
// differs between CD editions.
struct Wanted {
  const char* name;
  bool required;  // on the disc that provides it
  bool fromBroodWar;
};
const Wanted kFiles[] = {
    {"StarCraft.exe", true, false}, {"storm.dll", true, false},     {"StarDat.mpq", true, false},
    {"Local.dll", false, false},    {"Smackw32.dll", false, false}, {"battle.snp", false, false},
    {"standard.snp", false, false}, {"patch_rt.mpq", false, false}, {"StarEdit.exe", false, false},
    {"StarEdit.cnt", false, false}, {"StarEdit.hlp", false, false}, {"License.txt", false, false},
    {"BrooDat.mpq", true, true},    {"StarCraft.exe", false, true}, {"storm.dll", false, true},
    {"StarEdit.exe", false, true},  {"patch_rt.mpq", false, true},  {"Local.dll", false, true},
};
// Folders inside the archive tried when it has no file list.
const char* kPrefixes[] = {"", "Files\\", "Install\\", "Data\\", "StarCraft\\", "Brood War\\"};

std::string baseName(const std::string& p) {
  size_t s = p.find_last_of("\\/");
  return s == std::string::npos ? p : p.substr(s + 1);
}

// Everything the archive holds, plus the expected names found by probing
// (for archives without a file list).
std::vector<std::string> archiveNames(const MpqArchive& mpq) {
  std::vector<std::string> probes;
  for (const Wanted& w : kFiles)
    for (const char* p : kPrefixes) probes.push_back(std::string(p) + w.name);
  return mpq.list(probes);
}

bool hasBaseName(const std::vector<std::string>& names, const char* wanted) {
  const std::string w = toLower(wanted);
  return std::any_of(names.begin(), names.end(), [&](const std::string& n) { return toLower(baseName(n)) == w; });
}

bool isAscii(const std::string& s) {
  return std::all_of(s.begin(), s.end(), [](char c) { return static_cast<unsigned char>(c) < 0x80; });
}

bool writable(const std::string& dir) {
  std::error_code ec;
  fs::create_directories(pathFromUtf8(dir), ec);
  const fs::path probe = pathFromUtf8(joinPath(dir, "blindcraft-write-test.tmp"));
  {
    std::ofstream f(probe, std::ios::binary);
    if (!f) return false;
    f << "x";
  }
  fs::remove(probe, ec);
  return true;
}

std::string envDir(const wchar_t* name) {
  wchar_t buf[MAX_PATH];
  DWORD n = GetEnvironmentVariableW(name, buf, MAX_PATH);
  return n && n < MAX_PATH ? narrow(std::wstring(buf, n)) : std::string();
}

struct CopyProgress {
  Context* ctx;
  uint64_t last;
};

DWORD CALLBACK copyProgress(LARGE_INTEGER total, LARGE_INTEGER done, LARGE_INTEGER, LARGE_INTEGER, DWORD,
                            DWORD, HANDLE, HANDLE, LPVOID data) {
  auto* p = static_cast<CopyProgress*>(data);
  if (total.QuadPart > 0 && GetTickCount64() - p->last > 10000) {
    p->last = GetTickCount64();
    p->ctx->say("INSTALL_PERCENT", {arg(static_cast<int>(done.QuadPart * 100 / total.QuadPart))}, false);
  }
  return PROGRESS_CONTINUE;
}

// Reading the patcher's windows aloud.
struct DialogScan {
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
  auto* c = reinterpret_cast<DialogScan*>(lp);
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

Installer::Installer(Context& ctx, KeyWindow& in) : ctx_(ctx), in_(in), menus_(ctx) {}

void Installer::log(const std::string& line) {
  if (logPath_.empty()) return;
  std::ofstream f(pathFromUtf8(logPath_), std::ios::app | std::ios::binary);
  f << line << "\n";
}

int Installer::ask(const std::string& title, const std::vector<std::string>& options, int initial) {
  int chosen = -2;
  Menu m;
  m.title = title;
  MenuPage page{title, {}};
  for (size_t i = 0; i < options.size(); ++i)
    page.items.push_back({options[i], [&chosen, i] { chosen = static_cast<int>(i); }});
  m.pages.push_back(std::move(page));
  m.item = static_cast<size_t>(std::max(0, std::min(initial, static_cast<int>(options.size()) - 1)));
  menus_.onCloseLast = [&chosen] { chosen = -1; };
  menus_.reset(std::move(m));
  while (chosen == -2 && menus_.isOpen()) {
    KeyEvent k;
    if (in_.poll(k, 100)) menus_.key(k);
  }
  menus_.clear();
  return chosen == -2 ? -1 : chosen;
}

bool Installer::askLine(const std::string& prompt, std::string& out) {
  ctx_.sayText(prompt);
  return in_.readLine(out);
}

std::string Installer::run() {
  // No "insert a disk" error boxes while we look at empty drives.
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);
  ctx_.say("INSTALL_INTRO");
  const std::string dir = chooseFolder();
  if (dir.empty()) return {};
  logPath_ = joinPath(dir, "BlindCraft-install.log");
  log("BlindCraft install into " + dir + (isWine() ? " (Wine " + wineVersion() + ")" : ""));

  // Resume an install that stopped after the discs (e.g. at the patch).
  bool discsDone = true;
  for (const char* f : {"StarCraft.exe", "storm.dll", "StarDat.mpq", "BrooDat.mpq", "StarCraft.mpq", "BroodWar.mpq"})
    if (!fileExists(joinPath(dir, f))) discsDone = false;
  bool copyDiscs = true;
  if (discsDone) {
    const int c = ask(ctx_.t("INSTALL_RESUME"), {ctx_.t("INSTALL_RESUME_YES"), ctx_.t("INSTALL_RESUME_RECOPY")});
    if (c < 0) return {};
    copyDiscs = c == 1;
  }
  if (copyDiscs) {
    if (!installDisc(Disc::StarCraft, dir)) return {};
    if (!installDisc(Disc::BroodWar, dir)) return {};
  }
  writeRegistry(dir);
  if (starCraftVersion(dir).rfind("1.16.1", 0) == 0) {
    ctx_.say("INSTALL_PATCHED");
  } else if (!patch(dir)) {
    return {};
  }
  if (!installBwapi(dir)) ctx_.announce("INSTALL_BWAPI_LATER", {joinPath(dir, "bwapi-data")});

  ctx_.config.set("starcraft_path", dir);
  ctx_.saveConfig();
  ctx_.audio.complete();
  ctx_.say("INSTALL_DONE", {dir});
  return dir;
}

std::string Installer::chooseFolder() {
  std::vector<std::string> folders;
  folders.push_back("C:\\Games\\StarCraft");
  const std::string home = envDir(L"USERPROFILE");
  if (!home.empty() && isAscii(home)) folders.push_back(joinPath(home, "Games\\StarCraft"));
  for (;;) {
    std::vector<std::string> options;
    for (const auto& f : folders) options.push_back(f);
    options.push_back(ctx_.t("INSTALL_TYPE_FOLDER"));
    const int c = ask(ctx_.t("INSTALL_CHOOSE_FOLDER"), options);
    if (c < 0) return {};
    std::string dir;
    if (c < static_cast<int>(folders.size())) {
      dir = folders[static_cast<size_t>(c)];
    } else if (!askLine(ctx_.t("INSTALL_TYPE_FOLDER_PROMPT"), dir)) {
      continue;
    }
    dir = trim(dir);
    while (dir.size() > 3 && (dir.back() == '\\' || dir.back() == '/')) dir.pop_back();
    // StarCraft 1.16.1 opens files with the old ANSI functions.
    if (!isAscii(dir) || dir.size() > 150 || dir.size() < 3 || dir[1] != ':') {
      ctx_.audio.error();
      ctx_.say("INSTALL_BAD_FOLDER");
      continue;
    }
    if (fileExists(joinPath(dir, "StarCraft.exe"))) {
      const int r = ask(ctx_.t("INSTALL_ALREADY_THERE", {dir}),
                        {ctx_.t("INSTALL_REINSTALL"), ctx_.t("INSTALL_PICK_OTHER")});
      if (r != 0) continue;
    }
    if (!writable(dir)) {
      ctx_.audio.error();
      ctx_.say("INSTALL_NOT_WRITABLE", {dir});
      continue;
    }
    return dir;
  }
}

Installer::DiscInfo Installer::identify(const std::string& root) const {
  DiscInfo d;
  for (const char* name : {"INSTALL.EXE", "StarCraft Archive", "Brood War Archive"}) {
    const std::string path = joinPath(root, name);
    if (!fileExists(path)) continue;
    d.root = root;
    d.archive = path;
    break;
  }
  if (d.archive.empty()) return d;
  MpqArchive mpq;
  const bool opened = mpq.open(d.archive);
  const auto names = opened ? archiveNames(mpq) : std::vector<std::string>{};
  // bw.ico sits on the root of Brood War discs; the archive contents are
  // the more reliable sign. Files may sit in a folder inside the archive.
  if (hasBaseName(names, "BrooDat.mpq")) d.kind = Disc::BroodWar;
  else if (hasBaseName(names, "StarDat.mpq")) d.kind = Disc::StarCraft;
  else if (fileExists(joinPath(root, "bw.ico"))) d.kind = Disc::BroodWar;
  else if (opened) d.kind = Disc::StarCraft;
  return d;
}

Installer::DiscInfo Installer::findDisc(Disc wanted) const {
  const DWORD drives = GetLogicalDrives();
  for (int i = 2; i < 26; ++i) {  // skip A: and B:
    if (!(drives & (1u << i))) continue;
    const std::string root = std::string(1, static_cast<char>('A' + i)) + ":\\";
    const UINT type = GetDriveTypeW(widen(root).c_str());
    if (type != DRIVE_CDROM && type != DRIVE_REMOVABLE && type != DRIVE_FIXED) continue;
    DiscInfo d = identify(root);
    if (d.kind == wanted) return d;
  }
  return {};
}

bool Installer::installDisc(Disc kind, const std::string& dir) {
  const bool bw = kind == Disc::BroodWar;
  const std::string discName = ctx_.t(bw ? "INSTALL_DISC_BW" : "INSTALL_DISC_SC");
  for (;;) {
    DiscInfo d = findDisc(kind);
    if (d.kind == kind) {
      ctx_.say("INSTALL_FOUND_DISC", {discName, d.root});
      log("Found " + discName + " at " + d.archive);
      if (!extractFrom(d, dir) || !copyArchive(d, dir)) return false;
      copyDiscMaps(d, dir);
      return true;
    }
    std::vector<std::string> options = {ctx_.t("INSTALL_CHECK_AGAIN"), ctx_.t("INSTALL_TYPE_DISC_FOLDER")};
    const int c = ask(ctx_.t("INSTALL_INSERT_DISC", {discName}), options);
    if (c < 0) {
      ctx_.say("INSTALL_CANCELLED");
      return false;
    }
    if (c == 1) {
      std::string folder;
      if (!askLine(ctx_.t("INSTALL_TYPE_DISC_PROMPT"), folder)) continue;
      DiscInfo typed = identify(trim(folder));
      if (typed.kind == kind) {
        if (!extractFrom(typed, dir) || !copyArchive(typed, dir)) return false;
        copyDiscMaps(typed, dir);
        return true;
      }
      ctx_.audio.error();
      ctx_.say(typed.archive.empty() ? "INSTALL_NO_ARCHIVE_THERE" : "INSTALL_WRONG_DISC", {discName});
    }
  }
}

bool Installer::extractFrom(const DiscInfo& disc, const std::string& dir) {
  MpqArchive mpq;
  if (!mpq.open(disc.archive)) {
    ctx_.audio.error();
    ctx_.say("INSTALL_CANT_READ", {disc.archive});
    return false;
  }
  const bool bw = disc.kind == Disc::BroodWar;
  const auto names = archiveNames(mpq);
  log("Archive " + disc.archive + " lists " + std::to_string(names.size()) + " files:");
  for (const auto& n : names) log("  " + n);

  std::set<std::string> done;
  bool missingRequired = false;
  for (const Wanted& w : kFiles) {
    if (w.fromBroodWar != bw) continue;
    const std::string want = toLower(w.name);
    if (done.count(want)) continue;
    // Prefer the shallowest match (e.g. "StarCraft.exe" over "x\StarCraft.exe").
    std::string match;
    for (const auto& n : names)
      if (toLower(baseName(n)) == want && (match.empty() || n.size() < match.size())) match = n;
    if (match.empty()) {
      if (w.required) {
        missingRequired = true;
        log("MISSING required " + std::string(w.name));
      }
      continue;
    }
    ctx_.say("INSTALL_EXTRACTING", {w.name});
    uint64_t lastSpoken = GetTickCount64();
    const bool ok = mpq.extract(match, joinPath(dir, w.name), [&](int64_t got, int64_t total) {
      if (total > 0 && GetTickCount64() - lastSpoken > 10000) {
        lastSpoken = GetTickCount64();
        ctx_.say("INSTALL_PERCENT", {arg(static_cast<int>(got * 100 / total))}, false);
      }
      return true;
    });
    if (!ok) {
      ctx_.audio.error();
      ctx_.say("INSTALL_EXTRACT_FAILED", {w.name});
      log("FAILED extracting " + match);
      return false;
    }
    done.insert(want);
    log("Extracted " + match);
  }
  // Maps that come on the disc, kept in their folders.
  int maps = 0;
  for (const auto& n : names) {
    const std::string low = toLower(n);
    const size_t at = low.find("maps\\");
    if (at == std::string::npos) continue;
    const std::string ext = low.size() > 4 ? low.substr(low.size() - 4) : "";
    if (ext != ".scm" && ext != ".scx") continue;
    // Never let a name inside the archive write outside the game folder.
    const std::string rel = n.substr(at);
    if (rel.find("..") != std::string::npos || rel.find(':') != std::string::npos) continue;
    if (mpq.extract(n, joinPath(dir, rel), nullptr)) ++maps;
  }
  if (maps) ctx_.announce("INSTALL_MAPS", {arg(maps)});
  if (missingRequired) {
    ctx_.audio.error();
    ctx_.say("INSTALL_MISSING_FILES", {logPath_});
    return false;
  }
  return true;
}

bool Installer::copyArchive(const DiscInfo& disc, const std::string& dir) {
  const bool bw = disc.kind == Disc::BroodWar;
  const std::string target = joinPath(dir, bw ? "BroodWar.mpq" : "StarCraft.mpq");
  ctx_.say("INSTALL_COPYING_ARCHIVE", {bw ? "BroodWar.mpq" : "StarCraft.mpq"});
  CopyProgress prog{&ctx_, GetTickCount64()};
  if (!CopyFileExW(widen(disc.archive).c_str(), widen(target).c_str(), &copyProgress, &prog, nullptr, 0)) {
    ctx_.audio.error();
    ctx_.say("INSTALL_COPY_FAILED", {winErrorText(GetLastError())});
    log("FAILED copying " + disc.archive);
    return false;
  }
  // Files copied from a CD keep the read-only flag; the patcher must be
  // able to work in the folder.
  SetFileAttributesW(widen(target).c_str(), FILE_ATTRIBUTE_NORMAL);
  log("Copied " + disc.archive + " to " + target);
  return true;
}

void Installer::copyDiscMaps(const DiscInfo& disc, const std::string& dir) {
  // Multiplayer maps are loose files on the disc, not inside INSTALL.EXE.
  // Copy every .scm/.scx found on it; a path that already goes through a
  // "maps" folder keeps the part from there, others go to maps\<disc name>.
  const fs::path root = pathFromUtf8(disc.root);
  std::error_code ec;
  log("Disc " + disc.root + " top level:");
  for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
    log(std::string("  ") + (it->is_directory(ec) ? "[folder] " : "") + pathToUtf8(it->path().filename()));
  const std::string group = disc.kind == Disc::BroodWar ? "BroodWar" : "StarCraft";
  int copied = 0;
  fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
  for (; !ec && it != end && copied < 2000; it.increment(ec)) {
    if (it.depth() > 4) { it.disable_recursion_pending(); continue; }
    if (!it->is_regular_file(ec)) continue;
    const std::string ext = toLower(pathToUtf8(it->path().extension()));
    if (ext != ".scm" && ext != ".scx") continue;
    std::string rel = pathToUtf8(it->path().lexically_relative(root));
    std::replace(rel.begin(), rel.end(), '/', '\\');
    if (rel.find("..") != std::string::npos || rel.find(':') != std::string::npos) continue;
    const std::string low = toLower(rel);
    const size_t at = low.rfind("maps\\");
    std::string target = at != std::string::npos ? rel.substr(at) : "maps\\" + group + "\\" + rel;
    const std::string dst = joinPath(dir, target);
    fs::create_directories(pathFromUtf8(dst).parent_path(), ec);
    if (CopyFileW(it->path().wstring().c_str(), widen(dst).c_str(), FALSE)) {
      SetFileAttributesW(widen(dst).c_str(), FILE_ATTRIBUTE_NORMAL);
      ++copied;
    }
  }
  log("Copied " + std::to_string(copied) + " map(s) from " + disc.root);
  if (copied) ctx_.announce("INSTALL_MAPS", {arg(copied)});
}

void Installer::writeRegistry(const std::string& dir) {
  // What Blizzard's installer would have written; the patcher and map
  // editors use it to find the game.
  HKEY key = nullptr;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Blizzard Entertainment\\Starcraft", 0, nullptr, 0,
                      KEY_SET_VALUE | KEY_WOW64_32KEY, nullptr, &key, nullptr) != ERROR_SUCCESS)
    return;
  auto put = [&](const wchar_t* name, const std::string& value) {
    const std::wstring w = widen(value);
    RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(w.c_str()),
                   static_cast<DWORD>((w.size() + 1) * sizeof(wchar_t)));
  };
  put(L"InstallPath", dir);
  put(L"Program", joinPath(dir, "StarCraft.exe"));
  RegCloseKey(key);
  log("Registry: HKCU\\Software\\Blizzard Entertainment\\Starcraft InstallPath = " + dir);
}

std::string Installer::findPatch(const std::string& dir) const {
  std::vector<std::string> places = {exeDir(), dir};
  const std::string home = envDir(L"USERPROFILE");
  if (!home.empty()) places.push_back(joinPath(home, "Downloads"));
  for (const auto& place : places)
    for (const char* name : kPatchNames)
      if (fileExists(joinPath(place, name))) return joinPath(place, name);
  return {};
}

bool Installer::downloadPatch(const std::string& dir, std::string& path) {
  ctx_.say("INSTALL_DOWNLOADING");
  for (const PatchSource& src : kPatchSources) {
    const std::string dest = joinPath(dir, src.file);
    uint64_t lastSpoken = GetTickCount64();
    const DownloadResult r = downloadFile(src.url, dest, kMaxPatchBytes, [&](int64_t got, int64_t total) {
      if (total > 0 && GetTickCount64() - lastSpoken > 5000) {
        lastSpoken = GetTickCount64();
        ctx_.say("INSTALL_PERCENT", {arg(static_cast<int>(got * 100 / total))}, false);
      }
    });
    log("Download " + narrow(src.url) + ": " + (r.ok ? "ok" : r.error));
    if (!r.ok) continue;
    // An archive page instead of the program would start with "<", not "MZ".
    char magic[2] = {};
    FILE* f = nullptr;
    if (_wfopen_s(&f, widen(dest).c_str(), L"rb") == 0 && f) {
      std::fread(magic, 1, 2, f);
      std::fclose(f);
    }
    if (magic[0] != 'M' || magic[1] != 'Z') {
      log("Downloaded file is not a Windows program; removed");
      DeleteFileW(widen(dest).c_str());
      continue;
    }
    path = dest;
    return true;
  }
  ctx_.audio.error();
  ctx_.say("INSTALL_DOWNLOAD_FAILED", {logPath_});
  return false;
}

bool Installer::patch(const std::string& dir) {
  std::string patchPath;
  for (;;) {
    patchPath = findPatch(dir);
    if (!patchPath.empty()) break;
    const int c = ask(ctx_.t("INSTALL_DOWNLOAD_QUESTION"),
                      {ctx_.t("INSTALL_DOWNLOAD_YES"), ctx_.t("INSTALL_DOWNLOAD_HAVE_IT"), ctx_.t("INSTALL_DOWNLOAD_NO")});
    if (c == 0 && downloadPatch(dir, patchPath)) break;
    if (c == 1) {
      if (findPatch(dir).empty()) ctx_.say("INSTALL_PATCH_NOT_FOUND");
      continue;
    }
    if (c == 0) continue;  // download failed: offer the choices again
    ctx_.say("INSTALL_PATCH_SKIPPED");
    return false;
  }
  // Only run a patcher that Blizzard signed, unless the player insists.
  const SignatureInfo sig = checkSignature(patchPath);
  log("Patch " + patchPath + " signature status " + std::to_string(static_cast<int>(sig.status)) +
      " signer '" + sig.signer + "'");
  const bool blizzard = sig.status == SignatureInfo::Status::Valid &&
                        toLower(sig.signer).find("blizzard") != std::string::npos;
  if (!blizzard) {
    const std::string why = sig.status == SignatureInfo::Status::Invalid ? ctx_.t("INSTALL_SIG_BROKEN")
                            : sig.signer.empty()                          ? ctx_.t("INSTALL_SIG_NONE")
                                                                          : ctx_.t("INSTALL_SIG_OTHER", {sig.signer});
    if (sig.status == SignatureInfo::Status::Invalid) {
      ctx_.audio.error();
      ctx_.say("INSTALL_SIG_REFUSED", {why});
      return false;
    }
    const int c = ask(ctx_.t("INSTALL_SIG_ASK", {why}), {ctx_.t("INSTALL_SIG_STOP"), ctx_.t("INSTALL_SIG_RUN")});
    if (c != 1) return false;
  }
  if (!runPatcher(patchPath, dir)) return false;
  const std::string version = starCraftVersion(dir);
  log("StarCraft.exe version after patch: " + version);
  if (version.rfind("1.16.1", 0) != 0) {
    ctx_.audio.error();
    ctx_.say("INSTALL_PATCH_WRONG_VERSION", {version.empty() ? "?" : version, logPath_});
    return false;
  }
  ctx_.say("INSTALL_PATCHED");
  return true;
}

bool Installer::runPatcher(const std::string& patchPath, const std::string& dir) {
  ctx_.say("INSTALL_PATCHING");
  const std::wstring exe = widen(patchPath);
  const std::wstring wdir = widen(dir);
  std::wstring cmd = L"\"" + exe + L"\"";
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(exe.c_str(), &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, wdir.c_str(), &si, &pi)) {
    ctx_.audio.error();
    ctx_.say("ERR_LAUNCH_FAILED", {winErrorText(GetLastError())});
    return false;
  }
  CloseHandle(pi.hThread);
  // The patcher starts StarCraft (and sometimes BNUpdate.exe, which would
  // update past 1.16.1) when it finishes. End those as soon as they show
  // up, and read any of the patcher's own windows aloud.
  const uint64_t start = GetTickCount64();
  uint64_t exitedAt = 0;
  for (;;) {
    std::vector<DWORD> pids = programsInFolder(dir);
    pids.push_back(pi.dwProcessId);
    speakDialogs(pids);
    const int ended = endProgramsInFolder(dir, L"BNUpdate.exe") + endProgramsInFolder(dir, L"StarCraft.exe");
    if (ended) log("Stopped " + std::to_string(ended) + " program(s) the patcher started");
    const bool patcherDone = WaitForSingleObject(pi.hProcess, 0) == WAIT_OBJECT_0;
    if (patcherDone && !exitedAt) exitedAt = GetTickCount64();
    // Give a just-finished patcher a few seconds to start its follow-ups.
    if (exitedAt && GetTickCount64() - exitedAt > 4000) break;
    if (GetTickCount64() - start > 15 * 60 * 1000) {
      ctx_.say("INSTALL_PATCH_TIMEOUT");
      break;
    }
    KeyEvent k;
    in_.poll(k, 500);  // keeps the console responsive; keys go to the patcher window anyway
  }
  DWORD code = 0;
  GetExitCodeProcess(pi.hProcess, &code);
  CloseHandle(pi.hProcess);
  log("Patcher exit code " + std::to_string(code));
  return true;
}

void Installer::speakDialogs(const std::vector<DWORD>& pids) {
  DialogScan c{&pids, {}};
  EnumWindows(&scanTopWindow, reinterpret_cast<LPARAM>(&c));
  for (const auto& t : c.texts) {
    if (std::find(spokenDialogs_.begin(), spokenDialogs_.end(), t) != spokenDialogs_.end()) continue;
    spokenDialogs_.push_back(t);
    if (spokenDialogs_.size() > 50) spokenDialogs_.erase(spokenDialogs_.begin());
    log("Patcher window: " + t);
    ctx_.sayText(ctx_.t("INSTALL_PATCHER_SAYS", {sanitizeForSpeech(t, 400)}), false);
  }
}

bool Installer::installBwapi(const std::string& dir) {
  const std::string from = joinPath(exeDir(), "bwapi-data");
  const std::string to = joinPath(dir, "bwapi-data");
  std::error_code ec;
  fs::create_directories(pathFromUtf8(to), ec);
  bool ok = true;
  for (const char* name : {"BWAPI.dll", "bwapi.ini"}) {
    const std::string src = joinPath(from, name), dst = joinPath(to, name);
    if (fileExists(src) && src != dst) {
      if (!CopyFileW(widen(src).c_str(), widen(dst).c_str(), FALSE)) ok = false;
    }
  }
  return ok && fileExists(joinPath(to, "BWAPI.dll"));
}

} // namespace bc
