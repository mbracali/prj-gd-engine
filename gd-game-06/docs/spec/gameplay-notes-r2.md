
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

### R3-0. The per-frame guitar input step (shared by G-16, G-09, G-08, G-07)

Kept per player: a 16-entry history of (held fret pattern, song time),
newest first; a pending-strum timer P (ms); a tap timer H (ms); the
pattern of the last hit note (LH); the pattern of the last tapped note
(LT); last frame's held frets. Each frame, in this order:

1. P and H each lose `current_deltatime` x 1000.
2. Late miss: if the note at the position is earlier than the miss edge
   (A2), it gets `missed_note` (with `bum_note` set when a strum happened
   since the last judged note), LH = 0; if P >= 0, `unnecessary_note`
   too; P = -1; the position moves one note. At most one late miss per
   frame.
3. The held frets (broken strings removed) are pushed into the history
   with the song time (seconds, float32).
4. Strum frame (guitar: the strum bar; pad: see R3-3):
   - candidates = every distinct non-zero pattern in the history whose
     time is >= now - `form_before_strumming`, except LT while H >= 0;
   - guitar only: if P >= 0 (an earlier strum still pending), the note at
     the position gets `missed_note` with `bum_note` (it is not moved past
     and can still be hit);
   - if H < 0: P = `strum_before_forming` x 1000 (34 ms).
5. No strum, P >= 0: candidates = every distinct non-zero pattern in the
   history since the strum (time >= now - (34 ms - P)). Tap candidate: if
   LH != 0 and the held frets changed this frame, the highest held fret
   alone (lower frets dropped), if it differs from LH.
6. If there is any candidate (or a strum), walk the notes from the
   position while note time <= now_e:
   - single note: hit if a strum candidate, reduced to its highest fret,
     equals the note's fret (guitar: all candidates; pad: the newest
     only). Tap: only the first note of the walk, only if it is flagged
     hammer-on (G-06), its time <= the tap early edge and > the tap late
     edge (G-07), and the tap candidate equals the note's fret;
   - chord: hit if a strum candidate equals the chord pattern exactly;
     chords are never tapped;
   - no match: go to the next note.
   On a hit: notes passed over in the walk get `missed_note` with
   `silent_miss`; the note is hit; P = -1; LH = the note's pattern; the
   history is cleared; if it was a tap: LT = the pattern, H = time left to
   that note's own miss edge, capped at the time until the next note
   reaches now_e. At most one hit per frame.
7. Strum frame and the position's note is later than now_e (no note in
   reach): `unnecessary_note`, P = -1, LH = 0, unless H >= 0 and the held
   frets include LT (that strum is ignored).

### G-16. Which inputs raise `unnecessary_note`

- A strum with no note in reach (step 7), except a strum inside the tap
  window (H >= 0) while holding the tapped fret.
- A note passing its miss edge while a strum is pending (step 2): that
  frame gives `missed_note` and `unnecessary_note`.
- Nothing else in normal play. A wrong-fret strum with a note in reach
  only arms P. If nothing matches within 34 ms, P just runs out: no
  event, no streak reset.
- Separate rule (guitar controller only, `disallow_tolerance_strums`): a
  second strum while P >= 0 gives `missed_note` (`bum_note`) on the
  position's note, without moving past it.
- The same rules cover bass (B-04).
- Tapes: `dreampolice_expert_wrong-extra_1/_2` (check). New lab tapes for
  cases not covered: a wrong-fret strum on a note with no later strum
  (expect no reset); two strums 1 frame apart with wrong frets (expect a
  miss on the guitar controller).

### G-06. HOPO decision

Set when the note is built (before it scrolls in):

- natural = the note is a single fret, its pattern differs from the
  previously built note's pattern, and float32(float32(t) - float32(t
  previous)) <= the tolerance (G-05). The compare is `<=`.
- flag = natural XOR (mask bit 0x20 and length non-zero).
- While the battle attack `double_notes` is on (not -1), every new note
  gets flag 0.
