# gd06 spec: two-player modes (face-off, pro face-off, battle)

What two players change, read from the disc's scripts and settings data
and from the game code. Each item is marked:

- **resolved from code**: exact from scripts, data or code;
- **needs lab**: not settled from code; the tape that would prove it is
  named.

Co-op (`p2_career`, `p2_quickplay`) is in `gameplay-bass.md` 2,
section 5 below and `gameplay-guitar.md` 11 (star power). Everything not listed here is as in
`gameplay-guitar.md`.

## 1. All two-player modes

- **Scroll and speed (P-01), resolved from code.** When the difficulty is
  set up for a player and `current_num_players` = 2 (or during the end
  credits), the player's `scroll_time` and `game_speed` are multiplied by
  `p2_scroll_time_factor` and `p2_game_speed_factor` (both 0.8). This is
  applied before the hyperspeed cheat factor (0.88 / 0.83 / 0.78 / 0.73 /
  0.68 for levels 1-5), which multiplies both again. Whether anything
  besides note scrolling reads these two values: needs lab.
  - Tape that would prove it: `<song>_expert_faceoff-bot`, gem positions
    at the strike line.
  - Lab (2026-12-10, `gameplay-guitar.md` 14): with two players, expert,
    gems appear 0.9173 to 0.9177 s before the note (one player 1.4173 to
    1.4177 s) and follow one table of y / scale / x against time to the
    note, the same for player 1 and player 2 (two-player quickplay) and
    in face-off; the two-player highway space differs from one player's
    (spawn y 385 vs 305).
- **Time in lead, resolved from code.** At the end of a two-player song,
  the time since the last lead change is added to the leading player's
  `time_in_lead`. That is the player recorded in
  `last_time_in_lead_player`.
  - Which player leads, and when the lead changes (score compare, ties):
    needs lab (any two-player score tape).
- **Order of the two players in a frame (from code, research 2).** Player
  2's judging runs before player 1's on every frame (it was started
  later, and the newest runs first). Sustain holds and whammy gains run
  before both, the most recently started first. Lab: the co-op scoring
  of section 5.
- **Fail protection at the start (from code, research 2).** One player
  (quickplay or career): 20 % of the song end time on easy, 10 % on
  medium, none on hard and expert (`gameplay-bass.md` 2). Co-op
  (`p2_coop`, `p2_quickplay`): 20 % when both players are on easy, 10 %
  when both are on easy or medium with at least one on medium, none
  otherwise. Every other mode has none: battle (at every difficulty,
  sudden death included), face-off and pro face-off, two-player career,
  training, tutorial, a boss battle.

## 2. Face-off (`p2_faceoff`, `p2_pro_faceoff`)

- **Fail, resolved from code.** The online result flow treats
  `p2_battle` and `p2_faceoff` as modes without a song fail.
  - Lab (`dreampolice_faceoff-guitar-easy-guitar-easy_none` _1 and _2,
    both players given no input): the rock meter does not fail a local
    face-off. Each player loses meter only on the notes of its own
    sections (player 1: notes 1 to 4, 9 to 14, 21 to ...; player 2:
    notes 5 to 8, 15 to ...; the song's player 1 section from 10,418 ms
    for 5,226 ms holds note 14 at 14,553 ms). Each miss takes 0.053
    (easy) while the meter is 0.6666 or more and 0.07155 (0.053 x 1.35)
    below it. Player 1's meter goes 0.629 (miss 7, line 1219), then
    0.55745, 0.4859, 0.41435 (miss 10, line 1363) and on down to
    -0.0149498582 (miss 16, line 1876). After that it never changes
    again, though player 1 misses 175 more notes (191 judged). The song
    plays to its end (15,648 lines) with no fail. Player 2 ends on the
    same -0.0149498582 (185 judged).
