# BlindCraft keys

During a match BlindCraft takes the keyboard: StarCraft doesn't see these
keys, so A for attack no longer also fires StarCraft's own A hotkey. These
keys always reach StarCraft:

- Alt combinations (Alt+Tab, Alt+F4)
- F10 (StarCraft's game menu: save, quit, options)
- Pause and Print Screen

| Key | What it does |
|---|---|
| F11 | Keyboard to StarCraft and back. Use it to work StarCraft's own screens directly. |
| Shift+Enter | Opens StarCraft's chat line. Everything you type goes to the chat until Enter sends it or Escape cancels. |

At StarCraft's menus (outside a match) BlindCraft only takes **F9**, which
opens the game setup.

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