- The flag only matters for single notes: chords are never tapped
  (R3-0 step 6), even when flagged.
- Our engine's rule matches.
- Tape: `movinout_expert_hopo-rules_1/_2`. A gap equal to the tolerance
  would pin `<=`; no lab tape has one.

### G-10. Mask bit 0x20

- In the note build, bit 0x20 is used only as the XOR in G-06. That
  covers both cases: forced strum where the natural rule says hammer-on,
  and forced hammer-on (single notes) where it says no.
- Other readers of the bit in the rest of the code were not searched
  exhaustively: UNKNOWN.
- Tape: `movinout_expert_hopo-rules_1/_2`. A bit-0x20 single note with a
  long gap, played unstrummed, would confirm the forced hammer-on.

### G-09. Chord rules

- Strummed chord: exact pattern. Every chord fret is required and no
  other fret may be held, in some history sample inside the strum window
  (25 ms before to 34 ms after the strum).
- Single note: only the highest held fret is compared; lower extra frets
  are allowed.
- Pad (non-guitar controller): a chord also needs all buttons released
  at some frame since the last hit.
- Tapes: `dreampolice_expert_wrong-extra_1/_2` (extra frets). New:
  "chord + extra higher fret, strummed" (expect no hit).

### G-08. Strum / fret tolerances

- `form_before_strumming` 0.025 s: frets held in any frame whose time is
  >= strum time - 0.025 s count. At 60 fps that is the strum frame and 1
  frame before; at 30 fps only the strum frame.
- `strum_before_forming` 0.034 s: P = 34 ms after the strum, minus the
  frame time at the start of each later frame, pending while >= 0. At
  60 fps that is frames +1 and +2 (34 - 16.667 = 17.333, then 0.667); at
  30 fps frame +1 only. Frets formed in those frames still hit.
- `ignore_strums_after_hammers` 0.05 s is read but its value is unused.
  The real window is H (step 6).
- `split_late_percent` 0.5 clamps both late windows to half the gap to
  the next note (A2, G-07).
- Tapes: `dreampolice_expert_early-limit_1/_2` and `late-limit_1/_2`.
  New: frets formed 1 / 2 / 3 frames after the strum (expect hit, hit,
  no hit at 60 fps).

### G-07. Tap window

- Tap early edge: note <= now_e - float32(float32(check_time_early -
  hammer_time_early) x 1000). That is now_e, the strum's early edge.
- Tap late edge: note > early edge - float32(float32(hammer_time_early +
  Lh) x 1000), where Lh = min(`hammer_time_late` 0.116, gap x 0.001 x
  0.5) and gap = next note - position note (ms). The compare is strict
  `>`.
- The late miss uses `check_time_late` 0.1, so the late miss (step 2)
  normally comes first. With a gap under 200 ms both are gap/2, and a
  note exactly on the edge is neither missed nor tappable on that frame.
- Only the position's note can be tapped. A tap also needs LH != 0 (no
  tap after a miss or an overstrum until a hit) and a fret change on that
  frame.
- Tape: `movinout_expert_hopo-rules_1/_2`. New: a tap 1 frame before the
  late miss.

### G-23. What resets the star phrase count

- `star_power_sequence` is set to 0 by:
  - a `missed_note` on a note carrying a star gem (late miss, the walk's
    silent miss, or the double-strum miss of G-16);
  - hitting a star note while star power is active (reset, then +1);
  - the song-start reset.
- `unnecessary_note` (overstrum) does not reset it. Our "an overstrum
  after a note of the phrase also loses it" is not in the code. It
  matches only when that overstrum also misses a star note (step 2 or the
  double strum).
- The +25 also needs star power not active (`star_power_used` 0) and
  count > `star_power_sequence_min`.
- In net play (`new_net_logic`), player 2's miss does not reset it.
- Tapes: `dreampolice_expert_wrong-extra_1/_2` and
  `dreampolice_expert_starpower_1/_2`. New: an overstrum with no note in
  reach in the middle of a phrase (expect the +25 kept).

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