- **Sections (from code, research 2; lab above).** Only `p2_faceoff`
  has sections; in `p2_pro_faceoff` every note counts for both players.
  Each player has the song's face-off section list for that player
  (start, length). A note outside the player's sections never enters
  that player's notes: it cannot be hit, is never missed, and gives no
  score, streak or meter change. Before the player's first section, no
  note counts. The sections are applied to notes as they are prepared
  1,000 ms ahead of their gems (`gameplay-guitar.md` 13), with the same
  time offset. Gems drawn: only the player's own notes (lab below).
- **Gems drawn per player (lab, 2026-12-10).** In `p2_faceoff` each
  player's highway gets a gem only for a note inside that player's own
  sections; a note in both players' sections gets one gem on each
  highway; a note in neither section list gets none on either highway
  (not seen: the first 40 s of dreampolice have no such note). Lab:
  dreampolice, guitar expert / guitar expert, both players the game's
  autoplay, first 40 s (notes 3,473 to about 40,400 ms). Each gem is a
  child of its player's gem container (`gem_containerp1` /
  `gem_containerp2`), read from the gem element when it first moves:
  - notes only in player 1's sections: 53 gems (one per note and fret),
    all under player 1's container;
  - notes only in player 2's sections: 53 gems, all under player 2's;
  - notes in both (the sections overlap, for example player 2 15,645 ms
    for 8,878 ms and player 1 from 20,917 ms): 35 notes and frets, 70
    gems, one under each container, created on the same frame and both
    moved for 60 frames;
  - total 176 gem lives (one player expert in the same 40 s: 145); every
    gem follows the two-player expert table of `gameplay-guitar.md` 14.
  Which container is player 1's: in two-player quickplay (guitar /
  bass, expert) every guitar gem is under the container created first
  and every bass gem under the other; in face-off the gems of player 1's
  sections are under the container created first. Beat lines are under
  both containers. Sustain trails: not split.
- **Guitar audio (from code, research 2).** With two players the guitar
  track is played once per player, each copy at its own player's guitar
  volume (in face-off both copies are the guitar track). The volume is
  set to 100 on a hit and on the first-note window, and to 0 on a miss
  (not on a silent miss) and on an overstrum. On face-off section edges,
  checked once per frame right after the song clock and before judging,
  in this order: player 1 section start, player 2 section end, player 2
  section start, player 1 section end:
  - a section start brings the player back to 100 if the player was
    muted only by the other's section (not after a miss), and mutes the
    other player if the other is not in a section (remembering their
    volume);
  - a section end while the other player is in a section mutes the
    player (remembering the volume); with the other not in a section,
    nothing changes.
  Placement: both audible = player 1 hard left and player 2 hard right
  at 100; one audible = that one centred at 85 / 85; muted = 0. Ramps:
  0.0 s up, 0.02 s down. Other two-player modes: each copy at (v, v),
  no panning.
- **Score scale (from code, research 2).** Face-off scores are scaled so
  the two parts weigh the same. For each player the game computes an
  "ideal" score s from the notes that count for that player (in
  face-off, only inside its sections; only notes at or after the start
  time; points per note for the global difficulty): a counter c of
  counted notes gives x1 for notes 1 to 9, x2 for 10 to 19, x3 for 20 to
  29, then x4; each gem adds points x multiplier (32-bit float, one
  rounding per add); each sustain longer than half the song's first
  fret-bar spacing adds its points, computed from fractional beats of the
  full length and rounded half up once per note, x the multiplier. Then
  h = (s1 + s2) x 0.5, and each player's scale = h / own s (when s > 0).
  A hit adds float32(float32(float32(scale x points per note) x
  multiplier) x gems) to that player's score, so scores are fractional
  (lab: +50 gives 98.90168). Sustain points are scaled as well; the
  exact factor there is `UNKNOWN`.
- **Who wins.** Recorded per mode. Whether the winner is the higher
  score and what a tie does: `UNKNOWN`.

## 3. Battle (`p2_battle`)

**Attack list** (`battlemode_powerups`, resolved from code):

