# gd06 tapes (`.jsonl`), formats 1 to 5

A tape records one play of one song by the original game, one line per
displayed frame, so the clean room can replay the same inputs and compare
the results frame by frame. Tapes live in
`~/.local/share/gd-engine/tapes/gd06/` and are never edited after
recording; every tape is recorded twice and both files must be
byte-identical.

## 1. File

- UTF-8 text, one JSON object per line, `\n` after every line (also the
  last). No blank lines, no header line. Keys always in the order of
  section 3. No spaces inside a line.
- Name: `<song>_<difficulty>_<inputs>_<n>.jsonl`, `n` = 1 or 2 (the two
  identical recordings). `<inputs>` says what played: `bot` = the game's own
  autoplay; other input sets (and `seed<k>` for random input) are named by
  the lab when recorded.
- Boss form: `<song>_boss-<p1 part>-<p1 difficulty>_<inputs>_<n>.jsonl`
  (example: `bossjoe_boss-guitar-expert_bot_1.jsonl`). A boss battle
  (`boss_battle` 1) on a song whose song-list props name a `boss`: player 1
  plays the part and difficulty of the name (only `guitar` so far), player
  2 is the game's own boss bot on the rhythm part, its tables read at
  player 1's difficulty. `<inputs>` describes player 1's input.
  - Lines are one-player lines (format 1 for `bot`; no `p2` object): the
    boss's own columns are not recorded. A replay compares player 1's
    columns only.
  - `judged_hit_calls` and `hit_note_events` are game-wide on these
    tapes: they count the boss's judged hits too (`bossjoe` line 667: 1
    with no player 1 input; line 1050: 2, player 1's hit and the boss's).
    Measured: every line 0 to 2040 of the `bossjoe` pair fits player 1's
    hits plus the boss's.
  - Lead-in: the quickplay intro transition of the tape's venue (stage.md
    2.6, `<zone>_Intro_Transition.time`): z_hof 7,500 ms, so line 0 is
    -7.483333332.
  - The `gen:<v>@attack` values are fed in draw order, as in battle
    (each pick made when a star phrase's gems are made). The lab entry
    below calls them the boss's picks; the replay, which also gives
    player 1 a pick per star phrase, draws them as player 1, boss, player
    1 on `bossjoe` (15, 31, 23). Player 1's cards change no compared
    column (the `bot` never fires), so whose pick each one is
    (`UNKNOWN`) is not decided by this tape.
- Recording conditions: one player, guitar (lead) part, quickplay, frame
  time fixed at exactly 1/60 s (every frame's measured time is 1/60 s; the
  game's own frame-time rules then apply). Song and difficulty are in the
  file name. Tapes whose name ends in `-30fps` use 1/30 s instead.
- Speed: tapes whose `<inputs>` ends in `-slow` ran with the speed factor
  0.8, set by the lab before the song in the quickplay flow (not through
  the practice menu); their `delta` is 0.0133333346
  (`gameplay-guitar.md` 12). `-slower` is speed 0.6666667 (`delta`
  0.0111111123) and `-slowest` speed 0.5 (`delta` 0.00833333377), set the
  same way. Each `delta` is f32(f32(1/60) x speed). A replay takes the
  speed from the name (or from `delta` x 60; in float32 that product is
  0.8000001 and 0.66666675, not the speed, so the name is the exact rule;
  f32(`delta` / f32(1/60)) gives all three exactly).
- Controller: player inputs come from a controller of device subtype
  "guitar alternate" (7). The game takes it as a guitar, not a pad: the
  strum bar strums, and a held fret pattern can be strummed again without
  a release (`dreampolice_expert_perfect` strums 71 repeated notes and
  chords with the frets held through, and hits all 658 notes;
  `gameplay-guitar.md` 3).
- Options: every tape is recorded with the game's default options on a
  fresh boot, with no saved profile, so the lag calibration is 0 (never
  calibrated). The input offset is then the platform's -66 ms alone. The
  sustain and drain time point "song time + 50 ms" (`gameplay-guitar.md`
  4, MATCH G-22) is 116 (the early window, 0.116 s x 1000) - 66 at this
  calibration. A calibrated profile would move it (`UNKNOWN`, not taped).

## 2. When lines are written

- A line is written once per frame, at the end of the frame: after the
  frame's input logic, judging, scoring and physics, before the next
  frame's delta is computed. Its values are the state the frame left.
- The game sets the song timer back to the lead-in (-8.000 s on
  dreampolice) when the song is loaded and holds it there while the venue
  loads. **Line 0** is the first frame whose song time is larger than the
  previous frame's after that set-back (dreampolice: `-7.983333332`). Frames
  before it (loading) are not recorded; their count depends on load time.
- **Last line**: recording stops after 180 consecutive frames in which the
  song time did not change (the timer stops when the song ends). Those 180
  frames are written, so a tape ends with 180 lines of equal `song_time`.
- Battle (`p2_battle`) tapes: when nobody fails, the original sets the
  song timer back to -3.0 s right after the song end and plays the song
  again, with no frames of still song time (lab: the bot battle on
  dreampolice restarts on line 15354, from 247.867 s). A battle tape
  stops before the first line whose song time is more than 1 s below the
  previous line's, so it ends on the last line of the first song.
  When a player fails (battle KO, the first line on which a player's
  `meter` is 0 or less, line F), the song ends with the same "song won"
  transition as one player (below): the song clock steps on lines F + 1
  to F + 480 and first holds on line F + 481 (dreampolice
  `battle-guitar-expert-guitar-expert_p2-fails` _1 and _2: F = 1050 at
  9.51666758 s, first held line 1531 at 17.516667997 s).

### Song end: the "song won" transition length

- The frame on which the game pauses after the "song won" transition is
  set by a 32-bit float rule on the song clock (`gameplay-guitar.md` 8):
  481 frames after the song-won frame on dreampolice and movinout, 480 on
  kingofrock. It is deterministic; a replay computes it.
- The slot-1 movie state is not involved: the movie stop and preload
  fall on the same frames on every song (stop on N, preload on N + 1,
  song won on N + 121). No side file is written.

## 3. Fields (in this order)

| Key | Type | Unit / encoding | Replay |
| --- | --- | --- | --- |
| `tick` | int | line index, 0 on line 0, +1 per line | index |
| `song_time` | float, 9 decimals | seconds of song time the frame used (it advanced by `delta` before the frame's input logic) | compare |
| `delta` | float (32-bit value, `%.9g`) | the frame time in seconds used this frame (1/60 s = `0.0166666675`) | feed |
| `buttons` | int | frets held at the end of the frame, one hex digit per fret: green `0x10000`, red `0x1000`, yellow `0x100`, blue `0x10`, orange `0x1`, summed (example: green + yellow = 65792). Chart note bits 1/2/4/8/16 map to green/red/yellow/blue/orange | feed |
| `strum` | int 0 or 1 | 1 = a strum is pressed in this frame | feed |
| `whammy` | int 0 or 1 | 1 = whammy active in this frame (format 1 records on/off only, no bar position) | feed |
| `random` | array of strings | random numbers the game drew in this frame (which ones: "Random draws"), in draw order, `"mt:<u32>"` or `"crt:<u32>"` (the game's two generators), or `"gen:<u32>@attack"` or `"gen:<u32>@string"` for a battle pick the game drew for a script (random column revision 2, see "Random draws"); see "Random draws" below | diagnostic, except `gen` in battle tapes of revision 2: feed (see "Random draws") |
| `judged_hit_calls` | int | times a note was judged hit in this frame | compare |
| `hit_note_events` | int | hit-note events raised in this frame | compare |
| `notes_hit` | int | notes hit so far | compare |
| `score` | number (`%.9g`, integral in all tapes) | score so far | compare |
| `streak` | int | current streak | compare |
| `multiplier` | int | the game's multiplier rule (MATCH G-14, G-15) applied to this line's `streak` and `star_power_active`: 1 to 4, x2 while active | compare |
| `star_power` | number (`%.9g`) | star power amount, 0 to 100 | compare |
| `star_power_active` | int 0 or 1 | star power in use | compare |
| `meter` | number (`%.9g`) | rock meter, 0 to 2, 1.0 at line 0 | compare |
| `total_notes` | int | notes judged so far (hit or missed) | compare |
| `star_power_button` | int 0 or 1 | formats 2 and 3 (controller tapes): 1 = the star power button (BACK on the lab's guitar) is pressed in this frame; absent from `bot` tapes and from format 1 | feed |
| `whammy_raw` | int -32768 to 32767 | format 3 only (controller tapes): the whammy bar position read by the game in this frame, the controller's raw signed 16-bit axis value (the lab's right stick X); 0 when the bar is not touched by the input; star power from the whammy depends on its changes (`gameplay-guitar.md` 7, MATCH G-17) | feed |
| `tilt` | int -32768 to 32767 | format 5 only: the tilt sensor read by the game in this frame, the controller's raw signed 16-bit axis value (the lab's right stick Y); 0 when the input does not tilt. Tilt value and deploy rule: `gameplay-guitar.md` 11 (MATCH G-21, B-06) | feed |

Numbers keep the original's 32-bit float values: compare `delta`, `score`,
`star_power` and `meter` as 32-bit floats, `song_time` to 9 decimals.

## 4. Replay

Feed, per line: `delta` as the frame time, then `buttons`, `strum` and
`whammy` as the controller state for that frame (read before the song timer
advances, judged against the advanced time: `gameplay-guitar.md` section
1). Exception: in `bot` tapes the inputs of line N are judged on line N + 1
(`gameplay-guitar.md` section 2), so feed them one frame later. Start the song timer at
the lead-in, advance it by `delta` once per line, and compare every
"compare" field after the frame. A replay matches when every compared
field of every line is equal.

In `bot` tapes the inputs are the game's own autoplay pattern (it never
misses); whether the autoplay passes through the same hit-window check as a
player is `UNKNOWN`, so `bot` tapes test scoring, meter and star power, not
the window edges. Star power deploy input (button or tilt) is
not in format 1. Format 2 = format 1 + the key `star_power_button` as the last key of every line; controller tapes (every `<inputs>` other than `bot`) recorded before 2026-12-09 are format 2. A one-frame press deploys star power on that frame (MATCH G-21); formats 2 to 4 do not record tilt (format 5 does). Format 3 = format 2 + the key `whammy_raw` after `star_power_button` on every line; controller tapes recorded from 2026-12-09 on are format 3. Feed `whammy_raw` as the bar position of the frame; `whammy` (on/off) stays for comparison with format 1 and 2. A format 2 tape has no bar position: a replay of one cannot reproduce whammy star power (MATCH G-17). `bot` tapes stay format 1: the autoplay has no bar position and gains no star power from the whammy. Tapes are never converted between formats. Format 5 = format 3 + the key `tilt` after `whammy_raw` on every line; only tapes whose lab input tilts the guitar are format 5 (from 2026-12-10, 16:30: the `tilt-*` tapes). Feed `tilt` as the frame's raw tilt axis value and derive the tilt value from it (`gameplay-guitar.md` 11); a tape without the key has tilt 0 on every line. In format 4 (two players) the `p2` object of a format 5 player ends with `tilt` after `whammy_raw` the same way.


## Format 4: two players

Format 4 = the one-player line of format 1 (bot) or format 3
(controller), all keys as they are for player 1, followed by one more last
key `p2`, a JSON object holding player 2's keys of the same line:

`buttons`, `strum`, `whammy`, `judged_hit_calls`, `hit_note_events`,
`notes_hit`, `score`, `streak`, `multiplier`, `star_power`,
`star_power_active`, `meter`, `total_notes`, then on controller tapes
`star_power_button` and `whammy_raw`.

The keys are in that order, with the same types, units and replay roles as
in section 3. Each value is player 2's own status as the game keeps it,
even where the mode shares it with player 1: a shared value then shows
the same number in both places. The shared values are found from the tapes
(`gameplay-bass.md` 2). `tick`, `song_time`, `delta` and `random` are
written once, at the top level.

`judged_hit_calls` and `hit_note_events` count each player's own hits:
every judged hit of the frame, and the hit-note events raised before it, go
to the player whose note was hit.

Exception, a recording artefact (not game behaviour): until both players
have hit at least one note, all hits of a line are counted in player 1's
`judged_hit_calls` and `hit_note_events`, and player 2's are 0. The game
judges each player's hits separately from the first note; the recorder
only learns which hits belong to player 2 once it has seen hits from both
players. So when player 2 hits before player 1 has hit anything, player
2's hits show up in player 1's two counter columns, while `notes_hit`,
`streak`, `score` and `total_notes` are each player's own (example:
`dreampolice_coop-guitar-easy-bass-easy_early-miss`, 11 lines, and
`dreampolice_qp2p-guitar-medium-bass-medium_early-miss`, 55 lines, where
player 1's counters are 1 while player 1's `notes_hit` stays 0 and player
2's goes up). A replay should
compare these two columns as the sum of both players' values on lines
before player 1's first hit (or skip them there).

- Name: `<song>_<mode>-<p1 part>-<p1 difficulty>-<p2 part>-<p2
  difficulty>_<inputs>_<n>.jsonl`. `<mode>` is `coop` (game mode p2_coop), `qp2p`
  (game mode p2_quickplay, the two-player quickplay), `faceoff` or `battle`. A part is `guitar` or `bass`. Example:
  `dreampolice_coop-guitar-expert-bass-expert_bot_1.jsonl`.
- Inputs: both players are the game's autoplay (`bot`) or both are fed
  from the lab's input (controller tapes). Player 1 is controller 0 and
  player 2 is controller 1. On `bot` tapes the inputs of line N are judged
  on line N + 1 for both players (section 4).
- Mixed tapes (player 1 `bot`, player 2 controller): each player keeps the
  format of its own input. Player 1's top-level keys are format 1 (no
  `star_power_button`, no `whammy_raw`); the `p2` object is the controller
  form and ends with `star_power_button` and `whammy_raw`, parsed and fed
  exactly as in format 3 (section 3). The `<inputs>` name describes player
  2's input (example: `dreampolice_battle-guitar-expert-guitar-expert_p2-fails`,
  player 2 given no input at all, so every `p2` input key is 0 on every
  line). The bot rule follows the player, not the name: player 1's inputs
  of line N are judged on line N + 1 (its first hit, line 686, is judged
  the line after its strum on line 685), and player 2's inputs are judged
  on their own line (section 4).
