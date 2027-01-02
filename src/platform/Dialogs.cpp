// SPDX-License-Identifier: MIT
#include "Dialogs.h"

#include <algorithm>
#include <cstddef>
#include <cstring>

namespace bc {

namespace {

// Addresses in StarCraft.exe 1.16.1, from BWAPI's Offsets.h. The program has
// no relocations, so it always loads at the same place.
constexpr uint32_t kDialogList = 0x006D5E34;
constexpr uint32_t kGameMode = 0x00596904;
constexpr uint32_t kGluesMode = 0x006D11BC;
constexpr uint32_t kScreenText = 0x00640B60;      // lines of 218 bytes
constexpr uint32_t kScreenTextNext = 0x00640B58;
constexpr size_t kScreenLineSize = 218;
// Not in BWAPI; from the code behind the "Set Mission Objectives" trigger
// (fcn.004c51b0) and "Display Text Message" (fcn.004c5770).
constexpr uint32_t kObjectives = 0x0058D6C4;      // string number for each of 8 players
constexpr uint32_t kLocalPlayer = 0x00512684;
constexpr uint32_t kMapStrings = 0x005993D4;      // the map's string table
// StarCraft 1.16.1 "Send Message Type" global (EUDDB EPD 264056 / 0x0068C144,
// 4-byte uint32_t): 0 while the in-game chat input box is closed, non-zero
// (All / Allies / Individual) while the player's chat input line is open.
constexpr uint32_t kChatMode = 0x0068C144;

constexpr size_t kMaxDialogs = 64, kMaxControls = 256, kMaxText = 4096;

constexpr uint32_t kHotkeyIsVirtual = 0x100, kHotkey = 0x200;

#pragma pack(push, 1)
struct RawRect {
  int16_t left, top, right, bottom;
};
// The part every dialog and control shares, then a union by type.
struct RawDialog {
  uint32_t next;        // 0x00
  RawRect rect;         // 0x04
  uint8_t bitmap[8];    // 0x0C
  uint32_t text;        // 0x14
  uint32_t flags;       // 0x18
  uint32_t unknown1C;   // 0x1C
  int16_t index;        // 0x20
  uint16_t type;        // 0x22
  uint16_t user;        // 0x24
  int32_t userLong;     // 0x26
  uint32_t interact;    // 0x2A
  uint32_t update;      // 0x2E
  union {               // 0x32
    struct {
      uint8_t unknown[0x10];
      uint32_t firstChild;  // 0x42
    } dialog;
    struct {
      uint32_t parent;
      RawRect response;  // 0x36
    } button;
    struct {
      uint32_t parent;
      uint8_t enabled;  // 0x36
    } option;
    struct {
      uint32_t parent;
      uint32_t scrollBar;  // 0x36
      uint32_t strings;    // 0x3A
      uint32_t flags;      // 0x3E
      uint32_t data;       // 0x42
      uint8_t count;       // 0x46
      uint8_t unknown47;
      uint8_t current;     // 0x48
      uint8_t spacing;     // 0x49
      uint8_t perPage;     // 0x4A
      uint8_t unknown4B;
      uint8_t direction;   // 0x4C
      uint8_t offset;      // 0x4D
      uint8_t selected;    // 0x4E
    } list;
    uint8_t all[0x24];
  };
};
#pragma pack(pop)
static_assert(sizeof(RawDialog) == 0x56, "must match StarCraft's layout");
// BWAPI 4.4.0 BW/Dialog.h: _dlg::pFirstChild and _list::bCurrStr / bDirection.
static_assert(offsetof(RawDialog, dialog.firstChild) == 0x42);
static_assert(offsetof(RawDialog, list.current) == 0x48);
static_assert(offsetof(RawDialog, list.direction) == 0x4C);

bool isText(uint16_t type) { return type >= 9 && type <= 11; }

}  // namespace

std::string cleanGameText(const std::string& raw) {
  std::string plain;
  for (char ch : raw) {
    const unsigned char c = static_cast<unsigned char>(ch);
    if (c == '\n' || c == '\r') {
      if (!plain.empty() && plain.back() != '\n') plain.push_back('\n');
    } else if (c >= 0x20 && c != 0x7F) {
      plain.push_back(ch);
    }
  }
  if (plain.empty()) return plain;
  // StarCraft's text is in the Western code page whatever Windows uses.
  const int n = MultiByteToWideChar(1252, 0, plain.data(), static_cast<int>(plain.size()), nullptr, 0);
  if (n <= 0) return {};
  std::wstring wide(static_cast<size_t>(n), L'\0');
  MultiByteToWideChar(1252, 0, plain.data(), static_cast<int>(plain.size()), &wide[0], n);
  std::string out = narrow(wide);
  const size_t from = out.find_first_not_of(" \n");
  if (from == std::string::npos) return {};
  return out.substr(from, out.find_last_not_of(" \n") - from + 1);
}

bool StarCraftMemory::attach(HWND window, HANDLE started) {
  DWORD pid = 0;
  if (window) GetWindowThreadProcessId(window, &pid);
  if (pid == 0) {
    close();
    return false;
  }
  if (process_ && pid == pid_) return true;
  close();
  if (started && GetProcessId(started) == pid)
    DuplicateHandle(GetCurrentProcess(), started, GetCurrentProcess(), &process_, PROCESS_VM_READ, FALSE, 0);
  if (!process_) process_ = OpenProcess(PROCESS_VM_READ, FALSE, pid);
  pid_ = process_ ? pid : 0;
  return process_ != nullptr;
}

void StarCraftMemory::close() {
  if (process_) CloseHandle(process_);
  process_ = nullptr;
  pid_ = 0;
}

bool StarCraftMemory::read(uint32_t address, void* out, size_t size) const {
  if (!process_ || !address) return false;
  SIZE_T got = 0;
  return ReadProcessMemory(process_, reinterpret_cast<const void*>(static_cast<uintptr_t>(address)), out, size,
                           &got) && got == size;
}

std::string StarCraftMemory::readText(uint32_t address, size_t limit) const {
  std::string out;
  char buf[64];
  // In small steps that stop at page borders, so text at the end of a memory
  // block can still be read.
  while (address && out.size() < limit) {
    const size_t step = std::min<size_t>(sizeof(buf), 0x1000 - (address & 0xFFF));
    if (!read(address, buf, step)) break;
    const void* end = std::memchr(buf, 0, step);
    if (end) {
      out.append(buf, static_cast<size_t>(static_cast<const char*>(end) - buf));
      break;
    }
    out.append(buf, step);
    address += static_cast<uint32_t>(step);
  }
  return out;
}

GameMode StarCraftMemory::mode() const {
  uint16_t v = 0;
  return read(kGameMode, &v, sizeof(v)) ? static_cast<GameMode>(v) : GameMode::Unknown;
}

Screen StarCraftMemory::screen() const {
  uint32_t v = 0;
  return read(kGluesMode, &v, sizeof(v)) ? static_cast<Screen>(v) : Screen::Unknown;
}

namespace {

MenuLayout::Rect toLayoutRect(const RECT& r) {
  // BWAPI's native rect ends at left + width - 1, top + height - 1.
  return {static_cast<int>(r.left), static_cast<int>(r.top),
          static_cast<int>(r.right) + 1, static_cast<int>(r.bottom) + 1};
}

}  // namespace

MenuLayout::Rect DialogControl::layoutRect() const { return toLayoutRect(rect); }

MenuLayout::Rect DialogControl::hotLayoutRect() const { return toLayoutRect(hot); }

MenuLayout::Rect GameDialog::layoutRect() const { return toLayoutRect(rect); }

bool StarCraftMemory::readControl(uint32_t address, const RECT& parent, DialogControl& out, uint32_t& next) const {
  RawDialog raw{};
  if (!read(address, &raw, sizeof(raw)) || raw.type > 14) return false;
  next = raw.next;
  out.address = address;
  out.type = static_cast<DialogControl::Type>(raw.type);
  out.index = raw.index;
  out.flags = raw.flags;
  out.rect = {parent.left + raw.rect.left, parent.top + raw.rect.top, parent.left + raw.rect.right,
              parent.top + raw.rect.bottom};
  std::string text = readText(raw.text, kMaxText);
  // A button's hotkey is stored in front of its text.
  if ((raw.flags & (kHotkey | kHotkeyIsVirtual)) && !isText(raw.type) && !text.empty()) text.erase(0, 1);
  out.text = cleanGameText(text);
  out.hot = out.rect;
  if (out.isButton()) {
    const RawRect& r = raw.button.response;  // in the dialog, like the rect
    const RECT hot{parent.left + r.left, parent.top + r.top, parent.left + r.right, parent.top + r.bottom};
    if (r.right > r.left && r.bottom > r.top && hot.left >= 0 && hot.top >= 0 &&
        hot.right <= MenuLayout::kWidth && hot.bottom <= MenuLayout::kHeight)
      out.hot = hot;
  }
  if (out.isOption()) out.checked = raw.option.enabled != 0;
  if (out.hasEntries()) {
    std::vector<uint32_t> strings(raw.list.count);
    out.entriesReadable = strings.empty() || read(raw.list.strings, strings.data(), strings.size() * sizeof(uint32_t));
    if (out.entriesReadable)
      for (uint32_t s : strings) out.entries.push_back(cleanGameText(readText(s, 256)));
    out.selected = raw.list.selected < out.entries.size() ? raw.list.selected : -1;
    if (out.isCombo()) {
      out.current = raw.list.current < out.entries.size() ? raw.list.current : -1;
      out.direction = raw.list.direction;
      out.firstShown = raw.list.offset;
      out.rowHeight = raw.list.spacing;
      out.rowsShown = raw.list.perPage;
    }
  }
  return true;
}

std::vector<GameDialog> StarCraftMemory::dialogs(const std::function<bool(const GameDialog&)>& want) const {
  std::vector<GameDialog> out;
  uint32_t address = 0;
  if (!read(kDialogList, &address, sizeof(address))) return out;
  for (size_t seen = 0; address && seen < kMaxDialogs; ++seen) {
    RawDialog raw{};
    if (!read(address, &raw, sizeof(raw))) break;
    GameDialog d;
    if (raw.type != 0) {
      address = raw.next;
      continue;
    }
    d.address = address;
    d.name = cleanGameText(readText(raw.text, 64));
    d.flags = raw.flags;
    d.rect = {raw.rect.left, raw.rect.top, raw.rect.right, raw.rect.bottom};
    address = raw.next;
    if (want && !want(d)) continue;
    uint32_t child = raw.dialog.firstChild;
    while (child && d.controls.size() < kMaxControls) {
      DialogControl c;
      uint32_t next = 0;
      if (!readControl(child, d.rect, c, next)) break;
      d.controls.push_back(std::move(c));
      child = next;
    }
    out.push_back(std::move(d));
  }
  return out;
}

std::string StarCraftMemory::objectives() const {
  uint32_t player = 0, id = 0, table = 0;
  uint16_t count = 0, offset = 0;
  if (!read(kLocalPlayer, &player, sizeof(player)) || player > 7) return {};
  if (!read(kObjectives + player * 4, &id, sizeof(id)) || id == 0) return {};
  if (!read(kMapStrings, &table, sizeof(table)) || !read(table, &count, sizeof(count)) || id > count) return {};
  if (!read(table + id * 2, &offset, sizeof(offset))) return {};
  return cleanGameText(readText(table + offset, kMaxText));
}

bool StarCraftMemory::screenLines(std::vector<std::string>& lines, int& next) const {
  char raw[kScreenLines * kScreenLineSize];
  uint8_t at = 0;
  if (!read(kScreenText, raw, sizeof(raw)) || !read(kScreenTextNext, &at, sizeof(at))) return false;
  next = at < kScreenLines ? at : 0;
  lines.clear();
  for (int i = 0; i < kScreenLines; ++i) {
    const char* line = raw + static_cast<size_t>(i) * kScreenLineSize;
    const void* end = std::memchr(line, 0, kScreenLineSize);
    lines.push_back(cleanGameText(
        std::string(line, end ? static_cast<size_t>(static_cast<const char*>(end) - line) : kScreenLineSize)));
  }
  return true;
}

std::optional<bool> StarCraftMemory::chatOpen() const {
  uint32_t mode = 0;
  if (!read(kChatMode, &mode, sizeof(mode))) return std::nullopt;
  return mode != 0;
}

} // namespace bc