| # | name | weight / low / losing | drain_time (ms) | other |
| --- | --- | --- | --- | --- |
| 0 | `Lightning` (Amp Overload) | 10 / 0 / 0 | 7,500 | flicker 2/2/3/3 (easy..expert); fires at once |
| 1 | `DifficultyUp` | 10 / 0 / 0 | 5,000 | |
| 2 | `DoubleNotes` | 10 / 0 / 0 | 5,000 | |
| 3 | `PowerUpSteal` | 10 / 0 / 10 | 5,000 | no bolt |
| 4 | `LeftyNotes` | 10 / 0 / 10 | 5,000 | |
| 5 | `BrokenString` | 10 / 0 / 0 | 5,000 | repair 6/8/10/12; fires at once |
| 6 | `WhammyAttack` | 10 / 0 / 10 | 5,000 | repair 3/4/5/6; fires at once; no AI damage |
| 7 | `DeathLick` | 0 / 0 / 0 | 10,000 | kill rate 0.4/0.3/0.25/0.2 s; no bolt |

- **Holding attacks, resolved from code.** A player holds up to
  `max_num_powerups` (3) attacks. A new one beyond 3 replaces the newest
  held one.
  - Phrases in battle come from the song's battle-mode phrase list for
    each player's own part and difficulty, walked with the same moving
    window as single play (`gameplay-guitar.md` 13). Lab (dreampolice,
    both players autoplay on expert): the two players are given an
    attack on the same lines (10 lines in 9,748, from line 1153); what
    exactly gives the attack: `UNKNOWN`.
- **Choice of attack, resolved from code** (`battlemode_select`, one
  random integer in [0, total weight - 1]):
  - Attacks are walked in list order.
  - `DifficultyUp` is skipped when the opponent plays expert.
  - The weight used for each attack:
    - the attacker's meter (`current_health`) > 0.5: `weight`, or
      `weight_low` if the attack was the last one chosen
      (`last_selected_attack`) or is the newest one held;
    - otherwise: `weight_losing`.
  - The draw minus the running weights selects the first attack at
    which the value goes below 0. That attack becomes the new
    `last_selected_attack`.
  - With no attack of weight > 0, the result is attack 0.
  - In sudden death every choice is 7 (`DeathLick`).
- **Firing, resolved from code** (`battle_trigger_on`):
  - The newest held attack is used.
  - Its time is `drain_time` + an offset by the opponent's difficulty:
    `battle_easy_drain_offset` 0, `medium` 1,500, `hard` 3,000,
    `expert` 4,500 ms.
  - The attack script runs on the opponent. The attacker's
    `final_blow_powerup` = the attack, and `battle_num_attacks` + 1.
  - Fired with the star power input (the BACK / select button, or the
    tilt) and taking effect in the same frame: the newest held attack is
    removed and its script starts at once on the opponent; the bolt and
    highway hammer are only visual. Lab: `dreampolice_battle-guitar-expert-guitar-expert_p1-fire`
    (BACK on line 1340; `tapes.md`, script draws seeded by the lab).
- **What each attack does to the opponent's judging (from code, research
  2):**
  - Lightning: drawing only (gem flicker, highway shake). It never turns
    a hit into a miss.
  - Double Notes: every note prepared for judging after the fire (notes
    are prepared ahead of the strike line, `gameplay-guitar.md` 13) gets
    one extra fret by a fixed rule of its pattern (no random); notes
    prepared before keep their pattern. While it is on, new notes are
    not hammer-ons (`gameplay-guitar.md` 9.1).
  - Difficulty Up: switches the opponent's notes to the next harder
    chart (judging follows the new chart), back at the end.
  - Lefty Flip: drawing only; the judge's fret-to-button mapping does not
    change.
  - Powerup Steal: moves a card; no judging effect.
  - Broken String: one fret, picked at random among the unbroken ones
    (frets 1 to 3 on easy, 1 to 4 on medium, 1 to 5 otherwise), stops
    counting for the opponent: hits, misses, overstrums and the held
    frets all ignore it. It is repaired by 6 / 8 / 10 / 12 strums of that
    fret (easy to expert).
  - Whammy: all five frets stop counting until the opponent makes 3 / 4 /
    5 / 6 whammy releases (a push then a release of the analog bar).
