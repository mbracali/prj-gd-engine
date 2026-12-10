# gd06 spec: guitar gameplay

What the original does during play, measured in the lab with tapes
(`tapes.md`). Values that are only in MATCH.md are not repeated here.

## 1. Frame order: from controller to judge

Every game frame N runs these steps in this order (lab trace, every frame
of the traced ranges):

1. The frame time is measured and the frame step (`delta`) is set.
2. The controller is read: frets, strum, whammy and buttons as they are in
   frame N.
3. The song timer advances by `delta`. Its new value is the tape's
   `song_time` of line N.
4. The guitar input logic runs: it judges the controller state read in
   step 2 against the song time of step 3.
5. The rest of the frame (physics, then the end of the frame).

The song timer is a double-precision number of seconds. It advances only
by the frame delta, once per frame (the delta is the 32-bit float of 4.6
in `boot.md`: 0.0166666675 at 1/60 s), and nothing else moves it while the
song plays: no audio clock, no resynchronisation. Lab evidence: over the
15,648 lines of a dreampolice expert tape every `song_time` equals the
previous one + the 32-bit 1/60 (summed in double precision) to 9
decimals, while the run's wall time was 283 s for 257.8 s of song time.
At the lead-in the timer is set to -8.0 exactly and stays there while the
venue loads; the first frame after the hold gives -8.0 + delta
(-7.983333332, line 0 of every tape). The judge (step 4) runs exactly once
per frame, whatever the frame time: there is no fixed judging rate; with a
longer frame the timer just takes a larger step (capped at 4/60 s, `boot.md`
4.6).

Where the lead-in comes from and what ends the hold (song start script):

- The timer is set to (start time - transition time) / 1000 s, with the
  frame delta reset to 1/60 s. The start time is 0 ms unless the song
  starts part-way (practice sections). The transition time comes from the
  transition the song starts with (none counts as the fast intro): intro
  8000 ms (so -8.0 s), fast intro 3000, practice 5000, encore 5000,
  pre-encore 8000, boss 9000, pre-boss 8000, restart encore 3000, restart
  boss 3000, Aerosmith entrance 13000, DMC intro 8000, immediate 0. A
  venue-specific transition of the same type would win over these; the
  disc has none.
- In the same step the slow motion is set to 0.001. Then, in this order:
  the band, crowd, song, score, highway and per-player scripts are set up;
  the transition starts; 1 game frame is waited (a network game also
  waits for the other player); the loading screen is destroyed; the slow
  motion is set back to the practice speed (1.0 outside practice); the
  song proper is started.
- The tape shows the timer exactly at the lead-in until it moves: line 0
  of every tape is the lead-in + one 1/60 s delta, so nothing at all (not
  0.001 x delta) was added during the hold. Whether the step after the hold
  is the delta scaled by the slow motion / practice speed or the unscaled
  delta: `UNKNOWN` (every lab tape ran at speed 1.0; a practice-speed tape
  will settle it). The frame on which the first step happens, counted
  from the loading screen's removal: `UNKNOWN`.

Consequences, each seen on a tape:

- A strum read in frame N is judged in frame N, against line N's
  `song_time`. Evidence (dreampolice expert, controller input, strum
  pressed only in frame 687, first note at 3.473 s): line 686
  `notes_hit` 0; line 687 `song_time` 3.466667265, `strum` 1,
  `notes_hit` 1, `judged_hit_calls` 1.
- A fret change with no strum (a hammer-on or pull-off) read in frame N is
  judged in frame N, against line N's `song_time`. Evidence (same song,
  strums removed from every HOPO note): frets change from yellow to blue in
  frame 3648 with no strum; line 3647 `notes_hit` 126, line 3648
  `song_time` 52.816670 (note at 52.812 s), `notes_hit` 127. All 10 HOPO
  notes of the song were hit with no strum and the streak stayed unbroken
  (658 of 658).
- Whammy read in frame N acts in frame N: the star power gain on a star
  sustain starts on the first frame the whammy is in use. Evidence: whammy
  starts in frame 1144 during a held star sustain; line 1143 `star_power`
  0, line 1144 0.127128139, then +0.127128 per frame (3.3333 per beat at
  1/60 s per frame; MATCH G-19).

### Input during the lead-in, and when the highway appears

The controller is read on every frame from line 0 on (step 2), but before
song time 0 nothing it does is judged:

- A strum on a frame whose song time is below 0 does nothing: no meter
  loss, no streak or note change. From the first frame whose song time is
  above 0 (line 479 at 1/60 s, song time 0.000000417), a strum with no note
  in its window is a wrong strum: the meter loses 0.048 (MATCH G-25) on
  that frame. Evidence: `dreampolice_expert_lead-in` (a strum every 30
  lines from line 0; strums up to line 450, -0.483 s, change nothing; the
  strum on line 480, 0.017 s, costs 0.048, and so does every later one
  before the first note) and `dreampolice_expert_lead-in-edge` (a strum on
  every second line from 457 to 481: the strum on line 477, -0.0333 s,
  changes nothing; the strum on line 479 costs 0.048). Line 478 (-0.0167 s)
  was not strummed, so whether a strum at a song time just below 0 counts
  is `UNKNOWN`; the edge lies in (-0.0333, 0.000000417] s.
- Frets pressed or released with no strum, the whammy bar moved, and the
  star power button pressed during the lead-in change nothing on the tape
  (no note to judge, star power 0); the same holds between song time 0 and
  the first note (lead-in tape: no change on any of those frames).
- The first note (3.473 s) is played normally after this lead-in input:
  the rest of the lead-in tape matches the perfect tape on every compared
  key except the meter, which starts lower by the wrong strums.

When the highway and the HUD appear (disc data, the intro scripts; the
quickplay song starts with the intro or the fast intro, which share these
values): the highway starts rising on the first frames after the song
time passes -2.0 s (the intro's 2,000 ms move time is not used by the
rise). The rise is counted in game frames, not in time: the highway
starts 720 units below its place and each frame moves by speed x the
frame's unscaled delta, with the speed starting at -720 per second, then
multiplied each frame by a factor that starts at 1.0 and drops by 0.00044
per frame. At 60 frames per second it reaches its place on the 129th
frame (2.15 s after its first moving frame, so after song time 0); at 30 frames per second
on the 33rd frame (1.1 s). How many frames pass between the -2.0 s
check and the first moving frame: `UNKNOWN`. The fret buttons' ripple starts at -0.8 s (0.1 s per button); the HUD starts moving in at
-0.4 s and takes 0.2 s. The song title shows from -6.5 s (fast intro -6.7
s) for 3.0 s. A practice start uses -3.0 s for the highway, -1.8 s for the
ripple and -1.4 s for the HUD. So input starts to count (song time 0) while the highway is still finishing its rise, 129 frames long at 60 frames per second. Notes appear on the
highway the scroll time before they reach the strike line (MATCH G-31).

## 2. The game's autoplay is one frame later

