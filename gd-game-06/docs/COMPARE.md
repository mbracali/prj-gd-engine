# gd06 Phase 10: Compare

Blind version: commit b061b901 (2026-12-10, gates 0-6, 8, 9, 11 pass; Gate 7 render round 3 in progress).
The owner OK'd starting Phase 10 in parallel with Gate 7 (2026-12-10). The stage part (S rows) was compared after Gate 7 closed (commit 101067b8).

## Games compared

- **gd-game-04, Guitar Hero III: Legends of Rock (Xbox 360)**, `ready_to_play: true`. Aerosmith is
  built on the same Neversoft engine; gd06's engine was copied from gd04's at its start (decision D2),
  so every difference below is a change made in one game after that copy.
- Not chosen: gd-game-07 (World Tour) and gd-game-10 (Metallica) are playable, but their engine is the
  next generation (band of four, new script system); gd04 alone is the closest engine.

How it was checked (static only, research 2026-12-10): gd04's and gd06's `engine/src` side by side;
both discs' QScripts disassembled with each game's own `tools/qbscript.py` and compared script by
script; the two executables' Ghidra exports compared function by function (the GH3 function mapped to
the Aerosmith one by identical bodies and by call order). Addresses and the method's details are in
`research/COMPARE_EVIDENCE.md`. Main finding: the per-frame note judge, the sustain step, the
miss / star-hit / star-miss steps, the boss's firing and the broken-string repair are the same code in
both executables (one exception, row R-01). So where gd06's tapes prove a rule in that code and gd04
does otherwise, gd04 is wrong for GH3 too.

Verdicts (gd06's side is proven on this disc and executable in every row unless the verdict is
`We are wrong`):

- `Different originals`: the GH3 disc or executable does it differently (checked); both games right.
- `We are wrong`: gd06 is wrong; spec fixed where needed, card below.
- `Other game is wrong`: GH3 has the same code or script and gd04 does otherwise. Not touched.
- `Not proven`: whether GH3 does the same was not checked; gd06 kept.

## Differences

66 rows (50 R rows, 16 stage S rows): `Different originals` 16, `We are wrong` 3 (R-26, R-27, S-13),
`Other game is wrong` 29, `Not proven` 18. Gate 10 passes (12-10): cards C10-01 (2fca3e4e), C10-02 (2fca3e4e) and C10-03 (4908170b) are fixed and closed; no `We are wrong` card is open.

