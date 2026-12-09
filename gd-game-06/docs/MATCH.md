# gd06 match table (Guitar Hero: Aerosmith, Xbox 360)

One row per gameplay rule. **Original** = the value proven on this disc /
executable (`docs/binary-manifest.json`) in phase 1, session 1
(2026-12-09), or `UNKNOWN`. A value read from the disc's scripts is proven
as data; how the executable's note judge applies it (edges inclusive or
not, order of checks) stays `UNKNOWN` until a phase 3 tape confirms it.
Rows marked "Lab" add what the research lab measured in session 2
(2026-12-09) from the original executable running one quickplay song
(dreampolice, guitar, expert) under the title's own autoplay with a fixed
1/60 s frame time; the two recorded tapes are byte-identical
(`~/.local/share/gd-engine/tapes/gd06/dreampolice_expert_bot_1.jsonl` and
`_2.jsonl`, 15,648 lines each). The autoplay never misses, so miss, fail
and window-edge rules are not covered by these tapes.
**Ours** and **Test** are filled by the clean room. **Status** is `UNKNOWN`
for every row until the comparison phase.

Instruments in this game: lead guitar and bass (in co-op: lead and
bass/rhythm). There are no drums or vocals to play. The disc's scoring and
star power scripts work per player and never test the part; a part-specific
rule inside the executable is not excluded (`UNKNOWN`). Times in ms unless
said. "Speed factor" = the practice speed (1.0 in normal play).

## Guitar (lead)

