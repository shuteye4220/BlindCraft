// SPDX-License-Identifier: MIT
#include <cstdio>

#include "core/KeyCombo.h"
#include "core/NativeKeyPolicy.h"
#include "platform/Dialogs.h"
#include "platform/KeyboardHook.h"
#include "platform/NativeInput.h"

namespace bc {
struct KeyboardHookTest {
  static bool key(KeyboardHook& hook, DWORD vk, bool down = true, bool alt = false,
                  bool ctrl = false, bool shift = false, bool focused = true, bool injected = false,
                  uint64_t nowMs = 0) {
    KBDLLHOOKSTRUCT event{};
    event.vkCode = vk;
    if (alt) event.flags |= LLKHF_ALTDOWN;
    if (injected) event.flags |= LLKHF_INJECTED;
    return hook.route(down ? WM_KEYDOWN : WM_KEYUP, event, focused, ctrl, shift,
                      nowMs ? nowMs : GetTickCount64());
  }
  static void setPolicyAt(KeyboardHook& hook, NativeKeyPolicy policy, uint64_t nowMs) {
    hook.nativePolicyMs_.store(nowMs);
    const uint16_t bits = policy.pack();
    if (hook.nativePolicyBits_.exchange(bits) != bits) {
      hook.invalidateKeyRepeats();
      hook.invalidateScreenEvents();
    }
  }
};
}  // namespace bc

