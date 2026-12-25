# Rock Band 2 port (gd08) vs original (Xenia captures): gap audit, 2026-12-25

Binary audited: `gd-game-08/engine/build/devv/gd08` (Dec 24 20:52, branch feature/wave-14-rockband2plusplus, working tree dirty).
**This devv build has no FFmpeg (`GD08_VIDEO OFF`).** That means no Bink video, and the sound effects are silent because there is no XMA decoder (180-232 SFX failures per run). Anything that depends on video or audio is listed under "could not compare".
Method:
- Headless walks: rb_realkeys (with videos allowed), c27_motion, results, pause, rb_lose, extras, rb2_screens, options, rb_tour_first_gig.
- Direct `--song` runs with GD08_SCREENSHOT_AT at the references' song times. The labels of the `play/` guitar references were corrected by -1.035 s.
- Our frames were scaled from 1440x810 to 1280x720 before comparing.
- Metrics come from the scripts in `audit/tools/`: sbs.py (side-by-side images with a 160x90 grid), mad.py, regions.py, motion.py (region means over time, relative to the press), hl.py (song-list highlight y over time), pauseitems.py, meter.py.
- Times are in ms after the button press. The original adds about 110 ms of input latency; ours reacts in about 17 ms (1 frame). Timing diffs below have that 110 ms removed.
Evidence: `~/gd-scratch/gd08/audit/sbs/*.png` (left = original, right = ours). Raw frames: `audit/rk`, `motion`, `w_*`, `g1`, `v01..v04`, `fail`, `od`. Logs: `audit/logs`.

Severity: blocker = obviously broken or unplayable look; major = clearly visible or behaviour wrong; minor = small offset or detail. Size: S < 0.5 day, M 0.5-2 days, L > 2 days (agent time, rough).

## Boot / title

- GAP-001 | Boot, fresh save | The first-run dialogs are missing. The original shows "Searching for Rock Band 2 Song Cache...", then "No Rock Band 2 Song Cache was found ... CHOOSE STORAGE DEVICE / CONTINUE WITHOUT ...", the A/V settings dialog, "How to navigate using your Guitar Controller" and the calibration notice, each with the panel fall/rise motion. Ours goes title > black > main menu: main menu at +1076 ms after Start. Original: 5 dialogs, first at about +2000 ms. | sbs/boot_after_title.png, motion/title_to_main | major | M
- GAP-002 | Title, Start press | PRESS START never fades out. Original: it turns yellow at +0 ms and fades from +170 to +506 ms (region mean 68 > 0). Ours: it turns yellow at +29 ms and stays at mean 110 until a hard cut to black at +1016 ms. | motion.py on title_to_main | minor | S
- GAP-003 | Title, Start press | The background does not fade. Original: the whole frame is black (mean 0) by +774 ms. Ours: the tentacle background stays (mean 2/7/7) until the cut at +1016 ms. | same | minor | S
- GAP-004 | Title, idle | PRESS START is too bright. Original: grey, region mean 67/67/70 (INDEX notes it blinks white/yellow). Ours: 110/110/111, steady. | sbs/menu_title.png | minor | S

## Main menu and submenus (TOUR, QUICKPLAY, OPTIONS, EXTRAS, TRAINING)

