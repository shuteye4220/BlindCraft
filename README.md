# BlindCraft

BlindCraft makes **StarCraft: Brood War 1.16.1** playable without sight. It
uses speech through your screen reader, short positional sounds, and a
keyboard layer that StarCraft doesn't also react to.

It continues the abandoned Starcraft Access beta, rewritten from scratch as
open source. Status: **early**. It builds, but hasn't been played much yet.
Bug reports from real games are very welcome.

## What it does

- **Install from your CDs or disc image files without Blizzard's setup
  program.** A spoken install assistant copies the game off the StarCraft and
  Brood War discs or their `.iso`/`.bin` images (read directly, no mounting),
  runs Blizzard's 1.16.1 patch (checking its signature), stops it from
  updating further, and puts BWAPI in place.
- **Game setup without StarCraft's menus.** Pick a custom game against the
  computer, or host or join a LAN game. Choose the map from your `maps`
  folder, your race, your opponents and the game type. BWAPI then clicks
  through StarCraft's menus for you. F9 at StarCraft's menus brings the setup
  back between games.
- **Map cursor.** Arrow keys move tile by tile. Each step plays a tone:
  - **Pitch is the row.** North is high, south is low, two octaves in exact
    semitones, so with perfect pitch you can tell the row.
  - **Left/right pan is the column.**
  - **Timbre is the terrain:** low ground, high ground, cliff or water,
    unexplored.
  - A short chime follows when something is on the tile: yours, an enemy, or
    a resource.

  Ctrl+arrows jump to the next object in that direction. W filters what you
  step through: buildings, units, enemies, resources, idle workers. The
  StarCraft camera follows the cursor, so the game's own sounds come from
  around it.
- **Places in words.** For example "12 tiles north-east of your base" rather
  than bare coordinates (coordinates are optional).
- **Selection mode** (Tab). Browse your units by category, select with
  Space, and use control groups 0 to 9.
- **Orders.** A attack, M move, P patrol, S stop, D hold, G right-click,
  each aimed at the cursor. Hold Shift to queue them.
- **Action menu** (Enter). Orders, training, research, upgrades, add-ons,
  morphs, spells and toggles (siege, burrow, cloak, lift and land, unload,
  rally point, cancel) for whatever is selected.
- **Build menu** (B). Picks the nearest free worker if you haven't selected
  one, and finds the nearest valid spot near the cursor.
- **Production menu** (F). Train, research or upgrade anything from
  anywhere, without selecting the building. It picks the building with the
  shortest queue, and uses larva for Zerg.
- **Announcements.**
  - Units ready, buildings done, losses, kills and enemies spotted are
    grouped, for example "3 Marines ready".
  - "Under attack" comes with an alarm panned towards where the fight is.
  - Also: supply blocked, idle workers, research done, nuclear launch, chat
    and players leaving.
- **Speech.**
  - Screen readers: NVDA (with braille), JAWS and others through Tolk,
    ZDSR, Boy.
  - SAPI voices on Windows.
  - Speech Dispatcher when running under Wine on Linux (experimental), so
    Orca users hear their usual voice.
- **Bug reports.** Ctrl+Shift+F2 saves the last five minutes (keys, orders,
  what your units did, what was said) to a file and the clipboard, ready to
  paste into an issue.
- **Translations.** Plain `lang/*.lang` files: English, Spanish (Spain and
  Latin America), German, French, Brazilian Portuguese, Polish, Italian,
  Russian, Korean, Simplified and Traditional Chinese, and Japanese. All but
  English and Spanish are machine translations awaiting a native speaker's
  review; corrections are very welcome. Ctrl+G lists what's left to
  translate.

See [docs/KEYS.md](docs/KEYS.md) for every key, and
[docs/SETUP.md](docs/SETUP.md) to install.

## Building

Windows, Visual Studio 2022 or its Build Tools, CMake 3.20 or newer:

```
cmake -S . -B build -A Win32
cmake --build build --config Release
```

`build/Release` then holds `BlindCraft.exe`, `lang/` and `bwapi-data/bwapi.ini`.
GitHub Actions builds the same thing on every push; the zip is on each run's
page.

Core unit tests (any OS):

```
cmake -S . -B build-tests -DBLINDCRAFT_TESTS_ONLY=ON
cmake --build build-tests && ctest --test-dir build-tests
```

## Layout

```
src/core/      portable logic with unit tests: lang files, settings, directions, batching
src/platform/  Windows: launcher and BWAPI injection, keyboard hook, Wine helpers
src/speech/    speech backends
src/audio/     synthesised earcons (miniaudio)
src/setup/     the game setup menu and bwapi.ini writer
src/game/      everything during a match: cursor, selection, menus, orders, announcements
lang/          translations
data/          bwapi.ini shipped to StarCraft\bwapi-data
docs/          keys, setup, settings, and the analysis of the original mod
```

Licence: MIT. Third-party parts are listed in [THIRD_PARTY.md](THIRD_PARTY.md).
