// BlindCraft - generic keyboard routing policy for StarCraft's native menus.
// SPDX-License-Identifier: MIT
//
// Keeps KeyboardHook completely agnostic to StarCraft screens and UI controls.
// UI controllers declare which generic key groups they want forwarded, blocked,
// or passed through to StarCraft; both KeyboardHook and the UI layer share this
// single definition so key-routing rules are never duplicated.
#pragma once

#include <cstdint>

#include "KeyCombo.h"

namespace bc {

// How KeyboardHook handles a key press when a NativeKeyPolicy is active.
enum class NativeKeyDecision : uint8_t {
  Pass,           // let StarCraft (or normal match routing) receive the key
  Forward,        // swallow and queue for the native-screen reader
  ForwardScoped,  // swallow and queue stamped with the current screen focus epoch
  ForwardOnce,    // swallow and queue without auto-repeat (e.g. popup cancel)
  Block           // swallow and discard without queueing (e.g. during focus transition)
};

// Purely keyboard-level policy describing how KeyboardHook routes keys while a
// native StarCraft dialog is active. Packs losslessly into uint16_t so the hook
// can store and compare it atomically across threads without locking.
struct NativeKeyPolicy {
  enum class EscapeAction : uint8_t { Pass = 0, ForwardOnce = 1, Block = 2 };

  bool active = false;            // whether any native-screen routing applies
  bool menuOnly = false;          // ignored while a match is running (inGame == true)
  bool tabAndHelp = false;        // Tab / Shift+Tab, F1, F2
  bool verticalArrows = false;    // Up / Down
  bool horizontalArrows = false;  // Left / Right
  bool homeEnd = false;           // Home / End
  bool activate = false;          // Return / Space
  bool pageNav = false;           // PageUp / PageDown
  bool scopeControlKeys = false;  // stamp verticalArrows / pageNav with the screen focus epoch
  bool blockOtherInput = false;   // absorb non-global keys while native focus settles
  EscapeAction escape = EscapeAction::Pass;

  // Packs all fields into a 16-bit integer for atomic storage in KeyboardHook.
  constexpr uint16_t pack() const {
    return static_cast<uint16_t>(
        (active ? 1u << 0 : 0u) |
        (menuOnly ? 1u << 1 : 0u) |
        (tabAndHelp ? 1u << 2 : 0u) |
        (verticalArrows ? 1u << 3 : 0u) |
        (horizontalArrows ? 1u << 4 : 0u) |
        (homeEnd ? 1u << 5 : 0u) |
        (activate ? 1u << 6 : 0u) |
        (pageNav ? 1u << 7 : 0u) |
        (scopeControlKeys ? 1u << 8 : 0u) |
        (blockOtherInput ? 1u << 9 : 0u) |
        ((static_cast<uint16_t>(escape) & 0x3u) << 10));
  }

  // Reconstructs a NativeKeyPolicy from its packed 16-bit representation.
  static constexpr NativeKeyPolicy unpack(uint16_t bits) {
    NativeKeyPolicy p;
    p.active = (bits & (1u << 0)) != 0;
    p.menuOnly = (bits & (1u << 1)) != 0;
    p.tabAndHelp = (bits & (1u << 2)) != 0;
    p.verticalArrows = (bits & (1u << 3)) != 0;
    p.horizontalArrows = (bits & (1u << 4)) != 0;
    p.homeEnd = (bits & (1u << 5)) != 0;
    p.activate = (bits & (1u << 6)) != 0;
    p.pageNav = (bits & (1u << 7)) != 0;
    p.scopeControlKeys = (bits & (1u << 8)) != 0;
    p.blockOtherInput = (bits & (1u << 9)) != 0;
    const uint8_t esc = static_cast<uint8_t>((bits >> 10) & 0x3u);
    p.escape = esc <= 2 ? static_cast<EscapeAction>(esc) : EscapeAction::Pass;
    return p;
  }

  constexpr bool operator==(const NativeKeyPolicy& o) const { return pack() == o.pack(); }
  constexpr bool operator!=(const NativeKeyPolicy& o) const { return pack() != o.pack(); }

  // ---- Generic keyboard policy presets ----

  // No native screen is capturing keys.
  static constexpr NativeKeyPolicy none() { return {}; }

  // Standard button/option/text navigation: Tab/F1/F2, Up/Down, Home/End, Enter/Space.
  static constexpr NativeKeyPolicy buttons() {
    NativeKeyPolicy p;
    p.active = true;
    p.tabAndHelp = true;
    p.verticalArrows = true;
    p.homeEnd = true;
    p.activate = true;
    return p;
  }

