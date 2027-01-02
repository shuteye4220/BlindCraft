# BlindCraft keys

BlindCraft has two control schemes. **Sound RTS controls** are the default,
laid out like [SoundRTS](https://github.com/soundmud/soundrts) so its players
feel at home. The older **classic BlindCraft controls** are further down.
Switch with **Ctrl+Shift+F1** or from the game menu (F10); the choice is
saved (`controls = soundrts` or `classic` in `blindcraft.ini`).

During a match BlindCraft takes the keyboard: StarCraft doesn't see these
keys. These still reach StarCraft and Windows:

- Alt combinations, apart from the ones assigned in your active control
  scheme (Alt+Tab and Alt+F4 always go to Windows)
- Print Screen

| Key | What it does |
|---|---|
| F10 | BlindCraft's game menu, which reads aloud: pause, game speed, restart, quit the mission or surrender, exit StarCraft; on its Settings page (Right arrow) StarCraft's music and sound-effect volume, unit voices, BlindCraft's volume and the control scheme. StarCraft's own F10 menu, for saving and loading, is one of its items. |
| Pause | Pause or resume |
| F11 | Keyboard to StarCraft and back. Use it to work StarCraft's own screens directly. |
| F7 (Sound RTS) / Shift+Enter (classic) | Opens StarCraft's chat line. Everything you type goes to the chat until Enter sends it or Escape cancels. |

## StarCraft's own screens

At StarCraft's menus, and when StarCraft opens a box over a match (its tips,
its own game menu), BlindCraft reads the screen aloud. It only takes these
keys; the rest, such as Escape and StarCraft's hotkeys, go to StarCraft.

| Key | What it does |
|---|---|
| Up / Down | Previous / next line, button or other control |
| Tab / Shift+Tab | The same, but only what you can use |
| Home / End | First / last |
| Enter or Space | Choose it. While a campaign tells its story: go on. |
| F1 / F2 | Help / read the whole screen again |
| F9 | Game setup (only at the menus) |

In a list with several entries and in a text box StarCraft itself has the
arrows, Home, End and Enter; Tab goes on to the next control.

In a multiplayer game lobby, use Up / Down on **Chat history** to read older /
newer lines. In the chat text box, Page Up / Page Down read those same lines
without changing your draft. F1 explains the keys for the focused control.

## Sound RTS controls

The map is a grid of **squares**, 8 by 8 tiles (`square_size` in
`blindcraft.ini`, 4 to 32). Squares are named like in SoundRTS: letters
west to east, numbers south to north, so **a1** is the south-west corner.
Orders go to the **target** if you picked one with Tab, otherwise to the
square you're on.

### Map

