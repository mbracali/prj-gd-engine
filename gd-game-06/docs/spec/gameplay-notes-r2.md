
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

## Round 3: guitar rows still UNKNOWN (from code)

All values are disc values (`guitar_tweaks.qb`): `check_time_early` 0.116,
`check_time_late` 0.1, `hammer_time_early` 0.116, `hammer_time_late`
0.116, `split_late_percent` 0.5, `strum_before_forming` 0.034,
`form_before_strumming` 0.025, `ignore_strums_after_hammers` 0.05,
`disallow_tolerance_strums` 1, `clear_history_on_hit` 1,
`dragonforce_hack` 0. "now_e" is the early-edge time of A2/B2:
float32(float32(song ms) + `time_offset`). "Position" is the player's
next unjudged note.

Merged by research 1 (2026-12-10): R3-0, G-16, G-08 and G-09 are now
`gameplay-guitar.md` 5.1; G-06, G-10 and G-07 are `gameplay-guitar.md`
9.1.

### G-23. Star phrase: when it is awarded and how it is lost

There is no count test. The decision rides on the gems:

- Each star note's gems carry `star`. The phrase's last note also carries
  `last`.
- **Award.** On a hit, if a gem of the note has `star` and `last`, star
  power is off (`star_power_used` 0) and the mode is not `p2_battle`:
  - `star_sequence_bonus` is broadcast;
  - `star_power_sequence_bonus` (25) is added;
  - the phrase counters are cleared.
  This happens on the hit frame of the last note.
- **Lost by a miss.** A `missed_note` on a note carrying a `star` gem runs
  the gem change for `star_miss_note`. That event changes the phrase's
  remaining star gems to normal gems, so its `last` note no longer pays
  (lab: phrase 3 lost). The exact set of gems changed is UNKNOWN; the lab
  fits "the rest of the phrase". This covers the late miss, the silent
  miss of a note passed over by a later hit, and the double-strum miss
  (G-16).
- **Overstrum.** Withdrawn (round 9): an overstrum CAN lose the phrase.
  See "Unnecessary note" in Round 8 and the round 9 wording fix.
- **Counters.** `star_power_sequence` and `star_power_note_count` are
  running per-player counters:
  - +1 on each star note hit;
  - 0 on a star miss, on the award, on a star hit while star power is
    active (then +1), and at song start.
  No gameplay code compares them. `star_power_sequence_min` (0 on disc)
  is read only by the unused script `star_power_hit_note`. Your rule
  ("captured when its last note is hit with no star note missed and star
  power off") is the code's rule. My earlier "count > min" wording is
  withdrawn.
- **Star power active.** Hitting or missing a star note while star power
  is on runs `change_stars_to_gems`, and a `last` hit pays nothing. A
  phrase whose notes are all played during star power is gone.
- **Star power ends mid-phrase.** The phrase's notes that were hit or
  missed during star power were already handled as above. Which gems
  `change_stars_to_gems` changes (only the current phrase, every star gem
  on the highway, or also gems not yet spawned) is UNKNOWN. So whether
  the phrase's remaining notes, hit after star power ends, still pay at
  their `last` note is UNKNOWN.
  - Lab tape needed: deploy so that star power runs out 2 to 3 notes
    before the end of the next phrase, then hit the rest (watch for +25
    at its last note).
- In net play (`new_net_logic`), player 2's star miss skips this.
- Tapes: `dreampolice_expert_wrong-extra_1/_2`,
  `dreampolice_expert_starpower_1/_2`, `starpower2_1/_2`.

### G-26. Rock meter while star power is active

- The meter gain step is shared by the note hit (`hit_notes`, once per
  hit note; a chord is one hit) and the sustain-release gain (G-24).
- While `star_power_used` = 1 it adds `health_change_star_<difficulty>`
  (0.058) x the same green multiplier instead of `health_change_good_*`.
- So the event is every note hit and every qualifying sustain release
  while active.
- Tape: none has a meter below full while active. New: a tape with the
  meter low before deploying.

### G-33. Sustain gate offset and multiplier

- The sustain clock is the early-edge clock: point = float32(float32(song
  seconds) x 1000 + `time_offset`), the same now_e as A2/B2/R3-0. The
  "strike + 50 ms" start is `time_offset` (A3: 116 + the lab's
  input/gem offset), not a separate constant.
- The multiplier is read live at each payment from the player's own
  `current_run` and `star_power_used` (run < 10: x1, < 20: x2, < 30: x3,
  else x4; x2 while active). A strike earlier in the same frame that
  changes the run is therefore seen if the hold step runs after the input
  step that frame. The order of the two per-player steps in a frame:
  UNKNOWN (two spawned scripts).
- Payment per counting frame: due = whole(accumulator) - paid. It pays
  only if due >= 2. If paid + due would pass the total, that frame pays 0
  (no clamp) and paid is unchanged. Score += float32(float32(points x
  due) x multiplier).
- Finish: score += float32(float32((total - paid) x points) x
  multiplier), added straight to the score value.
- Tapes: `dreampolice_expert_sustain-pct_1/_2` and
  `kingofrock_expert_sustain-pct_1/_2`. A sustain struck on the frame the
  multiplier steps up (10th, 20th, 30th note of a run) would settle the
  order.

### G-17 / G-19. Not resolved this round

The whammy detection is not in the sustain payment step. The code that
reads the bar was not located this round: dead zone, T, sum precision
and `<` vs `<=` all remain UNKNOWN.

### G-17 / G-19. Whammy on star sustains (resolved: script `star_power_whammy`)

This replaces the "not resolved" entry above. One script per held star
sustain. It ends at once if star power is active when it starts.

**Every gameframe, in this order:**

1. If the player's `whammy_on` is 0 (the sustain was released or ended):
   `star_whammy_off`, stop.
2. Guitar controller (`IsGuitarController`):
   - px = (`rightx` - `resting_whammy_position`) / (1 - rest), set to 0
     if negative. Rest = the per-controller calibration in
     `user_options`; disc default -0.76.
   - First frame: last = px.
   - If |px - last| > 0.03, the local counter W = 5.

   Pad: the left stick (x and y) if `leftlength` > 0, else the right
   stick. W = 5 if |dx| > 0.03 or |dy| > 0.03.
3. If W > 0: star power += `star_power_whammy_add` (3.3333; 2.5 in
   `p2_coop` / `p2_quickplay`) x (`current_deltatime` /
   (`playline_song_beat_time` / 1000)). Then W -= 1. A frame whose stick
   change is above 0.03 therefore gives that frame plus the 4 following
   frames (5 in all), and each new change restarts the 5.
4. last = px (the change is frame to frame, not over 5 frames).
5. `time` -= `current_deltatime` x 1000. If `time` <= 0:
   `star_whammy_off`, stop.

**Answers:**

- **Dead zone:** there is no fixed dead zone in the script. Positions
  below the calibrated rest become 0. The `rightx` scaling of the native
  `GuitarGetAnalogueInfo` (and any dead zone inside it) is UNKNOWN. With
  rightx = raw/32768 and rest -0.76, a px step of 0.03 is about 1,730 raw
  units in one frame.
- **T:** 0.03 of the rescaled range, frame to frame, strict `>`. Our
  "change over 5 frames > T" is a different rule. The 5 is the hold
  counter.
- **Stop test:** a script countdown of float32 ms values (the script uses
  32-bit floats). The gain comes before the decrement, and the stop is
  `<= 0`. So frame k gains while the countdown left after the previous
  frames is > 0, which is our "sum < length - S" with a strict compare.
- **Start value of `time`:** UNKNOWN. It is passed from the code that
  spawns the script, most likely the sustain countdown (length - S). The
  first frame never gains, because last = px on it.
- **Resting check:** `resting_whammy_tolerance` 0.1 is used only by
  `is_whammy_resting` (not by the gain).
- **Tape:** `dreampolice_expert_whammy_1/_2`. Check that the lab's stick
  reports as a guitar, since the pad path differs. New: single-frame
  bar flicks (expect 5 gain frames each).

## UI / script VM questions (from code)

### U1. Bare names in script expressions (corrected from the evaluator)

My first answer (bare name = checksum literal, never a global) was wrong
for comparisons. The rule depends on the operator:

- **Reading the operand.** A bare name (token 0x16) is read as a name
  value holding the checksum. It is not looked up at that point, with one
  exception. If the name's global is a C function (native), the native is
  called right there, with the parameters that follow it, and its
  true/false result becomes an integer 1/0. A script global is never
  called inside an expression.
- **Comparisons resolve names to global values.** `=` and `!=` (and, the
  same way, `<`, `>`, `<=`, `>=`) look each name operand up as a global,
  following name-to-name aliases, then compare by the global's type:
  - int with int;
  - int and float as numbers;
  - floats within 1e-7;
  - strings by text;
  - and so on.
  A name with no global stays a name and compares by checksum. So `(
  cheat_nofail = 1 )` reads the global's value, which fits capture
  ui_48.
- **`or` / `and` / `not`-style logic does not resolve names.** For `or`
  (and the integer path of `and`), an int operand counts as its value, a
  float as non-zero, and every other type, names included, counts as 0.
  So `( ( isSinglePlayerGame ) or <arg> dont_show_options = 1 )` takes
  `isSinglePlayerGame` as false (a script name, not called, not
  resolved), which fits "P1 PAUSED" in `p1_quickplay`.
- **`$` (token 0x4B)** forces the global's value up front, whatever the
  operator.
- **VM rule for the engine:**
  - bare name in an expression = name value;
  - a native's name is called;
  - comparison operators dereference name operands through globals;
  - logical operators treat names as 0.
- **Lone `( ... )` in `if` / `fastif` (resolved):** the condition step
  evaluates the parenthesised expression.
  - If the result is not a name, the condition is true when its raw
    32-bit value is non-zero. For an int that means non-zero; for a
    float, every value except +0.0 (-0.0 counts as true).
  - If the result is a name (for example `fastif ( isSinglePlayerGame )`
    with no operator), the name is run as a command, exactly like
    `fastif isSinglePlayerGame`: a script is called and its returned
    `$true` / `$false` decides, and a native is called. A name with no
    global counts as true, except in one VM state (UNKNOWN which).
  - So a bare script name is called when it is the whole condition, and
    counts as 0 when it is an operand of `or` / `and`.

### U2. Screen element z (screens.md 1.2 corrected)

- An explicit `z_priority` is absolute and locked against parent
  propagation.
- Without one, z = the parent's drawn z + 1 at attach (root: 0).
- Re-attaching a subtree passes the parent's inherited value + 1 down to
  the unset children.
- `screens.md` 1.2 is fixed.

### F1. Song lost: star power reset (from scripts)

Same mechanism as song won (`gameplay-guitar.md` 8):

1. **Fail frame.** The fail broadcasts `GuitarEvent_SongFailed`, which
   spawns `GuitarEvent_SongFailed_Spawned` (except in training/tutorial,
   net play, and `p2_battle`, where the fail is a win for the other
   player). On the same frame that script:
   - stores `failed_song_time`;
   - runs `pausegame`, `Achievements_SongFailed`,
     `Progression_SongFailed`, then `UnPauseGame`, all within the frame,
     so the song timer keeps running (boss songs add a movie and a
     0.2 s wait first);
   - calls `Transition_Play` with type `songlost`.
2. **Next frame.** The transition's time-0 scripts start
   (`Common_SongLost_Transition`: `play_lose_anims`,
   `change_crowd_looping_sfx` bad, `play_outro`, ...). `play_outro`
   sets `star_power_amount` = 0 for both players. This is the same
   `play_outro` as the song-won transition.

**What `play_outro` resets:**

- `star_power_amount` (both players), `showing_raise_axe`,
  `star_power_ready_on_p1/p2`;
- the star power camera and stage effects, the HUD, the gems
  (`kill_objects`), and the note/star/whammy event scripts.

**What it does not reset:**

- rock meter (`current_health`);
- `current_run`, so the multiplier is unchanged;
- score;
- `star_power_used` (only `kill_gem_scroller` clears that). The
  `star_power_activate_and_drain` script is not killed by `play_outro`.

That fits the tape: star power 0 from the frame after the fail, the
meter keeps -0.0608, and the timer runs.

**After the transition:** the `songlost` transition then runs its 8,000
ms on the game clock (E4). Then `pausegame` and the `fail_song` UI
action.

**Tape:** the bass miss-fail tape (line 3329, then 3330).

### F2. Intro song title timing (screens.md 4 corrected)

- In `intro_song_info`, after the instant position morphs, each text
  element gets a `DoScreenElementMorph` to alpha 1 over
  `song_title_fade_time`. That morph starts the fade and returns at once:
  the disc scripts follow such timed morphs with an explicit `Wait` (11
  places).
- Then `Wait song_title_on_time`, then the alpha 0 morphs.
- So the on-time counts from the fade-in start: in 0-700, full to 3000,
  out by 3700 (700 / 3000). Developer 2's read is right.
- That the native morph itself never blocks is inferred from the script
  pattern, not from reading the native.

### L-U3. HUD score bulbs (halflit / allwaylit), from code

The HUD's per-frame update drives them. Per HUD slot, it acts only on
frames where the player's `current_run` differs from the value stored
last time.

- **Run used (n):** the player's `current_run`. In the co-op modes
  (`p2_career`, `p2_coop`, `p2_quickplay`) there is one shared HUD (slot
  p1), and n = p1 `current_run` + p2 `current_run` (the same sum as the
  co-op multiplier, C3).
- **Bulb count (m):** m = 10 if n > 30; n - 20 if n > 20; n - 10 if n >
  10; else n. The compares are strict, so run 10, 20 or 30 shows 10
  (all lit) and run 11 shows 1.
- **Lighting:**
  1. Every `halflit_i` and `allwaylit_i` (i = 1-5) is set to alpha 0.
  2. k = truncate(m x 0.5).
  3. If m is odd, `halflit_(k+1)` gets alpha 1.
  4. `allwaylit_1` ... `allwaylit_k` get alpha 1.
  5. `unlit_i` is untouched (always shown underneath).
  - Example: m = 5 gives allwaylit_1-2 + halflit_3. m = 10 gives
    allwaylit_1-5.
- **Colour:** when the multiplier value changes, the textures of all 15
  bulb elements (unlit / halflit / allwaylit of each bulb) are swapped:
  - x1 and x2: `hud_score_light_0/1/2`;
  - x3: `_green`;
  - x4: `_purple`;
  - star power active: `_blue`.
- **Our hud_coop:** it must use the summed co-op run in slot p1. For
  example, halflit_1/4/5 and allwaylit_3/4/5 appear only through
  m = 1, 7, 9 and m >= 6.
- **Tapes:** the coop tapes (`dreampolice_coop-guitar-expert-bass-expert_*`).
  The HUD frame is checked against p1 + p2 runs.

### G-17 follow-up. How `rightx` is scaled (native `GuitarGetAnalogueInfo`)

- The controller layer keeps each stick axis as one byte; the axis value
  is v = byte - 128, from -128 to 127. -128 is treated as -127.
- `rightx` (and `righty`, `leftx`, `lefty`) = 0 if v = 0. Otherwise
  float32((v - 50) x 0.012987013) for v > 0, and float32((v + 50) x
  0.012987013) for v < 0. 0.012987013 is 1/77.
- So |v| = 127 maps to +/-1.0, with an offset of 50 steps.
- There is no clamp: |v| from 1 to 49 gives the opposite sign (v = 1 gives
  -0.636). Only v = 0 gives exactly 0.
- For controllers 4 and up, every stick value is 0.
- With rest -0.76 (the default calibration), the bar at rest sits near v =
  -108.5.
- The step from the controller's 16-bit axis to the byte (most likely the
  high byte + 128) is UNKNOWN. It is inside the platform input layer.
