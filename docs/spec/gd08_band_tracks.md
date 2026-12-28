# gd08 band tracks: layout per player count, HUD intro, vocal track, drummer

Measured from the original running in Xenia, 2026-12-28. Song: We Got the Beat, Expert, Band Quickplay, autoplay on the gem tracks, No Fail on. All pixels are in the 1280x720 guest framebuffer.

Captures are in `~/gd-scratch/gd08/band4/`. `INDEX.txt` there gives the song-time sync for each folder.
- `b4/`: 4 players. P1 guitar, P2 bass, P3 drums, P4 vocals.
- `b2v/`: 2 players, guitar and vocals.
- `b3/`: 3 players, guitar, drums and bass (no vocals).

Each folder holds about 12 frames per second as JPEG. There are also contact sheets and labelled pixel grids.

**b4 sync:** song time = wall - 20.81 s (+-0.05). This comes from the first Expert drum gem at song 3.310: its hit flash first shows in the frame at wall 24.165.

**Limit of the capture:** nobody sings. Autoplay does not drive the vocal part. So in these captures the vocalist never hits a note and drains into danger after about song 39. Effects that need a sung note were not seen: the pitch arrow, its trail, the hit glow, phrase-rating text and vocal Overdrive deploy. They are listed under "Vocal track effects" from the disc data only, marked "not captured".

## 1. Layout per player count

### Instrument tracks

All tracks are drawn by one camera, side by side in 3D. The outer tracks therefore lean toward the screen centre: on the left track the left rail slopes more than the right rail, and the right track mirrors that. The centre track is symmetric.

The layout changes only with the number of instrument tracks (1 or 3 here). It does not change with the vocal part. Guitar plus vocals gives exactly the solo guitar track.

| Instrument tracks | Track | Fret-button row centre y | Button span x (5 lanes) | Width at strikeline | Far end (fades out) |
|---|---|---|---|---|---|
| 1 (solo, or guitar + vocals) | centre | 595 (boxes 583..607) | 408..870 | 462 | y ~282, about 230 wide (x 527..753) |
| 3 (with or without vocals) | left: P1 guitar | 628 (boxes ~621..635) | 72..408 | 336 | y ~345 |
| 3 | centre: drums | 628 | 480..800 (4 pads) | 320 | y ~345 |
| 3 | right: bass | 628 | 868..1210 | ~342 | y ~345 |

The 1-track row comes from `gd08_gameplay_look.md` and was re-measured on `b2v` (guitar + vocals): the same, 407..871 at y 593.

**3-track details** (from grids `g1`/`g2`/`g7`):
- Guitar track rails: left rail from (62,650) up to about (175,410); right rail from (418,650) up to about (370,410).
- The bottom rail bar under the buttons runs along y 667..673, x ~50..420.
- Each track has its own hub disc and multiplier box on its bottom rail:
  - guitar: hub centre ~(235,680), multiplier box x 262..312, y 672..698;
  - drums: hub centre ~(640,672);
  - bass: hub centre ~(1045,680).
- Each track has its own Overdrive fill along its bottom rail, the same yellow (251,210,70) as solo.

**About the owner's "tracks look too small":** in the original, 3 tracks are each about 0.73x the solo width (336 vs 462 px at the strikeline). The strikeline sits 33 px lower (628 vs 595) and the far end is 63 px lower (345 vs 282). Compare the port against these numbers rather than against the solo size.

### 2 instrument tracks

Not captured. The guess is two tracks placed symmetrically, but it is unverified. Capture it before building it.

### Vocal track (whenever a vocalist is in the band)

It is the same at every player count. Measured on `b4` (grids `g4`/`g5`) and on `b2v`.

- **Extent:** a horizontal band across the whole top of the screen, from x ~90 (it fades to transparent toward the left edge, 0..90) to 1280.
- **Note lane:**
  - top rail y ~34 (thin light-grey line);
  - separator rail y ~121;
  - dark translucent surface between the two, with faint horizontal staff lines.
- **Lyric strip:** y ~122..150. Text centre y ~135, white, about 20 px cap height.
- **Now bar:** a vertical white bar at x = 311, from y 31 to 124.
- **Scroll:** right to left at about 373 px/s, measured from 10 syllable starts and constant within 1 %. The lane therefore shows about 0.6 s of the past (x 90..311) and about 2.6 s ahead (311..1280).
- **Pitch to y:** about 6 px per semitone, higher pitch is higher on screen. Measured: MIDI 69 -> y 66, 67 -> 79, 65 -> 90, 64 -> 96 (tube centres). The range is set per song or phrase, so take the scale from the song's range and do not hard-code these y values.
- **Below the lane:**
  - a silver disc ~40 px across, centred at (309,152..158), under the now bar;
  - a long thin bar, x ~437..677, y ~152..165, with a centre tick at 555. This is the vocal Overdrive meter. It was empty here because nothing was sung.

