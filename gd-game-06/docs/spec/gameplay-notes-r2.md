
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