- Combined with the script (G-17/G-19): px = (rightx + 0.76) / 1.76,
  clamped at 0, and a gain needs a change in px above 0.03 between
  frames. That is about 4 byte steps (0.03 x 1.76 x 77 = 4.07): 5 steps
  always, 4 steps never.
- That fits the lab's "small swings give nothing" better than a dead
  zone does.
- Tape: `dreampolice_expert_whammy_1/_2` (compare whammy_raw >> 8
  steps per frame).

### V1. Camera framing failures (z_hof, z_JPPlay, z_MaxsKC): partial

- **What the failing shots share:** all three aim at a band member:
  - `z_hof` `STAGE_High01`: HandCam, `LockTo` / `lookat` Guitarist,
    `lookatbone` `bone_chest`, FOV 37, `screenoffset` (-1.311, 0.275);
  - `z_JPPlay` `SINGER_CloseUp04`: `lookatbone` `bone_head`,
    `screenoffset` (-0.382, -0.462);
  - `z_MaxsKC` `SINGER_Vert_Up01`: TwoCam, `cam1` `lookatbone`
    `Bone_Brow_Mid`, `screenoffset` (0.000, -0.922).

  Each has `lookat` + `lookatbone` + a non-zero `screenoffset`, and two
  have an offset beyond +/-0.9. No per-venue camera override or FOV rule
  was found. These venues only have more shots with large offsets.
- **What the camera reader does with these keys:**
  - `lookat` and `lookatbone` are read into the camera setting; `lookat
    = world` disables the look-at.
  - `lookatpos` is an optional fixed world point.
  - `screenoffset` is read as a pair (screen x, y).
  - Other keys it reads: `hfov`, `usingcameracoordinates`,
    `locktoworldorientation`, `locktobone`, `facing`.
- **How the per-frame camera applies it (resolved):**
  1. FOV: `hfov` if given, else the setting's FOV (after HandCam zoom),
     in degrees.
  2. Only when a look-at is active (`lookat` + optional `lookatbone`, or
     `lookatpos`): the orientation is first built to aim straight at the
     target (bone world position).
  3. That look-at orientation is smoothed against the previous frame's
     when the smoothing flag is set (`UseHandCamSmooth` path; the
     smoothing rule itself is UNKNOWN).
  4. The result is then rotated by two angles, in radians, float32:
     - h = FOV x pi/360 (half the horizontal FOV);
     - yaw = h x `screenoffset.x`;
     - pitch = (h / aspect) x `screenoffset.y`, where aspect is the
       render aspect ratio (a runtime value, 16:9 = 1.7778 expected).
     Each makes a rotation matrix (yaw about the camera's vertical axis,
     pitch about its horizontal axis), and both are combined with the
     look-at orientation.
- **Answers:**
  - It is an angle, not a projection: linear in half-FOV, no tan.
  - It scales with FOV (horizontal) and with FOV / aspect (vertical).
  - There is no clamp: |offset| > 1 turns the camera more than half the
    FOV.
  - Without a look-at, `screenoffset` is ignored.
  - Multiply order and sign: measured by research 1 at the lab hook
    (before/after matrices, 110 offset shots, fit within 5e-7). The
    result is in `stage.md` 2.5, which is the reference; the earlier
    UNKNOWN here is withdrawn.
  - Correction to item 0 (lab log point): in those logs row 3 of the
    output matrix is 0, 0, 0, 1. The camera position is not in that
    matrix, so my "row 3 = position" was wrong.
- **Consequence for STAGE_High01:** x = -1.311 at FOV 37 is a yaw of
  24.25 deg against a half-FOV of 18.5 deg. In the angle model the chest
  lands outside the frame (tan 24.25 / tan 18.5 = 1.35) whichever way
  the sign goes. The original may also lose the guitarist in that shot.
  `SINGER_Vert_Up01` (y = -0.922 at FOV 72, aspect 1.78): pitch 18.6
  deg against a vertical half-angle of 20.2 deg (in the same model), so
  the head sits near the top or bottom edge.
- **Lab check:** one original capture of each of the 3 shots, to fix the
  sign and the order, and to confirm whether the original frames the
  guitarist at all in `STAGE_High01`.

## Round 6 (batch: G-33 order, G-19 start, G-23 scope, P-07, G-10)

### G-33 follow-up. Frame order of the hold step and the input step

- Spawned scripts run once per frame, newest first: a newly spawned
  script is put at the front of the list and the frame walk starts at
  the front.
- The input step (`check_buttons_fast` / `GuitarInputLogicPerFrame`) is
  spawned at song start. Each sustain gets its own `check_note_hold`,
  spawned later by the hit of that sustain note, so it is newer. On
  every frame after the strike, the hold step (`CheckNoteHoldPerFrame`)
  runs BEFORE the input step of the same player.
- On the strike frame itself, the hit spawns `check_note_hold` and runs
  it at once, inside the input step, up to its first `Wait`. It waits
  first if the player's `currently_holding` is still 1 (an older hold
  still running); otherwise it runs `CheckNoteHoldInit`, then
  `CheckNoteHoldWait` (and, if that returns false at once,
  `CheckNoteHoldStart` and the first `CheckNoteHoldPerFrame`) before
  waiting.
- A script spawned during the walk is not run a second time in that
  frame.
- Consequence for the multiplier (G-33): a payment on frame f reads the
  run as it stood at the end of frame f - 1. A strike on frame f that
  changes the run is seen by the hold payment on frame f + 1.
- `star_power_whammy` (G-19) is spawned right after `check_note_hold` by
  the same hit, so it is newer still. Per frame the order is:
  `star_power_whammy`, then `check_note_hold`, then the input step.
- The order between player 1's and player 2's scripts: UNKNOWN (it
  depends on their spawn order, which was not traced).
- Tape: `dreampolice_expert_sustain-pct_1/_2`. A sustain held while the
  10th, 20th or 30th note of the run is struck shows the step up one
  frame late in the sustain points.

### G-19 resolved. Start value of `time` in `star_power_whammy`

- The hit of a note spawns `check_note_hold` and, when the gem is a
  `star` gem, also `star_power_whammy`. Both get the same `time`,
  `pattern`, `guitar_stream`, `song`, `array_entry`, `player_status`
  and player; `star_power_whammy` also gets the gem's `last` flag.
- L = the longest of the note's five per-fret lengths (entries 1 to 5
  of the note, ms; on equal lengths the first counts).
- B = the player's first beat length (ms): fretbar 1 time minus fretbar
  0 time of `current_song_fretbar_array`, set when the input step
  starts.
- Start value: `time` = float32(L - float32(`whammy_shorten` x B)), ms.
  `whammy_shorten` = 0.25.
- `whammy_length` = (time / (scroll_time x 1000)) x
  `whammy_units_per_second` x scroll_time, computed in float32
  (`whammy_units_per_second` = 6.35).
- If L <= 0.5 x B, then time = 0 and `whammy_length` = 0.
- Neither script is spawned unless `whammy_length` > 0, so a star note
  needs L > 0.5 x B (B > 0) to get `star_power_whammy`.
- Tape: `dreampolice_expert_whammy_1/_2`. The first star sustain's
  gains stop after time ms (time counts down by dt x 1000 per frame).

### G-23 follow-up. Which gems `star_miss_note` and `change_stars_to_gems` change

Gem state used here: each gem object on screen has a type (`gem`,
`star` or `whammy`) and the player it belongs to. Each player has a
current star window [S, E): from the song's star array, S = phrase
start time, E = start + length.

- **Window advance.** A gem is created as `star` only if its note time
  is inside [S, E) when it is created. Before that test the window is
  moved to the next phrase while E <= note time. The gem's `last` flag
  = (next note time >= E).
- **On a miss of a star note** (and the other star-miss paths: the
  missed-note path for player 2, and the unnecessary-note path):
  - If the missed note's time is inside [S, E), the window first
    advances to the next phrase (S and E of the next entry; none left:
    S = 10,000,000).
  - Then `star_miss_note` turns every `star` gem of that player on
    screen whose time is < S into a plain `gem`, with gem or
    gem-hammer material (it also changes the gem's y offset).
  - So it changes the rest of the missed phrase that is already on
    screen, plus any older star gems. It never changes gems of the next
    phrase.
  - Gems of the missed phrase that are not created yet come out plain,
    because their time is now < S.
- **`change_stars_to_gems`:** sent on a star hit or star miss while
  `star_power_used` = 1 (star power active). It turns EVERY `star` gem
  of that player on screen into `gem` and removes its `star` and `last`
  flags (no time filter, any phrase).
- `whammy` objects are not changed by either mode.
- Material of gems created while star power is active: not checked this
  round (UNKNOWN).
- Tape: `dreampolice_expert_wrong-extra_1/_2`, at a missed star note
  mid-phrase. The following star gems of that phrase render plain and
  the next phrase stays star.

### P-07. Face-off and battle

**Face-off (`p2_faceoff` / `p2_pro_faceoff`)**

- Each player has a section array `<song>_faceoffp1` / `_faceoffp2`
  (entries [start ms, length ms]). An empty array gives a first time of
  1,000,000.
- Every frame, at song time + `faceoff_time_offset_pN`: when a section
  starts, that player's `gem_filler_enabled_time_on` / `_off` = start /
  start + length. At the section end the counter moves to the next
  entry; after the last one, the next time is 1,000,000.
- So "who is active" is that player's own section array. Both players
  can be active at once if their sections overlap. There is no hand-off
  rule beyond the disc sections.
- How the gem filler window changes the gems and the guitar volume
  (`UpdateGuitarVolume`, `faceoffv_*`): UNKNOWN this round.
- Not run in a boss battle.

**Battle: how an attack is awarded**

- In `p2_battle` (and the boss battle), hitting the `last` gem of a
  star phrase runs `battlemode_ready` (boss battle: `bossbattle_ready`)
  instead of the star power gain. G-23: no star power award in
  `p2_battle`.
- The attack it awards (the battle gem) is chosen when that phrase's
  gems are created, by `battlemode_select`:
  - It is a weighted draw over `battlemode_powerups`. Each attack uses
    `weight_low` if it is the last selected attack or the queued next
    attack; else `weight`; but `weight_losing` if the player's
    `current_health` <= 0.5.
  - `DifficultyUp` is excluded when the other player plays expert.
  - The draw is one `GetRandomValue` in [0, total - 1]; the first
    attack that drives the running total below 0 is chosen.
  - During `battle_sudden_death`, selection is 7.
  - No attack with weight > 0: selection 0.
- At most `max_num_powerups` = 3 cards are held. A fourth award
  replaces the newest card (`battlemode_ready` destroys card
  count - 1).

**Battle: the fire input**

- It is the star power activation input. Guitar controller: a tilt
  value <= `star_tilt_threshold` (16.0) on `star_power_trigger_frames`
  (3) frames in a row (a frame with a value > 16.0 resets the count), or
  `select`. Pad: `select` or any d-pad direction. (Corrected in round 8:
  this said "above"; the code counts a frame when value <= 16.0, as in
  `gameplay-guitar.md` section 11.)
- In `p2_battle` the star meter >= 50 condition is skipped. Firing runs
  `battle_trigger_on`, which does nothing with 0 cards and otherwise
  uses the newest card (`current_powerups_pN[count - 1]`).
- Steal and broken string take a separate script path.
- Tapes: none exist for battle or face-off. New: a `p2_battle` tape
  (format 4) with a tilt fire after the first completed phrase, and a
  `p2_faceoff` tape.

### G-10 follow-up. Other readers of chart bit 0x20

- Searched the decompiled gameplay blocks (820D0000-8213FFFF) for tests
  of 0x20. The only hits are unrelated: UI button bits, and the camera
  look-at flag.
- The note build's own test does not show in the decompiled text (it
  was found in the assembly). So this text search is not exhaustive,
  and other readers remain UNKNOWN.
- An assembly-level search for the bit-extract forms is still to do.
- Tape: `movinout_expert_hopo-rules_1/_2` (unchanged).

Merged by research 1 (2026-12-10) into the specs: Rounds 7 to 22 are now
in `gameplay-2p.md` 1 to 3 (player order, start protection, face-off
sections, audio and score scale, battle phrases, firing, attack effects,
sudden death and its clock stop, KO), `gameplay-guitar.md` 11 (co-op
deploy edge) and 13 (star phrases: Rounds 8 to 12). The notes below stay
as the code evidence.

## Round 7 (batch: face-off effect, G-10 assembly search, p1/p2 order)

### P-07 follow-up. What the face-off window does

Runs only in `p2_faceoff`. `faceoff_init` / `faceoff_volumes_init` are
spawned only when `game_mode = p2_faceoff`, so `p2_pro_faceoff` has no
sections: all notes count for both players there.

**Notes (scoring)**

- The input array of each player (`fill_input_array` /
  `FillInputArray`) skips any note whose time is outside that player's
  [`gem_filler_enabled_time_on`, `gem_filler_enabled_time_off`), unless
  `on` = -1.
  - -1 is the default and the value after `faceoff_volumes_deinit`.
  - `faceoff_init` sets on = off = 0, so in face-off every note is
    skipped until the player's first section opens.
- A skipped note never enters the input array. It cannot be hit, is
  never missed, gives no score, no streak and no meter change.
- The section iterator and `fill_input_array` use the same time offset:
  (scroll_time - `destroy_time`) x 1000 + gem offset + 1000 ms. The
  window therefore opens and closes for the notes as they are filled
  ahead of the strike line.
- The two face-off iterators (sections and volumes) run once per frame
  in the per-frame gameplay update, right after the song clock, while
  `faceoff_enabled` = 1. They are not spawned scripts.

**Gems (drawing)**

- The gem-creation path (`create_gem`) does not read the window: no
  reference to `gem_filler_*` was found there.
- Whether the inactive player's gems are drawn is therefore UNKNOWN
  from code (a frame check is needed).
- The input array is built separately, so drawn gems outside the
  window would not be hittable.

**Guitar volume (`faceoffv_*`, offset check_time_early x 1000 + input
offset)**

The same kind of section walk sets `faceoffv_note_on_pN` = 1 while
inside a section of player N, and 0 after it ends. On the frame a
section starts or ends (not on `solo_highway` layout; nothing in attract
mode):

- **Player A's section starts:**
  - If A's `last_faceoff_note` = 100: A.`last_faceoff_note` = 0 and
    A.`guitar_volume` = 100.
  - If the other player B is not in a section: B.`last_faceoff_note` =
    B.`guitar_volume`, then B.`guitar_volume` = 0 (B muted).
  - Then the volumes are applied (`UpdateGuitarVolume` native).
- **Player A's section ends while B is in a section:**
  A.`last_faceoff_note` = A.`guitar_volume`, then A.`guitar_volume` = 0
  (A muted). Then the volumes are applied.