| Key | What it does |
|---|---|
| Arrows | Move one square and hear what's on it ("c4, yours: 5 Probes, Nexus, 8 Mineral Fields") |
| Shift+arrows | Move 5 squares |
| Page Down / Page Up | Next / previous square with your units, nearest your base first |
| Ctrl+Page Down / Up | Squares with enemies |
| Shift+Page Down / Up | Squares with resources |
| Alt+Page Down / Up | Unexplored squares |
| F8 | Zoom in to single tiles (arrows then move one tile); F8 or Escape zooms out |
| Ctrl+Home | Your base's square |
| Ctrl+2 to Ctrl+5 | Set marker 2 to 5 on your square (or tile, zoomed in) |
| 2 to 5 | Go to marker 2 to 5 |
| \` (backquote) | The square of the last alert ("under attack") |

Fog of war works as in StarCraft: once ground is explored, its mineral
fields and geysers stay known, and enemy buildings are remembered where you
last saw them. When a square isn't in sight, its summary adds what was seen
there earlier ("seen earlier: 8 Mineral Fields, enemy Gateway", and with
slash about how much was left), since it may have changed; units in the fog
aren't shown. Shift+Page and Ctrl+Page include remembered resources and
enemy buildings. Memory is cleared for a spot once you see it again and the
thing is gone.

### Targets

| Key | What it does |
|---|---|
| Tab / Shift+Tab | Next / previous thing on the square: enemies first, then resources, then the rest |
| Ctrl+Tab | Only enemies and resources |
| / (slash) | Everything about the target, or the whole square when there's no target |
| Escape | Drop the target (orders go to the square again); zoomed in, zoom out |

SoundRTS uses Ctrl on its own to examine; BlindCraft uses slash because
screen readers use Ctrl to stop speech.

### Choosing who you command

Every unit of yours has a number for its type, like SoundRTS's "zealot1":
Zealot 1, Zealot 2... A unit keeps its number all game, and a new unit takes
the lowest free number, so if Zealot 2 dies the next Zealot becomes Zealot 2.
Siege Tanks keep theirs in both modes; a unit that morphs (Hydralisk into
Lurker, Drone into a building) gets a number of its new type.

Loading and unloading are orders (A, then Enter). With a Dropship, Shuttle,
Overlord or Bunker commanded: "Load the target" (one unit of yours, chosen
with Tab), "Load everyone of yours on this square", "Unload all where it is", and for flying transports "Fly to
this square and unload everyone there". With soldiers commanded: "Get in a
transport or Bunker" boards the Tab target, or the nearest of yours with
room within about three squares.

Zerg: a Hatchery, Lair or Hive says how many larvae it has ("Hatchery 1, 3
larvae"), and each unit made from larvae says how many are free. With two or
more free, A also offers "Drone on every larva": all the larvae morph at
once, like selecting several larvae in StarCraft, as many as you can pay
for, from the Hatcheries you command first. Enter on the single "Drone"
order again and again works too, one larva each time.

Transports and Bunkers say what they hold and how much room is left, even
while moving ("Dropship 1, moving, carrying 2, room for 4 more"), and you
hear when one fills or empties ("Overlord 2 now carrying 4", "Dropship 1 is
empty"). Overlords can only carry units once Ventral Sacs is researched (at
a Lair or Hive); until then their load orders say so.

Spells aimed at a unit (Lockdown, Defensive Matrix, Feedback...) go to your
Tab target; with none, to something on the tile you're on, then to
something suitable on your square, enemies first. Archons: command your High
Templar (Y, or Ctrl+Shift+Y for High Templar only), choose Archon Warp with A
and press Enter; they pair up nearest first, and a single commanded Templar
pairs with your nearest other one. Dark Archon Meld works the same with Dark
Templar.

Workers of another race (a Mind Controlled SCV, Drone or Probe) are chosen
with E like your own ("SCV 1"), mine with the autopilot, and build their own
race's buildings: with an SCV commanded, A lists Terran buildings. Terran
buildings need a Command Center first, so start with that, a Supply Depot or
a Refinery. A Mind Controlled Drone builds Zerg buildings the same way: start with a
Hatchery (or an Extractor), since every other Zerg building needs creep; the
building chimes and words follow the race of the building or worker you've
chosen, so they talk about creep while you place Zerg buildings. StarCraft
keeps supply separately for each race: Zerg units need Zerg supply (from
Overlords and Hatcheries) and Terran units need Terran supply (Supply Depots
and Command Centers). C gives each race's supply when you have more than
one, unavailable units say which race's supply is short, and the supply
helper looks after every race you have supply in. SCVs also have a Repair order: the Tab target, or the most
damaged machine or Terran building on the square.

Orders and buildings you can't make yet say why: "Siege Tank, 150 minerals,
100 gas, needs a Machine Shop on this Factory", "needs a Factory", "needs
Lurker Aspect researched", "not enough gas".

Units inside a Bunker, Dropship, Shuttle or Overlord are out of sight, as
in StarCraft: they drop out of what you command when they go in (they stay
in their numbered group), aren't listed or counted on a square, and Q and
the other keys that choose units skip them. A transport's own description
says how many it carries.
The transport's A list has "Let Marine 3 out" for each unit inside (U in
the quick actions lets the first one out), as well as unloading everyone.
Transports say how many they carry. Tab skips units inside transports, since
only the transport can be targeted.

StarCraft only lets a unit out onto open ground under its transport, and
does nothing, silently, when there's none. So BlindCraft does it for you:
"Let Probe 3 out" over a cliff, water or a building makes the Shuttle move
to the nearest open ground first. You hear "Probe 3 is out of Shuttle 1"
when it's out, or why it couldn't get out.

"One by one" keys pick a single unit and step to the next each press
(Shift goes back), in number order; they say the unit and its number, what
it's doing and, when it's not on your square, which square it's on.

| Key | What it does |
|---|---|
| Q / Shift+Q | Your units on the square, one by one |
| Ctrl+Q | Your units anywhere, one by one |
| W | Buildings you give orders to (they train, research, upgrade, build add-ons or have an ability, like the Comsat Station's Scanner Sweep), one by one |
| Alt+W | Idle ones of those |
| Ctrl+W | All your buildings, one by one |
| E | Workers, one by one |
| Alt+E or ' (apostrophe) | Idle workers, one by one |
| Ctrl+E / Ctrl+Alt+E | All workers / all idle workers at once |
| Ctrl+Shift+E | Worker report: how many mine minerals and gas, then each other worker by number with what it's doing and where |
| R T Y U I O P | One soldier of a kind, one by one (table below) |
| Ctrl+R ... Ctrl+P | All soldiers of that kind, anywhere |
| Ctrl+Shift+R ... Ctrl+Shift+P | One unit type of that kind at a time, anywhere: Ctrl+Shift+I gives all your Wraiths, again all your Valkyries, again the whole kind |
| D / Alt+D | All workers / idle workers on the square (Ctrl: anywhere) |
| F G H J K L ; | All soldiers of that kind on the square (Ctrl: anywhere) |
| Shift+F ... Shift+; | One unit type of that kind at a time, on the square |
| S / Ctrl+S | All soldiers on the square / anywhere |
| Shift+S or Alt+S | Workers and soldiers on the square (Ctrl: anywhere) |
| 1 / Ctrl+1 | Everything of the types you command, on the square / anywhere |
| 0 | Command nobody |
| Ctrl+6 to 9 | Save who you command as a group |
| Shift+6 to 9 | Add them to a group |
| 6 to 9 | Command a group; twice quickly to go to it |

The soldier keys always mean the same kind of unit, whatever race you play
and whatever you built first:

| Key (one by one) | Key (all on the square) | Kind | Terran | Protoss | Zerg |
|---|---|---|---|---|---|
| R | F | basic infantry | Marine | Zealot | Zergling |
| T | G | second infantry | Firebat | Dragoon | Hydralisk, Lurker |
| Y | H | special units and spellcasters | Medic, Ghost | High Templar, Dark Templar, Dark Archon | Defiler, Queen, Infested Terran |
| U | J | heavy ground | Vulture, Siege Tank, Goliath | Reaver, Archon | Ultralisk |
| I | K | light air | Wraith, Valkyrie | Scout, Corsair | Mutalisk, Scourge |
| O | L | heavy air | Battlecruiser | Carrier, Arbiter | Guardian, Devourer |
| P | ; | transports and detectors | Dropship, Science Vessel | Shuttle, Observer | Overlord |

To narrow a kind down to one unit type, Ctrl+Shift with R to P (anywhere)
or Shift with F to ; (on your square) steps through the types you have,
most numerous first, then back to the whole kind. The 1 key does something
similar from what you command now: all units of the same types.

Campaign heroes and other special units go by what they are (flying
transport or detector, spellcaster, large, ranged).

### Orders

| Key | What it does |
|---|---|
| A / Shift+A | Next / previous order for who you command: move, attack, patrol, hold, gather, build (each building), train (each unit), research, upgrade, abilities... |
| Enter | Give the chosen order to the target, or the square |
| Shift+Enter | Queue the order after the current ones |
| Backspace | The default order, like a right click: workers gather from a mineral target, soldiers attack an enemy, anything moves to the square (Shift: queued) |
| Alt+G | Give the last order again (Shift: queued) |
| Alt+R | Choose the last order again without giving it |

Moving groups: when several units go to a place (move, attack-move,
patrol, right click), each gets its own spot spread over your square
(zoomed in: around the tile), biggest units nearest the middle, so they
don't jam on one point. Ground units with no way there on foot are told
so and not sent. Moves and attack-moves are then followed: "All 5 at c4",
or "3 of 5 at c4. Archon 2 stopped 5 tiles west of its spot... The way was
crowded or blocked", or who's still fighting on the way after a minute.

Building: command a worker (E), go to a square, press A until "Build Pylon"
and press Enter. BlindCraft finds room near the target or the square's
centre, and follows the order through: "Probe 12 heading to build a Pylon
4 tiles north, square c4", then "Pylon started at c4 by Probe 12", or, if
the worker gives up, "Probe 12 gave up on the Pylon at c4: not enough
minerals" (or the spot is blocked).

### Building: power, creep and room

Protoss buildings need a Pylon's power (not the Nexus, Pylon or
Assimilator), Zerg buildings need creep (not the Hatchery or Extractor), and
Terran buildings can't go on creep. BlindCraft tells you where you can build:

- A soft two-note **chime** plays on a square with ground ready for your race
  (powered for Protoss, creep for Zerg), and, zoomed in or with the classic
  keys, on every such tile. Moving tile by tile also says when it changes:
  "powered", "no power", "creep", "off creep", "can't build".
- Square summaries add "powered ground 20 tiles" or "creep 14 tiles".
- Choosing a **Build** order with A says straight away whether it fits on
  your square, or why not: needs power, needs creep, no room, needs a free
  geyser. While a Build order is chosen, every square you move to says
  whether it fits. Escape puts the Build order away.

| Key | What it does |
|---|---|
| B | Nearest square (from yours) where the chosen building fits; with no Build order chosen, the nearest square with room to build |
| Shift+B | The same, nearest your base |
| N | What you can build here (square, or tile when zoomed in) |
| Ctrl+N | Building chimes and words off or on (`build_layer` in `blindcraft.ini`) |

Enter puts the building on the best spot of your square; if the square has
no room it looks up to 12 tiles around.

### Helpers (optional)

All off until you switch them on in the game menu (F10, Helpers). They only
do what you could do yourself with what's on screen, so they're fair in
multiplayer too. Settings are `helper_workers`, `helper_produce`,
`helper_supply` (off, warn, build) and `helper_battles` in `blindcraft.ini`.

- **Worker autopilot**: idle workers near a base go to the least busy mineral
  field, and each finished gas building gets 3 workers (Helpers menu: 3, 2,
  1, or none to leave gas to you; `helper_gas`). Extra workers on a gas
  building go back to minerals, one a second. Workers you send
  somewhere yourself (move, attack, stop, hold, a scout far from home) are
  left alone until you send them back to minerals or gas, or to build.
- **Keep producing**: with it on, a building's orders (A, or Enter in the
  classic keys) include "Keep training Probe" and so on. The building then
  trains one at a time whenever you can afford it. Choose it again to stop;
  the Helpers menu can stop them all.
- **Supply helper**: "warns early" says when supply will run out soon,
  allowing for how many buildings are producing; "warns and builds supply"
  also builds a Pylon or Supply Depot near your main base (clear of the
  mineral line) or makes an Overlord.
- **Rally square**: new soldiers attack-move to it (transports and other
  units that can't fight just move). On while one is set.
- **Battle summaries**: one report per fight, when it starts, every 8 seconds
  and when it ends: what you and the enemy have there, losses and kills, and
  whether you're winning, by what the units cost and how hurt they are. They
  replace the separate "under attack", lost and killed messages there.

- **Defend**: idle soldiers attack-move toward a visible enemy within 10
  tiles, or within 14 tiles when a unit of yours within 8 tiles is under
  attack. Each soldier has a home spot (where Defend first found it
  standing; any order of yours sets a new one): it only goes after enemies
  within 12 tiles of home, and walks back once nothing is left to fight. They prefer units that fight back over buildings and workers,
  only pick targets they can hit (ground or air), and leave alone units on
  hold position, siege mode, burrowed, loaded or disabled, and units that
  can't attack (Medics, transports, casters). Busy units (moving, already
  attacking) are never redirected. Setting: `helper_defend`.

- **Auto-merge**: idle High Templar on the same square merge into Archons,
  and idle Dark Templar into Dark Archons, two by two (`helper_merge`). Off
  by default, since High Templar are often worth keeping for Psionic Storm;
  without it, command them and choose Archon Warp with A.

| Key | What it does |
|---|---|
| M | Rally square here (the target's tile, or your square) |
| Shift+M | Go to the rally square |
| Ctrl+Shift+M | Clear the rally square |

### Practice (single player)

The game menu's Practice page sends StarCraft's own cheat codes, for
learning without being overrun: invincible units ("power overwhelming"),
fast building ("operation cwal"), no supply limit ("food for thought"),
10000 minerals and gas ("show me the money"), reveal the map ("black sheep
wall") and "noglues" (the computer can't share your cheats or use spells).
Switches show whether they're on; choosing one again turns it off. They only
work in single player.

### Information

| Key | What it does |
|---|---|
| Z / X / C | Minerals / gas / supply |
| V | Health of who you command |
| Space | Who you command and where, with the unit answering as if you clicked it; then the view goes to them and follows them as they move, naming each new square, until you move the view yourself (arrows, Page keys, Tab, A, B, markers...). Press it again and again and, as in StarCraft, the unit gets annoyed: from the fourth quick press its annoyed lines play in StarCraft's order, one per press, some telling a story. |
| F3 | Game time |
| F4 | What's in production, idle production buildings |
| F9 | About this map: size, start locations, your base, the ways into your main base (each ramp's width, direction and square; Enter on one goes there), whether the ground is all connected or split into islands, high and low ground, the nearest bases to expand to (Enter goes there), and the map author's own description. One sentence per line: arrows to read, Escape to close. Also in the game menu. |
| Shift+F9 | Enemies seen |
| Ctrl+F9 | What the mission is waiting for: the next step's conditions, read from the map's triggers and worked out from the text StarCraft last showed ("Next step: have 3 Supply Depots (now 1)"). Also on the F9 page under the objectives, where Enter goes to the place it names. |
| F1 | Help |
| F2 / F6 | Repeat the last message |
| F5 / Shift+F2 | Previous messages |
| Ctrl+Shift+F2 | Save a bug report (see below) |

### Settings

| Key | What it does |
|---|---|
| Home / End, keypad + / - | BlindCraft's sound volume |
| Ctrl+= / Ctrl+- | Game speed (single player) |
| F12 | Next speech output (screen reader, SAPI...) |
| Ctrl+F12 | Next language |
| Ctrl+Shift+F12 | Write the missing translations file |
| Ctrl+M | BlindCraft's sounds on or off |
| Ctrl+Shift+F1 | Classic BlindCraft controls |

### Sounds

BlindCraft's interface cues can use StarCraft's own sounds, read from your
StarCraft archives. By default menus use StarCraft's menu hover and click,
mode changes its swish, and errors its buzz; the rest keep BlindCraft's
tones. Game menu (F10), Settings, Sounds lists every cue with its sound:
choose one to browse StarCraft's sounds by folder (Glue and Misc hold the
interface sounds), and press Enter on a sound to hear it and use it; keep
pressing Enter on others to compare. "Use BlindCraft's tone" and "Use the
default" are on the first page, and the top line switches StarCraft sounds
off altogether. Cursor steps and the "something here" sounds stay tones,
since their pitch and pan tell you where you are. When a build order is
accepted, StarCraft's own placement sound for the building's race plays,
panned toward the spot (BlindCraft finds it in StarCraft's sound list by
name and logs which file; the "Building placed" cue can change it). Settings: `sound_<cue>`
and `starcraft_sounds` in `blindcraft.ini`; the log says which loaded.

### Lifting off and add-ons

Terran buildings that can fly have Lift and Land orders. Land picks the
best spot on your square (or near the cursor in classic controls or zoomed
in): where the building took off from, if that's on the square, or onto its
own add-on, else a spot with room for an add-on, nearest the middle. Factories,
Starports, Command Centers and Science Facilities are placed with that room
too. If an add-on still has no room (a cliff, the map's edge, a building or
creep on the building's right), BlindCraft says what's in the way, lifts the
building, lands it nearby where there's room and builds the add-on.

### Footsteps and engines

You hear the units you command move: footsteps for walkers, in time with
their speed (soft taps for Marines, Zealots and Ghosts, quick claw ticks
for Zerglings, Hydralisks and other smaller Zerg, deep thuds for Siege Tanks,
Ultralisks, Dragoons, Goliaths, Reavers and Lurkers), a soft hum for
hovering units (Vultures, workers, Archons), and air rushing past for
anything flying, rising in pitch as it speeds up. A group is one sound,
like a squad, not one per unit, panned toward where it is and quieter
farther from your view; when it stops, so does the sound. Workers going to
and from minerals or gas stay quiet. Enemies you can see moving on your
square or the eight around it (within 12 tiles of the cursor in classic
controls or zoomed in) are heard the same way, with a low undertone on
their steps and a lower air sound. During a fight nearby they drop well
back so StarCraft's battle sounds come through, and units that are fighting
make no steps. F10, Settings, Sounds, "Footsteps and
engines" turns each on or off and sets their volume (`move_sounds_own`,
`move_sounds_enemy`, `move_sounds_volume` in `blindcraft.ini`).

### Bug reports

When something doesn't work, press **Ctrl+Shift+F2** (in a game, in menus,
in either control scheme) right after. BlindCraft writes
`reports\BlindCraft-report-<date>-<time>.txt` next to BlindCraft.exe and
copies the same text to the clipboard, so you can paste it straight into a
chat with Claude or a GitHub issue. It holds the last five minutes: every
key BlindCraft handled, every order it gave and what StarCraft answered,
what the units you commanded actually did (their orders, where they were,
which transport they were in), and everything BlindCraft said, including
other players' chat lines. It ends with a snapshot: map, game time, who you
command and the ground under them, your square and Tab target, and what
BlindCraft is still following up. Nothing is written until you ask; chat
you type goes to StarCraft and isn't in it.

### Quick layers

For giving orders fast with StarCraft's own command-card hotkeys
(contributed by sanslash332): press a layer key, then one letter.

| Key | Layer |
|---|---|
| Alt+A | Actions: move, attack, stop, hold, siege, burrow, cloak, load and unload, spells |
| Alt+N | Train: units, research, upgrades, add-ons, Zerg morphs |
| Alt+B | Build: basic buildings |
| Alt+V | Advanced build: Factory, Starport, Spire, Stargate, Templar Archives and so on |

BlindCraft says the layer's name; the next key picks the order (Alt+N, then
M: a Marine). Orders that need no target happen at once (Shift with the
letter queues them); ones that need a target, like Move or a building,
become your current order, so Enter gives it. Any key closes the layer, hit
or miss; Escape cancels and F1 lists the layer's keys. A letter can mean
different orders for different races (B: Barracks, Gateway or Spawning
Pool); it picks the one your units can do. If several distinct orders are
available, no order is issued: use the orders menu or assign different
shortcuts. Let go of Alt before the letter. The Sound RTS Pause shortcut
closes the layer and toggles pause once per press.

### Changing keys

Every Sound RTS key, quick-layer key and Classic BlindCraft key can be
changed, in the game menu (F10), Settings, Key bindings (in either control
scheme), or in a file, and both are the same keys. The menu lists one row
per action with all of its current shortcuts. Choosing an action that has
shortcuts opens a submenu where you can change an existing shortcut, add an
additional shortcut without replacing the others, or clear all shortcuts for
that action (saved as `none` so it stays unbound on reload); choosing an
action with no shortcuts asks for a new key directly. In Sound RTS (`[rts]`
and `[quick.triggers]`) and Classic (`[classic]` with `[classic.navigate]`
and `[classic.select]`, without navigation and selection interfering with
each other), the editor moves a displaced shortcut to the old key only if
that does not create another conflict. Otherwise it removes the shortcut and
announces the affected action. Inside a quick layer one letter may stand
for several orders, one per race, so nothing moves there. Changed keys say
what they usually are, and the Reset page puts everything back. F10, F11,
F7, Escape, PrintScreen, Alt+Tab, Alt+F4, Ctrl+Shift+F1 and Ctrl+Shift+F2
stay where they are; Alt shortcuts apply only in the active control context.
They do not activate BlindCraft controls in native StarCraft dialogs. Unused
Alt combinations go to StarCraft or Windows.

**Keys are per language.** The menu shows and changes the keys of the
language you're playing in, and they're saved in `keys\<language>.ini` next
to BlindCraft.exe (`keys\en.ini` for English, `keys\es_ES.ini` for Spanish),
so changing keys in English leaves the Spanish ones alone. Each starts from
the standard keys in `keymaps\en.keys` and `keymaps\<language>.keys`, which
list every action name: `[rts]` for the Sound RTS controls (for example
`units.here = Q`), `[classic]`, `[classic.navigate]` and `[classic.select]`
for the Classic controls, `[quick.triggers]` for the layer keys, and
`[quick.actions]`, `[quick.produce]`, `[quick.build]`,
`[quick.build_advanced]` for the keys inside each layer. Your file only
holds what you changed, like:

```
[rts]
units.here = Ctrl+Q
units.map = Q
units.square_both = Shift+S, Alt+S

