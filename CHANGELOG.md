# Changelog

Release notes are taken from the section matching the tag.

## v0.1.0-alpha.1

The first test build. Nobody has played a full match with it yet, so expect
rough edges. Please report what breaks, what sounds wrong and what is
missing.

### Install

1. Download `BlindCraft-v0.1.0-alpha.1-windows-x86.zip` below and unzip it
   anywhere, for example to your Desktop.
2. Run `BlindCraft.exe`. If StarCraft 1.16.1 isn't installed, BlindCraft
   offers its **install assistant**. It needs your StarCraft and Brood War
   CDs (or disc images), installs the game without Blizzard's inaccessible
   setup program, patches it to 1.16.1 and adds BWAPI.
3. The **game setup** menu then lets you pick a custom game against the
   computer, or a LAN game. Press H in a match for help.

Full instructions are in `docs/SETUP.md`, and every key is in `docs/KEYS.md`.

### What's in it

- Install assistant for the StarCraft and Brood War CDs.
- Accessible game setup: map from your maps folder, race, opponents, game
  type, LAN host and join. F9 at StarCraft's menus brings it back.
- Map cursor with positional sounds:
  - pitch is the row
  - pan is the column
  - the type of sound is the terrain
- Navigation filters, selection mode, control groups and bookmarks.
- Orders, the action menu, the build menu (picks a free worker and a spot)
  and the production menu, with Zerg larva support.
- Grouped announcements, under-attack alerts, supply blocked, idle workers.
- Chat (Shift+Enter) that actually reaches other players.
- Speech:
  - NVDA (with braille)
  - Tolk
  - ZDSR
  - Boy
  - SAPI
  - Speech Dispatcher under Wine (experimental)

### Included

- `BWAPI.dll`: the official, unmodified BWAPI 4.4.0, LGPL-3.0.
- `nvdaControllerClient.dll`: from NV Access, LGPL-2.1.

### Known gaps

- Untested with real discs. If the install assistant says files are
  missing, send `BlindCraft-install.log` from the game folder.
- Campaigns and Battle.net still need StarCraft's own menus.
- Only English is included so far.
