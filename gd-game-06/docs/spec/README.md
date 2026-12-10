# gd06 specification (Guitar Hero: Aerosmith, Xbox 360)

What the original game does, written for the clean room. Disc and
executable identity: `../binary-manifest.json`. Match table: `../MATCH.md`.
Phase 1 (Study), session 1, 2026-12-09.

## Files

| File | Content |
| --- | --- |
| `formats.md` | every file type on the disc: containers, inner types, fields |
| `boot.md` | boot sequence with timings, script system behaviour, one frame of the main loop, natives the boot scripts need |
| `stage.md` | venues and band per song, camera system (notes, shot tables, choice, timing), light show, band animation triggers, stage tape format and lab requests (phase 7) |
| `screens.md` | every screen: conventions (screen space, element tree, morphs, fonts, colours), the 228 flow states, capture checks, song intro timings, the HUD for 1 and 2 players (placement, element tables, entry move, animations), open items L-U1..L-U3 (phase 6) |
| `screens-elements.md` | generated: every element and animation each screen script builds, with the data values |

## Systems

Every system was looked for in the executable and the disc data.
"located" = its place in the original is known (evidence kept outside the
clean room); the behaviour is described in the spec file named, or will be.

| System | Status | Spec file |
| --- | --- | --- |
| Main loop | located | `boot.md` 4.5 |
| Tick rate (frame time) | located | `boot.md` 4.6 |
| File loading (TOC, compressed files, archives) | located | `formats.md` 3, 4, 12; loading behaviour: `loading.md` (phase 2) |
| Scripts (QScript VM) | located | `formats.md` 5; `boot.md` 4; interpreter details: `scripts.md` (phase 2) |
| Input (controllers, frets, strum, whammy, tilt) | located | `input.md` (phase 2) |
| Audio (banks, streams, effects) | located | `formats.md` 9; `audio.md` (phase 2) |
| Song clock | located | `song-clock.md` (phase 2) |
| Note judge | located | `judge.md` (phase 3); values in `../MATCH.md` |
| Score, multiplier, star power, rock meter | located | `score.md` (phase 3); values in `../MATCH.md` |
| Menus and UI (flow states, screen elements) | located | `menus.md` (phase 2); boot screens in `boot.md` 3 |
| Drawing (scenes, textures, materials, highway) | located | `formats.md` 8; `render.md` (phase 2) |
| Camera | located | `camera.md` (phase 2) |
| Light (lights, light show) | located | `light.md` (phase 2) |
| Animation (clips, skeletons, band) | located | `formats.md` 8.3-8.4; `animation.md` (phase 2) |
| Physics (Havok 4.6) | located | `formats.md` 8.7; `physics.md` (phase 2) |
| Movies (Bink) | located | `formats.md` 10; `boot.md` 3.1 |
| Saves (storage, profiles) | located | `saves.md` (phase 2) |
| Online (lobbies, leaderboards) | located | out of scope |

No system was "not found".

## Counts (from the disc data)

### Songs

The song list holds 64 entries; 60 of them have a chart archive and an
audio bank on the disc.

| Group | Count | Members |
| --- | --- | --- |
| Career | 31 slots in 6 tiers (5, 5, 5, 5, 5, 6): 30 songs + 1 boss battle (`bossjoe`, tier 6) | tier 1 dreampolice, alltheyoungdudes, makeit, unclesalty, DrawTheLine; tier 2 ihatemyselfforlovingyou, alldayandallofthenight, NoSurprize, Movinout, sweetemotion; tier 3 CompleteControl, PersonalityCrisis, livinontheedge, ragdoll, loveinanelevator; tier 4 shesellssanctuary, kingofrock, NobodysFault, brightlightfright, walkthiswayrundmc; tier 5 HardToHandle, alwaysontherun, backinthesaddle, beyondbeautiful, dreamon; tier 6 catscratchfever, sextypething, bossjoe, mamakin, ToysInTheAttic, trainkeptarollin |
| Quick play (general list) | 30 | the career songs without `bossjoe` |
| Bonus | 11 | walkthisway, ratsinthecellar, kingsandqueens, combination, letthemusicdothetalking, shakinmycage, pink, talktalking, Mercy, PandorasBox, joeperryguitarbattle |
| Credits | 1 | kingsandqueenscredits |
| Tutorials | 13 | tutorial_1B, 1c, 1d, 1e, 2a, 2b, 2c, 3a, 3b, 3c, 3d, 4c, 4e |
| Test / sync | 4 | synctest, SyncTestPlayToAudio, SyncTestAudioAndVisual, TimRappTest |
| Placeholders (no data) | 4 | placeholder1..4 |
| Downloaded songs list | 0 | empty on the disc |

