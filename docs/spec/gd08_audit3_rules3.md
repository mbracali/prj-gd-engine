# gd08 audit 3 - rules, part 3 (open questions from fix batch 2)

Companion to `docs/spec/gd08_audit3.md`, `gd08_audit3_rules.md` and `gd08_audit3_rules2.md`. This part
answers the six open questions left after fix batch 2. Behaviour, plain math and disc-data names only.
Sources: the disc's scripts (quoted by file and key), milo contents (object names, keys), the song charts,
and the behaviour of the original executable (stated as rules). "Measured" = seen in the running original
(earlier captures, quoted). "Inferred" = read from code or data and not seen on screen.
No new Xenia capture was made for this part (see the end).

---

## 1. Big Rock Ending: hidden gems, lane strikes, the 3-point gap

### 1.1 Correction: 54 hidden gems, not 58
`gd08_audit3_rules.md` A2 says 58. That was a counting error. The port's **54 is right**.
- Pretend We're Dead, PART GUITAR Expert (pitches 96..100), from the `[coda]` tick (210000 = 228.324 s)
  up to the lanes' end (216480 = 235.644 s): single orange gems every 120 ticks from 210000 to 216360.
  That is (216360 − 210000) / 120 + 1 = **54** gems. There are no chords in that span.
- Check against the score: the port once scored these gems and the two final gems as normal 4x gems.
  It went from 107,502 to 113,102. That is +5,600 = 56 x 100 = 54 hidden + 2 final.
- Rule: a gem is hidden if its start tick is **at or after the `[coda]` tick** (the gem on the coda tick is
  hidden) **and before the lanes' end tick**. A chord is one gem: it is hidden or shown as a whole.
  No gem in this chart sits exactly on the lanes' end tick, so whether that end is inclusive was not tested.
  The two gems after the lanes (236.057 and 236.195, both orange) are the final gems.
- Other parts of the same song: bass Expert has 1 gem in the span (228.324, a long sustain). Drums Expert has
  1 chord on 228.324 (2 notes). The lanes are 210000..216480 on every part.

### 1.2 What counts as one lane strike
Each strike calls the coda rule once (A4 in part 1), with one lane:
`points = trunc( min(now − last[lane], max_mash_ms) × point_rate × 0.001 )`, then `last[lane] = now`.
All the maths is in 32-bit floats (the product is formed in float, then truncated toward zero).
- **Guitar and bass: one strum = one strike**, on the lane of the **highest fret held** at the strum.
  A chord strum (for example green + red + yellow) is **one** strike on the yellow lane, not three.
  A strum with no fret held gives **no** strike. A fret pressed or released without a strum gives no strike.
  [Inferred from code; the single-fret case was measured in part 1 A4.]
- **Drums: one pad hit = one strike, on that pad's lane.** Lane index = pad slot: kick 0, red 1, yellow 2,
  blue 3, green 4. So the five lane notes 120..124 map to kick, red, yellow, blue, green. Two pads hit
  together are two strikes on two lanes. [Inferred]
- A player whose track has no separate lanes uses one shared lane (lane 0) at 5x the rate. That is the
  single-timer variant in part 1. Guitar, bass and drums all have separate lanes. [Inferred]
- **"now" is the song time of the player's latest game update**, not the controller event's own time. It is
  the per-frame song time in ms (float) that the player stored on its last update. Two strikes processed
  before the next update share the same "now". The second one then gives 0 points on its lane.

### 1.3 What the original's autoplay does in the coda (explains 846 vs 849)
The reference numbers were captured with the research autoplay patch, so the autoplay rule matters:
- While the song position is inside a fill/coda span on the gem track, the autoplay **does not play the
  hidden gems**. Instead it strikes **lane 0 (green)** when the frame's song time is **more than 80 ms after
  its previous coda strike** (strictly greater). It then stores that frame time as its previous strike.
  At most one strike per frame.
- So the strike spacing depends on the frame rate. On hardware at a steady 60 fps it strikes every 5th frame
  (83.3 ms): each strike after the first gives trunc(83.33 × 0.1) = **8**. The first gives **150** (the lane
  starts "long ago").
- Pretend We're Dead Expert guitar at a steady 60 fps: strikes from the first frame at or after 228.324 s,
  every 83.33 ms, while inside the lanes (to 235.644 s). That is 88 strikes: 150 + 87 x 8 = **846**.
