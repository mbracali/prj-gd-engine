# gd06 Guitar Hero Aerosmith (Xbox 360): final report

Runbook: "20261208 - New game from ISO V1". Branch feature/gd06-next-level. The game was taken over in progress (2026-12-09); this report covers the run up to 2026-12-10.
All gates 0-11 pass. Public completeness stays at 0.34 (owner rule). Launcher version unchanged.

## Phase 0: Identify
| Item | Result |
|---|---|
| Title ID | 41560819 (default.xex exec info) |
| README row | gd-game-06 |

## Takeover audit
| Item | Result |
|---|---|
| Audit | agents/AUDIT.md: real completeness 0 at audit (inherited GH3 engine copy, commit 1a052dd) |
| Existing code | kept and verified gate by gate |

## Phase 1: Study
| Item | Result |
|---|---|
| Specs | docs/spec (formats, boot, gameplay, 2p, stage, screens, modes, tapes, universal, bundle) |
| Tools | REA refuses the XEX format → Ghidra; ReXGlue lab plays to the first song |
| Tapes | 140 original tape files (70 identical pairs), all recorded in the lab; 6 stage tapes |

## Phase 2: Data
| Check | Result |
|---|---|
| --formattest | 40,176 of 40,178 files read, 0 problems |
| Corruption test | 4 of 4 caught |

## Phase 3: Boot
| Check | Result |
|---|---|
| Boot timing | legal 6.17 s, 4 movies at nominal length, attract 110.000 s |
| --nativetest | 88 / 0 |

## Phase 4: First song
| Check | Result |
|---|---|
| --walktest quickplay | pass, 0 black frames, no audio dropouts |
| Song timer (G-34) | pass |

## Phase 5: Gameplay
| Check | Result |
|---|---|
| MATCH.md | 50 of 50 (100%), no DIFFERS |
| Replay | 140 of 140 identical (guitar 82, bass 14, coop 8, qp2p 14, face-off 6, battle 14, boss 2) |
| --gemtest | all 7 lab gem tables within 0.06 px; face-off gems per player equal to the lab |
| Notes rounds | 13–30 (gameplay-notes-r2.md) |
| Owner decisions | D18 Timing Offset in Enhanced (default 0); D19 lab 240 FPS partial (60 = 240 self-consistency) |

## Phase 6: Screens
| Check | Result |
|---|---|
| --uitest | 226 states, 0 unsupported, 0 missing fonts |
| Mouse | 177/177 menu items, 2,805/2,805 help pills |
| Fuzz | seeds 1–10 pass |
| HUD | 1p, co-op, face-off, battle complete; 4 players n/a |

## Phase 7: Stage
| Check | Result |
|---|---|
| venuetest | 8 of 8 venues at 60 and 240 FPS |
| chartest | 103/108 bodies (5 never on stage or not on disc), 186/186 instruments |
| Lineups | 390 song × venue lineups, 0 differ |
| --stagetest vs lab (D20: repeatable parts) | lights 98/104; camera before shake exact at comparable moments; 60 = 240 at all 30 moments |
| Fixed in round 3 | drums count-off (r_hand equal to the lab), performance entries at T+66 ms |
| Listed (D20) | Orpheum guitarist first idle at M1 (L-R3-1); stickdown blend 0.6 vs 0.3 s; random shake / shot / clip picks not comparable moment by moment |

## Phase 8: Modes
| Check | Result |
|---|---|
| Walks | career (tier 1, reward, reopen keeps progress), quickplay, co-op, face-off, pro face-off, battle, boss, practice, tutorial |
| Online | visible, not selectable (GD06-101) |

## Phase 9: Universal
| Check | Result |
|---|---|
| Rules | 36: 32 pass, 4 exceptions (Android backend, True HDR, Cut Content, Xbox LIVE) |
| Walks | gamepads, mouse, glitches, enhanced |
| Enhanced off / on | same replay result as default |

## Phase 10: Compare
| Item | Result |
|---|---|
| Compared with | gd-game-04 (GH3, 360; same engine). World Tour and Metallica are next-generation and were left out |
| Rows | 66: Different originals 16, We are wrong 3, Other game is wrong 29, Not proven 18 (gd06 kept) |
| We are wrong (fixed) | C10-01 co-op career star power per player; C10-02 co-op overstrum resets both streaks; C10-03 stance transition trees |
| Other game is wrong | 29 rows in gd04 (input/sustain rules, face-off invincibility, co-op window, song end, practice speeds, face-off volume, sudden-death cards, boss timing, stage light/camera timing). gd04 not touched; owner to decide |

## Phase 11: Bundles
| Platform | Result |
|---|---|
| Linux, AppImage, Steam Deck, Windows, Android | verify_bundle pass |
| Special-character ISO paths | pass |
| Wine | not run (not installed) |
| CHD | not run (chdman needs ~20 GB RAM; OOM-killed the session twice) |

## Known open items
- Launcher (outside gd06): `explorer.cpp:778` `%zu` breaks the MinGW build; needs `%llu` + cast.
- Stage: which idle clips the guitarist plays first (lab request L-R3-1).
