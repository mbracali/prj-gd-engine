# gd06 takeover audit (phase T): gates 2 to 11 on the current code

Date: 2026-12-09. Commit: `2455c88` (branch `feature/gd06-next-level`, working tree with no source changes).
Tester: clean room. Read only: `engine/src` (tests, walks), `tools/`, `docs/guidelines/`, launcher scripts and tests, disc data listings, run logs.

Builds used:

- **B1** `gd-game-06/engine/build/linux/gd06`: the owner's fresh build (`tools/quicktest.sh gd06`), `GD06_VIDEO=OFF` (no FFmpeg, so no XMA decoder). This is the quicktest default and the "Play (dev)" binary in PROGRESS.md.
- **B2** `gd-game-06/engine/build/linux-video/gd06`: the same commit, `GD06_VIDEO=ON` (FFmpeg). Rebuilt once by me at -j4 (`cmake --build build/linux-video -j4`, 36 steps, 29 s), because it was older than the code and B1 cannot start a song. Every gameplay result below comes from B2 unless it says B1.
- **B3** `gd-engine-launcher/build/linux` launcher + its `gd-game-06/gd-game-06.so` module (12-09 09:19, same size as the 1.1.18 bundle's module). Used for the launcher, Explore and odd-path checks.

How the runs were made (B2): `cd gd-game-06/engine && XDG_DATA_HOME=<new empty folder> SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy SDL_GAMECONTROLLER_IGNORE_DEVICES=0x1bad/0x0002,0x045e/0x028e SDL_JOYSTICK_IGNORE_DEVICES=0x1bad/0x0002,0x045e/0x028e build/linux-video/gd06 "<repo>/original_isos/X360 - Guitar Hero - Aerosmith (USA, Europe).iso" <switch>`. `<CMD>` below means this line. Logs: `/tmp/claude-1000/s/707650979043/scratchpad/logs/linux-video-<name>.log` (a temporary folder: copy them out if you want to keep them). B1 logs: `~/.cache/gd-quicktest/`.

Main facts:

- `gd-game-06/docs/spec/` is **empty**. No spec exists and no tape exists, so no expected value comes from a spec or a tape. Every result below is "our tests agree with our code". At most `partial`, never `pass`, for every gate that holds a game system.
- `--replay` does not exist (`gd06 --help` has no such switch). No tape of the original exists.
- The whole `engine/src` is a copy of gd04 (GH3). Leftovers from GH3 show up in the tests: `--enhancedtest` loads `slowride` (not on this disc), `chartest` asks for GH3 characters (`GH3_Singer_BretMichaels`, `boneman_Axel.pak.xen`), the `pause` walk picks menu row 3 (GH3's order), `--help` says "GH3's own menus", and the selftest says "GH2's types".

## 1. Audit table

| Gate | Status | Evidence | Copied systems inside | Open bugs |
|---|---|---|---|---|
| 2 Data | **fail** | Build: `cmake --build build/linux-video -j4` (B2), the same in B1 `~/.cache/gd-quicktest/gd06-build.log`: **2 warnings** `-Warray-bounds` from `src/ui/port_gamepads.cpp:478` (`drawBox`, `kPlayerColors[size_t(p)]`). `<CMD> --formattest`: `paks: 620, files: 39372` ... `qb: 2525 files, 46347 sections, 17436 scripts, 0 unused bytes` / `formattest: all files parse` (rc 0, 34 s). Only reads the `.pak.xen` files: the disc has 804 files under DATA (620 pak, 61 fsb, 61 dat, 32 bik, 14 img, 7 pab, 4 bin, 1 qb, 2 toc, 2 png). `<CMD> --sfxtest`: `banks: 61, samples decoded: 648, 13.6 hours of audio` / `sfxtest: every sound decodes`. `<CMD> --shadertest`: `all 429 shader programs compiled`, `material templates: 3 not translated (control flow not supported)`. "5 random files per type look and sound right": **not tested** (no reference, no spec) | data readers (pak, qb, img, scn, skin, havok, fsb, fnt), audio decode, shaders | warnings in port_gamepads.cpp:478; the 32 `.bik.xen`, 14 loose `.img.xen` and the `.bin.xen`, `.toc` files are not read to the end by any test; 3 material templates not translated |
| 3 Boot | **partial** | `<CMD> --walktest boot` (B2): `walk: reached main_menu_fs at 11777 ms`, `black frames: 0`, `walktest boot: passed`. Launcher (B3, Xvfb): `gd-engine-launcher/tests/explore_light.sh 06` log `~/.cache/gd-explore-light/gd06-default.log`: `disc folder ... 20 .iso, 1 known`, `explore: ...: 46 models (35 bodies, 186 instruments)`, `gd06 Chars / Axel: ... PASS default/flat 1.12, bright/default 1.57`. Launcher `--play gd-game-06 --iso <odd path> --exit-after -- --walktest boot`: `game gd-game-06: gd06 0.0.1 started`, `walktest boot: passed`, `black frames: 0` | boot script VM, flow manager, UI, video (movies), fonts, launcher module entry, Explore | none at this gate. The black-frame probe starts at the first lit frame only |
| 4 First song | **fail** | B1 (owner's quicktest build): `quickplay FAIL 52` - `song: cannot start dreampolice: built without FFmpeg (GD06_VIDEO OFF): no XMA decoder`, then `walk: FAILED: waited 30000 ms for song (flow state: quickplay_fail_song_fs)`. B2: `<CMD> --walktest quickplay` `walktest quickplay: passed` (72 s), `song: first gem (3473 ms) at 3483.5 ms ... audio clock -0.5 ms`, `sound effects: 36 played, 0 lost`, `black frames: 0`. Sound heard: **not tested** (dummy audio driver). Explore plays songs: **not tested** (no test). Tape of the original: **none exists** | chart reader, judge, score, audio streaming (FSB/XMA), mixer, highway, venue, band | the dev build (`build/linux`, quicktest default and PROGRESS "Play (dev)") cannot play any song; the game then shows the FAIL SONG screen instead of an error |
| 5 Gameplay | **not tested** (NOT PROVEN) | `gd06 --help`: no `--replay` switch, no tapes. `<CMD> --selftest` (B2, and B1 4 s): `songs: 64`, `charts: 469, notes: 235957`, `autoplay: ... charts failing 0`, `two players: co-op 196 charts ..., battles 64`, `all input checks passed`, `selftest: all charts fully hit`. Left-handed: `<CMD> --walktest lefty`: `walktest lefty: passed` (pad A = green in the song, off in the menus). "Nothing counts before the highway is visible": no test | judge, score, star power, rock meter, HOPO, sustains, input, lefty | judge timing is not checked against anything outside our code |
| 6 Screens | **fail** | `<CMD> --uitest`: `uitest: 226 flow states started, 8 built no element: career_play_song_fs career_select_style_fs coop_quickplay_play_song_fs mp_faceoff_play_song_fs mp_faceoff_split_off_flow_for_character_select_fs online_play_song_fs online_select_style_fs options_video_play_state_fs`; it does not count unsupported elements or missing fonts. `<CMD> --walktest mouse`: **FAILED** `hovering did not focus main_menu_options_text`. `--walktest mouseall`: **FAILED**, same line. HUD 1 player: `hud: score 283 ... missing textures 0` (uitest), practice `hud: ... missing textures 0`. HUD 2 players: `faceoff` passed with 1 song, `coop` passed but plays **no** song (`songs started 0`), `battle` passed with **0** songs. HUD 4 players: not tested. `fuzz` walk: does not exist | UI system, screen elements, fonts, flow manager, mouse mapping, HUD | mouse hover does not focus a main-menu item; `--scripttest` also shows 46 unhandled natives at boot |
| 7 Stage | **fail** | `<CMD> --venuetest` (370 s): `venuetest: dreampolice, 6 venues ... all 6 venues drawn; cameras and lights frame-rate independent`, each `60/240 fps: 993 checkpoints identical`, `0 missing` textures. `<CMD> --chartest` (345 s): **`chartest: 18 failures`**, first `chartest: FAIL Singer_Bret Singer_Bret + Microphone_Male: Singer_Bret: no skeleton GH3_Singer_BretMichaels`. Right band per song: no test (quickplay log: `band: Johnny, Drummer, Bassist, Singer` on dreampolice, not checked against anything) | venue loader, lights, cameras, shaders, band skinning/anims, ragdoll, crowd, particles | 18 chartest failures (list below); band leaves the camera framing in z_hof (26), z_JPPlay (20), z_MaxsKC (5) |
| 8 Modes | **fail** | Passed: `career` (1 song, ends on `career_setlist_fs`), `store`, `practice` (4 songs), `faceoff` (1 song), `coop` (0 songs), `battle` (0 songs), `hub`, `venues`, `attract` (1 song), `lose`. **Failed**: `career_tier` `tag career_song1_tier1.stars=5 is 3`; `options` `waited 20000 ms for options_top_rockers_difficulty_select_fs (flow state: options_top_rockers_select_mode_fs)`; `pause` `waited 20000 ms for quickplay_select_difficulty_fs (flow state: mp_select_controller_fs)`; `glitches` `tag careertier8.complete=1 is 0`. Online not selectable: the `mouse` walk's first checks pass (Up from CAREER wraps to OPTIONS, hover on ONLINE focuses nothing) before it fails. Career close / reopen / progress kept: no walk | career progression, store, practice, multiplayer flows, save | first tier cannot complete in the walk; options' Top Rockers path differs from the walk |
| 9 Universal | **fail** | Passed: `gamepads`, `skip_intro` (`check:skipped_movies=atvi,ro_logo,ns_logo,intro`), `escquit` (`passed (Back x3 quit)`), Enter is Start (quickplay walk `key:Return` on difficulty and Top Rockers). **Failed**: `mouse` (above); `glitches` (above); `enhanced_backends` `the Restart Now / Later pop-up is closed`; `--enhancedtest` rc 2 `enhancedtest: not on the disc: DATA/COMPRESSED/SONGS/slowride_song.pak.xen`; `--scripttest` rc 1 **`scripttest: 14 FAILED`**, console wording, first `FAIL console wording in xbox360_live_not_allowed: "The current gamer profile is not enabled for Xbox LIVE multiplayer game play."` (also `create_main_menu: "Xbox LIVE"`, `check_for_any_input: "Xbox 360 controller and press START to continue."`) | input, port menus (Enhanced, Gamepads), save, text substitution (pc_strings) | console names in 14 texts; Enhanced backends pop-up; enhancedtest uses a GH3 song |
| 10 Compare | **not tested** | not started | all | - |
| 11 Packages | **partial** | `gd-engine-launcher/scripts/verify_bundle.sh`: `gdul-1.1.18-linux-x86_64 complete (8 game module(s) ...)`, `gdul-1.1.18-linux-x86_64.AppImage complete (8 ...)`, `gdul-1.1.16-steamdeck-x86_64` rc 0 (gd06 module of 11-18), `gdul-1.1.18-windows-x86_64` rc 0 (`gd-game-06.dll` of 11-29), each with `gd-game-06/` and its FFmpeg libraries. Android: the only bundle, `gdul-1.1.15-android-arm64.apk`, has **no** `libgd-game-06.so` (its game-info says `ready_to_play: false`), so Android is **not tested**. `gd-game-06/local_builds/` is empty. Odd path (B3, Linux): ISO hard-linked as `~/.cache/gd06-audit/Jogos é ção [X360] (teste)/GH Aerosmith [ação] (é).iso`, launcher `--play gd-game-06 --iso <it>`: `disc: ... (Guitar Hero: Aerosmith disc: 64 songs)`, `walktest boot: passed`. CHD: **not tested** (no Aerosmith CHD and no `chdman` on this machine) | launcher module entry, disc reader (xdvdfs) | no Android build with gd06; Steam Deck and Windows bundles are older than the code |

## 2. Failing checks

| # | Test (build) | First difference | Log | Repeat |
|---|---|---|---|---|
| F1 | quickplay walk (B1) | step `song` after `quickplay_setlist_fs` at 14718 ms: expected the song playing within 30000 ms, found flow state `quickplay_fail_song_fs`. Cause line: `song: cannot start dreampolice: built without FFmpeg (GD06_VIDEO OFF): no XMA decoder`. `tools/quicktest.sh` takes `build/linux` for gd06 (`GD06_BUILD` default), which is configured `GD06_VIDEO:BOOL=OFF`. The same walk passes on B2 (FFmpeg) | `~/.cache/gd-quicktest/gd06-quickplay.log` line 48 | `tools/quicktest.sh gd06 --no-build` (or `GD06_BUILD=build/linux-video tools/quicktest.sh gd06 --no-build`, which passes) |
| F2 | build warnings (B1, B2) | expected 0 warnings, found 2: `-Warray-bounds` at `src/ui/port_gamepads.cpp:478` (`drawBox`) | `~/.cache/gd-quicktest/gd06-build.log` lines 35, 44 | `touch src/ui/port_gamepads.cpp && cmake --build build/linux -j4` |
| F3 | `--scripttest` (B2) | expected 0 console names in the texts, found 14. First: `xbox360_live_not_allowed: "The current gamer profile is not enabled for Xbox LIVE multiplayer game play."`. Note: the struct-string branch of the check (scripttest.cpp:71) tests the raw text, without `pcstrings::pcText`; the token branch (line 80) tests the text after it. Some of the 14 may be test false positives | `logs/linux-video-scripttest.log` | `<CMD> --scripttest` |
| F4 | `--walktest mouse` (B2) | on `main_menu_fs`, after `hover:menu:main_menu_options_text`: expected `main_menu_options_text` focused, found it not focused (`hovering did not focus main_menu_options_text`). The earlier checks of the same step pass (ONLINE greyed) | `logs/linux-video-walk-mouse.log` | `<CMD> --walktest mouse` |
| F5 | `--walktest mouseall` (B2) | same as F4 | `logs/linux-video-walk-mouseall.log` | `<CMD> --walktest mouseall` |
| F6 | `--walktest glitches` (B2) | on `career_character_hub_fs` (18390 ms): expected `careertier8.complete=1`, found 0 | `logs/linux-video-walk-glitches.log` | `<CMD> --walktest glitches` |
| F7 | `--walktest pause` (B2) | after `main_menu_fs` keys Down, Down, Confirm: expected `quickplay_select_difficulty_fs`, found `mp_select_controller_fs`. The walk uses GH3's main-menu order (walk.cpp:258 `{D, D, C}`); the quickplay walk uses `{D, C}` for Aerosmith (walk.cpp:50). Probably a test bug | `logs/linux-video-walk-pause.log` | `<CMD> --walktest pause` |
| F8 | `--walktest career_tier` (B2) | on `career_newspaper_fs` (62774 ms) after Dream Police: expected `career_song1_tier1.stars=5`, found 3. The walk comment relies on `GD06_WALK_FULLSTARS`, which no code reads | `logs/linux-video-walk-career_tier.log` | `<CMD> --walktest career_tier` |
| F9 | `--walktest options` (B2) | after `options_select_option_fs` Down x7, Confirm (31174 ms): expected `options_top_rockers_difficulty_select_fs`, found `options_top_rockers_select_mode_fs` | `logs/linux-video-walk-options.log` | `<CMD> --walktest options` |
| F10 | `--walktest enhanced_backends` (B2) | on `port_enhanced`, `click:row:audio_backend`, `click:option:1` (miniaudio): expected the Restart Now / Later pop-up open (`check:asking=1`), found it closed | `logs/linux-video-walk-enhanced_backends.log` | `<CMD> --walktest enhanced_backends` |
| F11 | `--enhancedtest` (B2) | rc 2 at the start: `enhancedtest: not on the disc: DATA/COMPRESSED/SONGS/slowride_song.pak.xen` (a GH3 song hard-coded at enhancedtest.cpp:72) | `logs/linux-video-enhancedtest.log` | `<CMD> --enhancedtest` |
| F12 | `--chartest` (B2) | 18 failures. First: `Singer_Bret ... no skeleton GH3_Singer_BretMichaels`. Then `Aero_Singer_walk ...: no body animation played`; `Singer_Bret_Alt` (no skeleton); BradW x4 and TomH x4 `no Starpower anim in Stance_A`; `Singer_Male + Microphone_ST_YoMama / DoMeYeah` `bone 126 is not in the skeleton (118 bones)`, `Miracas / Harmonica` bone 127; `z_hof: 26 of 767 framed checkpoints lose their member, first Guitarist at 104500 ms (STAGE_High01)`, `z_JPPlay: 20 of 670 ... first vocalist at 118750 ms (SINGER_CloseUp04)`, `z_MaxsKC: 5 of 633 ... first vocalist at 62750 ms (SINGER_Vert_Up01)` | `logs/linux-video-chartest.log` | `<CMD> --chartest` |

Logs folder: `/tmp/claude-1000/s/707650979043/scratchpad/logs/`.

## 3. Missing tests (runbook names)

- `--replay` and the tapes of the original (gate 5; gate 4 "a tape of the original exists")
- `formattest` over every disc file, not only `.pak.xen` (`.bik.xen`, loose `.img.xen`, `.bin.xen`, `.toc`, `.pab.xen`) (gate 2)
- 5 random files per type checked against a reference (textures, models, fonts, sounds) (gate 2)
- Explore plays songs (launcher songs tab, gate 4)
- notes follow the music measured against the audio (only `audio clock -0.5 ms` exists) (gate 4)
- nothing counts before the highway is visible (gate 5)
- `uitest` counts of unsupported elements and missing fonts (gate 6)
- every option and legend clickable with the mouse, pause included (`mouseall` exists but fails first; pause by mouse not covered) (gate 6)
- `fuzz` walk with 10 seeds (gate 6)
- HUD complete for 2 players in a song (coop and battle walks play no song) and for 4 players (gate 6)
- right band on stage for each song (gate 7)
- career first tier, reward, close, reopen, progress kept (gate 8)
- `enhanced` walk (only `enhanced_backends` and the mouse walk touch it; `--enhancedtest` is broken) (gate 9)
- no console names in the texts as the player sees them (the scripttest check reads the scripts, not the screens) (gate 9)
- launcher ISO and CHD from a path with spaces, accents and brackets (done by hand here, no test) (gate 11)
- Android bundle with gd06 (gate 11)

## 4. Owner checklist

No reference picture or spec exists, so no measured value can be called right. Numbers are kept for the next comparison.

| Item | Result | Evidence |
|---|---|---|
| Band, menus, venues not too dark or bright | not yet | `GD06_WALK_SHOTS=<dir> <CMD> --walktest boot`: menu.bmp 1024x576 mean luma 81.7, clipped (>=250) 0.13 %, black (<=8) 1.40 %. `--walktest quickplay`: highway.bmp mean 48.3, clipped 0.20 %, black 16.07 %; highway2.bmp mean 42.1, clipped 0.01 %, black 29.83 %. No reference to compare |
| Same light after a song | not yet | no shot of the main menu after a song (quickplay ends on the setlist) |
| White text is white | not yet | no measurement |
| Band of the song on stage | not yet | quickplay log `band: Johnny, Drummer, Bassist, Singer` on dreampolice; chartest uses `Axel` in every venue; nothing to check against |
| Hands on neck | not yet | no measurement |
| Drummer hits | not yet | quickplay `particles: 44 drum kicks launched`; no hand/stick contact measure |
| Crowd moves | not yet | quickplay `song hooks: ... (3D) Crowd_PlayAnim 8`; venues have 6-10 crowd-card meshes; no motion measure |
| Highway intro / leaves at right time | not yet | `song: transition cameras_intro, 8000 ms (full)`, first gem at 3473 ms; no expected time |
| HUD gauges leave at song end | not yet | no measurement |
| Whammy changes sound | not yet | selftest DSP unit: `fast pitch: 414.9 Hz at pitch 0.943` (440 Hz in); quickplay `whammy_on 12, whammy_off 11`. The 0.943 comes from our code, not a spec; not heard in a song |
| Menus not cut or doubled | not yet | no measurement |
| No black frame between screens | pass (our probe) | boot `black frames: 0`, quickplay (Top Rockers to setlist) `black frames: 0`, launcher-started boot `black frames: 0` |
