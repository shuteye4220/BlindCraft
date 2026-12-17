# StarCraft Access (原版 "星际争霸无障碍辅助程序基础版") — analysis of the abandoned beta

This file records what the last public build of the Starcraft Access beta does and how it is put together. It is based on the files in `starcraftAccess-latest.7z`. Nothing was executed: everything below comes from the shipped text files, the PE headers, the import tables, the embedded strings and spot disassembly of `BWAccessibility.exe`.

The goal is a clean-room rewrite. The original author published no source and no licence, so the new project should copy **behaviour** (what the player hears and which keys do what), not code or verbatim text.

## 1. What is in the archive

The folder name translates to "StarCraft accessibility assistant — basic edition". The README and changelog are in Chinese, and the instructions refer to "the two archives in the group" (a QQ/WeChat chat group). The author is not named anywhere in the files.

| File | What it is |
|---|---|
| `BWAccessibility.exe` | **The mod itself.** A 32-bit console program, MSVC 2022 (linker 14.43), built 2025-05-16. PDB path `C:\Users\Administrator\source\repos\BWAccessibility\Release\`. |
| `bwapi-data/BWAPI.dll` | Stock **BWAPI 4.4.0** release build (2019-03-12, `C:\projects\bwapi\...`). Unmodified upstream binary. |
| `bwapi-data/BWAPId.dll` | Stock BWAPI 4.4.0 debug build. Not needed at runtime; 1.8 MB of dead weight. |
| `bwapi-data/bwapi.ini` | Mostly BWAPI defaults. Windowed 640×480, `shared_memory = ON` (needed for client mode), console auto-attach on, `[ai]` points at an ExampleAIModule that is not shipped (irrelevant, see §2). |
| `bwapi-data/data/Broodwar.map` | Symbol map of StarCraft 1.16.1 that ships with BWAPI. Used by BWAPI, not by the mod. |
| `bwapi-data/Lang/{en,zh,es}.lang` | UI strings, 379 lines each, `KEY=value` with `{0}`-style placeholders. |
| `bwapi-data/Config/tts_settings.cfg` | `TTS_ENGINE=1`, the last speech engine chosen. A `language_settings.cfg` is written next to it at runtime. |
| `nvdaControllerClient.dll` | NVDA controller client, 32-bit, NVDA 2024.4.2. |
| `BoyCtrl.dll`, `BoyCtrl-x64.dll` | SDK of the Chinese **Boy (保益) screen reader**, v1.7.0.0. |
| `ZDSRAPI.dll`, `ZDSRAPI_x64.dll`, `ZDSRAPI.ini` | SDK of the Chinese **ZDSR (争渡) screen reader**, v1.0.0.1. |
| `speech.dll` | The author's own tiny wrapper (PDB `repos\speech1`). It loads `ZDSRAPI.dll` with `LoadLibraryW` and re-exports `InitTTS`, `Speak`, `StopSpeak` and `GetSpeakState` with stdcall names. |
| `fmod.dll` | FMOD Core 2.3.2. Only used to play SAPI speech (see §4). |
| `使用说明.txt` | Setup instructions (translated in §6). |
| `更新日志.txt` | Changelog, 2025-04-19 to 2025-05-16. |
| `游戏快捷键.txt` | Key reference and gameplay tips (translated in §5). |

The x64 SDK DLLs are never loaded, because the exe is 32-bit. They can be dropped.

## 2. Architecture

```
BWAccessibility.exe (32-bit console app, BWAPI *client*)
 ├─ launcher: CreateProcessA("StarCraft.exe", CREATE_SUSPENDED)
 │            VirtualAllocEx + WriteProcessMemory + CreateRemoteThread(LoadLibraryA,
 │            "bwapi-data/BWAPI.dll") → ResumeThread
 ├─ BWAPI client library (statically linked BWAPIClient 4.4.0)
 │     shared memory "Local\bwapi_shared_memory_<pid>" / "..._game_list"
 │     named pipe   "\\.\pipe\bwapi_pipe_<pid>"
 ├─ input: BWAPI key state + GetAsyncKeyState for Shift/Ctrl/1–9,
 │         processed only while GetForegroundWindow() is the StarCraft window
 ├─ speech router: NVDA | SAPI5 | Boy | ZDSR  (F12 cycles them)
 └─ localisation: Lang/*.lang, Ctrl+L cycles, Ctrl+G dumps missing keys
```

Points that matter for the rewrite:

- **It is a BWAPI client, not an AI module.** The mod runs in its own process and talks to the game through BWAPI's shared-memory/pipe protocol, which is why `bwapi.ini` has `shared_memory = ON`. The upside is that a crash in the mod doesn't take StarCraft down, and the mod can be restarted. The downside is a frame or so of extra latency, and the mod has to reconnect when the game restarts. The strings `CONNECT_LOST`, `RECONNECTING` and "Optimised the connection to StarCraft" in the 05-15 changelog show the author fought with this.
- **It has its own injector** rather than relying on Chaoslauncher. On start it looks for an existing StarCraft window (`FindWindowA("SWarClass")`), closes it with `PostMessageW(WM_CLOSE)`, and falls back to `TerminateProcess` (`CLOSE_EXISTING_STARCRAFT`, `CLOSE_FAILED`, `MANUAL_CLOSE_REQUIRED`). Then it launches the game suspended and injects BWAPI. This is the standard `LoadLibrary` injection pattern.
- **Input is read from game key state, not hooked.** `GetAsyncKeyState` appears at only five call sites (Shift, Ctrl, and a loop over `'1'`–`'9'` for control groups). The other keys are most likely read through BWAPI's `Game::getKeyState`, which reflects what StarCraft sees. Nothing in the imports suggests the mod swallows keystrokes (no keyboard hook, no `SetWindowsHookEx`). **So the mod's keys probably reach StarCraft too.** Several of them are also native StarCraft hotkeys (A attack, P patrol, B build, S stop, M move), so the two may act at the same time. This needs testing with the original, and it is the first design decision for the rewrite (§8).
- **Orders go through BWAPI's command API.** RTTI names like `executeGatherCommand(BWAPI::Position)` and lambdas over `BWAPI::UnitInterface*` show that orders are issued with `unit->gather()`, `attack()` and so on, at pixel `Position`s (`Point<int,1>`), rather than by faking mouse clicks.

## 3. Interaction model (reconstructed from keys, help strings and the changelog)

The mod has a **virtual focus point** on the map, separate from StarCraft's own camera and mouse, plus a set of **modes**. Tab and Shift+Tab cycle the modes.

| Mode | Key | What it does |
|---|---|---|
| Navigation | C | Arrows move the focus across the map and announce what is there ("Empty, X:…, Y:…", or a unit). **W** cycles the navigation filter: default (step through the map), buildings (jump to own buildings), enemies (jump to enemies). In filtered modes the arrows jump to the nearest match in that direction ("No enemy to the left"). |
| Selection | X | Up/Down browse units in the current category; Left/Right switch category (by unit type, e.g. "SCV, 3/12, 12 units total"). Space adds/removes a unit from the selection, Ctrl+A adds the whole category, Backspace clears. Each entry reads type, index, health, position, and "already selected". |
| Command | — | With units selected and the focus on a target point: **A** attack-move, **M** move, **S** stop, **P** patrol, gather when the focus is on minerals/gas. |
| Building | B | Lists the buildings the selected worker can make, with mineral/gas cost. Space places it at the focus point ("Cannot build here", "Need worker unit to build"). Left/Right shift the build position. |
| Unit actions | Enter | Opens an action list for the selection: Move, Stop, Attack, Gather, Build, Patrol, Train, Research. Several selected production buildings are shown side by side, and Left/Right switch building ("Factory, 2 of 3 buildings"). |
| Training | from actions | Lists trainable units with mineral/gas/supply cost. Space queues one ("Insufficient supply", "Insufficient resources"). |
| Research | from actions | Up/Down choose; Left/Right switch between tech and upgrades, with level shown as "Level 1/3". Enter starts it. |

Global keys:

| Key | Function |
|---|---|
| F12 | Cycle speech engine (NVDA → SAPI5 → Boy → ZDSR); saved to `tts_settings.cfg` |
| Ctrl+L | Cycle language; saved since the 05-16 build |
| Ctrl+G | Write untranslated keys to a file (`GEN_LANG_FILE`) |
| Ctrl+Enter | Pause/resume the game |
| R | Status: minerals, gas, supply used/max |
| H | Help for the current mode |
| Ctrl+1–9 / 1–9 | Set / recall control groups ("Set group 1, containing 4 units") |
| Ctrl+T/Y/U, T/Y/U | Save / jump to three bookmarked focus points |
| Esc | Leave training/actions back to navigation |

Automatic announcements, all spoken through the active speech engine:

- Game start with map name; "Match started, X vs Y"; victory; defeat.
- Construction complete, unit lost, enemy unit discovered.
- Started building / training / researching / upgrading.
- Chat messages ("Player X says…"), player left, game saved.
- "Nuclear launch detected at X:…, Y:…".
- StarCraft window gained/lost focus.

Unit status for the selected unit: building/constructing, training X, researching, upgrading, morphing into X, gathering minerals/gas, returning cargo, attacking, moving, repairing, patrolling, idle.

Coordinates are spoken as raw numbers. Whether they are pixels or tiles still needs checking in-game: the type is pixel `Position`, but the spoken value may be divided down.

## 4. Speech and audio

There are four engines behind one interface:

1. **NVDA** via `nvdaControllerClient.dll` (`testIfRunning`, `speakText`, `cancelSpeech`). Braille (`brailleMessage`) is exported but not used.
2. **SAPI 5** via COM (`CLSID_SpVoice`, `CLSID_SpStream` over `CreateStreamOnHGlobal`). The voice is rendered into memory, then played with **FMOD** as raw 16-bit mono PCM at 22,050 Hz (`FMOD_OPENMEMORY|FMOD_OPENRAW`). The reason is probably instant interruption: stop the FMOD channel instead of fighting SAPI's async queue. This is FMOD's only job in the mod.
3. **Boy** via `BoyCtrl.dll`, imported by ordinal (`#1`, `#4`, `#7`, `#9`, likely Initialize/Speak/Stop/Uninitialize).
4. **ZDSR** via the author's `speech.dll` shim.

There are **no sound cues**. Every bit of information is spoken text, so the only "audio design" is StarCraft's own sounds. That is the biggest gap between this mod and a good audio-game RTS.

JAWS, Narrator and anything on Linux (speech-dispatcher / Orca under Wine) are not supported.

## 5. Gameplay notes from `游戏快捷键.txt` (translated and condensed)

- Training, gathering and attacking are all "select, then act". For example, to make a Marine: select the Barracks, press Enter, arrow to Train, Space, arrow to Marine, Space.
- To build: X for selection mode, select an SCV, move the focus to open ground, B, choose a building, Space.
- **Known bug:** with two SCVs selected, only one goes to build. The author meant to fix it.
- A worker that is mid-construction ignores new orders. The author's workaround is one control group per worker (Ctrl+1, Ctrl+2) and hopping between them.
- A building that isn't finished can't train. Check its health in selection mode.
- Typical army flow: put the army in group 3 and send it out while groups 1 and 2 keep building at home.

## 6. Setup notes from `使用说明.txt` (translated and condensed)

- Requires a working StarCraft **1.16.1** folder that the community passed around in the same chat group. Run `RegSetup.exe` if the game won't start; that writes the registry keys a CD install would create.
- Set `StarCraft.exe` to Windows XP SP3 compatibility mode with "Run in 640×480".
- Keep the game **off drive C:** and on a path with **no Chinese characters**, because of permissions and ANSI path handling (`CreateProcessA`, `GetFullPathNameA`). Run as administrator if the injector fails.
- Copy every mod file into the StarCraft folder and run the launcher. (The README calls it "星际争霸启动程序.exe"; in this build it is `BWAccessibility.exe`.)

## 7. Limitations and bugs to fix in the rewrite

1. **Keys collide with StarCraft hotkeys** (A/P/B/S/M and others) and probably reach the game as well.
2. **Translation gaps that break play.** There is no Zerg **Larva** or **Egg**, so Zerg production is likely unusable, and no Shuttle, Interceptor, Spider Mine, Infested Terran, Infested Command Center, Optical Flare, Healing, Ion Thrusters, Charon Boosters, and more. A missing key is spoken as `[MISSING_KEY: …]`. The rewrite should take names from `BWAPI::UnitType::getName()` and treat translations as overrides.
3. **The campaign is unsupported.** A workaround was posted in the forum thread.
4. **Multi-worker build bug** (§5).
5. **Positions are bare coordinates.** Nothing like "two screens north-east of your main base", no distance, no clock direction.
6. **No sound design**: no earcons, no stereo panning of events, no sonified minimap, no "attack here" cue.
7. **Path handling is ANSI**, which breaks on non-ASCII paths. Use the wide (`W`) APIs throughout.
8. **Windows-only, 32-bit, MSVC only.** No Wine/Linux speech output.
9. Ships an unused debug DLL and x64 SDK DLLs, plus a proprietary FMOD runtime just to play SAPI audio.

## 8. Plan for the open rewrite

**Name and licence.** Pick a new name (for example "Brood War Access") so it can't be confused with the original, and credit "Starcraft Access by an anonymous author" as inspiration. MIT or GPL-3.0. Keep BWAPI (LGPL-3.0) and the NVDA client (LGPL-2.1) as separate DLLs so they stay compatible with either.

**Contact the author first.** Post in the audiogames.net thread to ask whether the source still exists or whether they would publish it. Even if they don't, they may be happy to see it continued.

**Stack**

- C++20, CMake, 32-bit target (BWAPI 4.4 and StarCraft 1.16.1 are x86). Build with MSVC on Windows. MinGW-w64 i686 cross-builds from Arch are worth trying later.
- **AI-module vs client.** Start as a BWAPI **client**, like the original. It's more forgiving while developing (restart the mod without restarting the game), and it later allows a pluggable backend such as BWRAPI for Remastered or OpenBW.
- **Speech: Prism** (a cross-platform screen-reader bridge, used by the KOTOR accessibility mod) **or Tolk** (Windows: JAWS, NVDA, SAPI and others). Check whether either covers ZDSR before dropping its backend. Keep Boy as an optional backend for Chinese users. Under Wine, add a backend that sends text to speech-dispatcher on the host, so Orca users on Arch hear it natively.
- **Audio: miniaudio** (public domain, header-only) instead of FMOD, for earcons and stereo-panned event cues.
- **Input:** a low-level keyboard hook (or subclassing the StarCraft window from a small injected helper) so the mod can **consume** its own keys. Alternatively, put everything behind one modifier key and leave StarCraft's hotkeys alone. This is the first prototype to build.

**Code layout**

```
src/
  core/        game-state snapshot, event diffing (unit created/destroyed/seen)
  backend/     IGameBackend → bwapi_client (1.16.1), later bwrapi / openbw
  ui/          modes (navigation, selection, build, actions, train, research),
               focus cursor, bookmarks, control groups
  speech/      ISpeech → prism | tolk | nvda | sapi | boy | speechd(wine)
  audio/       earcons, panning by on-screen/map position
  i18n/        .lang loader (same KEY=value format), fallback to BWAPI names
launcher/      injector (wide-char paths, no admin needed in user-writable dirs)
lang/          en, zh, es, fr … (rewritten, not copied)
docs/          this file, key reference, setup on Windows + Wine
```

**Milestones**

1. Launcher + BWAPI client connection + speech. Announce game start, resources (R) and events.
2. Focus cursor with navigation filters and selection mode. Keys must not leak into the game.
3. Commands (attack-move, move, stop, patrol, gather), building, training and research, including Zerg larva.
4. Audio layer: earcons per event type, stereo panning by map x, pitch by map y (perfect pitch helps here).
5. Relative descriptions ("near your natural expansion"), using BWEM or BWAPI regions.
6. Campaign support, Wine/Linux speech backend, installer.

## 9. Still to check against the original in-game

- Whether the mod's letter keys also trigger StarCraft's hotkeys.
- How far one arrow press moves the focus (a tile? 32 px?), and whether spoken coordinates are pixels or tiles.
- How "enemy discovered" is throttled (it could easily spam).
- What the Boy ordinals `#1`, `#4`, `#7`, `#9` map to. Low priority.
