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

## Status (2026-12-10, after the lab stage tapes)
- stagetest vs lab (per key, all venues): lights 80/116 (was 66), cam.fov 15/19 (+5 n/c), cam.pos 2/16 (+4 n/c),
  cam.quat 0/3 (+2 n/c), rng_a 0/4, bones 0/200. 60 vs 240 fps agree everywhere.
- Reporting: lab lines by their "moment" key (a missing moment is not compared); quat q or -q; per-key and
  per-venue tallies ("lab keys:"); a camera that fits another entry of our shot's array is "not comparable".
  Diagnostics: GD06_STAGETEST_NOTES (light/camera notes, snapshot sample values), GD06_STAGETEST_BONES
  (all bones in the tape), GD06_STAGETEST_COUNTER (light counter at song start).
- Lights fixed: iterator offset = gem_offset (-66) + 100, notes handled on game frames (VenueStage::update
  only), blend starts at the frame time. Counter carried from song to song in the app (song_screen.cpp
  sessionLightCounter; VenueStage::setLightCounter / restartLights).
- Bones: tape read stale poses (nothing evaluated headless); now Band::evaluate(ms) first. Convention
  (world, bone origin, bone_head/chest/palm) confirmed; the gaps are clips and placement.
- Regressions after the change: venuetest 8/8 (60/240), chartest ok, selftest ok, replay_check 128/132 (4 guitar; replay does not use the stage).
- Open for research: docs/spec/OPEN_QUESTIONS.md Q4 (blend curve: smoothstep fits within 0.06; colour
  override formula; performance-change timing) and Q5 (camera sway / still shots, drummer r_hand).

## Open items
- Starpower anim start (render/venue_stage.cpp, VenueStage::advance): it starts at the camera cut's own time
  (shot().start). This is an inference, UNKNOWN in the spec.
- IntroTransition / introTransition() in ui/song_screen.h (used by stagetest).

## Uncommitted (mine, 2026-12-10)
- src/tests/stagetest.cpp; src/render/venue_lights.h/.cpp, venue_stage.h/.cpp, venue_camera.h/.cpp
  (candidates()); src/ui/song_screen.cpp (light counter); docs/spec/OPEN_QUESTIONS.md Q4, Q5.
