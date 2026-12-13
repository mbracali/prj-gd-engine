# Open questions

## Q1. Equality between a String and a WString

`engine/src/script/vm.cpp` (the `=` / `==` / `!=` case, ~line 556) calls two
values unequal when their types differ. So an empty plain String never equals
an empty WString. A new save then opens band choice instead of band name entry
(modes.md section 2, "No band named yet").

The spec (boot.md section on script comparison, formats.md) does not say how a
String compares with a WString. Needed: is a String equal to a WString with the
same characters, and is an empty one equal to an empty other? Is the "no band
named yet" test written against the empty String or the empty WString?

Status: ANSWERED (research, 2026-12-10). See gameplay-notes-r2.md, "Notes
round 27", Q1, and modes.md 3 Start.
- `=` between a String and a WString compares the characters (the wide side
  is converted). So '' = WString '' is true, in either order.
- The test is `not (name = <empty WString>)`. A never-named slot has the
  default `name = ''`, an empty String, so it counts as unnamed. A new save
  opens band name entry. The engine VM needs that cross-type rule.

## Q2. Quickplay fail menu: when it takes input, and the Retry restart's frames

Needed to replay `dreampolice_expert_seed7` / `seed10` past their first fail
(they differ at line 1120 / 1100). Each tape fails about 18 times and picks
Retry each time.

What the spec has:
- fail -> 480 more frames -> `songlost` 8000 ms -> `pausegame` + `fail_song`
  (gameplay-notes-r2.md F1, gameplay-guitar.md 10);
- `quickplay_fail_song_fs` = `create_fail_song_menu`, with items RETRY SONG,
  PRACTICE, TUTORIAL, NEW SONG, QUIT (screens.md, screens-elements.md);
  quickplay shows Retry, New Song, Quit (modes.md 4);
- the first start: timer set to -(transition ms)/1000, slow motion 0.001,
  1 game frame waited, slow motion back (gameplay-guitar.md 1).

What the tapes show (all 36 cycles of both tapes, no exception). H is the
first line whose song time equals the line before it:
- Retry is taken on the first line L >= H on which green goes from up to
  down. A green press before H is ignored. Green held down from before H
  counts only after a release and a new press.
- The song time is -3.000 on line L + 2. The lines between are still at the
  held time.
- Lines L + 2 to L + 7 are at -3.000. Their deltas are 1/60, then 4 x
  1.66666687e-05 (slow motion 0.001), then 1/60. Line L + 8 is the first to
  move (-2.983333332).
- `meter` keeps the failed value on L + 2 and L + 3 and is 1 from L + 4.
- Strums never change the pick. Some strums come between H and L with no
  green (seed7 lines 5181 and 14116, seed10 lines 11648-11649), and one
  comes on the same line as the green (seed7 1118). Retry is picked
  every time.

Questions:
1. What is the menu's first frame that takes input, counted from the
   `pausegame` that stops the clock? Is that the same frame (the tapes'
   line H)? Is the input an edge, a press after a release?
2. What is the default focus, and does the strum (or only strum up/down)
   move it? Does the focus wrap? The tapes record the strum with no
   direction.
3. Which script does the fail menu's Retry run (screens.md lists
   `select_retry -> quickplay_play_song_fs` with no script): `restart_song`,
   `start_song`, or another? Which transition does it use (fast intro, 3000
   ms)?
4. Frame by frame from the press to the first moving line: why 2 lines
   before the set-back, why 6 lines at -3.000 (1 + 4 slow-motion + 1), and
   on which frame does `crowd_reset` set the meter to 1 (L + 4 on the tape)?
   Do these counts hold at the speed factor 0.8 and at 30 fps?
5. Does a retry reload the venue or song? If it does, how many frames does
   that take?

Status: ANSWERED from code (research, 2026-12-10). See gameplay-notes-r2.md,
"Notes round 27", Q2, and screens.md 2.1. In short:
1. The menu takes input from H (the frame after the pause frame). Choose
   fires on a new press only.
2. Focus starts on Retry and wraps. Strum = d-pad up/down moves the focus,
   but a fret newly pressed on the same frame takes the frame's direction
   slot, so the strum's move is lost. Every tape strum between H and L had
   a new orange press with it.