- **A's section ends while B is not in a section:** no volume change.

`faceoff_volumes_init` starts both players at volume 100 and
`last_faceoff_note` 100. The hit/miss volume events
(`GuitarEvent_HitNotes` / `_MissedNote`) also call `UpdateGuitarVolume`;
their interplay with these writes was not traced.

- Tape: a new `p2_faceoff` tape (format 4). Check that notes outside a
  player's sections give that player no hit, miss or score, and check
  the guitar_volume per player at section edges.

### G-10 follow-up. Assembly search for bit 0x20

Searched every instruction in 820D0000-8213FFFF (all gameplay code: note
build, input step, gems, hold, star, HUD, menus input) for these forms:

- `andi.` with 0x20
- `rlwinm` keeping only bit 0x20
- `srawi` by 5
- a single-bit extract of bit 5

Results:

- The only extract of chart bit 0x20 is the note build's
  (`srawi 5` then keep bit 0), used for the G-06 XOR.
- Every other `srawi 5` is a divide-by-constant (HUD digits, gem names).
- Every other bit-5 extract is the compiler's "is zero" idiom.
- The 0x20 masks are controller/menu button bits (820E range).

Conclusion: in the gameplay code, chart bit 0x20 has no other reader.
Code outside 820D0000-8213FFFF was not searched (UNKNOWN there; it
holds no note logic found so far).

### G-33 follow-up 2. Player 1 / player 2 order in a frame

- `SpawnScriptLater` and `SpawnScriptNow` both put the new script at the
  front of the list at spawn time; Now also runs it at once.
- At song start, the per-player setup loop runs player 1 then player 2.
  Each pass runs `gem_scroller` at once, and it spawns that player's
  `check_buttons_fast` (or the bot / boss / net variant) with no `Wait`
  before.
- Player 2's input step is therefore newer and runs BEFORE player 1's on
  every frame.
- Sustain holds (`check_note_hold`) and `star_power_whammy` are newer
  than both input steps. Among themselves, the most recently spawned
  runs first (for example p1's sustain struck after p2's runs before
  p2's).
- Per frame, then: newest hold/whammy scripts, ..., player 2 input
  step, player 1 input step (other spawned scripts interleave by spawn
  time).
- The song clock, face-off iterators and bot input are not spawned
  scripts. They run in the per-frame update before the script walk
  (order of those two stages: UNKNOWN).
- Tape: the coop tapes (`dreampolice_coop-guitar-expert-bass-expert_*`).
  A frame where both players strike notes that change the shared HUD
  (L-U3) shows the p2-then-p1 order.

## Round 8 (G-23 follow-ups, tilt direction)

### G-23 follow-up 2. How far ahead a gem is created ("on screen")

- Gems come from the `create_gem` gem iterator. A note's gems are
  created when song time + T reaches the note time, where:
  - T = (player `scroll_time` - `destroy_time`) x 1000 + gem offset (ms).
  - `destroy_time` = 1.0 s.
  - Player `scroll_time` = the difficulty's `scroll_time` x 0.8 with 2
    players (or during end credits) x the Hyperspeed cheat scale (0.88 /
    0.83 / 0.78 / 0.73 / 0.68 for levels 1-5).
  - Difficulty `scroll_time`: easy 3.5, medium 3.0, hard 2.75, expert
    2.5.
- So T, one player, no cheat, no calibration: easy 2500, medium 2000,
  hard 1750, expert 1500 ms. Two players: easy 1800, medium 1400, hard
  1200, expert 1000 ms.
- Gem offset = `time_gem_offset` (0) adjusted by the lag calibration:
  - If the calibration value c > 999: gem offset = video - audio, with
    video = c mod 1000 (at most 250 - audio) and audio =
    trunc(c / 1000) - 1.
  - Otherwise the gem offset is 0 (c only changes the input offset).
- The same lead (+1000 ms) feeds the input array, so a note's input
  entry exists 1000 ms before its gems.
- How long a gem stays on screen after its time is not traced here:
  UNKNOWN. A hit gem and a missed gem leave by different paths.
- So "on screen" for `star_miss_note` / `change_stars_to_gems` means
  every gem object created and not yet destroyed. The newest such gem
  has a time up to T ahead of the song time.

### G-23 follow-up 3. Is the miss path keyed on the gem flag or the window?

**Missed note (late miss)**

- Keyed on the GEM. The star loss runs only if one of the note's fret
  gem objects still exists and has the `star` flag.
- Both conversions remove the flag: `change_stars_to_gems` and
  `star_miss_note` each delete the gem's `star` and `last` fields
  (G-23).
- So missing a note whose gem was already turned plain does NOT:
  - lose the phrase (no window advance),
  - send `star_miss_note`,
  - reset `star_power_sequence`.
- A note with no live gem object (not created or already destroyed) is
  never a star miss either.

**Hit**

- Also keyed on the gem's `star` flag. Hitting a gem that was turned
  plain is an ordinary hit: no star hit, no award, even if it was the
  phrase's `last` gem.

**Unnecessary note (G-16 path)**

- Keyed on the WINDOW, not the gem. It takes the time of input entry
  (current entry - 1, clamped at 0). If that time lies inside any star
  phrase from the first up to the current window index, it runs the
  star loss:
  - `change_stars_to_gems` if star power is active,
  - a window advance if the time is inside the current window,
  - `star_miss_note`.
- So an unnecessary strum can still lose the phrase after its gems were
  turned plain.
- Requires: a star array present, the player's current phrase index
  >= 0, and a global flag off. That flag is the same one that disables
  hit and miss handling; its meaning is UNKNOWN. (The earlier "no
  training" here was a guess and is withdrawn.)

**Round 9 wording fix: which `unnecessary_note` sources can lose the
phrase**

- The `unnecessary_note` handler takes only the player and the song
  time. It does not know which of the two G-16 sources raised it, so
  both sources run the same star check:
  - (a) a strum with no note in reach (the plain overstrum);
  - (b) a note passing its miss edge while a strum is pending.
- The check uses the most recently passed input entry (the position
  - 1, which is the last hit or missed note):
  - Inside the CURRENT phrase window: the window advances and
    `star_miss_note` runs, so the phrase is LOST (with
    `change_stars_to_gems` first if star power is active). This holds
    for (a) as well: an overstrum right after hitting a note of a phrase
    still in progress loses it.
  - Inside an EARLIER phrase only: `star_miss_note` runs, with no
    advance. It turns plain every star gem of the player whose note time
    is before the current window's start. The window can already be on
    the next phrase, because gem creation moves it (Round 11). In that
    case this includes the rest of the earlier phrase, so that phrase is
    LOST. (Corrected in Round 12: the earlier text "normally none, in
    effect nothing" was wrong; tape `overstrum-phrase` line 2963.)
  - Inside no phrase: nothing.
- The handler does not touch `star_power_sequence` or
  `star_power_note_count`.
- For (b), the same frame also gives `missed_note` for the passed note.
  That note's own star gem (if still flagged) runs the gem-keyed star
  miss as well.
- This replaces R3 G-23 "an overstrum alone does nothing to the
  phrase".
- Tape check: `dreampolice_expert_wrong-extra_1/_2`. An extra strum with
  no note in reach, made after hitting a mid-phrase star note, should
  turn the rest of that phrase plain and give no award. If a tape keeps
  the phrase there, this reading is wrong.

- Tape: `dreampolice_expert_wrong-extra_1/_2`. After a star miss
  mid-phrase, a second miss of a converted note gives no further star
  reset; an unnecessary strum right after a phrase note does.

### Tilt direction (battle note fix)

- In code, the tilt value is compared to `star_tilt_threshold`:
  - value > 16.0: the counter is reset;
  - otherwise (value <= 16.0, or an unordered compare): the counter
    goes +1.
- At `star_power_trigger_frames` (3) it fires.
- Without a tilt reading the value stays 0.0, which counts.
- `gameplay-guitar.md` section 11 is right. My Round 6 battle text
  ("above") was wrong and is corrected in place.

## Round 10 (G-23 vs the starpower-runout tape)

### (1) What gem creation does with the star flag while star power is active

- Gem creation does not make phrase gems plain during star power. The
  star test (phrase window, G-23) runs first and does not read star
  power.
- A gem inside the current window gets type `star`, the `star` field
  (set to the phrase's note count) and its `last` flag, whether star
  power is on or off.
- Star power only picks the material: `star_power_material` /
  `star_power_hammer_material` instead of `star_material` /
  `star_hammer_material`.
- When star power ends, `star_power_off` (sent one frame after
  `star_power_used` goes to 0) only switches star gems back to the star
  (or battle-star) material. `star_power_on` likewise only switches the
  material. Neither removes `star` or `last`.

### (2) What `change_stars_to_gems` is keyed on

- It is sent from only three places:
  - the star hit, while `star_power_used` = 1;
  - the star miss, while `star_power_used` = 1;
  - the unnecessary-note path (Round 9), while `star_power_used` = 1.
- The star hit is reached only when the hit note's gem still has the
  `star` flag. So on a hit the send is keyed on the GEM's star flag
  plus `star_power_used` = 1 at the hit, not on the phrase window.
- A plain-note hit during star power sends nothing.
- When sent, it converts every star gem of that player then on screen
  (G-23).
- The award, on a hit of a gem with `star` and `last`, needs
  `star_power_used` = 0 at that hit, not `p2_battle`, and a second flag
  (which is set only in boss/battle setups) off. `star_power_sequence`
  is not compared.

### Consequence for the tape

- Read literally (gems 202-204 created at note time - 1500 ms, after the
  last star-gem hit during star power at 72.933 s, and hit with
  `star_power_used` = 0), the code pays the award at 204. Our port
  agrees with that.
- The original paying nothing means one of these premises is wrong
  there. The two code-consistent explanations:
  - (a) `star_power_used` was still 1 when 202 or 203 was hit. That
    star hit sends `change_stars_to_gems`, which strips 203/204, so
    there is no award. `star_power_used` drops in the drain script on
    the frame the amount reaches <= 0; the tape's "SP active" field may
    not be `star_power_used`.
  - (b) A star gem was hit during star power after 202-204 existed (a
    hit judged later than its note time, or a larger lead than 1500 ms,
    e.g. a non-zero gem offset or 2-player scroll time).
- Which one holds is UNKNOWN from code.
- Lab check: log `star_power_used`, the `star` field of the gems of
  notes 202-204, and the hit frame of each star note between 72.0 and
  74.9 s. The first frame where 204's gem loses `star` names the cause.

### Round 10 lab result (research 1)

- The tape's `star_power_active` column is `star_power_used` (the lab
  reads that field), so premise (a) is out: it is 1 up to line 4939 and 0
  from line 4940, where the amount reaches 0.
- Premise "last star-gem hit during star power at 72.933 s" is wrong.
  Phrase 3 (71,427 ms, 3,585 ms, 17 notes) is notes 188-204, and notes
  196-201 are all hit with `star_power_used` = 1: 201 (74,245 ms) on line
  4934 (74.250 s, amount 0.607). The gems of 202-204 (74,464 / 74,683 /
  74,902 ms) exist from 72.964 / 73.183 / 73.402 s (note time - 1,500
  ms), so they are on screen at that hit.
- So the star hit of 201 on line 4934, with `star_power_used` = 1, sends
  the change of star gems to plain gems, which strips 202-204, and 204's
  hit on line 4973 pays no award. This is the code rule of (2) with the
  right last star hit; no other cause is needed.
- Not directly observed: the gems' `star` flags (no hook on the gem
  objects) and the gem-change event itself (it does not go through the
  hooked event natives; `star_power_off` does, on line 4941). A gem-flag
  log needs the gem object layout.

## Round 11 (runout: why 202-204 pay nothing)

### (1) Does `change_stars_to_gems` clear the flag the hit test reads

- Yes. A gem's `star` and `last` live in the gem object's own parameter
  list. Gem creation writes them there, the hit test and the miss test
  read them from there, and `change_stars_to_gems` removes every `star`
  and `last` entry from that same list.
- It also sets the gem's recorded type to `gem`.
- It touches every gem of that player whose recorded type is `star`,
  whatever its phrase and whatever its time.
- After it, the hit of that gem takes the plain-note path, which sends
  nothing.
- The lookup also searches nested structures inside the list. No
  nested structure holding `star` is added at gem creation (the only
  `star` write is the one above). A `star` from the element's creation
  parameters: not found; nothing points to one.

### (2) Is the hit-side send keyed on something it does not clear

- No. The send happens only on the star-hit path. That path is chosen
  only by the hit gem's `star` flag, plus `star_power_used` = 1 read
  inside it.
- Neither the input array nor the phrase window chooses it.
- So a gem stripped by an earlier send cannot send again. 201 cannot
  strip 202-204 if 195's hit stripped 201.

### The rule that was missing: the star hit during star power also moves the phrase window

- On a star hit with `star_power_used` = 1, after `change_stars_to_gems`:
  - if the hit note's time lies inside the player's current phrase
    window (start <= time < start + length), the window moves to the
    next star phrase;
  - after the last phrase there is no window, and no later gem is a star.
- With `star_power_used` = 0 the star hit does not move the window here.
- The gem-creation star test (G-23) checks the note time against that
  window, so it does not read the phrase list directly:
  - first, while window end <= note time, it moves the window forward;
  - then it gives `star` only if start <= note time < end.
  - A note of a phrase that the window has already passed is therefore
    created as a plain gem.
- Before moving, the same star hit also sets `star_power_note_count`
  and one other per-player counter to 0. That counter's name is
  UNKNOWN.

### Consequence for the tape (phrase 3 = notes 188-204, 71,427 ms, 3,585 ms)

- Take any star hit of a phrase-3 gem while `star_power_used` = 1. The
  last one is 195, at 72.933 s.
- That hit:
  - strips every phrase-3 star gem then on screen, which includes
    196-201 (created by 72.745 s);
  - moves the window to phrase 4, because 72,933 ms lies inside phrase 3.
- 202-204 are created at 72.964 / 73.183 / 73.402 s, after that hit.
  The window then is phrase 4, which starts after 74,902 ms, so all
  three are created as PLAIN gems:
  - no `star`, no `last`;
  - recorded type `gem`;
  - plain material.
- So 196-204 are all plain at their hits: none sends anything, and 204's
  hit cannot pay the award.
- The Round 10 lab reading ("201's star hit strips 202-204") cannot
  happen under the code, because 201 was already stripped at 195's hit.
  The outcome is the same (no award). The cause is the window move plus
  creation, not a send from 201.
- What makes a port pay here: creating 202-204 as star gems. That
  happens if the star test uses phrase membership instead of the moving
  window, or if the window is not moved on the star hit during star
  power.
- Lab check (optional, confirms the cause):
  - log the player's current star-phrase index on the frame of 195's hit
    (it goes from phrase 3 to phrase 4 there);
  - check that 202-204 draw with the plain gem material, not the
    star-power material, between 72.96 s and their hits.

## Round 12 (round 9 fix; battle phrase window)

### (1) `star_miss_note` and an earlier phrase (fixes Round 9)

- `star_miss_note` changes every gem of that player whose recorded type
  is `star` and whose note `time` is before the player's current window
  start. Each such gem gets:
  - type `gem`;
  - the plain gem material (the hammer-on material for a hammer-on);
  - its `star` and `last` removed.
- The window start is read when the event begins.
- Gem creation moves the window forward as soon as a gem past the
  current window's end is created (Round 11). So once the next phrase's
  first gem exists, every remaining gem of the earlier phrase is
  "before the start".
- Tape `overstrum-phrase`, line 2963:
  - the last passed note, 86, is in phrase 1;
  - the window is already on phrase 2 (note 93 has been created);
  - the overstrum runs `star_miss_note` with no advance;
  - this turns the rest of phrase 1 plain, so phrase 1 is lost.
- Round 9 is corrected in place.

### (2) Battle: how the phrase window is ordered

- One phrase array per player, and only one. Nothing is stacked across
  difficulties or players.
- `setup_gemarrays` → `reset_star_array` sets the player's
  `current_song_star_array` to a disc array named from:
  - the song prefix;
  - the part: `` (lead), `rhythm_`, or the coop prefix (`guitarcoop_` /
    `rhythmcoop_`) when the coop rule applies;
  - THAT player's own difficulty.
- The array's name depends on the mode:
  - `p2_battle`, or `boss_battle` = 1: `<song>_<part><difficulty>_starbattlemode`;
  - otherwise: `<song>_<part><difficulty>_star`.
- The same script sets `current_star_array_entry` to 0. In battle it
  also sets `sp_phrases_total` to 0.
- The window is that array's entry at `current_star_array_entry`:
  - start = element 0;
  - end = start + element 1;
  - count = element 2.
- The window is cached per player and reloaded whenever the player's
  array name or entry index changes.
- A move takes the next index while index < array size - 1. Otherwise
  there is no window.
- The order is the array's own index order on disc. Nothing sorts it,
  and the note's own phrase is not looked up.
- So in battle each player walks their own `..._starbattlemode` array
  for their own difficulty, in disc order, with the same window rules as
  single play (Rounds 8-12). A port should use that array and the
  moving index, not the note's own phrase.
- Whether the battle array's entries differ from `..._star` (battle
  phrases are the attack phrases) is data. That comparison is not made
  here.

## Round 13 (P-04: what bounds the coop star power window)

### What ends "ready" acceptance

- The bound is the global `showing_raise_axe`. The prompt length and
  `star_power_coop_trigger_ms` are not what bound it.
- Every frame, each player's star-power check (in coop / quickplay /
  career two-player) does this before reading that player's press: if
  `showing_raise_axe` = 0, it sets that player's own `pN_star_ready`
  to 0.
