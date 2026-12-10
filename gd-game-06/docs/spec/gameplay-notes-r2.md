
## B. Co-op star power deploy (`star_power_coop_trigger_ms` 1000)

Each player's deploy check runs once per gameframe. It keeps a ready flag
per player (`p1_star_ready`, `p2_star_ready`) and uses the shared global
`showing_raise_axe`.

- What a press does: the deploy input (as in G-21: tilt, select or a
  d-pad direction) is accepted only if that player's
  `star_power_amount` >= 50.0. The check is skipped in `p2_battle` and
  boss battles. An accepted press sets the presser's own ready flag to 1.
  In `p2_career`, `p2_coop` and `p2_quickplay` it also starts the
  "raise your axe" prompt (`show_coop_raise_axe_for_starpower`). The 50
  test is made on each presser's own amount, at their own press; it is
  not tested again at activation.
- The prompt does nothing if: the presser's `star_power_used` = 1,
  attract mode is on, `showing_raise_axe` = 1 already, no song is
  playing, or `cheat_performancemode` is on outside network mode.
  Otherwise it sets `showing_raise_axe` = 1 and runs its animation. That
  is a 0.2 s scale-in plus 8 wiggle steps of a 0.13 s wait each. It sets
  `showing_raise_axe` = 0 after the last step: 1.24 s of script waits
  after it starts, or at once if its element is missing after the
  scale-in.
- What starts and ends the window: the window is the time
  `showing_raise_axe` = 1. It starts with the first accepted press.
  - Each frame, before reading input, a player's check clears that
    player's own ready flag while `showing_raise_axe` = 0. So a flag
    lives only while the prompt shows.
  - The second player must press inside the same 1.24 s prompt. A
    second press does not restart the prompt.
  - Predictions for the queued lab pair: 0.5 s and 0.9 s apart deploy.
    1.1 s apart also deploys (< 1.24 s), unless the wait timing ends the
    prompt earlier.
  - Unknowns, still needing the lab: the exact frame edge of the 1.24 s,
    whether the waits follow slow motion, and whether the first
    presser's flag survives the frame between the press and the
    prompt's start.
- The 1000 ms value is not the window. Each frame, while either ready
  flag is 1, the check takes the clock value of its previous frame as
  "last". It then reads the clock (ms) and clears both ready flags when
  clock - last > 1000 (signed integer ms, strict ">"). In play this
  fires only when one frame takes longer than 1 s, a stall.
- Activation: in `p2_career` and `p2_quickplay`, a player's check
  activates on a frame where that player made no accepted press,
  `p1_star_ready` = 1, `p2_star_ready` = 1 and `showing_raise_axe` = 1.
  So the earliest deploy frame is the frame after the second press. On
  that frame it sends the star power start event (the
  `star_power_activate_and_drain` script, with `star_power_used` = 1 at
  once).
  - Gem event `star_power_on`: 1 gameframe later.
  - Drain: each later gameframe takes `star_power_drain_rate_coop`
    (16.666601) x 1000 x `current_deltatime` /
    `playline_song_measure_time` from that `player_status`'s
    `star_power_amount`, in `p2_coop` and `p2_quickplay`. Other modes use
    `star_power_drain_rate` (12.5); `tutorial` uses 0. At <= 0 the amount
    is set to 0 and the drain stops; `star_power_used` = 0; 1 gameframe
    later comes `star_power_off`.
  - In `p2_coop` this activation path is not taken (the check goes
    back to waiting). What activates there: `UNKNOWN`.
  - Whether the start event runs the drain once per player (two
    `player_status`) or once for the detecting player: `UNKNOWN` from
    this code (lab: per-player drain start).

## A. Sustain points across a fret-bar boundary (`gameplay-guitar.md` 4, step 1)

The spacing in step 1 is neither the bar at the previous point nor the
bar at "now". Two facts come from the code.

- Step 1 divides by the player's current beat value,
  `playline_song_beat_time` in the `player_status`. The sustain step
  never looks the bar up itself.
- That value is written once per gameframe by the per-player fret-bar
  tempo script (`fretbar_update_tempo`). The script walks the fret bars
  in order. For each bar at or before its clock (bar time converted to
  float and compared: it moves on when clock >= bar), it sets
  `playline_song_beat_time` = next bar - this bar (integer ms) and
  `playline_song_measure_time` = beats per measure x that spacing. Its
  clock is float32(song time x 1000 + its time offset), on the same song
  clock as the sustain's "now".