- **Attack effects** (song times are integer ms from the song clock,
  checked every gameframe; an attack ends on the first frame with song
  time > end):
  - `Lightning`, `DoubleNotes`, `LeftyNotes`, `DifficultyUp` (resolved
    from code):
    - **Timing.** end = now + time. The same attack again while active
      adds the time to its end instead of restarting it.
    - **Lightning.** The opponent's gems flicker (flicker on / off events
      every 3 gameframes) and the highway shakes, with a 0.05 s pulse.
    - **LeftyNotes.** The opponent's lefty flag on the gems is inverted
      for the duration and restored at the end.
    - **DifficultyUp.**
      - Raises the opponent one level (easy to medium, medium to hard,
        hard to expert).
      - It waits until the opponent's `hold_difficulty_up` time has
        passed first.
      - At the end it changes back.
      - On an expert opponent it acts as `DoubleNotes`.
    - What these do to judging: "What each attack does to the
      opponent's judging" above. The rule that adds the extra fret of a
      double note: `UNKNOWN` in this file.
  - `BrokenString` and `WhammyAttack` (resolved from code, partly):
    - The opponent gets a repair count (the table's per-difficulty
      value).
    - `WhammyAttack` also sets frets in `broken_string_mask`.
    - Each whammy "repair" step lowers the count by 1. Another whammy
      attack while one is active adds its repair amount, while the
      count is < 15.
    - What counts as one repair step (whammy travel) is native: needs
      lab.
  - `PowerUpSteal`: the opponent's `stealing_powerup` counter rises
    during the steal animation (resolved from code). Which held attack
    moves and where it goes is in the animation script, not decoded:
    needs lab (`battle-bot`).
  - `DeathLick` (resolved from code):
    - Spawned only in sudden death.
    - The victim's meter drops by one crowd decrease
      (`CrowdDecrease`) every kill-rate seconds of its difficulty: 0.4
      easy, 0.3 medium, 0.25 hard, 0.2 expert (in a boss battle the
      caller's rate). This runs until the meter is <= 0.
    - A second death lick while one runs halves the current interval.
    - The size of one crowd decrease: needs lab.
- **Meter and fail, resolved from code.**
  - The battle meter uses the guitar gains and losses (P-05).
  - **A player's meter reaching 0.** This is the song-fail event. In
    `p2_battle` it ends the song as a battle won (`battle_win` = 1)
    instead of a fail, and the other player wins. Which player
    "failed" is the one whose meter reached 0 (native check per
    player).
  - **The song ends with nobody at 0: sudden death.**
    - Each player's held attacks and meter are saved, and the held
      attacks are cleared.
    - `battle_sudden_death` = 1, and the song is played again.
    - Saved attacks are restored at the start.
    - In it, every awarded attack is `DeathLick` (the random value is
      still drawn first).
    - Details (from code, research 2, and lab): the song restarts with
      the 3.0 s fast intro (song time from -3.0 s); score, multiplier,
      star power and the phrase windows start over; each meter continues
      from its value at the song end. The held cards are taken away at
      the song end and given back, in their slots, at the intro's HUD
      move (lab, both players autoplay: p1 [5, 0, 5] and p2 [2, 5, 5],
      emptied at 241.78 s, back at song time -0.400 s). Attacks in
      flight are not carried over. The first fail ends it, the winner
      chosen on meter (player 2 when its meter is higher, otherwise
      player 1). A replay that again reaches its end with no fail starts
      sudden death again, with no limit.
    - When the song clock stops at the song end with no fail: with the
      song-won frame S, the clock steps on S+1 to S+365 and first holds
      on S+366 (a 0.1 s wait whose start frame is not counted, then a
      6 s wait whose start frame is counted); there is no 8 s
      transition on this path. Lab: the bot battle tapes (`tapes.md`
      2).
  - Lab (`dreampolice_battle-guitar-expert-guitar-expert_p2-fails` _1
    and _2, player 1 bot, player 2 given no input): player 2's meter
    first reaches 0 or less on line 1050 (9.51666758 s). The song then
    ends with the one-player "song won" transition: the song clock steps
    for 480 more lines and first holds on line 1531 (17.516667997 s),
    8.0 s later (`tapes.md` 2). Which player the game shows as winner:
    `UNKNOWN` (not in the tape). Sudden death: the bot battle tapes
    (both bots to the end; `tapes.md` 2).

### 3.1 Boss battle (`boss_battle` 1)

Player 1 plays its part; player 2 is the boss, the game's own bot on the
rhythm part, with the song's boss table (`bossjoe`: `Boss_Joe_Props`).
Resolved from code (gameplay-notes-r2.md, Notes round 30); checked on the
`bossjoe_boss-guitar-expert_bot` tapes.

- **Picks.** Every star-phrase pick is `bossbattle_select`, for both
  players, each when its own phrase gem is made (as in battle):
  - only the boss table's attacks count (Joe: Lightning, DifficultyUp,
    DoubleNotes, BrokenString, WhammyAttack);
  - DifficultyUp is skipped when the other player is on expert;
  - `weight_low` for the drawer's last selected attack and its newest
    held card, `weight` otherwise; no losing weight, no meter test;
  - one draw in [0, total - 1], walked in list order.