- So a ready flag survives past its press frame only while
  `showing_raise_axe` = 1.
- Deploy (`star_power_activate_and_drain`) needs all three of
  `p1_star_ready`, `p2_star_ready` and `showing_raise_axe` = 1. It is
  tested in the pressing player's check, after the press.
- A press sets `pN_star_ready` = 1 only when:
  - `star_power_amount` >= 50;
  - the input is select, or the tilt counter reaches
    `star_power_trigger_frames`.
- The first press (with no prompt running) spawns
  `show_coop_raise_axe_for_starpower`:
  - it is spawned like SpawnScriptLater: queued, not run at once;
  - it sets `showing_raise_axe` = 1 on its first run;
  - it waits 0.2 s, then 8 x 0.13 s;
  - then, with no further wait, it sets `showing_raise_axe` = 0;
  - it returns at once if star power is in use or the prompt is
    already showing.
- `star_power_coop_trigger_ms` (1000): each check keeps a timestamp of
  its previous frame. While either ready flag is 1, the reference time
  is reset to that previous frame. If the reference time is more than
  1000 ms before now (compared as now - reference > 1000), both flags are
  cleared. So it fires only on a gap of more than 1000 ms between two
  frames of that check. It never bounds a normal press window.

### Exact limit (60 fps, the wait rule of `boot.md` 4.7: start frame counted)

- 0.2 s takes 12 deltas. 0.13 s takes 8 deltas. Each wait ends on the
  frame its sum reaches the length, and the next wait starts on that
  same frame.
- So `showing_raise_axe` goes to 0 on prompt frame 1 + 11 + 8 x 7 =
  prompt start + 67 frames.
- The first press is on frame P. The prompt script first runs on P + 1,
  because a queued script is not run in the frame it is queued. It runs
  before the checks on each later frame, because the newest script runs
  first (G-33).
- So `showing_raise_axe` is 1 on frames P+1 .. P+67 and 0 from P+68,
  set before the checks run.
- The second player's press deploys if it lands on frame P+1 .. P+67,
  that is gap <= 67 frames (1,116.7 ms). It fails at gap >= 68 frames
  (1,133.3 ms).
- A press on frame P itself: `showing_raise_axe` is still 0 there, so
  the deploy test fails.
- Tape fit: 66 frames deploys, 74 fails. Prediction for the 68-73
  bisect: 67 deploys, 68 does not.
- Notes B's "now < start + 1240 ms" is wrong as a press rule. 1,240 ms
  is the sum of the waits, but the waits overlap by one frame each
  (start frame counted) and the prompt starts one frame late.

## Round 14 (P-07: face-off score scale)

The `calc_songscoreinfo` script body after `return` is dead. The native
`CalcSongScoreInfo` does the work, and it differs from that script. It
runs once per player status, and these are its rules.

### Which notes count (per player)

- The notes are those of the player's `current_song_gem_array`.
- In `p2_faceoff` only, a note counts only inside that player's own
  sections:
  - the array is `<song>_faceoff` + the player's `Text` (`p1` / `p2`);
  - each entry is [start, length];
  - a note is inside when start <= note time < start + length;
  - outside face-off every note counts.
  - In a network game the suffix follows a host test; that is not
    resolved here.
- A note must also have time >= `current_starttime`.
- `points_per_note` and `points_per_note_per_beat` are read for the
  GLOBAL `current_difficulty`, not each player's own.

### Sim bot score (float32 throughout)

- Note counter c: +1 for each counted note, before its points.
- The multiplier comes from c: c < 10 → x1, c < 20 → x2, c < 30 → x3,
  otherwise x4. So notes 1-9 are x1 and note 10 is the first x2.
- Gems: for each set fret bit, sim = f32(ppn x mult + sim), one rounding
  (a fused multiply-add), and base += ppn. A chord pays once per gem.
- Sustain (once per note, length L = the first set fret's length):
  - Gate:
    - L > 0.5 x S0, where S0 = fret bar[1] - fret bar[0] (the song's
      first spacing);
    - and ((L - S0 x `whammy_shorten`) / (scroll x 1000)) x (scroll x
      `whammy_units_per_second`) > 0, with scroll = the player's
      `scroll_time`.
  - Beats: walk the fret bars from the bar containing the note time.
    - Each piece is the bar spacing; the first piece is (next bar - note
      time).
    - Each piece is taken from the FULL length L, not the shortened
      length, until L runs out; the last piece is what is left.
    - Each piece adds f32(piece / spacing x ppnpb + acc), one rounding.
    - So beats are FRACTIONAL, not whole.
  - Points = truncate(acc + 0.5), so round half up, rounded once per
    note.
  - sim = f32(points x mult + sim), with mult from the same c. base +=
    points.
- `sim_bot_score` is stored as that float.

### Scale (stored at the end of each call)

- Only in `p2_faceoff` or `p2_pro_faceoff`, with s1 = p1's
  `sim_bot_score` and s2 = p2's:
  - h = f32(f32(s2 + s1) x 0.5);
  - p1 scale = f32(h / s1), set only if s1 > 0;
  - p2 scale = f32(h / s2), set only if s2 > 0.
- In other modes only the p1 scale is set, to 1.0.
- Since each call reads both players' current values, the call that runs
  last decides.
- This is the same float order as our port. So a one-step difference in
  the scale must come from s1 / s2. The candidates are our whole-beat
  sustains (the code uses fractional beats of the full length, rounded
  once), the x1..x4 steps by counted-note number, or the face-off
  section test.

### Player score (float32 sum)

- Score is a float field, and each hit adds a float32 delta:
  - delta = f32(f32(f32(scale x P) x mult) x gems);
  - score = f32(score + delta).
  - P = a per-player float, 50 on the tape (+50 → 98.90168).
  - mult = x1/x2/x3/x4 from `current_run` (after its +1): < 10, < 20,
    < 30, otherwise.
  - gems = the number of fret bits in the hit.
- The order matters for x3 and for 3-gem chords: scale x 50 is rounded
  first, then x mult, then x gems. It is not scale x (50 x mult x gems).
- Sustain ticks also add f32(f32(scale x n) x k) to the score, with n
  the whole new points. What k is was not resolved this round.

## Round 15 (face-off guitar audio: `UpdateGuitarVolume`)

### Streams

- With 2 players, the song setup preloads one guitar stream instance PER
  PLAYER: `guitar_player1_unique_id` and `guitar_player2_unique_id`.
  - Each instance plays that player's part track (`guitar` or the
    rhythm/extra stream).
  - In `p2_faceoff` both are the guitar track, so the same audio runs
    twice.
- Each instance is driven only by its own player's `guitar_volume`.
  Nothing takes a max or a sum.
- The other player's state only chooses the stereo placement.

### What `UpdateGuitarVolume` writes

- It compares each player's `guitar_volume` with the value it applied
  last time (kept per player).
- A player counts as changed when:
  - the value differs from last time; or
  - the instance's current level contradicts it:
    - volume 100 while the instance's left and right are both 0;
    - p1 not 100 while p1's left or right is > 0;
    - p2 not 100 while p2's left or right equals 1.0 exactly (asymmetric
      in the code).
- If neither player changed, nothing is written. Otherwise both
  instances are written.
- Levels are (left, right) in percent x 0.01, with a ramp time:
  - up = `guitarvolumeramptimeup` (0.0 s);
  - down = `guitarvolumeramptimedown` (0.02 s).
  - full = `guitarvolumefullstereolevel` (100);
  - partial = `guitarvolumepartialstereolevel` (85).
- **Two players on the same part (face-off), with v = current volume,
  o = last applied, c = changed:**

| Case | p1 instance | p2 instance |
| --- | --- | --- |
| c1 and c2, v1 = 100 and v2 = 100 | (100, 0) up | (0, 100) up |
| c1 and c2, v1 = 100, v2 != 100 | (85, 85) up | (0, 0) down |
| c1 and c2, v1 != 100, v2 = 100 | (0, 0) down | (85, 85) up |
| c1 and c2, both != 100 | (0, 0) down | (0, 0) down |
| only c2, p2 went off (o2 = 100) | v1 = 100: (85, 85) down; else (0, 0) ramp 0 | (0, 0) down |
| only c2, p2 went on (o2 != 100) | v1 = 100: (100, 0) up; else (0, 0) ramp 0 | v1 = 100: (0, 100) up; else (85, 85) up |
| only c1, p1 went off (o1 = 100) | (0, 0) down | v2 = 100: (85, 85) down; else (0, 0) ramp 0 |
| only c1, p1 went on (o1 != 100) | v2 = 100: (100, 0) up; else (85, 85) up | v2 = 100: (0, 100) up; else (0, 0) ramp 0 |

- So both audible means p1 hard left and p2 hard right, at 100 each.
  One audible means that one centred at 85 / 85. Muted means 0 / 0.
- Other two-player modes (different parts) and one player: a changed
  instance gets (v, v) x 0.01, ramp up if its last value was 0,
  otherwise down.
- `guitar_always_volume_100` = 1: both players use
  `sfx_adjusted_guitar_volume`.
- `debug_forcescore` not `OFF`: both are set to 100 first.

### Hit / miss events vs the face-off writes

- The events write the same `guitar_volume` field and then call
  `UpdateGuitarVolume`. They have no face-off guard. Except where noted,
  each write is skipped for player 2 in a network game.
  - Hit (`GuitarEvent_HitNotes` → its native): 100.
  - Miss (not `silent_miss`, and only if the volume is not already 0):
    0. In a network game player 2's miss writes nothing.
  - Unnecessary note (overstrum): 0.
  - First-note window open: 100.
- The face-off walk writes only on section edges (Round 7). Between
  edges, the last write wins.
- In face-off a player's notes outside their sections never enter the
  input array, so they raise no hit and no miss. An overstrum still
  raises the unnecessary note, which writes 0. For a player already
  muted that is no change, so nothing is written.
- At a section start the volume returns to 100 only if
  `last_faceoff_note` = 100, the volume saved when the player was muted
  by the other's section. A player who had missed (volume 0) when muted
  stays at 0 until their next hit.

### Order in a frame

- The face-off volume walk first updates both players' in-section flags:
  p1, then p2. Then it handles the edges in this fixed order, each
  followed by `UpdateGuitarVolume`:
  1. p1 section start;
  2. p2 section end;
  3. p2 section start;
  4. p1 section end.
- So "the other player is in a section" uses the other player's state
  already updated for this frame.
- The walk runs in the per-frame gameplay update right after the song
  clock (Round 7), before this frame's input step. So hit/miss writes of
  the same frame come after the edge writes.
- What this means for developer 1's build:
  - "Track audible if either volume > 0" is wrong: there are two
    instances, one per player, panned as above.
  - The hit/miss events are unchanged, which is right.
  - The edge order is not simply p1 then p2: it is the order above.

## Round 16 (P-05 / P-07: battle sudden death)

### Trigger

- In `p2_battle` a fail never fails the song. `GuitarEvent_SongFailed`
  calls `GuitarEvent_SongWon` with `battle_win = 1`, so the first player
  to fail loses.
- When the song reaches its end, `GuitarEvent_SongWon` is called without
  `battle_win`, and in `p2_battle` this starts sudden death.

### At the song end (no fail)

- Save each player's cards (`current_powerups_pN` into
  `save_current_powerups_pN`, and `current_num_powerups` into
  `save_num_powerups`), then empty both card lists.
- Save each player's `current_health` into `save_health`.
- Kill the battle scripts (`battlemode_killspawnedscripts`) and destroy
  `battlemode_container`.
- Set `battle_sudden_death` = 1.
- `GuitarEvent_SongWon_Spawned`:
  - plays the sudden-death sound;
  - shows "Sudden Death!" and the helper text;
  - preloads the movie `Fret_Flames`;
  - plays no You Rock movie;
  - then, not in a network game, it triggers the flow action
    `select_retry` and runs `restart_song` with `sudden_death = 1`.
- In a network game it instead sends `sudden_death_begin` and syncs
  with a start delay of 4000.

### The restart (`restart_song sudden_death = 1`)

- `battle_sudden_death` stays 1, and the saved cards and health are kept.
  A normal restart clears both to 0.
- The transition is `FASTINTRO`, and the song restarts from
  `current_starttime`.
- The fast intro is 3000 ms, so the song time starts at -3.0 s. That is
  the lab's jump to -3.0 at line 15354: the G-34 lead-in rule with the
  fast intro.
- `start_gem_scroller` runs its normal resets:
  - `reset_score` for both players: score 0;
  - `star_power_reset`: amount 0, sequence 0, note count 0,
    `star_power_used` 0, `current_star_array_entry` 0;
  - the gem arrays and phrase windows are rebuilt from entry 0
    (`setup_gemarrays` → `reset_star_array`, Round 12);
  - `reset_hud`;
  - `crowd_reset`.
