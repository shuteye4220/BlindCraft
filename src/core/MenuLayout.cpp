// SPDX-License-Identifier: MIT
#include "MenuLayout.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <tuple>

namespace bc::MenuLayout {
namespace {

bool valid(Rect r) { return r.left < r.right && r.top < r.bottom; }

bool onScreen(Rect r) {
  return valid(r) && r.left >= 0 && r.top >= 0 && r.right <= kWidth && r.bottom <= kHeight;
}

bool overlap(int a0, int a1, int b0, int b1) { return std::max(a0, b0) < std::min(a1, b1); }

// Semantic field mapping for StarCraft 1.16.1's Create / CreateMulti dialogs
// (rez\gluCustm.bin, matching BWAPI's AutoMenuManager and GameMenu indices).
std::optional<ControlLabel> createLabel(int index) {
  if (index == 17) return ControlLabel{"SCREEN_FIELD_GAME_TYPE", 0, {}};
  if (index == 18) return ControlLabel{"SCREEN_FIELD_GAME_TYPE_EXTRA", 0, {}};
  if (index >= 21 && index <= 27) return ControlLabel{"SCREEN_FIELD_PLAYER_SLOT", index - 19, {}};
  if (index == 28) return ControlLabel{"SCREEN_FIELD_OWN_RACE", 0, {}};
  if (index >= 29 && index <= 35) return ControlLabel{"SCREEN_FIELD_PLAYER_RACE", index - 27, {}};
  return std::nullopt;
}

}  // namespace

int campaignButton(int campaign) {
  if (campaign < 1 || campaign > kCampaignCount) return 0;
  static constexpr int kButtons[kCampaignCount] = {7, 8, 6, 6, 7, 8};
  return kButtons[campaign - 1];
}

int campaignOf(Screen screen, int button) {
  const int first = screen == Screen::ExpansionCampaign ? 4 : 1;
  for (int c = first; c < first + 3; ++c)
    if (campaignButton(c) == button) return c;
  return 0;
}

bool isBriefingScreen(Screen screen) {
  return screen == Screen::BriefingTerran || screen == Screen::BriefingZerg ||
         screen == Screen::BriefingProtoss;
}

bool isCreateScreen(Screen screen, std::string_view dialogName) {
  return screen == Screen::Create || screen == Screen::CreateMulti ||
         dialogName == kCreateDialog || dialogName == kCreateMultiDialog;
}

bool isLobbyScreen(Screen screen, std::string_view dialogName) {
  return screen == Screen::Lobby && dialogName == kLobby;
}

bool isInMatchHudDialog(std::string_view dialogName) {
  return dialogName.rfind("Stat", 0) == 0 || dialogName == "Minimap" || dialogName == "TextBox";
}

std::optional<Point> rectCenter(Rect rect) {
  if (!valid(rect)) return std::nullopt;
  return rowCenter({rect, 0, rect.bottom - rect.top, 1, 1}, 0);
}

Rect comboEntries(Rect expanded, int rowHeight, bool opensUp) {
  if (!valid(expanded) || rowHeight <= 0 || rowHeight >= static_cast<int64_t>(expanded.bottom) - expanded.top)
    return {};
  if (opensUp) expanded.bottom -= rowHeight;
  else expanded.top += rowHeight;
  return expanded;
}

std::optional<Point> comboScrollPoint(Rect expanded, int rowHeight, bool opensUp, bool scrollUp) {
  const auto rows = comboEntries(expanded, rowHeight, opensUp);
  if (!valid(rows) || (scrollUp && rows.top <= 0)) return std::nullopt;
  const auto x = (static_cast<int64_t>(rows.left) + rows.right) / 2;
  const int y = scrollUp ? rows.top - 1 : expanded.bottom;
  if (x < 0 || x >= kWidth || y < 0 || y >= kHeight) return std::nullopt;
  return Point{static_cast<int>(x), y};
}

std::optional<Point> rowCenter(const Rows& rows, int targetIndex) {
  const auto& r = rows.rect;
  if (!valid(r) || rows.firstShown < 0 || rows.rowHeight <= 0 || rows.rowsShown <= 0 ||
      targetIndex < rows.firstShown || targetIndex >= rows.entryCount) return std::nullopt;
  const int row = targetIndex - rows.firstShown;
  if (row >= rows.rowsShown) return std::nullopt;

  const auto top = static_cast<int64_t>(r.top) + static_cast<int64_t>(row) * rows.rowHeight;
  if (top + rows.rowHeight > r.bottom) return std::nullopt;
  const auto x = r.left + (static_cast<int64_t>(r.right) - r.left) / 2;
  const auto y = top + rows.rowHeight / 2;
  if (x < 0 || x >= kWidth || y < 0 || y >= kHeight) return std::nullopt;
  return Point{static_cast<int>(x), static_cast<int>(y)};
}

std::optional<ControlLabel> labelFor(DialogKind kind, int index, Rect control,
                                     const std::vector<StaticLabel>& labels) {
  if (kind == DialogKind::CreateGame)
    if (const auto label = createLabel(index)) return label;
  if (!onScreen(control)) return std::nullopt;

  // Limit the search to a neighboring column or row; avoid borrowing a
  // distant heading or the label of an unrelated field in the other column.
  constexpr int kLeftGap = 80, kAboveGap = 32;
  using Score = std::tuple<int, int, bool>;  // edge gap, center alignment, above vs. left
  std::optional<Score> best;
  std::string_view text;
  for (const auto& label : labels) {
    const auto& r = label.rect;
    if (!onScreen(r) || label.text.find_first_not_of(" \t\r\n") == std::string_view::npos) continue;
    std::optional<Score> score;
    if (r.right <= control.left && control.left - r.right <= kLeftGap &&
        overlap(r.top, r.bottom, control.top, control.bottom)) {
      score = Score{control.left - r.right, std::abs(r.top + r.bottom - control.top - control.bottom), false};
    } else if (r.bottom <= control.top && control.top - r.bottom <= kAboveGap &&
               overlap(r.left, r.right, control.left, control.right)) {
      score = Score{control.top - r.bottom, std::abs(r.left + r.right - control.left - control.right), true};
    }
    if (score && (!best || *score < *best)) {
      best = score;
      text = label.text;
    }
  }
  if (!best) return std::nullopt;
  return ControlLabel{{}, 0, std::string(text)};
}

}  // namespace bc::MenuLayout
