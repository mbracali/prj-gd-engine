# gd06 gameplay notes (research 2, for merging into `gameplay-guitar.md`)

Findings from the game binary and the disc scripts for gate 5 items G-28,
G-21 and G-34. Values are exact; what is not known is written `UNKNOWN`.
Evidence: `research/GAMEPLAY_R2_EVIDENCE.md` (not committed).

## 1. G-28 Rock meter on a miss, and fail

The meter (`current_health` in the player status, a 32-bit float) starts a
song at 1.0. On a miss, in this order:

1. No change at all when any of these holds: player 2 while the
   `new_net_logic` global is set; `cheat_nofail` is 1 outside a network game
   and outside `p1_career`, `p2_coop` and `p2_battle`; the game mode is
   `tutorial` or `training`; `crowd_debug_mode`, `end_credits` or
   `use_character_debug_cam` is 1. The grace test (2) comes next, then: no
   change when the meter is already <= 0 (except in `p2_career`, `p2_coop`
   and `p2_quickplay`).
2. Low-meter grace (easy and medium only): no change when
   float(song time in seconds x 1000) < `health_invincible_time` (ms) and
   the meter <= float(`health_invincible_minimum` x 0.02) = 25.0 x 0.02 =
   0.5. `health_invincible_time` = song end time x
   `health_invincible_time_percentage_easy` (20.0) / 100 or `_medium`
   (10.0) / 100, set at song start for `p1_quickplay` / `p1_career`
   (not in a boss battle or sudden death), and for `p2_coop` /
   `p2_quickplay` when both difficulties are easy (20) or both are easy /
   medium (10); 0 otherwise.
3. Factor k by the meter before the miss: meter <= `crowd_poor_medium`
   (0.6666) gives k = `health_change_red_multi` (1.35); meter >=
   `crowd_medium_good` (1.3333) gives k = `health_change_green_multi`
   (0.85); otherwise k = 1.0.
4. Loss L = `health_change_bad_<difficulty>` (`health_change_bad_battle_<d>`
   in `p2_battle`), for player 2 by `current_difficulty2`. In a boss
   battle, player 1 uses `health_change_bad_boss_<d>` x k; player 2 (the
   boss) uses meter - float32(boss `losspernote` x 0.02) with no factor.
   With `debug_forcescore` not `OFF` the meter is then overwritten with a
   fixed debug value.
5. New meter = float32(float32(L x k) + meter): two roundings to 32-bit
   float, the product first. Example, expert (L = -0.048), no input, from
   1.0: 0.952, 0.904, ..., 7th miss 0.6640002, then with k = 1.35:
   0.5992001, ..., 17th 0.0160002, 18th -0.0487998 (the dreampolice
   none-fail tape).

Fail: after the update, the song fails when the new meter is **<= 0**
(a meter of exactly 0 fails) and `viewercam_nofail` is 0. This holds in
`p1_career`, `p1_quickplay`; in `p2_career`, `p2_coop`, `p2_quickplay`
the test is float32((meter p1 + meter p2) x 0.5) <= 0 after the update.
`p2_battle` has its own rule (not covered here).

## 2. G-21 Star power deploy (button and tilt)

Checked once per frame per player while the deploy check is active:

- Required: `star_power_amount` >= 50.0 (in `p2_battle` and boss battles
  this requirement is skipped).
- The controller is read as one of two kinds. Kind A (controller index
  >= 4, or a controller whose device type value is 8): tilt or `select`
  (BACK). Kind B (every other controller): any of `up`, `down`, `left`,
  `right`, `select` pressed deploys. Which physical devices report type 8:
  `UNKNOWN`.
- Tilt (kind A only): the tilt value is 0.0 unless the device reports a
  tilt sensor, then it is the sensor reading. Each frame the tilt value
  <= the player's `star_tilt_threshold` (16.0) adds 1 to a counter; a
  value above it resets the counter to 0. When the counter reaches
  `star_power_trigger_frames` (3), star power deploys and the counter is
  reset. Sensor reading units and the direction of "up": `UNKNOWN`.
- The button deploys on the frame it is pressed (no frame count), the
  same deploy as the tilt.

## 3. G-34 Practice speed

`menu_choose_practice_speed_set_speed` sets `current_speedfactor`:

| Option | `current_speedfactor` | `PitchShiftSlow1.pitch` |
| --- | --- | --- |
| FULL SPEED | 1.0 | 1.0 |
| SLOW | 0.8 (float 0.800000011920929) | 1.25 |
| SLOWER | 0.6666667 (float 0.6666667461395264) | 1.5 |
| SLOWEST | 0.5 | 2.0 |

- Song timer: at song start the game calls `SetSlomo` with
  `current_speedfactor` (after the setup at 0.001). The frame delta is
  float32(clamped frame time x slow-motion factor), the factor taken at
  the start of each frame; the game time (`current_time`) adds that
  delta in double each frame. So the timer runs at the speed factor.
- Judge window: at gem scroller start, `check_time_early` (0.116) and
  `check_time_late` (0.1) are multiplied by `current_speedfactor` into
  the player status, so the window in song seconds is scaled by the
  factor (the same window in wall-clock time).
- Both are scaled. Audio: `setslomo_song` sets the pitch of the song,
  guitar, extra and crowd streams to slomo x 100 (percent), with the
  `PitchShiftSlow1` effect at the pitch above.
