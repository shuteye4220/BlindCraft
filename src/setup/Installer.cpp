// SPDX-License-Identifier: MIT
#include "Installer.h"

#include <algorithm>
#include <cstdio>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <system_error>

#include "../core/ChkInfo.h"
#include "../core/Crc32.h"
#include "../core/StarKey.h"
#include "../core/IsoImage.h"
#include "../platform/Download.h"
#include "../platform/Launcher.h"
#include "../platform/Mpq.h"
#include "../platform/Trust.h"
#include "../platform/Win.h"
#include "../platform/Wine.h"
#include <shellapi.h>
#include "GameSetup.h"
#include "MapRecovery.h"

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
// Blizzard's Brood War 1.04 -> 1.16.1 patch. BlindCraft always installs
// Brood War, so the StarCraft-only SC-1161.exe is not the right one.
const PatchSource kPatchSources[] = {
    {L"https://web.archive.org/web/2014id_/http://ftp.blizzard.com/pub/broodwar/patches/PC/BW-1161.exe", "BW-1161.exe"},
    {L"https://web.archive.org/web/2012id_/http://ftp.blizzard.com/pub/broodwar/patches/PC/BW-1161.exe", "BW-1161.exe"},
};
constexpr int64_t kMaxPatchBytes = 64LL * 1024 * 1024;
// SHA-256 of Blizzard's BW-1161.exe (26,497,843 bytes), as served by the
// Internet Archive. A file with this hash is Blizzard's patch, whatever
// Windows (or Wine) can tell about its signature.
const char kBw1161Sha256[] = "96890f59b664eb54dbb3be634f2045e70a4a757e87b405ec4aeeb69d50fb7bb1";
const char* kPatchNames[] = {"BW-1161.exe"};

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

// The original file name a Windows program or DLL (.exe, .dll, .snp) gives
// in its version details, lower case, or "" if it has none.
std::string programOriginalName(const std::string& bytes, const std::string& scratchPath) {
  if (bytes.size() < 64 || bytes[0] != 'M' || bytes[1] != 'Z') return {};
  {
    FILE* f = nullptr;
    if (_wfopen_s(&f, widen(scratchPath).c_str(), L"wb") != 0 || !f) return {};
    std::fwrite(bytes.data(), 1, bytes.size(), f);
    std::fclose(f);
  }
  std::string name;
  const std::wstring w = widen(scratchPath);
  DWORD handle = 0;
  const DWORD size = GetFileVersionInfoSizeW(w.c_str(), &handle);
  std::vector<BYTE> data(size);
  if (size && size < 1024 * 1024 && GetFileVersionInfoW(w.c_str(), 0, size, data.data())) {
    struct Lang {
      WORD lang, page;
    }* langs = nullptr;
    UINT len = 0;
    if (VerQueryValueW(data.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<void**>(&langs), &len)) {
      for (UINT i = 0; i < len / sizeof(Lang) && name.empty(); ++i) {
        for (const wchar_t* field : {L"OriginalFilename", L"InternalName"}) {
          wchar_t key[96];
          swprintf(key, 96, L"\\StringFileInfo\\%04x%04x\\%s", langs[i].lang, langs[i].page, field);
          wchar_t* value = nullptr;
          UINT vlen = 0;
          if (VerQueryValueW(data.data(), key, reinterpret_cast<void**>(&value), &vlen) && value && vlen > 1) {
            name = toLower(trim(narrow(value)));
            if (!name.empty()) break;
          }
        }
      }
    }
  }
  DeleteFileW(w.c_str());
  return name;
}