In a `bot` tape (the title's own autoplay) the `buttons` / `strum` recorded
on line N are the autoplay's state at the end of frame N, and they are
judged on line N + 1 (dreampolice expert bot: strum on line 685, hit on line 686;
also 724 to 725 and 763 to 764). A replay of a `bot` tape feeds line N's
inputs into frame N + 1; a replay of a controller tape (any `<inputs>`
other than `bot`) feeds line N's inputs into frame N (`tapes.md` section 4).

## 3. Controller used in the lab

The lab plays as a guitar controller: frets green, red, yellow, blue,
orange on A, B, Y, X, left shoulder; strum on the d-pad (down); whammy on
the right stick X axis; star power on BACK. With the device subtype
"guitar" (6) the song stopped advancing after 28 frames (the cause:
`UNKNOWN`); with subtype "guitar alternate" (7) or "gamepad" (1) it plays.
All controller tapes use subtype 7, which the game handles as a guitar
(strum bar strums; no release needed between repeated patterns): the
`dreampolice_expert_perfect` input holds the same frets through 71 pairs
of repeated notes or chords, strums each, and hits all 658 notes. The pad
rules (a fret press is the strum; chords need a release) are not taped.

## 4. Sustain points while a sustain is held

Measured on dreampolice expert (`bot` tapes, controller tapes, and a lab
dump of the sustain state on every frame of a `bot` run: 50 sustains, 1,380
paying frames, 31 finishes, all consistent). Times in ms; "song time" is
the frame's song time after its advance (section 1).

Which notes are sustains: every note whose total (below) is not 0. On this
chart the shortest such note is 404 ms; notes of 53-54 ms (under half a
beat) have total 0 and pay nothing.

**Total (fixed per note, before play).** total = round-half-up(25 x the
number of beats the note spans), where the beats spanned are counted on the
fret-bar grid: the note's start and end positions, each a fret-bar index +
the fraction of the way to the next fret bar, subtracted. A tempo change
inside the note is therefore taken bar by bar. Checked: 159 of 159
sustains of dreampolice expert (for example the note at 4,126 ms, 653 ms
long, bars at 3,909 / 4,344 / 4,780: 0.50115 + 0.99771 = 1.49886 beats,
x 25 = 37.47, total 37; the note at 9,343 ms, 645 ms at 430 ms per beat:
37.5, total 38). floor(25 x length / beat) is wrong on 76 of those 159.

**At the strike** (the frame the note is hit) the sustain starts with:
points paid 0; accumulator 0.0 (a 32-bit float); start point = the strike
frame's song time x 1000 + 50 (a per-player value, 50 for player 1 on every
tape; what sets it: `UNKNOWN`); countdown = the note's chart length - S, where S = 0.25 x the song's
first fret-bar spacing (fret bar 1 - fret bar 0, in ms), the same S for
every sustain of the song whatever the tempo at the note: dreampolice S =
0.25 x 434 = 108.5 (159 of 159 sustains, beats at the notes 430 to 442),
movinout S = 0.25 x 736 = 184.0 (192 of 192 sustains, beats at the notes
372 to 774; its second spacing, 737, would give 184.25 and the mean
spacing 740.7 would give 185.2, both wrong). S from another song-level
value equal to the first spacing on both songs: not excluded (`UNKNOWN`
beyond these two).

