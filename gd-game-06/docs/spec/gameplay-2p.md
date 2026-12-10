# gd06 spec: two-player modes (face-off, pro face-off, battle)

What two players change, read from the disc's scripts and settings data
and from the game code. Each item is marked:

- **resolved from code**: exact from scripts, data or code;
- **needs lab**: not settled from code; the tape that would prove it is
  named.

Co-op (`p2_career`, `p2_quickplay`) is in `gameplay-bass.md` 2 and
`gameplay-notes-r2.md` B. Everything not listed here is as in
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
- **Time in lead, resolved from code.** At the end of a two-player song,
  the time since the last lead change is added to the leading player's
  `time_in_lead`. That is the player recorded in
  `last_time_in_lead_player`.
  - Which player leads, and when the lead changes (score compare, ties):
    needs lab (any two-player score tape).

## 2. Face-off (`p2_faceoff`, `p2_pro_faceoff`)

- **Fail, resolved from code.** The online result flow treats
  `p2_battle` and `p2_faceoff` as modes without a song fail.
  - Whether the rock meter can fail a local face-off: needs lab (tape
    `<song>_expert_faceoff-miss-all`, player 1 missing everything).
- **Turn and section switching, needs lab.** Each player has a separate
  face-off note array and an iterator state: `faceoff_note_array_pN`,
  `faceoff_note_time_pN`, `faceoff_time_offset_pN`, and a second set
  `faceoffv_*` with `faceoffv_note_on_pN`. These come from the song's
  face-off sections. The rule that switches play between the players is
  native code and was not decoded.
  - Tape: `<song>_expert_faceoff-bot` (both players bot), with
    per-player `notes_hit` and judge calls on every line.
- **Scoring and who wins, needs lab.** The winner is recorded per mode
  (`faceoff_wins` / `faceoff_loses`, `pro_faceoff_*`). Each player
  scores as in `gameplay-guitar.md`. Whether the winner is the higher
  score and what a tie does: not decoded.
  - Tape: the bot face-off tape plus a one-player-misses variant.
- **Pro face-off.** Differences from face-off: needs lab.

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
  - What awards an attack (the battle star phrases): native, needs lab
    (tape `<song>_expert_battle-bot`, first awarded line).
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
  - What input fires it (deploy input as G-21): native, needs lab.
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
    - **What the native code does with these flags**: needs lab, the
      `battle-bot` tape. That covers how double notes are made, and how
      "harder" notes are chosen.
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
    - In it, every awarded attack is `DeathLick`.
  - Needs lab: `<song>_expert_battle-p2-fails` (P2 missing everything:
    win frame and winner), and a sudden-death tape (both bots to the
    end).

## 4. Co-op star power in `p2_coop` (left from case B)

`p2_coop` takes the co-op prompt path at the press, but not the
both-ready activation. What activates star power there is `UNKNOWN`:
not found in the deploy code, so needs lab (a `p2_coop` tape with both
players deploying).
