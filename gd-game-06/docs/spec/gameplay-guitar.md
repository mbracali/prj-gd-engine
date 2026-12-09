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
All controller tapes use subtype 7.

## 4. Sustain points while a sustain is held

Measured on controller and `bot` tapes of dreampolice expert (159 sustained
notes of the controller tape, all consistent). Let t_s be the song time of
the frame on which the note was struck, b the beat length at the note (the
spacing of the two beat lines around the note time, in seconds) and
v(t) = floor(25 x (t - t_s) / b), the whole sustain points due at song
time t (base points, before the multiplier).

- Start: no sustain point is paid before the first frame whose song time is
  at least the note time + 0.0827 s (bounds from the tape: a frame at
  note + 0.08234 s never paid, a frame at note + 0.08268 s always did when
  points were due). 0.0827 is the 0.066 s input offset (MATCH G-04) + one
  1/60 s frame; at a fixed 1/60 s frame the lab cannot tell "0.0827 s" from
  "the frame after the first frame at note + 0.066 s or later": `UNKNOWN`
  which of the two.
- Pay frames: from then on, on every frame where v(t) - (points already
  paid for this note) is 2 or more, the whole difference is paid at once,
  times the multiplier of that frame. The first payment is therefore
  everything due so far (often 5 to 7), and then 2 every second frame, with
  a 3-frame gap whenever 2 points take 3 frames to come due (25 / b is
  under 60 points per second).
- Integers only: the score only ever changes by whole multiples of the
  multiplier; no fraction is carried (v is recomputed from t, not summed).
- End: on the frame where the sustain finishes, the remainder up to the
  note's total is paid even when it is 1. Example, bot tape lines 686 to
  725: struck on line 686 (t_s = 3.450000597, b = 0.436 s); nothing paid
  on lines 687-692; line 693 pays 6 (v = 6); then +2 on lines 695, 697,
  ..., 707, 710, ..., 724 (36 paid); on line 725 (song time 4.1, the note
  ends at 4.126) the sustain finishes and is paid up to 37 =
  floor(25 x 0.653 / 0.436), the note's length in beats x 25: +1. The same
  line also strikes the next chord (+100): +101. The controller tape
  (struck one frame later, line 687) also finishes on line 725 at 37 (+2
  there, as v - paid was 2), so the finish does not depend on the next
  strike. Finish frame: here the first frame at note end - 0.043 s or
  later did not finish and the one at note end - 0.026 s did; the exact
  finish rule and the total (totals of floor(25 x length / beat) +- 1 to 2
  are seen on other notes, some of them cut by the next note's frets in the
  lab input): `UNKNOWN`, to resolve with the sustain tapes.
- The same rule for 1-gem notes and chords: the 2-point step does not
  depend on the gem count (1-gem sustains at x4 pay 8 per step).
- Whether v is capped at the note's own length (a sustain struck late and
  held past its end): `UNKNOWN` (not reached on these tapes).

## 5. Hit window (expert, measured)

A strum (or a hammer-on fret change) judged on a frame with song time t
hits a note at time n when t - n is from -0.050 s to +0.166 s: the disc's
0.116 s early and 0.100 s late windows, both moved 0.066 s later by the
input offset. Measured edges (controller tapes, isolated notes): -49.998
ms hit, -50.998 ms missed; +165.669 ms hit, +166.669 ms missed. Whether
each edge itself counts: `UNKNOWN` (no frame within 1 ms of it). A note
nobody hits is counted missed on the first frame past n + 0.166 s.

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