**Each frame from the strike on** (the strike frame included) whose
previous frame's song time is at least note + 66 ms (the input offset of
MATCH G-04). For a note struck early or on time that is the frame after
the first frame at or past note + 66 ms; for a note struck later than
that it is the strike frame itself (159 of 159 sustains of the dreampolice bot dump: previous
frame at note + 66.009 ms or later always paid, at note + 65.670 ms or
earlier never; also line 10416 of the bot tape, at note + 82.676 ms, pays
because its previous frame is at note + 66.009 ms; a fixed "note + 82.7
ms" gate is wrong there). The exact offset within (65.670, 66.009] ms and
the precision of the comparison (32-bit or 64-bit): `UNKNOWN`, no frame
falls closer. On a frame where all the note's frets are held, in this order:

1. now = song time x 1000 + 50. If now is past the previous point, the
   accumulator gains 25 x (now - previous point) / beat. Beat is the
   player's current beat length: once per frame the game walks the fret
   bars up to its tempo clock (float32(previous frame's song time x 1000
   + 50); it moves to a bar when the clock is >= the bar time converted to
   float) and sets beat = next bar - that bar (integer ms). So beat is the
   spacing of the last fret bar at or before the previous frame's song
   time x 1000 + 50, wherever the previous point is. The previous point
   becomes now.
   - After a counting frame this equals the bar at the previous point.
     It differs when the previous point is older than the previous frame:
     kingofrock line 4732, the first counting frame after the strike, has
     its start point before the bar at 70,789 but the previous frame + 50
     past it, so beat is 608.
   - Checked with steps 1 to 3 against the score on every sustain frame:
     `dreampolice_expert_sustain-pct` 3,287 of 3,287 frames,
     `kingofrock_expert_sustain-pct` 4,523 of 4,523 (including the pays on
     4,733 and 4,736). The bar at the previous point is wrong on 47
     kingofrock frames; the bar at "now" is wrong on 11 / 10. A bar at
     (this frame's song time x 1000 + x) fits both tapes only for x from
     31.5 to 34.5 ms, which is the previous frame + 50 (33.33) and not
     116.
   - The tempo clock's offset is the early window x 1000 plus the gem
     offset; the hold check's is the early window x 1000 plus the input
     offset. Both are -66 here (`tapes.md` 1, options), so both leads are
     +50. With a calibrated lag the gem and input offsets can differ
     (`UNKNOWN`, not taped).
2. due = whole part of the accumulator - points paid. If due is 2 or more,
   it is paid (x the frame's multiplier) and added to points paid, unless
   points paid + due would exceed the total, in which case nothing is paid
   on that frame (not reached on these tapes).
3. The countdown loses the frame delta x 1000 (16.6667). When it reaches 0
   or less, the sustain finishes on that frame: total - points paid is paid
   (x the multiplier), whatever it is (1, 2 or 3 on the tapes), and the
   sustain ends.

The countdown starts going down on the first such frame, and the
accumulator too (on the strike frame "now" equals the start point, so
nothing accrues there). Example of a late strike (controller tape
`dreampolice_expert_early-limit`, lab dump of the same run): the note at
3,473 ms, 653 ms long, total 37, struck on line 697 (song time 3.633;
the previous line, 3.600, is past 3,539). On line 697 the start point is
3,683.33 and the countdown already drops to 527.83 (544.5 - 16.67). The
accumulator reaches 2.87 on line 700, which pays 2; then 2 every second
frame. The countdown reaches 0 or less on line 729 (33 frames after 697,
not after 700), which pays 37 - 28 = 9. Example of an early strike
(bot tape, the note at 3,473 ms, 653 ms long, total 37): struck on line
686 (song time 3.450000597, start point 3,500.0); lines 687-692 pay
nothing; line 693 (3,566.667 + 50 = 3,616.667): accumulator 6.6896, pays
6; then 2 every second frame; the countdown 544.5 (653 - 108.5) reaches 0 or less on
line 725 (32 frames after line 693), which pays 37 - 36 = 1; the next
chord is struck on the same line (+100): +101.

**One sustain at a time per player.** A player has one running sustain.
When a sustain note is struck while an earlier sustain is still running,
the earlier one goes on (accrues, pays, finishes or is released by its own
rules). The new note's sustain starts on the frame after the earlier one
ends, as if struck there: start point = that frame's song time x 1000 + 50,
accumulator 0, points paid 0, countdown = the new note's chart length - S
(not shortened by the wait). From then on it follows the rules above,
including the note + 66 ms condition for its first counting frame.
Evidence (same early-limit run): the chord at 4,126 ms (653 ms, total 37)
is struck on line 727 (+100). The first sustain finishes on line 729
(+9). The chord's sustain starts on line 730 (start point 4,233.33,
countdown 544.5), counts from line 732 (the previous line, 4.200, is past
4,192), and pays its first 2 on line 733. Only this case was measured; a
release of the earlier sustain while a later one waits is assumed to
behave the same way (`UNKNOWN`).

**Frame on which a sustain fret is released** (a fret of the note is no
longer held on the frame's controller state; for a `bot` tape that is the
state fed one frame late, section 2): steps 1 and 2 still run on that
frame (accrue, and pay if 2 or more are due), step 3 does not (the
countdown does not move and there is no finish payment, even when the
countdown would have reached 0 on that frame), and the sustain ends; it is
never paid up to its total. Whether the next note is struck on the same
frame makes no difference. Examples (bot tape): line 921, chord green+red,
input green only, countdown 8.83 left: accumulator 22.99 to 24.91, pays 2
(x2 = 4), no finish (paid 24 of 25), and the strike of the next note +100:
+104. Line 973: accumulator 37.44 with 36 paid, due 1, nothing paid (36 of
38), strike +100. Line 3124: countdown 0.83 left, due 1, nothing paid.
Full song: 159 sustains (countdown start 159 of 159), 94 finished by the
countdown, the others ended by a release.

**Rock meter gain of a released sustain.** A note with a sustain gains
the rock meter (MATCH G-24) when its sustain ends, not at the strike (a
note whose length is not over half the song's first fret-bar spacing has
no sustain and gains at the strike). In play the first spacing decides,
not the spacing at the note: kingofrock expert (first spacing 611 ms) has
three notes of 308 ms where the spacing is 616 to 617 ms; all three act as
sustains (released at 0.686, 0.695 and 0.706 of their length, each gains
on the release frame), while its notes of 300 to 305 ms gain at the
strike. The base score for the stars uses the same first-spacing test
(MATCH G-30: kingofrock expert base score 51,095 on the original, which
the first-spacing test gives and the at-note test, 51,058, does not). A sustain that runs to its finish
always gains. A sustain ended by a release (including the release acted
on at the first counting frame) gains on that frame by this rule (from the
code, research 2, and checked on the probe tapes):

- Start value = the note's chart length - S (the countdown at the
  strike), kept for the whole sustain. Each counting frame the countdown
  loses the frame delta x 1000 in one fused 32-bit multiply-subtract (one
  rounding); it finishes the sustain at <= 0.
- On the release frame: share = float32(countdown left / start value),
  then scaled = float32(share x 100.0).
- Threshold: 35.0 when the start value is < 750.0 (strict), else 10.0
  (the disc's short-note and normal minimum-hold percentages and its 750
  ms minimum-hold value, read at the strike). The disc's 1,100 ms whammy
  cutoff is not used.
- The meter gains (the note's normal hit gain) when scaled <= threshold
  (32-bit floats); otherwise there is no gain.

Checked: dreampolice expert (S 108.5) 159 of 159 releases (split at
chart length 858.5); kingofrock expert 157 of 157 sustains (its measured
split between 901 and 909 ms of chart length is the 750 ms start value);
completecontrol expert (S 88.5) 161 of 161 releases before its fail (an
837 ms note, start 748.5, gains at share 0.3320).

A fraction of the chart length does not fit both songs (dreampolice
splits at 0.6956 / 0.6983 of the length, kingofrock gains from 0.6786),
and neither does the time since the strike. Evidence:
`dreampolice_expert_sustain-pct` (159 sustains released at 50% to 95% of
their length; short: 77 gain, 72 none; long: 2 gain, 8 none, all as
above), `kingofrock_expert_sustain-pct` (short notes released near 0.70 of
their length, all at countdown fractions 0.14 to 0.30, all gain; the notes
of 886 to 2,029 ms released at 0.80 of their length), and the `bot` and
`sustain-dropped` tapes (bot releases with 0.8 to 9 ms of countdown left
gain; releases at half the length do not).

Cross-check (lab run on completecontrol expert, S = 88.5, up to its fail
at 76 s; the pair is not identical after the fail, so it is not
delivered): short notes gain at countdown fractions 0.332 to 0.342 and do
not from 0.354; notes of 1,007 ms and longer do not gain at 0.207 to
0.228. Both agree with the rule.

**Release before the first counting frame.** The frets are only looked at
on counting frames (from the strike on, whose previous frame is at least
note + 66 ms). A release on an earlier frame is not acted on there. The
first counting frame then acts as the release frame: steps 1 and 2 run,
accruing from the start point over every frame since the strike, step 3
does not, and the sustain ends. Evidence (`movinout_expert_hopo-rules`,
lab dump of the same run): orange at 8,110 ms, 729 ms long, struck on line
966 (start point 8,166.67, countdown 545). The frets are released from
line 969 (8.167 s), before 8,176. Lines 967-970 change nothing. Line 971
(previous line 8.183 s): accumulator 0 to 2.858 (8,250.0 - 8,166.67 at
the bar spacing), pays 2, countdown stays 545, and the sustain ends.

**Same frame as a strike.** When a sustain finishes on the frame where the
next note is struck, both are paid on that frame (20 of 31 finishes).
Which multiplier the sustain part uses when that strike changes the
multiplier: `UNKNOWN` (no frame of the full bot tape pays sustain points
on a strike that changes the multiplier; a controller tape built for it
will settle it).

Integers only: the score changes by whole multiples of the multiplier on
every paying frame, finishes included (162 of 162).

## 5. Hit window (expert, measured)

A strum (or a hammer-on fret change) judged on a frame with song time t
hits a note at time n when t - n is from -0.050 s to +0.166 s: the disc's
0.116 s early and 0.100 s late windows, both moved 0.066 s later by the
input offset. Measured edges (controller tapes, isolated notes): -49.998
ms hit, -50.998 ms missed; +165.669 ms hit, +166.669 ms missed. Both
edges count (the early test is "<=", the late miss test a strict "<"),
compared in the precision below; the kingofrock line 10220 is a frame
exactly on the late edge, and its note is not missed there. A note
nobody hits is counted missed on the first frame past n + 0.166 s.

**Precision of the two edges** (from the code, research 2; checked on
the tapes below). Each frame:

1. t = the song time rounded to a 32-bit float, in seconds.
2. now = float32(float32(t x 1000) + offset), where offset = the early
   window x 1000 + the input offset (+50 on the tapes, `tapes.md` 1).
3. Early edge: a note at n ms can be judged when n (as a 64-bit float)
   <= now. There is no other early term and the frame delta is not used.
4. Late window L (seconds) = 0.1 (float32), or float32((float32(next
   note) - float32(this note)) x 0.001 x 0.5) when that is smaller (note
   times are the chart's integer ms as floats).
5. E = float32(0.116 + L) (0.21599999 for L = 0.1); late edge =
   float32(now - E x 1000).
6. The note is missed when float32(n) < late edge (strict, 32-bit).

Check (kingofrock, note 162,184, next 162,492, L = 0.1): line 10220, t =
162.35000610, now 162,400.0, late edge 162,184.0, not missed (162,184 <
162,184.0 is false); line 10221, t = 162.36666870, late edge 162,200.67,
missed, as the tape counts. Early edge on `dreampolice_expert_bot-30fps`,
first note 3,473: line 341 (now 3,450.0) out; line 342 (now 3,483.33) in,
the press is recorded there and judged on line 343 (`notes_hit` 1), the
one-frame-late feed of section 2. The same rounding of the song time to
32-bit seconds feeds the sustain start point and "now" of section 4.

### 5.1 One frame of judging (from code, research 2; checked on tapes)

Disc values used: early window 0.116 s, late window 0.1 s, tap early
window 0.116 s, tap late window 0.116 s, late split 0.5, strum-before-
forming 0.034 s, form-before-strumming 0.025 s; a fourth value, 0.05 s
(ignore strums after hammer-ons), is on the disc but has no effect.
"now" and the edges are those of the precision chain above. The
"position" is the player's next unjudged note.

Each player keeps: the last 16 held-fret patterns with their song times
(newest first); a pending-strum time P (ms); a tap time H (ms); the
pattern of the last hit note (LH); the pattern of the last tapped note
(LT); last frame's held frets. Each frame, in this order:

1. P and H each lose the frame time x 1000.
2. Late miss: if the position's note is past the late edge, it is
   missed (a "bum note" miss when a strum came since the last judged
   note), LH = 0; if P >= 0 the frame also counts an overstrum; P = -1;
   the position moves one note. At most one late miss per frame.
3. The held frets (frets of broken strings removed in battle) are added
   to the history with the song time (32-bit seconds).
4. On a strum frame:
   - candidates = every distinct non-zero pattern of the history whose
     time is >= now - 0.025 s, except LT while H >= 0;
   - guitar controller only: if P >= 0 (an earlier strum still pending),
     the position's note is missed (bum note) but not moved past, and
     can still be hit;
   - if H < 0, P = 34 ms.
5. No strum and P >= 0: candidates = every distinct non-zero pattern of
   the history since the strum (time >= now - (34 ms - P)). Tap
   candidate: if LH is not 0 and the held frets changed this frame, the
   highest held fret alone, when it differs from LH.
6. If there is any candidate, the notes are walked from the position
   while the note time is <= now (early edge):
   - single note: hit when a strum candidate, reduced to its highest
     fret, is the note's fret (guitar controller: any candidate; pad: the
     newest only). A tap hits only the first note of the walk, only if
     it is a hammer-on (section 9), inside the tap window (section 9)
     and the tap candidate is the note's fret;
   - chord: hit when a strum candidate is exactly the chord's pattern;
     chords are never tapped;
   - no match: the next note is tried.
   On a hit, the notes passed over are missed silently, the note is hit,
   P = -1, LH = the note's pattern and the history is cleared. If it was
   a tap: LT = its pattern, H = the time left to that note's own late
   edge, capped at the time until the next note reaches the early edge.
   At most one hit per frame.
7. A strum frame whose position note is later than the early edge (no
   note in reach) counts an overstrum: P = -1, LH = 0. Exception: while
   H >= 0 and the held frets include LT, that strum is ignored.

What follows from it:

- Overstrums: a strum with no note in reach (step 7, minus the tap
  exception), and a note passing its late edge while a strum is pending
  (step 2: a miss and an overstrum on the same frame). Nothing else. A
  wrong-fret strum with a note in reach only sets P; if nothing matches
  within 34 ms, P runs out with no event and no streak reset. On the
  guitar controller a second strum while P >= 0 misses the position's
  note without moving past it. Bass is the same (`gameplay-bass.md`).
- Fret timing around a strum: frets held in any frame from 0.025 s
  before the strum count (60 fps: the strum frame and the one before; 30
  fps: the strum frame only). Frets formed while P >= 0 also count (60
  fps: the next two frames, as 34 - 16.667 = 17.333 then 0.667; 30 fps:
  the next frame only).
- Chords: a strummed chord needs exactly its frets, every chord fret
  held and no other, in one history sample of the strum window. A
  single note compares only the highest held fret, so lower extra frets
  are allowed. A pad (not a guitar controller) also needs all buttons
  released at some frame since the last hit before a chord.
- The late split (0.5) clamps both late windows to half the gap to the
  next note (precision chain step 4, and the tap window of section 9).

Tapes that check it: `dreampolice_expert_early-limit`, `late-limit` and
`wrong-extra` (_1/_2), `movinout_expert_hopo-rules` and `late-tap`
(_1/_2). Not taped yet: frets formed 1, 2 and 3 frames after a strum;
a chord with an extra higher fret, strummed; two wrong-fret strums one
frame apart.

## 6. Slow motion after a practice song

Practice plays the song at the chosen speed (`current_speedfactor`, set
with the slow-motion factor and the song pitch). It returns to 1.0 (speed
factor 1.0, slow motion 1.0, practice pitch 1.0, all three together) only
at these points:

- the `continue` action of the practice quit warning, of the "change
  section" quit warning and of the "new song" quit warning, and the
  `go_back` action of the practice section-select screen (each runs the
  practice end: speed back to 1.0, then the session is closed and the gem
  scroller removed);
- when the practice section menu is created;
- when the game shuts down for a sign-in change.

When the gem scroller starts (each song start) the slow motion is set to
0.001 while it sets up and then to
`current_speedfactor` (so a speed left below 1.0 also applies to the
next song loaded before one of the points above).

## 7. Star power from the whammy

Measured with controller tapes of dreampolice expert (lab whammy on the
right stick X axis, raw signed 16-bit value r, -32768 to 32767; 18 star
sustains with constant, single-jump, alternating and ramp patterns of
the bar; every gaining and non-gaining frame of the held part of each
sustain fits the rule below, and no rule with a different frame span
does).

- Bar position: p = r / 32768, then a dead zone: q = 0 when |p| < dz,
  else sign(p) x (|p| - dz) / (1 - dz). dz is between 4,224 and 8,064 raw
  units (0.129 to 0.246); the exact value: `UNKNOWN` (the commonly used
  right stick dead zone, 8,689, is outside this range).
- Whammying on frame N: |q(N) - q(N - 5)|, the change since 5 frames
  earlier, is more than T. T is between 0.234 and 0.301 (it depends on
  dz: for dz = 5,760 units any T from 0.2422 to 0.3008 fits); exact value
  `UNKNOWN`. Whether the span is 5 frames or a time (83.3 ms at the lab's
  fixed 1/60 s): `UNKNOWN`.
  Consequences seen on the tapes: holding the bar still gives nothing,
  whatever its position (20,000 held: gain only on the 5 frames after it
  was reached); one jump from 0 to -32,768 or from -32,768 to 32,767 gives
  exactly 5 frames of gain; jumps of 1,024, 2,048 or 4,096 and
  alternating swings of 1,500, 3,000 or 6,000 every frame give nothing; a
  ramp of 1,024 per frame gives nothing; a ramp of 2,048 per frame gains
  only once the 5-frame change passes T.
- Gain on a whammying frame: + 3.3333 x frame time / beat length, where
  the beat length is the player's beat length of section 4 step 1 (the
  spacing of the last fret bar at or before the previous frame's song time
  x 1000 + 50), not the spacing at the frame's own time (0.1271 at 437
  ms, 0.1283 at 433 ms, 0.1292 at 430 ms per frame), added on that frame.
  Evidence: `dreampolice_rhythm_expert_mixed` line 13435 (song time
  215,933.35 ms, bar 215,966 not yet reached) already gains 0.12712814
  (437 ms, the bar at the previous frame + 50 = 215,966.7); the bar at
  the frame's own time (438 ms) would give 0.12683791.
  Exact arithmetic, every step a 32-bit float: beat = (beat length in ms)
  / 1000.0; ratio = frame delta / beat; gain = K x ratio, with K the
  value stored on the disc, bits 0x405554C9 (3.33329987...): 1 ulp below the
  nearest float to 3.3333 (0x405554CA), so writing 3.3333f in code gives the
  wrong K (it yields 0x3E022DE2 at line 1144), and 10/3 is wrong too. Every
  division is an ordinary correctly rounded single-precision divide (with
  K = 0x405554C9 the plain IEEE steps give the tape's value);
  then star power = star power + gain. Check (dreampolice whammy tape,
  line 1144: beat 437 ms, delta 0.0166666675): beat 0.437, ratio
  0.038138825, gain 0.12712814, star power 0 -> 0.12712814 (bits
  0x3E022DE1). Doing the same in double precision gives 0.12712815, 1 ulp
  too high. Co-op uses K = 2.5 (`gameplay-bass.md` 2).
- Only while a sustain of a star phrase is held (the note struck, its
  frets held, not released: section 4), and not while star power is
  active, and only for a fixed time after the strike that does not follow
  the points. The gain runs on the frames after the strike frame while
  the frame deltas summed since the strike (this frame included) are below
  length - S, where S is the same 0.25 x first fret-bar spacing as the
  points countdown (section 4). At 1/60 s that is 32 frames for a 655 ms
  note on dreampolice (546.5 ms) and 19 frames for 429 ms (320.5 ms). After
  that the bar may still move and the sustain may still pay points: no
  more gain. It does not wait for the +66 ms gate. Fit by the replay on 6
  of 6 star sustains of the whammy tape (line 1176 is the first frame it
  decides). Not settled: the precision of the sum and `<` vs `<=` (no sum
  lands on the limit). The amount is capped at 100 (frames at 100 gain
  nothing). The gain counts at once: it is not held back until the phrase
  is completed (star power rose from 0 to 0.64 during the first phrase,
  before its +25 completion bonus).
- The game's autoplay (`bot` tapes) turns its whammy flag on during
  sustains but does not move a bar position, so it gains nothing from the
  whammy (dreampolice expert bot: star power 0 from line 1142, with the
  flag on, until the phrase bonus on line 1311).

## 8. Song end (song won)

- End time E (ms): if the song's section-marker list ends with the
  marker `_ENDOFSONG`, its time; otherwise the largest "last note time +
  its length" over the song's expert guitar and expert rhythm charts (and
  the expert co-op guitar and rhythm charts when the song uses co-op note
  tracks), and at least 2. The expert charts are used whatever the
  difficulty played. dreampolice: no `_ENDOFSONG` marker; expert guitar
  ends at 239,036 + 515 = 239,551, expert rhythm at 239,036 + 721 =
  239,757, so E = 239,757.
