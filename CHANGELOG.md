# Changelog

Release notes are taken from the section matching the tag.

## v0.1.0-alpha.45

- **Footsteps and engine sounds**: the units you command make a sound while
  they move, so you hear them set off, travel and stop. Walkers step in time
  with their speed (taps for infantry, claw ticks for Zerglings and small
  Zerg, thuds for tanks and other big units); hovering units hum and flying
  ones rush through the air, rising in pitch with speed. Each group is one
  sound, panned toward it and quieter with distance. Enemies you can see
  moving on your square or the ones next to it are heard too, with a low
  undertone. F10, Settings, Sounds, "Footsteps and engines" switches each
  on or off and sets the volume. First version: tell us what's too loud,
  too busy or hard to tell apart.

## v0.1.0-alpha.44

- **Bug reports: Ctrl+Shift+F2.** Press it right after something goes wrong:
  BlindCraft saves the last five minutes to `reports\` next to
  BlindCraft.exe and copies it to the clipboard to paste into a chat or a
  GitHub issue. It has every key and order (and what StarCraft answered),
  what the units you commanded actually did, everything BlindCraft said,
  and a snapshot of who you command and the ground under them. Nothing is
  kept on disk until you ask.
- **Getting out of transports works**: "Unload from Shuttle 1" over a cliff,
  water or a building used to do nothing; now the Shuttle (Dropship,
  Overlord) moves to the nearest open ground and lets the unit out, trying
  again if StarCraft balks, and you hear when it's out or why it couldn't.
  "Fly there and unload" also picks open ground and checks everyone got out.
- **Orders to units inside a transport**: a build order to a Probe, SCV or
  Drone in a transport drops it off by the building's spot, then it builds
  ("Probe 3 gets out of Shuttle 1 first, then builds Pylon"). Move and
  attack orders have the transport carry it there and let it out. Before,
  StarCraft ignored them, or BlindCraft said there was no ground path.
- Fixed: with unit voices off (or StarCraft's voices unreadable), giving an
  order could freeze or crash BlindCraft.

## v0.1.0-alpha.43

- **Every language StarCraft comes in**: German, French, Brazilian
  Portuguese, Polish, Italian, Russian, Korean, Simplified Chinese,
  Traditional Chinese and Japanese, alongside English and the Spanish (Spain
  and Latin America) contributed by sanslash332. Ctrl+L switches. Unit,
  building, ability and upgrade names follow each language's StarCraft names
  as far as known. These ten are machine translations by Claude and have not
  yet been checked by native speakers, so please report anything that reads
  wrong.
- **Plurals for each language**: counts use the right form, including the
  separate 2-4 forms of Polish and Russian ("2 Larwy", "5 Larw") and no
  plural at all in Chinese, Japanese and Korean.
- A new test checks that every language file keeps each line's {0}, {1}
  placeholders, so a translation can't silently drop a number.

## v0.1.0-alpha.42

- **Fog of war memory, as in StarCraft**: resources on explored ground and
  enemy buildings you've seen are remembered when out of sight. Square
  summaries say what was "seen earlier" there, and the resource and enemy
  square lists (Shift+Page, Ctrl+Page) include them. Before, BlindCraft only
  described what was in sight right now.

## v0.1.0-alpha.41

- **Building placement sound**: when a build order is accepted, StarCraft's
  own placement sound for that building's race plays, panned toward the
  spot, as in StarCraft when you place a building. It can be changed or
  turned off in F10, Settings, Sounds ("Building placed").

## v0.1.0-alpha.40

- **StarCraft's own sounds for BlindCraft's cues**: menu movement, choosing,
  mode changes and errors use StarCraft's menu, swish and buzz sounds from
  your own StarCraft files. F10, Settings, Sounds lets you pick a StarCraft
  sound for every cue by ear (orders, alerts, the building chime, the map
  edge...), go back to BlindCraft's tone, or switch them all off. Position
  sounds stay tones.

## v0.1.0-alpha.39

- **Groups spread out when they move**: each unit gets its own spot on the
  square, biggest nearest the middle, instead of all aiming at one point
  where big units like Archons jammed and stopped.
- **Moves are followed through**: you hear when everyone has arrived, or
  who stopped short, how far and in which direction, and why; ground units
  that can't reach a place on foot are told so and not sent.
- **Load just one unit**: "Load the target" loads the unit you chose with
  Tab; "Load everyone of yours on this square" is now a separate order.
- **Auto-merge helper** (optional): idle High Templar or Dark Templar on
  the same square merge two by two.

## v0.1.0-alpha.38

- **Mind Controlled Drones and Zerg buildings**: the building layer follows
  the race of the building or worker you've chosen (creep for Zerg, power
  for Protoss), not only your own race.
- **Supply per race**: StarCraft keeps Zerg, Terran and Protoss supply apart.
  C reports each race you have supply in; unavailable units and "every
  larva" orders check the right race's supply and say which is short; the
  supply helper builds an Overlord, Supply Depot or Pylon for each race
  that's running low.

## v0.1.0-alpha.37

- **Mind Controlled workers build their own race's buildings** even when
  commanded together with yours: the build list now covers every kind of
  worker you command (before, it picked one race).
- **SCVs can repair**: a Repair order fixes the Tab target, or the most
  damaged machine or Terran building on your square. Repairing SCVs are
  left alone by the worker autopilot until you send them back to work.

## v0.1.0-alpha.36

- **Archons and Dark Archons in one order**: Archon Warp and Dark Archon
  Meld pair the commanded Templars nearest first (or one with your nearest
  other), and say how many are merging and who's left without a partner.
- **Spells aimed at a unit use your Tab target**, then the tile you're on,
  then anything suitable on your square. Before, they only looked at the
  exact tile, which in Sound RTS controls was the middle of the square.

## v0.1.0-alpha.35

- **Overlords as transports**: until Ventral Sacs is researched, their load
  orders say "needs Ventral Sacs, an upgrade at a Lair or Hive" instead of
  silently failing.
- **Transport messages for all transports and Bunkers**: they say what they
  carry and how much room is left alongside what they're doing, and you
  hear when one fills or empties.

## v0.1.0-alpha.34

- **Larvae**: Hatcheries, Lairs and Hives say how many larvae they have, and
  units made from larvae say how many are free. A new order, "Drone on
  every larva" (and so on for each unit), morphs all free larvae at once,
  as many as you can afford, from the Hatcheries you command first.

## v0.1.0-alpha.33

- **Loading and unloading as separate orders**, like SoundRTS: transports
  and Bunkers can load your units on the square (or the target); flying
  transports can fly to a square and unload everyone there; soldiers can
  get into the target transport or Bunker, or the nearest with room.
- **Unavailable units and buildings say why**: "needs a Machine Shop on this
  Factory", "needs a Factory", "needs ... researched", not enough minerals,
  gas or supply. (Siege Tanks come from a Factory with a Machine Shop
  add-on; the Armory is a separate building for Goliaths and vehicle
  upgrades.)

## v0.1.0-alpha.32

- **Units inside Bunkers and transports say so**: "Marine 3, in Bunker 1,
  c4". They stay in the lists, count on their transport's square, and A
  offers "Unload from Bunker 1" when you command them. Bunkers and
  transports say how many they're carrying. Tab no longer lands on units
  inside a transport.

## v0.1.0-alpha.31

- **Comsat Station and Nuclear Silo can be chosen with W.** W only listed
  buildings that train, research or upgrade; it now also lists ones that
  build add-ons or have abilities. Command the Comsat, press A until Scanner
  Sweep and Enter to scan your square; command the Silo and train a Nuclear
  Missile the same way (a Ghost then calls the strike). Add-ons are built by
  commanding the Command Center or other main building and choosing
  "Add-on" with A.
- The nuclear missile waiting in a Silo no longer counts as a soldier, a
  numbered unit or a fighter in battle summaries.

## v0.1.0-alpha.30

- **Space follows, like SoundRTS**: it says who you command and where, takes
  you to them, and keeps the view on them as they move, naming each new
  square, until you move the view yourself.
- **Markers**: Ctrl+2 to Ctrl+5 set a marker on your square (or tile), 2 to
  5 jump back to it, alongside Ctrl+Home for your base.
- **Custom keys**: F10, Settings, Key bindings lists every Sound RTS action
  with its key; choose one and press its new key (the key's old action
  moves to the freed key). Reset puts the defaults back.
- **Race check**: if StarCraft starts you as a different race from the one
  you chose, BlindCraft says so at the start and writes the game type, races
  and map to the log. (Reported: choosing Terran against a Protoss computer
  and getting Protoss. BlindCraft passes both races to BWAPI correctly; the
  likely causes are Use Map Settings maps, which fix each player's race, or
  team game types, whose setup screen BWAPI may misread. The log line will
  tell.)

## v0.1.0-alpha.29

- **Unit numbers, like SoundRTS.** Every unit keeps a number for its type
  ("Zealot 3"); a new unit takes the lowest free number. Choosing units one
  by one goes in number order and says the number instead of "3 of 10".
- **Build orders are followed through**: who is heading where, when the
  building starts ("Pylon started at c4 by Probe 12"), and when a worker
  gives up and why.
- **Worker autopilot fixes**: builders that finished or gave up far from
  home are brought back to work (before, any idle worker more than 20 tiles
  from a base was left alone); gas workers are counted for the gas building
  they actually work.
- **Worker report** (Ctrl+Shift+E): how many mine minerals and gas, then
  each other worker with what it's doing and where.
- Tab targets no longer say "enemy" twice.

## v0.1.0-alpha.28

- **One unit type at a time.** Ctrl+Shift with R to P steps through the unit
  types of that kind anywhere (all Wraiths, then all Valkyries, then the
  whole kind again); Shift with F to ; does the same on your square.

## v0.1.0-alpha.27

- **Soldier keys no longer move around.** R to P (and F to ;) each mean one
  kind of unit for every race: R basic infantry (Marine, Zealot, Zergling),
  T second infantry (Firebat, Dragoon, Hydralisk, Lurker), Y special units
  and spellcasters, U heavy ground, I light air, O heavy air, P transports
  and detectors. Before, they followed the order your units first appeared.

## v0.1.0-alpha.26

- **F9 tells you how defensible your base is.** It works out your main base
  (the connected ground at its height, on StarCraft's fine walking grid, so
  cliffs count as walls) and every way into it: "about 3 tiles wide, 9 tiles
  south-east of your base, down to low ground, square c4". It says when a
  base has no way in on foot, or is on open ground with no single ramp
  guarding it, and when a narrow way in can be held by a few units. Enter on
  a way in, or on one of the nearest expansions, takes you there.

## v0.1.0-alpha.25

- **Worker autopilot no longer sends everyone to gas.** Workers carrying gas
  home or inside the gas building weren't counted, so it kept adding more.
  They're counted now (and so are workers just sent), extra ones go back to
  minerals, and the Helpers menu sets how many per gas building: 3, 2, 1 or
  none.
- **Defend no longer wanders across the map.** Each soldier keeps a home
  spot, only takes on enemies near it, and walks back after the fight. Any
  order you give sets a new home spot.

## v0.1.0-alpha.24

- **Practice page** in the game menu (single player): StarCraft's own cheat
  codes as switches, for learning the game without being overrun:
  invincible units, fast building, no supply limit, extra resources, reveal
  the map, and stopping the computer sharing your cheats or using spells.

## v0.1.0-alpha.23

- **Defend helper** (optional, F10, Helpers): idle soldiers attack-move
  toward enemies that come close or attack their neighbours, instead of
  standing still while a fight happens just out of their reach. Units on
  hold position, sieged, burrowed or busy are left alone.

## v0.1.0-alpha.22

- **Optional helpers**, all off until switched on in the game menu (F10,
  Helpers): a worker autopilot (idle workers go mining, gas gets 3 workers,
  workers you sent elsewhere are left alone), keep producing (buildings keep
  training a unit you choose), a supply helper (warns early, or also builds
  supply), a rally square for new soldiers (M, Shift+M, Ctrl+Shift+M), and
  battle summaries (one running report per fight, with losses, kills and
  who is winning). They only use what's on screen. See `docs/KEYS.md`.

## v0.1.0-alpha.21

- **Where can I build?** A building layer for pylon power and creep (and
  Terran's "not on creep"): a soft chime on squares and tiles where your race
  can build, spoken changes while moving tile by tile, powered ground or
  creep counts in square summaries, and Build orders that say at once
  whether they fit on your square and why not. B finds the nearest square
  where the chosen building fits, N says what you can build here, Ctrl+N
  turns the layer off. Enter now uses the best spot on your square.
- **About this map (F9).** The map author's description, plus an overview
  worked out from the terrain: size and start locations, where your base is
  and on what ground, whether the ground is connected or split into islands,
  how the centre and start locations compare in height, and the nearest
  bases to expand to with their squares. Enemies seen moved to Shift+F9.

## v0.1.0-alpha.20

- **Sound RTS controls**, now the default. Arrows move between squares of
  8 by 8 tiles named like SoundRTS (a1 is the south-west corner) and say
  what's on them; Tab picks a target; Q, W, E, R to P, D, F to ; and S choose
  who you command; A steps through orders and Enter gives one; Backspace is
  a right click; Z, X, C and V give minerals, gas, supply and health. The old
  keys are still there: Ctrl+Shift+F1 switches. See `docs/KEYS.md`.
- **F10 opens a spoken game menu** instead of StarCraft's unreadable one:
  pause, game speed, restart the mission, quit the mission or surrender,
  **exit StarCraft**, switch controls, BlindCraft's volume.
- **Matches no longer start paused.** StarCraft pauses single-player games
  while its window is in the background, and BlindCraft's window was in
  front while the match loaded. BlindCraft now brings StarCraft to the front
  when a match starts.
- **Units answer in their own voices** again: "what?" when you choose them,
  "yes, sir" when you order them, and their annoyed lines if you keep
  choosing the same one, like StarCraft. Orders sent through BWAPI are
  silent in StarCraft itself, so BlindCraft plays the lines from StarCraft's
  own archives (`units.dat`, `sfxdata.dat`, `sfxdata.tbl`), panned to where
  the unit is. Turn them off in the game menu (`unit_voices` in
  `blindcraft.ini`). The log says "Unit voices: ready" or why not.
- **StarCraft's music and sound-effect volume** can be set from the game
  menu (0 to 100). StarCraft only reads them when it starts, so they apply
  from the next start; BlindCraft puts them back each time it starts
  StarCraft, since StarCraft saves its own copy when it closes.
- Pause pauses and resumes in both control schemes. Chat is F7 with the Sound
  RTS controls (Shift+Enter now queues an order).

## v0.1.0-alpha.19

- **Brood War is switched on with your CD key.** StarCraft 1.16.1 only opens
  `BrooDat.mpq` (Brood War's data) when an encrypted marker, `font\\font.ccd`,
  decrypts with the CD key stored in `font\\font.gid`. Blizzard's installer
  writes these from the key you type. Without them StarCraft ran as the
  original game on Brood War's patch and stopped with Data File Errors
  (`mapdata.dat`, `sfxdata.dat`). BlindCraft now asks for your CD key once and
  writes `font.gid`, `font.clh` (owner name: your Windows user name) and
  `font.ccd` into `patch_rt.mpq`, replacing alpha.17's placeholders. The key
  is kept nowhere else and is never logged.
- The format (Blizzard's SHA-0 variant, IDEA and their container) was worked
  out from StarCraft 1.16.1's own routines and checked against them in an
  emulator: StarCraft's startup check accepts BlindCraft's files. See
  `docs/KEYFILES.md`.

## v0.1.0-alpha.18

- **"Data File Error ... arr\\mapdata.dat ... command length is incorrect".**
  StarCraft 1.16.1 loads `arr\\mapdata.dat` at start and needs exactly 260
  bytes (65 campaign maps), but at that point it has only opened `StarDat.mpq`
  (from the StarCraft CD, with the shorter original list) and `patch_rt.mpq`.
  BlindCraft now logs the file's size in each archive and, if StarCraft would
  get the wrong one, copies Brood War's 260-byte version from `BrooDat.mpq`
  into `patch_rt.mpq` (original kept as `patch_rt.mpq.before-data`), with
  the matching `arr\\mapdata.tbl` of map names.

## v0.1.0-alpha.17

- **font.gid and font.clh.** These aren't on the CDs: Blizzard's CD installer
  makes them, encrypted, from the CD key and owner name you type during setup
  (font.gid holds the CD key). StarCraft 1.16.1 needs both files at start, but
  only decodes them when it needs the key, for example for Battle.net. A file
  that doesn't decode just counts as "no key". BlindCraft now adds a
  placeholder for each to `patch_rt.mpq`, which is enough for single-player
  and LAN games.
- `font.ccd` (setup data) is no longer copied.

## v0.1.0-alpha.16

- **Font search under the CDs' own names.** The CD archives keep the fonts as
  `files\\font\\font8.fnt` (and `setupdat\\font\\...`), not under the
  `font\\font8.fnt` names the game asks for. BlindCraft now looks under all
  three names, and also inside any data archives (`files\\StarDat.mpq` etc.)
  stored on the CDs, and adds what it finds to `patch_rt.mpq` under the game's
  names. `font.clu` is no longer treated as required; the real file is
  `font.clh`.

## v0.1.0-alpha.15

- **Missing fonts ("Data File Error ... font\\font.gid").** Reading
  StarCraft 1.16.1 showed it always loads `font\\font.gid` and the
  `font\\font*.fnt` files right after opening its archives, without a
  language tag, so the Windows-settings warning from alpha.14 was not the
  cause. Before each launch BlindCraft now checks that the game archives
  hold these files untagged. For any that are missing it searches the
  installed archives (including language-tagged copies), the CD archives,
  and the data archives stored inside the CD archives, then adds what it
  finds to `patch_rt.mpq`. The original is kept as `patch_rt.mpq.before-fonts`.
  Everything it finds, and the CD archives' named contents, goes into
  `BlindCraft.log`.

## v0.1.0-alpha.14

- **The font.gid error.** English StarCraft has no `font\\font.gid`; the game
  only asks for it when Windows' code page for non-Unicode programs is
  multi-byte, most often because "Beta: Use Unicode UTF-8 for worldwide
  language support" is switched on. BlindCraft now logs the code page and
  locales at start, and before starting StarCraft it explains the problem and
  how to switch the setting off, with a choice to start anyway.

## v0.1.0-alpha.13

- **Diagnosing "Data File Error ... font\\font.gid".** Before each launch,
  `BlindCraft.log` now lists each game archive (`StarDat.mpq`, `BrooDat.mpq`,
  `patch_rt.mpq`, `StarCraft.mpq`, `BroodWar.mpq`): its size, whether it
  opens, and which of the files StarCraft reads first it holds.
- **StarCraft's error boxes are logged** while BlindCraft waits for the game,
  not only while BWAPI loads, so an error's exact text ends up in the log.

## v0.1.0-alpha.12

- **The real reason the patch failed.** Reading Blizzard's updater
  (`BNUpdate.exe`) showed that for every file on both of its "hdfiles" and
  "revert" lists, it loads the original only from inside `BrooDat.mpq` or
  `StarDat.mpq`, never from the game folder. `battle.snp` and
  `standard.snp` are on both lists but not in the CD archives, so the patch
  stopped even though the copies in the folder were exactly right (their
  CRC-32s match the patch's).
- **Fix.** Before patching, BlindCraft reads those two lists from the patch,
  backs up `BrooDat.mpq`, adds the game folder's copies of the files the
  patch will look for inside it, runs the patch, and then puts the original
  `BrooDat.mpq` back. If a run is interrupted, the original is restored the
  next time BlindCraft starts.

## v0.1.0-alpha.11

- **The machine-wide game location.** A real StarCraft install records the game
  folder in a Windows setting for the whole computer
  (`HKLM\SOFTWARE\Blizzard Entertainment\Starcraft\InstallPath`). BlindCraft
  only wrote the per-user one, and Blizzard's updater appears to need the
  machine-wide one to find loose files such as `battle.snp`. Before patching,
  BlindCraft now sets it if it's missing or different, using Windows' own
  registry tool. Windows asks for permission once, and you can skip it.
- **Checksums in the log.** `BlindCraft.log` now records the size and CRC-32
  of `battle.snp` and `standard.snp` next to what the patch's own entries
  expect, so a wrong CD file is easy to tell apart from a lookup problem.

## v0.1.0-alpha.10

- **Finds files the CD archives don't name.** Some files on the CDs (such as
  `battle.snp`) have no name in the archive, so BlindCraft couldn't find them
  and the patch failed with "unable to load file 'battle.snp'". BlindCraft now
  also tries every folder the archive uses, and identifies unnamed programs
  (`.exe`, `.dll`, `.snp`) by the original file name in their version
  details. This applies to both the install and the patch preparation.
- **Re-patch details go into `BlindCraft.log`**, including which file came
  from where and Blizzard's own patch logs, so one log has everything.

## v0.1.0-alpha.9

- **The patch finds its files.** Blizzard's patch updates each file from the
  version on the CDs, including the map editor's files, which BlindCraft
  didn't install. It also expects the Brood War CD's copies of files both
  CDs have, and BlindCraft had taken some (`battle.snp`, `standard.snp`)
  from the StarCraft CD. Before patching, BlindCraft now takes every file on
  the patch's list from `BroodWar.mpq`, or else `StarCraft.mpq` (the CDs'
  `INSTALL.EXE` files, already in the game folder, so no discs are needed).
  Each file is noted in `BlindCraft-install.log`.

## v0.1.0-alpha.8

- **The 1.16.1 patch can finish now.** Blizzard's patch applies the update in
  a second program, `BNUpdate.exe`. BlindCraft mistook it for Blizzard's
  online updater and stopped it the moment it started, so the patch never
  changed anything. It now waits for both steps to finish, and only closes the
  StarCraft window the patch opens at the end.
- **The Brood War patch is used.** BlindCraft installs Brood War, so it now uses
  `BW-1161.exe` (Brood War 1.04 to 1.16.1) instead of the StarCraft-only
  `SC-1161.exe`.
- **Exact file check.** A downloaded `BW-1161.exe` is checked against the
  SHA-256 of Blizzard's file, so it runs only if it is byte for byte the
  original. That also works where Windows can't check the signature.
- **Blizzard's patch logs** (`prepatch.log` and others) are copied into
  `BlindCraft-install.log`.

## v0.1.0-alpha.7

- **Your game settings survive the BWAPI.dll copy.** Alpha.6 copied BWAPI's
  default `bwapi.ini` along with `BWAPI.dll`, overwriting the map and game
  you had just chosen. An existing `bwapi.ini` is now never replaced.
- **Version check that matches BWAPI's.** BWAPI checks StarCraft.exe's
  *product* version; BlindCraft only checked the *file* version. Both are
  now checked and written to `BlindCraft.log` at every start. If either
  isn't 1.16.1, BlindCraft offers to run the 1.16.1 patch again, start
  anyway, or exit.
- **StarCraft's message boxes are logged.** Any window StarCraft shows while
  BWAPI loads (such as BWAPI's version warning) goes into `BlindCraft.log`.
  BlindCraft keeps waiting while one is open, so taking your time to read
  it no longer makes the launch time out.

## v0.1.0-alpha.6

- **BWAPI.dll is put in place automatically.** If the StarCraft folder's
  `bwapi-data` has no `BWAPI.dll`, BlindCraft copies its own before starting
  the game.
- **Visual C++ runtime check.** BWAPI needs Microsoft's 32-bit Visual C++
  runtime, which fresh Windows installs (LTSC especially) often lack. When it's
  missing, BlindCraft offers to download it from Microsoft, refuses any file
  Microsoft didn't sign, and installs it quietly; Windows asks for permission
  once. You can also install it yourself and choose "check again".
- **Clearer launch errors.** When StarCraft can't load BWAPI, BlindCraft now
  says so, instead of a generic "module not found". Every launch attempt and
  its outcome is written to `BlindCraft.log`.

## v0.1.0-alpha.5

- **Game settings are saved reliably.** BlindCraft now edits `bwapi.ini`
  itself instead of through Windows' old ini functions, which fail silently
  (for example when the `bwapi-data` folder is missing or the file is
  read-only).
  - It creates the folder if needed and clears a read-only flag.
  - It writes through a temporary file, so a crash can't leave half a
    settings file.
  - It always sets `shared_memory = ON`, which BlindCraft needs.
  - If saving still fails, you hear the file and the reason, and the same
    goes into `BlindCraft.log`. A successful save is logged too.
- **Map names BWAPI can open.** BWAPI reads the map's path in the old
  Windows code page, so recovered maps now get plain-ASCII file names
  (accents become plain letters). Maps whose paths BWAPI couldn't open are
  left out of the map list.

## v0.1.0-alpha.4

- **Multiplayer maps from the CDs.** The CD archives keep their maps without
  file names (only Blizzard's installer knew them). BlindCraft now finds
  them by their contents and names them from each map's own title and
  player count, for example `(4)Lost Temple.scm`. They go into
  `maps\StarCraft` and `maps\BroodWar`.
  - **Already installed?** You don't need to reinstall or use the discs.
    The first time the game setup's map list would be empty, BlindCraft gets
    the maps out of the `StarCraft.mpq` and `BroodWar.mpq` already in your
    game folder, and logs what it found to `BlindCraft-maps.log`.
  - New installs (and resumed ones) do this during the install.
- The install log now lists the unnamed entries in each archive, for
  diagnosing other disc editions.

## v0.1.0-alpha.3

- **Install from disc image files.** The install assistant reads `.iso`,
  `.img`, `.bin` and `.mdf` images of the StarCraft and Brood War CDs
  directly: no mounting, no virtual drive, no admin rights, and it works
  under Wine.
  - Images in your Downloads, Desktop or Documents folder (or a folder just
    inside them) are offered by name.
  - You can also paste the path of any image.
  - Maps on the image are copied too.
- **Wrong disc detection.** After copying a disc's archive, the assistant
  checks that it really is the StarCraft or the Brood War archive. If you
  gave it the other disc, it says so instead of installing the wrong files.

Everything in alpha.2 is included.

## v0.1.0-alpha.2

Fixes from the first test of the install assistant.

- **No more "blank" on every arrow key.** Setup and install menus now take
  keys in a small BlindCraft window instead of the console, which NVDA read
  aloud on each Up and Down. The console is minimised while a screen reader
  is in use (set `show_console = 1` in blindcraft.ini to keep it). Folder
  names are typed into a normal edit box.
- **SAPI only as a last resort.** JAWS is now supported directly, without
  Tolk. If a screen reader starts after BlindCraft, it takes over from SAPI
  within a few seconds. `BlindCraft.log` (next to BlindCraft.exe) records
  which speech output was chosen and why.
- **Patch download fixed.** It now asks the Internet Archive for the
  original file, follows redirects, tries a second archived copy and the
  Brood War patch, checks the result is really a Windows program, and logs
  any failure. If it still fails, you can retry or point the installer at a
  patch you downloaded yourself; the install no longer ends.
- **Install can resume.** Run `BlindCraft.exe --install` again and choose the
  same folder: if the disc files are already there, it continues from the
  patch without the discs.
- **Maps from the discs.** Multiplayer maps are loose files on the CDs, not
  inside INSTALL.EXE. They are now copied into `maps\StarCraft` and
  `maps\BroodWar`. The install log lists the top level of each disc.
- **Game setup no longer quits** when a step can't open (for example when no
  maps are found). Every step keeps its menu underneath, so Escape goes back
  one step.

If you installed with alpha.1: run `BlindCraft.exe --install`, choose the
same folder and pick "Continue from where the install stopped". Put the
discs back in first if you want the maps copied ("Copy everything from the
discs again").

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