Result: the spacing for frame f is the spacing of the last fret bar at or
before (previous frame's song time x 1000 + 50). It does not depend on
where the previous point is.

- For a frame that follows a counting frame, this is the same as "the
  bar at the previous point", which is why the previous-point rule
  fitted dreampolice.
- It differs when the previous point is older than the previous frame.
  On kingofrock line 4732, the first counting frame after the strike
  still holds the start point: the start point is before 70,789, but
  the previous frame + 50 is past it, so the spacing is 608.
- Checked with a replay of step 1, step 2 (whole-part pays >= 2) and the
  countdown finish against the score on every sustain frame of the
  probe tapes:
  - `dreampolice_expert_sustain-pct`: 3,287 of 3,287 frames.
  - `kingofrock_expert_sustain-pct`: 4,523 of 4,523 frames, including
    the pays at 4,733 / 4,736.
- Comparison with the other rules:
  - Previous-point rule: kingofrock 47 wrong, dreampolice 0.
  - "Now" rule: 11 / 10 wrong.
  - Range of the offset that fits both tapes: the bar at (this frame's
    song time x 1000 + x) fits for x in 31.5 to 34.5 ms only, so the
    lead is equal to "previous frame + 50" (33.33) and not to
    `check_time_early` x 1000 = 116.
- `UNKNOWN`: why the tempo script's effective lead is 50 ms past the
  previous frame. The script's time offset parameter is
  (`check_time_early` x 1000) + gem offset; the frame order of the
  script against the hold check; the lab's lag calibration.

## A2. Miss compare: units, precision, strict "<"

The per-frame note check computes, in this order:

1. Song time: t = the song clock (a 64-bit seconds value) rounded to a
   32-bit float, in seconds.
2. ms = float32(t x 1000).
3. now = float32(ms + time_offset). `time_offset` is the check script's
   parameter (`check_time_early` x 1000 + input offset; this is the
   "+50" of `gameplay-guitar.md` 4).
4. L (seconds) = `check_time_late` (float32 0.1), lowered to
   float32((float32(next note) - float32(this note)) x 0.001 x
   `split_late_percent` (0.5)) when that is smaller. Both note times are
   the integer chart ms converted to float.
5. E = float32(`check_time_early` + L), in seconds (float32 0.116 +
   float32 0.1 = 0.21599999).
6. Late edge = float32(now - E x 1000).
7. The note is missed when float32(note ms) < late edge, a strict "<"
   in 32-bit floats.

The 32-bit seconds rounding of the song time decides the kingofrock case
(note 162,184, next 162,492, L = 0.1):

| Line | t (float32 s) | now | Late edge | Missed? |
| --- | --- | --- | --- | --- |
| 10220 | 162.35000610 | 162,400.0 | 162,184.0 | no (162,184 < 162,184.0 is false) |
| 10221 | 162.36666870 | 162,416.67 | 162,200.67 | yes |

The tape counts the miss on 10221, which matches.

The same chain (song time first rounded to float32 seconds) feeds the
sustain start point and "now" of `gameplay-guitar.md` 4.

## B2. 30 fps bot, early judge call (line 342) — partly open

From code:

- The check reads the controller state of the current frame.
- Its window edges come only from the current frame's clock (A2 steps
  1-3) plus `check_time_early`, `check_time_late` and the split
  percentages. No previous-frame time enters the window.
- The frame delta is not part of the window.

So at 30 fps the edge moves only through the coarser song times. The
one-frame-late feed of the bot is a lab property (`tapes.md` 4), not
the game's.

The exact early-edge expression is `UNKNOWN`. Its stored value is
float32(now + E x 1000), with E as in A2 but using the early split. I
did not finish decoding how the judge uses it; the vector code is
truncated in the decompile. Next step: decode the judge's early
compare with A2's float chain and line 342 (t = 3.4333 s, now =
float32(3,433.33 + 50)).

`gen:` draws (`tapes.md`): not seen in this code.

## A3. Why the sustain-spacing lead is 50 ms

- Both the sustain "now" offset and the tempo script's clock offset are
  script parameters:
  - check script: `check_time_early` x 1000 + input offset;
  - `fretbar_update_tempo`: `check_time_early` x 1000 + gem offset.
- The input offset and gem offset differ only when lag calibration is
  set:
  - lag_calibration <= 999: input offset -= lag, gem offset unchanged;
  - lag_calibration > 999: both -= audio part, and gem += video part.
- The measured +50 on both, that is 116 - 66, fits a lab profile with
  an audio lag of 66 and video 0. With lag_calibration 0 both would be
  +116.
- The remaining one-frame shift (previous frame's time rather than this
  frame's) fits the tempo script updating the beat value before the
  clock advance of the frame.
- `UNKNOWN`, for the lab to confirm:
  - the lab profile's `lag_calibration` value (read it from the
    profile);
  - the order of the tempo script within the frame.

## D. Star power drain step (float order)

- The drain reads the player's `playline_song_measure_time`. The same
  tempo script writes it on the same frame as `playline_song_beat_time`
  of case A: beats per measure x the bar spacing, an integer. So the
  bar choice is the same as in case A.
- Each gameframe, after its 1-gameframe wait, the script evaluates left
  to right in 32-bit floats:
  1. a = float32(rate x 1000.0)
  2. b = float32(`current_deltatime` / float32(measure))
  3. drain = float32(a x b)
  4. amount = float32(amount - drain)
  5. If amount <= 0: amount = 0, and the drain ends.
- Rates: `star_power_drain_rate_coop` (16.666601) in `p2_coop` /
  `p2_quickplay`; `star_power_drain_rate` (12.5) otherwise; `tutorial`
  0.
- Whether the script engine keeps the intermediate a and b in 32-bit
  floats or in 64-bit floats is `UNKNOWN` (the script interpreter was
  not decoded). If 2 or 3 frames per tape still miss, try (a x b)
  computed as float32(rate x 1000 x delta / measure) in 64-bit floats
  first.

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