### HUD positions

**Band crowd meter:**
- tube x 62..80, y 180..480, at the same place for 3 or 4 players;
- above it, a row of one 34 px instrument icon per gem player, centred at y ~186: x ~98 (guitar), 133 (bass), 168 (drums);
- the needle icon riding the meter top is the vocalist's mic icon in `b4`: white/black at first, red (danger) after song ~31.

**Score box:**
- without vocals: x 1006..1213, y 32..69, as in solo;
- with vocals it moves down below the vocal track: x 1006..1213, y ~172..205;
- stars: five 30 px circles centred on y ~90 without vocals, and y ~230 with vocals, at the same x as solo (1025..1193).

**Player names:** there is no permanent name label. At song start each track shows "Player N" (white, ~22 px) over a 70 px instrument icon, centred on the track at about 1/3 of its height:
- 3 tracks: label y ~380, icon centre y ~430;
- vocal track: "Player 4" at (640,~12) with the mic icon at (640,~40).

These labels exist only during the intro (section 2).

**Song title:** "We Got the Beat" with "Go-Go's" under it, small white text at x ~45, y ~240..255, just right of the meter. Intro only.

## 2. Timeline from song load (b4, song time = wall - 20.81)

| Wall s | Song s | What is on screen |
|---|---|---|
| 0.0 - 1 | - | Difficulty screen. The last READY is pressed. |
| 1 - 7.4 | - | LOADING screen with a tip text and the band silhouettes. |
| 7.5 - 20.7 | -13.3 .. -0.1 | **Band intro.** Close-ups of each member with a name card: P1, then P2, P3, P4, about 3 s each. The card is the character name in large white text with "Player N" and the instrument icon. **No HUD at all: no tracks, no vocal track, no meter, no score.** |
| 20.74 | -0.07 | Cut to the wide crowd shot (normal camera). |
| 20.83 | 0.02 | The player icons over each track position pop in small. |
| 20.91 - 21.07 | 0.10 - 0.26 | The band meter slides up from the bottom-left. "Player N" labels and icons grow to full size. **The vocal track swings in from the top-right corner:** it enters tilted about 15-20 deg, pivots down and settles horizontal by 21.50 (about 0.6 s). The empty score box slides in from the right (21.07 - 21.33). |
| 20.99 - 21.16 | 0.18 - 0.35 | The song title fades in at the left. |
| 21.07 - 21.75 | 0.26 - 0.94 | **The instrument tracks rise from below the screen, staggered.** Left (P1 guitar) starts first, 21.07 - 21.4; centre (drums) 21.25 - 21.6; right (bass) 21.5 - 21.75. Each one slides up and tilts back into place, and its coloured fret buttons light up as it lands. |
| 21.75 | 0.94 | The whole HUD is in place. All tracks are empty. |
| 22.9 - 23.07 | 2.1 - 2.26 | "Player N" labels: a quick pop (scale up about 1.2x, then shrink to nothing) in about 0.15 s. |
| 24.0 - 24.6 | 3.2 - 3.8 | The song title fades out. |
| 24.12 | 3.31 | First drum gem hit. Guitar and bass start at song 9.79. |
| 43.75 | 22.94 | First lyric ("See"). Before it the vocal lane is empty. The first phrase scrolls in from the right edge 2.6 s ahead. |

**Rule.** The whole gameplay HUD, including the vocal track, enters at song time 0, when the music starts. It is fully in place by song ~0.95 s. During the pre-song band intro nothing of the HUD is drawn.

The vocal track is part of the same entrance. It does not appear before the song. It is empty until the first phrase scrolls in.

**Video venue (b2v, video_02).** The pre-song part is a film leader count 5-4-3 (wall 4 - 8.7), colour bars (8.7 - 9.4) and black (9.5 - 10.0). Then the HUD enters on black at wall 10.0, with the same entrance as above. The venue video starts about 1.25 s later. Here the "Player 1" label pops out at wall 12.0 - 12.25.

## 3. Vocal track effects