- The won sequence: 2 s (the song-win delay) after the song reaches E,
  the "song won" event, then the "song won" transition (8,000 ms), which
  sets star power to 0 for both players. Exact frames below.
- Timing of the won sequence (lab log of the script waits, natives and
  events on the dreampolice and movinout expert `bot` runs, every frame):
  1. Two frames before line 0, while the game is still paused for the song
     set-up, a wait of (E - lead-in start) / 1000 s starts: 247.757 s for
     dreampolice (E = 239,757, start -8,000), 310.019 s for movinout (E =
     302,019). The game is unpaused on the next frame (one frame before
     line 0).
  2. A wait in seconds (the length truncated to whole ms, `boot.md` 4.7)
     adds each frame's delta to its elapsed time as a 32-bit float (the
     rounding of each addition counts). The frame it starts on is included,
     except here: this wait's start frame (paused for the set-up) adds
     nothing (`boot.md` 4.7). The wait ends on the first
     frame where the elapsed time is at least the length. At 1/60 s per frame
     (delta 0.0166666675 as a 32-bit float) the sums cross 247.757 after
     14,867 deltas and 310.019 after 18,604. The long wait counts the frame
     before line 0 and lines 0 to N, so it ends on line N = 14865 for
     dreampolice and 18602 for movinout. A 2 s wait needs 121 deltas (120
     sum to just under 2). It is game time, not a frame count: at another
     frame rate it ends on the first frame whose summed deltas reach the
     length.
  3. On line N the song-end script stops the movie in texture slot 1 and
     goes on on the next frame (N + 1: 14866, 18603; kingofrock 19215,
     N = 19,214 from E = 312,222, no co-op charts, no `_ENDOFSONG`). There it preloads the
     win movie and starts the 2 s wait (the song-win delay), counting its
     own frame. That wait ends 120 frames later: line 14986 for
     dreampolice, 18723 for movinout.
  4. On that same frame (14986, 18723) the "song won" event is broadcast
     and its handler runs at once. It pauses and unpauses the game within
     the frame (the timer does not miss a step) and starts the "song won"
     transition, whose scripts are started for the next frame.
  5. Next frame (14987, 18724): the transition's scripts run. One of them
     sets star power to 0 for both players (with the star power effects,
     the highway and the note events killed).
  So the reset is exactly 1 frame after the frame on which the 2 s wait
  ends. A plain real-number sum of the deltas from line 0 puts movinout's
  end 1 frame early (line 18602 instead of 18603 for the 2 s wait start):
  the 32-bit float sum and the extra frame before line 0 are both needed.