- Recording conditions are as for one player (quickplay flow, frame time
  1/60 s), with the two-player mode, parts and difficulties of the name.
- Line 0 and the last line follow section 2 (one song timer for both
  players).

## Random draws

The `random` column is never compared by a replay. On one-player,
co-op, two-player quickplay and face-off tapes it is diagnostic. In
battle, the attack a player is given depends on a script's random draw
(dreampolice battle, player 1 firing its first attack on line 1340: four
lab runs with the same inputs gave Double Notes twice and Whammy twice,
each kind byte-identical with its twin), so a battle replay feeds the
`gen` values of revision 2 (below).

### Random column revisions

- Revision 1: tapes recorded before 2026-12-10 05:09 (lab build of
  that time). They never include the draws the game makes for scripts'
  random requests, so on these tapes an empty column does not mean that
  nothing was drawn. Revision 1 tapes stay valid and are never edited.
- Revision 2: tapes recorded from 2026-12-10 05:09 on. The column holds,
  in draw order, the battle draws the game makes for two script
  requests:
  - `"gen:<value>@attack"`: the pick of the attack a player is given.
  - `"gen:<value>@string"`: the pick of the fret a Broken String attack
    breaks.
  `<value>` is the generator's result for a range of n values, a number
  from 0 to n - 1. n is not written, and how the script's value is formed
  from the result (for example a lower bound added) is `UNKNOWN`. Every
  other script draw (camera, light and other stage choices) is left out:
  those values differ from run to run in the lab (dreampolice face-off
  medium-easy with no input: 789 lines of such draws differ between two
  runs whose other columns are all equal), while no compared column
  depends on them. Effect draws are not written either. The `mt` and
  `crt` entries are unchanged, and keys and every other column are
  unchanged.