Seen in the captures (b4 sheets `b4_vocal_strips.jpg`, `b4_overview.jpg`):

- **Note tubes:** thin horizontal tubes, about 6 px thick, with a soft glow about 4 px around. Pitch slides (the "+" syllables) are drawn as a diagonal link between two tubes.
  - Normal phrase: yellow-green (about 150,200,40).
  - Overdrive phrase (MIDI note 116 on PART VOCALS): the tubes are gold/yellow (about 220,190,60) for the whole phrase, and that phrase's lyrics are also gold. Seen at song 25.96 - 29.1 ("Fall in line ... their feet") and 34.35 - 39.2 ("They got the beat ...").
- **Lyrics:**
  - upcoming syllables are white;
  - the syllable under the now bar turns green (about 90,220,60), or stays gold in an Overdrive phrase;
  - syllables after their time turn grey (about 110,110,110).
  - "-" ends a split syllable ("walk- ing"). "+" slide syllables are not printed.
  - Syllables are placed at their note start x, without overlap: when crowded they are pushed right.
- **Phrase markers:** a bright white vertical bar, 4 px wide, crossing the note lane (y 34..121) at each phrase end (MIDI 105/106 phrase end). It scrolls with the notes. Seen at wall 45.0, x 748; at 49.0, x 638; at 60.0, x 402; and others.
- **Danger tint:** when the vocalist is in danger (meter needle red), the lyric strip and the bottom of the lane take a dark red tint (about 90,15,15 over the strip). From song ~39 on in `b4`.
- **Tambourine section** (PART VOCALS `[tambourine_start]` 68.16 to `[tambourine_end]` 89.92, gems = MIDI 96):
  - the lyric strip is empty;
  - the note lane shows round percussion gems, a 26 px grey disc with a dark centre, at the gem times. They scroll the same way, about 0.78 s apart here;
  - each gem has a faint vertical beat line;
  - a missed gem turns red as it crosses the now bar (seen at wall 96, x ~160);
  - the silver disc at the now bar becomes the hit target (a larger 34 px silver puck on the now bar);
  - a small box under the lane at x ~430..520, y ~190 shows "0%", the percussion phrase meter (nothing was hit).
- **Unison bonus** (all gem players finished an Overdrive phrase together): a "UNISON BONUS" banner with the instrument icons appears at screen centre, about (800,400). It is a band-wide overlay, not a vocal-track effect. Seen at wall 56, 80 and 112.

Not captured (need a singing input), from the disc data:
- **Pitch arrow:** the arrow at the now bar showing the sung pitch, with its fading trail, and the green "hit" glow of a tube while it is being sung well.
- **Phrase rating text** at the phrase end marker: "AWFUL / WEAK / OK / GOOD / STRONG / AWESOME".
- **Vocal Overdrive:** the Overdrive meter fills, and the track turns gold/blue when it is deployed. Vocal deploy needs a sung gap (talking into the mic), so it was not seen.
- **"Talky" notes:** spoken syllables, drawn as hollow/flat tubes with no pitch line. WGTB has none.

Disc data that drives the vocal track (look these up on the disc; names as stored there):
- Track panel and objects: `track/` milo directories alongside the gem-track ones such as `track/gen/gem_smasher_drum.milo_xbox` and `track/gen/smasher_plate_drum.milo_xbox`. The vocal HUD and track graphics are configured in `config/track_graphics` (dump `~/gd-scratch/gd08/track_graphics.dtb.txt`).
- MIDI parsers (dump `~/gd-scratch/gd08/midi_parsers.dtb.txt`):
  - `vocal_parser` (PART VOCALS text events; in jukebox mode tambourine/cowbell start/end become disable/enable player);
  - `tambourine` (notes 96 `tambourine_gem`, 97 `tambourine_implicit`);
  - `play_tambourine` (the same notes, offset by the song-to-task latency minus 20 ms).
- The vocal character's tambourine/cowbell clip groups are part of the play clip groups (`PLAY_CLIP_GROUPS`: clap, cowbell, tambourine ... in macros).

## 4. Drummer character

### What the original does (b4 drummer close-up, wall 24.08 - 24.83 = song 3.27 - 4.02; face/cymbal shot 24.91 - 25.6)

The opening pattern is: kick on every 1/8 note (0.207 s); the hi-hat pedal (note 25) on the off-beats; and snare (26, left hand) plus right-hand tom/hat (49) together on beat 2/4 (song 3.724, 4.552, ...).