- After the reset: the transition's own 8,000 ms timer (not a script
  wait) reads the song clock (the 64-bit seconds value advanced by each
  frame's delta). On the song-won frame it takes t0 = float32(float32(song
  clock) x 1000). Each later frame: time = float32(float32(song clock) x
  1000 - t0), one fused 32-bit multiply-add; it ends on the first frame
  where 8,000 <= time, and the game pauses on that frame. Because the
  clock is first rounded to 32-bit seconds, whether 480 summed deltas
  (8.0000004 s) reach 8,000 depends on where t0 falls (from the code,
  research 2; checked against the lab logs): dreampolice song won 14986,
  481 frames, pause 15467; movinout 18723, 481, 19204; kingofrock 19335,
  480, 19815. From the frame after the pause the song timer does not advance (delta 0 for the
  song timer) while scripts keep running (the log shows script prints,
  waits and spawned scripts on lines 15468 to 15470 and later). The tape's
  `delta` column still shows the frame time on those lines.
- On the reset frame (14987) nothing else in the tape changes: multiplier 4, streak
  658, meter, score 217,905 and notes stay as they were.
- Lines 15468 to 15647 (180 lines) keep the same song time and nothing
  else changes.

## 9. Hitting a hammer-on or pull-off with no strum (measured)

A note the game marks as a hammer-on (MATCH G-06) can be hit with no strum,
but only on a frame where the held frets change (a fret pressed or a fret
released) while the note is inside the hit window (section 5). On that
frame the note is hit when the highest held fret is the note's fret;
frets below it may also be held, a fret above it may not. Holding the
right frets with no change inside the window hits nothing: the note is
missed unless it is strummed.

Consequences:

- Fret pressed early: switching to the note's fret before the window and
  holding it, with no strum, misses the note.
- Anchoring: keeping the previous note's fret held and pressing a higher
  note fret on top hits the note on that frame.
- Lower note fret: keeping the previous fret held and pressing a lower
  note fret (so a higher fret is still held) misses the note.
- From a chord: after a chord, a single note on one of the chord's frets
  is not hit while the whole chord stays held; releasing the other frets
  inside the window (a pull-off) hits it on the frame of the release.

Evidence (movinout expert, controller tape, meter held full for the
research run, every other note strummed; hammer-on candidates are single
notes 150-200 ms after a hit note on a different fret):

| Input for the candidate note (no strum) | Hit on the change frame | Missed |
| --- | --- | --- |
| previous fret held, the note's fret alone on the note frame | 98 | 0 |
| previous fret held, a higher note fret added on the note frame | 45 | 0 |
| previous fret held, a lower note fret added on the note frame | 0 | 52 |
| note fret pressed 2 frames after the previous note, then held | 0 | 98 |
| chord held, the other frets released on the note frame | 5 | 0 |
| chord held through the note | 0 | 5 |

The game's autoplay tape (movinout expert, line 8677) shows the pull-off
case. The chord yellow + blue is hit on line 8666 and held. The next note
is blue at 136.655 s. Yellow is released in the input of line 8676, and the
note is hit on line 8677: the autoplay's inputs are judged one frame later
(section 2). Nothing is hit on lines 8667 to 8676, even though blue is held
throughout. On line 8676 the frets judged are still yellow + blue, and
the note is already inside the window there (song time 136.617 s, 38 ms
before the note).

Tap acceptance by time (same tape, every hammer-on candidate that the
input strums but whose fret goes down early with no strum): a fret change
42 to 49 ms before the note hits it in 88 of 89 cases (the one miss is
the case below); at about 50 ms, 3 of 5; 51 to 58 ms before, 0 of 59. This is the same early edge as a strum
(section 5).

After a strum that skips a note: when a strum hits a note and also passes
an earlier note that was not hit, that earlier note is counted missed on
the same frame. The next note then cannot be hit by a fret change: it has
to be strummed. Evidence (movinout expert, `hopo-rules` tapes and the lab
research run, the same input): the blue note at 75,744 ms is not played.
The strum on line 5029 hits the yellow note at 75,836 ms; the same line
counts the blue note missed (total notes +2, streak 1). On line 5032 the
frets go from yellow to red, 46 ms before the red note at 75,929 ms (a
hammer-on candidate, 93 ms after the yellow note). Nothing is hit; the
strum on line 5035 hits it. Elsewhere on the same tape the same yellow to
red change, in the window and after a clean hit, is hit 3 times of 3. Only
this one case was seen; how long the block lasts beyond the next note is
`UNKNOWN`.

`UNKNOWN`:

- whether a change of a fret that is neither the note's fret nor any fret
  above it counts as a change (for example a lower fret pressed or
  released while the note's fret stays held);
- whether a change outside the window that is followed by no change inside
  it is ever taken later.

### 9.1 Which notes are hammer-ons, and the tap window (from code, research 2)

A note is marked when it is built, before it scrolls in:

- natural = the note is a single fret, its pattern differs from the
  previously built note's pattern, and float32(float32(t) - float32(t
  previous)) <= the hammer-on tolerance (MATCH G-05), compared with `<=`.
- The mark = natural, flipped when the chart's note has bit 0x20 and a
  non-zero length. Bit 0x20 therefore forces a strum where the natural
  rule says hammer-on, and forces a hammer-on on a single note where it
  says no. No other use of bit 0x20 in building notes was found; other
  readers elsewhere were not searched exhaustively (`UNKNOWN`).