// Unnamed programs in the archive, by the name they give themselves.
// Unnamed entries are only read if they start like a program (MZ) and are
// at most 4 MB, so this stays quick on a CD archive.
std::map<std::string, std::string> identifyUnnamedPrograms(const MpqArchive& mpq, const std::string& scratchDir) {
  std::map<std::string, std::string> found;
  const std::string scratch = joinPath(scratchDir, "bc-identify.tmp");
  for (const auto& pseudo : mpq.unnamed()) {
    std::string head;
    if (!mpq.read(pseudo, 2, head) || head != "MZ") continue;
    const int64_t size = mpq.size(pseudo);
    if (size <= 0 || size > 4 * 1024 * 1024) continue;
    std::string bytes;
    if (!mpq.read(pseudo, static_cast<size_t>(size), bytes)) continue;
    const std::string original = programOriginalName(bytes, scratch);
    if (!original.empty() && !found.count(original)) found[original] = pseudo;
  }
  return found;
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
  // Resumed installs from older builds didn't get the maps out yet.
  if (findMaps(dir).empty()) {
    ctx_.say("INSTALL_LOOKING_FOR_MAPS");
    const int n = recoverMapsInGameFolder(dir, [this](const std::string& line) { log(line); });
    if (n) ctx_.announce("INSTALL_MAPS", {arg(n)});
  }
  writeRegistry(dir);
  if (isBwapiVersion(starCraftVersions(dir))) {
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

Installer::DiscInfo Installer::identifyImage(const std::string& file) const {
  DiscInfo d;
  IsoImage iso;
  if (!iso.open(file)) return d;
  IsoImage::Entry e;
  for (const char* name : {"INSTALL.EXE", "StarCraft Archive", "Brood War Archive"}) {
    if (iso.find(name, e) && !e.directory) {
      d.archive = e.path;
      break;
    }
  }
  if (d.archive.empty()) return d;
  d.image = file;
  d.label = iso.label();
  // The archive's contents are checked once it is copied; until then the
  // Brood War disc's bw.ico and the volume name are good enough.
  const std::string label = toLower(d.label);
  d.kind = (iso.find("bw.ico", e) || label.find("brood") != std::string::npos) ? Disc::BroodWar : Disc::StarCraft;
  return d;
}

std::vector<Installer::DiscInfo> Installer::findImages(Disc wanted) const {
  std::vector<DiscInfo> out;
  std::vector<std::string> places = {exeDir()};
  const std::string home = envDir(L"USERPROFILE");
  for (const char* sub : {"Downloads", "Desktop", "Documents"})
    if (!home.empty()) places.push_back(joinPath(home, sub));
  std::error_code ec;
  std::set<std::string> seen;
  for (const auto& place : places) {
    // The folder itself and one level of sub-folders.
    fs::recursive_directory_iterator it(pathFromUtf8(place), fs::directory_options::skip_permission_denied, ec),
        end;
    int looked = 0;
    for (; !ec && it != end && looked < 5000; it.increment(ec), ++looked) {
      if (it.depth() >= 1) it.disable_recursion_pending();
      if (!it->is_regular_file(ec)) continue;
      const std::string name = pathToUtf8(it->path().filename());
      if (!looksLikeDiscImage(name) || it->file_size(ec) < 20 * 1024 * 1024) continue;
      const std::string full = pathToUtf8(it->path());
      if (!seen.insert(toLower(full)).second) continue;
      DiscInfo d = identifyImage(full);
      if (d.kind == wanted) out.push_back(d);
      if (out.size() >= 8) return out;
    }
  }
  return out;
}

Installer::Result Installer::installFrom(const DiscInfo& d, Disc kind, const std::string& dir) {
  const bool bw = kind == Disc::BroodWar;
  const std::string target = joinPath(dir, bw ? "BroodWar.mpq" : "StarCraft.mpq");
  log("Using " + (d.image.empty() ? d.archive : d.image + " (volume " + d.label + ")"));
  // Copy the archive first; everything else is read from the copy on the
  // hard drive, which is faster than the disc and works the same for images.
  if (!copyArchive(d, target)) return Result::Failed;
  {
    MpqArchive check;
    const bool ok = check.open(target) && hasBaseName(archiveNames(check), bw ? "BrooDat.mpq" : "StarDat.mpq");
    if (!ok) {
      check.close();
      DeleteFileW(widen(target).c_str());
      log("Archive does not contain " + std::string(bw ? "BrooDat.mpq" : "StarDat.mpq") + ": wrong disc");
      return Result::WrongDisc;
    }
  }
  if (!extractFrom(target, kind, dir)) return Result::Failed;
  if (d.image.empty()) copyDiscMaps(d, dir);
  else copyImageMaps(d, dir);
  return Result::Ok;
}

bool Installer::installDisc(Disc kind, const std::string& dir) {
  const bool bw = kind == Disc::BroodWar;
  const std::string discName = ctx_.t(bw ? "INSTALL_DISC_BW" : "INSTALL_DISC_SC");
  auto attempt = [&](const DiscInfo& d) -> int {  // 1 done, 0 try again, -1 give up
    const Result r = installFrom(d, kind, dir);
    if (r == Result::Ok) return 1;
    if (r == Result::WrongDisc) {
      ctx_.audio.error();
      ctx_.say("INSTALL_WRONG_DISC", {discName});
      return 0;
    }
    return -1;
  };
  for (;;) {
    DiscInfo d = findDisc(kind);
    if (d.kind == kind) {
      ctx_.say("INSTALL_FOUND_DISC", {discName, d.root});
      const int r = attempt(d);
      if (r != 0) return r > 0;
      continue;
    }
    // No disc in a drive: offer disc images found nearby, then the rest.
    const std::vector<DiscInfo> images = findImages(kind);
    std::vector<std::string> options;
    for (const auto& img : images) {
      const fs::path p = pathFromUtf8(img.image);
      options.push_back(ctx_.t("INSTALL_USE_IMAGE",
                               {pathToUtf8(p.filename()), pathToUtf8(p.parent_path().filename())}));
    }
    const int checkAgain = static_cast<int>(options.size());
    options.push_back(ctx_.t("INSTALL_CHECK_AGAIN"));
    options.push_back(ctx_.t("INSTALL_TYPE_DISC_FOLDER"));
    const std::string title = images.empty() ? ctx_.t("INSTALL_INSERT_DISC", {discName})
                                             : ctx_.t("INSTALL_IMAGES_FOUND", {discName, arg(static_cast<int>(images.size()))});
    const int c = ask(title, options);
    if (c < 0) {
      ctx_.say("INSTALL_CANCELLED");
      return false;
    }
    if (c < checkAgain) {
      const int r = attempt(images[static_cast<size_t>(c)]);
      if (r != 0) return r > 0;
      continue;
    }
    if (c == checkAgain) continue;
    std::string typed;
    if (!askLine(ctx_.t("INSTALL_TYPE_DISC_PROMPT"), typed)) continue;
    typed = trim(typed);
    // Pasted paths often come with quotes.
    if (typed.size() >= 2 && typed.front() == '"' && typed.back() == '"') typed = typed.substr(1, typed.size() - 2);
    DiscInfo t = (fileExists(typed) && looksLikeDiscImage(typed)) ? identifyImage(typed) : identify(typed);
    if (t.archive.empty()) {
      ctx_.audio.error();
      ctx_.say("INSTALL_NO_ARCHIVE_THERE");
      continue;
    }
    if (t.kind != kind) {
      ctx_.audio.error();
      ctx_.say("INSTALL_WRONG_DISC", {discName});
      continue;
    }
    const int r = attempt(t);
    if (r != 0) return r > 0;
  }
}

bool Installer::extractFrom(const std::string& archive, Disc kind, const std::string& dir) {
  MpqArchive mpq;
  if (!mpq.open(archive)) {
    ctx_.audio.error();
    ctx_.say("INSTALL_CANT_READ", {archive});
    return false;
  }
  const bool bw = kind == Disc::BroodWar;
  const auto names = archiveNames(mpq);
  log("Archive " + archive + " lists " + std::to_string(names.size()) + " files:");
  for (const auto& n : names) log("  " + n);

  std::set<std::string> done;
  std::map<std::string, std::string> programs;  // unnamed programs, looked at only if needed
  bool identified = false;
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
      if (!identified) {
        programs = identifyUnnamedPrograms(mpq, dir);
        identified = true;
      }
      auto it = programs.find(want);
      if (it == programs.end()) it = programs.find(want.substr(0, want.find('.')));
      if (it != programs.end()) {
        match = it->second;
        log("Identified " + std::string(w.name) + " as " + match);
      }
    }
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
  if (!mpq.unnamed().empty()) ctx_.say("INSTALL_LOOKING_FOR_MAPS");
  maps += recoverMaps(mpq, joinPath(joinPath(dir, "maps"), kind == Disc::BroodWar ? "BroodWar" : "StarCraft"),
                      [this](const std::string& line) { log(line); });
  if (maps) ctx_.announce("INSTALL_MAPS", {arg(maps)});
  if (missingRequired) {
    ctx_.audio.error();
    ctx_.say("INSTALL_MISSING_FILES", {logPath_});
    return false;
  }
  return true;
}

bool Installer::copyArchive(const DiscInfo& disc, const std::string& target) {
  const std::string shortName = baseName(target);
  ctx_.say("INSTALL_COPYING_ARCHIVE", {shortName});
  bool ok;
  if (!disc.image.empty()) {
    IsoImage iso;
    IsoImage::Entry e;
    ok = iso.open(disc.image) && iso.find(disc.archive, e);
    uint64_t last = GetTickCount64();
    ok = ok && iso.extract(e, target, [&](uint64_t done, uint64_t total) {
      if (total > 0 && GetTickCount64() - last > 10000) {
        last = GetTickCount64();
        ctx_.say("INSTALL_PERCENT", {arg(static_cast<int>(done * 100 / total))}, false);
      }
      return true;
    });
    if (!ok) {
      ctx_.audio.error();
      ctx_.say("INSTALL_CANT_READ", {disc.image});
    }
  } else {
    CopyProgress prog{&ctx_, GetTickCount64()};
    ok = CopyFileExW(widen(disc.archive).c_str(), widen(target).c_str(), &copyProgress, &prog, nullptr, 0) != 0;
    if (!ok) {
      ctx_.audio.error();
      ctx_.say("INSTALL_COPY_FAILED", {winErrorText(GetLastError())});
    }
  }
  if (!ok) {
    log("FAILED copying " + (disc.image.empty() ? disc.archive : disc.image + " : " + disc.archive));
    return false;
  }
  // Files copied from a CD keep the read-only flag; the patcher must be
  // able to work in the folder.
  SetFileAttributesW(widen(target).c_str(), FILE_ATTRIBUTE_NORMAL);
  log("Copied " + (disc.image.empty() ? disc.archive : disc.image + " : " + disc.archive) + " to " + target);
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

void Installer::copyImageMaps(const DiscInfo& disc, const std::string& dir) {
  IsoImage iso;
  if (!iso.open(disc.image)) return;
  const auto entries = iso.list();
  log("Image " + disc.image + " top level:");
  for (const auto& e : entries)
    if (e.path.find('\\') == std::string::npos) log(std::string("  ") + (e.directory ? "[folder] " : "") + e.path);
  const std::string group = disc.kind == Disc::BroodWar ? "BroodWar" : "StarCraft";
  int copied = 0;
  for (const auto& e : entries) {
    if (e.directory || copied >= 2000) continue;
    const std::string low = toLower(e.path);
    const std::string ext = low.size() > 4 ? low.substr(low.size() - 4) : "";
    if (ext != ".scm" && ext != ".scx") continue;
    // IsoImage only returns safe name parts, so no ".." or drive letters.
    const size_t at = low.rfind("maps\\");
    const std::string target = at != std::string::npos ? e.path.substr(at) : "maps\\" + group + "\\" + e.path;
    if (iso.extract(e, joinPath(dir, target), nullptr)) ++copied;
  }
  log("Copied " + std::to_string(copied) + " map(s) from " + disc.image);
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

namespace {
// Every file Blizzard's BW-1161 patch updates in the game folder (from its
// own file list). It updates each from the version on the CDs, so each has
// to be there first, the Brood War CD's copy where both CDs have one.
// Files on neither CD are ones the patch adds itself.
const char* const kPatchTargets[] = {
    "StarCraft.exe", "storm.dll",    "local.dll",    "smackw32.dll", "vct32150.dll", "battle.snp",
    "standard.snp",  "StarEdit.exe", "staredit.cnt", "staredit.hlp", "editlocal.dll", "SEditDEU.loc",
    "SEditENU.loc",  "SEditESP.loc", "SEditFRA.loc", "SEditITA.loc", "SEditPTB.loc", "SCUpdate.cnt",
    "SCUpdate.hlp",  "msv2all.vxp",  "mvoice.vxp",   "vadagc.vxp",   "vfonts.vxp",   "readme.txt",
    "License.txt",   "License.html",
};
}  // namespace

namespace {
// BW-1161 updates these from the CD file by a small difference patch. Its
// patch entries give the original's size and a CRC-32; logged for
// comparison with the files BlindCraft placed.
struct DeltaSource {
  const char* name;
  int64_t size;
  uint32_t crc;
};
const DeltaSource kDeltaSources[] = {
    {"battle.snp", 282878, 0x6b8f7726u},
    {"standard.snp", 98794, 0x95ed9df4u},
};

bool fileCrc32(const std::string& path, uint32_t& crc, int64_t& size) {
  FILE* f = nullptr;
  if (_wfopen_s(&f, widen(path).c_str(), L"rb") != 0 || !f) return false;
  std::vector<unsigned char> buf(1 << 16);
  crc = 0;
  size = 0;
  size_t n = 0;
  while ((n = std::fread(buf.data(), 1, buf.size(), f)) > 0) {
    crc = crc32(buf.data(), n, crc);
    size += static_cast<int64_t>(n);
  }
  const bool ok = !std::ferror(f);
  std::fclose(f);
  return ok;
}

std::string hex32(uint32_t v) {
  char b[12];
  std::snprintf(b, sizeof b, "%08x", v);
  return b;
}

bool samePath(std::string a, std::string b) {
  auto norm = [](std::string& p) {
    while (!p.empty() && (p.back() == '\\' || p.back() == '/')) p.pop_back();
    p = toLower(p);
  };
  norm(a);
  norm(b);
  return a == b;
}

std::string machineInstallPath() {
  HKEY key = nullptr;
  if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Blizzard Entertainment\\Starcraft", 0,
                    KEY_QUERY_VALUE | KEY_WOW64_32KEY, &key) != ERROR_SUCCESS)
    return {};
  wchar_t buf[MAX_PATH + 1] = {};
  DWORD type = 0, bytes = sizeof(buf) - sizeof(wchar_t);
  std::string out;
  if (RegQueryValueExW(key, L"InstallPath", nullptr, &type, reinterpret_cast<BYTE*>(buf), &bytes) == ERROR_SUCCESS &&
      (type == REG_SZ || type == REG_EXPAND_SZ))
    out = narrow(buf);
  RegCloseKey(key);
  return out;
}
}  // namespace

namespace {
// Lines of "name;value[;flags]" from one of the patch's list files, by
// lower-case name.
std::map<std::string, std::string> readPatchList(const MpqArchive& patch, const char* listName) {
  std::map<std::string, std::string> out;
  std::string text;
  if (!patch.read(listName, 1024 * 1024, text)) return out;
  size_t start = 0;
  while (start < text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos) end = text.size();
    std::string line = trim(text.substr(start, end - start));
    start = end + 1;
    const size_t a = line.find(';');
    if (a == std::string::npos || line.empty() || line[0] == '*') continue;
    const size_t b = line.find(';', a + 1);
    out[toLower(trim(line.substr(0, a)))] = trim(line.substr(a + 1, b == std::string::npos ? std::string::npos : b - a - 1));
  }
  return out;
}

const char kRevertArchive[] = "BrooDat.mpq";
const char kRevertBackupSuffix[] = ".blindcraft-original";
}  // namespace

