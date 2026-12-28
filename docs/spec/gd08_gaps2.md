# Rock Band 2 port (gd08) vs original: audit 2 (re-measure of GAP-001..050 plus new gaps), 2026-12-27

Binary: `gd-game-08/engine/build/devv/gd08` (Dec 27 21:27, branch feature/wave-14-rockband2plusplus, HEAD e41f8977). This build has FFmpeg: menu videos play (`tex movie shell2.bik: playing`) and the sound effects decode (171-223 samples, 0 failures per run).

## Method

Same tools as audit 1, plus new ones:
- Audit 1 tools (in `~/gd-scratch/gd08/audit/tools`): sbs.py, mad.py, motion.py, hl.py, regions.py.
- New tools (in `audit2/tools`): reg.py (region means and MAD), mot.sh, palette.py (hue-bin shares outside the track and HUD), cuts.py, sheet.py (contact sheets), bandmot.py (motion energy per box), lum.py, sharp.py (Laplacian variance), crops.py, vmont.py.

Our frames were scaled from 1440x810 to 1280x720 before comparing.

Runs (logs in `audit2/logs/`; raw frames in `audit2/<run>/` or `audit2/w_<walk>/`):
- Walks: rb_first_boot (GD08_FIRST_RUN=1, keyboard and a virtual guitar pad), c27_motion (menu motion clips with press.txt), rb_realkeys, rb_tour_first_gig (GD08_TOUR_SHORT=1), results, pause, rb_lose, options, extras, rb2_screens, rb_camera_cuts (small_club_01), c27_motion with GD08_SFXLOG=1.
- `--song` runs with GD08_SCREENSHOT_AT and GD08_SHOTLOG=1:
  - We Got the Beat on `--part drum` (small_club_01; 4 fps from 20 to 60 s), `--part bass` and guitar (video_02; 10 fps from 24 to 28 s).
  - Today, Hungry Like the Wolf, So What'cha Want and That's What You Get in video_02/03/01/04.
  - The fail run, and an Eye of the Tiger intro run (small_club_01, 4 fps from -7 to 3 s).

Times are ms after the press. The original reacts about 110 ms after its logged press, so that latency is removed from its times. Ours uses its own press.txt.

Reference-data note: the drums references (`xref/play/drums_*`, `xn/run4drums`) carry song-time labels about 2.45 s too small. Score, gem pattern and fill position line up when ours is sampled at label + 2.45 s, for example ref label 40.088 = ours 42.5 s: 25,875 vs 25,775, same kick/red-yellow pattern. The final score is identical. The -1.035 s correction in play/INDEX.txt does not apply to drums.

Severity: blocker / major / minor. Size: S < 0.5 day, M 0.5-2 days, L > 2 days.
Evidence: `~/gd-scratch/gd08/audit2/sbs/` (left = original, right = ours).

## 1. Status of GAP-001..050

Counts: **31 fixed, 13 partly, 6 not fixed, 0 not-a-bug.**