  // Native list or text field: StarCraft receives arrows/typing/Enter; BlindCraft keeps Tab/F1/F2.
  static constexpr NativeKeyPolicy typing() {
    NativeKeyPolicy p;
    p.active = true;
    p.tabAndHelp = true;
    return p;
  }

  // Waiting for native focus or recovery: keep Tab/F1/F2 and global safety keys, block edits.
  static constexpr NativeKeyPolicy focusBlocked() {
    NativeKeyPolicy p;
    p.active = true;
    p.tabAndHelp = true;
    p.blockOtherInput = true;
    return p;
  }

  // Four-way arrows + Home/End + Enter/Space + Tab/F1/F2 (e.g. closed dropdown).
  static constexpr NativeKeyPolicy arrowsAndActivate() {
    NativeKeyPolicy p = buttons();
    p.horizontalArrows = true;
    return p;
  }

  // Four-way arrows + unmodified Escape forwarded once to cancel an open popup.
  static constexpr NativeKeyPolicy arrowsAndCancelEscape() {
    NativeKeyPolicy p = arrowsAndActivate();
    p.escape = EscapeAction::ForwardOnce;
    return p;
  }

  // Four-way arrows + unmodified Escape absorbed until an irreversible native close completes.
  static constexpr NativeKeyPolicy arrowsAndBlockEscape() {
    NativeKeyPolicy p = arrowsAndActivate();
    p.escape = EscapeAction::Block;
    return p;
  }

  // Menu-only scoped vertical arrows (Up/Down) + Tab/F1/F2; native Enter/Space pass untouched.
  static constexpr NativeKeyPolicy scopedVerticalMenuOnly() {
    NativeKeyPolicy p;
    p.active = true;
    p.menuOnly = true;
    p.tabAndHelp = true;
    p.verticalArrows = true;
    p.scopeControlKeys = true;
    return p;
  }

  // Menu-only scoped PageUp/PageDown + Tab/F1/F2; typing and Enter pass straight to StarCraft.
  static constexpr NativeKeyPolicy scopedPageNavMenuOnly() {
    NativeKeyPolicy p;
    p.active = true;
    p.menuOnly = true;
    p.tabAndHelp = true;
    p.pageNav = true;
    p.scopeControlKeys = true;
    return p;
  }
};

// Pure classifier shared by KeyboardHook and unit tests. Assumes Alt is NOT held
// (Alt shortcuts are handled separately by the hook). Modifier combinations like
// Ctrl+Shift+F2 return Pass so global bug reports are never misrouted as plain F2.
inline constexpr NativeKeyDecision classifyNativeKey(uint16_t vk, bool ctrl, bool shift,
                                                     NativeKeyPolicy policy) {
  if (!policy.active) return NativeKeyDecision::Pass;

  if (policy.tabAndHelp && !ctrl &&
      (vk == vkey::Tab || (!shift && (vk == vkey::F1 || vk == vkey::F2)))) {
    return NativeKeyDecision::Forward;
  }

  if (policy.blockOtherInput) {
    // Keep Escape and global keys reachable while blocking stray edits or arrows.
    if (vk == vkey::Escape || vk == vkey::F9 || vk == vkey::F10 || vk == vkey::Snapshot ||
        (vk == vkey::F2 && ctrl && shift)) {
      return NativeKeyDecision::Pass;
    }
    return NativeKeyDecision::Block;
  }

  if (ctrl || shift) return NativeKeyDecision::Pass;

  if (vk == vkey::Escape) {
    if (policy.escape == NativeKeyPolicy::EscapeAction::ForwardOnce) return NativeKeyDecision::ForwardOnce;
    if (policy.escape == NativeKeyPolicy::EscapeAction::Block) return NativeKeyDecision::Block;
    return NativeKeyDecision::Pass;
  }

  if (policy.pageNav && (vk == vkey::PageUp || vk == vkey::PageDown)) {
    return policy.scopeControlKeys ? NativeKeyDecision::ForwardScoped : NativeKeyDecision::Forward;
  }

  if (policy.verticalArrows && (vk == vkey::Up || vk == vkey::Down)) {
    return policy.scopeControlKeys ? NativeKeyDecision::ForwardScoped : NativeKeyDecision::Forward;
  }

  if (policy.horizontalArrows && (vk == vkey::Left || vk == vkey::Right)) {
    return NativeKeyDecision::Forward;
  }

  if (policy.homeEnd && (vk == vkey::Home || vk == vkey::End)) {
    return NativeKeyDecision::Forward;
  }

  if (policy.activate && (vk == vkey::Return || vk == vkey::Space)) {
    return NativeKeyDecision::Forward;
  }

  return NativeKeyDecision::Pass;
}

}  // namespace bc