- The emulator ran the original at an uneven ~12 fps there (measured: the counter climbed by about 8 every
  ~83 ms, 158 at 228.87 .. 849 at 236.14). Some gaps were 90 ms or more and gave 9. That is where **849**
  came from. **849 is not a rule; 846 is the hardware-rate value.** The port's fixed 83.33 ms grid gives
  846, the same as hardware at 60 fps.
- For fidelity at other frame rates, use the frame rule: strike when the frame time is more than 80 ms
  after the last strike, and score the real gap. At 30 fps that gives a strike every 100 ms, worth 10 each.
  At 120 / 144 Hz it gives a strike at 83.3 ms, worth 8. The fixed grid is only right at 60 fps. This only
  matters for the autoplay.

### 1.4 The frozen score 107,501 vs 107,502
The gap is float rounding that depends on the frame times. It is not a missing rule. How the original keeps
the score [Inferred from code]:
- The player's score is a **32-bit float**. Every addition is a single **fused** multiply-add:
  `score = multiplier × points + score`, rounded once. The shown score is the float **truncated toward zero**.
- Sustains are paid every update, not at the end:
  - `max = round_half_away(tail × duration_ticks / 480) × frets`, all in float. `tail` is 12 from
    `config/scoring.dta` `(points (guitar (head 25) (tail 12)))`. Note 1/480 is the float 0.00208333344.
  - Each update: `frac = clamp((now − gem_start_ms) / duration_ms, 0, 1)`, then `earned = max × frac` (float).
    Add `earned − previous earned` with the multiplier (fused, as above). The sustain is complete when
    `earned == max` exactly (float compare).
- The coda payout is added once, as the float of the integer coda points, with multiplier 1.
- With all sustains held, the exact total is an integer (107,502 here). Any downward drift of the float sum
  shows one point less. The original gets 107,502 at its frame times. The port gets 107,501 or 107,502
  depending on its frame times (runs bre0/bre1: 107,501; bre2/bre3: 107,502).
- To get closer to the original: do the per-update sustain addition as one fused multiply-add on a float
  score (the port multiplies first, then adds: two roundings). It will still change by ±1 with frame timing,
  as the original does. An exact match needs identical frame times. Do not add a rounding step that the
  original does not have.
- (The shown number refreshes when the truncated score has changed by 20 or more, or after a short time.
  It may lag by a frame or two. This does not change the value.)

---

## 2. Band win / lose clips: where the groups live, how they are chosen, when they play

### 2.1 Where: the realtime clip set of the member's attitude, not dircut files
`win`, `lose`, `win_sit`, `lose_sit` (and `h2h_win`, `h2h_lose`) are **CharClipGroups inside the realtime
clip set** `char/<gender>/anim/<instrument>/realtime/gen/<attitude>.milo_xbox`. The attitude is one of rocker,
banger, dramatic, spazz. There are no `.../dircut/.../win.milo_xbox` or `lose.milo_xbox` files on the disc.
So the port's lookup `char/male/anim/guitar/dircut/gen/win.milo_xbox` must instead resolve the group name in
the member's loaded realtime set. Members of the groups, from the disc:

| set | win | lose | win_sit | lose_sit |
|---|---|---|---|---|
| male guitar rocker | stand_win_c_03, stand_win_c_04, stand_win_c_01, stand_win_b_01, stand_win_b_02 | stand_lose_s_01, _s_02, _c_01, _c_02, _c_03, _b_01, _b_02, _c_04, _c_05 | none | none |
| female guitar spazz | stand_win_c_04, _c_05, stand_intro_c_01, stand_intro_c_04, stand_realtime_idle_c_01.._03, stand_win_s_01, _s_02, _s_04 | stand_lose_c_01, _c_02, stand_realtime_idle_c_01.._03, stand_lose_s_01, _s_02, _b_01, _s_03 | none | none |
| male drum rocker | win_c_02, win_c_01, win_c_03, win_sit_c_04, win_sit_c_05 | lose_c_01, _c_02, _c_03, lose_b_01, lose_s_02, lose_sit_b_03, lose_stand_b_04, _b_05 | win_sit_c_01, _c_03, _c_04, _c_05 | lose_sit_c_03, lose_sit_b_01, _b_02, _b_03 |
| female drum banger | win_c_02, _c_01, _c_03, _c_04, win_b_01.._04, win_c_05, win_sit_b_02, _b_03 | lose_c_01, _c_02, lose_b_01, _b_02, lose_d_01, _d_02, lose_b_03 | win_sit_b_02, _b_03 | lose_b_01, _b_02, lose_c_01 |
| male vocal rocker | stand_realtime_idle_c_02, stand_win_c_02.._06 | stand_lose_b_01, stand_lose_c_02.._07, stand_lose_d_02, stand_realtime_idle_c_02 | none | none |

