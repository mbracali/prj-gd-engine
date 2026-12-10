
## L-S5 / L-S3 status (stopped: ballooning)

- **L-S5, how a snapshot is played** (native `LightShow_PlaySnapshot`):
  - It needs the light show to be active. It reads `name`, `save` and
    `usesnapshotpositions` (the last two as `true` / other) and looks
    the snapshot up in `venuesnapshots`.
  - With `save`, it stores the name as `previous_snapshot`.
  - It then applies each listed light entry through
    `ApplySnapshotToLight`: `light_setparams` on `lightchecksum`, or on
    a `housingchecksum` `pm_setparams` (position morph, when the object
    has one) plus `lightvolume_setparams`.
- **L-S5, still `UNKNOWN`**:
  - the blend curve, which is inside the light / position-morph
    components' parameter morph and was not decoded;
  - what "positions" changes beyond choosing the position-morph path;
  - what a disabled blend does.
- **L-S5, the performance change**: there is no script call that sets
  `performance` other than the start (`medium`). The change is made in
  native code, which I did not find. `UNKNOWN`.
- **L-S3**: not decoded this round. `UNKNOWN`, still needs the lab.

### E4. The 8,000 ms song-won transition: a game-clock rule (resolved from code)

This replaces E / E3 as the cause of the one-frame difference.

**What the wait reads.**

- The transition's wait (`Transition_Play_Spawned`) reads
  `GetSongTimeMs`. That is the game's song clock, a 64-bit seconds
  value advanced by each frame's delta. It is not a host or real-time
  counter.
- `GetSongTimeMs` returns float32(float32(clock) x 1000 +
  `time_offset`), in one fused single-precision multiply-add.
- At the start, t0 = float32(float32(clock) x 1000), and
  `time_offset` = -t0.
- Every gameframe after that: time = float32(float32(clock) x 1000 -
  t0). The transition ends on the first frame where 8,000 <= time.
- Because the clock is first rounded to float32 seconds (about 15 to
  30 microseconds per step at 240-320 s), whether 480 summed deltas
  (8.0000004 s) reach 8,000 depends on where the start clock falls.

**Check** (start = the song-won frame, deltas float32 1/60):

| Song | Start line | Frames | Ends on line |
| --- | --- | --- | --- |
| dreampolice | 14,986 | 481 | 15,467 |
| movinout | 18,723 | 481 | 19,204 |
| kingofrock | 19,335 | 480 | 19,815 |

kingofrock's stop on line 19,816 = 19,214 + 602 means N = 19,214, and
our E is right. These are the measured pause lines: game-frame based,
deterministic, no host timing.

**Engine.** Model the transition timer with this float chain, starting
on the song-won frame, instead of a fixed 480 frames. The `KillMovie`
step stays 1 frame on every song: research 1's logs show the preload on
N + 1 on both kingofrock and dreampolice. The slot-1 idea of E / E3 is
withdrawn.

I cannot place research 1's "256 ms steps" on this clock: its float32
steps here are microseconds.
