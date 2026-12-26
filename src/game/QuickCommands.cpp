// BlindCraft - one-shot quick-command shortcut layers for Sound RTS controls.
// SPDX-License-Identifier: MIT
//
// Lets experienced players trigger a themed sublayer (Actions, Train/Upgrades,
// Build, Advanced Build) and press a single key to either execute an immediate
// order right away or arm a targeted/building order without cycling through
// the full `A` order list.
//
// Key design properties:
//   - Zero hardcoded keys: all triggers and layer shortcuts come from KeyMap
//     (cascading built-in defaults -> keymaps/en.keys -> keymaps/<lang>.keys
//     -> user keys.ini).
//   - Strict one-shot ("hit or miss"): any fresh key press closes the active
//     sublayer immediately so the player can never get trapped in a modal state.
//   - Immediate orders (train, upgrade, research, stop, hold, siege, etc.) run
//     at once AND focus `orderKey_` so pressing Enter next queues another one.
#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "../core/KeyCombo.h"
#include "../core/Text.h"
#include "../platform/Win.h"
#include "Session.h"

using namespace BWAPI;

namespace bc {

namespace {

// Maps a QuickLayer enum to its short spoken name translation key.
const char* layerLangKey(QuickLayer layer) {
  switch (layer) {
    case QuickLayer::Actions: return "QUICK_LAYER_ACTIONS";
    case QuickLayer::Produce: return "QUICK_LAYER_PRODUCE";
    case QuickLayer::Build: return "QUICK_LAYER_BUILD";
    case QuickLayer::BuildAdvanced: return "QUICK_LAYER_BUILD_ADV";
    case QuickLayer::None: break;
  }
  return "";
}

// Converts a runtime KeyEvent into a portable KeyCombo for KeyMap lookups.
KeyCombo comboFromEvent(const KeyEvent& k) {
  KeyCombo c;
  c.vk = k.vk;
  c.ctrl = k.ctrl;
  c.shift = k.shift;
  c.alt = k.alt;
  return c;
}

// Returns the short order title before the first ", " separator (strips cost/notes).
std::string shortOrderLabel(const std::string& label) { return label.substr(0, label.find(", ")); }

}  // namespace

void Session::reloadQuickKeyMap() {
  quickKeys_.loadCascade(ctx_.keymapsDir, ctx_.langCode, ctx_.userKeysPath);
  // Push any Alt+<vk> bindings from triggers and quick layers dynamically to
  // the low-level keyboard hook so user-customized Alt keys work everywhere.
  std::array<bool, 256> alts{};
  static const char* kAltContexts[] = {"quick.triggers", "quick.actions", "quick.produce",
                                       "quick.build", "quick.build_advanced"};
  for (const char* ctxName : kAltContexts) {
    const auto ctxAlts = quickKeys_.altVksInContext(ctxName);
    for (size_t i = 0; i < 256; ++i)
      if (ctxAlts[i]) alts[i] = true;
  }
  ctx_.keys.setExtraAltKeys(alts);
}

bool Session::tryTriggerQuickLayer(const KeyEvent& k) {
  if (k.repeat) return false;
  const auto triggers = quickKeys_.actionsFor("quick.triggers", comboFromEvent(k));
  QuickLayer layer = QuickLayer::None;
  for (const std::string& id : triggers) {
    layer = quickLayerFromTriggerId(id);
    if (layer != QuickLayer::None) break;
  }
  if (layer == QuickLayer::None) return false;

  if (!Broodwar->self() || Broodwar->isReplay()) {
    ctx_.audio.error();
    ctx_.say("NOT_IN_REPLAY");
    return true;
  }

  auto orders = currentOrders();
  if (orders.empty()) {
    ctx_.audio.error();
    ctx_.say(selection_.empty() ? "NO_UNITS_SELECTED" : "NO_ORDERS");
    return true;
  }

  const char* ctxName = quickLayerContext(layer);
  const bool hasAny = std::any_of(orders.begin(), orders.end(), [&](const MenuItem& item) {
    return item.layer == layer && !item.orderId.empty() &&
           quickKeys_.keyFor(ctxName, item.orderId).has_value();
  });
  if (!hasAny) {
    ctx_.audio.error();
    ctx_.say("QUICK_NO_ORDERS", {ctx_.t(layerLangKey(layer))});
    return true;
  }

  quickLayer_ = layer;
  ctx_.audio.modeChange();
  ctx_.say(layerLangKey(layer));
  return true;
}

bool Session::handleQuickKey(const KeyEvent& k) {
  if (quickLayer_ == QuickLayer::None) return false;
  // Ignore key-repeat events (e.g. holding the Alt+<key> trigger slightly too
  // long) so auto-repeat never cancels the layer before the player presses a key.
  if (k.repeat) return true;

  // Always close the layer on the next key press ("hit or miss") so the player
  // can never be trapped inside a quick-command mode.
  const QuickLayer active = quickLayer_;
  quickLayer_ = QuickLayer::None;

  if (k.vk == VK_ESCAPE) {
    ctx_.audio.deselect();
    ctx_.say("QUICK_CANCELLED");
    return true;
  }

  if (k.vk == VK_F1 && !k.ctrl && !k.alt && !k.shift) {
    speakQuickLayerHelp(active);
    return true;
  }

  const char* ctxName = quickLayerContext(active);
  std::vector<std::string> wanted = quickKeys_.actionsFor(ctxName, comboFromEvent(k));
  // Allow Shift+<letter> to match a plain <letter> shortcut and queue it.
  if (wanted.empty() && k.shift && !k.ctrl && !k.alt) {
    KeyCombo plain;
    plain.vk = k.vk;
    wanted = quickKeys_.actionsFor(ctxName, plain);
  }

  const MenuItem* match = nullptr;
  std::vector<MenuItem> orders;
  if (!wanted.empty()) {
    orders = currentOrders();
    for (const MenuItem& item : orders) {
      if (item.layer != active || item.orderId.empty()) continue;
      const std::string normId = toLower(item.orderId);
      if (std::find(wanted.begin(), wanted.end(), normId) != wanted.end()) {
        match = &item;
        break;
      }
    }
  }

  if (!match) {
    ctx_.audio.error();
    ctx_.say("QUICK_NO_MATCH");
    return true;
  }

  if (match->immediate) {
    // Focus the order in `A` and lastRunOrder_ so pressing Enter immediately
    // afterwards queues/repeats the same immediate command.
    setOrderFocus(*match);
    queueNext_ = k.shift;
    match->run();
    queueNext_ = false;
  } else {
    // Targeted/building orders are armed (orderKey_ updated inside
    // announceSelectedOrder) without clobbering lastRunOrder_ until executed.
    follow_ = false;
    announceSelectedOrder(*match);
  }
  return true;
}

void Session::speakQuickLayerHelp(QuickLayer layer) {
  const char* ctxName = quickLayerContext(layer);
  auto orders = currentOrders();
  std::string list;
  for (const MenuItem& item : orders) {
    if (item.layer != layer || item.orderId.empty()) continue;
    const auto key = quickKeys_.keyFor(ctxName, item.orderId);
    if (!key) continue;
    const std::string keyText = key->name();
    if (keyText.empty()) continue;
    if (!list.empty()) list += ", ";
    list += keyText + " " + shortOrderLabel(item.label);
  }
  if (list.empty()) {
    ctx_.say("QUICK_NO_ORDERS", {ctx_.t(layerLangKey(layer))});
    return;
  }
  ctx_.say("QUICK_HELP", {ctx_.t(layerLangKey(layer)), list});
}

}  // namespace bc