// Blizzard's updater takes the original of each file that is on both its
// "hdfiles" and "revert" lists from inside BrooDat.mpq or StarDat.mpq, never
// from the game folder (bnupdate process.cpp: such files go to the
// archive-only loader). The CD archives don't hold battle.snp and the like,
// so the patch fails. BlindCraft adds the game folder's copies of those
// files to BrooDat.mpq for the length of the patch, keeping the original
// beside it, and puts the original back afterwards.
bool Installer::addRevertSources(const std::string& dir, const std::string& patchPath) {
  restoreRevertArchive(dir);  // a backup left by an interrupted run comes first
  MpqArchive patch;
  if (!patch.open(patchPath)) {
    log("Revert sources: can't open the patch as an archive");
    return false;
  }
  const auto hd = readPatchList(patch, "hdfiles.lst");
  const auto revert = readPatchList(patch, "revert.lst");
  patch.close();
  log("Revert sources: hdfiles.lst " + std::to_string(hd.size()) + " entries, revert.lst " +
      std::to_string(revert.size()));

  MpqArchive bw, sc;
  bw.open(joinPath(dir, "BrooDat.mpq"));
  sc.open(joinPath(dir, "StarDat.mpq"));
  std::vector<std::pair<std::string, std::string>> add;
  std::string names;
  for (const auto& [key, archived] : revert) {
    const auto disk = hd.find(key);
    if (disk == hd.end() || archived.empty() || archived.find("..") != std::string::npos ||
        archived.find(':') != std::string::npos)
      continue;
    if ((bw.isOpen() && bw.has(archived)) || (sc.isOpen() && sc.has(archived))) continue;
    std::string local = disk->second;
    const std::string var = "$(InstallPath)\\";
    if (toLower(local).rfind(toLower(var), 0) == 0) local = local.substr(var.size());
    if (local.find("..") != std::string::npos || local.find(':') != std::string::npos) continue;
    const std::string path = joinPath(dir, local);
    if (!fileExists(path)) continue;
    add.push_back({path, archived});
    if (add.size() <= 12) names += (names.empty() ? "" : ", ") + archived;
  }
  bw.close();
  sc.close();
  if (add.empty()) {
    log("Revert sources: nothing to add");
    return true;
  }
  log("Revert sources: adding " + std::to_string(add.size()) + " files to " + kRevertArchive + " (" + names +
      (add.size() > 12 ? ", ..." : "") + ")");
  ctx_.say("INSTALL_REVERT_SOURCES", {arg(static_cast<int>(add.size()))});

  const std::string archive = joinPath(dir, kRevertArchive);
  const std::string backup = archive + kRevertBackupSuffix;
  SetFileAttributesW(widen(archive).c_str(), FILE_ATTRIBUTE_NORMAL);
  if (!CopyFileW(widen(archive).c_str(), widen(backup).c_str(), FALSE)) {
    log("Revert sources: can't back up " + archive + ": " + winErrorText(GetLastError()));
    return false;
  }
  std::string error;
  if (!addFilesToArchive(archive, add, error)) {
    log("Revert sources: " + error);
    restoreRevertArchive(dir);
    return false;
  }
  log("Revert sources: added; the original is kept as " + backup);
  return true;
}