- Lab (dreampolice battle, both players autoplay, 9,748 lines): 20
  `attack` draws, two on each of 10 lines (both players are given an
  attack on the same frame), and no other script draw on those lines.
  Which of the two belongs to which player is `UNKNOWN`.
- Replay of a revision 2 battle tape: when the replay's battle scripts
  ask for an attack or a broken fret, answer with the next unused value
  of that kind on the same line, in order. Other modes have no `gen`
  entries.
- A pair counts as identical only when both of its tapes were recorded
  on the same lab build, so both are of the same revision.
- Revision 2 battle pairs are the one exception to byte-identical
  pairs. The game's random sequence drifts between lab runs, so two runs
  with the same inputs can draw different `gen` values. Such a pair
  counts only when all of these hold:
  - every column except `random` is byte-identical on every line;
  - the `random` values may differ, but they give the same attacks on
    every line;
  - each tape replays identical on its own, fed its own `gen` values; if
    either one does not, the pair does not count.
  No unseeded battle pair recorded so far meets these conditions.
- Why the values drift (lab): the game draws its visual effects from the
  same generator on other threads, and on the main thread one draw (its
  purpose is `UNKNOWN`) comes on a frame that depends on host timing (dreampolice: tick 1254 in
  one run, 1372 in another). Which value a script's request receives
  then depends on host thread timing, not on the inputs.