| Area | Difference (gd06 / gd04) | Verdict | Evidence |
| --- | --- | --- | --- |
| Rules: HOPO | R-01. gd06 judges a hammer-on / pull-off only on a frame where the held frets changed; gd04 on any frame with a tap candidate. | Different originals | Aerosmith's judge has one extra test (held frets differ from the previous frame's) that GH3's judge lacks; otherwise the two judges are identical. MATCH G-06 / G-09. |
| Rules: miss + pending strum | R-02. A note passing its window while a strum is pending: gd06 counts the miss, then the overstrum; gd04 the overstrum first. | Other game is wrong | Same judge in both executables; gd06 tapes (MATCH G-16, R3-0 step 2). |
| Rules: second strum | R-03. `disallow_tolerance_strums`: gd06 gives the note a miss but leaves it hittable; gd04 misses it and moves past it. | Other game is wrong | Same judge; MATCH G-16. |
| Rules: strum shapes | R-04. While a strum is pending gd06 takes the shapes held since the strum; gd04 those of the last 34 ms. | Other game is wrong | Same judge; gameplay-guitar.md step 5 (R3-0). |
| Rules: after a tap | R-05. gd06 drops only the exact tapped pattern, only on a strum, and forgives the strum only with all tapped frets held; gd04 drops any shape touching a tapped fret and forgives with any one held. | Other game is wrong | Same judge; R3-0 step 4, MATCH G-07. |
| Rules: skipped notes | R-06. After a strum that skips notes, gd06 forbids tapping the next note; gd04 allows it. | Other game is wrong | Same judge; gameplay-guitar.md 9. |
| Rules: clock precision | R-07. gd06 computes the window edges and the tap window in 32-bit floats from the check clock; gd04 in doubles. | Other game is wrong | Same judge; gameplay-notes-r2.md A2 / B2, MATCH G-03 / G-07. |
| Rules: practice speed | R-08. gd06 scales the hit windows by the practice speed; gd04 does not. | Other game is wrong | Both discs' scripts set `check_time_early x current_speedfactor`; MATCH G-01 / G-34. |
| Rules: lead-in strums | R-09. gd06: strums do nothing until song time 0, then each costs the wrong-strum loss, also before the first note; gd04: nothing until the first note's window (a gd04 port choice). | Different originals | Aerosmith's `GuitarEvent_UnnecessaryNote` returns while a transition plays; GH3's has no such test. gd06: lead-in tapes (gameplay-guitar.md 1). |
| Rules: star phrases | R-10. gd06 tracks star gems as made (gem lead, phrase window, `change_stars_to_gems` while star power runs, a phrase finished during star power pays nothing); gd04 keeps one "lost" flag per phrase and counts a phrase finished during star power. | Other game is wrong | The star-hit and star-miss steps are identical in both executables; MATCH G-23. |
| Rules: overstrum star loss | R-11. gd06 loses the phrase by the phrase window of the last passed note; gd04 only when the previous and current notes share a phrase. | Other game is wrong | As R-10; MATCH G-23 follow-up 3. |
| Rules: sustain points | R-12. gd06: 66 ms gate, fused float clock, countdown = length - 0.25 x first spacing, one sustain plus one queued, hold step before the input step; gd04: paid by time from the note's time to its end. | Other game is wrong | The sustain step is identical in both executables; MATCH G-13 / G-33, gameplay-guitar.md 4. |
| Rules: sustain total | R-13. gd06 rounds 25 x fret-bar beats half up for every sustain; gd04 rounds beats x 25 and only for sustains longer than `whammy_shorten` x first spacing. | Not proven | gd06 tapes (gameplay-guitar.md 4); the GH3 function that sets the total was not compared. |
| Rules: released sustain | R-14. Meter gain on an early release: gd06 by the share of the countdown left, one limit picked by the countdown's start (< 750 ms: 35 %, else 10 %); gd04 by the time left of the hold, either limit. | Other game is wrong | Same sustain step; MATCH G-24. |
| Rules: star whammy | R-15. gd06: a bar change over 0.03 arms 5 frames of gain, none for a sustain started during star power; gd04: gains while the bar is past 0.03. | Other game is wrong | `star_power_whammy` is the same on both discs (only the co-op modes, online and the cheat differ); MATCH G-17 / G-19. |
| Rules: star power deploy | R-16. gd06 deploys before the judge (a strike on the deploy frame pays x8), drains from the 2nd frame after, in 32-bit floats; gd04 deploys after the judge and drains at once. | Not proven | gd06 tapes (MATCH G-15 / G-22); the GH3 deploy code was not compared. |
| Rules: tilt | R-17. gd06 deploys on the 3rd tilted frame at the -1.0 level and resets the count; gd04 counts its axis binding and never resets. | Not proven | MATCH G-21; GH3 not compared. |
| Rules: meter below 0 | R-18. gd06 leaves the meter below 0 after the failing miss; gd04 clamps it to 0. | Not proven | MATCH G-28; the GH3 meter-loss function was not compared. |
| Rules: invincible time, boss | R-19. gd06: none in a boss battle; gd04: the player's (and the boss's) own window. | Different originals | Aerosmith's `calc_health_invincible_time` excludes `boss_battle`; GH3's does not. |
| Rules: invincible time, battle | R-20. gd06: none in battle; gd04: own difficulty's window. | Different originals | GH3's script lists `p2_battle`; Aerosmith's does not. |
| Rules: invincible time, face-off | R-21. gd06: none; gd04: own difficulty's window. | Other game is wrong | Neither disc's script gives face-off or pro face-off a window. |
| Rules: invincible time, co-op | R-22. Both games give medium + medium 10 %, and gd04 uses `p2_career` / `p2_coop` (gd06 `p2_coop` / `p2_quickplay`). | Other game is wrong | GH3's script gives medium + medium no window (only easy + easy, easy + medium); Aerosmith's adds medium + medium. The mode lists are different originals. |
| Rules: song end time E | R-23. gd06: E = the `_ENDOFSONG` marker, else the latest end of the expert guitar / rhythm notes; gd04: the last note's end + 3,000 ms. | Other game is wrong | GH3's `get_song_end_time` is the expert max with no +3,000; Aerosmith adds the marker rule (that part: different originals). |
| Modes: co-op mode names | R-24. gd06 treats `p2_quickplay` as co-op (the local co-op menu); gd04 does not. | Different originals | GH3's scripts never use `p2_quickplay`; Aerosmith's co-op scripts and natives list it. |
| Modes: co-op scoring | R-25. gd06: own run, notes and HUD multiplier per player, the hit's multiplier from the sum of both runs; gd04: one shared run for both and both players' note counts raised. | Not proven | gd06 co-op tapes (MATCH P-08, gameplay-2p.md 5); GH3's score code not compared. |
| Modes: co-op overstrum | R-26. A co-op overstrum resets the partner's run in gd04 and in gd06's spec (gameplay-2p.md 5), not in gd06's code. | We are wrong | gd06 spec "An unnecessary note also sets both runs to 0" (resolved from code, research 4); `player.cpp` overstrum resets only the own run. Card C10-02. |
| Modes: co-op career star power | R-27. gd06 shares every star power gain and uses the co-op drain (16.67) in co-op career (`p2_career`) too. | We are wrong | This disc's `increase_star_power` and `star_power_activate_and_drain` list only `p2_coop` and `p2_quickplay`: in `p2_career` each gain stays with its player and drains at 12.5. Spec fixed (gameplay-bass.md 2, gameplay-guitar.md 11). Card C10-01. GH3 lists `p2_career` (gd04 right for GH3). |
| Modes: co-op career whammy | R-28. gd06 uses the one-player whammy gain (3.33) in `p2_career`; gd04 the co-op one (2.5). | Different originals | `star_power_whammy`'s co-op test: GH3 `p2_career` / `p2_coop`, Aerosmith `p2_coop` / `p2_quickplay`. |
| Modes: raise-axe prompt | R-29. gd06: the prompt shows from the frame after the first press for 67 frames, a 1,000 ms frame stalls clear both ready marks; gd04: ready marks drop when the prompt ends, no stall rule. | Other game is wrong | `show_coop_raise_axe_for_starpower` has the same waits on both discs; MATCH P-04. |
| Modes: `p2_coop` offline | R-30. gd06: a press in `p2_coop` offline never deploys; gd04 deploys as in co-op. | Not proven | gameplay-2p.md 4 (code + tape); GH3 native not compared beyond its mode list. |
| Modes: frame order | R-31. gd06 runs both hold steps, then player 2's input step before player 1's; gd04 player 1 first. | Not proven | MATCH P-08 (line 777); GH3 not compared. |
| Modes: face-off score | R-32. gd06 scales face-off and pro face-off scores with float32 sim scores; gd04 face-off only, in doubles. | Not proven | gameplay-notes-r2.md Round 14; GH3 not compared. |
| Modes: sim / base score | R-33. gd06 reads `points_per_note` for player 1's difficulty, counts from the start time, float32 fused steps; gd04 fixed 50 and doubles. | Different originals | Aerosmith's song-score function reads one more global than GH3's (Round 14); the float details are not proven for GH3. |
| Modes: face-off guitar volume | R-34. gd06 walks each player's sections and sets each player's guitar volume; gd04 does not. | Other game is wrong | `faceoff_volumes_init` is the same on both discs. |
| Modes: battle sudden death | R-35. gd06 restores the saved cards at the intro's HUD move and still makes the attack draw before picking Death Lick; gd04 does neither. | Other game is wrong | `restore_saved_powerups` and `battlemode_select` are the same on both discs (Round 16). |
| Modes: battle card choice | R-36. gd06 picks a phrase's card when its gems are made (gem lead); gd04 when the note enters the input array. | Not proven | G-23 follow-up 2; GH3 not compared. |
| Modes: boss | R-37. gd06: the boss's inputs one frame late, firing 100 frames after the card counted from the next frame, repairs on a strict edge, a repaired string live one frame later, the whammy read through the dead zone; gd04: none of these. | Other game is wrong | The boss's firing code and the broken-string mask code are identical in both executables; MATCH P-05, Rounds 28 / 30. |
| Modes: attack clock | R-38. gd06 starts and ends attacks on the integer-ms song clock; gd04 on the raw clock. | Not proven | gameplay-2p.md 3. |
| Song clock: gem lead | R-39. gd06 makes gems at (scroll time - destroy time) x 1000 + gem offset (x `p2_scroll_time_factor` for two players, Hyperspeed); gd04 at its travel time + 1,000. | Not proven | G-23 follow-up 2, Round 24 (c). |
| Song clock: calibration | R-40. gd06 splits a lag calibration over 999 into audio and video offsets for the gem and input offsets; gd04 does not. | Different originals | Only Aerosmith's `gem_scroller` has the split. |
| Song clock: practice offset | R-41. gd06 adds `xenon_practice_mode_geminput_offset` in slowed practice; gd04 does not. | Different originals | Only Aerosmith's `call_startup_scripts` / `start_gem_scroller` add it. |
| Song clock: song end flow | R-42. gd06 runs the song-won countdowns in float32 frame ticks and the 8,000 ms transition on the song clock (frame-exact to the tapes); gd04 by its own timers. | Not proven | gameplay-guitar.md 8, Rounds 26 / 29. |
| Readers: compressed files | R-43. gd06 decides which files are compressed from `compress.toc.xen`; gd04 from the path. | Not proven | Both discs carry `compress.toc.xen`; GH3's reader not compared. |
| Readers: textures | R-44. gd06 packs the mip tail for linear textures too, puts a small base level in the tail, and has no 8-bit cap on the hash table size; gd04 tiled only, 8-bit cap. | Not proven | formats.md 8.1 / 8.2 (gd06 formattest). |
| Readers: Havok scene | R-45. gd06 requires sections back to back to the file's end; gd04 allows 0xFF padding. | Not proven | formats.md 8.7. |
| Readers: animation | R-46. Rotation key scale 1/32768 (gd06) vs 1/16384 (gd04). | Different originals | Decision D3; each game's formattest on its own disc. |
| Readers: aux chart | R-47. gd06 reads Aerosmith's `aux` chart part (animation only); gd04 has none. | Different originals | Aerosmith data only (FORMATS, chart.cpp note). |
| Script system | R-48. gd06's VM: bare names, `String` = `WString` compare, `Wait` truncation and frame-exact end, -0.0 true, case names, generators A / B seeded 107,482,099, `GetTrueElapsedTime` runs its loop within the call; gd04 differs in each. | Not proven | boot.md 4.4-4.8, stage.md 2.2; GH3's interpreter not compared. |
| Script-run behaviour | R-49. HUD, star power effects and sounds (multiplayer star power sounds, exploding "You Rock" text, Perry's mic stand, drum count-off) differ. | Different originals | Each game runs its own disc's scripts; 697 of the 2,002 shared guitar scripts differ between the discs, 240 are Aerosmith-only. |
| Port features | R-50. gd04 has additive Custom Songs (list scroll, preview loader); gd06 does not. | Not proven | Port feature, not an original rule; the owner decides whether gd06 gets it. |
| Stage: light note offset | S-01. gd06 handles a light-show note at chart time - 34 ms (`gem_offset` -66 + `lightshow_offset_ms` 100); gd04 at - 100. | Other game is wrong | Both discs' `gem_scroller` spawn `lightshow_iterator` with `gem_offset + lightshow_offset_ms` (100 on both); gd04 leaves the 360's -66 out on PC (its D7). stage.md R2-1. |
| Stage: light blend | S-02. gd06 blends a light from its start to its target with the smooth curve 3t^2 - 2t^3 over whole elapsed ms (t = e / trunc(blend x 1000)); gd04 linear over the float song time. | Other game is wrong | The light update, the dynamic-light set and the blender (curve, reset, duration, clock) are identical in both executables. stage.md R2-2. |
| Stage: colour override | S-03. gd06 folds the override into a light's target when a snapshot plays (lerp 0.4, keep the snapshot colour's length, clamp; not while poor); gd04 mixes 0.4 into every light's shown colour at once, no length or clamp, also while poor. | Other game is wrong | `LightShow_OverrideColor`, the snapshot play and the dynamic-light set are the same in both executables (the lerp / length body is vector code, not decompiled in either). stage.md R2-3. |
| Stage: light performance | S-04. gd06 sets the light performance from each rock meter change and re-enters the mood only when the mapped processor changes; gd04 re-enters the mood on every performance change. | Other game is wrong | `LightShow_SetParams`, the performance setter and the processor compare are identical in both executables; `crowd_poor_medium` / `crowd_medium_good` the same on both discs. stage.md R2-4. |
| Stage: blackout / flare 0.25 | S-05. gd06 scales blackout / flare snapshots to intensity and specular 0.25 in the viewer zone only; gd04 in every venue except the three debug zones (its later fix). | Other game is wrong | `LightShow_Blackout_Enter` / `_Flare_Enter` / `_Exit` are identical on both discs: the switch runs `LightShow_AppendSnapshotParams` only in the `z_viewer` case. stage.md 3.2. |
| Stage: camera note offset | S-06. gd06 handles a camera note at chart time + 66 ms; gd04 at chart time. | Other game is wrong | Both discs' `gem_scroller` spawn `cameracuts_iterator` with `gem_offset`; gd04 leaves the -66 out on PC (D7). stage.md R2-1. |
| Stage: cut delay | S-07. gd06 shows a cut 2 frames after the frame that handles its note (lab camera logs); gd04 cuts at the note's time, folding a timed cut within a frame into it. | Not proven | `cameracuts_iterator`, `CameraCuts_WaitScript` and `CameraCuts_StartCallback` are identical on both discs, but the camera update function differs in size (80 bytes); not compared further. stage.md R2-1. |
| Stage: camera shake | S-08. gd06: five signals (sum of sin(phase x m) / m), phases drawn from generator A, position and two rotations scaled by the FOV map; gd04: a fixed yaw / pitch sway from the shot's start, no position. | Other game is wrong | The handcam parameter parser, the signal evaluation, the phase step, the reset and the shake apply are identical in both executables (same sizes, same decompile); `CameraCuts_SetHandCamParams` is identical on both discs. stage.md R2-5. |
| Stage: HandCam amplitudes | S-09. HandCam's position / rotation amplitudes are 0.24 / -0.384 in gd06, 0.05 / -0.08 in GH3; GHA adds `CameraCuts_HandCamSmooth`, TwoCam's `UseHandCam` / `UseHandCamSmooth` and the 4x-effect hiding on neck shots. | Different originals | `CameraCuts_HandCam` and `CameraCuts_TwoCam` differ between the discs; GH3 has no `CameraCuts_HandCamSmooth`. |
| Stage: camera drift | S-10. gd06 slerps look-at shots from the previous frame's orientation (`driftslerpmap`, `zoomdriftmap`, the drift signal); gd04 has no drift. | Other game is wrong | GH3's parser reads the same drift keys and maps and has the drift function (12 bytes shorter than GHA's; its maths not compared). stage.md R2-6. |
| Band: performance timing | S-11. gd06 runs a `<song>_performance` entry at T + 66 ms; gd04 at T. | Other game is wrong | `event_iterator` identical on both discs; both `gem_scroller`s give it `gem_offset` + lead_ms (0); gd04's D7. stage.md R3-1. |
| Band: stance changes | S-12. gd06's `Band_ChangeStance` ignores entries in two-player play unless `allow_in_2player`, maps Stance_D to Stance_A, and handles the Rhythm member; gd04 none of these. Both wait for the end of the current clip. | Different originals | `Band_ChangeStance`, `handle_change_stance` and `hero_play_adjusting_random_anims` differ between the discs in exactly these tests. |
| Band: stance transition trees | S-13. gd04 resolves a transition stored as a performance / tempo tree; gd06 reads only a clip key, so Johnny's and the female singer's transitions are skipped. | We are wrong | `play_stance_transition_cfunc` and its resolver are identical in both executables (152 / 668 bytes) and call the skill and tempo functions; both discs store trees in `singer_female_animations` and `Johnny_animations`. Card C10-03. |
| Band: drums count-off | S-14. gd06: stick taps by the `Drum_countoff_iterator` script (none for hihat01 / hihat02), drums note 70 plays `countoff_hihat_r` on the right arm (hi-hat songs); gd04 has no note-70 handling. | Different originals | GH3 has no `Drum_countoff_iterator` and no `countoff_hihat_r`; GH3's `Drum_iterator_CFunc` plays `sticktap_l` / `sticktap_r` on note 70 (the right arm only for HiHat01-03). gd04 lacks GH3's own note-70 taps (not touched). stage.md R3-2. |
| Band: drum arm timing | S-15. gd06: arm lead 567 ms, `stickdown` after 0.0025 s over 0.3 s cycled, notes skipped during a special anim, cymbal lead 100, twist rate 0.04; gd04 (GH3): 150 ms, after 0.25 s over 0.6 s once, no skip, cymbal lead 0, twist 0.05. | Different originals | Disc values (`drum_anim_lead_time`, `drummer_arm_blend_out_delay`, `drum_blend_out_time`, `cymbal_anim_lead_time`, `drummer_twist_rate`), `play_drummer_*_arm_anim`, and the `playing_special_anim` test only in GHA's `Drum_iterator_CFunc`. |
| Band: drummer IK | S-16. gd06's drummer hand chains follow `hero_disable_arms` / `hero_enable_arms` (strength 0 / 1); gd04 keeps the drummer's arms at full strength. | Other game is wrong | `hero_disable_arms`, `hero_enable_arms`, `hero_toggle_arms` and `Drummer_IK_Params` identical on both discs. stage.md R2-8. |

## Cards (`We are wrong`)

- C10-01 (R-27): co-op career (`p2_career`): star power gains go only to the player who earned them
  (phrase bonus, star hits, whammy) and the drain is the one-player rate (12.5 per measure). Only
  `p2_coop` and `p2_quickplay` share gains and use the co-op drain. Spec: gameplay-bass.md 2,
  gameplay-guitar.md 11 (fixed). Test: a `p2_career` selftest case (no tape needed: script data).
- C10-02 (R-26): co-op (`p2_career`, `p2_coop`, `p2_quickplay`): an overstrum (unnecessary note) sets
  both players' runs to 0, as gameplay-2p.md 5 says; today only the overstrummer's run is reset. Test:
  a co-op selftest case; a co-op overstrum tape if the lab can make one.
- C10-03 (S-13): a stance transition stored as a tree (`transitions.<new>.<performance>.<tempo>`,
  `singer_female_animations` and `Johnny_animations`) is resolved with the clip choice's performance
  and tempo rules; today only a clip key is read and the transition is skipped. Spec: stage.md R3-1
  (fixed). Test: a selftest case on the female singer's Stance_A -> B (no tape needed: disc data).