- **The boss's input.** Its checker sets a pattern, a strum and a hold
  time when each note reaches the early edge (check_time_early x 1000 +
  input_offset). They reach the boss's controller at the start of the next
  frame, so the boss is judged one frame later, as the autoplay
  (`gameplay-guitar.md` 2).
  - HOPO notes are tapped while a counter is below 4 (counter + 1); the
    5th is strummed and the counter goes back to 0. Other notes are
    strummed.
  - A note with any entry marked -2 is not strummed (`UNKNOWN` what
    writes -2).
  - The frets are held 1.0 s, or the note's longest length (ms) x 0.001 +
    1.0 s when over 60 ms. The time loses each unpaused frame's song step;
    at 0 or less the frets are released.
- **The boss's repairs** (song ms; tests strict; both timers 0 at song
  start):
  - Whammy: one repair step each time more than `WhammySpeed` has passed
    since the last one. Joe: 1125 / 875 / 550 / 375 ms (easy..expert, at
    `current_difficulty`).
  - Broken String, while no Whammy attack is on it: every broken fret
    pressed once each time more than `BrokenStringSpeed` has passed
    (Joe 1175 / 900 / 670 / 425 ms); the press is judged on the next
    frame.
- **When the boss fires** (counted in frames):
  - Holding 0 cards keeps a counter at 100. Holding 1: each frame the
    counter goes down by 1; on the frame it is already 0, the card is
    fired. Holding 2: the newest is fired at once. The counter is not
    reset while a card is held.
  - The check runs before the boss's own input step and before player
    1's. A card given by the boss's hit on frame A is first seen on A + 1
    and fired on A + 101. A second card given on Y is fired on Y + 1.
  - The fire works as player 1's (section 3, firing): the newest card's
    attack starts at once on player 1, before player 1's input step of
    the same frame, so player 1's judge on the fire frame already has it.
    Drain time = the attack's `drain_time`, no difficulty offset.
  - After a fire nothing more is checked that frame.
  - Tape: card on line 1453, Whammy fired on 1554, player 1's note
    judged on 1554 is a miss.
- **Player 1's KO** (meter 0 or less): the song-fail event, not a battle
  win.
  - On the KO frame F the game pauses. The boss branch preloads
    `Player2_wins`, shows "<boss name> Rocks!" and waits 0.2 s (follows
    slow motion; counts the frame step while paused).
  - At 1/60 s the wait ends on F + 12 (at 1/30 s on F + 6). Then: unpause
    and the 8,000 ms song-lost transition.
  - The song clock holds on F + 1 to F + 12, steps on F + 13 to F + 492
    and holds from F + 493. Tape: F = 2040, held 2041-2052, steps
    2053-2532.
  - The highway prepass and background viewport stay on (a fail outside
    a boss battle turns them off).