3. Retry runs `restart_song` (fast intro 3000 ms, clock -3.000).
4. Frames:
   - L + 2 = the kill's 2-game-frame wait;
   - 4 slow-motion deltas = p stream polls (2 in the lab) + 1 crowd-sound
     wait + 1 transition wait;
   - the unpause comes 1 frame later.
   Open: the meter line (code L + 5, tape L + 4), and the poll count at
   30 fps.
5. No venue or song-pak reload. The streams, band and crowd are re-created.
Earlier status: not implemented. The replay (tests/replay.cpp) runs `Match` +
`SongEnd` headless. The app's FrontEnd runs the fail menu from the
scripts, but on wall-clock time with a worker preload, so it cannot give
these frame counts.

## Q3. Boss battle: when the boss fires, and the end after player 1's KO

Needed to replay `bossjoe_boss-guitar-expert_bot_1` / `_2` (tapes.md 1,
boss form). The spec has the boss meter (gameplay-guitar.md 10, step 4),
the award (gameplay-notes-r2.md, "Battle: how an attack is awarded") and
the checker's early edge (check_time_early x 1000 + input_offset, Round
23). It has no rule for the boss bot itself: its hit model, when it fires
a held card, or how the song ends when player 1's meter reaches 0.

What the replay shows (Match in GameMode::Boss, p1 fed from the tape,
`gen` picks fed):
- Lines 0 to 1553 match, with the boss's checker judged one frame later
  (as the autoplay, gameplay-guitar.md 2) and its hits counted in
  `judged_hit_calls` / `hit_note_events`.
- The boss draws pick 31 (Whammy) on the frame its phrase's gems are
  made, holds it, and fires it on player 1. Player 1 is `bot` (whammy
  0), so from then on every note is missed (44 misses, KO on line 2040).
- The engine's current rule (first card fired 100 frames after the boss
  gets it, a second at once) fires on line 1554 (18.4167 s): player 1's
  tap judged on 1554 is still a hit (tape: no hit). Firing 1 or 2 frames
  earlier (lines 1553 or 1552) makes every column of lines 0 to 2040
  identical, including all 44 misses and the meter bits. So the tape
  says "before line 1554" but cannot tell 1552 from 1553.
- After the KO frame F = 2040 (26.516668441 s), the song clock holds for
  12 lines (2041 to 2052), then steps 480 lines (2053 to 2532, +8.000 s),
  first holds on 2533 (34.516668858 s) and the tape ends 180 lines
  later. A one-player fail (G-28) steps at once, F + 1 to F + 480, with
  no held lines.

Questions:
1. The boss's fire rule: on which frame does the boss press its fire
   input after it is given its first card (counted how: frames, song
   time, from the award frame or from the frame after)? When does it fire
   a second card? Is the fire seen by player 1's judge on the same frame
   (the boss's input step runs before player 1's) or the next?
2. The boss's checker (hit model): is its input judged one frame after
   the checker sets it, as the autoplay? Its HOPO rule, how long it holds
   the frets, and when it repairs Broken String / Whammy (per-difficulty
   speeds) are not in the spec either.
3. The boss's attack pick: weights (which attacks the boss may draw, the
   losing weight), and whether player 1 draws a pick for its own star
   phrases in a boss battle. Whose pick is each `gen:<v>@attack` on the
   tape (15 on line 1051, 31 on 1225, 23 on 1555)?
4. The end when player 1's meter reaches 0 in a boss battle: which
   transition runs, and why does the song clock hold for 12 frames
   (2041 to 2052) before the 8,000 ms of steps? Do the 12 frames depend
   on the frame rate or on something loaded?
5. Confirm that `judged_hit_calls` and `hit_note_events` on a boss tape
   count the boss's hits too (the tapes fit it on every line to 2040).

Status: ANSWERED from code (research, 2026-12-10). See gameplay-notes-r2.md,
"Notes round 30", and gameplay-2p.md 3.1. In short:
1. Player 2's star-power check: 0 cards -> counter 100; 1 card -> counter
   - 1, fire when it is already 0; 2 cards -> fire. It runs before the
   boss's input step and before player 1's, so a card given on A is
   fired on A + 101, before player 1's judge of that frame (the tape:
   card 1453, fire 1554). An engine that applies fires after the input
   steps must use A + 100 (1553). A second card fires on the frame after
   it is given.