void Installer::restoreRevertArchive(const std::string& dir) {
  const std::string archive = joinPath(dir, kRevertArchive);
  const std::string backup = archive + kRevertBackupSuffix;
  if (!fileExists(backup)) return;
  if (MoveFileExW(widen(backup).c_str(), widen(archive).c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    log(std::string("Restored the original ") + kRevertArchive);
  else
    log(std::string("Could not restore ") + kRevertArchive + " from " + backup + ": " + winErrorText(GetLastError()));
}

bool Installer::ensureMachineInstallPath(const std::string& dir) {
  const std::string current = machineInstallPath();
  log("Machine-wide InstallPath: " + (current.empty() ? std::string("not set") : current));
  if (samePath(current, dir)) return true;

  // Already an administrator, or under Wine: write it directly.
  HKEY key = nullptr;
  if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Blizzard Entertainment\\Starcraft", 0, nullptr, 0,
                      KEY_SET_VALUE | KEY_WOW64_32KEY, nullptr, &key, nullptr) == ERROR_SUCCESS) {
    auto put = [&](const wchar_t* name, const std::string& value) {
      const std::wstring w = widen(value);
      RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(w.c_str()),
                     static_cast<DWORD>((w.size() + 1) * sizeof(wchar_t)));
    };
    put(L"InstallPath", dir);
    put(L"Program", joinPath(dir, "StarCraft.exe"));
    RegCloseKey(key);
    log("Wrote machine-wide InstallPath directly");
    return samePath(machineInstallPath(), dir);
  }

  if (dir.find('"') != std::string::npos || !isAscii(dir)) return false;
  const int c = ask(ctx_.t("REG_QUESTION", {dir}), {ctx_.t("REG_ALLOW"), ctx_.t("REG_SKIP")});
  if (c != 0) {
    log("Machine-wide InstallPath: skipped by the player");
    return false;
  }
  // One permission prompt: Windows' own reg.exe imports a small .reg file.
  wchar_t tmp[MAX_PATH + 1] = {};
  const DWORD n = GetTempPathW(MAX_PATH, tmp);
  const std::string tdir = joinPath(n ? narrow(std::wstring(tmp, n)) : exeDir(), "BlindCraft");
  std::error_code ec;
  fs::create_directories(pathFromUtf8(tdir), ec);
  const std::string regPath = joinPath(tdir, "starcraft-installpath.reg");
  auto esc = [](std::string v) {
    std::string o;
    for (char ch : v) o += ch == '\\' ? std::string("\\\\") : std::string(1, ch);
    return o;
  };
  const std::string text = "Windows Registry Editor Version 5.00\r\n\r\n"
                           "[HKEY_LOCAL_MACHINE\\SOFTWARE\\Blizzard Entertainment\\Starcraft]\r\n"
                           "\"InstallPath\"=\"" + esc(dir) + "\"\r\n"
                           "\"Program\"=\"" + esc(joinPath(dir, "StarCraft.exe")) + "\"\r\n";
  {
    const std::wstring w = L"\xFEFF" + widen(text);
    FILE* f = nullptr;
    if (_wfopen_s(&f, widen(regPath).c_str(), L"wb") != 0 || !f) return false;
    std::fwrite(w.data(), sizeof(wchar_t), w.size(), f);
    std::fclose(f);
  }
  const std::wstring params = L"import \"" + widen(regPath) + L"\" /reg:32";
  SHELLEXECUTEINFOW sei{};
  sei.cbSize = sizeof(sei);
  sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
  sei.lpVerb = L"runas";
  sei.lpFile = L"reg.exe";
  sei.lpParameters = params.c_str();
  sei.nShow = SW_HIDE;
  ctx_.say("REG_RUNNING");
  if (!ShellExecuteExW(&sei) || !sei.hProcess) {
    const DWORD err = GetLastError();
    DeleteFileW(widen(regPath).c_str());
    log("reg import not started: " + winErrorText(err));
    ctx_.audio.error();
    ctx_.say("REG_FAILED", {winErrorText(err)});
    return false;
  }
  while (WaitForSingleObject(sei.hProcess, 100) == WAIT_TIMEOUT) in_.pump();
  DWORD code = 1;
  GetExitCodeProcess(sei.hProcess, &code);
  CloseHandle(sei.hProcess);
  DeleteFileW(widen(regPath).c_str());
  const bool ok = samePath(machineInstallPath(), dir);
  log("reg import exit code " + std::to_string(code) + "; machine-wide InstallPath now " +
      (ok ? "set" : "still not set"));
  if (!ok) {
    ctx_.audio.error();
    ctx_.say("REG_FAILED", {"exit code " + std::to_string(code)});
  }
  return ok;
}