- The tape's hit counters (`judged_hit_calls`, `hit_note_events`) count
  the boss's hits too (`tapes.md` 1).

## 4. Co-op modes and star power in `p2_coop`

- **Which path sets which mode, resolved from code.** The local
  multiplayer menu's co-op choice sets `p2_quickplay` (with
  `current_num_players` = 2); co-op career sets `p2_career`; the online
  lobby sets `p2_coop`, and so does a debug player-mode toggle. No local
  menu path sets `p2_coop`.
- **Star power in `p2_coop`, resolved from code.** A press takes the
  co-op prompt path (`gameplay-guitar.md` 11) but not the both-ready
  activation. Only in a network game does an accepted press also notify
  the other side (and block the next attempt for 30 frames); the network
  message then starts star power for both players at once if neither has
  it running, so online one press is enough. Played offline, `p2_coop`
  never deploys. Lab: `dreampolice_coop-guitar-expert-bass-expert_sp-presses`
  shows no deploy.

## 5. Co-op scoring (`p2_career`, `p2_coop`, `p2_quickplay`)

Resolved from code and checked on
`dreampolice_coop-guitar-expert-bass-expert_bot`:

- Per player: a hit raises the hitting player's own run, notes hit and
  total notes; none of these is shared.
- **A miss breaks both streaks, resolved from code (research 4).** In
  these three modes, with both players present, a missed note (a note
  that passes the window, or a wrong strum that counts as a miss) adds 1
  to the missing player's own total notes and then sets both players'
  runs to 0. An unnecessary note (overstrum with nothing to hit) also
  sets both runs to 0 and changes no note count. Nothing else of the
  partner changes: not its notes hit, not its total notes, not its meter,
  not its score or star power. In every other mode (one player, face-off,
  battle) only the missing player's run is reset.
  - Multiplier-off cue: the combined run before the miss (player 1's run
    + player 2's) picks the cue: >= 30 the 4x-off cue, >= 20 the 3x-off
    cue, >= 10 the 2x-off cue, < 10 none. In these modes the cue is
    started twice, once for player 1 and once for player 2, whoever
    missed (one player: once, for that player, from the own run).
  - Lab: `dreampolice_qp2p-guitar-medium-bass-medium_early-miss` (no
    player 1 input): 21 lines where player 1's miss (total notes +1)
    sets player 2's streak to 0 with player 2's notes hit, total notes
    and meter unchanged (line 1402: p2 streak 1 -> 0; line 2261: 17 ->
    0). The `coop` tapes have no miss while a streak is running.
- Multiplier of a hit, with both players present: from the sum of both
  players' runs, read after the hitter's own run went up for this hit: 1
  when the sum is < 10, 2 when < 20, 3 when < 30, else 4; doubled while
  the hitter's star power is running. Score added = gems x points per
  note (50 on expert) x that multiplier.
- Sustain points use the sustain player's own run only (same 10 / 20 /
  30 steps, x2 in star power), with no co-op sum.
- Order in a frame: p2 is judged before p1 when both hit, so a hit's
  multiplier includes the hits judged earlier in that frame. Line 777:
  p2's note +50 (p1 run 3 + p2 run 6 = 9, x1), then p1's note +100 (4 + 6
  = 10, x2); p1-first would give p2 +100. Line 895: p1 2 gems +300 (10 +
  11 = 21, x3), p2 +150 (9 + 11 = 20, x3). Line 986: p1 1 gem +200 (14 +
  16 = 30, x4). p1's sustain pays on lines 902-918 are +4 per 2 points
  (x2 from p1's own run of 10; the sum 21 would give x3). What sets the
  order: `UNKNOWN`.
- The tape's per-player `multiplier` column is the HUD's value from that
  player's own run (p2 shows 2 from line 882, own run 10, sum 18; p1 2
  from line 895 while its hits there score x3), not the co-op scoring
  multiplier.
