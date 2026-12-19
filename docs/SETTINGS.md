# blindcraft.ini

BlindCraft creates `blindcraft.ini` next to `BlindCraft.exe` the first time
you change a setting in-game. All keys are optional; edit the file while
BlindCraft is closed.

| Key | Default | Meaning |
|---|---|---|
| `speech` | `auto` | `auto`, `nvda`, `tolk`, `zdsr`, `boy`, `speechd` (Wine) or `sapi`. F12 changes and saves it. |
| `braille` | `1` | Also send messages to the braille display (NVDA and Tolk). |
| `console_echo` | `auto` | Print messages in BlindCraft's window: `auto` (only when no screen reader is in use), `on`, `off`. |
| `language` | `en` | Language file in `lang\`, without `.lang`. Ctrl+L changes it. |
| `sounds` | `1` | Earcons on or off (Ctrl+M). |
| `volume` | `0.6` | Earcon volume, 0 to 1 (Ctrl+Page Up / Page Down). |
| `camera_follows_cursor` | `1` | Move StarCraft's camera with the cursor, so the game's own sounds come from around it. |
| `speak_coordinates` | `0` | Add X and Y to every cursor step (Ctrl+K). |
| `speak_empty_tiles` | `0` | Say the terrain on every step, not only when it changes. |
| `announce_kills` | `1` | Announce enemies you destroy. |
| `announce_idle_workers` | `1` | Announce when idle workers appear. |
| `screen_text` | `1` | Read the text StarCraft writes on the screen during a match (mission hints, new objectives). |
| `starcraft_path` | *(empty)* | StarCraft folder, if BlindCraft isn't inside it. |
| `player_name` | `FIRST` | StarCraft player profile the setup selects. `FIRST` uses the first profile, or creates one called "bwapi" if there is none. |

The `setup_*` keys hold your last game setup, for "Play again".
`brood_war_works` is the StarCraft folder that has already run as Brood War;
BlindCraft doesn't ask for a CD key there.
