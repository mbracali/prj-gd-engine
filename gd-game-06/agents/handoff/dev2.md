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

## Stage notes round 2 (2026-12-10, R2-1..R2-8 in render/, uncommitted)
- Lab tapes were re-extracted at 17:29 (R2-9: cam.quat / cam.pre_shake, rng_a only on 2 lines). Against them:
  lights 80/104 -> 98/104; cam.pre_shake.quat 3/6 exact (+5 n/c; Fenway M4, hof M5, nine_lives M2/M3 at 0.000 deg).
  stagetest writes cam.pre_shake (CameraDirector::pose(ms, false)).
- R2-1: CameraDirector::step(ms) (from VenueStage::update, before advance) handles camera notes at
  ms + gem_offset >= note; the note's script runs on the 2nd game frame after (NoteDue queue). Without steps
  (advance-only callers): note - gem_offset + 2 x 1000/60.
- R2-2: LightShow::progress: whole-ms elapsed (floor(ms) - floor(start)), d = trunc(float(blend) x 1000), smooth;
  strobe (blend disabled): the entry's own time / motion. Housings blend the same way [I].
- R2-3: override applied in play() (mix 0.4, |s| length, clamp), never while poor; evaluate() no longer mixes.
- R2-4: VenueStage::lightPerf_ (0.6666 / 1.3333, skipped when health <= 0) separate from perf_ (band/crowd keep
  0.66 / 1.33); LightShow::setParams re-enters only on a processor-name change; perf changes before notes each frame.
- R2-5/6: shake = 5 signals, phases linear in time (analytic); reset = 5 generator A draws per shot that enables
  hand cam or drift (OPEN: when; rng_a can't tell: the lab draws ~19,751 between Fenway M1 and M2, worker threads).
  Axes: lab Fenway M4 fits k ar mx about up, k ar my about right (signs open). Drift on a 60 Hz grid from the cut
  (frame-rate independent), earlier frames' bones via Band::bonePosAt (no state change). Factor order OPEN.
- R2-8: the drummer's IK already puts the palms on Bone_IK_Hand_Slave_R/L (palm - target = 0). The 0.25 m r_hand gap
  (Fenway/hof GH3_Drummer idles) is the slave bone itself (ours x 0.353, lab 0.112): which layer animates it is open.
- Open: MaxsKC M4 lights fit a note check one frame later; M1 fits this frame's (kept).

## Open items
- Starpower anim start (render/venue_stage.cpp, VenueStage::advance): it starts at the camera cut's own time
  (shot().start). This is an inference, UNKNOWN in the spec.
- IntroTransition / introTransition() in ui/song_screen.h (used by stagetest).

## Uncommitted (mine, 2026-12-10)
- src/tests/stagetest.cpp; src/render/venue_lights.h/.cpp, venue_stage.h/.cpp, venue_camera.h/.cpp
  (candidates()); src/ui/song_screen.cpp (light counter); docs/spec/OPEN_QUESTIONS.md Q4, Q5.