### Venues

| Group | Count | Members |
| --- | --- | --- |
| Career venues | 6 | Nipmuc High, Maxs Kansas City, The Orpheum Theatre of Boston, Moscow, Half-time show, Hall of Fame |
| Other zones in the zone list | 3 | soundcheck (menus), credits, viewer |
| Zone archives not in the list | 1 | test zone (`z_testlevel_peds`) |

### Characters

| Group | Count |
| --- | --- |
| Musician profiles | 35 (17 guitarist, 4 bassist, 2 drummer, 12 vocalist) |
| Offered at character select (guitarist type, not marked "ignore" or "debug only") | 12: Axel, Casey, Izzy, Judy, Johnny, Lars, Midori, Xavier, DMC, Joe Perry, Brad Whitford, Tom Hamilton |
| Of those, bought in the store | 4 (Joe Perry, DMC, Tom Hamilton, Brad Whitford), 15,000 each |
| Joe Perry song variants (not offered) | 4 |
| Debug only | 1 |

Which of the 12 are offered in career mode: the select screen hides
profiles marked "aerosmith" in career; no profile on the disc carries that
mark, so all 12 (when unlocked).

### Instruments, items, modes, movies, languages

| Item | Count |
| --- | --- |
| Playable instrument parts | 2: guitar (lead), bass; co-op uses lead + bass/rhythm |
| Instrument models | 186 entries (141 guitar, 37 bass, 8 without a type) |
| Store: guitars / basses / outfits / styles / bonus songs info / bonus videos | 125 / 47 / 8 / 111 / 9 / 7 |
| Game modes the scripts set | 13: `p1_career`, `p1_quickplay`, `p1_boss`, `p1_improv`, `improv`, `p2_career`, `p2_quickplay`, `p2_coop`, `p2_faceoff`, `p2_pro_faceoff`, `p2_battle`, `training`, `tutorial` (which are reachable from the menus: phase 2) |
| Movies | 32: 4 boot (atvi, ro_logo, ns_logo, intro), 14 band videos (7 short: `AO_short_1` before career tier 1, `AO_short_2`..`6` after tiers 1-5, `AO_short_7` named by no script in `qb.pak`; 7 long: the bonus videos), 1 ending (`singleplayer_end`), 1 loading (`loading_flying`), 4 short effects (Fret_Flames, Golden_Guitar, Player1_wins, Player2_wins), 8 encore audio tracks (`z_*_encore_audio`) |
| Languages | 5: English, French, German, Italian, Spanish |
| Attract-mode songs | 10 (`boot.md` 3.2) |

## Known gaps after session 1

- Which chart part a player reads (disc scripts): a player whose part is
  `Rhythm` reads `song_rhythm_<Diff>`, any other reads `song_<Diff>`; in
  `p2_coop`, `p2_quickplay` (or with the co-op switch, or in training on
  the rhythm part) a song marked `use_coop_notetracks` gives `rhythmcoop_` /
  `guitarcoop_` instead. No script selects the `aux` part; its use, if any:
  `UNKNOWN`.
- See `UNKNOWN` entries in each file.
