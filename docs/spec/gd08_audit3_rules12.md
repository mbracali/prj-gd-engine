# r71 spec - gd08: drummer arms in the opening solo, band hair twist/clipping, missing lyrics

Behaviour, data-file fields and values only. Song used: painkiller, Expert, 4 parts, autoplay, small_club_08.

## D. Drummer arms (opening drum solo)

D1. What drives the arms (data, unchanged): the PART DRUMS animation notes, not the gems. Left hand = notes
    26 30 34 35 40 41 46 48 50 (parser drums_left_hand in config/midi_parsers.dta), right hand = 27 31 32 36 37 38
    39 40 41 42 47 49 51 (MidiParser type drums_right_hand in system/run/band/band_objects.dta), feet 24 / 25,
    pieces 26..51 (drums_snare, _left_tom, ... ). They apply from the first note, before and during solos; a drum
    solo (note 103) or a [section drum_intro] changes nothing about them. painkiller has 2-4 left and 2-5 right hand
    notes every second from 4.03 s to 24 s.
D2. Shot band targets use the character's ordinary group change. A BandCamShot (type band) target's group goes
    through the same change-group rule as the musician's own mode/group changes (band_objects.dta: play_group ->
    `$char change_group $grp ...`). It must NOT force the main driver active.
D3. The drummer's change-group rule (apply on every group or mode change, from any source - shot, script, mode text):
    if the group is `sit` and the play mode is mellow, normal, intense or solo, the play clip of the group runs on
    main_add.drv and main.drv plays `still` (so the hand / foot weights, 1 - main.drv's arm/leg weight, are 1 and the
    left_hand / right_hand / foot clips started by the animation notes show); for any other group (directed cuts,
    intro, win/lose) or an idle mode, main.drv plays the group and main_add.drv plays `still`.
D4. A shot that names the group the member already has (sit -> sit) changes nothing, but a shot that returns the
    drummer to `sit` after a directed cut must re-apply D3 at once (not wait for the next PART DRUMS mode text).

Checks (D):
- C-D1: GD08_BANDLOG=1, painkiller 0-24 s: after the 4.6 s shot (coop_smallclub_d01, group sit, after the
  cut_stand_twirl_smash cut) the log shows main_add.drv playing a play_* clip and main.drv `still`, and no
  "main.drv idle_play_*" line while the mode is intense; today it shows main.drv idle_play_128_d_07 from 4.6 s.
- C-D2: during 5-21 s, the drummer's left_hand.weight and right_hand.weight >= 0.99 on >= 95 % of frames (today 0).
- C-D3: stills every 100 ms over 9.0-10.0 s (forced coop_d_c05.shot or the natural shots): the stick tips move
  >= 40 px between strike and lift at least twice per second, matching the 2-4 hand notes per second; today the
  arms only sway in the idle clip.
- C-D4 (general): over a whole song, for every frame where the drummer's group is sit and the mode is not idle,
  main_add.drv is the active driver (count of violating frames = 0).

## L. Lyrics

L1. A syllable of PART VOCALS is any MIDI meta event of type 5 (lyric) OR type 1 (text) whose text does not start
    with '[' ; it belongs to the vocal note (pitch 36..84) starting on the same tick. Bracketed text events stay
    markers. If a tick had both kinds, use the lyric (type 5) one.
L2. Same syllable parsing for both kinds: trailing '#' or '^' = unpitched (talky) note, '$' = hidden, a trailing
    '-' = the word continues on the next syllable (drawn with its hyphen), '=' shows as a hyphen, '+' = pitch slide
    continuation (no text drawn).
L3. Drawing is unchanged (already matching the original): one lyric row in the grey lane right under the note lane
    (about y 122-150 at 1280x720), cap height about 13-15 px, each syllable at its note's x scrolling with the notes;
    upcoming white (gold in an Overdrive phrase), the syllable under the now bar green (~90,220,60), sung grey
    (~110,110,110). Shown in every layout that shows the vocal track, including 4 players.
L4. Scoring follows L2 for these songs too (talky notes get the unpitched judging).

Checks (L):
- C-L1 (data): for each of the 13 songs whose PART VOCALS uses text events (carryonwaywardson, giveitaway,
  letthereberock, masterexploder, nineintheafternoon, painkiller, peacesells, shootingstar, soulsofblack, testify,
  thetrees, welcometothe, vocals_basics_nonpitched) the number of vocal notes with non-empty syllable text equals the
  number of non-bracket text events (painkiller: 279, of which 17 are '+', 44 unpitched, 88 hyphen-joined); the 77
  lyric-event songs are unchanged.