- **Left hand (black glove, holds a stick):**
  - between snare hits it lifts the stick up to about vertical over the snare: the raise starts about 0.2 s before the hit (wall 24.33 - 24.49);
  - it strikes down onto the snare exactly at the hit (wall ~24.53, song 3.724; the next at song 4.552);
  - after the hit the stick bounces back to a mid "hover" height;
  - it is never still: it is always rising toward the next hit or settling after one.
- **Right arm (spiked cuffs):** small, quick strokes over the hi-hat/tom side in time with its notes, and a short wrist-led arc.
- **Kick and hi-hat feet:** the right foot pumps on every kick note. The left foot opens the hi-hat on each note 25 and closes it 0.2 s before that note ends. This comes from the parser: open over 0.33 s, down 0.2 s before the end.
- **Kit pieces react:**
  - the cymbal swings/shakes after a cymbal hit (bones `bone_L-cymbal_shake`, `bone_R-cymbal_shake`, `bone_ride_shake`);
  - the snare shakes;
  - the hi-hat top tilts closed/open;
  - the kick beater and the kick head move.
- **Clip choice by gap:** each hit plays a clip chosen from the time to the previous and the next note of that hand, in seconds. Constants from the parser: tap 0.22, normal 0.33, big 0.75.
  - Snare:
    - `snare_sticktwirl_long` if the gap before the next note is >= 2.5 s, `_med` if >= 2.0 s, `_short` if >= 1.4 s (each also needs >= 0.33 s before);
    - otherwise `snare_big` when both gaps are >= 0.75;
    - `snare` when both gaps are >= 0.33;
    - `snare_tap` when both are >= 0.22, or when the next note is >= 0.75 away;
    - else `snare_hover`.
  - The same pattern applies to `hihat`, `crash_l`, `tom_l`, `tom_r` and `floortom` (each has `_big`/plain/`_tap`/`_hover` variants).
  - Grabs: note 40 is `crash_r_grab`, 41 is `crash_l_grab`.
- **Timing:** all drum-world parsers shift their events by `WORLD_OFFSET_SEC` = -0.05 s, so the animation is cued 50 ms early to land on the beat.
- **Idle between notes:** the `_hover` clips. The arms hover over the last piece and never freeze in the bind pose. During long rests the drummer twirls a stick (the sticktwirl clips).

Frames with clear hits for comparison (b4):
- wall 24.53 - 24.58: left-hand snare strike, song 3.724;
- wall 24.41 - 24.49: left stick raised;
- wall 24.75 - 24.83: left stick back in hover, right arm visible;
- wall 25.0 - 25.6: face shot, cymbal at right, sticks crossing at the bottom;
- the intro card at wall ~16 (`b4_overview.jpg`): the drummer's arms are up and the cymbal is swinging.

### Disc data that drives it (all under `char/male/anim/gen/`, with female equivalents)

- **Hands:**
  - `male_drum_l-hand.milo_xbox`: 37 clip groups, 159 clips, 50 bones.
  - `male_drum_r-hand.milo_xbox`: 47 clip groups, 172 clips, 61 bones.
  - Group names are the clip names above: `snare`, `snare_big`, `snare_tap`, `snare_hover`, `snare_sticktwirl_short/med/long`, `snare_stickbounce`, `hihat*`, `crash_l*`, `crash_r*` (including `_side`, `_side_fast`, `_grab`), `ride`, `ride_side_l/r`, `ride_tap`, `ride_hover`, `tom_l*`, `tom_r*`, `floortom*`, `cowbell_r`, `cowbell_r_hover`.
  - The script lists which groups are required in `REQUIRED_DRUM_LHAND_GROUPS` / `REQUIRED_DRUM_RHAND_GROUPS` (macros).