- While the battle attack Double Notes is on, every new note is unmarked.
- The mark only matters for single notes: chords are never tapped, even
  when marked.

The tap window (one frame, "now" and Lh in ms):

- Early edge: the note time is <= now. This is the strum's early edge
  (section 5), as measured above (42 to 49 ms before hits, 51 to 58 ms
  does not).
- Late edge: the note time is > now - float32(float32(0.116 + Lh) x
  1000), where Lh = min(0.116, gap x 0.001 x 0.5) and gap = the next
  note - the position's note (ms). The compare is strict.
- The late miss uses the 0.1 s late window, so it normally comes first:
  a tap after the note is bounded by the strum's late edge (lab,
  `movinout_expert_late-tap`: 53 late taps on hammer-on notes, +126.35 to
  +164.67 ms hit 32 of 32, +166.0 ms or later 0 of 21). With a gap under
  200 ms both late windows are gap / 2, and a note exactly on that edge
  is neither missed nor tappable on that frame.
- Only the position's note can be tapped. A tap also needs a last hit
  (LH not 0: no tap after a miss or an overstrum until the next hit) and
  a fret change on that frame (section 5.1 step 5). This is why a strum
  that skips a note blocks the next tap (above).

Not taped yet: a hammer-on gap exactly equal to the tolerance (pins
`<=`); a bit-0x20 single note with a long gap played unstrummed (forced
hammer-on).

## 10. Rock meter on a miss, and fail

From the game's code and the disc's values (research 2), checked against
the `none-fail`, `starpower` and `lead-in` tapes. The meter is a 32-bit
float, 1.0 at the song start. On a miss, in this order:

1. No change at all in these cases: player 2 in a network game of the new
   network logic; the no-fail cheat on (outside a network game, career,
   co-op and battle); the tutorial or training modes; the crowd debug,
   end credits or character debug camera modes. Then the grace (2), then:
   no change when the meter is already 0 or less (except in two-player
   career, co-op and two-player quickplay).
2. Low-meter grace, easy and medium only: no change while (song time in
   ms, as a float) < the grace time and the meter <= 0.5 (25.0 x 0.02).
   Grace time = song end time x 20% (easy) or 10% (medium), set at the
   song start for one-player quickplay and career (not in a boss battle or
   sudden death) and for co-op / two-player quickplay when both
   difficulties are easy (20%) or both are easy or medium (10%); 0
   otherwise.
3. Factor k from the meter before the miss: meter <= 0.6666 (float
   0.6665999889) gives the disc's 1.35, stored as the float with bits
   0x3FACCCCC (1.3499999046, one step below float32(1.35) = 0x3FACCCCD);
   meter >= 1.3333 gives 0.85 (float 0.8500000238); otherwise 1.0.
4. Loss L = the difficulty's miss loss (MATCH G-25; the battle values in
   battle; player 2 uses its own difficulty). Boss battle: player 1 uses
   the boss loss x k; the boss uses meter - (its loss per note x 0.02),
   no factor.
5. New meter = float32(float32(L x k) + meter).

Checked on tapes: all 18 misses of `dreampolice_expert_none-fail` (1.0
down to -0.0487998; k 1.0, then the red factor from the 8th miss, at
0.6640002; the 15th to 18th give the float bits 3e151834, 3da57a8c,
3c8312c0, bd47e258, as on the tape) and the green-zone miss of the
`starpower` tapes (2.0 to 1.9592, k 0.85) follow step 5 exactly, with L =
-0.048 as a float (-0.048000000417) and two separate roundings (a fused
multiply-add gives other values).

Fail: after the update the song fails when the new meter is <= 0 (a
meter of exactly 0 fails), unless the viewer-camera no-fail switch is on.
In two-player career, co-op and two-player quickplay the test is
float32((meter of player 1 + meter of player 2) x 0.5) <= 0. Battle has its
own rule (`UNKNOWN` here). After the fail the meter keeps its value and
the song timer runs 480 more frames (MATCH G-28).

## 11. Star power deploy (button and tilt)

Checked once per frame per player while deploying is possible:

- Star power must be 50.0 or more (not required in battle and boss
  battles).
- Controllers are of two kinds. Kind A (controller index 4 or more, or a
  controller of device type 8): tilt, or BACK. Kind B (every other
  controller): any of up, down, left, right or BACK. Which devices report
  type 8: `UNKNOWN`.
- A button deploys on the frame it is pressed. Lab: BACK held for one
  frame with star power at 50 deploys on that frame; presses while active
  do nothing (`starpower`, `starpower2` tapes).
- Tilt (kind A only): the tilt value is 0.0 unless the device has a tilt
  sensor, then it is the sensor reading. Each frame with the tilt value at
  the deploy level adds 1 to a counter; a frame above it resets the
  counter to 0. At 3 the star power deploys and the counter goes back to
  0. (Code reading of research 2 gave the level as "<= 16.0"; the
  measured rule below is the one to implement.)
- Tilt, measured (lab, 2026-12-10, controller 0 of subtype "guitar
  alternate" (7), so the lab's guitar is kind A). The tilt sensor is the
  right stick Y axis, a raw signed 16-bit value RY (-32768 to 32767):
  1. b1 = (32767 - RY) >> 8 (integer, 0 to 255; RY 32767 gives 0, RY
     -32768 gives 255).
  2. tilt = float32((b1 - 78) / 77) for b1 <= 77, clamped at -1.0 (b1 0
     and 1 both give -1.0); 0.0 for b1 78 to 178; float32((b1 - 178) /
     77) for b1 179 to 255 (b1 255 gives +1.0). Measured over every b1
     from 0 to 255 (for example b1 2 = -0.987012982, b1 77 =
     -0.012987013, b1 179 = 0.012987013). The game reads b1 as 128 for
     the whole 78 to 178 band (a dead zone); the tilt is 0.0 there
     either way.
  3. Deploy level: tilt = -1.0 (b1 0 or 1, RY >= 32256: the guitar neck
     up). Star power deploys on the 3rd consecutive frame at -1.0, on
     that frame (its line shows `star_power_active` 1); 2 frames do
     not deploy. -0.987 (b1 2) on 6 frames in a row and +1.0 (b1 255,
     the other direction) on 6 frames in a row do not deploy.
  Tapes (format 5, `tapes.md`), star power 50 from line 3035 on, guitar
  expert: `dreampolice_expert_tilt-2frames` (RY 32767 on lines 3100 and
  3101: no deploy), `dreampolice_expert_tilt-3frames` (RY 32767 on lines
  3100 to 3102: deploys on line 3102), `dreampolice_expert_tilt-near`
  (RY 32000 = -0.987 on 3050 to 3055 and RY -32768 = +1.0 on 3070 to
  3075: no deploy; RY 32256 = -1.0 on 3100 to 3102: deploys on 3102);
  bass expert: `dreampolice_rhythm_expert_tilt-3frames` (RY 32767 on
  lines 3000 to 3002, star power 50 from line 2800). The autoplay (bot)
  never reads the tilt.
- Which real devices report type 8, and the mapping for other devices:
  `UNKNOWN`.
- Drain step (from the code, research 2; MATCH G-22): from the second
  frame after the deploy, each frame computes in 32-bit floats, left to
  right: a = float32(rate x 1000.0); b = float32(frame delta /
  float32(measure)); drain = float32(a x b); star power =
  float32(star power - drain). At <= 0 it is set to 0 and star power
  ends. Rate 12.5 per measure (co-op below: 16.666601; tutorial 0).
  Measure = beats per measure x the beat length of section 4 step 1 (same
  bar choice, an integer). With this order and bar choice every drain
  frame of the star power tapes (60 and 30 fps) replays identical.

### Two players (co-op)

- Local co-op (the co-op menu, both offline quickplay and career): one
  player's press alone never deploys. A press is accepted only when that
  player's own star power is 50.0 or more (tested at the press only),
  marks that player ready and shows the "raise your axe" prompt (unless it
  already shows). The prompt is a 0.2 s scale-in plus 8 steps of 0.13 s:
  it shows for 1.24 s of the game's script waits. A player's ready mark is
  cleared on any frame on which the prompt is not showing, and both marks
  are cleared on a frame that ends more than 1,000 ms (strict) of clock
  after the previous frame (a stall). A second press does not restart the
  prompt.
- Star power deploys for both players at once when both are ready while
  the prompt shows. Lab: it deploys on the frame of the second press,
  whichever player presses second. Presses 0.5 s, 0.9 s and 1.1 s apart
  all deploy (p2 second: `dreampolice_qp2p-guitar-expert-bass-expert_sp-presses`;
  p1 second: `dreampolice_qp2p-guitar-expert-bass-expert_sp-p1second`,
  lines 3161/3191, 6389/6443, 8999/9065, both active on the second press
  line). The edge (frame counts at 60 fps): the prompt starts showing
  on the frame after the first press and stops showing 67 frames later,
  so a second press 1 to 67 frames after the first deploys (1,116.7 ms)
  and one 68 or more frames after it does not; a second press on the
  first press's own frame does not deploy either (the prompt is not yet
  showing). Lab (qp2p edge tapes, MATCH P-04): 67 deploys, 68 and 70 do
  not.
