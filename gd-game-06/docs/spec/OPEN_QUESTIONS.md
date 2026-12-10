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
