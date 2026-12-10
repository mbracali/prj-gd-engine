# gd06 universal rules (Gate 9)

Every universal rule of the runbook's Phase 9 and of
`docs/guidelines/universal-behaviors.md` / `universal_mechanisms.md`, with
its status for gd06: `pass`, `n/a` or `exception` (with the reason).
Walks run with `--walktest <name>` (build/linux, offscreen, a fresh save
folder each). Checked 2026-12-10.

## Rules

| # | Rule (source) | Status | Evidence / reason |
|---|---|---|---|
| U1 | Gamepad menu (spec-gamepad-menu.md, mechanisms 1.2.1) | pass | walk `gamepads`: the yellow fret opens it, a key rebound and saved to controllers.json, the help bar's GAMEPADS opens it again |
| U2 | Enhanced menu: rows, kinds, saved at once to enhanced.json (spec-enhanced-menu.md) | pass | walks `enhanced`, `mouse`, `av_offsets`, `hyperspeed`, `cutcontent`; `--enhancedtest` (every picture option changes the frame) |
| U3 | Fresh-save defaults per OS, FPS counter on (spec-enhanced-menu.md "Default settings per OS") | pass | walk `enhanced` checks the Linux defaults: fps_counter on, borderless, 1080, sharp UI on, bloom none, 60 FPS, touch off, every cheat / accessibility / intro skip off (`enhancedProfile`, ui/port_settings.cpp) |
| U4 | Android graphics default `vulkan` (spec-enhanced-menu.md / spec-backend.md tables) | exception | the port's Android default is `local` (GLES): the fleet's W12F-19a revert (#186, #138), Vulkan crashed GH3-lineage games on phones; Vulkan stays selectable (`graphicsBackendsFor`) |
| U5 | Backends chosen at start-up, Restart Now / Later pop-up, fallback to `local` logged (spec-backend.md) | pass | walks `enhanced_backends` + `enhanced_backends_restarted` (restart in the same process, back on Enhanced); `graphicsBackendNow` / `audioBackendNow` report the one running after a fallback |
| U6 | True HDR (spec-backend.md) | exception | a saved `true` plays as Emulated: gd06 makes no HDR window surface yet (app.cpp `applyEnhancedGlobals`); the spec lists True HDR on SDL3 GPU as not shipped either |
| U7 | Skip logos, splashes, videos with green, red, Enter, Esc, Start, click, tap (mechanisms 1.1.1) | pass | walks `boot_movies_skip`, `skip_intro` |
| U8 | Enter is Start; Enter finishes text entry; Esc / Back cancels (behaviours "Menus and text") | pass | walks `cheats` (Enter finishes the cheat entry), `band_name`, `career` (name entry), `pause` (Esc pauses) |
| U9 | Esc three times on the main menu quits | pass | walk `escquit` |
| U10 | Mouse: hover focuses, click selects, right click is Back, help bar clickable | pass | walk `mouse`; walk `mouseall` (gate 6: every menu item and help-bar pill on every flow state) |
| U11 | Touch controls (mechanisms "Touch controls") | pass | walks `touch`, `touchcheat` (on-screen frets and START) |
| U12 | Keyboard default mapping, Require Strum off plays with frets alone | pass | walk `keyboard` |
| U13 | The Glitches: last band slot, everything unlocked and bought, not saved | pass | walk `glitches` (band slot 5, $1,000,000, tier 6 complete, 5 stars, the Vault bought, every venue unlocked); `glitchesSaveView` keeps the save's own store |
| U14 | No console names in the texts (runbook Phase 9) | pass | `--scripttest` "console wording" check over every script string after the PC wording (pcstrings) |
| U15 | Nothing counts before the fretboard is live | pass | gate 5 replay: 100 of 104 tapes identical from the lead-in (the 4 others: see "Tapes") |
| U16 | Song start order: venue, highway intro, music | pass | gate 7 `--stagetest` (IntroTransition), gate 5 tapes' lead-in |
| U17 | Back / Start pause the song, not the audio device | pass | walks `pause`, `pausequit` |
| U18 | Frame-rate independence (60 vs 240 fps) | pass | `--venuetest` 8/8, `--chartest` 390 lineups, `--stagetest` 6 venues at 60 vs 240 fps (gate 7) |
| U19 | Frame pacing; song clock behind the audio latency | pass | gate 5 / D18 (`timing_offset`, audio offset); Max FPS honoured (walk `mouse` sets 120) |
| U20 | Names grow left to right in text entry | pass | walk `band_name` (the original's create_enter_band_name_menu) |
| U21 | Held directions repeat with the original's times | pass | the original's menu scripts drive the repeat (screens.md); the dev keys hold for it (devaids/menu_keys.h) |
| U22 | Menu sounds never go silent | pass | walks end with `sound effects: N played, 0 lost` |
| U23 | Loading / save screens hold at least 2 s | pass | the original's memory-card sequence runs as its scripts time it (modes.md "Saving"); walks `career_gate` / `career_gate_reopen` |
| U24 | Xbox 360 game: 16:9 | pass | walk `screen_fit` (the window and the picture 16:9, app.cpp check) |
| U25 | Cheats in Enhanced: the port's, then the original's with their names; button codes keep working | pass | walks `mouse` (Air Guitar, Hyperspeed, Unlocked All Songs rows), `cheats` (the original's strum code) |
| U26 | Enable Cut Content (behaviours "The port's extras") | exception | removed by the owner (11-05, GD06-110): `cut_content` has only `off`; walk `cutcontent` checks a saved `on` is dropped |
| U27 | Enhanced options opt-in, labelled, default to the original; effects degrade to off | pass | walk `enhanced` (every option at the original on a fresh save); `--enhancedtest`; tapes below |
| U28 | Per-platform defaults in one table; Steam Deck as a preset | pass | `enhancedProfile(deck)` / `enhancedPreset("steam_deck")` (ui/port_settings.cpp) |
| U29 | Saves versioned JSON, atomic with .bak; settings enhanced.json; controllers.json | pass | game/save.cpp (.bak), EnhancedStore::save (temp + rename, version 4); walk `gamepads` writes controllers.json |
| U30 | Log every unhandled message / stub | pass | script/vm.cpp `logOnce("UNHANDLED ...")`, unhandled names logged once |
| U31 | Dev aids: scripted keys, screenshots, screen jumps, --selftest, --walktest | pass | engine/src/devaids, tests/ (selftest, walk, uitest, replay) |
| U32 | game-info.yaml version equals the engine's; CHANGELOG section | pass | both 0.0.1 (game-info.yaml, engine/CMakeLists.txt); bumps only when the owner asks |
| U33 | Folder layout as gd-game-02 | pass | README.md, agent-instructions.md, CHANGELOG.md, local_build.sh, build_commands/, docs/, engine/, tools/, agents/ |
| U34 | Never commit game data / rips / decompiler output | pass | extracted/, ghidra/, research/ are not tracked (repo_guard at PR time) |
| U35 | Online (behaviours, runbook gate 8) | exception | Xbox LIVE greyed, not selectable (GD06-101; modes.md port note); walk `online` |
| U36 | Accessibility: Easy Chords (mechanisms "Accessibility") | pass | walk `mouse` (off on a fresh save, on, exported and loaded back) |

## Walks (gate 9)

| Walk | Result |
|---|---|
| gamepads | passed |
| enhanced (new, tests/walk.cpp) | passed |
| mouse | passed |
| glitches | passed |
| touch, escquit, skip_intro, boot_movies_skip, keyboard | passed |

## Tapes with every Enhanced option off and on

`--replay` / `--replay-all` read `GD06_ENHANCED_ALL` (tests/replay.cpp):
`0` every option off (`off` / `none`, else the first value), `1` every
option on (each choice's last value) except the gameplay cheats, `cheats`
every option on. Applied with `applyEnhancedGlobals`, as the game does;
nothing is saved. The offsets stay 0 (calibration values, not options).

| Run | Result |
|---|---|
| unset (as before) | 100 of 104 |
| `GD06_ENHANCED_ALL=0` | 100 of 104, the same 4 and the same first differences |
| `GD06_ENHANCED_ALL=1` | 100 of 104, the same 4 and the same first differences |
| `GD06_ENHANCED_ALL=cheats` | 0 of 104 (expected: see the exception) |

The 4 tapes that differ in every run: `dreampolice_expert_bot-slow_1/_2`
(accepted partial, D19) and the new lab tapes `dreampolice_expert_seed7_1/_2`
(song_time -3.000 expected, 10.583 found at line 1120: a gate 5 item, not
Enhanced).

Exception: the gameplay cheats and accessibility options (`hopo_mode`
forgiving, `easy_chords`, `cheat_multiplier`, `cheat_full_sp`,
`cheat_unlock_all`, `autoplay`, `no_fail`) change the score or the notes by
design; every tape differs with them on (multiplier 4 from line 0). They are
off on a fresh save (walk `enhanced`), so the original's game is unchanged.