- Drain: in co-op quickplay (`p2_quickplay`) and `p2_coop` each
  player's star power drains at 16.666601 per measure (one player and
  co-op career `p2_career`: 12.5; tutorial: 0), from the second frame
  after the deploy;
  both players drain in step. Lab: 100 lasts 626 frames (deploy on line
  3191, 99.8377457 on 3193, 0 on 3817). At 0 the amount is set to 0 and
  star power ends.
- Online co-op (and the debug co-op mode) never deploys through this
  path. Lab: `dreampolice_coop-guitar-expert-bass-expert_sp-presses`
  shows no deploy. What deploys there: `UNKNOWN`.
- Whether the prompt's 1.24 s follows slow motion: `UNKNOWN`.

## 12. Practice speed

The practice speed option sets the speed factor: full 1.0, slow 0.8
(float 0.800000011920929), slower 0.6666667 (float 0.6666667461395264),
slowest 0.5. The song audio is pitch-corrected by 1.0, 1.25, 1.5 and 2.0
for those speeds.

- Song timer: the slow motion is set to the speed factor at the song
  start (section 1). Each frame's step is float32(clamped frame time x
  factor), summed in double, so the timer runs at the speed factor.
- Hit window: at the song start the early and late windows (0.116 s and
  0.1 s) are multiplied by the factor, so in song seconds the window
  shrinks by the factor and stays the same in wall-clock time.
- The song, guitar, extra and crowd streams play at the factor x 100%.

Lab (`dreampolice_expert_bot-slow` _1 and _2, 19,509 lines, speed
factor 0.8 set by the lab in the quickplay flow, not through the
practice menu, so the practice lead-in and sections are not covered;
`tapes.md`): every frame's `delta` is 0.0133333346 (float32 of 1/60 x
0.8), and the song time steps by it from the lead-in (line 0 at
-7.986666665). The autoplay hits all 658 notes (first on line 859,
3.466667745 s) for a score of 218,179, against 217,905 at speed 1.0
(`dreampolice_expert_bot`); where the 274 points come from is not analysed (`UNKNOWN`). The last
line holds at 249.720024242 s (249.800013445 at 1.0). The windows'
scaling is not tested by an autoplay tape.

## 13. Star phrases: award and loss (from code, research 2; checked on tapes)

- **The phrase window.** Each player walks one list of star phrases
  (start, length, note count), in the list's own order, through a
  moving window: the current phrase. In battle the list is the song's
  battle-mode phrase list for that player's part and difficulty;
  otherwise the normal phrase list.
- **Gems are marked when created.** A note's gems are created when the
  song time + T reaches the note time, T = (scroll time - 1.0 s) x 1000 +
  gem offset (ms), with scroll time = the difficulty's (easy 3.5, medium
  3.0, hard 2.75, expert 2.5 s) x 0.8 with two players, x the
  Hyperspeed scale. One player, no calibration: easy 2,500, medium
  2,000, hard 1,750, expert 1,500 ms ahead; two players 1,800 / 1,400 /
  1,200 / 1,000. Lab (`dreampolice_battle-guitar-expert-guitar-expert_p1-fire`,
  developer 1's replay): the battle attack draw made at gem creation,
  and which notes Double Notes changes, fit only with gems created 50.0
  to 66.67 ms later than this T (one frame steps of 16.67 ms cannot
  narrow it). The disc's platform gem offset is -66 ms (MATCH G-04);
  that it is this shift is `UNKNOWN` from code. At creation, while the window's end is at or before
  the note time the window moves on; the gem is a star gem only when
  start <= note time < end (the last gem of the phrase is also marked
  last). Star power does not change this, only the material drawn.
- **Hit.** Only a gem still marked star is a star hit. The phrase bonus
  is paid on the hit of the gem marked last while star power is not in
  use (not in battle). A star hit while star power is in use turns every
  star gem of that player now on screen into a plain gem and, when the
  hit note is inside the current window, moves the window to the next
  phrase. Gems created later for the rest of that phrase are therefore
  plain: the phrase pays nothing (lab, `dreampolice_expert_starpower-runout`,
  phrase 3: notes 196 to 204 plain after the star hit of 195, no bonus
  on 204).
- **Late miss.** Only a gem still marked star loses the phrase: the
  window moves on, star gems before the new window's start turn plain,
  and the phrase's star count resets. A note whose gem is already plain,
  or that has no gem on screen, loses nothing.
- **Overstrum.** It loses by time, not by gem: if the last passed note
  (hit or missed) lies inside the current window, the window moves on
  and the star gems before its start turn plain (first every star gem
  on screen if star power is in use); if it lies only inside an earlier
  phrase, the star gems before the current window's start turn plain,
  which loses the rest of that earlier phrase (lab,
  `dreampolice_expert_overstrum-phrase`, line 2963); inside no phrase,
  nothing. The phrase's star count is not reset by an overstrum.
- How long a gem stays on screen after its time: with the autoplay (all
  hit) its position is set until 0.067 to 0.083 s after the note time
  (section 14, life in frames); for a missed note: `UNKNOWN`.


## 14. Gem positions on the highway (measured)

Lab, 2026-12-10, dreampolice, the game's autoplay (every note hit),
frame time 1/60 s, no calibration, no Hyperspeed. Values are the
arguments the game passes to each gem element's position and scale
setters, once per frame:

- **Space.** The highway's own 2D element space: x to the right, y
  down, the highway's centre lane at x 640 (a 1280-unit-wide space; the
  output resolution does not enter: the lab draws nothing). In two-player
  modes (two-player quickplay, co-op, face-off) each player's gems use the
  same coordinates in their own highway space (player 1 guitar and
  player 2 bass give identical tables below); where each highway space is
  placed on the screen is not measured here.
- **Scale** is uniform (x and y equal).
- **tau** = note time (chart ms / 1000) - the line's `song_time` (tape
  column): the time left before the note. Values at a given tau are
  linear interpolations between the two frames around it; the spread
  over all gems is under 0.5 unit in y (y ranges below).
- **Appearance.** A gem's first frame is the first frame with tau <=
  T_vis: one player easy 2.4173 to 2.4177 s, medium 1.9173 to 1.9177 s,
  hard 1.6673 to 1.6677 s, expert 1.4173 to 1.4177 s; two players easy
  1.7173 to 1.7177 s, expert 0.9173 to 0.9177 s (first-frame tau over all
  gems: 2.4010 to 2.4170, 1.9010 to 1.9170, 1.6510 to 1.6670, 1.4010 to
  1.4170, 1.7010 to 1.7170, 0.9010 to 0.9170). This is the creation lead
  of section 13 (easy 2,500, medium 2,000, hard 1,750, expert 1,500, two
  players easy 1,800, expert 1,000 ms) - 66 ms (the platform gem offset),
  less one frame: a gem is made on one frame and first moved on the next.
- **Life.** The position is set on 150 frames (easy), 120 (medium), 105
  (hard), 90 (expert), 108 (two players, easy), 60 (two players, expert)
  per gem (autoplay, notes hit), then no more.
