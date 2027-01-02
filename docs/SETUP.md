# Installing BlindCraft

You need **StarCraft: Brood War 1.16.1**, installed from the original CDs
and patched to 1.16.1. The free and Remastered versions from Battle.net
don't work: BWAPI only supports 1.16.1.

## 1. StarCraft 1.16.1

### The easy way: BlindCraft's install assistant

Blizzard's own setup program can't be used with a screen reader, so
BlindCraft has its own spoken install assistant. Unzip BlindCraft anywhere
and run `BlindCraft.exe`. If StarCraft isn't installed, it offers to install
it. You can also start it yourself with `BlindCraft.exe --install`.

It walks you through these steps:

1. **Folder.** Choose where StarCraft goes: `C:\Games\StarCraft`, one in
   your user folder, or one you type. Only English letters work, because
   StarCraft 1.16.1 can't open other paths.
2. **StarCraft disc.** Insert it, or use a **disc image file** instead (see
   below). The assistant copies `INSTALL.EXE` in as `StarCraft.mpq`, checks
   it really is the StarCraft archive, then takes the game files out of it.
   It also copies the maps from the disc.
3. **Brood War disc.** The same, ending with `BroodWar.mpq`.
4. **Patch to 1.16.1.** It looks for Blizzard's Brood War patch,
   `BW-1161.exe`, in your Downloads folder, BlindCraft's folder and the
   StarCraft folder. If it isn't there, it offers to download it from the
   Internet Archive. It only runs the file if it matches the known
   `BW-1161.exe` exactly (or carries Blizzard's signature), and reads the
   patch's windows aloud. The patch works in two steps: `BW-1161.exe` checks
   the game, then Blizzard's `BNUpdate.exe` applies the update. Both work
   offline from the downloaded file. When the patch finishes it starts
   StarCraft; BlindCraft closes that again. Blizzard's own logs
   (`prepatch.log` and others) are copied into `BlindCraft-install.log`, and
   the version is then checked.
5. **BWAPI.** It copies `BWAPI.dll` and `bwapi.ini` from BlindCraft's
   `bwapi-data` folder into the game, and remembers the game folder.

Then the game setup menu opens and you can play.

### Using disc images instead of the CDs

Rip each CD once to an image file, then you never need the discs again.
BlindCraft reads the images itself: no mounting, no virtual drive, no admin
rights, and it works under Wine too.

- **Formats:** `.iso` and `.img` (2048-byte sectors), and raw `.bin` (from
  bin/cue rips) and `.mdf` (2352-byte sectors).
- **Finding them:** put the images in your Downloads, Desktop or Documents
  folder, or in a folder directly inside one of those. The assistant then
  offers them by name. Otherwise choose "Type the path of a disc image file"
  and paste the full path (quotes are fine).
- **Making them:**
  - On Windows, a free tool such as ImgBurn ("Create image file from disc")
    makes `.iso` files.
  - On Linux, run `dd if=/dev/sr0 of=starcraft.iso bs=2048 status=progress`
    for each disc.

Everything the assistant does is written to `BlindCraft-install.log` in the
game folder. If it says files are missing from a disc, please send that log
to the project, because disc editions differ.

The assistant doesn't ask for your CD keys, because single-player games don't
need them. Keep them handy anyway: if StarCraft asks for one (for example for
LAN play), please report it so the assistant can handle that step too.

### Doing it by hand

1. Install StarCraft, then Brood War, from the CDs.
2. Copy `INSTALL.EXE` from the Brood War CD into the StarCraft folder and
   rename it `BroodWar.mpq`. Do the same with the StarCraft CD's
   `INSTALL.EXE`, renamed `StarCraft.mpq`.
3. Install the 1.16.1 patch, `BW-1161.exe`. The patch itself works offline.
   Don't choose Battle.net in StarCraft afterwards: that offers updates past
   1.16.1, which BWAPI can't use.

Under Wine on Linux, the Lutris script "StarCraft: Brood War Classic" does
the same.

## 2. BWAPI.dll

The Windows package from GitHub Actions already includes `BWAPI.dll`, and
the install assistant puts it in place. If yours doesn't have it:

BlindCraft talks to the game through BWAPI 4.4.0. Install BWAPI 4.4.0 from
its [release page](https://github.com/bwapi/bwapi/releases/tag/v4.4.0). Then
copy `Starcraft\bwapi-data\BWAPI.dll` from the BWAPI install folder to:

```
StarCraft\bwapi-data\BWAPI.dll
```

The `BWAPI.dll` that came with the old Starcraft Access beta is the same
official 4.4.0 file and also works. Each time it starts StarCraft, BlindCraft
copies `BWAPI.dll` from its own `bwapi-data` folder if the StarCraft folder
doesn't have one.

### The Visual C++ runtime

`BWAPI.dll` needs Microsoft's Visual C++ 2015-2022 runtime, **32-bit (x86)**,
even on 64-bit Windows. A fresh Windows install, LTSC editions especially,
often doesn't have it. BlindCraft checks for it before starting StarCraft. If
it's missing, BlindCraft offers to download `vc_redist.x86.exe` from Microsoft,
check that Microsoft signed it, and install it quietly. Windows asks for
permission once. You can also install it yourself from
<https://aka.ms/vs/17/release/vc_redist.x86.exe>.

## 3. BlindCraft

Unzip the BlindCraft package **into the StarCraft folder**, so that
`BlindCraft.exe` sits next to `StarCraft.exe`. The package's
`bwapi-data\bwapi.ini` replaces BWAPI's. If you already have one, BlindCraft
only needs `shared_memory = ON` in `[config]`. Its game setup rewrites the
`[auto_menu]` section.

For speech you need one of these:

- **NVDA:** `nvdaControllerClient.dll` is in the package. Leave it next to
  `BlindCraft.exe`.
- **JAWS and other screen readers:** put `Tolk.dll` and its helper DLLs
  next to `BlindCraft.exe`.
- **ZDSR:** works on its own when ZDSR is installed and running. For a
  portable ZDSR, put its `ZDSRAPI.dll` next to `BlindCraft.exe`.
- **Boy:** put `BoyCtrl.dll` next to `BlindCraft.exe`. The one from the old
  mod works.
- **No screen reader:** Windows' SAPI voices are used automatically.

## 4. Playing

Run `BlindCraft.exe`. It speaks, then opens the **game setup**:

| Choice | What happens |
|---|---|
| Campaign | Choose one of the six episodes. BlindCraft goes to it through StarCraft's menus; with several player names you choose yours first. |
| Custom game against the computer | Choose map, race, number of opponents, their race, game type (Melee, Free For All or Use Map Settings: StarCraft only offers One on One and team types in multiplayer), then Start. |
| Host a LAN game | Choose map, race, game type (One on One, Top vs Bottom and Team Melee as well), and how many players to wait for. |
| Join a LAN game | Joins the first LAN game it finds. |
| StarCraft's own menus | BWAPI doesn't click anything; BlindCraft reads the menus aloud (see [KEYS.md](KEYS.md)). Use this for saved games, player names and Battle.net. |
| Play again | Repeats your last settings. |

BlindCraft starts StarCraft, BWAPI clicks through the menus, and the match
begins. After a match, press **Enter** at the score screen; BWAPI then starts
the next match with the same settings. Press **F9** at StarCraft's menus to
change the settings; BlindCraft restarts StarCraft with them.

If you start StarCraft yourself (for example with Chaoslauncher and the BWAPI
injector), start BlindCraft afterwards and it just connects. Use
`BlindCraft.exe --setup` to change the game settings in that case.

## Under Wine (Linux)

Run it from a terminal in the StarCraft folder:

```
wine BlindCraft.exe
```

- **Speech:** BlindCraft notices Wine and speaks through your Linux Speech
  Dispatcher (`/usr/bin/spd-say`), the same voice Orca uses. This is
  experimental. If it stays silent, set `speech = sapi` or
  `console_echo = on` in `blindcraft.ini`; with echo on, Orca reads
  BlindCraft's lines in the terminal.
- **Keyboard:** BlindCraft's keys work while the StarCraft window has focus.

## Troubleshooting

| Problem | Fix |
|---|---|
| "StarCraft 1.16.1 was not found" | Put BlindCraft in the StarCraft folder, or set `starcraft_path` in `blindcraft.ini`. |
| "Data File Error ... arr\\mapdata.dat" or "arr\\sfxdata.dat" | StarCraft is running without Brood War because the CD key files are missing. BlindCraft asks for your CD key before starting StarCraft; see [KEYFILES.md](KEYFILES.md). |
| "Data File Error ... font\\font.gid" | Windows is using UTF-8 (or an Asian code page) for non-Unicode programs. Run `intl.cpl`, Administrative tab, Change system locale, uncheck "Beta: Use Unicode UTF-8 for worldwide language support" (or pick an English locale), and restart Windows. BlindCraft warns about this before starting StarCraft. |
| "StarCraft could not load BWAPI.dll" | Install the 32-bit Visual C++ runtime (see above). |
| "Could not load BWAPI" | Check `bwapi-data\BWAPI.dll`. Some antivirus programs block DLL injection; allow `BlindCraft.exe`. |
| Version warning | Re-apply the 1.16.1 patch while offline. |
| Keys do nothing in a match | Make sure the StarCraft window has focus. F11 may be on: press it again. |
| My chat isn't sent | Use Shift+Enter, not Enter. |
