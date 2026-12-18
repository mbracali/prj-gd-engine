# gd-game-00 "The Jam!" — Wave 01 working notes

Owner brief: first wave of our own engine — look & feel, background, main menu,
widgets, Enhanced (Graphics) menu. Branch `feature/the-jam-wave01`.

## Verified facts (2026-12-16)
- Module ABI: `extern "C" GD_MODULE_EXPORT int gd_game_run(const GdHost* host)`
  (`gd-engine-launcher/sdk/gd_host.h`). Modules are dlopen'ed shared libs
  (`gd-engine-games/<id>/<id>.so`). Shim: `sdk/gd_module_shim.{h,cpp}`.
  Model: end of `gd-game-02/engine/CMakeLists.txt`, `build_module_NN` in
  `gd-engine-launcher/scripts/build.sh`.
- Enhanced menu reference: gd01 `engine/src/ui/select_panels.cpp` (`EnhancedPanel`,
  items at ~:1052), defaults/choices in gd01 `app.cpp` (`enhancedDefaults`,
  `enhancedChoices`, presets `enhancedPreset`). Persisted as `enhanced.json`.
  `gd-engine-core/ui` is README-only: no shared menu code exists.
- Core render: `gd-engine-core/render` has OpenGL3 / SDL GPU / Vulkan devices
  (`Backend {OpenGL3, SdlGpu, Vulkan}`); Vulkan off on Apple.
- Song readers in core: gh1, gh1enc, gh2, gh3, rb1. NO reader for GH World Tour
  (gd-game-07) or GH Metallica (gd-game-10). NO album-art API anywhere.
  RB1 = gd-game-05. Other games' discs arrive via `GdHost.extra_discs`.
- Commits: `git commit -s`, as owner, no AI co-author lines (agent-instructions.md).
  Run `python3 .github/scripts/repo_guard.py` before commit. Never bump versions.
- Backlog: `docs/tasks/gd-backlog.md`, IDs `GD00-nnn`, needs a new gd-game-00 section.

## Wave-01 decisions (defaults taken, owner may override)
- Owner's Enhanced table (brief section 0) wins over the generic spec for gd00:
  Modes = Potato, Steam Deck, Confort rocking!, Confort rocking+!, Max out (FHD),
  Max out (4K), Good old days.
- Covers: provider chain = `engine/songs/*/cover.*` then RB1 disc (when shared);
  missing slots stay empty (brief allows). GHWT/Metallica readers = later wave.
- gd00 needs no ISO; standalone exe first, launcher row overhaul deferred.

## Look & feel (from GH7 prototypes)
Dark charcoal, film grain + vignette, cream thick frame bars, orange glowing
selected row, sepia/dim album art, heavy rounded sans caps, fret-colour legend
chips bottom-left. Accent orange from `engine/res/logo/gd00_logo.png`.

## Build & run (macOS dev machine)
- The agent shell runs under Rosetta (uname -m = x86_64) but Homebrew SDL3 is
  arm64: always build natively:
  `arch -arm64 /bin/zsh -c 'cmake -S engine -B engine/build/macos -G Ninja && ninja -C engine/build/macos gd00'`
- Run: `arch -arm64 engine/build/macos/gd00.app/Contents/MacOS/gd00 --windowed --shot /tmp/x.png --shot-delay 3 [--walk career]`
  (no `timeout` on macOS: background it and kill after N s).
- Self-tests: `gd00 --selftest`. Walks: app/walks.cpp.
- macOS graphics: SDL3 GPU needs MoltenVK for SPIR-V, so the Mac falls back to
  OpenGL3 (expected). Linux / Windows / Deck default to Vulkan.

## Code map (engine/src)
- app/: App (loop, input, screen stack, legend, FPS), registry.h (seams:
  makeMainMenu, onShutdown, SelfTest, walks), selftest.cpp, walks.cpp.
- render/: gfx (canvas batcher, 1080 units tall), font (SDF atlas + Material
  Icons by name), frame (targets + post chain), shaders.cpp (gd dialect).
- settings/: the owner's Enhanced table, presets, enhanced.json.
- Canvas: y down, 1080 tall, width = 1080 * aspect. Textures only outside layers (Screen::prepare).

## Wave 01 state (2026-12-16)
- Done: foundation, settings, Enhanced menu (ui/enhanced_screen.cpp), cover wall
  (ui/background.cpp + ui/sleeve.*; GD00_FAKE_SONGS=N), news (ui/news_widget.cpp,
  net/*; GD00_NEWS_FIXTURE, GD00_NEWS_URL), jukebox (songs/library.cpp,
  audio/music_player.*, ui/music_widget.cpp), main menu (ui/main_menu.cpp), touch pad.
- Walks: career, career_band, quickplay, options, graphics, graphics_dropdown,
  graphics_mode (applies Potato mode: saves enhanced.json!), back.
- Never `pkill -f "MacOS/gd00 --windowed"`: it kills agent shells too; kill by PID.
- Open: GH3 audio needs GD00_FFMPEG_DIR; music widget has its own sleeve (could use
  ui/sleeve.h); no menu sounds; launcher row (GD00-009); calibration (GD00-010).

## Gamepads (2026-12-16, GD00-019)
- input/pads.* is the only keyboard / pad entry: App::handleEvent hands every key
  and pad event to pads().handle(), which emits menu Action edges (helpers + a
  guitar / drum kit's bound frets and strum, merged per device; a gamepad's frets
  are not menu inputs). controllers.json: SDL pref dir gd-engine/gd00/.
- ui/gamepads_screen.cpp: configure + test. Picture hotspots are in the PNGs'
  1600x900 space (guitarSpots / drumSpots); the gamepad is drawn (padButtonPoint).
- Walks pads, pads_bindto, pads_customize, pads_capture, pads_test (raw keys go
  through SDL_PushEvent; no walk saves controllers.json except via Instrument /
  Bind to changes). GD00_FAKE_PAD=<profile key> adds a pretend controller;
  GD00_PADS_DEMO=detect | customize[:n] | capture[:n] for screenshots.


## Wave 02 (2026-12-16, GD00-021..024)
- Song list: ui/song_list.cpp (makeSongListScreen + SongListOptions in ui/widgets.h).
- Charts: SongLibrary::chart() builds game/chart.h's Chart: guitar from the readers'
  loadChart, bass / drums from rawMidi (game/midi.*, game/chart_build.*). GH1 / GH3 have
  guitar only. GD00_CHART_DUMP=<key|game|all> gd00 --selftest dumps and checks them.
- Stems: SongLibrary::openStems() (per-part gain, 30 ms ramps). GH3 needs FFmpeg (none here).
- Rules: game/rules.* (pure, self-tested). Clock: audio/song_player.* (frames handed to the
  device, minus lead-in and latency). Screens: ui/play_setup.cpp then ui/gameplay_screen.cpp
  (PlaySession in ui/gameplay.h). Pads menu input is off while playing; Start / Esc pause.
- Screenshots: GD00_PLAY_AUTOSTART=1 GD00_AUTOPLAY=1 gd00 --walk songs_pick (guitar),
  GD00_AUTOPLAY=1 --walk play_drums (a Rock Band song on drums).
