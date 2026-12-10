# Developer 2 handoff (gd06, stage / venue / characters / input)

## Lane
- `engine/src/app.cpp`, `ui/natives_game.cpp`, `ui/natives_flow.cpp`, `ui/song_screen.*` (input handling)
- `engine/src/input/`, `engine/src/render/` (venue, cameras, lights, band, highway, HUD drawing)
- `data/band.*`, `tests/chartest*`, `tests/venuetest*`, `tests/stagetest*`, `tests/enhancedtest.cpp`

## Tests (from the repo root; build with memguard at -j4, one game instance at a time)
- Build: `scratchpad/memguard.sh build cmake --build gd-game-06/engine/build/dev2 -j4`
- `SDL_VIDEO_DRIVER=offscreen gd06 <disc> --venuetest`: the score bulbs (L-U3), the stage.md 2.5 screenoffset
  check against the lab camera records (tapes/gd06/stage/cam), and every venue's cameras and lights at 60 vs 240 fps.
  Options: GD06_VENUE, GD06_VENUETEST_SONG, GD06_VENUETEST_FRAMES, GD06_VENUETEST_SHOTS.
- `SDL_VIDEO_DRIVER=offscreen gd06 <disc> --chartest`: every character, outfit and instrument, plus the band in
  every venue at 60 vs 240 fps (expected-off-screen checkpoints, 390 lineups). GD06_CHARTEST_SHOTS saves grids.
- `gd06 <disc> --stagetest`: gate 7. Six venue/song pairs (stage.md 4.3) played by the bot with the 360 offset (-66).
  At the 5 moments it writes the stage.md 4.1 keys (rng_a, cam, light + 4 poor01 sample lights, band: profile,
  body, stance, anim, anim_t, blend, root, bones head/chest/l_hand/r_hand) to
  `$GD06_STAGETEST_OUT/<zone>_<song>_bot_<fps>.jsonl` (default `./stagetest`).
  It checks 60 vs 240 fps, and against `~/.local/share/gd-engine/tapes/gd06/stage/<zone>_<song>_bot_1.jsonl` when present.
  Options: GD06_STAGETEST_VENUE, GD06_STAGETEST_TRANSITION (default Intro).
- Replay: `gd06 <disc> --replay-all ~/.local/share/gd-engine/tapes/gd06` (the dir argument is required).

## Status (2026-12-10)
- venuetest 8/8 at 60 and 240 fps; bulbs 15/15; screenoffset 139833/139833.
- stagetest: 6 venues, 5/5 moments agree at 60 vs 240 fps; no lab tape yet.

## Open items
- Stage tapes: the lab tapes are not here yet. When they arrive, run --stagetest; every lab key we lack is
  printed as "not in our tape yet". The tolerance is 1e-4 relative (venuetest's) and must be confirmed against stage.md 4.x.
  The bone choice is ours (head=bone_head, chest=bone_chest, hands=first of bone_palm/hand/wrist_l|r) and the lab must confirm it.
- Starpower anim start (render/venue_stage.cpp, VenueStage::advance): it starts at the camera cut's own time
  (shot().start). This is an inference, UNKNOWN in the spec. The old code started it at the render frame, which made it frame-rate dependent.
- IntroTransition / introTransition() moved into ui/song_screen.h (used by stagetest); no behaviour change.

## Uncommitted (mine)
- engine/CMakeLists.txt (stagetest source), src/main.cpp (--stagetest flag)
- src/tests/stagetest.cpp, src/tests/stagetest.h (new)
- src/render/band_anim.h (bodyState), venue_camera.h (lockTo), venue_lights.h/.cpp (debug, snapshotLights)
- src/render/venue_stage.cpp (Starpower start), src/ui/song_screen.h/.cpp (IntroTransition moved)
- Not mine: src/tests/walk.cpp, tools/replay_check.sh