- Rock meter: `crowd_reset` sets `current_health` to 1.0 normally. In
  `p2_battle` with sudden death it sets it to the player's `save_health`,
  so each meter continues from its value at the song end.
- Cards: at the intro's HUD move (`intro_hud_move`),
  `restore_saved_powerups` gives each player their saved cards back, in
  saved order, through `battlemode_ready` with no "attack ready" text.
- Attacks in flight are not carried over: the battle scripts were
  killed.

### Attack draw in sudden death

- `battlemode_select` still sums the weights. Then, while
  `battle_sudden_death` = 1, the first loop step sets
  `battlemode_creation_selection` = 7 and stops.
- So every new card is entry 7 of `battlemode_powerups`, `DeathLick`
  (weight 0, so it is never drawn in normal play). It is the "death
  drain" of the help text.
- The random value is still drawn first: `GetRandomValue`, 0 to
  total_weight - 1.
- Exception: if no attack has weight > 0, the selection is 0 and it
  returns before that loop.
- Cards restored from the save keep their original attacks.

### How it ends

- The first fail ends it: `battle_win = 1` →
  `battlemode_killspawnedscripts`, `battle_sudden_death` = 0.
- The winner is chosen on health: "Two" if p2's health > p1's,
  otherwise "One".
- If the replay also reaches its end with no fail, the same song-end
  path runs again: save cards and health, then restart at -3.0 s. There
  is no counter or limit in the scripts, so it repeats until someone
  fails.
- A normal `restart_song` (not sudden death), `start_song`, quitting a
  network game, the main menu and the default globals all set
  `battle_sudden_death` = 0.

## Round 17 (battle song end: when the clock stops)

### What governs it

- In `GuitarEvent_SongWon_Spawned` (spawned at once from
  `GuitarEvent_SongWon` on the song-won frame), the sudden-death path
  runs, all within that frame:
  - `pausegame` (with the other start-of-script steps);
  - `UnPauseGame`;
  - `Transition_Play songwon`;
  - the movie and exploding-text spawns;
  - `Sudden_Death_Helper_Text` spawned.
- Then it runs `Wait 0.1 s` → spawn `waitAndKillHighway` → `Wait 6 s` →
  `current_transition` = none → `pausegame`.
- That `pausegame` is what stops the song clock.
- There is no `Transition_Wait` on this path. The songwon transition's
  own 8000 ms timer, which stops the clock in single play (481 frames),
  does not decide it here, because the pause comes first.
- The helper text and sound do not wait on this path.
- `select_retry` and `restart_song` come after the pause: the 2-line
  hold, then the set-back to -3.0 s (Round 16).

### Frame rule

- Wait lengths (`boot.md` 4.7: ms truncated, x 0.001, float32 sum of
  0.0166666675 per frame):
  - 0.1 s = 100 ms takes 6 deltas (the sum is exactly 0.1);
  - 6 s = 6000 ms takes 360 deltas (sum 6.0000234 >= 6.0000005).
- To get the tape's 365 clock steps:
  - the 0.1 s wait does NOT count its start frame (the song-won frame);
  - the 6 s wait DOES count its start frame (the frame the first wait
    ends).
- This is the same pattern as the single-play song-end wait in `boot.md`
  4.7: a wait started from the song-end event on that frame skips the
  frame.
- With song-won on frame S:
  - wait 1 runs on S+1..S+6;
  - wait 2 runs on S+6..S+365;
  - `pausegame` is set on S+365, after that frame's clock step.
- So the clock steps on S+1..S+365 (365 steps = 6 + 360 - 1) and first
  holds on S+366. That matches "stops 366 frames after song-won".
- The stop value is the song time after the 365th step: 247.866680011 on
  the tape, from the G-34 timer arithmetic, not from the wait sums.
- Code alone does not show why the start frame is skipped; the tape
  fixes it. An engine that counts the start frame for both waits stops
  one step early, at 364.

## Round 18 (battle attacks: what each does to the target's judging)

### Firing

- `battle_trigger_on` (the attacker's BACK / select, or tilt) does this,
  all in the same frame:
  - takes the attacker's LAST card (`current_powerups_pN[count - 1]`)
    and removes it;
  - sets `drain_time` = the card's `drain_time` + `battle_<difficulty>_drain_offset`
    for the TARGET's difficulty;
  - spawns the card's `scr` at once (spawnscriptnow, so it runs up to its
    first wait in that frame), unless the attacker's layout is
    `solo_highway`;
  - plays the band anims, `hammer_highway` and, when `fire_bolt` = 1,
    `attack_bolt`.
- None of these waits on a movie or an animation before the effect
  starts. The bolt and the highway hammer are visual (8 + 2 frames;
  0.1 s waits).
- The end times use `GetSongTimeMs` (the song clock) and 1-frame waits.

### Per card (effect on the target)

| Card (index) | Effect on input and judging | Ends |
| --- | --- | --- |
| Amp Overload / Lightning (0) | Visual only: gem flicker (`battle_flicker_difficulty_pN` 2/2/3/3), highway shake, `shake_notes` window. No native judge reads `shake_notes`. | song ms > start + drain |
| Difficulty Up (1) | At an expert target it runs Double Notes instead. Otherwise it waits until song ms > `hold_difficulty_up`, then broadcasts `change_difficulty<pN>` one level up, which switches the gem-array iterator to the higher chart (the input array follows the new chart). It broadcasts the original level back when song ms > start + drain. | as left |
| Double Notes (2) | While `double_notes` != -1, each note as it is FILLED into the input array (ahead of the strike line, Round 7 offset) gets an extra fret added by a fixed rule from its pattern (no random). Notes filled before the attack keep their pattern. | song ms > end, then -1 |
| Powerup Steal (3) | Cards only (0.5 + 0.4 + 0.1 s animation, then the card moves). No judging effect. | |
| Lefty Flip (4) | Flips `lefthanded_gems` and `lefthanded_button_ups` (drawing). Natively the flag is read at gem creation, so the fret-to-button mapping of the judge is unchanged. | song ms > end |
| Broken String (5) | Picks a fret with `GetRandomValue`: frets 1..3 / 4 / 5 for easy / medium / other, among the unbroken ones (1..highest if all are broken). Sets that fret's bit in `broken_string_mask` (green 0x10000, red 0x1000, yellow 0x100, blue 0x10, orange 0x1). The native hit, miss and unnecessary judges and the held pattern all read the mask. Repair: 6/8/10/12 strums of that fret, counted by a script loop using `GetHeldPattern nobrokenstring`. | repaired |
| Whammy (6) | Sets ALL five bits of `broken_string_mask`, so no fret counts. `whammy_attack` = 3/4/5/6 repairs. Only on the local client, a per-frame loop reads the target's analog whammy (`GuitarGetAnalogueInfo`; guitar: (rightx + 1) / 2, pad: stick length) and counts one repair per release after a push. | repairs reach 0 |
| Death Drain (7) | Health drain at the `*_kill_rate` (sudden death only). | |

### What can differ between two runs of the same input

- Broken String: the fret comes from the script `GetRandomValue`. If the
  lab hooks that draw, a silent run is not this card.
- Whammy: the repair count comes from the target's ANALOG whammy value
  read every frame. If the target is the bot and the tape does not fix
  the analog axis (noise, or the pad's stick), the release count, and so
  whether p2's frets are still masked 12 frames later, can differ.
- Lightning's gem flicker uses the native random (`rand`-style, 10000
  range, in the gem event's flicker mode), which is not the script draw.
  It only changes drawing, so it cannot turn a hit into a miss.
- Double Notes: deterministic, but it depends on the fill frame. A note
  filled on the fire frame or later gets the extra fret; earlier ones do
  not. That only differs between runs if the fire frame differs.
- Difficulty Up: the chart switch happens on the first frame song ms >
  `hold_difficulty_up`, then through an event broadcast. Deterministic
  given the frame.
- Which card p1 holds at line 1340 is not in this file. The lab can read
  `current_powerups_p1[current_num_powerups - 1]` just before the BACK.
- A p2 hit/miss flip 12 frames after the fire fits Broken String (a
  random fret masked) or Whammy (all frets masked until analog repairs)
  best.

## Round 19 (battle KO: when the clock stops)

- Path:
  - the first fail runs `GuitarEvent_SongFailed`;
  - in `p2_battle` that calls `GuitarEvent_SongWon` with `battle_win` = 1;
  - this runs `battlemode_killspawnedscripts`, sets `battle_sudden_death`
    = 0, and spawns `GuitarEvent_SongWon_Spawned` at once.
- In `GuitarEvent_SongWon_Spawned` there is no script `Wait` before the
  end transition. It runs:
  - `pausegame` at the top;
  - the winner text by health and the movie preload (`Player1_wins` /
    `Player2_wins`, no wait);
  - `Progression_SongWon` (since `devil_finish` = 0 and
    `battle_sudden_death` = 0).
- `current_transition` is not `preencore`, `PREAEROSMITH` or `preboss`
  in a battle, so it takes the plain branch:
  - `UnPauseGame`;
  - `Transition_Play` type `songwon`;
  - `Transition_Wait`;
  - `current_transition` = none;
  - `pausegame`.
- This is the same branch and the same calls as the single-play song
  won. So the clock stop is the songwon transition's 8000 ms timer
  (`gameplay-guitar.md` 8, the E4 float chain), started on the KO frame
  F from F's clock. The `pausegame` follows on the frame the transition
  ends.
- The tape's F+1..F+480 steps and hold from F+481 match it: developer 1
  can reuse the single-play songwon stop unchanged.
- Differences from single play are not in the timing: the battle scripts
  are killed, and the winner text / movie are chosen by health.

## Round 20 (`save_current_powerups_pN`; G-33 strike-frame end)

### What `save_current_powerups_pN = <current_powerups_pN>` saves

> Superseded by Round 22: `<current_powerups_pN>` here is a reference to
> the global, not a parameter. The text below is wrong; the real hands
> are saved.

- `GuitarEvent_SongWon` is reached two ways:
  - from the `song_won` gameplay event, through `event_spawner`, which
    passes only its own parameters (`event_spawned` plus the event's
    data);
  - from `GuitarEvent_SongFailed` / the network fail handlers, with only
    `battle_win = 1`.
- The pad debug path calls it with no parameters.
- No caller passes `current_powerups_p1` / `_p2`. The front end does not
  copy the hands into a local of that name either: the hands exist only
  as the globals `current_powerups_pN`. They are written in place with
  `SetArrayElement ... globalarray` and read as `$current_powerups_pN`
  everywhere else.
- So `<current_powerups_pN>` names a parameter that is never present.
  The same `<current_powerups_p1>` form appears only in the debug script
  `print_powerup_arrays`.
- Whether the VM falls back to the global for a missing `<name>` in a
  struct value: UNKNOWN. The parameter read that was found (the
  name-reading path) looks only in the script's own parameter set, with
  no global fallback, and leaves the value empty (0). The runtime
  struct-value builder itself was not located.
- If there is no fallback, `change` gets an empty or absent value and
  `save_current_powerups_pN` keeps its last value:
  - [0, 0, 0] from `start_song` / `restart_song` for the first sudden
    death;
  - for a second sudden death, the same.
- `save_num_powerups` IS saved correctly: it reads
  `$player_status.current_num_powerups`, a global.
- Effect: the sudden-death restore would give back the right NUMBER of
  cards, all of attack 0 (Amp Overload).
- Lab check: on the battle-bot tape, after the -3.0 s set-back, read
  `current_powerups_pN` once the intro's HUD move restores the cards:
  - all 0 means no fallback;
  - the pre-end hands mean a fallback.

### G-33: what ends the sustain on the strike frame

- It is the EXTRA HIGHER FRET, in the hold step, before the strike is
  judged. The new hit does not end it.
- The per-frame hold check takes the held frets minus
  `broken_string_mask`.
  - For a single-fret sustain it keeps only that fret and the frets
    ABOVE it; lower frets are ignored, so anchoring is allowed.
  - It then requires an exact match with the sustain's pattern; chords
    need an exact match of all frets.
- Holding the sustain fret plus a higher fret therefore fails the match.
  The hold ends through the release path: accrue and pay the due, no
  finish payment.
- That happens in the hold step, which runs before the input step
  (Round 6). So the strike is judged after the sustain has already
  ended, and the strike frame's payment is at the old multiplier.
- The hit path never touches the hold. The only other forced end is a
  per-player flag set at the end of the unnecessary-note handler (an
  overstrum). It is cleared when a sustain starts, and the next hold
  check ends the sustain through the same release path.
- So an overstrum during a sustain also ends it, on the next frame's
  hold step.

## Round 21 (start invincible time: which modes)

- `calc_health_invincible_time` runs for EVERY player in EVERY mode: it
  is called from `gem_scroller` (per player) right after
  `setup_gemarrays`. It first sets `health_invincible_time` = 0.0, then:
- **`p1_quickplay` or `p1_career`, and neither `boss_battle` = 1 nor
  `battle_sudden_death` = 1:**
  - an easy player gets total_end_time x
    `health_invincible_time_percentage_easy` (20.0) / 100;
  - a medium player gets x `..._medium` (10.0) / 100;
  - hard and expert get 0.
  - Each player's own difficulty is used (`current_difficulty` for p1,
    `current_difficulty2` for p2).
- **`p2_coop` or `p2_quickplay`:** one value, from BOTH difficulties,
  for each player:
  - both easy → easy (20 %);
  - otherwise both at most medium (easy/medium, medium/easy,
    medium/medium) → medium (10 %);
  - any hard or expert → 0.
- **Every other mode gets 0:**
  - `p2_battle`, at any difficulty, including easy and medium;
  - `p2_faceoff` and `p2_pro_faceoff` (fits the face-off easy tape);
  - `p2_career` (two-player career is not in either list);
  - training, tutorial;
  - a boss battle (in `p1_career`, excluded by `boss_battle`);
  - any sudden-death restart (excluded by `battle_sudden_death`; it is
    `p2_battle` anyway).
- `total_end_time` comes from `get_song_end_time` for the current song.
  How the meter uses `health_invincible_time` is in the existing rows
  (G-25/G-28).

## Round 22 (`<name>` inside a compiled struct: global reference; corrects Round 20)

### Two different forms

- The disc has two forms that the dumps print with angle brackets:
  - `<arg> name` (script token): a read of the running script's own
    parameter `name`. Missing: nothing is added (no global fallback).
    This is the form in `{ time = <arg> time }`.
  - `<name>` (a component of type 0x1A inside a struct compiled into
    the script, printed without `arg`): a reference to the GLOBAL
    `name`. It is not a parameter read and never looks at the script's
    parameters.
- `change { save_current_powerups_p1 = <current_powerups_p1> }`
  (`GuitarEvent_SongWon`) uses the second form. So does
  `GetArraySize { <current_powerups_p1> }` in `print_powerup_arrays`,
  `GetArraySize { <gem_colors> }`, `GetArraySize { <guitar_events> }`.
- So there is no fallback rule: the dump's `<name>` was misread in
  Round 20. No spawned-script parameter carries the hands.

### How the reference is used

- Building the argument struct: the compiled struct is copied as is.
  The reference stays a reference (the global is not read yet).