- Guitar and vocal sets have no `_sit` groups. Only the drummer is asked for `win_sit` / `lose_sit`.
- The bass player uses the guitar sets (the bass flag on the clips; see 2.2).
- The tour-finale win uses the separate finale sets `char/<gender>/anim/<instrument>/finale/gen/<attitude>`
  (groups `win_final_bow_*`, `win_final_clap`, `win_final_finalpump_*`). These are the band's finale clip
  mode (`band_macros.dta` kClipModeFinale 5; realtime is kClipModeRealtime 3).

### 2.2 How the group is chosen per member: by the camera shot
The WIN / LOSE shots name the group for each band member in their band targets (the target's anim field).
For example, venue `small_club` (every coop_win / coop_lose shot):
- `coop_lose.shot`, `coop_lose01.shot` (category LOSE): player_bass0 **lose**, player_drum0 **lose_sit**,
  player_guitar0 **lose**, player_vocals0 **lose**.
- `coop_win_b/_b01/_b02/_d/_d01/_d02/_g/_g01/_g02/_v/_v01/_v02/_quick/_quick01/_post04/_post05`:
  bass **win**, drum **win_sit**, guitar **win**, vocals **win**.
- `coop_win_post01..03`: bass win, drum win_sit, guitar win, vocals **realtime_idle**.

When the shot starts, each named member changes to that group. This is the band type's `play_group` in
`system/run/band/gen/band_objects.dta`: `{$char change_group $grp $edit_mode FALSE $fwd $units $event}`.
The group then gives one clip. It picks among the group's clips that are valid for the member. The clip
flags carry kValidGuitar 1048576 / kValidBass 2097152 (`band_macros.dta`), and the gender comes from the set
itself. [Inferred: the exact weighting inside a group was not traced. Use the group's own clip weights, or
equal weights.]

### 2.3 When they play
- **Win:** at `[end]` (`game_won`), the win chain (part 1 B2): optional WIN_PRE shot, then one WIN shot per
  active player (2.0 / 1.67 / 1.33 / 1.0 s for 1 / 2 / 3 / 4 players), then WIN_POST. Each shot start
  re-sends its band targets' groups (2.2). So every member is in `win` / `win_sit` from the first win shot
  on. A post shot can switch the singer to `realtime_idle`.
- **Lose:** at the fail (`game_lost`), the LOSE shot (section 6) starts. Its targets put every member in
  `lose` (drummer `lose_sit`). This plays until `game_outro` (the lose screen) after the shot's duration.
- **Port bug seen in the batch-2 logs (run win2):** during the win chain the NORMAL camera track kept
  cutting (`coop_smallclub_g01.shot (NORMAL)` at 20.97 s, `coop_b_c.shot` at 21.37 s, after the chain
  started at 20.00 s). In the original, `game_over` (`world/worldbase.dta`) detaches the world's MIDI parsers
  (`remove_sink` for every WORLD_MIDI_PARSERS entry). From `[end]` on, the camera only follows the win
  chain, and no venue track cut happens.

---

## 3. Solo percentage box: the exact frame mapping

The port follows `track/player_feedback.dta` `set_percent`, which sets frame `val / 100 x end_frame`. That is
**not what the original does**. The shipping executable drives the box itself. It never sends
`set_percent`; the script handler is an editor/test path. [Inferred from code; matches the measurements.]

- **Start of a solo:** `reset.trig`, `solo_start.trig`, text `solo_percent.txt` = "0%",
  `percent_growth.tnm` set to frame **0**, `pop.tnm` played from its start, and the track panel's
  `guitar_solo_start.trig`.
- **Each update with integer percent p:** text = sprintf("%d%%", p); `percent_growth.tnm` set to frame
  **p x 0.1** (a 32-bit float; 100% is frame 10.0); `pop.tnm` played from its start.
- `percent_growth.tnm` scales `grow.grp`, the parent of `solo_percent.txt` (the text's transform parent is
  `grow.grp`). Its scale keys are 0.4 @0, 0.55 @5, 0.55 @25, 0.0001 @30 (linear). So:
  - 0% to 50% (frames 0..5): the scale grows 0.4 -> 0.55.
  - 50% to 100% (frames 5..10): it stays **0.55**. **100% is frame 10, far from the shrink key at 30.**
  - `pop.tnm` scales the text itself: 1.75 @0, 2.25 @1, 1.75 @3 (a 3-frame pop on each update). The text's
    size is grow scale x pop scale.
- **End of a solo:** `solo_rating.lbl` gets the result token, the points text is set, `solo_end.trig` fires,
  and the panel fires `guitar_solo_stop.trig`. `solo_end.trig` animates `percent_growth.tnm` with type
  **dest**, end frame **30**: from its current frame (at most 10) up to 30. The box stays at 0.55 until
  frame 25, then shrinks to nothing between frames 25 and 30. It also animates `rating.tnm`
  (0 -> 1 @5, 1 @25, 0 @30) and `score.tnm`, plus `hide_solo.anim`.
  - At the anim's 30 frames a second, from frame 10: 0.50 s steady, then 0.17 s shrink. Measured
    (part 1 D2): "100%" to 163.25, shrinking at 163.5, empty at 163.75, for a solo ending at 162.93. That
    fits.
- So the port should drop the `/100 x end_frame` formula, use frame = p x 0.1, and let `solo_end.trig`'s dest
  animation do the shrink.

---

## 4. Song end in the world: crowd "won", win cheer, and what is drawn until the results

### 4.1 Crowd
- `world/crowd.dta`: at `game_won` (and its band0/band1/tie/finale variants), `[game_excitement]` becomes
  `kExcitementWon` (−2). At `game_lost` it becomes `kExcitementLost` (−3).
- The crowd's update uses `level = min([authored_excitement], [game_excitement])`. Since −2 / −3 are below
  every authored level (idle is −1), the game state always wins at the end.
  - Won: **every crowd member plays group `win`** (`iterate_frac` 1 = all members) with the idle flags
    `kPlayNoBlend | kPlayGraphLoop | kPlayRealTime`: no blend, looping, in real time (not beat time).
  - Lost: group **`lose`** with the same flags.
- `game_over` removes the crowd's sinks for `excitement` and every `crowd_*` venue-track event. From `[end]`
  on, `[crowd_intense]` and similar events no longer change it. `game_outro` removes the last sink.

### 4.2 Win cheer
- `config/crowd_audio.dta` `music_end` (the EVENTS `[music_end]` text event, before `[end]`): unless the crowd
  audio is already `done`, play `win_5.cue`. In a band arrangement, play `win_5.cue` for 5 stars of
  band 0's main performer and `win_4.cue` otherwise. Then `on_win`.
- `coda_success` plays `bre_success.cue` (stop, then play); `coda_blown` plays `bre_fail.cue`.
- `game_lost` plays `crowd_lose`, then `on_lose`.

### 4.3 What the world draws from `[end]` to the results
- The world (venue, band, crowd) keeps being drawn on every frame through the whole win chain. The game
  screen changes only at `game_outro` (the end of the chain). There is no frame in which the world is
  replaced by a flat colour.
- `game_over` (`world/worldbase.dta`) does two things only:
  - It detaches the world's MIDI parsers (no more camera cuts, venue lighting cues or crowd cues from the
    tracks).
  - It sends `clear_lighting`. This **only empties the world's queue of pending lighting-preset changes**.
    It does not turn lights off, does not reset the lights to a default and does not change the clear
    colour. The last applied lighting stays. The win shots then apply their own `lighting_override`
    (category **WIN**). At a successful coda, `win_bre` is applied as well (part 1 A5).