2. Yes, judged one frame late (copied to the controller at the start of
   the next frame). HOPO tapped up to 4 in a row, frets held 1.0 s or
   length + 1.0 s, repairs every > WhammySpeed / BrokenStringSpeed ms.
   Who writes the -2 "no strum" entries: UNKNOWN.
3. `bossbattle_select` for both players: boss table attacks only, no
   losing weight. 31 = the boss (Whammy), 15 = player 1, 23 = player 1
   by gem order (the value fits either).
4. The one-player fail transition (`songlost`, 8,000 ms) after a 0.2 s
   wait in the boss branch, counted from the paused KO frame: 12 frames
   at 1/60 s (6 at 1/30 s). Frame time only, nothing loaded.
5. Confirmed: the counters hook game-wide hit natives.

## Q4. Stage lights against the lab stage tapes (gate 7)

Source: the lab stage tapes of 2026-12-10 (`tapes/gd06/stage/*_bot_1.jsonl`)
against `--stagetest` (60 FPS, bot, 360 offsets). Lights match 80 of 116
samples after the fix below; 36 differ. Each sample is [r, g, b, intensity]
of one of the 4 poor01 sample lights (stage.md 4.1).

Fixed in our code (needs a spec line): the light-show iterator's offset is
the gem scroller's `gem_offset` (-66 on the 360, Round 23) + 100, so a light
note is handled 34 ms before its time, on the first game frame whose song
time reaches it, and a snapshot blend starts at that frame's song time.
stage.md 2.1 says "the song's gem_offset (0)". With 100 ms the tapes fail;
with 34 ms and frame times they match, e.g. Hall of Fame M4 (11,600.001 ms,
note 58 at 11,619): still Verse02, L0 = [255, 46, 46, 0.712]. Please confirm
that `lightshow_iterator` gets the scroller's gem_offset.

Open (the spec is silent; numbers for the research lane):

1. Blend curve (L-S5). Three mid-blend samples, all from the snapshot
   values in the disc, with the blend start on the frame above:
   - Moscow M3 (8,283.334 ms): Blackout01 -> Solo02, 1.0 s blend, frame
     8,150.000, elapsed 133.33 ms (x = 0.1333). Lab L0 [168.938, 170.243,
     255, 0.987] = fraction s = 0.04837 on every channel and light.
   - Maxs KC M1 (6,400.001 ms): Blackout01 -> INTRO01, 1.0 s, frame
     5,866.667, elapsed 533.33 ms (x = 0.5333). Lab s = 0.5494.
   - Hall of Fame M3 (11,016.668 ms): flare (0.15 s) then verse 116.67 ms
     later; lab L0 [114.179, 96.995, 228.457, 0.204].
   Linear gives s = x (0.133, 0.533). Smoothstep 3x^2 - 2x^3 gives 0.0486
   and 0.5499: all 12 values within 0.06 of the lab (0.5 of 255 at Hall of
   Fame M3), but still outside the 1e-4 tolerance, as if the elapsed time
   were ~0.35 ms shorter. Which curve, and is the elapsed time song time,
   summed frame dt, or something else?
2. Colour override (notes 61-69). `lightshow_coloroverrideblend` = 0.4 is
   used today as a 0.4 mix toward the colour. The lab does not fit a mix, a
   multiply or a per-channel time lerp toward the colour: the same red
   override moves different lights by different fractions. Orpheum M1
   (4,766.667 ms; green at 4,168 then red at 4,520, notes 57 between,
   snapshot Verse02, blend time 0): lab L0 [255, 162.830, 197.721] (snapshot
   245, 210, 255), L1 [255, 182.081, 171.280] (255, 236, 222), L2
   [255, 80.599, 188.556] (209, 109, 255). Green and blue keep their ratio
   within a light (0.7754, 0.7715, 0.7394) and red goes to 255. Orpheum M2
   (11,350.001 ms, green at 11,259): L1 [217.216, 255, 208.258], L2
   [181.499, 187.237, 229.322]. Half-time M5 (60,000 ms, magenta) and Maxs
   KC M2-M5 (blue, green) differ the same way. How does the override colour
   combine with the snapshot colour, and over what time?
3. Performance changes. We re-enter the mood's processor (next snapshot)
   when our rock-meter band changes. Without that, Half-time M3 (34,833 ms)
   matches (lab L0 [237.002, 173, 255, 0.54] = Chorus02; ours Chorus03) but
   Orpheum M3 (25,716.668 ms) breaks (lab Chorus05; without re-entry
   Chorus04). So the original changes the light performance at other times
   than our health bands (stage.md 3.2: UNKNOWN). The lab line could carry
   `light.perf` and `light.counter` (dropped today) to settle it.