- `change { g = <other> }`:
  - the global `g` is found by the component's name (scripts and C
    functions cannot be changed; the change is refused);
  - the value is the referenced global `other`, read at the moment of
    the `change`, following chains of globals that are themselves a
    checksum or a reference to another global, to the last one;
  - the result is stored as an independent copy, by the final type:
    integer, float, checksum, string, wide string, pair, vector copied;
    an array becomes a new array with the elements copied; a struct
    becomes a new struct with the components copied.
  - Later writes to `other` (in place with `SetArrayElement`, or by a
    new `change`) do not reach `g`.
- A plain checksum value is not followed unless the `change` call has
  the `resolve` flag.
- Parameter reads by C functions (`GetArraySize { <gem_colors> }`): a
  named reference component is read through the global at read time
  (chains followed as above). An unnamed reference to a global struct
  makes that struct's components visible to name lookups, as if they
  were in the parameter set.

### Effect on battle sudden death

- On the song-won frame, `save_current_powerups_pN` gets a copy of the
  live hand, then `current_powerups_pN` becomes a new [0, 0, 0].
- The intro HUD move (`restore_saved_powerups`) gives back the real
  cards in their slots. This matches the lab (p1 [5, 0, 5], p2
  [2, 5, 5] saved at 241.78 s, back at song time -0.400).
- Round 20's "all Amp Overload" effect is withdrawn. Round 16's
  "cards restored at the intro HUD move" stands as written.

### What our VM must do

- Keep the two forms apart: `<arg> name` reads only parameters;
  a struct-literal `<name>` component is a global reference.
- `change` copies the referenced global's current value (deep copy for
  arrays and structs) at the time of the `change`.
- Nothing else changes: no global fallback for missing parameters.


## Round 23 (gem lead: the platform gem offset)

### Where the gem and input offsets come from

- `start_gem_scroller` (run by every song start and by
  `restart_gem_scroller`, so by every mode, restarts and sudden death
  included) does, on Xbox 360 (`IsXenon`):
  - `default_gem_offset` = `xenon_gem_offset` = -66;
  - `default_input_offset` = `xenon_input_offset` = -66.
  - Both are integers on the disc: exactly -66 ms, not -66.67.
- It then calls `call_startup_scripts`, which sets:
  - `time_gem_offset` = `default_gem_offset`;
  - `time_input_offset` = `default_input_offset`;
  - plus the song's `gem_offset` / `input_offset` if its song struct
    has them. All 65 song structs on the disc have 0 for both;
  - training only (`game_mode = training`, not in the practice-section
    menu, `current_speedfactor` != 1.0): both get
    + the slow/slower/slowest pitch-shift offset (Xbox 360: 0, 0, 0)
    + `xenon_practice_mode_geminput_offset` (53). So slowed practice
    uses -13; full speed practice and every other mode use -66.
- `gem_scroller` (per player) copies them into its locals `gem_offset`
  and `input_offset`, then applies the user's `lag_calibration` tag
  (default 0.0):
  - lag_calibration > 999: audio part = lag / 1000 - 1, video part =
    lag mod 1000 (capped at 250 - audio part); input_offset -= audio
    part; gem_offset += video part - audio part;
  - otherwise: input_offset -= lag_calibration; gem_offset unchanged.
  - With the default tag: gem_offset = -66, input_offset = -66.

### Which iterators use them

- So the -66 is part of the lead itself, not a separate compare:
  - `create_gem` iterator: time_offset = (scroll_time - destroy_time)
    x 1000.0 + gem_offset;
  - `fill_input_array` iterator: (scroll_time - destroy_time) x 1000.0
    + gem_offset + 1000.0;
  - fret bars: (scroll_time - destroy_time) x 1000.0 + gem_offset;
  - strum / drum / cymbal / stick-tap animation iterators: gem_offset
    + the matching lead time (`strum_anim_lead_time` 250);
  - pre-fret-bar: `default_prefretbar_time` x 1000.0 + gem_offset;
  - button checkers (player, bot, boss): check_time_early x 1000.0 +
    input_offset.
- Every gameplay mode goes through the same `gem_scroller`, so the
  value is the same in every mode except slowed training (-13).
- Round 8 counted only the calibration part; the platform -66 must be
  added to gem_offset and input_offset.
- Note: `change { time_gem_offset = <default_gem_offset> }` is the
  global-reference form from Round 22 (a copy of the global's value).

## Round 24 (Gate 5: whammy byte, hold-wait offset, 2-player speed, invincible minimum, slow sustain)

### (a) G-17: 16-bit stick axis to the byte

- The Xbox 360 pad layer reads the controller state once per poll and
  stores each stick axis as one unsigned byte:
  - X axes: byte = (raw + 32767) / 256, integer division truncating
    toward zero. Raw -32768 gives -1 / 256 = 0.
  - Y axes are inverted first: byte = (32767 - raw) / 256, same
    division.
- No dead zone and no other rescale in this step. The script value
  then follows the G-17 follow-up rule: v = byte - 128 (-128 treated
  as -127), rightx = (v - 50) / 77 for v > 0, (v + 50) / 77 for v < 0,
  0 for v = 0.
- So v = ((raw + 32767) div 256) - 128. This is NOT the plain
  high byte. The +32767 bias moves every raw value that is an exact
  multiple of 256 down one step (raw -26624: plain high byte -104,
  this rule -105).
- The constraints check:
  - raw -26624: byte 23, v -105, rightx -0.714286 (<= -0.7072), px
    0.0260 (<= 0.03);
  - raw -24576: byte 31, v -97, rightx -0.610390, px 0.0850 (> 0.03);
  - raw -32768: byte 0, v -127, rightx -1.0, px 0;
  - raw 0: byte 127, v -1, rightx +0.636364, px 0.7934. So -32768
    against 0 arms.
- The whammy rest is unchanged (-0.76, `resting_whammy_position`).
- The triggers are stored as they come (one byte each). A trigger
  below 31 counts as not pressed.

### (b) G-33: hold-wait gate offset

- The input step's clock is song ms + the button checker's
  `time_offset`. `time_offset` = check_time_early x 1000 +
  input_offset = 116 - 66 = 50 ms at full speed.
- The -66 part is `xenon_input_offset` (Round 23), an integer: exactly
  66 ms. That is inside the tape's bound (65.670, 66.009].
- Not traced this round: the hold-wait compare inside the input step.
  So which side of that compare carries the 66 is UNKNOWN.

### (c) P-01: `p2_game_speed_factor`

- Used only by `difficulty_setup` (once per player at song start).
- When `current_num_players` = 2 (every 2-player mode and the career
  boss, which sets 2 players) or `end_credits` = 1:
  - the player's `scroll_time` = the difficulty's scroll_time x
    `p2_scroll_time_factor` (0.8);
  - `game_speed` = the difficulty's game_speed x
    `p2_game_speed_factor` (0.8).
- Difficulty values (scroll_time s / game_speed): easy 3.5 / 1.5,
  medium 3.0 / 2.0, hard 2.75 / 2.125, expert 2.5 / 2.25.
- The Hyperspeed cheat multiplies both again (0.88 / 0.83 / 0.78 /
  0.73 / 0.68 for levels 1-5).
- `scroll_time` feeds the gem lead (Round 23: (scroll_time -
  destroy_time) x 1000 + gem_offset). `game_speed` is read only by
  the engine: no script reads it.

### (d) P-06: "minimum 25"

- `health_invincible_minimum` = 25.0 (a global). No script reads it.
  The engine loads it once into its health settings.
- It is used by the health-drop routine (`CrowdDecrease`):
  - the drop is skipped when song time (f32(song s x 1000)) is below
    the player's `health_invincible_time` AND the player's
    `current_health` <= f32(25 x 0.02) = 0.5;
  - so during the invincible time a miss can still lower health, but
    never once health is at or below 0.5 (25 % of the 2.0 meter).
- When `health_invincible_time` is 0 (every mode without invincible
  time, Round 21), the first condition never holds and the minimum
  has no effect.

### (e) Slow-speed sustain

- The sustain step's own clock t = fused(f32(song s) x 1000.0 +
  offset) with one float32 rounding. The offset is the same per-player
  value the input step uses: the button checker's `time_offset`
  (check_time_early x 1000 + input_offset), handed to the engine by
  `GuitarInputLogicInit`.
  - check_time_early here is the player's value: 0.116 x
    `current_speedfactor` (set by `gem_scroller` before the
    iterators start).
  - So at speed 1 it is song + 50 ms. In slowed training it is song +
    116 x speed - 13 (input offset -66 + 53).
- The beat length is the player's current `playline_song_beat_time`.
  `fretbar_update_tempo` writes it, and its iterator runs on
  check_time_early x 1000 + gem_offset. On the Xbox 360 with the
  default calibration, gem_offset = input_offset, so it is the same
  check clock. So yes: the beat is chosen on the check clock, not on
  song + 50.
- Accumulator, per player, all float32:
  - at the start of the sustain: last = t (same formula), acc = 0,
    counted = 0;
  - each later step with t > last (strict):
    - d = f32(t - last);
    - last = t;
    - q = f32(d / beat);
    - acc = fused(q x 25.0 + acc), one rounding;
    - 25.0 = `points_per_note_per_beat` of the player's difficulty
      (25 on every difficulty);
  - whole = acc truncated toward zero; n = whole - counted;
  - only when n >= 2:
    - if counted + n > the note's maximum units, n becomes 0;
    - score += f32(f32(per-unit value x n) x multiplier);
    - counted += n.
    The multiplier is 1 / 2 / 3 / 4 for a streak of < 10 / < 20 /
    < 30 / more, doubled in star power.
  - when the sustain is closed out: score += f32(f32((maximum -
    counted) x per-unit value) x multiplier).
- An award needs 2 or more new whole units: a 1-unit gain waits for
  the next step.

## Round 25 (song end at slow speed: which waits follow slow motion)

### How a `Wait` counts

- `Wait n Seconds` (or `second`) without `ignoreslomo` arms a countdown
  of f32(trunc(n x 1000) x 0.001) seconds.
  - Each frame it loses the frame's scaled delta: f32(clamped frame
    time) x slomo.
  - The clamped frame time is the measured frame time, replaced by
    1/60 if it is above 100/60 or below 0, then capped at 4/60.
  - So it follows slow motion.
- With `ignoreslomo`, each frame it loses the unscaled clamped frame
  time instead.
- `gameframe(s)` / `frame(s)` waits count frames, whatever the slow
  motion.
- `interleavable` waits are measured against a frame counter.

### The waits before `song_won`

- `win_song` is spawned (later) by `gem_scroller` when the song is
  set up. Before it broadcasts `song_won` it has exactly two timed
  waits, and both follow slow motion (no `ignoreslomo`):
  1. the wait to the song end: end_s = (E - starttime) / 1000
     seconds, only if end_s > 0;
  2. `Song_Win_Delay` (2 s), by the last player to finish.
- `KillMovie` / `KillAllMovies` / `PreLoadMovie` (Fret_Flames, or
  Player1_wins / Player2_wins in face-off) are calls, not waits. There
  is no movie hold in `win_song`.
- The other `ignoreslomo` waits on the disc (training lessons,
  subtitles, leaderboards test) are not on this path. The song-won
  transition and the "You Rock" text start after `song_won`.

### E and starttime

- E (`get_song_end_time`):
  - the time of the last `_ENDOFSONG` entry in `<song>_markers`, if
    the song has one;
  - otherwise the latest of 2.0 and (last note time + its sustain
    length) over the expert guitar and rhythm arrays (and the co-op
    arrays if the song uses them).
  - Chart data in ms. Nothing scales it by speed.
- starttime in end_s is the clock's start: the song start time minus
  the intro transition time (`Transition_GetTime`). It is the same
  value `reset_song_time` gives the song clock.

### Slow motion around the start

- `start_gem_scroller`:
  - sets slow motion to 0.001 just before it resets the song clock;
  - spawns `gem_scroller` (which spawns `win_song`) under that slow
    motion;
  - only after the intro transition is started, one `gameframe` wait,
    the net sync (online only) and `destroy_loading_screen` does it
    set slow motion to `current_speedfactor`.
- So both `win_song` waits are almost frozen (x 0.001) in the frames
  between the clock reset and `setslomo current_speedfactor`. After
  that they follow the speed.

### What this gives, and what is still open

- Neither the waits nor E has an unscaled part. Song_Win_Delay is
  slow-motion time, so it cannot account for the 76.7 ms; this agrees
  with your finding that it would give too much.
- The one place the start differs from the rest of the song is the
  0.001 window. If the song clock moves through that window at the
  speed factor while the waits are frozen, then song_won lands
  L x (1 - speed) earlier in song time, L being the window's length.
  For 76.7 ms at 0.8, L = 383 ms (23 frames).
- UNKNOWN: what advances the song clock each frame. `IncrementSongTimer`
  has no script caller and no direct native caller. So whether the
  clock follows slow motion inside that window is not shown by code.
- Lab check: at speed 1.0 and 0.8, log song time and the slow-motion
  value per frame from the clock reset to `setslomo
  current_speedfactor`. Count the frames (L) and the song time that
  passes in them.

## Round 26 (song end at slow speed: pre-reset frames and the float rule)

The Round 25 "almost frozen window" explanation is withdrawn: the lab
sees no 0.001 frames on the song clock. This round replaces it.

### When `win_song` starts

- `start_gem_scroller` resets the song clock (`reset_song_time`)
  first. After it come the band and crowd set-up, `preload_song` (whose
  `waitforpreload_stream` loops wait one `gameframe` per try until the
  stream is ready), the score reset and the player set-up. Only then
  does it spawn `gem_scroller`. `gem_scroller` spawns `win_song`
  (`SpawnScriptLater`) as its last step.
- So `win_song` and its waits begin after the clock reset. The pre-reset
  frames (16 at 1.0, 12 at 0.8) are not counted by either wait.
- If they were counted, 0.8 would end later (12 x 0.8/60 = 0.16 s
  already paid against 16/60 = 0.2667 s), not earlier. The sign rules
  it out.

### E for the tape song

- `dreampolice` has no `_ENDOFSONG` marker.
- Expert guitar ends at 239551 ms; expert rhythm ends at 239757 ms;
  the co-op arrays are empty. So E = 239757 ms.
- With starttime -8000 ms: end_s = 247.757 s.

### The float rule that makes 0.8 earlier

- Both waits follow slow motion. Each frame the countdown loses the
  scaled delta, and the result is stored as a 32-bit float.
- The first tick that finds the remaining time smaller than the delta
  zeroes it; the next such tick ends the wait. So a wait takes
  (frames until the remainder is smaller than one delta) + 1 frames.
- At 1.0 the delta is f32(1/60) = 0.016666668.
  - End wait: 14867 frames. The real-number count is 247.757 x 60 =
    14865.42, so the float steps add nothing.
  - Song_Win_Delay: 121 frames.
  - Total 14988 frames = 247.8000 s of song time.