- Tapes marked "script draws seeded by the lab": the lab answers the
  scripts' random requests from a sequence of its own, with a fixed
  seed, instead of the game's shared generator. The values in `gen` are
  the ones the game used, so the tape is self-consistent, and both
  recordings of a pair are byte-identical. The draws themselves are not
  the original's. What these tapes test is everything after the draw: a
  replay feeds the `gen` values and compares every other column as
  usual. Marked tapes:
  - `dreampolice_battle-guitar-expert-guitar-expert_p1-fire` _1 and _2.
  - `bossjoe_boss-guitar-expert_bot` _1 and _2 (boss battle, lab 2026-12-10:
    quickplay launch of `bossjoe`, venue z_hof, p1 bot, p2 the game's own
    boss bot set up by start_gem_scroller; the boss's attack picks are the
    `gen:<v>@attack` values; p1 loses at 34.5 s; p2 columns not recorded).
- Tapes marked "attack picks chosen by the lab": as above (script draws
  seeded by the lab), and in addition the first two attack picks of the
  song are values chosen by the lab instead of drawn, so that player 1's
  first attack is a chosen one (player 2's first pick is 5, Lightning,
  which only changes drawing). The chosen values are written in `gen`
  like any other. With the opponent on expert, the first pick maps to
  Lightning 0-9, Double Notes 10-19, Powerup Steal 20-29, Lefty Flip
  30-39, Broken String 40-49, Whammy 50-59; with the opponent on hard,
  Difficulty Up takes 10-19 and the rest move up by 10 (section
  `gameplay-2p.md` 3, choice of attack). Marked tapes:
  - `dreampolice_battle-guitar-expert-guitar-expert_fire-broken`,
    `_fire-whammy`, `_fire-steal` (picks 45, 55, 25) and
    `dreampolice_battle-guitar-expert-guitar-hard_fire-diffup` (pick 15),
    each _1 and _2 (once delivered).