void Installer::preparePatchTargets(const std::string& dir) {
  ctx_.say("INSTALL_PREPARING_PATCH");
  std::set<std::string> placed;
  // Brood War first, so its copies win; StarCraft fills in the rest.
  for (const char* archiveName : {"BroodWar.mpq", "StarCraft.mpq"}) {
    const std::string archive = joinPath(dir, archiveName);
    if (!fileExists(archive)) {
      log("Patch prep: " + archive + " not found");
      continue;
    }
    MpqArchive mpq;
    if (!mpq.open(archive)) {
      log("Patch prep: can't open " + archive);
      continue;
    }
    // Named files, plus each target tried in every folder the archive uses.
    std::vector<std::string> probes;
    std::set<std::string> folders(std::begin(kPrefixes), std::end(kPrefixes));
    for (const auto& n : mpq.list({})) {
      const size_t slash = n.find_last_of('\\');
      if (slash != std::string::npos && folders.size() < 200) folders.insert(n.substr(0, slash + 1));
    }
    for (const auto& f : folders)
      for (const char* t : kPatchTargets) probes.push_back(f + t);
    const auto names = mpq.list(probes);
    std::map<std::string, std::string> programs;
    bool identified = false;
    log("Patch prep: " + std::string(archiveName) + " has " + std::to_string(names.size()) + " named files and " +
        std::to_string(mpq.unnamed().size()) + " unnamed ones");

    for (const char* target : kPatchTargets) {
      const std::string want = toLower(target);
      if (placed.count(want)) continue;
      std::string match, how = "by name";
      for (const auto& n : names)
        if (toLower(baseName(n)) == want && (match.empty() || n.size() < match.size())) match = n;
      if (match.empty()) {
        if (!identified) {
          programs = identifyUnnamedPrograms(mpq, dir);
          identified = true;
          std::string list;
          for (const auto& [orig, pseudo] : programs) list += " " + orig + "=" + pseudo;
          log("Patch prep: unnamed programs in " + std::string(archiveName) + ":" + (list.empty() ? " none" : list));
        }
        // "battle.snp", or just "battle" if that is all the file says.
        const std::string stem = want.substr(0, want.find('.'));
        auto it = programs.find(want);
        if (it == programs.end()) it = programs.find(stem);
        if (it != programs.end()) {
          match = it->second;
          how = "identified from its version details";
        }
      }
      if (match.empty()) continue;
      const std::string dest = joinPath(dir, target);
      // Through a temporary name, so a failed copy can't leave half a file.
      const std::string tmp = dest + ".bctmp";
      if (mpq.extract(match, tmp, nullptr) &&
          MoveFileExW(widen(tmp).c_str(), widen(dest).c_str(), MOVEFILE_REPLACE_EXISTING)) {
        placed.insert(want);
        log("Patch prep: " + std::string(target) + " from " + archiveName + " (" + match + ", " + how + ", " +
            std::to_string(mpq.size(match)) + " bytes)");
      } else {
        DeleteFileW(widen(tmp).c_str());
        log("Patch prep: FAILED " + std::string(target) + " from " + archiveName);
      }
    }
  }
  for (const char* target : kPatchTargets)
    if (!placed.count(toLower(target)))
      log(std::string("Patch prep: ") + target +
          (fileExists(joinPath(dir, target)) ? " kept as it was (not found on the CDs)" : " is on neither CD"));
  for (const DeltaSource& d : kDeltaSources) {
    uint32_t crc = 0;
    int64_t size = 0;
    if (!fileCrc32(joinPath(dir, d.name), crc, size)) {
      log(std::string("Patch prep: can't read ") + d.name);
      continue;
    }
    log(std::string("Patch prep: ") + d.name + " is " + std::to_string(size) + " bytes, CRC-32 " + hex32(crc) +
        "; the patch's entry: " + std::to_string(d.size) + " bytes, CRC field " + hex32(d.crc) +
        (size == d.size && crc == d.crc ? " (match)" : ""));
  }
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
  // Only run a patcher that is known to be Blizzard's, or that Blizzard
  // signed, unless the player insists.
  const std::string hash = sha256File(patchPath);
  const bool knownFile = hash == kBw1161Sha256;
  const SignatureInfo sig = checkSignature(patchPath);
  log("Patch " + patchPath + " sha256 " + (hash.empty() ? "unreadable" : hash) + (knownFile ? " (known BW-1161)" : "") +
      ", signature status " + std::to_string(static_cast<int>(sig.status)) + " signer '" + sig.signer + "'");
  const bool blizzard = knownFile || (sig.status == SignatureInfo::Status::Valid &&
                                      toLower(sig.signer).find("blizzard") != std::string::npos);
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
  preparePatchTargets(dir);
  // Blizzard's updater finds loose game files through the machine-wide
  // InstallPath that a real install writes; BlindCraft only wrote the
  // per-user one.
  ensureMachineInstallPath(dir);
  addRevertSources(dir, patchPath);
  const bool ran = runPatcher(patchPath, dir);
  restoreRevertArchive(dir);
  if (!ran) return false;
  const ExeVersion v = starCraftVersions(dir);
  const std::string version = v.product;
  log("StarCraft.exe version after patch: file " + v.file + ", product " + v.product);
  if (!isBwapiVersion(v)) {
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
  // Blizzard's patch runs in two steps: the downloaded program checks the
  // game ("prepatch") and then starts BNUpdate.exe, which applies the
  // update to the files. Both must be left to finish. Afterwards BNUpdate
  // starts StarCraft, which BlindCraft closes again: it will start it
  // itself, with BWAPI. Their windows are read aloud as they appear.
  const uint64_t start = GetTickCount64();
  uint64_t quietSince = 0;
  bool sawUpdater = false;
  for (;;) {
    const std::vector<DWORD> updaters = programsNamed(L"BNUpdate.exe");  // may run from a temporary folder
    std::vector<DWORD> pids = programsInFolder(dir);
    pids.push_back(pi.dwProcessId);
    pids.insert(pids.end(), updaters.begin(), updaters.end());
    speakDialogs(pids);
    const int ended = endProgramsInFolder(dir, L"StarCraft.exe");
    if (ended) log("Closed StarCraft, which the patch started when it finished");
    const bool prepatchRunning = WaitForSingleObject(pi.hProcess, 0) == WAIT_TIMEOUT;
    const bool updaterRunning = !updaters.empty();
    if (updaterRunning && !sawUpdater) {
      sawUpdater = true;
      log("BNUpdate.exe is applying the patch");
    }
    if (prepatchRunning || updaterRunning) {
      quietSince = 0;
    } else if (!quietSince) {
      quietSince = GetTickCount64();
    } else if (GetTickCount64() - quietSince > 5000) {
      break;  // both done, and nothing new started for 5 seconds
    }
    if (GetTickCount64() - start > 20 * 60 * 1000) {
      ctx_.say("INSTALL_PATCH_TIMEOUT");
      break;
    }
    KeyEvent k;
    in_.poll(k, 500);  // keeps the console responsive; keys go to the patcher window anyway
  }
  endProgramsInFolder(dir, L"StarCraft.exe");
  // Blizzard's own logs say exactly what happened; keep them with ours.
  for (const char* name : {"prepatch.log", "BNUpdate.log", "bnupdate.log", "Patch.log"}) {
    const std::string path = joinPath(dir, name);
    std::ifstream in(pathFromUtf8(path), std::ios::binary);
    if (!in) continue;
    std::string text(16 * 1024, '\0');
    in.read(&text[0], static_cast<std::streamsize>(text.size()));
    text.resize(static_cast<size_t>(in.gcount()));
    log(std::string("----- ") + name + " -----\n" + text + "\n----- end of " + name + " -----");
  }
  if (!sawUpdater) log("BNUpdate.exe was not seen running; the prepatch step may have stopped early");
  DWORD code = 0;
  GetExitCodeProcess(pi.hProcess, &code);
  CloseHandle(pi.hProcess);
  log("Patcher exit code " + std::to_string(code));
  return true;
}

void Installer::speakDialogs(const std::vector<DWORD>& pids) {
  for (const auto& t : windowTextsOf(pids)) {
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
    // An existing bwapi.ini holds the player's game settings: keep it.
    if (std::string(name) == "bwapi.ini" && fileExists(dst)) continue;
    if (fileExists(src) && src != dst) {
      if (!CopyFileW(widen(src).c_str(), widen(dst).c_str(), FALSE)) ok = false;
    }
  }
  return ok && fileExists(joinPath(to, "BWAPI.dll"));
}

#ifndef LOAD_LIBRARY_SEARCH_SYSTEM32
#define LOAD_LIBRARY_SEARCH_SYSTEM32 0x00000800
#endif

namespace {
// What BWAPI.dll 4.4.0 imports beyond Windows itself (storm.dll comes with
// StarCraft). Windows 10 and 11 have the api-ms-win-crt parts built in.
const char* const kRuntimeDlls[] = {"msvcp140.dll", "vcruntime140.dll"};

// Microsoft's permanent link to the latest Visual C++ 2015-2022 x86 runtime.
const wchar_t kVcRedistUrl[] = L"https://aka.ms/vs/17/release/vc_redist.x86.exe";
constexpr int64_t kMaxVcRedistBytes = 64ll * 1024 * 1024;

// StarCraft finds a DLL in its own folder or in Windows' (32-bit) system
// folder. BlindCraft is 32-bit too, so its system folder is the same one.
bool runtimeDllPresent(const std::string& scDir, const char* name) {
  if (fileExists(joinPath(scDir, name))) return true;
  HMODULE m = LoadLibraryExW(widen(name).c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (!m) return false;
  FreeLibrary(m);
  return true;
}

std::vector<std::string> missingRuntimeDlls(const std::string& scDir) {
  std::vector<std::string> missing;
  for (const char* name : kRuntimeDlls)
    if (!runtimeDllPresent(scDir, name)) missing.push_back(name);
  return missing;
}

std::string joinNames(const std::vector<std::string>& names) {
  std::string out;
  for (const auto& n : names) out += (out.empty() ? "" : ", ") + n;
  return out;
}
}  // namespace

bool Installer::checkVersion(const std::string& scDir) {
  logPath_ = joinPath(exeDir(), "BlindCraft.log");
  restoreRevertArchive(scDir);  // in case a patch run was interrupted
  for (;;) {
    const ExeVersion v = starCraftVersions(scDir);
    log("StarCraft.exe in " + scDir + ": file version " + (v.file.empty() ? "unknown" : v.file) +
        ", product version " + (v.product.empty() ? "unknown" : v.product));
    if (isBwapiVersion(v)) return true;
    const std::string unknown = ctx_.t("VERSION_UNKNOWN");
    const int c = ask(ctx_.t("VERSION_QUESTION", {v.file.empty() ? unknown : v.file, v.product.empty() ? unknown : v.product}),
                      {ctx_.t("VERSION_PATCH"), ctx_.t("VERSION_START_ANYWAY"), ctx_.t("VERSION_EXIT")});
    if (c == 1) return true;
    if (c != 0) return false;
    const bool ok = patch(scDir);
    log(std::string("Re-patch: ") + (ok ? "done" : "failed or cancelled"));
  }
}

void Installer::logArchiveInventory(const std::string& scDir) {
  // Which of the game's archives hold the files StarCraft reads first, so a
  // "Data File Error" can be traced to the archive that lacks the file.
  static const char* const kArchives[] = {"StarDat.mpq", "BrooDat.mpq", "patch_rt.mpq", "StarCraft.mpq", "BroodWar.mpq"};
  static const char* const kProbes[] = {"font\\font.gid", "font\\font.clu", "font\\font8.fnt", "font\\font16.fnt",
                                        "font\\font16x.fnt", "rez\\gluCmpgn.bin", "arr\\units.dat", "glue\\title\\title.pcx",
                                        "tileset\\badlands.cv5", "unit\\terran\\marine.grp"};
  for (const char* name : kArchives) {
    const std::string path = joinPath(scDir, name);
    std::error_code ec;
    const auto size = fs::file_size(pathFromUtf8(path), ec);
    if (ec) {
      log(std::string("Archive ") + name + ": not there");
      continue;
    }
    MpqArchive mpq;
    if (!mpq.open(path)) {
      log(std::string("Archive ") + name + ": " + std::to_string(size) + " bytes, can't be opened");
      continue;
    }
    std::string has;
    for (const char* probe : kProbes)
      if (mpq.has(probe)) has += std::string(has.empty() ? "" : ", ") + probe;
    log(std::string("Archive ") + name + ": " + std::to_string(size) + " bytes, " +
        std::to_string(mpq.list({}).size()) + " named and " + std::to_string(mpq.unnamed().size()) +
        " unnamed files; has " + (has.empty() ? std::string("none of the checked files") : has));
  }
}

namespace {
// Fonts StarCraft 1.16.1 loads from its archives right after opening them
// (gamedata.cpp/grid.cpp: "font\%s.gid"; font.cpp: "font\%s.fnt" for
// font8..font16x), without a language tag. The rest are added when found.
const char* const kFontsRequired[] = {"font8.fnt", "font10.fnt", "font14.fnt", "font16.fnt", "font16x.fnt"};
const char* const kFontsOptional[] = {"font12.fnt", "font32.fnt", "font50.fnt"};
// Where the CDs keep them: the game's own names, the installer's "files\"
// copies, and the setup program's copies.
const char* const kFontFolders[] = {"font\\", "files\\font\\", "setupdat\\font\\"};
// Data archives that may be stored inside the CD archives.
const char* const kInnerArchives[] = {"files\\StarDat.mpq", "files\\BrooDat.mpq", "files\\patch_rt.mpq",
                                      "StarDat.mpq",        "BrooDat.mpq",        "patch_rt.mpq"};
const char kFontArchive[] = "patch_rt.mpq";

std::string localeList(const std::vector<unsigned>& l) {
  std::string out;
  for (unsigned v : l) {
    char b[16];
    std::snprintf(b, sizeof b, "%s%04x", out.empty() ? "" : " ", v);
    out += b;
  }
  return out;
}
}  // namespace

// StarCraft stops with "Data File Error ... font\font.gid" when no archive
// holds its fonts untagged. Look for them on the CD archives, under the
// names the CDs use, and in the data archives stored inside them, and add
// what's missing to patch_rt.mpq under the names StarCraft asks for.
void Installer::repairMissingFonts(const std::string& scDir) {
  std::vector<std::string> wanted;  // bare file names, e.g. "font8.fnt"
  bool requiredMissing = false;
  {
    std::vector<std::unique_ptr<MpqArchive>> installed;
    for (const char* a : {"StarDat.mpq", "BrooDat.mpq", "patch_rt.mpq"}) {
      auto m = std::make_unique<MpqArchive>();
      if (m->open(joinPath(scDir, a))) installed.push_back(std::move(m));
    }
    auto check = [&](const char* f, bool required) {
      bool neutral = false;
      for (const auto& m : installed) {
        const auto l = m->locales(std::string("font\\") + f);
        if (std::find(l.begin(), l.end(), 0u) != l.end()) neutral = true;
      }
      if (!neutral) {
        wanted.push_back(f);
        if (required) {
          requiredMissing = true;
          log(std::string("Fonts: font\\") + f + " missing from the game archives");
        }
      }
    };
    for (const char* f : kFontsRequired) check(f, true);
    for (const char* f : kFontsOptional) check(f, false);
  }
  if (!requiredMissing) return;

  const std::string temp = joinPath(scDir, "bc-fonts.tmp");
  std::error_code ec;
  fs::create_directories(pathFromUtf8(temp), ec);
  std::vector<std::pair<std::string, std::string>> add;
  auto tryArchive = [&](const MpqArchive& m, const std::string& label) {
    for (auto it = wanted.begin(); it != wanted.end();) {
      bool taken = false;
      for (const char* folder : kFontFolders) {
        const std::string name = std::string(folder) + *it;
        const auto l = m.locales(name);
        if (l.empty()) continue;
        const unsigned pick = std::find(l.begin(), l.end(), 0u) != l.end()       ? 0u
                              : std::find(l.begin(), l.end(), 0x409u) != l.end() ? 0x409u
                                                                                 : l.front();
        const std::string out = joinPath(temp, std::to_string(add.size()) + ".bin");
        if (m.extractLocale(name, pick, out)) {
          log("Fonts: font\\" + *it + " from " + label + " (" + name + ", tags " + localeList(l) + ", " +
              std::to_string(m.size(name)) + " bytes)");
          add.push_back({out, "font\\" + *it});
          taken = true;
          break;
        }
      }
      it = taken ? wanted.erase(it) : it + 1;
    }
  };
  for (const char* a : {"patch_rt.mpq", "BrooDat.mpq", "StarDat.mpq"}) {  // tagged copies
    MpqArchive m;
    if (!wanted.empty() && m.open(joinPath(scDir, a))) tryArchive(m, a);
  }
  for (const char* cd : {"BroodWar.mpq", "StarCraft.mpq"}) {
    MpqArchive m;
    if (wanted.empty() || !m.open(joinPath(scDir, cd))) continue;
    tryArchive(m, cd);
    for (const char* innerName : kInnerArchives) {
      if (wanted.empty()) break;
      if (!m.has(innerName)) continue;
      log(std::string("Fonts: ") + cd + " holds " + innerName + " (" + std::to_string(m.size(innerName)) + " bytes)");
      const std::string inner = joinPath(temp, "inner.mpq");
      if (!m.extract(innerName, inner, nullptr)) continue;
      MpqArchive sub;
      if (sub.open(inner)) {
        tryArchive(sub, std::string(cd) + " > " + innerName);
        sub.close();
      }
      DeleteFileW(widen(inner).c_str());
    }
  }
  for (const auto& f : wanted) log("Fonts: font\\" + f + " not found on either CD");

  if (!add.empty()) {
    const std::string archive = joinPath(scDir, kFontArchive);
    const std::string backup = archive + ".before-fonts";
    if (!fileExists(backup)) CopyFileW(widen(archive).c_str(), widen(backup).c_str(), TRUE);
    SetFileAttributesW(widen(archive).c_str(), FILE_ATTRIBUTE_NORMAL);
    std::string error;
    if (addFilesToArchive(archive, add, error)) {
      log("Fonts: added " + std::to_string(add.size()) + " files to " + kFontArchive + " (original kept as " +
          backup + ")");
      ctx_.say("FONTS_ADDED", {arg(static_cast<int>(add.size()))});
    } else {
      log("Fonts: " + error);
    }
  }
  for (const auto& entry : add) DeleteFileW(widen(entry.first).c_str());
  fs::remove_all(pathFromUtf8(temp), ec);
}

// StarCraft 1.16.1 loads arr\mapdata.dat at start through a table that
// wants exactly 65 entries of 4 bytes (init.cpp, descriptor at 0x512ba0);
// any other size stops it with "Data File Error ... the command length is
// incorrect". At that point only StarDat.mpq and patch_rt.mpq are open
// (BrooDat.mpq comes later), and StarDat.mpq from the StarCraft CD holds
// the shorter original list. Brood War's copy goes into patch_rt.mpq.
void Installer::repairStartupData(const std::string& scDir) {
  struct Fixed {
    const char* name;
    int64_t size;
  };
  // size -1: no fixed size, but it must match the .dat, so take Brood War's.
  static const Fixed kFixed[] = {{"arr\\mapdata.dat", 65 * 4}, {"arr\\mapdata.tbl", -1}};
  const std::string patchRt = joinPath(scDir, "patch_rt.mpq");
  std::vector<std::pair<std::string, std::string>> add;
  std::error_code ec;
  const std::string temp = joinPath(scDir, "bc-data.tmp");
  for (const Fixed& f : kFixed) {
    // What StarCraft would get at start: patch_rt.mpq first, then StarDat.mpq.
    int64_t seen = -1;
    std::string sizes;
    for (const char* a : {"patch_rt.mpq", "StarDat.mpq", "BrooDat.mpq"}) {
      MpqArchive m;
      if (!m.open(joinPath(scDir, a)) || !m.has(f.name)) {
        sizes += std::string(" ") + a + "=none";
        continue;
      }
      const int64_t size = m.size(f.name);
      sizes += std::string(" ") + a + "=" + std::to_string(size);
      if (seen < 0 && std::string(a) != "BrooDat.mpq") seen = size;
    }
    log(std::string("Startup data: ") + f.name + " sizes:" + sizes + "; StarCraft needs " + std::to_string(f.size));
    bool inPatchRt = false;
    {
      MpqArchive m;
      inPatchRt = m.open(patchRt) && m.has(f.name);
    }
    if (f.size >= 0 ? seen == f.size : inPatchRt) continue;
    bool found = false;
    for (const char* a : {"BrooDat.mpq", "StarDat.mpq"}) {
      MpqArchive m;
      if (!m.open(joinPath(scDir, a)) || !m.has(f.name) || (f.size >= 0 && m.size(f.name) != f.size)) continue;
      if (f.size < 0 && std::string(a) != "BrooDat.mpq") continue;
      fs::create_directories(pathFromUtf8(temp), ec);
      const std::string out = joinPath(temp, std::to_string(add.size()) + ".bin");
      if (m.extract(f.name, out, nullptr)) {
        log(std::string("Startup data: adding ") + f.name + " from " + a + " to patch_rt.mpq");
        add.push_back({out, f.name});
        found = true;
        break;
      }
    }
    if (!found) log(std::string("Startup data: no suitable ") + f.name + " in BrooDat.mpq or StarDat.mpq");
  }
  if (!add.empty()) {
    const std::string backup = patchRt + ".before-data";
    if (!fileExists(backup)) CopyFileW(widen(patchRt).c_str(), widen(backup).c_str(), TRUE);
    SetFileAttributesW(widen(patchRt).c_str(), FILE_ATTRIBUTE_NORMAL);
    std::string error;
    if (addFilesToArchive(patchRt, add, error)) {
      log("Startup data: added " + std::to_string(add.size()) + " files to patch_rt.mpq");
      ctx_.say("DATA_ADDED", {arg(static_cast<int>(add.size()))});
    } else {
      log("Startup data: " + error);
    }
  }
  for (const auto& entry : add) DeleteFileW(widen(entry.first).c_str());
  fs::remove_all(pathFromUtf8(temp), ec);
}

// Blizzard's CD installer stores the CD key (font\font.gid), the owner's
// name (font\font.clh) and, for Brood War, a marker encrypted with the key
// (font\font.ccd) in the game's data. StarCraft 1.16.1 won't start without
// the first two, and only opens BrooDat.mpq, i.e. runs as Brood War, when
// the marker decrypts with the key (fcn 0x4d9d60). BlindCraft writes them
// from the player's own CD key into patch_rt.mpq, which StarCraft reads
// first. The key is kept nowhere else and never logged.
bool Installer::ensureKeyFiles(const std::string& scDir) {
  namespace sk = starkey;
  auto readFile = [&](const char* name, sk::Bytes& out) {
    for (const char* a : {"patch_rt.mpq", "StarDat.mpq"}) {  // what StarCraft would get
      MpqArchive m;
      std::string data;
      if (m.open(joinPath(scDir, a)) && m.has(name) && m.read(name, 64 * 1024, data)) {
        out.assign(data.begin(), data.end());
        return true;
      }
    }
    return false;
  };
  sk::Bytes gid, clh, ccd;
  const bool haveGid = readFile("font\\font.gid", gid), haveClh = readFile("font\\font.clh", clh),
             haveCcd = readFile("font\\font.ccd", ccd);
  const bool gidOk = haveGid && sk::readGid(gid).has_value();
  const bool clhOk = haveClh && sk::decrypt(sk::fileKey(), clh).has_value();
  const bool ccdOk = gidOk && haveCcd && sk::ccdMatches(gid, ccd);
  log(std::string("CD key files: font.gid ") + (gidOk ? "valid" : haveGid ? "not valid" : "missing") +
      ", font.clh " + (clhOk ? "valid" : haveClh ? "not valid" : "missing") + ", Brood War marker " +
      (ccdOk ? "valid" : haveCcd ? "not valid" : "missing"));
  if (gidOk && clhOk && ccdOk) return true;
  // Some copies of the game keep other key files that StarCraft accepts all
  // the same. Where it has run as Brood War there is nothing to ask about.
  if (toLower(ctx_.config.getString("brood_war_works", "")) == toLower(scDir)) {
    log("CD key files: StarCraft has run as Brood War from this folder, so they are left alone");
    return true;
  }

  std::string cdKey;
  for (;;) {
    const int c = ask(ctx_.t("CDKEY_QUESTION"), {ctx_.t("CDKEY_TYPE"), ctx_.t("CDKEY_SKIP")});
    if (c != 0) {
      log("CD key files: skipped by the player");
      ctx_.say("CDKEY_SKIPPED");
      return false;
    }
    std::string typed;
    if (!askLine(ctx_.t("CDKEY_PROMPT"), typed)) continue;
    cdKey = sk::normalizeCdKey(typed);
    if (cdKey.empty()) {
      ctx_.audio.error();
      ctx_.say("CDKEY_BAD_FORMAT");
      continue;
    }
    if (!sk::cdKeyChecksumOk(cdKey) &&
        ask(ctx_.t("CDKEY_CHECKSUM"), {ctx_.t("CDKEY_RETYPE"), ctx_.t("CDKEY_USE_ANYWAY")}) == 0)
      continue;
    break;
  }
  wchar_t name[256] = {};
  DWORD len = 256;
  std::string owner = GetUserNameW(name, &len) ? narrow(name) : std::string();
  if (owner.empty()) owner = "BlindCraft player";

  const std::string temp = joinPath(scDir, "bc-keys.tmp");
  std::error_code ec;
  fs::create_directories(pathFromUtf8(temp), ec);
  std::vector<std::pair<std::string, std::string>> add;
  const std::pair<const char*, sk::Bytes> files[] = {
      {"font\\font.gid", sk::makeGid(cdKey)}, {"font\\font.clh", sk::makeClh(owner)}, {"font\\font.ccd", sk::makeCcd(cdKey)}};
  bool written = true;
  for (const auto& [archived, bytes] : files) {
    const std::string out = joinPath(temp, std::to_string(add.size()) + ".bin");
    FILE* f = nullptr;
    if (_wfopen_s(&f, widen(out).c_str(), L"wb") != 0 || !f) {
      written = false;
      break;
    }
    written = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size() && written;
    std::fclose(f);
    add.push_back({out, archived});
  }
  std::string error;
  const std::string patchRt = joinPath(scDir, "patch_rt.mpq");
  const std::string backup = patchRt + ".before-keys";
  if (written && !fileExists(backup)) CopyFileW(widen(patchRt).c_str(), widen(backup).c_str(), TRUE);
  SetFileAttributesW(widen(patchRt).c_str(), FILE_ATTRIBUTE_NORMAL);
  const bool ok = written && addFilesToArchive(patchRt, add, error);
  for (const auto& entry : add) DeleteFileW(widen(entry.first).c_str());
  fs::remove_all(pathFromUtf8(temp), ec);
  SecureZeroMemory(&cdKey[0], cdKey.size());
  if (!ok) {
    log("CD key files: could not write them: " + (error.empty() ? std::string("temporary file") : error));
    ctx_.audio.error();
    ctx_.say("CDKEY_WRITE_FAILED");
    return false;
  }
  log("CD key files: written to patch_rt.mpq (original kept as " + backup + ")");
  ctx_.say("CDKEY_DONE");
  return true;
}

bool Installer::prepareLaunch(const std::string& scDir) {
  logPath_ = joinPath(exeDir(), "BlindCraft.log");
  logArchiveInventory(scDir);
  repairMissingFonts(scDir);
  ensureKeyFiles(scDir);
  repairStartupData(scDir);

  // With a multi-byte Windows code page (most often Windows 11's "Beta: Use
  // Unicode UTF-8 for worldwide language support"), StarCraft looks for
  // font\font.gid, which only Asian-language versions have, and stops with a
  // "Data File Error". Wine has no such setting, so this is Windows only.
  CPINFO cp{};
  GetCPInfo(CP_ACP, &cp);
  if (!isWine() && (GetACP() == CP_UTF8 || cp.MaxCharSize > 1)) {
    log("Windows code page " + std::to_string(GetACP()) + " is multi-byte; StarCraft will look for font\\font.gid");
    const bool utf8 = GetACP() == CP_UTF8;
    const int c = ask(ctx_.t(utf8 ? "CODEPAGE_UTF8" : "CODEPAGE_MULTIBYTE", {std::to_string(GetACP())}),
                      {ctx_.t("CODEPAGE_START_ANYWAY"), ctx_.t("CODEPAGE_STOP")});
    if (c != 0) return false;
  }
  const std::string dll = joinPath(joinPath(scDir, "bwapi-data"), "BWAPI.dll");
  if (!fileExists(dll)) {
    const std::string bundled = joinPath(joinPath(exeDir(), "bwapi-data"), "BWAPI.dll");
    const bool copied = installBwapi(scDir);
    log("BWAPI.dll missing from " + dll + "; copy from " + bundled + (copied ? ": done" : ": failed"));
    if (!copied) {
      ctx_.audio.error();
      ctx_.say("ERR_NO_BWAPI_COPY", {dll, bundled});
      return false;
    }
    ctx_.say("LAUNCH_BWAPI_COPIED");
  }

  std::vector<std::string> missing = missingRuntimeDlls(scDir);
  if (missing.empty()) return true;
  log("Missing Visual C++ runtime files: " + joinNames(missing));
  for (;;) {
    const int c = ask(ctx_.t("VC_QUESTION", {joinNames(missing)}),
                      {ctx_.t("VC_INSTALL"), ctx_.t("VC_LOOK_AGAIN"), ctx_.t("VC_STOP")});
    if (c == 0) installVcRuntime();
    else if (c != 1) return false;
    missing = missingRuntimeDlls(scDir);
    log("After check: " + (missing.empty() ? std::string("runtime present") : "still missing " + joinNames(missing)));
    if (missing.empty()) {
      ctx_.say("VC_READY");
      return true;
    }
    ctx_.audio.error();
    ctx_.say("VC_STILL_MISSING", {joinNames(missing)});
  }
}

bool Installer::installVcRuntime() {
  wchar_t tmp[MAX_PATH + 1] = {};
  const DWORD n = GetTempPathW(MAX_PATH, tmp);
  const std::string dir = joinPath(n ? narrow(std::wstring(tmp, n)) : exeDir(), "BlindCraft");
  std::error_code ec;
  fs::create_directories(pathFromUtf8(dir), ec);
  const std::string path = joinPath(dir, "vc_redist.x86.exe");

  ctx_.say("VC_DOWNLOADING");
  uint64_t lastSpoken = GetTickCount64();
  const DownloadResult r = downloadFile(kVcRedistUrl, path, kMaxVcRedistBytes, [&](int64_t got, int64_t total) {
    if (total > 0 && GetTickCount64() - lastSpoken > 5000) {
      lastSpoken = GetTickCount64();
      ctx_.say("INSTALL_PERCENT", {arg(static_cast<int>(got * 100 / total))}, false);
    }
  });
  log("Download " + narrow(kVcRedistUrl) + ": " + (r.ok ? "ok" : r.error));
  if (!r.ok) {
    ctx_.audio.error();
    ctx_.say("VC_DOWNLOAD_FAILED", {logPath_});
    return false;
  }
  // Microsoft signs every copy; refuse anything else outright.
  const SignatureInfo sig = checkSignature(path);
  log("vc_redist signature status " + std::to_string(static_cast<int>(sig.status)) + " signer '" + sig.signer + "'");
  if (sig.status != SignatureInfo::Status::Valid || toLower(sig.signer).find("microsoft") == std::string::npos) {
    DeleteFileW(widen(path).c_str());
    ctx_.audio.error();
    ctx_.say("VC_SIG_REFUSED");
    return false;
  }

  ctx_.say("VC_RUNNING");
  const std::wstring wPath = widen(path);
  SHELLEXECUTEINFOW sei{};
  sei.cbSize = sizeof(sei);
  sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
  sei.lpVerb = L"open";  // its manifest asks Windows for administrator rights
  sei.lpFile = wPath.c_str();
  sei.lpParameters = L"/install /quiet /norestart";
  sei.nShow = SW_HIDE;
  if (!ShellExecuteExW(&sei) || !sei.hProcess) {
    const DWORD err = GetLastError();
    log("Starting vc_redist failed: " + winErrorText(err));
    DeleteFileW(wPath.c_str());
    ctx_.audio.error();
    ctx_.say(err == ERROR_CANCELLED ? "VC_DECLINED" : "VC_FAILED", {winErrorText(err)});
    return false;
  }
  while (WaitForSingleObject(sei.hProcess, 100) == WAIT_TIMEOUT) in_.pump();
  DWORD code = 1;
  GetExitCodeProcess(sei.hProcess, &code);
  CloseHandle(sei.hProcess);
  DeleteFileW(wPath.c_str());
  log("vc_redist exit code " + std::to_string(code));
  // 0 done, 1638 a newer version is already there, 3010/1641 restart needed.
  if (code == 0 || code == 1638) return true;
  if (code == 3010 || code == 1641) {
    ctx_.say("VC_RESTART");
    return true;
  }
  ctx_.audio.error();
  ctx_.say("VC_FAILED", {"exit code " + std::to_string(code)});
  return false;
}

} // namespace bc