- At 0.8 the delta is f32(f32(1/60) x 0.8) = 0.013333335.
  - Above 128 s the float spacing is 1/65536 s. Each step then rounds
    to a loss of 0.013336182 s, 0.0000028 s more than the delta. So
    the countdown runs fast.
  - End wait: 18579 frames, 4 fewer than the real-number count (247.757
    x 60 / 0.8 = 18581.77, so 18583 frames).
  - Song_Win_Delay: 151 frames.
  - Total 18730 frames = 247.7333 s of song time.
- Result: `song_won` comes 66.7 ms earlier in song time at 0.8. This
  holds whether the 0.8 delta is formed in single or double precision.
  It also holds if one to five ticks at slow motion 0.001 come first:
  each such tick adds one frame at both speeds.
- 1.0 and 0.8 share the same arithmetic, so a port that keeps the
  countdown as a 32-bit float that loses f32(frame time x slow motion)
  each frame gets this shift on its own. No speed-specific rule is
  needed.

### Against the tape

- Tape `song_won`: 241.7833 s at 1.0 = 14987 frames after the reset;
  241.7067 s at 0.8 = 18728 frames after the reset.
- Model (wait armed on the reset frame): 14988 and 18730 frames. That
  is one frame later than the tape at 1.0 and two frames later at 0.8.
- A fixed frame offset (set-up frames between reset and arming, the
  frame the script resumes on) is the same at both speeds. With a -1
  frame offset, 1.0 matches exactly and 0.8 is one 0.8 frame
  (13.3 ms song time) late.
- So the float rule explains 66.7 ms of the 76.7 ms. The last frame at
  0.8 is UNKNOWN. It is not the pre-reset frames (wrong sign). Measured
  frame times that are not exactly 1/60 would change the float drift;
  whether the lab steps exactly f32(1/60) is UNKNOWN here.
- The "383 ms unscaled wait" fit is not needed: no unscaled wait exists
  on this path (Round 25), and the float drift gives the sign and most
  of the size.

## Notes round 27 (String vs WString equality; fail menu timing; cash screen after LEAVE)

### Q1. `=` between a String and a WString

- The script expressions use two equality operators: `=` and `!=`
  (`!=` is the negation of `=`). The `==` token is not supported by the
  expression evaluator ("Operator not supported"). No script on the disc
  uses it.
- `=` compares the two values by type pair:
  - String = String: byte-by-byte, case-sensitive, up to and including
    the terminator.
  - String = WString (String on the left): the WString is first
    converted to UTF-8 (at most 99 bytes plus the terminator). The bytes
    are then compared as String = String.
  - WString = String (WString on the left): each byte of the String
    becomes one 16-bit character (no UTF-8 decoding). The two wide
    strings are then compared character by character.
  - WString = WString: 16-bit characters, character by character.
  - Any other type paired with a String or WString: not equal.
- So a String and a WString with the same ASCII characters are equal, in
  either order. An empty String `''` equals an empty WString. Outside
  ASCII the two orders can disagree (UTF-8 on one side, byte widening
  on the other). A WString that needs more than 99 UTF-8 bytes is cut
  off with no terminator, so the result is undefined. No disc path
  reaches either case.
- The "no band named yet" test (`main_menu_get_any_band_names_exist`):
  - for each of the career band slots, it reads the slot's `name` tag
    and tests `not (name = <empty WString>)`. The first slot with a
    non-empty name returns `name_exists = 1`;
  - a slot that was never named has the default band tags' `name = ''`,
    which is an empty plain String. String '' = WString '' is equal, so
    that slot counts as unnamed;
  - so on a new save `name_exists = 0` and Career opens
    `career_enter_band_name_fs` (band name entry), not band choice.
- So the test is written against the empty WString (the literal). The
  value it is given is the empty String (the default tag).

### Q2. Quickplay fail menu: input and the Retry restart

Frame names: P = the frame the song-lost transition ends and the game
pauses (the last line whose song time moved). H = P + 1 (the tape's
first held line). L = the frame the Retry press is taken.

1. When the menu takes input
   - On frame P, the song-lost script pauses the game and starts the
     `fail_song` flow action at once. That action builds the whole fail
     menu in the same frame (no waits) and pauses again at its end.
   - Controller events for a frame are sent before that frame's scripts
     run. So frame P's presses find no menu. The first frame whose
     presses reach the menu is P + 1 = H, which is the tape's line H.
   - Menu events come from presses, not from held buttons. Each newly
     pressed button that has a mapping sends its event once (green / A
     = choose). A held green does not send choose again. So green held
     from before H counts only after a release and a new press.
   - This matches the tapes: Retry on the first new green press on or
     after H.
2. Focus and the strum
   - Items in quickplay: RETRY SONG, NEW SONG, QUIT. Career adds
     PRACTICE for a non-boss song. A boss song played with a guitar
     controller adds TUTORIAL. These extra items come second, after
     RETRY SONG.
   - Default focus: the first item, RETRY SONG. The list wraps, since
     the menu is built without `no_wrap`.
   - Up / down events come from the d-pad. Strum down is d-pad down, so
     it moves to the next item, and strum up to the previous one. With
     lefty flip on a guitar, up and down are swapped.
   - A direction sends its event on the first frame of the press. While
     it stays held, it repeats after an initial delay. The delay values
     are UNKNOWN; the tapes never hold a strum that long.
   - Each frame has one direction slot. If any mapped button (any fret:
     green A, red B, yellow Y, blue X, orange LB; also Back) is newly
     pressed on that frame, the first such button's event takes the
     slot and the direction event is lost.
   - The tapes: each strum between H and L (seed7 5181 and 14116,
     seed10 11648) comes with a new orange press, so its "down" is
     lost. seed10 11649 is the same strum still held, which does not
     repeat yet. seed7 1118 has green and strum together, so choose
     takes the slot. A strum alone on a frame between H and L would
     have moved the focus to NEW SONG. The tapes have no such frame.
3. What Retry runs (quickplay)
   - Retry's choose handler: stop the fail sounds, unpause, flow action
     `select_retry` (the fail menu is destroyed and the state becomes
     the play-song state), then the script `restart_song`.
   - `restart_song`:
     - shows the loading screen (restart mode). This makes 2 script
       random draws: one picks the tip source and one picks the tip;
     - starts the single-player session;
     - stops the crowd fail sound;
     - picks the transition: fast intro. In career, an encore song uses
       restart encore and a boss song restart boss. All three are
       3000 ms;
     - calls `restart_gem_scroller` with the same song, difficulties and
       start time.
   - `restart_gem_scroller`, in order:
     - pauses the game;
     - kills the song (`kill_gem_scroller`, restarting: rendering is not
       stopped). It waits 2 game frames before its last step;
     - starts the song exactly like a first start (`start_gem_scroller`);
     - simulates a Start press. With the game paused, this spawns the
       unpause script, which waits 1 game frame and then unpauses.
   - So the clock is set to (start time 0 - 3000) / 1000 = -3.000.
4. Frame by frame (line N's song time is read after frame N's scripts)
   - L: the handler runs. The game ends the frame paused. The kill's
     2-frame wait starts.
   - L + 1: still waiting. Song time held.
   - L + 2: the kill ends and the song start begins:
     - slow motion 0.001;
     - clock -3.000 (the set-back);
     - then band, crowd and song set-up;
     - then the stream preload, which polls once per game frame until
       each audio stream is ready.
   - Once the streams are ready, the per-player set-up runs `crowd_reset`:
     - it sets the crowd values to 1.0;
     - it changes the crowd loop sound, which waits 1 game frame;
     - then it sets the player's meter to 1.
   - Then the intro transition starts, 1 game frame is waited, the
     loading screen is destroyed, and slow motion goes back to the speed
     factor (frame S).
   - On S the unpause script starts. It unpauses on S + 1, after that
     frame's timer step. S + 2 is the first moving line.
   - The delta on line N is the one computed at the end of frame N - 1:
     - L + 2 shows 1/60;
     - L + 3 to S show 0.001 x 1/60;
     - S + 1 shows 1/60 again.
   - The tapes give S = L + 6:
     - 4 slow-motion deltas;
     - lines L + 2 to L + 7 at -3.000 (6 lines);
     - L + 8 moving.
   - The code gives S = L + 2 + p + 2, where p = stream-preload polls.
     So p = 2 in the lab.
   - Why 2 lines before the set-back: the kill's 2-game-frame wait.
   - Why 6 lines at -3.000: the reset frame, then p + 2 frames to the
     slow-motion reset, then 1 frame for the unpause.
   - Why 4 slow-motion deltas: S - (L + 2) = p + 2.
   - Meter: the code sets the player meter on frame L + 2 + p + 1 =
     L + 5. The tapes show 1 from L + 4. UNKNOWN which of these holds:
     - the meter column follows the crowd value set at the start of
       `crowd_reset` (L + 4, before the 1-frame sound wait);
     - or p is 1 and one more 1-frame wait comes after the meter, which
       I did not find in the scripts.
     Lab: log the crowd value and player 1's meter per frame over L to
     L + 8.
   - Speed 0.8: every wait on this path counts game frames. The slow
     motion goes back to 0.8 instead of 1.0. So the frame counts are the
     same, and the first moving step is the 0.8 delta.
   - 30 fps:
     - the game-frame waits give the same counts;
     - p is a poll count against real loading time, so at 30 fps it may
       be smaller (each frame lasts twice as long). UNKNOWN; lab.
     - The 2 frames before the set-back and the 1 unpause frame do not
       depend on speed or frame rate.
5. Reload
   - The venue is not reloaded: no level or zone load on this path.
   - The song pak is not reloaded, because it is already the current
     song's pak.
   - Reloaded: the audio streams (preloaded again, p polls) and the
     band, crowd models, camera cuts, highway and HUD. All of these are
     re-created inside the frames above.
   - In the lab, the press-to-moving time is 8 frames: L + 8 is the first
     moving line.

### Career: no cash screen after LEAVE