- The clear colour is never meant to be seen. In the original every venue covers the whole screen behind
  the track.
- For the port's flat green: look for something that stops drawing the venue geometry (or swaps the world)
  between `[end]` / the last note and `game_outro`, only in the flow started from the menus. Candidates:
  the results / endgame screen's world being made current too early; or the venue being unloaded because a
  screen transition began. The flat colour that shows is then the port's clear or fog colour, not anything
  the original shows. The direct `--song` start shows the win shot correctly, so the venue data and the win
  chain are fine. [The cause in the port is not located here; the original's side is as above.]

---

## 5. Band hand IK: going beyond reach and coming back

### 5.1 The original's rule
- **No clamp, no blend-out, no timer.** CharIKHand is the same every update (`gd08_char_ik.md` 2.2-2.3).
  With `stretch` on (all four hands), the hand is put **exactly at the goal**, however far it is. Nothing
  limits how far the hand leaves the forearm. Nothing fades a stretch out over time.
- The only things that change the stretch smoothly are the IK weight w (the goal is lerp(hand, target, w))
  and the target's own motion. The weights `left_hand.weight` / `right_hand.weight` follow the clip flags
  with the eased blend in `gd08_char_ik.md` section 7.

### 5.2 Why a stretch can stay after the goal comes back in reach (the original has this too)
- Placing the hand at the goal sets the hand's world transform, so its **local position relative to the
  forearm changes** (it is the goal seen from the forearm).
- **The clips do not reset that local position.** The body clips key the hand bones by rotation only. For
  example `stand_rhythm_ext_b_med_02` (male guitar tempo set medium_rocker) has channels `bone_L-hand.quat`,
  `bone_R-hand.quat`, `bone_L-foreArm.rotz`, `bone_R-foreArm.rotz`, `bone_L-upperArm.quat`,
  `bone_R-upperArm.quat`, and position channels only for helper bones (`bone_L-hand_fret.pos`,
  `bone_pick.pos`, `bone_guitar.pos`, `bone_pelvis.pos`, ...), never `bone_L-hand.pos`.
  Nothing else writes the hand's local position, except the body deform (when height or weight change)
  and the IK itself. So the stretched offset carries into the next update.
- In the next update the elbow bend uses the **stored** arm lengths a, b. They are recomputed only by the
  deform, or every update for `scalable` IKs, and all four hands have scalable 0. But the shoulder aim
  (2.3 step 5) uses the hand's **current** position, which includes the carried-over offset. Then the hand
  is placed at the goal again.
- Result: when the goal comes back inside reach, the hand settles at once on a **different, still-stretched**
  offset. It does not return to the bind length. It stays there while the goal stays in reach.
- A 2D model with the original's steps (equal arm segments, stretched start 1.56 x bind after a goal at
  1.27 x reach) shows this. With the goal back in reach it settles in one update to a steady offset:
  1.31 x bind (goal at 0.3 of reach), 1.22 x (0.7), 1.13 x (0.85), 1.05 x (0.95), 1.005 x (0.995).
  An offset starting at exactly the bind length stays exact.
  [Inferred: model of the documented steps, not a capture.]
