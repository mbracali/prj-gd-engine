# The Jam! sound effects

The project's own sound pack, made by the project owner (12-16). Nothing here
comes from a game. 44.1 kHz, 16-bit stereo WAV, loaded at start by
`src/audio/sfx.cpp`; `src/audio/sfx.h` says what each sound is for:

| File (`gd00_sfx_*.wav`) | Played when |
|---|---|
| menu_up / menu_down | moving up (left) / down (right), the mouse onto another option; changing a value |
| menu_select_1 | opening a submenu or a panel, choosing, toggling |
| menu_select_2 | back, close, cancel |
| menu_confirm_1 | APPLY in the Enhanced menu |
| menu_confirm_2 | a default restored, a mode chosen |
| menu_important_select | a big screen opens (the Enhanced menu) |
| menu_bad_choice | refused: not built yet, the end of a setting |
| menu_oops | a warning: unapplied changes, BACK before quitting, the end of a list |
| menu_game_start | a song is chosen (Go to Quickplay) |
| menu_load_data | data arrives (not used yet in The Jam!; the launcher: a disc taken) |
| menu_win / menu_fail | a song passed / failed (gameplay, later) |
| count_1 / count_2 | the count-in before a song (gameplay, later) |
| bug | something went wrong (not used yet in The Jam!; the launcher: a game did not start) |

The launcher uses a copy of some of them (`gd-engine-launcher/res/sounds/`).
