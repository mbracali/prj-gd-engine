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