- So the port's "left hand at up to 1.75 x bind for ~90 frames on aceofspades / arena_05 /
  stand_rhythm_ext_s_med_06 while the goal is up to 1.27 x reach" is **not by itself a fidelity bug**, if the
  port follows these steps. Check two things:
  - The port's per-update offset must match this map. After the goal returns in reach, the hand must be at
    the goal (finger on the target) and the forearm bend must equal the stored-length bend.
  - The port must not reset the hand's local position each frame from bind. The original does not.
- If the owner wants it gone visually, the only original-consistent lever is the weight/blend of section 7.
  Any clamp is a port deviation and must be documented as one.

### 5.3 Gaps found in `gd08_char_ik.md`
- It does not say that the hand's local position persists between updates (5.2). Section 2 reads as if
  each update starts from the clip pose, which is true for rotations only.
- It does not list which hand/arm channels the clips key. Rotations: hand quat, forearm rot z, upper arm
  quat. No hand position.
- The rest (lengths recomputed only at the deform; no reach logic in CharIKMidi; weights from clip flags)
  is consistent with what was checked here.

---

## 6. The LOSE camera: which shots qualify, and why the port finds none

### 6.1 The script side
- `world/worldbase.dta` `game_lost`: `($shot {$this pick_shot LOSE})`. If there is a shot, `game_outro` is sent
  after `{$shot duration_seconds}`. If not, it notifies "could not find lose shot!" and sends `game_outro` at
  once. There is **no filter argument**: only the category is given.