| Gap | Status | Metric now (original vs ours) | Evidence |
|---|---|---|---|
| 001 first-boot dialogs | fixed | All 5 dialogs present: Searching, cache not found, A/V settings, how-to, calibration. First dialog at +1.5 s after Start (orig ~+2.0 s). Layout MAD is small, but see GAP-051 and GAP-052. | sbs/boot_cache.png, boot_av.png, boot_howto.png, boot_calib.png |
| 002 PRESS START fade | partly | Turns yellow at +39 ms vs +49 ms. Orig fades from +300 to +650 ms (67 > 62 > 50 > 21 > 0); ours holds 67 until +584 ms, then drops to 28 at +633 and to 0 at +685 (a ~100 ms cut instead of a 350 ms fade). | tools/mot.sh title_to_main; w_motion/title_to_main |
| 003 title background fade | fixed | Black about 700 ms after the yellow in both (background mean 1/1/1 at +748 vs +733). | same |
| 004 PRESS START level | fixed | 67/67/70 vs 67/67/68. Neither blinks. | sbs/title_idle.png |
| 005 menu background video | fixed | shell2.bik plays. Song-list side video averaged over the clip: 0/14/23 vs 1/15/23. Options centre and main-menu video present (MAD 4.6 in the video band). | sbs/songlist_after10down.png, options_sub.png, menu_main.png |
| 006 4th submenu row | fixed | SCORE DUEL and CALIBRATION SETTINGS fully visible (rows region MAD 9.9). | sbs/menu_quickplay.png, options_sub.png |
| 007 submenu header bar | fixed | Bar y 240..300 in both; header-bar region MAD 5.5 (training) and 18.8 (options, a brightness difference: 96/96/66 vs 81/83/60). | sbs/options_sub.png, training.png, tour_submenu.png |
| 008 octopus tentacles | partly | The left tentacle matches (MAD 3.1-5.1). The right tentacle (x 1100..1280, y 330..560) is still missing on main, QUICKPLAY, OPTIONS and TRAINING: orig 6/11/16 to 10/17/22, ours 3/3/2 to 6/5/4. | sbs/menu_quickplay.png, options_sub.png, menu_main.png |
| 009 GAMEPADS / CUSTOM SONGS | partly | Now small pills: GAMEPADS bottom centre x 820..1040, y 680..720; CUSTOM SONGS on the song list x 70..300, y 665..690. They no longer cover the card, but the original has neither. | sbs/menu_main.png, songlist_random.png |
| 010 header on Back | partly | Ours now keeps the header: region 71/75/49 at +447 ms, the end of our clip. Orig fades it between +272 and +400 ms (29/44/47 at +399). Ours also has a 180 ms frame gap right after Back. | mot.sh main_options_back |
| 011 first item on entering a submenu | fixed | First item at +472 ms vs +452..518 ms. | mot.sh main_options_back |
| 012 QP > song list flashes | partly | Order fixed: red first, peak 241/50/16 vs 240/49/15, then white-pink 184/162/160 vs 189/170/170. Still late: red peak +314 vs +238, white peak +1444 vs +907, list settled +1665 vs +1074 (about +590 ms), caused by GAP-013. | mot.sh main_to_quickplay_to_list |
| 013 frame hitches | not | Largest frame gaps in our clips: 518 ms (QP > list, +620..+1138 after the press), 423 ms (entering the difficulty screen), 337 ms (guitar > difficulty), 622 ms (title > main), 180 ms (submenu Back), 202 ms (song list). Orig: a steady 30-35 fps. | w_motion/*/ timestamps |
| 014 song list scroll | fixed | After 10 downs the highlight is in slot 7 (cy 403) and the list has scrolled, as in the original. | sbs/songlist_after10down.png |
| 015 default list contents | not (port default) | Unlock All still on: WARMUP 12 vs 11 songs (One Step Closer present), APPRENTICE 12 vs 7. | sbs/songlist_random.png |
| 016 5th difficulty pip | fixed | No dark 5th pip. | sbs/songlist_after10down.png |
| 017 Random Song card | fixed | Rectangular card. | sbs/songlist_random.png |
| 018 footer label spacing | partly | CHANGE SORTING text x 598..728 = original. Rocker Maker's CHANGE CAMERA ANGLE is still on the lower footer line (y ~672 vs 646). | sbs/songlist_random.png, tour_10_maker.png |
| 019 difficulty panel | fixed | Rows and panel bottom within 5 px at matched times. Both panels contract the same way (EXPERT y 165 vs 160 at +3.0 s). | sbs/diff_panel_seq.png |
| 020 doves | not | Orig: doves fly 3.5-6 s after entering the screen and do not return. Ours: none at 4.5/5.5/6.5 s; they appear ~2 s after the GUITAR press (6.9 s after entering). | sbs/doves_seq.png |
| 021 loading screen | fixed | LOADING 65/68/47 vs 78/81/55 (was 22/23/12). Icon 23/31/25 vs 22/30/25. Full-frame MAD 4.8. | sbs/loading.png |
| 022 title card / Player 1 badge | fixed | Present in every venue at song 2.06 s, same place. | sbs/v02_montage.png, v01_montage.png |
| 023 intro name card | partly | INTRO shot present, 3.4 s long in both (orig tour gig 8.07-11.49 s; ours -3376..0 ms). Then the same sequence: a wide shot ~4 s (ours 4.4 s), then a guitar close-up. Quickplay names are real ("Mothership Q"). Wrong in tour: GAP-053. Stray label: GAP-054. | sbs/intro_ours_sheet.png, m24_sheet.png |
| 024 film-leader countdown | fixed | video_01/02/04: rings, cross-hair, sweep and digit match. | sbs/v02_montage.png, v04_montage.png |
| 025 SMPTE bars | fixed | Gone. | sbs/v0*_montage.png |
| 026 white band outfits | fixed (textures) | Outfits are textured and coloured in every venue. Close shots still have a strong white rim/bloom halo, which cannot be measured against Xenia. | sbs/v01_montage.png, ours_name_label.png |
| 027 band rig | partly | The "no Character type" errors are gone. `no parser bass_face_accent` is still logged 25 times. | logs/*.log |
| 028 crowd clip groups | fixed | No "no clip group" warnings. | logs |
| 029 script coverage | partly | beat_to_seconds, rt_test_space, stagekit, prev_val, in_video_venue, set_camera_solo_mode, mask_eq and iterate_shot are gone. Still unhandled: BandHighlight register_focus/unregister_focus, get_h2h_camera_flags, net_cache_mgr, player0 on_game_lost/disable_controller/accumulated_score, beatmatch reset_audio, game send_restart_game_net_msg. New in tour: player0 total_stars/send_remote_stats/band, player_config0 can_get_achievements, botb_challenge_loader, song_preview_vocals, band_ui has_event, options_gameplay_panel exists. | logs/lose.log, tour.log, motion.log |
| 030 guitar_smashing_sounds | fixed | No longer requested. | logs |
| 031 video_01 look | fixed | Lit, coloured band in a white cyclorama. Palette light 31.2% vs 41.4%, dark 13.1% vs 6.3%. Shots cut. | sbs/v01_montage.png |
| 032 video_02 palette | not | Today: purple/magenta 35.7% vs 0.0%, green 0.9% vs 32.1%, blue 14.9% vs 3.9%. WGTB: green 2.2% vs 26.3%, blue 33.6% vs 11.2%. Ours pairs cyan or navy figures with purple and yellow; the original pairs dark green with yellow/cyan and khaki with navy. | sbs/v02_montage.png, guitar_029980.png |
| 033 video_03 elements | partly | Neon line art on black and red floods now present. Red 16.7% vs 15.9%, dark 65.1% vs 57.5%. The RGB ghost duplicates and the orange/yellow poster figure are missing (purple/magenta 0.2% vs 4.5%). | sbs/v03_montage.png |
| 034 video_04 look | not | Light 71.5% vs 2.2%, dark 1.4% vs 30.3%, red 14.2% vs 29.9%. Washed cream-white backgrounds, no colour-banded echo trails, no band at 12.06 and 17.07 s. The white title card is unreadable on cream at 2.06 s. | sbs/v04_montage.png |
| 035 track on fail | fixed | The track drops away; static only at 18-19 s. Remaining details: GAP-057. | sbs/fail_seq.png |
| 036 score drift | not | Unchanged: video_04 7,229 vs 7,329 (30.06 s), video_01 8,091 vs 8,097, WGTB 16,441 vs 16,429 (38.9 s), HLTW 3,646 vs 3,645, bass final 78,386 vs 78,385. | sbs/v04_montage.png, guitar_scores.png, bass_scores.png |
| 037 practice space brightness | partly | Left wall 142/81/60 vs 124/69/42 (was 195/124/86); right room 21/14/12 vs 25/17/13; band-select MAD 13.0 (was 20.9). | sbs/tour_m1.png |
| 038 corner art colour | partly | 64/74/53 vs 54/55/28 (was 116/100/78): still bluish-grey, not gold-olive. | sbs/tour_05_band_sel.png |
| 039 band hub camera | fixed | Hub MAD 20.4 (was 59.3), framed from behind the kit. Remaining: GAP-059. | sbs/tour_19_hub.png |
| 040 hub difficulty letter / icons | fixed | "E" or "X" and the member icons present. | sbs/tour_m1.png, tour_m3.png |
| 041 lobby Join bar / play icon | fixed | Join bar present; the play icon sits left of PRESS START with a gap. Remaining: GAP-060. | sbs/tour_07_lobby.png, lobby_press_start.png |
| 042 gender / maker panel | fixed | Full height; MAD 32.0 / 34.9 (was 41.1 / 45.1). | sbs/tour_m2.png |
| 043 creator preview framing | partly | Rocker ~1.25x larger, head touching the top border, sharp and flat-lit; the original is a softer mid shot with depth-of-field blur. | sbs/tour_09_gender.png, tour_10_maker.png |
| 044 ATTITUDE default | fixed | Metal. | sbs/tour_10_maker.png |
| 045 Boston map | fixed | Gig guide MAD 21.8 (was 39.2); difficulty 28.0 (was 41.5). | sbs/tour_m2.png, tour_m3.png |
| 046 gig rows | fixed | Simple Mystery Setlist greyed; "x" difficulty icon on the played row. "NEW" is absent because our short gig earned 2 stars (the set needs 3), which follows the rule. | sbs/tour_28_gig_guide_after.png |
| 047 top-left paisley | fixed | Present. | same |
| 048 DOLBY® | fixed | Small superscript. | sbs/options_av.png |
| 049 options helpbars | fixed | BACK / TOGGLE OPTION and CHANGE SETTING match. | sbs/options_av.png, options_audio.png |
| 050 no FFmpeg / silent SFX | fixed | Videos play. Sound effects play on every action: button_select, button_toggle per scroll, button_back, shell_crowd, and shell_crowd_muffled on the song list; 0 failures. | logs/sfx.log |

## 2. New differences (GAP-051+)

- **GAP-051 | Boot dialogs | minor | S**
  - What: the body text wraps at a different width.
  - Calibration notice: line 1 runs to "...note and" at x 238..1043, where the original stops at "...note" (x 265..1017).
  - A/V dialog: the original breaks "Rock Band | 2 uses"; ours breaks "Rock Band 2 | uses".
  - Cache dialog: ours shrinks the font to fit 4 lines (line pitch 30.3 px vs 35.7 px, text 563 vs 665 px wide).
  - Evidence: sbs/boot_calib.png, boot_av.png, boot_cache.png
- **GAP-052 | First boot, how-to page | major | S**
  - What: ours shows "How to navigate using your Drum Controller" (drum-kit art).
  - The original, with a guitar, shows the Guitar Controller page (strap, illustration, UP/DOWN/BACK/FORWARD).
  - It happens with the keyboard and also with a virtual guitar pad (GD08_VIRTUAL_PAD=1430:4748:guitar). MAD 19.1.
  - Evidence: sbs/boot_howto.png, boot_howto_guitarpad.png
- **GAP-053 | Tour gig intro name card | major | S**
  - What: the card reads "guitar16 / Player 1", an internal character id.
  - The original shows the rocker's name and the profile ("Ady / Tester"). Our rocker was "Bryan".
  - Evidence: sbs/ours_name_label.png (top), m24_sheet.png (8.07-11.49 s), w_tour/23_game_screen.bmp
- **GAP-054 | In-song normal shots | major | S**
  - What: a large white "guitar18" label (the intro name-card text) is drawn in the 3D scene during normal song shots.
  - Seen in drums/small_club_01 at 23.5-29.5 s (shots coop_smallclub_v01, coop_smallclub_b, coop_v_n) and at 39 s.
  - The original shows no text outside the intro.
  - Evidence: sbs/ours_name_label.png (bottom), cuts_ours_drums_20_60.png, drums_040088.png
- **GAP-055 | Drums results percentage | major | S**
  - What: a perfect drums autoplay logs `942/1195 notes` (score 99,925, streak 942).
  - The original's results for the same run: 99,925, 942 NOTE STREAK, **100%**.
  - Ours computes percent_hit = notesHit*100/gems = 78%. The 253 extra gems are probably the ones under drum fills.
  - Verify on the results screen.
  - Evidence: logs/drums.log (last lines), sbs/ref_results_frames.png
- **GAP-056 | Song list helpbar | minor | S**
  - What: the original alternates the right footer between "NEXT CATEGORY / CHOOSE SONG" and "HOLD FOR CATEGORY MENU / HOLD TO MAKE A SETLIST", about 4.2 s each, with a fade. Region mean 49 > 71 > 49 at 0.8 / 5.0 / 9.2 / 12.7 / 17.0 s.
  - Ours shows NEXT CATEGORY / CHOOSE SONG all the time (46.2 steady over 18 s).
  - Evidence: sbs/songlist_random.png, w_motion/songlist_down10_up10
- **GAP-057 | Song failed | minor | S**
  - What: while the track drops away it stays red-tinted (mid-track 64/27/22); the original turns it dark (47/29/24).
  - The original's TV static has rolling dark horizontal bands; ours is uniform.
  - Evidence: sbs/fail_seq.png
- **GAP-058 | Camera cut rate, 3D venues | major (verify in the same venue) | M**
  - What: ours cuts less often and holds longer in the same song section (WGTB drums, song 20-60 s).
  - Ours: 15 cuts (shot log), holds of 4.5 s and 6.0 s.
  - Original: ~27 shots by contact sheet, longest hold ~3 s.
  - Whole song (shot log): 94 cuts / 156 s = 36/min, median 1.59 s, max 6.4 s.
  - Eye of the Tiger camsim: holds of 8.5 and 8.7 s in the first 22 s. The reference gig agrees on the first two shots only.
  - Venues differ (orig: outdoor alley; ours: small_club_01).
  - Evidence: sbs/cuts_ref_drums_20_60.png, cuts_ours_drums_20_60.png, logs/drums.log, logs/cuts.log
- **GAP-059 | Practice space depth of field | minor | M**
  - What: the band hub and the creator preview are sharp where the original blurs them.
  - Hub room Laplacian variance: 883 (ours) vs 423 (original), 2.1x sharper. The character is sharp too.
  - Evidence: sbs/tour_m3.png, tour_19_hub.png
- **GAP-060 | Band lobby | minor | S**
  - What: the created rocker stands ~180 px further right and is larger (x ~310..510 vs 120..330).
  - Its legs sit behind the "PRESS START TO CONTINUE" text and cover the "P".
  - Evidence: sbs/lobby_press_start.png, tour_m1.png
- **GAP-061 | Hit flash on Overdrive-phrase gems | minor (one sample) | S**
  - What: bass at 59.0 s, hitting the white Overdrive-phrase gem gives a big white burst in the original and a green lane-coloured flash in ours.
  - Normal guitar flashes match.
  - Evidence: sbs/hitflash.png
- **GAP-062 | Assets | minor | S**
  - What: every boot logs `config/gen/guitars.dtb` and `config/gen/gh2.dtb: File not in archive`, GH2 leftovers looked up by chars/campaign.
  - Evidence: logs/*.log
- **GAP-063 | Venue look, small_club_01 | minor (verify, songs differ) | M**
  - What: ours is darker and greener than the original's gig in the same venue.
  - Median luminance outside the HUD: 24.4 vs 34.4. Mean RGB 29/31/24 vs 42/33/28: the original is warm, ours green-grey.
  - Ours is WGTB drums; the original is EOTT guitar.
  - Evidence: tools/lum.py on xref/round5/tour/gig1 vs audit2/drums

New gaps by severity: **0 blocker, 5 major** (052, 053, 054, 055, 058), **8 minor** (051, 056, 057, 059, 060, 061, 062, 063).

## 3. Matches (measured)

- **Results and pause screens:**
  - Results MAD 11.2, results menu 6.1, pause 8.2, song failed 5.7.
  - Extras 7.0, training 8.4, tour submenu 9.2.
  - Tour welcome 3.5, GIG COMPLETED 6.5, first-song hint 2.7.
- **Full-song numbers:**
  - Drums: final 99,925 = 99,925, streak 942 = 942.
  - Bass: 78,386 vs 78,385, 506/506 (100%).
  - Guitar: identical up to the original's manual Overdrive at 41.3 s (1,100 / 3,950 / 10,150 equal; 16,441 vs 16,429). Ours ends at 63,390 without Overdrive vs 68,877 with it; autoplay does not deploy Overdrive, so these are not comparable.
  - HLTW 1,724 = 1,724 and 8,633 vs 8,632. Today 725 = 725, 2,075 = 2,075, 8,975 = 8,975.
- **Drums HUD:**
  - Track, score box, meter, multiplier and gem lanes are at the same positions.
  - At resynced times the gem pattern is identical and the drum fill appears (ours 40.0-41.75 s).
  - Star counts match.
- **Bass HUD:** the blue bass-groove track, 6x badge, star meter and gem positions match (28,820 vs 28,819 at 59 s).
- **Song start in a 3D venue:** INTRO name-card shot 3.4 s = 3.4 s, then a wide shot (~4.4 s vs ~4.0 s), then a guitar close-up. The title card appears at song start in both.
- **Band motion:** brightness-normalised frame-difference energy in wide shots, ours vs original:
  - left 40.5 vs 39.3
  - drummer area 44.7 vs 37.3
  - right 41.9 vs 39.8

  The band plays with similar motion.
- **Menus:**
  - Title background fade ~700 ms in both; submenu push timing within 20 ms.
  - Song list scroll window; difficulty panel within 5 px.
  - Loading full-frame MAD 4.8; menu video brightness 15/23 vs 14/23.
- **First-boot dialogs:** the frame, buttons and helpbars of all 4 compared dialogs are identical; the differences are only in the text (GAP-051, GAP-052).
- **Practice space and tour:**
  - Band select MAD 13.0 and lobby 13.4.
  - The Boston map, gig rows, difficulty and hub layouts match.
  - The tour gig is small_club_01 with the same first shots.

## 4. Could not compare

- The original's audio: no audio capture exists. Ours plays the scripted SFX names, but loudness and timing are unchecked.
- Vocals (no microphone in Xenia).
- Character skin and faces (Xenia texture bug).
- An exact camera-cut comparison in the same 3D venue (needs an original capture with a forced venue and 4+ fps).

## Top 15 open gaps (priority order)

1. GAP-034 video_04 look (washed white, no echo trails, unreadable title): major, M
2. GAP-032 video_02 palette (purple/navy instead of green/khaki): major, M
3. GAP-054 stray "guitar18" name label in normal song shots: major, S
4. GAP-053 tour intro name card shows "guitar16" instead of the rocker's name: major, S
5. GAP-055 drums results would show 78% for a perfect run (942/1195 gems): major, S
6. GAP-052 first-boot how-to shows the Drum page for a guitar player: major, S
7. GAP-013 frame hitches of 420-620 ms on menu transitions (causes GAP-012's +590 ms): major, M
8. GAP-058 3D-venue camera holds too long (6-8.7 s vs ~3 s): major, M (verify)
9. GAP-020 doves fly after the GUITAR press, not 3.5-6 s after entering: minor, S
10. GAP-033 video_03 missing the RGB ghosts and poster colours: major, M
11. GAP-043 / GAP-059 creator and hub framing plus missing depth of field: major/minor, M
12. GAP-008 right octopus tentacle missing on every main and submenu screen: minor, M
13. GAP-002 PRESS START cuts instead of fading (100 ms vs 350 ms): minor, S
14. GAP-029 remaining unhandled script messages (BandHighlight focus, on_game_lost, tour player stats ...): major, M
15. GAP-056 song list helpbar does not alternate the HOLD hints, with GAP-036 score drift (-100 on video_04) next: minor, S