- On the won song that leads to the encore, `Progression_SongWon` runs
  first. It pays the cash (the band's `cash` tag, 300 in the walk) and
  adds the same amount to the "new cash" counter.
- The pre-encore transition then opens the encore confirmation screen.
  That screen shows the new cash as its money text and sets the counter
  to 0. The Aerosmith confirmation screen does the same.
- LEAVE (only while the encore is ready) sends `quit`. The song is
  killed and the results (newspaper) open.
- Continue on the results runs `career_find_newspaper_successor`. In
  order, it picks:
  1. the online menu, in a network game;
  2. the unlock screen, if a guitar was unlocked;
  3. the cash screen, only if the new-cash counter is not 0;
  4. otherwise autosave (`autosave` option 1) or the setlist.
- After LEAVE the counter is already 0. So the original also skips the
  cash screen: the results go to autosave or the setlist. The cash was
  paid once and shown on the encore screen.
- The counter is also cleared by:
  - the cash screen itself (it shows and clears it);
  - Quit from the career fail menu;
  - the debug unlock scripts.

## Notes round 28 (stick dead zone; slow-speed replays; broken-string repair delay)

### 1. Whammy byte: a dead zone of 50 steps on every stick axis

Tapes `dreampolice_expert_whammy-byte` and `dreampolice_rhythm_expert_whammy-byte`
(_1 and _2): no star power is gained from any of the small swings. Our
replay gains 0.127128139 on line 1151 (rhythm: line 1360).

- After the pad poll (Round 24 (a): byte = (raw + 32767) / 256,
  truncated), the per-controller update copies the four stick bytes
  (right X, right Y, left X, left Y) into the analog record that
  `GuitarGetAnalogueInfo` reads. For the lab's controller it then applies
  a dead zone to each of the four bytes separately:
  - if |byte - 128| < 51, the byte becomes 128.
- So v = byte - 128 is 0 for every v from -50 to 50. The G-17 follow-up
  scaling then gives `rightx` = 0 there. The full rule is:
  - |v| <= 50: `rightx` = 0;
  - v > 50: `rightx` = float32((v - 50) x 0.012987013);
  - v < -50: `rightx` = float32((v + 50) x 0.012987013) (-128 as -127).
  `rightx` never takes the opposite sign. The values from 1/77 up to
  1.0 are unchanged.
- Raw values from about -12,800 to +12,800 therefore read as `rightx` 0,
  so px = 0.76 / 1.76 = 0.4318 at the default rest. This includes the
  lab's bar at rest (raw 0). The old reading was v = -1, `rightx`
  0.636364, px 0.7934.
- Which controllers it covers: the dead zone is on the path for pad types
  7 and 8. The pad type comes from the XInput subtype:
  - subtype 7 (guitar alternate, the lab's) is type 8;
  - subtype 1 (gamepad), subtype 5 and every subtype outside 2..7 are
    type 7.
  - Subtypes 3 and 4 take another path (type 5) with no dead zone.
  - Subtype 2 maps to a value with no handler. Subtype 6 maps to a type
    whose poll is skipped.
- The same step keeps a second copy of the four bytes, used only for the
  stick lengths (`leftlength`, `rightlength`). In that copy, a stick's X
  and Y are both set to 128 only when both are within 50. Star power from
  the whammy uses `rightx`, not this copy (pad branch only).
- Against the tapes, D = 0 (no dead zone) against the 50-step dead zone,
  counting only frames where the 5-frame hold would differ and star power
  is below 100:
  - whammy-byte guitar: 68 such frames. The tape agrees with the dead zone
    on all 68 and with D = 0 on none.
  - whammy-byte rhythm: the same, 68 of 68.
  - whammy-patterns: 4 frames, all with the dead zone.
  - whammy and qp2p whammy: no frames where the two differ.
- The checks in Round 24 (a) are unchanged. Raw -26624 (v -105) and
  -24576 (v -97) are outside the dead zone. The rest at raw 0 now reads
  px 0.4318 instead of 0.7934. A change from raw 0 to -32768 still arms.
- Other readers of the same bytes get the dead zone too:
  - the battle Whammy attack repair loop. On a guitar, len = (`rightx` +
    1) / 2, so the bar reads as pushed (len >= 0.5) whenever `rightx` >=
    0, including the whole dead zone;
  - the tilt read of right Y (star power deploy). A tilt byte within 50
    of the centre reads 0.

### 2. and 3. Slow speeds 0.6666667 and 0.5: no new game rule

Tapes `dreampolice_expert_bot-slower` (speed 0.6666667, delta
0.0111111123) and `dreampolice_expert_bot-slowest` (speed 0.5, delta
0.00833333377). Our replay pays a sustain unit one frame early at 0.6667
(line 7987: 69311 against 69303) and one frame late at 0.5 (line 1710:
718 against 720).

- The original follows Round 24 (e) at both speeds. The sustain clock and
  the beat clock are song ms + 116 x speed - 66:
  - +11.333 ms at 0.6666667;
  - -8 ms at 0.5.
- Check: I simulated the Round 24 (e) accumulator from the tape's own
  song times (float32 throughout, the 66 ms step gate, the beat chosen
  on the previous frame's clock). It matches the tape on every unit
  award of every sustain in all three slow tapes (0.8, 0.6666667 and
  0.5).
- Our differences come from the replay, not the engine. The replay sets
  the speed factor only for tape names that end in `-slow`. `-slower`
  and `-slowest` play at speed 1, so both clocks use +50 ms.
  - The clock offset alone cancels out (the accumulator takes
    differences).
  - The beat switch does not cancel. The beat changes from 436 to 437 ms
    (fret bar 6088) on a different frame, so a few steps use the wrong
    beat. The total moves by about 0.001 units per such step.
  - At 0.5 the tape's total at line 1710 is 21.0037, only 0.0037 above
    the award line, so the shift is enough to move the award.
  - With speed 1 the simulation gives exactly our two differences: the
    award on 1711 instead of 1710 (0.5), and on 7987 instead of 7988
    (0.6666667).
- Tapes rule to add (tapes.md): `-slower` = speed 0.6666667 and
  `-slowest` = speed 0.5, set the same way as `-slow` (0.8). Each delta
  is f32(f32(1/60) x speed). A replay can take the speed from the name or
  from delta x 60.
- Not checked here: the song end of these tapes (the Round 26 float
  rule) once the speed is set.

### 4. Battle: a broken string is mended one frame after the last press

Tape `dreampolice_battle-guitar-expert-guitar-expert_fire-steal` (_1 and
_2), line 3645: player 2's hammer-on (blue, note 127) is judged on 3646,
not 3645. Player 1 hits the same note on 3645.

- This is not the steal; the fire on line 3500 is `battle_steal` (cards
  only, Round 18). It is player 1's Broken String, fired on line 2000. The
  random string pick gives index 3 of the unbroken list, which is the
  blue string, and the expert repair count is 12.
- The repair loop of `battle_broken_string` runs once per game frame:
  - it reads the held pattern without the broken mask;
  - it counts one repair for each broken fret that went from up to down
    since the last frame (no strum needed);
  - when that fret's count reaches 0, it calls `repair_string`, then
    waits 1 game frame;
  - only after that wait does it clear the fret's bit in
    `broken_string_mask`, and only if no Whammy attack is active
    (`whammy_attack` < 1).
- So the fret stays dead for the rest of the frame of the last press. It
  counts again from the next frame. The loop is newer than the input
  step, so it runs before it: the mask is cleared before the next frame's
  judging.
- Tape: player 2's 12th blue press after line 2000 is on line 3645 (11 by
  3644). The mask clears on 3646 and the held blue hammer-on is judged on
  3646. That frame is still inside the note's window.
- Our engine clears the mask on the frame of the last press. The rule is:
  clear it one game frame later.
- UNKNOWN: whether the Whammy attack's own repair end (`whammy_attack`
  reaching 0) has the same one-frame delay. Its loop also ends with
  `Wait 1 gameframe`, but where the mask is cleared was not traced this
  round.

## Notes round 29 (slow-speed song end: the transition's time-0 scripts can run on the song-won frame)

Tapes `dreampolice_expert_bot-slow`, `-slower`, `-slowest` (_1 and _2):
star power goes to 0 on line 18728 (0.8), 22480 (0.6666667) and 29975
(0.5); our replay has it one line later. At 1.0 (14987) and 30 fps (7492)
we match.

### Result: the song-end waits are right; the reset frame is not fixed

- Our `song_won` frame is already the original's at every speed:
  14986 (1.0), 7491 (30 fps), 18728 (0.8), 22480 (0.6666667),
  29975 (0.5). The Round 26 float countdowns stay as they are.
- What differs is the star-power reset. It is not always "the frame after
  `song_won`". It is the first frame, counting the `song_won` frame
  itself, on which the song-won transition's clock reads 0 or more.

### The rule

- On the `song_won` frame the transition takes
  t0 = f32(f32(clock s) x 1000), as in the 8,000 ms rule
  (`gameplay-guitar.md` 8).
- On that same frame its script-table runner (started at once, in the
  same frame) reads time = f32(f32(clock s) x 1000 - t0) and starts each
  entry whose `time` <= that value.
  - The subtraction is done on the exact product, so on the start frame
    time is the rounding error of t0: positive, 0 or negative.
- Every entry of `Common_SongWon_Transition` has `time = 0`. One of them is
  `play_outro`, which sets `star_power_amount` to 0 for both players at
  once.
  - If time >= 0 on the `song_won` frame, star power is 0 on that frame.
  - If time < 0 (t0 rounded up), the runner waits 1 game frame. Star power
    is then 0 on the next frame, when time is about one frame of song ms.
- So the "next frame" seen at 1.0 is the rounding falling below 0 there.
  It is not a fixed one-frame delay.

### Numbers (clock = -8 + the f32 deltas summed in double, as on the tapes)

| speed | `song_won` | clock (s) | t0 (ms) | time on that frame (ms) | star power 0 | tape |
|---|---|---|---|---|---|---|
| 1.0 | 14986 | 241.783346361 | 241783.34375 | -0.0033 | 14987 | 14987 |
| 30 fps | 7491 | 241.733346358 | 241733.359375 | -0.0067 | 7492 | 7492 |
| 0.8 | 18728 | 241.720023490 | 241720.015625 | +0.00085 | 18728 | 18728 |
| 0.6666667 | 22480 | 241.788915874 | 241788.90625 | +0.0037 | 22480 | 22480 |
| 0.5 | 29975 | 241.800013028 | 241800.015625 | +0.0027 | 29975 | 29975 |

### Checks

- An independent check on the `song_won` frame is the 8,000 ms pause (the
  last line on which the song time still moves):
  - 0.6666667: last moving line 23200. `song_won` on 22480 gives 23200;
    `song_won` on 22479 would give 23199. So `song_won` is 22480, one
    frame later than "star power line - 1".
  - 0.8 (19328) and 0.5 (30935) agree with both candidates; the star
    power line then decides.
- All 82 tapes whose star power drops to 0 at the song end fit the rule
  (star power line = `song_won` if time >= 0 on that frame, else
  `song_won` + 1), with `song_won` taken from the 8,000 ms pause. That includes every 1.0 dreampolice and movinout tape
  (movinout: `song_won` 18723, time < 0, star power 0 on 18724) and both
  30 fps tapes.
- One rule for every speed, with no speed-specific branch. The speed only
  changes which clock value the `song_won` frame lands on.
- Ruled out as the cause:
  - the wait countdowns (`Wait` tick: subtract while delta <= remaining,
    end on the next tick that finds less);
  - the 0.001 start window: no extra wait time at any speed fits
    1.0, 0.8, 0.6666667 and 0.5 together;
  - `KillMovie`: it always holds the script one frame;
  - `practicemode_init` / `end_practice_song_slomo`: training mode only.

### What our engine must do

- On the frame that broadcasts `song_won`, after taking t0, compute
  time = fma(f32(clock s), 1000, -t0) as on the later frames. If
  0 <= time, clear star power on that frame; otherwise clear it on the
  next frame (as now).
- The same runner starts `Common_SongLost_Transition` (its `play_outro`
  is also at time 0, F1). So the fail frame's star power reset follows the
  same test. Not checked on the fail tapes this round.

## Notes round 30 (boss battle: the boss's fire, picks, bot input, the KO end)

Answers OPEN_QUESTIONS Q3, from the scripts (`guitar_boss.qb`,
`GuitarEvent_SongFailed_Spawned`, the battle attack scripts) and the
natives. Tapes: `bossjoe_boss-guitar-expert_bot` _1 and _2. Player 1 is
the human side, player 2 the boss.

### 1. When the boss fires

- The boss has no fire input of its own. Player 2's star-power check (the
  per-frame `check_for_star_power` script, the same one that reads a
  player's select button and tilt) applies a boss rule instead, using one
  global counter, `boss_powerup_delay`:
  - boss holds 0 cards: counter = 100, no fire;
  - boss holds 1 card: if the counter is not 0, counter - 1 and no fire;
    if it is 0, fire;
  - boss holds 2 cards: fire;
  - 3 or more: the boss rule sets nothing; what the rest of the check
    decides for the boss's controller is `UNKNOWN` (2 cards fire at once,
    so 3 is only reachable with two awards on one frame);
  - tutorial mode: never fires.
- It counts frames (one step per frame), not song time. The counter is
  not reset while the boss holds at least one card.
- A fire runs `bossbattle_trigger_on`: the newest card is removed and its
  attack script starts at once on player 1 (it runs up to its first
  wait in the same frame; Whammy and Broken String set player 1's
  `broken_string_mask` before waiting).
- After a fire the check does nothing more that frame. It checks again on
  the next frame.
- Frame order (Round 6: spawned scripts run newest first):
  - player 2's star-power check is newer than player 2's input step, and
    both are newer than player 1's input step. Per frame: player 2's
    check, player 2's input step, ..., player 1's input step.
  - The boss's card is given inside player 2's input step (the hit of the
    phrase's last note runs `bossbattle_ready` at once). The check runs
    earlier in the frame, so it first sees the card on the next frame.
  - The fire runs before player 1's input step, so player 1's judge on
    the fire frame already sees the attack.
- Result: card given on frame A (the boss's hit). The check sees 1 card
  from A + 1 (counter 99), reaches 0 on A + 100, and fires on A + 101,
  before player 1's input step of A + 101.
  - A second card given on frame Y while one is held fires on Y + 1
    (the newest, the second card). The first then fires when the running
    counter reaches 0.
- Tape: the boss's Whammy card is given on line 1453 and fired on line
  1554, before player 1's input step. Player 1's tap judged on 1554 is a
  miss (Whammy: every fret dead). That is the tape's "before 1554": an
  engine that applies fires after both input steps must apply this one
  on 1553 (A + 100), not on 1552.

### 2. The boss's hit model

- Its input is set by the 'boss' gem iterator (`check_buttons_boss` ->
  `CheckButtonsBoss`), a spawned script older than player 2's input
  step, so it runs after it in the frame. It writes three globals:
  `boss_pattern`, `boss_strum`, the hold time.
- At the start of the next frame, after the song clock step and before
  the scripts, the per-frame update copies `boss_pattern` and
  `boss_strum` into the boss's controller and clears `boss_strum`. The
  boss's input step then judges it.
- So the boss is judged one frame after its checker sets the input, as
  the autoplay (`gameplay-guitar.md` 2). The tape fits this on every
  line (`judged_hit_calls` with the boss's hits).
- Per note, when the note reaches the early edge (check_time_early x 1000
  + input_offset):
  - pattern = the frets whose response-array entry is > 0;
  - HOPO note and `boss_hammer_count` < `boss_hammer_try_strum` (4):
    count + 1, no strum (tapped);
  - otherwise: strum, count = 0;
  - no strum at all if any of the note's five entries is -2. Which step
    writes -2 (probably the forced misses of `ApplyBossBattleGemMisses`):
    `UNKNOWN`.
- Hold: hold time = 1.0 s, or (the note's longest sustain in ms) x 0.001
  + 1.0 s when that length is > 60 ms. After the scripts of each
  unpaused frame (`CheckBossCutoff`, post-callback) it loses the frame's
  song step (`current_deltatime`); on the frame it reaches 0 or less,
  `boss_pattern` = 0, so the frets are released from the next frame's
  copy. A new note restarts it.
- Repairs (only when the victim is the boss, player 2; song time from
  `GetSongTimeMs`, the boss's tables at `current_difficulty`):
  - Whammy: each frame of the whammy loop, the bar counts as pushed (len
    0.5) when time - `boss_lastwhammytime` > `WhammySpeed`, and then
    `boss_lastwhammytime` = time; otherwise released (len 0). A push after
    a released frame is one repair step. The boss's controller is not
    used. Joe: 1125 / 875 / 550 / 375 ms (easy..expert).
  - Broken String, only while no Whammy is active (`whammy_attack` < 1):
    when time - `boss_lastbrokenstringtime` > `BrokenStringSpeed`,
    `boss_pattern` = the broken mask (every broken fret pressed) and the
    time is kept; otherwise `boss_pattern` = 0 on that frame. The press
    reaches the controller on the next frame, as above. Joe: 1175 / 900 /
    670 / 425 ms.
  - Both tests are strict (>), both timers start at 0 at song start.

### 3. The attack picks

- In a boss battle every star-phrase pick is `bossbattle_select`. Both
  players draw one, each when its own phrase gem is made with
  `battlemode_creation_selection` = -1 (the same native as battle).
- `bossbattle_select`, for the player drawing:
  - only attacks in `current_boss.PowerUps` count (Joe: Lightning,
    DifficultyUp, DoubleNotes, BrokenString, WhammyAttack);
  - DifficultyUp is skipped when the other player is on expert;
  - weight = `weight_low` if the attack is the drawer's
    `last_selected_attack` or its newest held card, else `weight`. There
    is no `weight_losing` and no meter test;
  - one draw in [0, total - 1], walked in list order as in battle.
- With player 1 on expert, the boss's first pick: Lightning 0-9,
  DoubleNotes 10-19, BrokenString 20-29, WhammyAttack 30-39 (total 40).
- The tape's picks:
  - 31 (line 1225): the boss's. It is WhammyAttack, the card fired on
    1554. It needs a total of at least 32, so it is the boss's first pick.
  - 15 (line 1051): player 1's. Had it been the boss's (DoubleNotes,
    then `weight_low` 0), the boss's total would be 30 and 31 could not
    be drawn.
  - 23 (line 1555): the value fits both players. Player 1's by the gem
    order of the replay, which matches to line 2040.

### 4. Hit counters

- `judged_hit_calls` and `hit_note_events` count calls of the two
  game-wide hit natives (the judged hit and `GuitarEvent_HitNotes`). The
  boss's input step uses the same natives, so on a boss tape they
  include the boss's hits. Confirmed.

### 5. The end when player 1's meter reaches 0 (KO)

- It is the song-fail event, as in one-player play (a boss battle is not
  `p2_battle`, so it is not turned into a battle win). It runs
  `GuitarEvent_SongFailed_Spawned`, with its boss branch.
- On the KO frame F: the game pauses (`pausegame`; the clock stopped on
  F was already stepped). Boss branch, same frame:
  - the start button binding is removed;
  - the movie `Player2_wins` is preloaded (no wait);
  - "<boss name> Rocks!" is set up, and the you-rock movie script is
    spawned;
  - `Wait 0.2 Seconds` (it follows slow motion, not `ignoreslomo`).
- The wait loses the game frame step on every frame, paused or not. At
  1/60 s it ends on F + 12 (the start frame counts, Round 26 countdown).
  At 1/30 s it would be F + 6. It depends on the frame time only:
  nothing loaded is waited on.
- On F + 12: the highway is removed (spawned), then the exploding text,
  `UnPauseGame`, the fail sounds, and `Transition_Play songlost`, the
  same 8,000 ms transition as a one-player fail.
- So the clock holds on F + 1 .. F + 12, steps on F + 13 .. F + 492 (480
  frames) and holds from F + 493. Tape: F = 2040, held 2041-2052, steps
  2053-2532, held from 2533.
- A one-player fail has no `Wait` between the pause and the unpause, so
  its clock steps from F + 1 (G-28).
- Outside a boss battle the fail also turns off the highway prepass and
  the background viewport. In a boss battle it does not.

### What our engine must do

- Boss fire: keep the counter rule (100 frames, 2 cards at once), and
  apply the attack before player 1's input step of the fire frame. With
  fires applied after both input steps, that is the frame before
  (`bossjoe`: 1553).
- Boss repairs: strict `>` against `WhammySpeed` / `BrokenStringSpeed`.
- Boss KO: pause on F, unpause on F + 12 at 1/60 s (the 0.2 s countdown),
  then the 8,000 ms song-lost steps.
