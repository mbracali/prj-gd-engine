# Developer 1 handoff (gd06 gameplay core, replay, selftest)

## Lane (engine/src)
- game/player.*: one player's judge. Hit/miss/overstrum, sustain step
  (`sustainClock`, fma accumulator, beat on the check clock, Round 24 e),
  sustain gate `kSustainGateMs` 66.0 (tapes accept (65.6813, 66.0038]),
  G-23 star window (makeGems/starsToGems/starMissNote), whammy byte
  (Round 24 a), health/invincibility (`changeHealth`).
- game/match.*: two-player rules and song end.
  - `gemLeadMs` / `platformGemOffset` (Round 23, -66 gem offset).
  - `invinciblePercent` (Round 21).
  - Battle: `fill` (input array at lead + 1000), attack pick at gem creation
    (`gemsSeen`), `select`, sudden death.
  - `SongEnd`: float32 countdown waits (Round 26), the battle no-fail and KO
    clock stops (Rounds 17, 19).
- game/faceoff_volume.h, game/autoplay.h, script/random.h (gen feed),
  script/vm.* (0x1A refs); tests/replay.* (formats 1-4, mixed, `-slow`,
  gen feed); tests/selftest_play.* (per-round checks).
- Not mine: app.cpp, render/*, ui/ui_system.*, ui/ui_movies.*, tests/walk.*.

## Test toggles still in code
- `GD06_REPLAY_GEN_SWAP=1`: swaps a line's two @attack values (p1 takes the
  first; the swap is only a check aid).
- `GD06_AUTOPLAY_MISS=<n>` / `GD06_AUTOPLAY_MISS_P2=<n>`: autoplay misses
  every n-th note. `Match::setAutoplayMiss` is the setter.

## Open item: bot-slow last frame at 0.8
- Replay-all is 100/102. Only dreampolice_expert_bot-slow _1/_2 differ:
  line 18728, star_power expected 0, found 100.
- Float32 countdown counts: k = full-delta subtractions; the wait takes
  k + 1 ticks.
  - 1.0: E wait (247757 ms) k = 14866; win delay k = 120; song_won line
    14986 = tape.
  - 0.8: E wait k = 18578; win delay k = 150; ours line 18728, tape 18727.
- Every way of forming the 0.8 delta gives the same counts. A fixed
  start-frame offset cannot fit both speeds: of the 12 variants tested,
  only "2 ticks on the first frame, 1 on the win-delay start frame" fits 1.0.
- Hypothesis: the number of `preload_song` / `waitforpreload_stream` tries
  (one game frame each) between the clock reset and the `win_song` spawn
  differs at 0.8. Needs research or the lab. Sim:
  /tmp/claude-1000/s/707650979043/scratchpad/sim/cd.py.

## Done 12-10 (uncommitted): Q1, Q2, cash after LEAVE
- vm.cpp: `=` / `!=` compare String vs WString by characters (either order).
- tests/replay.cpp: quickplay fail menu (`FailMenu`: input from H, one event
  a frame, green new press = choose, strum edge moves focus down, wraps);
  Retry: L, L+1 held; L+2 new Match + SongEnd (lead-in -3000), clock -3.000;
  paused to L+7; L+8 first moving line; 2 script draws per retry on the
  tape's own ScriptRandom (ms.random). Player columns show the failed song on
  L+2 (total_notes, seed7 10954); meter held L+2..L+3, 1 from L+4 (OPEN vs
  the scripts' L+5, comment in code).
- Strum column = bar state: a strum held on consecutive lines is one strum
  (seed tapes: 111/111 second lines cost nothing). Only seed tapes have
  consecutive strum lines. Spec (tapes.md) should say so: research.
- walk.cpp career_gate(_reopen): GD06_NO_GLITCHES=1 (the port's Glitches band in slot 5
  made every save "named"); band name entry required; no cash
  step after LEAVE.
- Replay 104/106 (only bot-slow).

## Done 12-10 (uncommitted): Round 28
- player.h `stickReading` / `stickByteV`: byte + 50-step dead zone; used by
  the whammy (player.cpp) and the battle Whammy repair (len = (rightx+1)/2
  >= 0.5, match.cpp); tilt comment. Autoplay/boss repair now alternate the
  bar between rest (0, pushed) and full down (-1).
- replay.cpp: `-slower` 0.6666667, `-slowest` 0.5 by name (delta x 60 is
  not exact in f32); tapes.md "Speed" updated.
- match.cpp: broken string bit cleared one frame after the last press
  (`brokenMending`); the Whammy attack's end left as is (UNKNOWN, comment).
- Replay 120/126: only bot-slow/-slower/-slowest _1/_2, all at the song end
  (star_power 0 vs 100 on the last line: the open song-end item below).
- Live whammy fixed: song_screen.cpp feeds `liveWhammyAxis(bar)` (= -bar,
  pressed negative as on the 360). Selftest: G-17 live-bar variant and
  "battle Whammy repair from live input: repaired" (dreampolice).

## Build and run (from the repo root, one heavy job at a time)
- `free -g` first (8 GB+ available); S=/tmp/claude-1000/s/707650979043/scratchpad
- Build: `$S/memguard.sh build cmake --build gd-game-06/engine/build/linux -j4`
- Run: `$S/memguard.sh run env SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy XDG_DATA_HOME=$S/xdg timeout N gd-game-06/engine/build/linux/gd06 "original_isos/X360 - Guitar Hero - Aerosmith (USA, Europe).iso" <switch>`
  - `--selftest` ends with "selftest: all charts fully hit".
  - `--replay-all ~/.local/share/gd-engine/tapes/gd06` prints per-group
    "N of M tapes identical".
  - `--replay <tape>`: one tape (read-only).