- GAP-005 | All front-end screens | The background concert-video loop (TexMovie shell3.bik) is not drawn. The log says "tex movie shell3.bik: built without video support". Main menu frame mean: original 33.8, ours 22.7. Song list: 38.5 vs 28.7. The centre of the menu is black where the original shows a teal live-concert video, and the song list, difficulty and options side panels are black where the original shows a blue video. This must be verified on an FFmpeg build. If the release build also lacks it, this is a blocker. | sbs/menu_main_mv.png, songlist.png, part_select.png, modify_game.png | major (needs FFmpeg build check) | S-M
- GAP-006 | Submenus with 4 rows | The 4th row is missing or clipped. QUICKPLAY: SCORE DUEL is absent and TUG OF WAR is cut at y ~465. OPTIONS: CALIBRATION SETTINGS is cut at y ~465 (the original's 4th row sits at y ~440..490, fully visible). The motion clip shows the 4th-row region still at mean 57/34/11 at +1.4 s, so the row is cut off, not still arriving. | sbs/menu_quickplay_mv.png, menu_options_mv.png | major | S-M
- GAP-007 | Submenu header bar (all 5 submenus) | The grey brushed bar around the header word is misplaced. Left segment: original y ~210..270, ours y ~233..290 (+22 px lower). Right segment: original runs from just after the word to x ~890, the same height as the left; ours starts ~100-130 px further right (TOUR: x ~585 vs ~455) and is thinner (y 235..262, 27 px vs 60 px). | sbs/tour_submenu.png, menu_quickplay_mv.png, menu_options_mv.png, extras.png, training.png | major | S-M
- GAP-008 | Submenu background art | The large blue octopus tentacles are missing. Original: a tentacle on the right at x 1050..1280, y 300..560, and a strong one on the left at x 0..80, y 200..420. Ours: the right one is missing and the left one is faint. | sbs/menu_quickplay_mv.png, training.png | minor | M
- GAP-009 | Main menu / submenus / song list footer | Ours adds footer buttons the original does not have: GAMEPADS (yellow) and CUSTOM SONGS (blue). On the song list, CUSTOM SONGS covers the song card's BASS difficulty row (y ~620..650). | sbs/menu_main_mv.png, songlist_eott_card.png | minor (port addition) | S
- GAP-010 | Back from a submenu | The header word disappears at once. Original: the OPTIONS header stays visible until ~+150 ms (latency-corrected) during the reverse push. Ours: the region drops to 4/4/4 at +46 ms. Tiger and logo return on time (+507 vs +509). | motion.py main_options_back | minor | S
- GAP-011 | Entering a submenu | The first item appears late. Original: the 1st item is focused at +452 ms (latency-corrected). Ours: +675 ms (about +220 ms late). Tiger out (+321 vs +312) and gryphon in (+501 vs +494) match. | same | minor | S

## Quickplay > song list transition

- GAP-012 | SOLO QUICKPLAY > song list | The flash order is reversed and the red is too weak. Original: a red flash first (+250..+433, peak 236/42/14 to 243/104/19, nearly solid red), then ~330 ms of black, then a white-pink flash from the right (+849..+1116, peak 182/160/159), and the list is settled at +1184. Ours: the white-pink flash comes first (+301..+505, peak 181/156/152), then a dim red (+1134..+1336, peak R 138), and the list is settled at +1541 (+357 ms late). | motion.py main_to_quickplay_to_list | major | S
- GAP-013 | Same transition | Frame hitches. Ours had gaps between rendered frames of 456 ms (+505 > +961) and 173 ms (+961 > +1134), headless. The original is smooth at ~33 fps. | motion/main_to_quickplay_to_list | major | M

## Song list

- GAP-014 | Scrolling | The scroll window is wrong. Original: the highlight moves down only to the 7th slot (cy 403). After that the list scrolls and the highlight stays put. Going up, it stays in slot 2 (cy 208) until the top. Ours: the highlight keeps moving and the list never scrolls in 10 presses. Highlight cy after downs 1-10: original 208, 247, 286, 325, 364, 403, 403, 403, 403, 403; ours 208, 247, 286, 324.5, 363.5, 402.5, 442, 481, 520, 559. | hl.py output (motion/songlist_down10_up10) | major | S-M
- GAP-015 | List contents (default) | Ours lists every ranked song (93 rows; WARMUP 12, including One Step Closer, which a new save has locked) because Enhanced > Unlock All Songs is on by default. Original: 26 rows, 20 songs, WARMUP 11. Thumb 0.12 vs 0.46 of the track. | sbs/songlist.png | minor (port default) | S
- GAP-016 | Song card difficulty pips | Every instrument row has a 5th, dark-filled pip. For Eye of the Tiger, ours shows the 5th pip of BAND/GUITAR/DRUM/VOCALS/BASS dark-filled. Original: all empty except VOCALS with 2 filled. | sbs/songlist_eott_card.png | major | S
- GAP-017 | (Random Song) card | The info panel is skewed into a trapezoid. Its left edge slants from x 243 to 262 and its bottom is at y ~597. Original: a rectangle, x 243..476, y 386..620. | sbs/songlist.png | minor | S
- GAP-018 | Footer label spacing (song list, Rocker Maker) | There is a gap between the icon and the text. "CHANGE SORTING": original text x 598..726 right after the icon (568..591), ours x 636..762 (+38 px). "CHANGE CAMERA ANGLE" (Rocker Maker): text +38 px, and the label sits on the lower footer line (y ~673) instead of the upper one (y ~647). | sbs/songlist.png, tour_10_maker.png | minor | S

## Part / difficulty select

- GAP-019 | Difficulty list | The panel is ~25-30 px shorter. Its bottom ornament is at y ~585..615 vs ~615..645. The choice pitch is 35.3 vs 36.7 px (EASY/MEDIUM/HARD/EXPERT at 385/422/457/491 vs 385/423/460/495). The part step matches. | sbs/difficulty_settled.png | minor | S
- GAP-020 | Doves | The timing is off. Original: doves fly at 3.7-6.1 s after entering. Ours: 3 doves are still on screen at 7.0 s. The tour difficulty screen has doves in both. | sbs/difficulty_settled.png | minor | S

## Loading

- GAP-021 | Loading screen | "LOADING" is almost invisible and the running-guitarist icon is missing. LOADING region mean: original 84/85/55, ours 22/23/12. Icon region: 37/42/30 vs 18/25/21. The log also has `load_icon_1..3 get_local_scale` UNHANDLED. | sbs/loading.png | major | S

## Song intro

- GAP-022 | Every venue, song start | The song title/artist card (top left, ~x 85, y 100) and the "Player 1" + instrument badge on the track are not shown. They are absent in our frames at song 2.06 s (video_01/02/04) and 3.95 s (arena_06). The original shows both at song 0..2 s. | sbs/v02_2060.png, v04_2060.png, v01_2060.png, gp_intro_3949.png | major | M
- GAP-023 | Normal venue intro | The intro shot is wrong. Original: a close shot of the guitarist with the name card ("Penelope M... / Player 1" with the guitar icon). Ours: a wide, static shot from behind the crowd with no name card. | sbs/song_intro.png | major | M
- GAP-024 | Music-video venue countdown (song -3..0) | The film-leader countdown is missing. Original: pale blue-white, concentric rings, black cross-hair lines, a rotating sweep and a big digit ("4" at -2.95 s). Ours: plain white with a grey disc (video_02), plain white (video_01) or white noise (video_03). | sbs/v02_-2950.png, v01_-2950.png, v03_-2950.png | major | M
- GAP-025 | Music-video venues, intro shot (song ~2 s) | SMPTE colour bars (a TV test pattern) fill the screen in video_02, video_01 (grey bars) and video_04 instead of the band's intro wide shot. It may be a video-texture placeholder (no FFmpeg build), but it reads as broken. | sbs/v02_2060.png, v04_2060.png, v01_2060.png | blocker | S-M

## Band, venue, crowd (in song)

- GAP-026 | Band characters (theater_04, the rk walk) | The outfits render untextured and glowing white: clothes and bodies are white with a halo and no colours or patterns. The intro shot of the first walk shows silver-white members too. In arena_06 (g1) the textures were fine. | sbs/ours_band_white_crop.png, song_intro.png | blocker | M-L
- GAP-027 | Band rig | Every song logs `band: player_guitar0/bass0/drum0/vocals0: no Character type 'rb_guitar'/'rb_bass'/'rb_drum'/'rb_vocals'` and `no parser bass_face_accent`, `no parser drums_right_hand` (x2). This is likely part of the "band not playing right" complaints. | logs/rk.log, g1.log, lose.log | major | M
- GAP-028 | Crowd | `crowd_*: main.drv has no clip group realtime_idle` (24-48 per song) and `crowd_reaching` (8, arena). The crowd misses those animations. | same | major | M
- GAP-029 | Script coverage in song | Unhandled or unknown handlers, with call counts per song:
  - beat_to_seconds 8288-12392
  - rt_test_space 7052-10084
  - stagekit_left_right 104-129
  - drums_left_crash / drums_right_crash prev_val 52-75
  - in_video_venue 2-3
  - set_camera_solo_mode 2-3
  - mask_eq 2-3
  - get_h2h_camera_flags 1
  - world iterate_shot 2-3
  - BandHighlight register_focus / unregister_focus
  - player0 on_game_lost / disable_controller / accumulated_score
  - beatmatch reset_audio
  - game send_restart_game_net_msg
  - net_cache_mgr

  `in_video_venue` decides the MV VENUE camera track (spec), so GAP-031 probably follows from it. | logs/motion.log, rk.log, lose.log, results.log | major | M-L
- GAP-030 | Assets | `char/shared/gen/guitar_smashing_sounds.milo_xbox: File not in archive` on every song load (wrong path, or a file the port should not ask for). | logs/*.log | minor | S

## Music-video venues

- GAP-031 | video_01 (So What'cha Want) | The look is completely wrong. Original: a normally lit, coloured 3D band in a white/grey studio cyclorama (neutral greys 112/144/80/176) with props. Ours: a hard black/white threshold image (white bodies, black shadows, no colour). The camera also does not cut: the same drummer close-up is on screen at 17.07 s and 30.06 s, where the original changes shot every 1-4 s. | sbs/v01_montage.png | blocker | M
- GAP-032 | video_02 (Today / We Got the Beat) | Wrong palette pairings. Ours draws a cyan band on purple/magenta fields: 7.9% of pixels outside the track are purple vs 0.0% in the original. The original pairs khaki/navy, and dark green on cyan or yellow (cyan 15.9% vs ours 9.9%, yellow 24.0% vs 18.0%). The posterise itself works: flat 2-tone, swirls, grain. | sbs/v02_montage.png | major | M
- GAP-033 | video_03 (Hungry Like the Wolf) | Several elements are missing: the offset RGB ghost duplicates, the neon line art on black, the white-hot RGB-split intro shot, and the red/yellow/magenta floods. Ours is mostly flat green and blue silhouettes. | sbs/v03_montage.png | major | M
- GAP-034 | video_04 (That's What You Get) | The colour-banded echo trails and the ink "photocopy" look are missing. The backgrounds are washed pink/white instead of black, salmon or yellow, and at 17.07 s no band member is in frame. | sbs/v04_montage.png | major | M

## Gameplay HUD / rules

- GAP-035 | Song failed | The track does not drop away. Original, ~2 s after the fail (song 18.9 s): only grey TV static, no track. Ours (19.0 s): the static is right, but the track keeps scrolling gems over it. The meter is gone in both. | sbs/fail_failing.png | major | S
- GAP-036 | Score, minor drift | Ours drifts slightly from the original in some songs:
  - That's What You Get: 575 vs 625 at 8.06 s, and 7,229 vs 7,329 at 30.06 s.
  - We Got the Beat: +12 at 38.95 s.
  - So What'cha Want: -6 at 30.06 s.

  Most sample points are identical (see MATCHES). This could also be a ±0.03 s sync error in the reference, so it needs a checked note-by-note score log. | sbs/v04_*.png, gp_guitar_039982.png | minor | S

## Tour

- GAP-037 | Practice space (band select, lobby, hub) | The room is 1.3-2x too bright and washed out. Left wall mean: original 146/67/43, ours 195/124/86. Right room: 28/18/13 vs 59/40/30. The amp at the top right blows out to white. | sbs/tour_band_sel.png, tour_07_lobby.png | major | M
- GAP-038 | Tour hub screens, corner art | The eagle/serpent art is the wrong colour. Original: gold-olive, mean 93/63/37. Ours: grey-teal, 116/100/78. | sbs/tour_band_sel.png | minor | S
- GAP-039 | Band hub | The camera is wrong. A huge white, blown-out surface fills x ~160..960, y 100..560 (frame mean 78.9 vs 33.6, MAD 59). The original frames the room from behind the drum kit with the character standing. | sbs/tour_19_hub.png, tour_30_hub_after.png | blocker | M
- GAP-040 | Band hub bottom bar | The difficulty letter ("E" before playing, "X" after) and the 4 member icons under the band name are missing. | sbs/tour_19_hub.png | minor | S
- GAP-041 | Band lobby | The green "Join" bar left of Join (x 275..318) is missing. The PRESS START TO CONTINUE play icon is drawn over the text at x ~618 instead of left of it at x ~350..390. The flight case at the bottom right is missing (this may be the camera drift). | sbs/tour_07_lobby.png, tour_15_lobby_ready.png | minor | S
- GAP-042 | CHOOSE GENDER / ROCKER MAKER | The panel is short and its rows are compressed. CHOOSE GENDER: panel bottom ~475 vs ~610; MALE/FEMALE pitch 42 vs 67 px. ROCKER MAKER: MODIFY BODY and CREATE are clipped at y ~470. The shot may have caught the opening animation, so re-check after 2 s. | sbs/tour_09_gender.png, tour_10_maker.png | major (verify) | S-M
- GAP-043 | Character creator preview | The framing is wrong. Original: a mid shot of the rocker at x ~700..1180 with a depth-of-field-blurred stage room. Ours: the rocker is cut off at the right edge, and the background is sharp and brighter. The character looks flat-lit (no shading). | sbs/tour_09_gender.png, tour_10_maker.png | major | M
- GAP-044 | Rocker Maker defaults | ATTITUDE defaults to "Rock". Original and spec: "Metal". | sbs/tour_10_maker.png | minor | S
- GAP-045 | Gig guide and tour difficulty | The 3D Boston night map (the city block on a dark disc, starry sky, glowing "BOSTON" title) is missing. Ours shows a starfield with a faint teal circle. Tour difficulty shows a world globe with a teal ring instead of the Boston map. | sbs/tour_21_gig_guide.png, tour_28_gig_guide_after.png, tour_23_difficulty.png | blocker | M-L
- GAP-046 | Gig guide rows | Simple Mystery Setlist shows as enabled (white) on the first visit. The original greys it out because it is locked until 3 stars. After the gig, the yellow "NEW" tag on Simple Mystery Setlist and the "x" difficulty mark plus band icon on the played row are missing. | sbs/tour_21_gig_guide.png, tour_28_gig_guide_after.png | minor | S
- GAP-047 | Gig guide top border | The blue paisley ornament at the top left is missing. Ours has a small teal fringe. | sbs/tour_28_gig_guide_after.png | minor | S

## Options

- GAP-048 | AUDIO/VIDEO SETTINGS | The ® in DOLBY® is a large circled R at cap height (~22 px). Original: a small superscript (~12 px). | sbs/options_av.png | minor | S
- GAP-049 | Options helpbars | Ours shows "CANCEL / CONFIRM SETTING" after a toggle, where the original shows "BACK / TOGGLE OPTION". ADJUST AUDIO shows "SELECT" where the original shows "CHANGE SETTING". The walk's state differed (BASS BOOST toggled, CROWD focused), so this needs a check in the same state. | sbs/options_av.png, options_adjust_audio.png | minor (verify) | S

## Build / audio

- GAP-050 | devv build config | Built without FFmpeg: no Bink videos (menu loop, credits, intro movie, music-video textures) and silent sound effects ("no XMA decoder", 180-232 SFX failures per run). If the owner's AppImage/release build has the same configuration, the menus have no background video and the game has no sound effects. | logs/rk.log ("video: this build has no video support") | major (verify release) | S

## What MATCHES (measured)

- Results screens:
  - Results: MAD 11.2, 5% of pixels >40.
  - Results menu (NEW SONG/REPLAY/EXIT): MAD 6.1, 2.1% >40. Layout identical.
  - Song failed screen: layout identical (texts, item positions, colours).
- Pause:
  - Item rows settle at y 298/344/386 vs 297/344/385.
  - The spring/overshoot curve matches within 1-2 px and about 40 ms.
  - The song HUD fades out behind it the same way (score box region mean 29 > 19 in both).
  - The confirm dialog matches the spec: border y ~295-305, text 380..410, YES 540, NO 575 focused yellow.
- Title: MAD 7.0. The logo fade lasts 440 ms vs 470 ms.
- Main menu:
  - Item and colour sampling within ~10 levels: QUICKPLAY 175/169/53 vs 177/181/70; TOUR 144/140/129 vs 148/152/145; highlight bar 131/124/36 vs 129/123/36; tiger 160/145/125 vs 162/149/129.
  - Item rows and highlight positions match the grid within ±3 px.
  - The highlight jumps in 1 frame, as in the original.
- Submenu motion: the push-in matches (tiger out +321 vs +312, gryphon in +501 vs +494); the back push matches (tiger back +507 vs +509).
- Song list:
  - Header, sort line, row pitch 39 px, highlight y, album art and the song card for real songs (title, genre, year) match.
  - The highlight jumps within 1 frame, like the original (~100 ms including its input latency).
- Part select: settled panel, icons and GUITAR/BASS rows match. The unroll motion peaks at the same time (±90 ms).
- Loading: background art and tip text placement match (tip at x 230..760, y 330..360).
- Gameplay HUD (We Got the Beat guitar Expert):
  - Score box, stars, crowd meter, multiplier badge (76/106/155 vs 76/106/156), "now" disc and fret buttons are at the same positions. Region mean colours are within 1-10 levels.
  - Gem positions are identical at matched song times.
- Scoring:
  - Identical at most sample points: 3,950 = 3,950 (18.95 s), 725 = 725 and 2,075 = 2,075 (Today 12.06 / 17.07 s), 1,724 = 1,724 (HLTW 12.06 s), 2,119 = 2,119 (SWW 17.07 s), 6,589/6,590 and 8,632/8,634 (HLTW).
  - Star counts match at every sample.
- Fail rule:
  - The meter turns yellow, then red; the track turns red at ~13.9 s vs ~13.73 s; failure at ~16.9-17.0 s vs ~16.87 s.
  - Red track tint 73/9/13 vs 55/16/10.
  - TV static on failure (see GAP-035 for the track).
- Overdrive-ready rail glow: it pulses in both (region mean 22..137 ours vs 26..150 original, ~2 s period).
- Modify Game, Extras items, Audio/Video and Audio settings panels: layout matches apart from the video panel and the items above.
- Tour:
  - The GIG COMPLETED! screen (MAD 6.5) and the first-song hint (MAD 2.7) match.
  - The first-gig "Congratulations" hint matches: MAD 3.5.
  - Gig guide texts and setlist rows match: Charles Pub, address, 4 songs + Simple Mystery Setlist.

## Could not compare (and why)

- Anything with video: menu background loop, song-list and options side panels, credits movie, rb_cinematic intro, music-video textures. The devv build has no FFmpeg (GAP-050). Needs an FFmpeg build run.
- Audio: SFX are silent without XMA. Music/mogg mixing has no reference audio capture (needs capture).
- Drums and bass HUD: `GD08_INSTRUMENT=drum|bass` with `--song` still played the guitar track. Needs the walk's drum/bass part path, or the right switch, compared against xref/play/drums_* and bass_*.
- Vocals: no microphone reference in Xenia.
- Character skin/faces: Xenia renders skin as rainbow garbage, so face/skin shading is not comparable.
- Venue look of regular 3D venues: Quickplay picks venues at random. Our runs got arena_06, theater_04, small_club_01 and big_club_16; the references got video_02 and an unidentified outdoor club. Needs captures with a forced, identical venue (GD08_VENUE plus an original capture in the same venue).
- Camera cut rate (2.5 s median in 3D venues): our captures were too sparse (a frame every 4 s). Needs a 10 fps run.
- Results star count for an identical score, and results after a full perfect run (68,877, 5 stars): our runs ended the song early (the screenshot quit / the walk's 20 s end).
- Tour gig in song (gig1/), the tour results (25_results_now), m-clips timing: our first-gig walk ran a short 30 s song. Not compared frame by frame.
- Song-end screen (xref_song_end.png): we have no capture at the same moment.

## Needs capture (original)

- The same regular venue with a forced seed (e.g. small_club_01) for venue brightness and band lighting.
- A drums/bass run on a known venue, already in xref/play: ours needs the right switch.
- Audio reference (menu SFX, crowd) for when the FFmpeg build exists.