- **Hand bones** (what the hand clips animate):
  - arm chain: `bone_L-clavicle`, `bone_L-upperArm`, `bone_L-foreArm`, `bone_L-hand`, fingers 01..03, `bone_L-stick`, `bone_L-tip`, and the R- mirror;
  - stick-tip-at-piece helpers: `bone_L-tip_snare`, `bone_L-tip_hihat`, `bone_L-tip_L-tom`, `bone_L-tip_R-tom`, `bone_L-tip_L-cymbal`, `bone_L-tip_R-cymbal`, and on the right also `bone_R-tip_ride`, `bone_R-tip_floor_tom`, `bone_R-tip_cowbell`;
  - IK targets: `bone_target_snare`, `bone_target_hihat`, `bone_target_L-tom`, `bone_target_R-tom`, `bone_target_L-cymbal`, `bone_target_R-cymbal`, `bone_target_ride`, `bone_target_floor_tom`, `bone_target_R-cowbell`, `bone_target_L-hand`, `bone_target_R-hand`;
  - plus spine/neck/head (`bone_spine1..3`, `bone_neck`, `bone_head`, `bone_head_nod`), `bone_drumbase` and `bone_hihat_pos`.
  - The tip/target bones show that the stick tips are placed on the kit piece positions. If the port plays the clips without these target/tip bones bound to the kit (or without the kit's piece positions), the arms will not reach the drums.
- **Feet:**
  - `male_drum_r-foot`: clip `kick_01`; bones R-thigh/knee/ankle/toe, `bone_R-toe_kick`, `bone_paddle1/2`, `bone_target_kick_pedal`;
  - `male_drum_l-foot`: clips `hihat_open`, `hihat_down`; bones `bone_L-toe_hihat`, `bone_hihat_pedal`, `bone_target_hihat_pedal`.
- **Kit pieces:**
  - `male_drum_kick` (clip `kick`; bones `bone_kick`, `bone_kickanim`, kick head centre/middle/outer);
  - `male_drum_snare` (`hit_norm_01`, `hit_tap_01`; `bone_snare_shake`, `bone_snarebase_rot`);
  - `male_drum_hihat` (`hit_closed`, `hit_closed_double`, `hit_open`; `bone_hihat_rot`, `bone_hihat_bottom_rot`);
  - `male_drum_l-cymbal` and `male_drum_r-cymbal` (groups `hit_big`, `hit_norm`, `hit_tap`, `hit_side`, `hit_side_fast`, `hit_grab`);
  - `male_drum_ride` (`hit_norm`, `hit_side_l`, `hit_side_r`, `hit_tap`);
  - `male_drum_l-tom`, `male_drum_r-tom`, `male_drum_floortom`, `male_drum_cowbell`;
  - `male_drum_deform` (136 bones, skin deform).
- **Body:**
  - `char/male/anim/drum/gen/base.milo_xbox` (64 bones);
  - `drum/shell/gen/shell.milo_xbox` (body shell / hold groups);
  - `drum/tempo/gen/{slow,medium,fast}_{banger,dramatic,rocker,spazz}.milo_xbox` (group `sit`: the body groove by song tempo and attitude);
  - `drum/realtime/gen/<attitude>.milo_xbox` (65 groups: camera moves, `bftb_fail`/`revive` ...);
  - `drum/finale/gen/*` (`win_final_bow`, `win_final_clap`);
  - directed cuts under `drum/dircut/gen/`.
- **MIDI parsers** (PART DRUMS, dump `midi_parsers.dtb.txt`):
  - `drums_left_hand` (left-hand notes 26 30 34 35 40 41 46 48 50 -> the clip names above);
  - `drums_left_foot` (25);
  - `drums_right_foot` (24 -> `kick_01`);
  - `drums_snare` (26/27 -> snare piece `hit_norm_01`/`hit_tap_01` by a 0.25 s space test);
  - `drums_left_tom` (46/47), `drums_right_tom` (48/49), `drums_floortom` (50/51) (`hit_big_01` if there are 1.2 s before and 0.2 s after, else norm/tap);
  - `drums_left_crash` (34-38, 41), `drums_right_crash` (36, 38-40), `drums_ride` (42: alternates `hit_side_l`/`hit_side_r` on runs, else `hit_tap`);
  - `drums_kick` (24), `drums_hihat` (25 opens; 30/31 -> `hit_closed`/`hit_open`);
  - `drummer_parser` (text events, ignoring `[mix]`).
- **No right-hand parser in the scripts:** there is no `drums_right_hand` script parser. The right-hand clip selection (notes 27, 31, 36-39, 42, 47, 49, 51) is done by the executable from the same note numbers and the `REQUIRED_DRUM_RHAND_GROUPS` names. It most likely mirrors the left-hand rules. That part was not traced in this pass.

WGTB drum animation note counts, for testing: 24 x562, 25 x376, 26 x222, 49 x189, 51 x90, 42 x72, 48 x37, 38 x18, 50 x11, 27 x9, 36 x1. The right-hand notes (49, 51, 42, 27, 38, 36) make up about 380 events. If only the left-hand parser is implemented, the right arm will never move in this song.