| ID | Instrument | Rule | Original | Ours | Test | Status |
| --- | --- | --- | --- | --- | --- | --- |
| G-01 | Guitar | Hit window, early | 116 ms x speed factor (`check_time_early` 0.116 s). Lab: the player state holds 0.116 s during an expert song (`check_time_early`). Lab (controller tapes, dreampolice expert, isolated notes): a strum on a frame whose song time is 0.049998 s before the note hits, 0.050998 s before misses (6 hit at -49.998 to -46.3 ms, 5 missed at -50.998 to -55.997 ms): the early edge is note - 0.050 s = note - (0.116 - 0.066) (G-04). | UNKNOWN | UNKNOWN | UNKNOWN |
| G-02 | Guitar | Hit window, late | 100 ms x speed factor (`check_time_late` 0.1 s). Lab: the player state holds 0.100 s during an expert song (`check_time_late`). Lab: 0.165669 s after the note hits, 0.166669 s after misses (hits up to 165.669 ms, misses from 166.669 ms): the late edge is note + 0.166 s = note + (0.100 + 0.066) (G-04). A note not struck by then is missed on the first frame past note + 0.166 s (G-25). | UNKNOWN | UNKNOWN | UNKNOWN |
| G-03 | Guitar | Window edges inclusive or exclusive | Lab: early edge between -50.998 and -49.998 ms, late edge between 165.669 and 166.669 ms; at 1/60 s frames no frame fell within 1 ms of either edge, so inclusive or exclusive stays UNKNOWN. | UNKNOWN | UNKNOWN | UNKNOWN |
| G-04 | Guitar | Platform timing offsets | input -66 ms, gem -66 ms (`xenon_input_offset`, `xenon_gem_offset`); how applied UNKNOWN Lab: the input offset shifts the hit window later by 0.066 s: hit when (song time - note time) is from -0.050 to +0.166 s (G-01, G-02); the gem offset is not measured here. | UNKNOWN | UNKNOWN | UNKNOWN |
| G-05 | Guitar | HOPO threshold (time between two notes) | per beat: (next beat line - this beat line) / `hammer_on_measure_scale` x integer part of (time-signature denominator / 4); scale = the song's value, else 2.95. Lab: confirmed for 4/4: the player's tolerance equals the beat length in whole ms / 2.95 (436 ms beat: 147.7966 ms; 446: 151.1864; 442: 149.8305; 427: 144.7458). The beat used is the beat at song time + the scroll time (2.5 s on expert), i.e. the beat where the gem entering the highway sits. | UNKNOWN | UNKNOWN | UNKNOWN |
| G-06 | Guitar | HOPO decision (which notes are hammer-ons: gap compare `<` or `<=`, same-fret, chords) | UNKNOWN. Lab (movinout expert, meter held full, 1,172 notes, unstrummed notes with the frets pressed on the note's frame): after a hit note, a single-gem note on a different fret with gap 182-191 ms (beat 0.49 s) is a hammer-on (304 of 304 hit unstrummed); the same fret as the previous note is not (57 of 59 missed); chords are not (86 of 88 missed); notes flagged with chart bit 0x20 are not (8 of 8 missed); after a missed note the next unstrummed note is missed except the same fret. Gaps 278-371 ms: mostly not (29 missed, 4 hit). The exact gap threshold and compare: UNKNOWN (between 191 and 278 ms at this tempo) | UNKNOWN | UNKNOWN | UNKNOWN |
| G-07 | Guitar | HOPO hit window | UNKNOWN (`hammer_time_early` / `_late` 0.116 s are on the disc; no script reads them, use UNKNOWN) | UNKNOWN | UNKNOWN | UNKNOWN |
| G-08 | Guitar | Strum / fret timing tolerances | UNKNOWN (disc values: `strum_before_forming` 0.034 s, `form_before_strumming` 0.025 s, `ignore_strums_after_hammers` 0.05 s, `split_late_percent` 0.5; use UNKNOWN) | UNKNOWN | UNKNOWN | UNKNOWN |
| G-09 | Guitar | Chord rules (all frets required, extra lower frets allowed or not) | UNKNOWN | UNKNOWN | UNKNOWN | UNKNOWN |
| G-10 | Guitar | Note mask bit 5 (value 32, 6,095 notes) | UNKNOWN | UNKNOWN | UNKNOWN | UNKNOWN |
| G-11 | Guitar | Base note score | 50 points per note at every difficulty (`points_per_note`), x the multiplier at the hit. Lab: confirmed: every single-gem hit paid 50 x the multiplier (658 hits, dreampolice expert). | UNKNOWN | UNKNOWN | UNKNOWN |
| G-12 | Guitar | Chord score | UNKNOWN (the base-score count adds 50 per **gem** of a chord; whether play does the same is UNKNOWN). Lab: 50 per **gem**: a 2-gem chord pays 100 x the multiplier. | UNKNOWN | UNKNOWN | UNKNOWN |
| G-13 | Guitar | Sustain score | base-score count: 25 points per beat held (`points_per_note_per_beat`), the sustain first shortened by 0.25 beat (`whammy_shorten`), only sustains longer than half a beat, only when the song's gem-filler switch is on (where it is set: UNKNOWN); per beat = the beat lines' spacing. Live awarding (per frame, rounding): UNKNOWN. Lab (play): a sustain held to its end pays 25 points per beat of the note's full chart length (not shortened by 0.25 beat), once per note whatever its gem count, x the multiplier; paid in integer steps while held (at x1 the first step came 7 frames after the strike, then +2 every second frame, in the frames recorded); totals seen: 1.5 beats 36-38, 1 beat 24-25, 1.75 beats 42-44, 2 beats 48 (1-gem and 2-gem alike). A 0.125-beat note pays 0. Per-frame formula, rounding and the minimum length that pays: UNKNOWN. | UNKNOWN | UNKNOWN | UNKNOWN |
| G-14 | Guitar | Multiplier steps | streak 0-9: x1, 10-19: x2, 20-29: x3, 30 and more: x4. Lab: confirmed, and the multiplier is taken after the hit's streak increment: the 10th, 20th and 30th notes of a streak already pay x2, x3, x4. | UNKNOWN | UNKNOWN | UNKNOWN |
| G-15 | Guitar | Multiplier in star power | the step above x 2 (so x2 / x4 / x6 / x8) Lab: confirmed x8 while active at a x4 streak (controller tape, star power deployed on line 3100: multiplier 4 to 8 on that line, back to 4 on the line star power ends). | UNKNOWN | UNKNOWN | UNKNOWN |
| G-16 | Guitar | Streak | +1 per note hit; a missed note sets it to 0; the `unnecessary_note` event sets it to 0 (which inputs raise that event: UNKNOWN) | UNKNOWN | UNKNOWN | UNKNOWN |
| G-17 | Guitar | Whammy on sustains (detection) | whammying on frame N = the dead-zoned bar position (dead zone 4,224 to 8,064 raw units, rescaled) changed by more than T (0.234 to 0.301) since frame N - 5; a still bar never counts; the autoplay's whammy flag gives no position (`gameplay-guitar.md` 7). Exact dead zone, T, and frames-or-time: UNKNOWN | UNKNOWN | UNKNOWN | UNKNOWN |
| G-18 | Guitar | Star power: phrase completed | +25 (of 100) when every note of a phrase is hit (`star_power_sequence_bonus`), not while star power is active; +0 per star note (`star_power_hit_note_score`). Lab: confirmed +25 per completed phrase (0, 25, 50, 75, 100 at the 33rd, 93rd, 205th and 239th notes of dreampolice expert); phrases completed at 100 still count in `sp_phrases_hit` (10 of 10) without raising the meter above 100. | UNKNOWN | UNKNOWN | UNKNOWN |
| G-19 | Guitar | Star power: whammy gain | + 3.3333 x frame time / beat length (fret-bar spacing) on each whammying frame (G-17) while a star-phrase sustain is held; not while active; cap 100; counted at once, not held until the phrase completes. Lab: 0.1271 / 0.1283 / 0.1292 per frame at 437 / 433 / 430 ms beats | UNKNOWN | UNKNOWN | UNKNOWN |
| G-20 | Guitar | Star power: limits | capped at 100; "ready" at 50 or more; no gain in battle mode or a boss battle. Lab: never above 100. Star power is set to 0 when the song ends. | UNKNOWN | UNKNOWN | UNKNOWN |
| G-21 | Guitar | Star power: deploy | UNKNOWN (button / tilt; disc values `star_tilt_threshold` 16.0, `star_power_trigger_frames` 3, saved tilt position per controller default -1.0). Lab: the title's autoplay with its star-power switch on never deployed star power in this song (score and meter identical to the run without it); the player deploy rule stays UNKNOWN. Lab (controller tape, guitar-alternate pad): BACK pressed for one single frame with star power at 50 deploys it on that same frame (line 3100: `star_power_active` 1, multiplier x8); one frame is enough (`star_power_trigger_frames` does not apply to the button). BACK pressed again (3 frames) while active, at 37.9 and 13.8: no effect, the drain goes on. Tilt: not tested. | UNKNOWN | UNKNOWN | UNKNOWN |
| G-22 | Guitar | Star power: drain | each frame: 12.5 x 1000 x frame time (s) / measure length (ms) (`star_power_drain_rate` 12.5 per measure): 100 lasts 8 measures; ends at 0 Lab: the drain starts 2 frames after the deploy frame (line 3100 50, 3101 50, 3102 49.8780251), then each frame -0.1220 at a 434-436 ms beat and -0.1195 later (tempo-dependent, as 12.5 per measure x frame time / measure length); star power reached 0 on line 3517 (7.0 s after the deploy, from 50) and switched off on that line, multiplier back to x4. | UNKNOWN | UNKNOWN | UNKNOWN |
| G-23 | Guitar | Star power: lost phrase | the +25 of G-18 needs the phrase's star-note count reached; what resets that count: UNKNOWN Lab: one missed note in a phrase (the 3rd note of phrase 3, line 4790) loses that phrase: no +25 when it ends (the next +25 came at the end of phrase 4); the streak reset to 0 at the miss. | UNKNOWN | UNKNOWN | UNKNOWN |
| G-24 | Guitar | Rock meter: gain per note hit | easy +0.029, medium +0.0145, hard +0.0135, expert +0.012 (`health_change_good_*`); meter scale and start value UNKNOWN. Lab: expert +0.012 confirmed. Meter scale 0 to 2, start value 1.0 (set before the first note), capped at 2.0. For a note with a sustain the gain is applied when the sustain ends, not at the strike; a note without sustain gains at the strike. | UNKNOWN | UNKNOWN | UNKNOWN |
| G-25 | Guitar | Rock meter: loss per miss | easy -0.053, medium -0.0267, hard -0.0374, expert -0.048 (`health_change_bad_*`) Lab (expert, no input at all, controller tape): every missed note took 0.048 off the meter while the meter was 0.6666 or more; the loss is applied on the first frame whose song time is past the note time + 0.166 s (first note 3.473 s: lost on the frame at 3.65 s). | UNKNOWN | UNKNOWN | UNKNOWN |
| G-26 | Guitar | Rock meter: star power | +0.058 per (event UNKNOWN) at every difficulty (`health_change_star_*`) | UNKNOWN | UNKNOWN | UNKNOWN |
| G-27 | Guitar | Rock meter: zone multipliers and bands | red-zone x1.35, green-zone x0.85 (which change they scale: UNKNOWN); bands: poor below 0.6666, good above 1.3333. Lab: the green-zone x0.85 scales the gain while the meter is above 1.3333 (gain 0.0102 once the meter passed 1.3359). What the red-zone x1.35 scales: UNKNOWN (no miss in the tapes). Lab: the red-zone x1.35 scales the **loss** of a miss when the meter before the miss is below 0.6666: 0.664 to 0.5992 (0.0648 = 0.048 x 1.35), and every later miss -0.0648 (float32 values on the tape). | UNKNOWN | UNKNOWN | UNKNOWN |
| G-28 | Guitar | Fail | UNKNOWN (meter reaching its minimum; value and timing UNKNOWN) Lab: the song fails on the miss that takes the meter below 0 (dreampolice expert, no input: 18th miss, 0.0160 to -0.0488, frame 1050). The meter then stays at that value; the song timer keeps advancing for exactly 480 more frames (8.0 s at 1/60 s), the last advance on frame 1530, then stops. Whether a meter of exactly 0 fails: UNKNOWN (not reached). | UNKNOWN | UNKNOWN | UNKNOWN |
| G-29 | Guitar | Stars at the end | 5 if score >= 2.8 x base score; 4 if >= 2.0 x base score; else 3 (fewer than 3 never set by this rule). Lab: dreampolice expert perfect run: score 217,905, base score 55,869, stars 5. | UNKNOWN | UNKNOWN | UNKNOWN |
| G-30 | Guitar | Base score (for stars) | sum over notes of 50 per gem + sustain score of G-13; computed before play. Lab: dreampolice expert base score is 55,869 in the player state before the first note. The rule as written (shortened sustains) gives 54,882; 50 per gem plus 25 per full beat for each note longer than half a beat gives 55,876. The exact rule: UNKNOWN. | UNKNOWN | UNKNOWN | UNKNOWN |
| G-31 | Guitar | Note speed | scroll time on screen: easy 3.5 s, medium 3.0 s, hard 2.75 s, expert 2.5 s (`game_speed` 1.5 / 2.0 / 2.125 / 2.25) | UNKNOWN | UNKNOWN | UNKNOWN |
| G-32 | Guitar | Input-to-judge frame | a strum, a fret change (hammer-on / pull-off) and whammy read in frame N are judged in frame N against frame N's song time after its advance (the controller is read before the song timer advances, the judge runs after). Lab: controller tapes, dreampolice expert: strum in frame 687 hit on line 687; HOPO fret change in frame 3648 hit on line 3648; whammy from frame 1144 raises star power on line 1144. The title's autoplay inputs of line N are judged on line N + 1. `gameplay-guitar.md` section 1. | UNKNOWN | UNKNOWN | UNKNOWN |
| G-33 | Guitar | Sustain points while held (live) | total per note = round-half-up(25 x beats spanned on the fret-bar grid) (159 of 159); at the strike: start point = strike song time + 50 ms, countdown = length - 108.5 ms; from the first frame at note + 82.7 ms: 32-bit accumulator += 25 x elapsed / fret-bar spacing at the previous point, pay whole part - paid when that is 2 or more (never past the total), countdown -= frame delta; countdown 0 or less: pay total - paid and end; frame a held fret is released (the bot's state fed one frame late): accrue and pay the 2-or-more due as usual, no countdown step, no finish payment, then end (bot line 921: +4 sustain +100 strike). Details and the dreampolice line 686-725 example in `gameplay-guitar.md` 4. UNKNOWN: origin of the 50 and 108.5 ms, the multiplier used when the same frame's strike changes it | UNKNOWN | UNKNOWN | UNKNOWN |
| G-34 | Guitar | Song timer | lead-in = (start time - transition time) / 1000 s (intro 8 s, fast intro 3 s, practice 5 s, others in `gameplay-guitar.md` 1); held exactly (no step at all) through the song setup, which runs with slow motion 0.001 and ends with: transition started, 1 game frame waited, loading screen removed, slow motion back to the practice speed. Then one step per frame of the 32-bit frame delta (`boot.md` 4.6, clamped at 4/60 s), summed in double; no audio clock; the judge runs once per frame at that time, no fixed-rate loop. Lab: 15,648 lines, every step the 32-bit 1/60 to 9 decimals; 283 s wall time for 257.8 s of song. Scaling by slow motion / practice speed: UNKNOWN | UNKNOWN | UNKNOWN | UNKNOWN |

## Bass (and co-op rhythm)

Same scripts and values as the guitar rows; listed so each part is tested.

| ID | Instrument | Rule | Original | Ours | Test | Status |
| --- | --- | --- | --- | --- | --- | --- |
| B-01 | Bass | Hit window, early / late | as G-01 / G-02 | UNKNOWN | UNKNOWN | UNKNOWN |
| B-02 | Bass | HOPO threshold and decision | as G-05; decision UNKNOWN | UNKNOWN | UNKNOWN | UNKNOWN |
| B-03 | Bass | Chord rules | UNKNOWN | UNKNOWN | UNKNOWN | UNKNOWN |
| B-04 | Bass | Base note score, multiplier steps, streak | as G-11, G-14, G-15, G-16 | UNKNOWN | UNKNOWN | UNKNOWN |
| B-05 | Bass | Sustain score, whammy | as G-13, G-17 | UNKNOWN | UNKNOWN | UNKNOWN |
| B-06 | Bass | Star power gain / use / drain / loss | as G-18 to G-23 | UNKNOWN | UNKNOWN | UNKNOWN |
| B-07 | Bass | Rock meter gain / loss / fail | as G-24 to G-28 | UNKNOWN | UNKNOWN | UNKNOWN |
| B-08 | Bass | Stars | as G-29, G-30 | UNKNOWN | UNKNOWN | UNKNOWN |

## Two players

| ID | Instrument | Rule | Original | Ours | Test | Status |
| --- | --- | --- | --- | --- | --- | --- |
| P-01 | Guitar, Bass | Player 2 scroll time / speed | x 0.8 each (`p2_scroll_time_factor`, `p2_game_speed_factor`); when applied UNKNOWN | UNKNOWN | UNKNOWN | UNKNOWN |
| P-02 | Guitar, Bass | Co-op star power gain | a gain goes to both players (modes `p2_coop`, `p2_quickplay`); whammy +2.5 per beat (`star_power_whammy_add_coop`) | UNKNOWN | UNKNOWN | UNKNOWN |
| P-03 | Guitar, Bass | Co-op star power drain | 16.6666 per measure (`star_power_drain_rate_coop`): 100 lasts 6 measures | UNKNOWN | UNKNOWN | UNKNOWN |
| P-04 | Guitar, Bass | Co-op deploy window | `star_power_coop_trigger_ms` 1000; rule UNKNOWN | UNKNOWN | UNKNOWN | UNKNOWN |
| P-05 | Guitar, Bass | Battle / boss meter | battle = the same gains/losses as G-24/G-25; boss loss easy -0.04, medium -0.02, hard -0.0267, expert -0.0374; boss gain easy +0.029, medium +0.02, hard +0.0175, expert +0.015 | UNKNOWN | UNKNOWN | UNKNOWN |
| P-06 | Guitar, Bass | Invincible time (two-player quickplay) | easy-easy: 20 % of the song; any easy/medium pair: 10 %; minimum 25 (unit UNKNOWN) | UNKNOWN | UNKNOWN | UNKNOWN |
| P-07 | Guitar, Bass | Face-off, battle attacks, boss rules | UNKNOWN | UNKNOWN | UNKNOWN | UNKNOWN |