int main() {
  using namespace bc;
  KeyboardHook hook;
  hook.setInGame(true);
  std::array<uint8_t, 256> masks{};
  masks['M'] = altModifierBit(false, false) | altModifierBit(true, false);
  hook.setCapturedAltKeys(masks);
  KeyEvent event;
  int failures = 0;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #expr); ++failures; } } while (false)

  // ---- Story 009: Alt repeat continuity and menu/epoch invalidation ----
  CHECK(KeyboardHookTest::key(hook, 'M', true, true));
  CHECK(hook.poll(event) && event.alt && !event.repeat);
  CHECK(KeyboardHookTest::key(hook, 'M', true, true));
  CHECK(hook.poll(event) && event.alt && event.repeat);
  CHECK(KeyboardHookTest::key(hook, 'M', true, true, true));
  CHECK(!hook.poll(event));
  CHECK(KeyboardHookTest::key(hook, 'M'));
  CHECK(!hook.poll(event));
  CHECK(!KeyboardHookTest::key(hook, 'M', false, false, false, false, true, true));
  CHECK(KeyboardHookTest::key(hook, 'M', false, false, false, false, false));
  CHECK(KeyboardHookTest::key(hook, 'M'));
  CHECK(hook.poll(event) && !event.alt && !event.repeat);
  CHECK(KeyboardHookTest::key(hook, 'M', false));

  CHECK(KeyboardHookTest::key(hook, vkey::Return));
  CHECK(KeyboardHookTest::key(hook, vkey::Return));
  CHECK(hook.poll(event) && !event.repeat);
  hook.invalidateKeyRepeats();  // game thread closes a menu while Enter is held
  CHECK(!hook.poll(event));
  CHECK(KeyboardHookTest::key(hook, vkey::Return));
  CHECK(!hook.poll(event));
  CHECK(KeyboardHookTest::key(hook, vkey::Return, false));

  hook.setNativeKeyPolicy(NativeKeyPolicy::buttons());
  CHECK(!KeyboardHookTest::key(hook, 'M', true, true));
  CHECK(!KeyboardHookTest::key(hook, 'M', false));
  CHECK(!hook.poll(event));
  hook.setNativeKeyPolicy(NativeKeyPolicy::none());
  hook.setCapturingKey(true);
  CHECK(!KeyboardHookTest::key(hook, vkey::Tab, true, true));
  CHECK(!KeyboardHookTest::key(hook, vkey::Tab, false));
  CHECK(KeyboardHookTest::key(hook, 'K', true, true));
  CHECK(hook.poll(event) && event.alt && event.vk == 'K' && !event.repeat);
  CHECK(KeyboardHookTest::key(hook, 'K', true, true));
  CHECK(!hook.poll(event));
  CHECK(KeyboardHookTest::key(hook, 'K', false));

  // ---- Story 010: Key bindings capture rejects F11 & Ctrl+Shift+F2 without side effects ----
  CHECK(!hook.passthrough());
  CHECK(KeyboardHookTest::key(hook, vkey::F11));
  CHECK(!hook.passthrough());  // must NOT toggle passthrough while capturing
  CHECK(hook.poll(event) && event.kind == KeyEvent::Kind::Key && event.vk == vkey::F11 && !event.repeat);
  CHECK(KeyboardHookTest::key(hook, vkey::F11));  // repeat suppressed during capture
  CHECK(!hook.poll(event));
  CHECK(KeyboardHookTest::key(hook, vkey::F11, false));

  CHECK(KeyboardHookTest::key(hook, vkey::F2, true, false, true, true));
  CHECK(hook.poll(event) && event.kind == KeyEvent::Kind::Key && event.vk == vkey::F2 && event.ctrl && event.shift &&
        !event.repeat);
  CHECK(KeyboardHookTest::key(hook, vkey::F2, true, false, true, true));  // repeat suppressed
  CHECK(!hook.poll(event));
  CHECK(KeyboardHookTest::key(hook, vkey::F2, false, false, true, true));

  CHECK(KeyboardHookTest::key(hook, vkey::F10));
  CHECK(hook.poll(event) && event.kind == KeyEvent::Kind::Key && event.vk == vkey::F10);
  CHECK(KeyboardHookTest::key(hook, vkey::F10, false));
  CHECK(KeyboardHookTest::key(hook, vkey::Escape));
  CHECK(hook.poll(event) && event.kind == KeyEvent::Kind::Key && event.vk == vkey::Escape);
  CHECK(KeyboardHookTest::key(hook, vkey::Escape, false));
  hook.setCapturingKey(false);

  // ---- Story 010: Native dialog during a match (F11 passthrough + Ctrl+Shift+F2 vs F2) ----
  const uint64_t tDialog = 50000;
  KeyboardHookTest::setPolicyAt(hook, NativeKeyPolicy::buttons(), tDialog);
  // Ctrl+Shift+F2 dispatches once (non-repeatable) for bug report, not plain F2.
  CHECK(KeyboardHookTest::key(hook, vkey::F2, true, false, true, true, true, false, tDialog + 10));
  CHECK(hook.poll(event) && event.kind == KeyEvent::Kind::Key && event.vk == vkey::F2 && event.ctrl && event.shift &&
        !event.repeat);
  CHECK(KeyboardHookTest::key(hook, vkey::F2, true, false, true, true, true, false, tDialog + 20));
  CHECK(!hook.poll(event));
  CHECK(KeyboardHookTest::key(hook, vkey::F2, false, false, true, true, true, false, tDialog + 30));

  // Plain F2 still dispatches to MenuReader.
  CHECK(KeyboardHookTest::key(hook, vkey::F2, true, false, false, false, true, false, tDialog + 40));
  CHECK(hook.poll(event) && event.kind == KeyEvent::Kind::Key && event.vk == vkey::F2 && !event.ctrl && !event.shift);
  CHECK(KeyboardHookTest::key(hook, vkey::F2, false, false, false, false, true, false, tDialog + 50));

  // F11 toggles passthrough ON during a native dialog; dialog keys then pass straight to StarCraft.
  CHECK(KeyboardHookTest::key(hook, vkey::F11, true, false, false, false, true, false, tDialog + 60));
  CHECK(hook.passthrough());
  CHECK(hook.poll(event) && event.kind == KeyEvent::Kind::PassthroughOn);
  CHECK(KeyboardHookTest::key(hook, vkey::F11, false, false, false, false, true, false, tDialog + 70));
  CHECK(!KeyboardHookTest::key(hook, vkey::Down, true, false, false, false, true, false, tDialog + 80));
  CHECK(!KeyboardHookTest::key(hook, vkey::Down, false, false, false, false, true, false, tDialog + 90));
  CHECK(!KeyboardHookTest::key(hook, vkey::F2, true, false, false, false, true, false, tDialog + 100));
  CHECK(!KeyboardHookTest::key(hook, vkey::F2, false, false, false, false, true, false, tDialog + 110));
  CHECK(!hook.poll(event));

  // F11 toggles passthrough OFF again during the same native dialog; MenuReader regains keys.
  CHECK(KeyboardHookTest::key(hook, vkey::F11, true, false, false, false, true, false, tDialog + 120));
  CHECK(!hook.passthrough());
  CHECK(hook.poll(event) && event.kind == KeyEvent::Kind::PassthroughOff);
  CHECK(KeyboardHookTest::key(hook, vkey::F11, false, false, false, false, true, false, tDialog + 130));
  CHECK(KeyboardHookTest::key(hook, vkey::Down, true, false, false, false, true, false, tDialog + 140));
  CHECK(hook.poll(event) && event.kind == KeyEvent::Kind::Key && event.vk == vkey::Down);
  CHECK(KeyboardHookTest::key(hook, vkey::Down, false, false, false, false, true, false, tDialog + 150));
  KeyboardHookTest::setPolicyAt(hook, NativeKeyPolicy::none(), tDialog + 160);

  // ---- Story 010: Sound RTS F7 pending chat -> confirm -> open -> close ----
  const uint64_t tChat = 100000;
  hook.setRtsControls(true);
  CHECK(hook.chatState() == KeyboardHook::ChatState::Closed);
  CHECK(KeyboardHookTest::key(hook, vkey::F7, true, false, false, false, true, false, tChat));
  CHECK(hook.chatState() == KeyboardHook::ChatState::Pending);
  CHECK(hook.poll(event) && event.kind == KeyEvent::Kind::ChatPending && event.vk == vkey::F7 &&
        event.token != 0 && event.token == hook.chatPendingToken());
  const uint32_t chatToken = event.token;
  CHECK(KeyboardHookTest::key(hook, vkey::F7, false, false, false, false, true, false, tChat + 10));

  // Typing while Pending is discarded (consumed, neither passed to StarCraft nor queued for BlindCraft).
  CHECK(KeyboardHookTest::key(hook, 'A', true, false, false, false, true, false, tChat + 20));
  CHECK(!hook.poll(event));
  // Alt+Tab and Alt+F4 are never blocked while Pending.
  CHECK(!KeyboardHookTest::key(hook, vkey::Tab, true, true, false, false, true, false, tChat + 25));
  CHECK(!KeyboardHookTest::key(hook, vkey::Tab, false, true, false, false, true, false, tChat + 26));
  CHECK(!KeyboardHookTest::key(hook, vkey::F4, true, true, false, false, true, false, tChat + 27));
  CHECK(!KeyboardHookTest::key(hook, vkey::F4, false, true, false, false, true, false, tChat + 28));

  // Confirmation transitions Pending -> Open only for the matching token; held 'A' repeat & key-up keep consumed!
  CHECK(!hook.confirmChatOpen(chatToken - 1));
  CHECK(hook.confirmChatOpen(chatToken));
  CHECK(hook.chatState() == KeyboardHook::ChatState::Open);
  CHECK(KeyboardHookTest::key(hook, 'A', true, false, false, false, true, false, tChat + 30));  // repeat suppressed
  CHECK(!hook.poll(event));
  CHECK(KeyboardHookTest::key(hook, 'A', false, false, false, false, true, false, tChat + 40));  // key-up swallowed

  // Fresh typing while Open passes straight through to StarCraft; Enter closes chat with ChatEnded.
  CHECK(!KeyboardHookTest::key(hook, 'H', true, false, false, false, true, false, tChat + 50));
  CHECK(!KeyboardHookTest::key(hook, 'H', false, false, false, false, true, false, tChat + 60));
  CHECK(!hook.poll(event));
  CHECK(!KeyboardHookTest::key(hook, vkey::Return, true, false, false, false, true, false, tChat + 70));
  CHECK(hook.chatState() == KeyboardHook::ChatState::Closed);
  CHECK(hook.poll(event) && event.kind == KeyEvent::Kind::ChatEnded);
  CHECK(!KeyboardHookTest::key(hook, vkey::Return, false, false, false, false, true, false, tChat + 80));

  // ---- Story 010: Pending cancellation via Escape, focus loss, timeout, and match end ----
  // 1) Escape cancels Pending and keeps held typing key consumed until release.
  CHECK(KeyboardHookTest::key(hook, vkey::F7, true, false, false, false, true, false, tChat + 200));
  CHECK(hook.poll(event) && event.kind == KeyEvent::Kind::ChatPending);
  const uint32_t escToken = event.token;
  CHECK(KeyboardHookTest::key(hook, vkey::F7, false, false, false, false, true, false, tChat + 205));
  CHECK(KeyboardHookTest::key(hook, 'G', true, false, false, false, true, false, tChat + 210));
  CHECK(KeyboardHookTest::key(hook, vkey::Escape, true, false, false, false, true, false, tChat + 220));
  CHECK(hook.chatState() == KeyboardHook::ChatState::Closed);
  CHECK(!hook.confirmChatOpen(escToken));  // cannot confirm after Escape cancelled it
  CHECK(KeyboardHookTest::key(hook, vkey::Escape, false, false, false, false, true, false, tChat + 225));
  CHECK(KeyboardHookTest::key(hook, 'G', true, false, false, false, true, false, tChat + 230));  // still suppressed
  CHECK(KeyboardHookTest::key(hook, 'G', false, false, false, false, true, false, tChat + 235));  // still swallowed
  CHECK(!hook.poll(event));

  // 1b) Rapid F7 -> Escape -> F7 before polling: stale ChatPending has an older token than chatPendingToken().
  CHECK(KeyboardHookTest::key(hook, vkey::F7, true, false, false, false, true, false, tChat + 250));
  CHECK(KeyboardHookTest::key(hook, vkey::F7, false, false, false, false, true, false, tChat + 252));
  CHECK(KeyboardHookTest::key(hook, vkey::Escape, true, false, false, false, true, false, tChat + 254));
  CHECK(KeyboardHookTest::key(hook, vkey::Escape, false, false, false, false, true, false, tChat + 256));
  CHECK(KeyboardHookTest::key(hook, vkey::F7, true, false, false, false, true, false, tChat + 258));
  CHECK(KeyboardHookTest::key(hook, vkey::F7, false, false, false, false, true, false, tChat + 260));
  CHECK(hook.chatState() == KeyboardHook::ChatState::Pending);
  CHECK(hook.poll(event) && event.kind == KeyEvent::Kind::ChatPending && event.token != hook.chatPendingToken());
  CHECK(hook.poll(event) && event.kind == KeyEvent::Kind::ChatPending && event.token == hook.chatPendingToken());
  CHECK(hook.cancelChatPending(event.token));
  CHECK(hook.chatState() == KeyboardHook::ChatState::Closed);

  // 1c) Ctrl+F7 / Shift+F7 do not open Sound RTS chat, and switching to Classic cancels Pending.
  CHECK(KeyboardHookTest::key(hook, vkey::F7, true, false, true, false, true, false, tChat + 280));
  CHECK(hook.chatState() == KeyboardHook::ChatState::Closed);
  CHECK(hook.poll(event) && event.kind == KeyEvent::Kind::Key && event.vk == vkey::F7 && event.ctrl);
  CHECK(KeyboardHookTest::key(hook, vkey::F7, false, false, true, false, true, false, tChat + 282));
  CHECK(KeyboardHookTest::key(hook, vkey::F7, true, false, false, false, true, false, tChat + 290));
  CHECK(hook.chatState() == KeyboardHook::ChatState::Pending);
  CHECK(hook.poll(event) && event.kind == KeyEvent::Kind::ChatPending);
  CHECK(KeyboardHookTest::key(hook, vkey::F7, false, false, false, false, true, false, tChat + 292));
  hook.setRtsControls(false);
  CHECK(hook.chatState() == KeyboardHook::ChatState::Closed);
  hook.setRtsControls(true);

  // 2) Focus loss cancels Pending and passes key untouched to other app.
  CHECK(KeyboardHookTest::key(hook, vkey::F7, true, false, false, false, true, false, tChat + 400));
  CHECK(hook.poll(event) && event.kind == KeyEvent::Kind::ChatPending);
  CHECK(KeyboardHookTest::key(hook, vkey::F7, false, false, false, false, true, false, tChat + 405));
  CHECK(!KeyboardHookTest::key(hook, 'X', true, false, false, false, false, false, tChat + 450));
  CHECK(hook.chatState() == KeyboardHook::ChatState::Closed);
  CHECK(!KeyboardHookTest::key(hook, 'X', false, false, false, false, false, false, tChat + 460));

  // 3) Timeout cancels Pending so keyboard is never trapped.
  CHECK(KeyboardHookTest::key(hook, vkey::F7, true, false, false, false, true, false, tChat + 1000));
  CHECK(hook.poll(event) && event.kind == KeyEvent::Kind::ChatPending);
  CHECK(KeyboardHookTest::key(hook, vkey::F7, false, false, false, false, true, false, tChat + 1010));
  CHECK(KeyboardHookTest::key(hook, 'Q', true, false, false, false, true, false,
                              tChat + 1000 + KeyboardHook::kChatPendingTimeoutMs));
  CHECK(hook.chatState() == KeyboardHook::ChatState::Closed);
  CHECK(hook.poll(event) && event.kind == KeyEvent::Kind::Key && event.vk == 'Q');
  CHECK(KeyboardHookTest::key(hook, 'Q', false, false, false, false, true, false,
                              tChat + 1000 + KeyboardHook::kChatPendingTimeoutMs + 10));

  // 4) Match end cancels Pending.
  CHECK(KeyboardHookTest::key(hook, vkey::F7, true, false, false, false, true, false, tChat + 3000));
  CHECK(hook.poll(event) && event.kind == KeyEvent::Kind::ChatPending);
  CHECK(KeyboardHookTest::key(hook, vkey::F7, false, false, false, false, true, false, tChat + 3010));
  hook.setInGame(false);
  CHECK(hook.chatState() == KeyboardHook::ChatState::Closed);
  hook.setInGame(true);

  // 5) Classic Shift+Enter remains unchanged (immediate Open + ChatStarted + passes to StarCraft).
  hook.setRtsControls(false);
  CHECK(!KeyboardHookTest::key(hook, vkey::Return, true, false, false, true, true, false, tChat + 4000));
  CHECK(hook.chatState() == KeyboardHook::ChatState::Open);
  CHECK(hook.poll(event) && event.kind == KeyEvent::Kind::ChatStarted);
  CHECK(!KeyboardHookTest::key(hook, vkey::Return, false, false, false, true, true, false, tChat + 4010));
  CHECK(!KeyboardHookTest::key(hook, vkey::Escape, true, false, false, false, true, false, tChat + 4020));
  CHECK(hook.chatState() == KeyboardHook::ChatState::Closed);
  CHECK(hook.poll(event) && event.kind == KeyEvent::Kind::ChatEnded);
  CHECK(!KeyboardHookTest::key(hook, vkey::Escape, false, false, false, false, true, false, tChat + 4030));

  // ---- Story 011 & 019: NativeInput F10 posting and guaranteed LBUTTONUP on abort ----
  const HWND receiver =
      CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 640, 480, HWND_MESSAGE, nullptr, nullptr, nullptr);
  CHECK(receiver != nullptr);
  if (receiver) {
    KeyboardHook menu;
    menu.setInGame(true);
    menu.setGameWindow(receiver);
    CHECK(!NativeInput::openNativeGameMenu(menu.gameWindow(), menu.inGame()));  // background target rejected
    MSG msg{};
    CHECK(!PeekMessageW(&msg, receiver, WM_KEYFIRST, WM_KEYLAST, PM_REMOVE));
    CHECK(NativeInput::postNativeGameMenu(receiver));
    const UINT scan = MapVirtualKeyW(vkey::F10, MAPVK_VK_TO_VSC);
    CHECK(PeekMessageW(&msg, receiver, WM_KEYFIRST, WM_KEYLAST, PM_REMOVE) &&
          msg.message == WM_KEYDOWN && msg.wParam == vkey::F10 && msg.lParam == MAKELPARAM(1, scan));
    CHECK(PeekMessageW(&msg, receiver, WM_KEYFIRST, WM_KEYLAST, PM_REMOVE) &&
          msg.message == WM_KEYUP && msg.wParam == vkey::F10 && msg.lParam == MAKELPARAM(1, scan | 0xC000));
    CHECK(!PeekMessageW(&msg, receiver, WM_KEYFIRST, WM_KEYLAST, PM_REMOVE));
    CHECK(!menu.poll(event));

    // Story 019 (2.3): An unlocked click aborted at step 3 must still pair
    // WM_LBUTTONDOWN with an off-control WM_LBUTTONUP (-1, -1), and scoped
    // abortClick(owner) must not touch clicks belonging to a different owner.
    NativeInput input;
    CHECK(input.click({120, 80}));
    CHECK(input.busy() && input.hasOwner(NativeInput::ClickOwner::General));
    input.abortClick(NativeInput::ClickOwner::Edit);  // wrong owner: ignored
    CHECK(input.busy());
    input.work(100, receiver, false, false);  // step 1: WM_MOUSEMOVE
    input.work(100 + NativeInput::kClickStepMs, receiver, false, false);  // step 2: WM_LBUTTONDOWN
    CHECK(PeekMessageW(&msg, receiver, WM_MOUSEFIRST, WM_MOUSELAST, PM_REMOVE) && msg.message == WM_MOUSEMOVE);
    CHECK(PeekMessageW(&msg, receiver, WM_MOUSEFIRST, WM_MOUSELAST, PM_REMOVE) && msg.message == WM_LBUTTONDOWN);
    input.abortClick();  // step 3 aborted: must post pairing WM_LBUTTONUP at (-1, -1)
    CHECK(!input.busy());
    CHECK(PeekMessageW(&msg, receiver, WM_MOUSEFIRST, WM_MOUSELAST, PM_REMOVE) &&
          msg.message == WM_LBUTTONUP && msg.lParam == MAKELPARAM(-1, -1));
    CHECK(!PeekMessageW(&msg, receiver, WM_MOUSEFIRST, WM_MOUSELAST, PM_REMOVE));
    DestroyWindow(receiver);
  }

  // ---- Story 014: Edit-specific activation bit is distinct from Combo/Dialog flags ----
  DialogControl edit;
  edit.type = DialogControl::Type::Edit;
  edit.flags = 0x8;
  CHECK(!edit.editActive());
  edit.flags |= 0x40000000;
  CHECK(edit.editActive());
  DialogControl other = edit;
  other.type = DialogControl::Type::Combo;
  CHECK(!other.editActive());

  // ---- Native dialog routing must stay identical on either side of match start ----
  for (const bool inGame : {false, true}) {
    KeyboardHook menu;
    menu.setInGame(inGame);
    const uint64_t t = 200000;
    const auto tap = [&](uint16_t vk, bool consumed, bool queued, bool alt = false, bool ctrl = false,
                         bool shift = false, uint64_t offset = 10, bool focused = true) {
      CHECK(KeyboardHookTest::key(menu, vk, true, alt, ctrl, shift, focused, false, t + offset) == consumed);
      CHECK(KeyboardHookTest::key(menu, vk, false, alt, ctrl, shift, focused, false, t + offset) == consumed);
      if (queued) CHECK(menu.poll(event) && event.kind == KeyEvent::Kind::Key && event.vk == vk &&
                        event.alt == alt && event.ctrl == ctrl && event.shift == shift && !event.repeat);
      CHECK(!menu.poll(event));
    };

    const NativeKeyPolicy policies[] = {
        NativeKeyPolicy::buttons(),
        NativeKeyPolicy::typing(),
        NativeKeyPolicy::arrowsAndActivate(),
        NativeKeyPolicy::arrowsAndCancelEscape(),
    };
    for (const NativeKeyPolicy policy : policies) {
      KeyboardHookTest::setPolicyAt(menu, policy, t);
      const bool combo = policy.horizontalArrows;
      const bool popup = policy.escape == NativeKeyPolicy::EscapeAction::ForwardOnce;
      const bool navigation = policy.verticalArrows;
      for (const auto vk : {vkey::Up, vkey::Down, vkey::Home, vkey::End, vkey::Return, vkey::Space})
        tap(vk, navigation, navigation);
      for (const auto vk : {vkey::Left, vkey::Right}) tap(vk, combo, combo);
      for (const auto vk : {vkey::Tab, vkey::F1, vkey::F2}) tap(vk, true, true);
      tap(vkey::Tab, true, true, false, false, true);
      tap(vkey::Tab, false, false, false, true, true);
      tap(vkey::F1, false, false, false, false, true);
      tap(vkey::F2, inGame, inGame, false, true, true);
      tap(vkey::Left, false, false, false, true);
      tap(vkey::Return, false, false, false, false, true);
      tap(vkey::Escape, popup, popup);
      tap(vkey::Escape, false, false, false, true);
      tap(vkey::Escape, false, false, false, false, true);
      tap(vkey::Escape, false, false, true);
      tap(vkey::Tab, false, false, true);
      tap(vkey::F4, false, false, true);
      tap(vkey::F9, !inGame, !inGame);
      tap(vkey::Down, false, false, false, false, false, 10, false);
    }

    // Cancellation must not repeat or leak an Escape to the parent after
    // switching from arrowsAndCancelEscape to arrowsAndActivate while held.
    CHECK(KeyboardHookTest::key(menu, vkey::Escape, true, false, false, false, true, false, t + 10));
    CHECK(menu.poll(event) && event.vk == vkey::Escape && !event.repeat);
    CHECK(KeyboardHookTest::key(menu, vkey::Escape, true, false, false, false, true, false, t + 20));
    CHECK(!menu.poll(event));
    KeyboardHookTest::setPolicyAt(menu, NativeKeyPolicy::arrowsAndActivate(), t);
    CHECK(KeyboardHookTest::key(menu, vkey::Escape, true, false, false, false, true, false, t + 30));
    CHECK(KeyboardHookTest::key(menu, vkey::Escape, false, false, false, false, true, false, t + 40));
    CHECK(!menu.poll(event));
    tap(vkey::Escape, false, false);

    KeyboardHookTest::setPolicyAt(menu, NativeKeyPolicy::arrowsAndBlockEscape(), t);
    tap(vkey::Escape, true, false);
    tap(vkey::Escape, false, false, false, true);
    tap(vkey::Tab, true, true);
    tap(vkey::Tab, true, true, false, false, true);

    KeyboardHookTest::setPolicyAt(menu, NativeKeyPolicy::focusBlocked(), t);
    for (const auto vk : {vkey::Up, vkey::Left, vkey::Return, vkey::Space, vkey::Backspace}) tap(vk, true, false);
    tap('A', true, false, false, false, true);
    tap(vkey::Tab, true, true, false, false, true);
    tap(vkey::F1, true, true);
    tap(vkey::F2, inGame, inGame, false, true, true);
    tap(vkey::Escape, false, false);
    tap(vkey::F9, !inGame, !inGame);
    tap(vkey::F10, false, false);
    tap(vkey::F4, false, false, true);

    KeyboardHookTest::setPolicyAt(menu, edit.editActive() ? NativeKeyPolicy::typing() : NativeKeyPolicy::focusBlocked(),
                                  t);
    tap('A', false, false);
    tap(vkey::Backspace, false, false);
    tap(vkey::Return, false, false);
    tap(vkey::Tab, true, true, false, false, true);

    // Tab away from an edit without confirmed focus into a native list:
    // list navigation must be delivered to StarCraft, not queued or blocked.
    KeyboardHookTest::setPolicyAt(menu, NativeKeyPolicy::typing(), t);
    for (const auto vk : {vkey::Up, vkey::Down, vkey::Home, vkey::End, vkey::PageUp, vkey::PageDown})
      tap(vk, false, false);
    tap(vkey::Tab, true, true);
    tap(vkey::Tab, true, true, false, false, true);

    KeyboardHookTest::setPolicyAt(menu, NativeKeyPolicy::arrowsAndCancelEscape(), t);
    tap(vkey::Down, true, true, false, false, false, 699);
    // Once expired, menu bindings yield to StarCraft outside a match and
    // the ordinary BlindCraft gameplay routing resumes during a match.
    tap('P', false, false, false, false, false, 699);
    tap('P', inGame, inGame, false, false, false, 700);
    tap(vkey::Escape, inGame, inGame, false, false, false, 700);

    KeyboardHookTest::setPolicyAt(menu, NativeKeyPolicy::arrowsAndCancelEscape(), t);
    if (inGame) {
      for (const auto kind : {KeyEvent::Kind::PassthroughOn, KeyEvent::Kind::PassthroughOff}) {
        CHECK(KeyboardHookTest::key(menu, vkey::F11, true, false, false, false, true, false, t + 10));
        CHECK(menu.poll(event) && event.kind == kind);
        CHECK(KeyboardHookTest::key(menu, vkey::F11, false, false, false, false, true, false, t + 20));
        const bool captured = kind == KeyEvent::Kind::PassthroughOff;
        tap(vkey::Left, captured, captured);
        tap(vkey::Escape, captured, captured);
      }
      CHECK(KeyboardHookTest::key(menu, vkey::F11, true, false, false, false, true, false, t + 30));
      CHECK(menu.poll(event) && event.kind == KeyEvent::Kind::PassthroughOn);
      CHECK(KeyboardHookTest::key(menu, vkey::F11, false, false, false, false, true, false, t + 31));
      menu.setInGame(false);
      CHECK(!menu.passthrough());
      KeyboardHookTest::setPolicyAt(menu, NativeKeyPolicy::buttons(), t);
      tap(vkey::Tab, true, true);
      tap(vkey::Down, true, true);
      tap(vkey::F11, false, false);
    } else {
      tap(vkey::F11, false, false);
    }
    CHECK(!menu.passthrough());
  }

  // ---- Story 009: Interleave routing with game thread on both sides of commitNativeAction ----
  for (const auto vk : {vkey::Escape, vkey::Tab}) {
    KeyboardHook menu;
    const auto openPolicy = NativeKeyPolicy::arrowsAndCancelEscape();
    const auto closePolicy = NativeKeyPolicy::arrowsAndBlockEscape();
    KeyboardHookTest::setPolicyAt(menu, openPolicy, GetTickCount64());
    CHECK(!menu.poll(event));
    std::atomic<bool> consumed{false};
    std::thread keyboard([&] { consumed = KeyboardHookTest::key(menu, vk); });
    keyboard.join();
    CHECK(consumed);
    int posts = 0;
    const auto post = [&] { ++posts; return true; };
    CHECK(!menu.commitNativeAction(openPolicy, closePolicy, post) && posts == 0);
    CHECK(menu.poll(event) && event.vk == vk);
    CHECK(KeyboardHookTest::key(menu, vk, false));
    CHECK(!menu.commitNativeAction(openPolicy, closePolicy, [] { return false; }));
    CHECK(menu.commitNativeAction(openPolicy, closePolicy, post) && posts == 1);
    std::thread afterRelease([&] { consumed = KeyboardHookTest::key(menu, vk); });
    afterRelease.join();
    CHECK(consumed);
    if (vk == vkey::Tab) CHECK(menu.poll(event) && event.vk == vkey::Tab);
    CHECK(!menu.poll(event));
    CHECK(KeyboardHookTest::key(menu, vk, false));
  }

  // ---- Story 009: F11 and match exit race ----
  for (int i = 0; i < 32; ++i) {
    KeyboardHook menu;
    menu.setInGame(true);
    std::promise<void> start;
    auto ready = start.get_future();
    std::thread keyboard([&] {
      ready.wait();
      KeyboardHookTest::key(menu, vkey::F11);
      KeyboardHookTest::key(menu, vkey::F11, false);
    });
    start.set_value();
    menu.setInGame(false);
    keyboard.join();
    CHECK(!menu.passthrough());
    while (menu.poll(event)) {}
    KeyboardHookTest::setPolicyAt(menu, NativeKeyPolicy::buttons(), GetTickCount64());
    CHECK(KeyboardHookTest::key(menu, vkey::Tab));
    CHECK(menu.poll(event) && event.vk == vkey::Tab);
    menu.setInGame(true);
    CHECK(!menu.passthrough());
  }

  // ---- Stories 016 & 017: Menu-only scoped screen events never leak into gameplay ----
  {
    KeyboardHook menu;
    constexpr uint64_t t = 1000;
    const auto tap = [&](uint16_t vk, bool consumed, bool shift = false, bool ctrl = false, bool focus = true) {
      CHECK(KeyboardHookTest::key(menu, vk, true, false, ctrl, shift, focus, false, t + 10) == consumed);
      CHECK(KeyboardHookTest::key(menu, vk, false, false, ctrl, shift, focus, false, t + 11) == consumed);
    };
    KeyboardHookTest::setPolicyAt(menu, NativeKeyPolicy::scopedVerticalMenuOnly(), t);
    for (const auto vk : {vkey::Up, vkey::Down}) {
      tap(vk, true);
      CHECK(menu.poll(event) && event.kind == KeyEvent::Kind::Key && event.screenScoped && event.vk == vk);
    }
    tap(vkey::PageUp, false);
    tap(vkey::Up, false, true);
    tap(vkey::Up, false, false, true);
    tap(vkey::Up, false, false, false, false);
    CHECK(!menu.poll(event));
    tap(vkey::Tab, true);
    tap(vkey::Return, false);
    tap(vkey::Space, false);
    CHECK(menu.poll(event) && event.kind == KeyEvent::Kind::Key && !event.screenScoped && event.vk == vkey::Tab);
    CHECK(!menu.poll(event));
    tap(vkey::Up, true);
    KeyboardHookTest::setPolicyAt(menu, NativeKeyPolicy::scopedPageNavMenuOnly(), t);
    CHECK(!menu.poll(event));  // stale scoped Up discarded on policy change
    for (const auto vk : {vkey::PageUp, vkey::PageDown}) {
      tap(vk, true);
      CHECK(menu.poll(event) && event.kind == KeyEvent::Kind::Key && event.screenScoped && event.vk == vk);
    }
    for (const auto vk : {vkey::Left, vkey::Up, vkey::Return, vkey::Backspace, vkey::Space}) tap(vk, false);
    tap('A', false);
    tap(vkey::PageUp, true);
    tap(vkey::Shift, false);
    tap(vkey::Tab, true, true);
    CHECK(menu.poll(event) && event.kind == KeyEvent::Kind::Key && event.screenScoped && event.vk == vkey::PageUp);
    CHECK(menu.poll(event) && event.kind == KeyEvent::Kind::Key && !event.screenScoped && event.shift);
    CHECK(KeyboardHookTest::key(menu, vkey::PageDown, true, false, false, false, true, false, t + 10));
    CHECK(KeyboardHookTest::key(menu, vkey::PageDown, true, false, false, false, true, false, t + 11));
    CHECK(menu.poll(event) && event.kind == KeyEvent::Kind::Key && event.screenScoped && !event.repeat);
    CHECK(menu.poll(event) && event.kind == KeyEvent::Kind::Key && event.screenScoped && event.repeat);
    CHECK(KeyboardHookTest::key(menu, vkey::PageDown, false));
    tap(vkey::PageUp, true);
    menu.setInGame(true);
    CHECK(!menu.poll(event));  // stale scoped PageUp discarded when entering match
    tap(vkey::PageUp, true);
    CHECK(menu.poll(event) && event.kind == KeyEvent::Kind::Key && !event.screenScoped);
  }

  return failures != 0;
}
