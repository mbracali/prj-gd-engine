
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

## B2. Early edge of the judge window (resolved)

A note can be judged when float64(note ms) <= now, with "<=". Here now
is A2's float32(float32(t x 1000) + `time_offset`), where t is the song
time rounded to float32 seconds. The early edge has no separate term:
`check_time_early` is already inside `time_offset`
(`check_time_early` x 1000 + input offset, the "+50"). The frame delta
is not used.

Check, `dreampolice_expert_bot-30fps`, first note 3,473:

| Line | Song time | now | Note in window? | Tape |
| --- | --- | --- | --- | --- |
| 341 | 3.4000006 | 3,450.0 | no | |
| 342 | 3.43333393 | 3,483.33 | yes (3,473 <= 3,483.33) | press recorded, no judge call |
| 343 | | | yes | judge call, `notes_hit` 1 |

So the window does not explain the tape. The press recorded on line N
is acted on on line N + 1 at 30 fps as at 60 fps (the one-frame-late
feed of `tapes.md` 4). An engine that judges on 342 is using the input
of the same line.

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

## E. Song end on kingofrock: the extra frame is the movie stop, not E

### E and the long wait (resolved from code)

`get_song_end_time` works as in `gameplay-guitar.md` 8:

- It takes the last entry (size - 3) of `<song>_song_expert` and
  `<song>_song_rhythm_expert`, plus the co-op expert pair when
  `use_coop_notetracks` is set. For each it computes time + length and
  keeps the largest, starting from 2.0.
- If the last `<song>_markers` entry is `_ENDOFSONG`, that marker's time
  is used instead.

For kingofrock:

| Chart | Last note | Length | End |
| --- | --- | --- | --- |
| expert guitar | 310,985 | 1,237 | 312,222 |
| expert rhythm | 310,985 | 76 | 311,061 |

There are no co-op charts and no `_ENDOFSONG`, so E = 312,222.

- `win_song` waits (E - starttime) / 1000.0 = 320.222 s; the start time
  is -8,000 here, as on the other songs.
- 320.222 s (float32 320.22198, whole ms 320,222) is crossed after
  19,216 deltas, so N = 19,214, as in our engine.
- For N = 19,213, E would have to be in (312,199.28, 312,215.94]. That
  does not fit the rule. A constant cut of the end does not fit either,
  because movinout allows only 0.57 ms below its E.

### The post-wait step (resolved from code)

On line N `win_song` runs `KillMovie {textureslot = 1}`.

- With a movie in texture slot 1, the native blocks the script until the
  movie is stopped, which is the "goes on on the next frame (N + 1)" of
  `gameplay-guitar.md` 8 step 3.
- With no movie in that slot, it returns at once. The win-movie preload
  and the 2 s song-win delay then start on line N itself, and the whole
  sequence is one frame shorter: timer stop = N + 602, not N + 603.
- kingofrock's tape (stop on 19,816 = 19,214 + 602) fits N = 19,214 with
  no movie in slot 1. dreampolice and movinout (N + 603) had one.

### For the engine

Count the movie-stop frame only when a movie is playing in slot 1.

`UNKNOWN`, needs lab: which venues or songs have a movie in slot 1 at
the song end. The lab log of the kingofrock run would show no KillMovie
wait on line 19,214.

### E follow-up: what is in texture slot 1

**What the movie system does, resolved from code.**

- `KillMovie` (no `nowait`) queues a kill command and blocks the script
  until the command is marked done.
- When the slot's state is idle (0), the kill marks the command done at
  once, inside the call, so the script goes on in the same frame.
- In any other state, the movie update completes the command on a later
  update, so the script waits a frame. The other states are: loading,
  preloaded / ready, playing, stopping, and the finished state that a
  stopped preload returns to.

So the extra frame needs only a slot that is not idle. That slot does
not have to be playing anything visible.

**Nothing uses slot 1 during a song, resolved from code.**

- The only venue movie viewport on the disc is `Z_Video`'s, in slot 0.
- Movie screen elements (`SubtitleMovie`) use slot 0. They are the only
  native movie starter outside `PlayMovie`.
- The scripts that touch slot 1 are all after a song or around one:
  - `GuitarEvent_SongFailed_Spawned` preload;
  - `GuitarEvent_SongWon_Spawned` preload and `wait_and_play_you_rock_movie`;
  - `win_song`'s `PreLoadMovie`;
  - `PlayMovie_EndCredits`;
  - `kill_gem_scroller`'s `KillMovie`;
  - pause / resume.