### 6.2 The pick (the world's pick_shot for one category) [Inferred from code]
1. First the world runs its script `first_shot_ok` (`world/worldbase.dta` WORLD_MODE_COMMON):
   - `$shot_ok.bie = (beatmatch exists) && {game is_playing} && !$edit_mode && !$cameras.validating`.
   - If true: `$shot_ok.delta_30fps = 30 x (seconds of $camera.next_cam_beat − now in seconds)`.
2. It walks the category's shot list **in list order**. It takes the first shot that passes all of:
   - the shot is enabled (not in the venue's disabled-shots list);
   - the filter (none for LOSE). For a filter, each (key, value) must match the shot's property. A value
     that is a list matches if any element matches. The keys `flags_exact` / `flags_any` test the shot's
     flag word;
   - the shot's `shot_ok` script, called with the previous shot. Not handled = accepted; else accepted when
     the answer is non-zero.
3. The shot taken is **moved to the end of that category's list**, so the next pick of the same category
   takes the next one (round-robin). (This is the original's rule for a single-category pick. The LOSE pick
   in small_club gives `coop_lose.shot` first, then `coop_lose01.shot`.)

### 6.3 `shot_ok` for band shots (`system/run/band/gen/band_objects.dta`, type band)
- The shot's name contains "_dir": TRUE.
- Else, if `$shot_ok.bie`: `{$this test_delta $shot_ok.delta_30fps}`.
- Else, if `$cameras.validating`: the name contains `$cameras.namefilter`.
- Else TRUE.
- **test_delta(d)** (a native method of the shot): false if `min_time ≠ 0 and d < min_time`, or
  `max_time ≠ 0 and d > max_time`; otherwise true. min_time / max_time are the shot's own frame counts
  (30 fps).
- The coop_lose shots carry no min_time / max_time (both 0), so test_delta is always true for them.
  `coop_lose.shot` / `coop_lose01.shot` in small_club have props `postprocess`, `lighting_category LOSE`,
  `lighting_override`, and nothing else.

### 6.4 So in the original
- With No Fail off, a fail in a 3D venue always finds a LOSE shot (no filter, no time limits): the first in
  the list. The LOSE shots in small_club are `coop_lose.shot`, `coop_lose01.shot`. In arena they are
  `coop_lose02.shot` (300 frames = 10.0 s), `coop_lose03.shot` (240 = 8.0 s) and `coop_lose04.shot`
  (240 = 8.0 s), all facing right, distance near. `duration_seconds` = frames / 30.
- `game_outro` follows after that duration. Then the lose screen.

### 6.5 Why the port says "No acceptable camera shot: cats(LOSE)"
The port's pick refuses a shot when its `shot_ok` answer is not a true number. The port has **neither**
`first_shot_ok` being called before a pick **nor** a `test_delta` method on shots. Make the pick do 6.2
exactly:
- call the world's `first_shot_ok` before each pick;
- implement `test_delta` (6.3);
- treat an unhandled `shot_ok` as accepted.

Also check that `TRUE` from the script comes back as the number 1. In the batch-2 log (run fail1) the pick
failed and a port-side fallback then chose `coop_lose.shot` (8.3 s). With 6.2 implemented, the pick itself
returns it and the fallback is not needed.

---

## Notes (2026-12-29)
- No new Xenia run for this part. The questions were answered from the executable's behaviour and the disc
  data, and checked against captures already on record:
  - part 1 A4 / A6 (coda counter climb, 849);
  - part 1 D2 (solo box timing);
  - part 1 B2 (win chain timing);
  - the batch-2 port logs in `~/gd-scratch/gd08/f2/logs/` (`ours_bre0..3`, `ours_win2`, `ours_fail1`).
- Work files: `~/gd-scratch/gd08/r62/`. This includes the chart counts (`bre.py`, `bre2.py`), the IK model
  (`iksim.py`), the clip-group listing (`grp.py`), the shot target listing (`shots.py`, `lose.py`) and the
  extracted realtime / tempo clip sets under `ark/`.
- Xenia was not started; the patch file and config were not changed (autoplay stays off).