4. The song-start counter (stage.md 3.2: carried over). Our app now carries
   it from song to song; the stagetest starts at 0. Starting values 1-5 give
   the same 116 results, so it is not the cause of 3.

Status: ANSWERED (research, 2026-12-10; stage.md "Stage notes round 2").
- Offset: yes, the iterator gets the scroller's local gem_offset (-66), so
  34 ms for lights; the camera iterator gets -66 too (R2-1; stage.md 2.1
  fixed).
- 1. Blend curve: smooth 3t^2 - 2t^3, t = whole elapsed ms / whole
  duration ms (e = 133 and 533 fit the lab); the whole-ms clock's phase:
  UNKNOWN (R2-2).
- 2. Colour override: lerp toward the colour by 0.4, rescale to the
  snapshot colour's length, clamp to 255; applied to the target when the
  next snapshot plays, then the normal blend time; not while poor (R2-3).
- 3. Performance: from health on every rock meter change; the processor is
  re-entered only when the mapped processor changes (R2-4).
- 4. Counter: no change (not the cause).

## Q5. Stage cameras and bones against the lab stage tapes

`--stagetest` marks a moment "not comparable" when the lab camera fits
another entry of our shot's array (5 fov, 4 pos, 2 quat values). On the
comparable moments: fov 15/19, pos 2/16, quat 0/3, rng_a 0/4.

1. Same shot, small position gaps: Maxs KC M1 GUITAR_Closeup01 lab pos
   [0.80100888, 1.83029258, -1.06117296], ours [0.801090062, 1.83013499,
   -1.06109691] (0.2 mm); quat lab [0.0199027, -0.9559007, 0.1600356,
   0.2454515], ours [0.0207330, -0.9584589, 0.1567565, 0.2373900]. Hall of
   Fame M3/M4 LONGSHOT_Low03 lab [-18.8424683, 2.26028919, 35.4890556],
   ours [-18.8378754, 2.25311899, 35.4915199] (9 mm, the lab value is the
   same at both moments). Is a hand-held sway or a look-at on these shots,
   and what is its signal (L-S4)?
2. Moving vs. still: Moscow M2 (11,916.668) and M3 (8,283.334) have the
   same lab pos [-1.99393308, 4.31272936, 22.8259468], fov 98, so the lab
   camera does not move over 3.6 s; ours, LONGSHOT_High02 (start 8,170, 7,489
   ms), moves from x = -3.487 to -2.740. Orpheum M2 (11,350.001) and M4
   (14,266.668): lab pos [0.705266953, 2.74355412, -5.09173727], fov 52 at
   both; ours STAGE_Orbit_CCW01 then SINGER_Medium06. Which shot holds still
   that long?
3. Bones: world space and the bone origin are right. Where our clip is the
   original's (Maxs KC vocalist, GH3_Singer_Steven_MovinOut_1), bone_head,
   bone_chest and bone_palm_l/r are within 0.000-0.014 m of the lab. The
   larger gaps come from other clips (generator A, not repeatable) and, at
   Orpheum M1, the guitarist standing 0.54 m further in -z on every bone
   (placement, not convention). The drummer's r_hand at Orpheum is constant
   in the lab ([0.11165, 1.57072, -2.4536] at M1 and M2) and ~0.25 m from
   our bone_palm_r: is the drummer's right hand held by an IK target there?

Status: ANSWERED (research, 2026-12-10; stage.md "Stage notes round 2").
- 1. Sway: hand-held shake formula and parameters in R2-5, look-at drift
  in R2-6; the lab values exclude shake, so the Q5.1 gaps are not shake
  (drift likely for the quat gaps; LockTo placement for pos: UNKNOWN).
- 2. No shot holds still: the stage tape's cam key is the morph's target
  setting; the lab camera log moves like ours, 66 ms later (R2-7).
  Re-extract the tape camera (R2-9).
- 3. Drummer: yes, palms on IK targets Bone_IK_Hand_Slave_R/L (R2-8).
  Orpheum guitarist 0.54 m: not a waypoint move; cause UNKNOWN (R2-8).