- C-L2 (render): painkiller 4 players, stills at 31, 36, 40 and 45 s: the app counter vocal_lyrics_drawn > 0 in each
  and the lane under the notes contains white/green/grey glyph pixels (> 300 px brighter than 150 per still);
  today 0.
- C-L3: in painkiller the count of notes judged as unpitched equals 44.

## H. Band hair

Data facts (keep): params per hair object from the CharHair record: stiffness, torsion, inertia, gravity, weight,
friction, min_slack, max_slack. Guitarist (female youngozzy) 0.04 / 0.5 / 0.7 / 1.0 / 0.5 / 0 / 0 / 0, 7 strands;
vocalist (male youngozzy) 0.04 / 0.1 / 0.7 / 1.0 / 0.5 / 0 / 0 / 0, 5 strands (back; L, L-front with hookup_flags
214; R, R-front with 230); bassist hilldreads torsion 0.1, 9 strands.

H1. Strand bone orientation (faithful, keep): each point keeps an `up` vector in WORLD space. Per step:
    up = up_prev + (z of the current frame - up_prev) x torsion, where the current frame is the strand root's
    parent world rotation times the strand base for the first point and the previous point's new frame after it;
    a hard collision push sets up to the push direction; inside a collide's outer band up blends towards that
    direction by (outer - d) / (outer - inner). The new frame: y = the segment direction, x = normalize(y x up),
    z = x x y; the bone's world = that frame at the previous point; the point's stored up = the new z. No twist
    limit, no angle limit and no local-frame storage exist; twist lag after head turns (about (1 - torsion) /
    torsion steps: 9 steps at torsion 0.1, 1 step at 0.5) is original behaviour.
H2. Collision (faithful, keep r68 H3/H4): only hooked collides (collide flags AND strand hookup_flags, distance test
    at hookup). By data the vocalist's side strands (214 / 230) never test head.coll (flags 8) and the rest pose
    already has 12 of 14 vocalist points inside a collide (8 in the unhooked back.coll): such overlap is not a bug.
H3. Frame source [I, verify before changing]: the original appears to build the new frame from the segment vector
    taken right after the integration (point - previous point, before the length correction and the collision);
    ours uses the final point. They differ only on steps with a push. If changed, keep it behind a switch and
    compare C-H3.
H4. Degenerate frame [I]: if |y x up| < 1e-4 (segment parallel to up) keep the previous frame's x row (do not let x
    flip sign). Only adopt if the original is shown to do so or C-H2 shows flips that the original lacks.
H5. Step cadence: one step per hair poll (r68 H5-H7). The poll rate under the film look (24 vs 60 per second) decides
    how violent swing and twist look with these per-step constants; it is still an inference and must be calibrated
    (C-H4) before any further hair tuning.

Checks (H) - add a dev roll log (per strand point, per step: roll = signed angle between the bone's z and its rest z
carried by the head rotation since the last reset, around the bone's y):
- C-H1 baseline (ours today, painkiller -10..80 s, 2,114 steps per hair, GD08_HAIRANGLELOG): tip direction change in
  the head frame per step, median / p95 / share > 30 deg: guitar 10.0 / 29.5 deg / 4.7 %, bass 12.1 / 38.6 / 10.8 %,
  vocal 8.6 / 27.0 / 3.6 %, drum 4.7 / 16.3 / 0.8 %; hooked points inside their hooked collide after a step:
  guitar 1.3 %, vocal 2.0 % (target <= 2 %, r68 A7 says 0 right after the push).
- C-H2 roll flips: count of steps where a bone's roll changes by > 90 deg in one step with |head turn| < 5 deg in
  that step. Target 0 for every hair outside the first step after a reset; report counts per strand.
- C-H3 (only if H3 is adopted): on steps with a hooked push, the angle between the bone's y and (point - previous
  point) is > 0 in the original-style build and 0 in today's; C-H1 numbers must not get worse by > 10 %.
- C-H4 calibration (original, when Xenia is free): non-video venue, a long-haired member in a close shot under
  ProFilm, record >= 30 fps; count distinct world pictures per second (expect 24) and whether the hair outline
  changes on every distinct picture or more often; measure the tip-vs-head angle range over 3 s and the decay
  time after a head stop. Ours on the same asset and shot type: range within +-30 %, decay time within +-30 %.
  If the original's hair changes 60 times a second while the world shows 24, switch ours to 60 polls/s (rate 60).
