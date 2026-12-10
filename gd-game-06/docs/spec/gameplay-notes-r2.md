# gd06 gameplay notes, research 2 (round 2)

Notes for merging into `gameplay-guitar.md` and `MATCH.md`. Each value is
exact from the code and the disc data, or written `UNKNOWN`.

## C. G-24: rock meter gain when a sustain is released early

The quantity compared is the countdown (`gameplay-guitar.md` 4, step 3),
as a share of its own start value; short / long is decided by the
countdown's start value, not by the chart length.

- Start value: the note's chart length - S (the countdown's value at the
  strike), kept unchanged for the whole sustain.
- Countdown step: each counting frame the countdown loses
  `current_deltatime` x 1000 in one fused 32-bit float multiply-subtract
  (one rounding); it ends the sustain when it is <= 0.
- On the release frame: share = float32(countdown left / start value),
  then float32(share x 100.0).
- Threshold: `whammy_min_hold_pct_short` (35.0) when the start value is
  < `whammy_min_hold_mute_ms` (750.0, strict "<"); otherwise
  `whammy_min_hold_pct` (10.0). All three are disc globals read at the
  strike.
- The meter gains (the note's `health_change_good_*`) when the scaled
  share <= the threshold ("<=", 32-bit floats); above it, there is no
  gain.
- `whammy_cutoff` (1,100) is not used by this rule.

Check against the probe tapes (countdown modelled as in `gameplay-guitar.md` 4;
frames with the meter already at 2.0 left out):

- dreampolice expert, S 108.5: 159 of 159 releases match (split at chart
  length 858.5).
- kingofrock expert: 157 of 157 sustains (notes of 306 ms and up) match
  for every S in 151.5 to 159.0. The (901, 909] ms split is the 750 ms
  start value with S in that range. The notes of 300 to 305 ms are not
  sustains, because they gain at the strike.
- completecontrol expert, S 88.5: 161 of 161 releases inside run 1
  match; the 837 ms note at share 0.3320 (start 748.5 < 750, so 35%)
  gains.
- The "contradicting" 787, 878 and 887+ ms notes come after the song
  restarted. From tick 7,4xx in `completecontrol_expert_sustain-pct_1`,
  the song time restarts near 4.5 s, `notes_hit` reads 0, and the meter
  falls below 0. Those notes were never struck, so they are not
  evidence. 40 further releases in the side json lie past the tape's end
  (tick 9,459).