[quick.produce]
train.Terran_Marine = none
```

Separate alternative shortcuts with commas (`Comma` is the name of the comma
key). A line replaces the full list for that action; `none` clears it. Edit
the file with BlindCraft closed; the menu rewrites it when you change a
binding. If it cannot read the file (including files over 512 KiB), it
announces the problem, uses the presets and leaves the file untouched.
Legacy `rts_keys` mappings are migrated only when all can be preserved
without overriding personal settings; otherwise the legacy value remains.

# Classic BlindCraft controls

## Everywhere in a match

| Key | What it does |
|---|---|
| H or F1 | Help for the current mode |
| Tab | Switch between navigation and selection |
| C / X | Navigation mode / selection mode |
| Enter | Action menu for the selection (or your unit under the cursor) |
| B | Build menu |
| F | Production menu: train, research or upgrade anything |
| A | Attack: the enemy under the cursor, otherwise attack-move to it |
| M / P | Move / patrol to the cursor |
| S / D | Stop / hold position |
| G | Right-click at the cursor (gather, follow, load, rally) |
| Shift + A, M, P, S, D or G | The same order, queued after the current one |
| Backspace | Clear the selection |
| Ctrl+0 to 9 | Make the selection a control group |
| Shift+0 to 9 | Add the selection to a group |
| 0 to 9 | Select a group; press twice quickly to jump the cursor to it |
| Ctrl+T, Ctrl+Y, Ctrl+U | Mark the cursor position as place 1, 2, 3 |
| T, Y, U | Jump to place 1, 2, 3 |
| Home | Jump to your base |
| J | Jump to the last alert (attack, enemy spotted, nuke) |
| R | Minerals, gas, supply |
| Q | What your buildings are producing |
| E | Enemies in sight, and the nearest one |
| V | What is selected |
| I | Everything on the cursor tile, plus terrain |
| L | Where the cursor is: relative to your base, coordinates, terrain |
| W | Change the navigation filter (see below) |
| Escape | Back to navigation, or stop speech |
| F2 / Shift+F2 | Repeat the last message / go back through earlier ones |
| Ctrl+Shift+F2 | Save a bug report (below) |
| F12 | Next speech output (NVDA, Tolk, ZDSR, Boy, Speech Dispatcher, SAPI) |
| Ctrl+L | Next language |
| Ctrl+G | Write the untranslated keys of the current language to a file |
| Ctrl+M | Sounds on or off |
| Ctrl+K | Speak coordinates on every step, on or off |
| Ctrl+Page Up / Page Down | Sound volume |
| Ctrl+Enter | Pause or resume |
| Ctrl+Plus / Ctrl+Minus | Game speed (single player) |

## Navigation mode

| Key | What it does |
|---|---|
| Arrows | Move the cursor one tile (with the "map" filter) |
| Shift+arrows | Move 8 tiles |
| Ctrl+arrows | Jump to the nearest object in that direction |
| Page Up / Page Down | Step through the current filter's list, nearest to your base first |
| Space | Select or deselect your unit under the cursor |
| Ctrl+Space | Select all your units of that type within 12 tiles |
| N / Shift+N | Next / previous unit stacked on this tile |

**W** cycles the filter: map, your buildings, your units, enemies,
resources, idle workers. With any filter but "map", the plain arrows jump
between matching objects, like the old mod's W modes.

### What you hear while moving

Each step plays a short tone:

- **Pitch** is the row: the north edge is two octaves above the south edge,
  in exact semitones.
- **Pan** is the column: west is left, east is right.
- **Sound type** is the terrain:
  - smooth tone: low ground
  - brighter, hollow tone: high ground
  - dull thud: cliff or water
  - very quiet tone: unexplored

A second short sound follows when something is there:

| Sound | Meaning |
|---|---|
| Rising pair of notes | Yours |
| Single note | Ally |
| Falling, buzzy pair | Enemy |
| High bell | Resource |

## Selection mode

| Key | What it does |
|---|---|
| Left / Right | Category: army, workers, idle workers, then each unit type, then each building type |
| Up / Down | Units in the category; the cursor follows |
| Space | Select or deselect this unit |
| Ctrl+A | Select the whole category |

## Menus (action, build, production, game setup)

| Key | What it does |
|---|---|
| Up / Down, Home / End | Choose |
| Left / Right | Change page (for example a different building type in the action menu) |
| Enter or Space | Activate. Training items stay open, so Enter five times queues five units. |
| A letter | Jump to the next item starting with it |
| Escape | Back / close |
| F1 | Help |