- `crt` draws on the gameplay tapes all come from the venue's particle
  effect that a lightshow note 56 starts. Each such note gives a burst of 6
  frames with 24 draws per frame, and each draw sets the start age of one
  new particle. movinout has 14 lightshow notes 56 and 14 bursts (84
  lines, 2,016 draws; the first is on line 4390, for the note at 65,189
  ms). The bursts are the only draws of the run.
- On every burst line the score, streak, multiplier, star power, meter
  and note counts are the same as on the line before, except for the
  sustain points of a held note on 4 lines (7947, 7950, 8304, 8307).
  Those points follow the sustain rules (`gameplay-guitar.md` 4), not the
  draws.
- dreampolice has no lightshow note 56, and its revision 1 tapes have no `crt` draw.
- `mt` draws: none on any tape recorded so far.
- `gen` draws: the scripts ask for random values (for example the
  stage's camera and light choices and the battle attacks). Revision 1
  tapes hold none of them; revision 2 tapes hold the battle attack and
  broken-fret picks only (above).
- Which feature would use `mt` or a non-visual `crt` draw (for example a
  random crowd, camera or band choice) is `UNKNOWN`.
- The burst's first frame is the first frame whose song time plus one
  frame's delta reaches the note's time; this holds for all 14 notes. The
  exact offset is `UNKNOWN`: the bursts start from 6 to 17 ms before the
  note.
- Both generators keep one sequence each, shared by every user. A clean
  room that draws its visual effects from its own generator stays in step
  with the original's gameplay. Matching the `crt` values themselves
  needs the same particle effect, the same seed and the same draw order:
  `UNKNOWN` (seed not measured).