**Conclusion.** On dreampolice and movinout, slot 1 was left in a
non-idle state by an earlier song end or fail in the same session: the
"you rock" / win-movie preload. Which state it was left in, and through which path, is not decoded (`UNKNOWN`). On kingofrock the slot was idle: no
earlier song end or fail since boot, or one that left it idle.

**Needs lab:** which earlier songs or fails preceded each tape's run in
its Xenia session. The test case: the same song run first after boot (no
wait, N + 602) and second (N + 603).

## C2. Co-op: what is shared (resolved from code)

On a note hit, the hitting player's own `current_run`, `notes_hit` and
`total_notes` each go up by 1 in that player's own `player_status`.
Nothing of these is shared; per player is right, as on the tape (end
p1 658, p2 1,030). The run is shared only for the multiplier, below.

## C3. Co-op multiplier

**From code** (the note-hit scoring native):

- In `p2_career`, `p2_coop` and `p2_quickplay`, with both players
  present, the run used for a hit's multiplier is p1 `current_run` + p2
  `current_run`. It is read after the hitting player's own run was
  raised for this hit.
- Multiplier: 1 when the sum is < 10, 2 when < 20, 3 when < 30, else 4.
  It is doubled when the hitting player's `star_power_used` = 1.
- The score added is gems x points per note x that multiplier. The
  base is 50 per gem on expert, as in the one-player rules.
- Sustain points use the sustain player's own `current_run` only, with
  the same 10 / 20 / 30 steps and x2 in star power; there is no co-op
  sum.

**Check on `dreampolice_coop-guitar-expert-rhythm-expert_bot_1`:**

- Line 777 (both players hit):
  - p2's single note scores +50: p1 run 3 + p2 run 6 = 9, so x1.
  - p1's single note (4,997, 1 gem) scores +100: 4 + 6 = 10, so x2.
- Later lines:
  - 895: p1 2 gems +300 (10 + 11 = 21, x3); p2 +150 (9 + 11 = 20, x3).
  - 986: p1 1 gem +200 (14 + 16 = 30, x4).
- p1 sustain pays on lines 902-918 are +4 per 2 points: x2 from p1's
  own run of 10, while the co-op sum (21) would give x3.