- **Spawn point.** On a gem's first frame the sustain trail (a second
  element of the same note, x scale 0.6, its y scale the trail length)
  is placed at the far end of the highway: one player x 576, 608, 640,
  672, 704 (green to orange), y 305; two players x 572, 606, 640, 674,
  708, y 385. The gem itself is already one frame along (table rows of
  the highest tau).
- **Sustain trail hold point.** While a sustain is held the trail's
  position stays at: one player x 453.845428, 546.922729, 640,
  733.077332, 826.154663, y 608.651306; two players x 490.197571,
  565.098755, 640, 714.901184, 789.802368, y 629.213379.

One player, expert (also the same values on venue z_Nipmuc, 263 gems):

| tau (s) | y | scale | x green, red, yellow, blue, orange |
| --- | --- | --- | --- |
| 1.40 | 307.79 | 0.2544 | 575.0, 607.4, 640, 672.6, 705.1 |
| 1.20 | 325.92 | 0.2829 | 567.6, 603.8, 640, 676.2, 712.4 |
| 1.00 | 347.13 | 0.3162 | 559.0, 599.5, 640, 680.5, 721.0 |
| 0.80 | 372.80 | 0.3566 | 548.8, 594.3, 640, 685.7, 731.2 |
| 0.60 | 405.38 | 0.4078 | 535.7, 587.8, 640, 692.2, 744.3 |
| 0.40 | 449.06 | 0.4764 | 518.0, 579.0, 640, 701.0, 762.0 |
| 0.20 | 511.82 | 0.5751 | 492.8, 566.4, 640, 713.6, 787.2 |
| 0.10 | 554.85 | 0.6427 | 475.5, 557.8, 640, 722.2, 804.5 |
| 0.00 | 610.04 | 0.7294 | 453.3, 546.7, 640, 733.3, 826.6 |

One player, easy (dreampolice easy uses green, red, yellow only):

| tau (s) | y | scale | x green, red, yellow |
| --- | --- | --- | --- |
| 2.40 | 306.64 | 0.2526 | 575, 608, 640 |
| 2.00 | 328.52 | 0.2870 | 567, 603, 640 |
| 1.60 | 355.06 | 0.3287 | 556, 598, 640 |
| 1.20 | 389.08 | 0.3821 | 542, 591, 640 |
| 1.00 | 410.40 | 0.4156 | 534, 587, 640 |
| 0.80 | 435.88 | 0.4557 | 523, 582, 640 |
| 0.60 | 467.19 | 0.5049 | 511, 575, 640 |
| 0.40 | 506.65 | 0.5669 | 495, 567, 640 |
| 0.20 | 557.96 | 0.6476 | 474, 557, 640 |
| 0.10 | 589.84 | 0.6978 | 461.5, 551, 640 |
| 0.00 | 627.11 | 0.7562 | 446.5, 543, 640 |

One player, medium (dreampolice medium uses green to blue; 73 gems):

| tau (s) | y | scale | x green, red, yellow, blue |
| --- | --- | --- | --- |
| 1.90 | 307.08 | 0.2533 | 575, 608, 640, 672 |
| 1.60 | 327.54 | 0.2854 | 567, 603, 640, 677 |
| 1.40 | 343.31 | 0.3102 | 561, 600, 640, 680 |
| 1.20 | 361.41 | 0.3387 | 553, 597, 640, 683 |
| 1.00 | 382.71 | 0.3721 | 545, 592, 640, 688 |
| 0.80 | 408.47 | 0.4126 | 534, 587, 640, 693 |
| 0.60 | 440.67 | 0.4632 | 521, 581, 640, 699 |
| 0.40 | 482.52 | 0.5290 | 505, 572, 640, 708 |
| 0.20 | 539.31 | 0.6183 | 482, 561, 640, 719 |
| 0.10 | 576.01 | 0.6759 | 467, 553.5, 640, 726.5 |
| 0.00 | 620.58 | 0.7459 | 449, 544.5, 640, 735.5 |

One player, hard (dreampolice hard uses green to blue; 126 gems):

| tau (s) | y | scale | x green, red, yellow, blue |
| --- | --- | --- | --- |
| 1.65 | 307.38 | 0.2537 | 575, 608, 640, 672 |
| 1.40 | 326.86 | 0.2844 | 567, 604, 640, 676 |
| 1.20 | 344.94 | 0.3128 | 560, 600, 640, 680 |
| 1.00 | 366.17 | 0.3461 | 551, 596, 640, 684 |
| 0.80 | 391.93 | 0.3866 | 541, 591, 640, 689.5 |
| 0.60 | 424.40 | 0.4377 | 528, 584, 640, 696 |
| 0.40 | 467.24 | 0.5050 | 511, 575, 640, 705 |
| 0.20 | 527.01 | 0.5989 | 487, 563, 640, 717 |
| 0.10 | 566.72 | 0.6613 | 471, 555, 640, 725 |
| 0.00 | 615.98 | 0.7388 | 451, 545.5, 640, 734.5 |

- Medium and hard: the y spread over all gems at a tau is under 0.8
  unit (medium 0.75 at tau 0, hard 0.66); x is the rounded centre of
  each lane's values (whole units, half where two values split).

Two players, easy (two-player quickplay, player 1 guitar easy 10 gems
and player 2 bass easy 42 gems, the same values to 0.07; green, red,
yellow only):

| tau (s) | y | scale | x green, red, yellow |
| --- | --- | --- | --- |
| 1.70 | 387.58 | 0.2734 | 571, 606, 640 |
| 1.40 | 412.55 | 0.3066 | 563, 601, 640 |
| 1.20 | 431.34 | 0.3316 | 556.5, 598, 640 |
| 1.00 | 452.39 | 0.3596 | 549, 595, 640 |
| 0.80 | 476.52 | 0.3917 | 541, 591, 640 |
| 0.60 | 504.73 | 0.4292 | 532, 586, 640 |
| 0.40 | 538.58 | 0.4743 | 521, 580, 640 |
| 0.20 | 580.36 | 0.5298 | 507, 573, 640 |
| 0.10 | 605.39 | 0.5631 | 498, 569, 640 |
| 0.00 | 633.99 | 0.6012 | 489, 564, 640 |

Two players, expert (two-player quickplay: player 1 guitar 80 gems and
player 2 bass 60 gems give the same values to 0.05; face-off guitar /
guitar, 176 gems, the same again):

| tau (s) | y | scale | x green, red, yellow, blue, orange |
| --- | --- | --- | --- |
| 0.90 | 389.70 | 0.2763 | 570, 605, 640, 675, 710 |
| 0.80 | 404.44 | 0.2959 | 565.5, 603, 640, 677, 714.5 |
| 0.60 | 438.10 | 0.3406 | 554, 597, 640, 683, 726 |
| 0.40 | 480.09 | 0.3965 | 540, 590, 640, 690, 740 |
| 0.20 | 536.24 | 0.4712 | 521, 581, 640, 699, 759 |
| 0.10 | 572.87 | 0.5199 | 509, 575, 640, 705, 771 |
| 0.00 | 618.45 | 0.5805 | 494, 567, 640, 713, 786 |

- The y and scale at a given tau differ by difficulty (at tau 0: y
  easy 627.11, medium 620.58, hard 615.98, expert 610.04), so the drawn position is not the same function
  of tau on every difficulty; the formula that maps tau, scroll time and
  `game_speed` to these values is not derived here (the tables are the
  check).
- Face-off: every gem follows the two-player table; which gems each
  player gets is in `gameplay-2p.md` (face-off): only the notes of that
  player's own face-off sections.
- Beat lines are separate elements on the same setters (x 640, scale
  0.150 at y 305 when they appear, one player); not tabulated.
- Lab files: `runs/d20/gem_{expert,easy,medium,hard,qp2p,qp2p_easy,faceoff}.txt` and
  `runs/stage2/z_Nipmuc_dreampolice_bot_1.gem.txt` (single runs, not
  tapes; the Nipmuc pair is identical except element addresses).
