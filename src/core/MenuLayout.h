// BlindCraft - single source of truth for StarCraft 1.16.1 native menu schemas
// and 640x480 logical control geometry.
// SPDX-License-Identifier: MIT
//
// Consolidates StarCraft 1.16.1's GameMode and Screen enums, known dialog names,
// rez\*.bin control indices, screen classification helpers, contextual label
// rules, and logical 640x480 row calculations in one portable core module (zero
// Windows or BWAPI headers).
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bc {

// gwGameMode: what StarCraft 1.16.1 as a whole is currently doing.
enum class GameMode : int { Intro = 0, Run = 3, Menus = 4, Cinematic = 10, Unknown = -1 };

// glGluesMode: which native StarCraft 1.16.1 menu screen is active.
enum class Screen : int {
  MainMenu = 0,
  Connect = 2,
  Lobby = 3,
  BattleNet = 4,
  Login = 5,
  Campaign = 6,
  BriefingTerran = 7,
  BriefingZerg = 8,
  BriefingProtoss = 9,
  GameList = 10,
  Create = 11,
  CreateMulti = 12,
  Load = 13,
  ScoreFirst = 14,
  ScoreLast = 19,
  ExpansionCampaign = 22,
  Unknown = -1
};

namespace MenuLayout {

// StarCraft's logical canvas, independent of the window's scaled size.
inline constexpr int kWidth = 640, kHeight = 480;

// StarCraft 1.16.1 dialog control flags used by native UI readers.
inline constexpr uint32_t kFlagCancelButton = 0x40;
inline constexpr uint32_t kFlagDefaultButton = 0x80000;

// StarCraft 1.16.1 dialog names and control indices from rez\*.bin.
inline constexpr const char* kMainMenu = "MainMenu";
inline constexpr int kMainSinglePlayer = 3;

inline constexpr const char* kGameTypeDialog = "Delete";  // "Original or Expansion"
inline constexpr int kTypeOriginal = 6;
inline constexpr int kTypeExpansion = 7;

inline constexpr const char* kLogin = "Login";
inline constexpr int kLoginOk = 4;

// Verified in rez\gluChat.bin (the lobby of an already-created game).
inline constexpr const char* kLobby = "Chat";
inline constexpr int kLobbyEdit = 10;
inline constexpr int kLobbyHistory = 11;

inline constexpr const char* kRaces = "RaceSelection";
inline constexpr int kCampaignCount = 6;

inline constexpr const char* kScore = "End";
inline constexpr int kScoreColumns[4] = {10, 11, 12, 8};  // table headings
inline constexpr int kScoreFirstRow = 14;
inline constexpr int kScoreRowStep = 6;
inline constexpr int kScoreRows = 8;  // player name + one number per column

inline constexpr const char* kCreateDialog = "Create";
inline constexpr const char* kCreateMultiDialog = "CreateMulti";
inline constexpr const char* kTitleDialog = "TitleDlg";

// Briefing subtitles control ID (already spoken by StarCraft's voice actors).
inline constexpr int kBriefingSubtitleIndex = -10;

// Control index of campaign 1..6 on RaceSelection (0 if out of range).
int campaignButton(int campaign);

// Campaign number (1..6) for `button` on RaceSelection, or 0 for other buttons.
int campaignOf(Screen screen, int button);

// True for the Terran, Zerg, or Protoss mission briefing screens.
bool isBriefingScreen(Screen screen);

// True when `screen` or `dialogName` identifies Single or Multi Create.
bool isCreateScreen(Screen screen, std::string_view dialogName);

// True when `screen` and `dialogName` identify the multiplayer game lobby.
bool isLobbyScreen(Screen screen, std::string_view dialogName);

// True for StarCraft's permanent in-match HUD dialogs (status bar, minimap,
// chat box) that should not be read as popup modal dialogs during a match.
bool isInMatchHudDialog(std::string_view dialogName);

// Coordinates in logical pixels; right and bottom are exclusive.
struct Rect {
  int left = 0, top = 0, right = 0, bottom = 0;

  constexpr bool operator==(const Rect& o) const {
    return left == o.left && top == o.top && right == o.right && bottom == o.bottom;
  }
  constexpr bool operator!=(const Rect& o) const { return !(*this == o); }
};

struct Point {
  int x = 0, y = 0;

  constexpr bool operator==(const Point& o) const { return x == o.x && y == o.y; }
  constexpr bool operator!=(const Point& o) const { return !(*this == o); }
};

// Center point of `rect` in logical pixels, or std::nullopt if invalid/offscreen.
std::optional<Point> rectCenter(Rect rect);

// The expanded Classic combo includes its original, non-selectable field.
Rect comboEntries(Rect expanded, int rowHeight, bool opensUp);

// Pointer position for native drag-scrolling. If the required edge is
// outside the canvas, stop rather than aiming at an unrelated control.
std::optional<Point> comboScrollPoint(Rect expanded, int rowHeight, bool opensUp, bool scrollUp);

// The visible portion of a List or an open Combo popup. All row indices
// refer to the whole set of entries, not just the rows on screen.
struct Rows {
  Rect rect;
  int firstShown, rowHeight, rowsShown, entryCount;
};

// Center a click on an existing, visible row. Never substitute the center
// of the control for a missing row: that could select a different map.
std::optional<Point> rowCenter(const Rows& rows, int targetIndex);

// Create and CreateMulti share the same semantic control IDs.
enum class DialogKind { Other, CreateGame };

// Visible static text from the same dialog, in logical coordinates.
struct StaticLabel {
  Rect rect;
  std::string_view text;
};

// A translation key (optionally with a one-based player number), or a copy
// of the associated native text.
struct ControlLabel {
  std::string_view key;
  int player = 0;
  std::string text;
};

// Find a contextual label for an unnamed control. Known control IDs take
// precedence; otherwise use nearby aligned text to its left or above.
std::optional<ControlLabel> labelFor(DialogKind kind, int index, Rect control,
                                     const std::vector<StaticLabel>& labels);

}  // namespace MenuLayout
}  // namespace bc