**Order inside a frame (from the tape).** p2 is judged before p1 on a
frame where both hit; on line 777, p1-first would give p2 x2 (+100),
not the +50 on the tape. So a hit's multiplier includes the hits
judged earlier in the same frame. The mechanism (the order in which the
two players' per-frame check scripts run) is not decoded: `UNKNOWN`.

**The per-player `multiplier` column** is the multiplier from that
player's own run: p2 shows 2 from line 882 (own run 10, sum 18), and p1
shows 2 from line 895 (own run 10) while p1's hits there score x3. So
it is not the scoring multiplier in co-op. It matches the HUD formula
(`get_current_multiplier`: own run, 10 / 20 / 30 steps, x2 in star
power). Which field the lab reads for it is the lab's to confirm.

## S1. Drummer count-off stick taps: animation slot and blending

Resolved from code (scripts and the anim-tree data); one item is
`UNKNOWN`.

**Not in two-player play.** `Band_PlaySimpleAnim` returns at once when
`current_num_players` = 2 (no `allow_in_2player`), so there are no
count-off taps in two-player play.

**Slot.** The drummer's tree is, top to bottom:

1. constraint bones
2. ragdoll
3. IK (hand chains `Bone_IK_Hand_Slave_L` / `_R`)
4. a partial switch of the cymbals branch over:
   - `face`
   - an apply-difference of `BodyTwist` over a partial switch of:
     - `arm_branch`, a modulate (strength 1.0) over partials
       `DrummerLeftArm`, `DrummerRightArm`, `leftfoot`, `rightfoot`, where
       the drum-hit anims play;
     - `body`

The tap (via `play_simple_anim`) plays as a **full-body anim in
`body`**. It is not a partial over the arms.

**Blending.** Each tap first disables the arms with the tap's blend
time, which is `disable_arms` by default.

- With blend time 0 (the first tap, `sticktap_into_l`, and the
  following `sticktap_l` taps): `arm_branch` strength is set to 0.0
  with a 2.0 s blend.
- With blend time > 0 (the 0.2 s second call): `arm_branch` gets a
  start-blend with curve [0.0, 1.0] over that time. Whether that curve
  runs from full arms to none is `UNKNOWN`; `hero_enable_arms` uses
  [1.0, 0.0].
- Both hand IK chains go to strength 0.0 over the same blend time.
- The tap anim then starts in `body` over the blend time. At blend 0
  the ragdoll is marked for reset and the position is snapped.

**After the tap.** At 0.25 s from the anim's end, the arms are
re-enabled: `arm_branch` curve [1.0, 0.0] and IK chains to 1.0, each
over 0.25 s. At the end the stance returns to Stance_A and the drummer
switches to `bandmember_idle`.

**Count-off order** (`play_countoff_anim`):

- First count-off note: `sticktap_into_l`, blend 0. The script waits
  for it to finish, then plays `sticktap_l` with blend 0.
- Each later note: a wait of 12/30 s, then `sticktap_l` with blend 0.2.

## B3. Co-op modes and the deploy frame (lab follow-up to B)

**1. Which mode the title's co-op path sets (resolved from code).**

| Path | Game mode |
| --- | --- |
| Local multiplayer menu (`mp_select_mode_fs`, `select_coop`), via `setup_coop_quickplay` | `p2_quickplay` (with `current_num_players` = 2) |
| Co-op career (`Progression_SetProgressionNodeFlags` while `coop_dlc_active` = 1) | `p2_career` |
| Online lobby (`translate_lobby_message`, mode index 4) | `p2_coop` |
| Debug player-mode toggle | `p2_coop` |

So `p2_coop` is the online co-op mode; no local menu path sets it.

**2. What deploys star power in `p2_coop` (resolved from code).**

- Each accepted press launches the raise-axe prompt. Only when
  `is_network_game` is set does it also run `coop_attempt_star_power`,
  which:
  - sends `coop_star_power_notify` to the peer;
  - blocks the next attempt for 30 frames.
- Activation is `net_coop_init_star_power`, run by the native network
  message handler. If neither player has `star_power_used`, it starts
  `star_power_activate_and_drain` for player 1 and for player 2 at the
  same time. So online, one press is enough, with no both-ready test.
- The local both-ready activation skips `p2_coop`.
- So `p2_coop` played offline has no activation path: nothing deploys,
  as the lab saw.
- This also settles B's open point for co-op: the drain runs once per
  player (two `player_status`), started together, in the online path.
  For `p2_quickplay`, the lab shows both draining in step.

**3. The deploy frame (reconciled).**

- Each player has their own deploy check, and both run once per frame.
- The order is p2's check before p1's, the same order C3 found for
  judging. This order is from the tape: the script mechanism is not
  decoded.
- If p2 presses second on frame N:
  1. p2's check accepts the press and sets `p2_star_ready`.
  2. p1's check, later in the same frame, sees no press of its own,
     with both flags = 1 and the prompt showing, and activates.
  3. The deploy lands on the press frame, as the lab saw.
- If p1 presses second, p1's check is the pressing one: no activation
  in it. p2's check activates on frame N + 1.
- Prediction to test: swap the press order. With p1 second, the deploy
  should come one frame after p1's press.
- §B's "next no-press frame" holds per check; the same-frame result
  comes from the other player's check running later in that frame.

### E3. Movie slot state: where it lives and what drives it

Static read, given to research 1 for frame logging.

**Location.**

- Per-slot movie state: a u32 at 0x82CB1268 + slot x 0x240. For slot 1
  that is 0x82CB14A8.
- Stream handle: slot base + 0x14C (slot 1: 0x82CB15F4).
- Command queue: 0x82CB11A0, entries of 12 bytes: type (1 play /
  preload, 2 kill), slot, and a done byte at +8.

**States.**

| State | Meaning |
| --- | --- |
| 0 | idle: a kill completes inside the call |
| 6 | loading: moves on once the stream's buffers are allocated |
| 3 | playing |
| 7 | kill pending: back to 0 on the next update |
| 8 | goes back to 1 |
| 1, 2, 4, 5 | not idle; meaning not pinned |

**What drives it.** The update that changes these states has no static
caller (it is reached through a pointer). It only runs a pass when two
try-locks succeed; otherwise that pass is skipped. The preload's
progress also depends on stream buffer allocation and reads.

So whether slot 1 is idle at a given `KillMovie` is not locked to game
frames: it depends on host timing (asynchronous), not on a game rule.
The engine can pick either outcome. Matching the tapes means modelling
the state the lab log shows (`UNKNOWN` until research 1's log).
