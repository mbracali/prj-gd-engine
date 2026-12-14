# gd06 spec: bass and two-player play

What changes when the player plays the bass part, and when two players
play together. Everything not listed here is as in `gameplay-guitar.md`.
Sources: the game's script and settings data on the disc, and lab tapes
(`tapes.md`). Lab-measured items name their tape.

## 1. Bass (one player)

- Chart: the bass player plays the song's `rhythm` charts (per
  difficulty, for example `<song>_song_rhythm_Expert`) and the `rhythm`
  star phrases. With co-op note tracks (section 2) the co-op charts are
  used instead.
- Note masks: the same five frets and the same flag bit 0x20 as guitar.
  dreampolice expert bass has 1,030 notes, single frets and chords, and no
  separate open-note value. Open notes: none on the disc charts checked
  (`UNKNOWN` for songs not checked).
- Song end time E (`gameplay-guitar.md` 8) uses the expert guitar and
  expert rhythm charts whatever part is played, so a bass player gets the
  same song-end frames as a guitar player.
- Band: in one-player play the bass player's character is the bassist. If
  the song's data says it has a rhythm guitar track, the band's bassist
  animates from the song's `aux` chart instead (animation only).
- Wrong-note sound: chosen by part (sound only, no gameplay value).
- Hit window, HOPO rules, sustains, scoring, multiplier, star power gain
  and drain, rock meter: no separate bass values were found in the
  settings data. Whether the engine treats bass the same: measured by the
  bass tapes (`dreampolice_rhythm_expert_bot` and
  `dreampolice_rhythm_expert_perfect`, in the queue). Until those match:
  `UNKNOWN`.
- From code (B-01 to B-08, resolved from code as far as it goes):
  - The per-frame judge, sustain, rock meter and star power code reads no
    part value; nothing in it branches on guitar versus bass.
  - The part (`part`) is read only to build the chart's array name
    and to pass it on in events (miss sound, animation). So the bass
    rules are the guitar rules of `gameplay-guitar.md`, on the `rhythm`
    chart: hit window, HOPO (the `hammer_on_tolerance` per fret bar),
    chords, scoring, sustains and whammy, star power, rock meter and
    stars.
  - What the bass tapes above must show: identical behaviour to the
    guitar rules on the rhythm chart. That is needs lab for B-01 to
    B-08 until they replay.

## 2. Two players together (co-op and co-op quickplay)

Settings data and scripts (the native parts are marked `UNKNOWN`):

- Charts: the guitar player uses the `guitarcoop` charts and the bass
  player the `rhythmcoop` charts when the song's data asks for co-op note
  tracks; otherwise the normal guitar and `rhythm` charts.
- Star power is shared by giving in co-op quickplay (`p2_quickplay`) and
  `p2_coop`: every star power gain goes to both players. This covers a
  completed phrase and the whammy gain (the gain is added to player 1 and
  to player 2). In co-op career (`p2_career`) nothing is shared: each
  gain goes only to the player who earned it (the disc's
  `increase_star_power` lists only `p2_coop` and `p2_quickplay`).
- Whammy gain in co-op: 2.5 x (frame delta / beat), not 3.3333 (one
  player: `gameplay-guitar.md` 7).
- Drain while active in co-op quickplay (`p2_quickplay`) and `p2_coop`:
  16.6666 units per measure (one player and co-op career `p2_career`:
  12.5; the disc's `star_power_activate_and_drain` lists only `p2_coop`
  and `p2_quickplay`), applied each frame as rate x frame delta / measure
  time. Star
  power ends when the amount reaches 0 or less (set to 0).
- Deploy: a co-op setting gives 1,000 ms (`star_power_coop_trigger_ms`).
  How it is used is `UNKNOWN`: most likely the window in which both
  players must deploy, not confirmed. Online, a deploy request blocks the
  next one for 30 frames.
- Ready check: in co-op the "star power usable" check runs every frame
  with no per-player gate.
- Fail protection at the start ("invincible time", a share of the song
  end time E during which the meter cannot fail the song):
  - one player, quickplay or career, not a boss battle or sudden death:
    20 % of E on easy, 10 % on medium, none on hard or expert;
  - co-op: 20 % of E when both players are on easy, 10 % when both are on
    easy or medium with at least one on medium, none otherwise.
  How the meter behaves during that time (lab, 2026-12-10; code reading
  in `gameplay-notes-r2.md` Round 24 (d)): misses still lower the meter
  while it is above 0.5; a miss that finds it at or below 0.5 leaves it
  unchanged until the invincible time ends.
  - `dreampolice_coop-guitar-easy-bass-easy_early-miss` _1/_2 (both
    players give no input before 30 s, then play every note): the shared
    meter falls to 0.485900164 on line 1011 (8.87 s) and stays there
    through every miss up to 30.13 s; the song is won (meter 2 at the
    end).
  - `dreampolice_qp2p-guitar-medium-bass-medium_early-miss` _1/_2 (player
    1 no input before 30 s, player 2 none before 15 s): player 2's meter
    stops at 0.472674698 (line 1193, 11.9 s); player 1's reaches
    0.472674698 on line 1363 (14.73 s), is unchanged by its misses up to
    line 1902 (23.717 s), then drops again on line 1928 (24.150 s,
    0.436629713) and 1954, 2261, 2287. So the medium/medium invincible
    time ends between song time 23.717 and 24.150 s (10 % of E; the
    song's last note is at 239.036 s). Both players finish the song.
- Song end: the song-end script waits for the last player to finish (in
  co-op, player 2's script waits for player 1). The "song won" event is
  broadcast once both have finished.
- Rock meter in co-op (shared or per player, gain and loss values),
  fail rule, and score (shared band score or per player, multiplier
  sharing): `UNKNOWN`. These are native; no setting found. To measure:
  a two-player lab tape (the lab does not run two players yet).
