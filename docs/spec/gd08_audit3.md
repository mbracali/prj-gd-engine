# Rock Band 2 port (gd08) vs original: audit 3, 2026-12-28/29

One list of every difference observed between the original Rock Band 2 (Xbox 360, run in the Xenia emulator) and our port (`gd-game-08/engine/build/devv/gd08`, branch feature/wave-14-rockband2plusplus, HEAD 3fe579f1, not rebuilt for this audit). Observed behaviour only: screen, element, what each shows, how it was measured, where the evidence is, how to reproduce.

## Method

- Original: native Linux Xenia on its own X display, 1280x720 guest frame grabbed 1:1 (stills, and recordings at 3-30 fps stamped with the host clock). Profile "Tester" signed in; guitar pad unless stated; Extras > Modify Game > No Fail Mode and Select Venue Screen on for most runs (the venue screen lets the original play the same venue as ours). For matched scores and timings the emulator's research autoplay patch was switched on for single runs and is switched off again.
- Ours: headless song-time and wall-clock screenshots, and a real 1280x720 window on a second X display recorded with the same grabber (true wall-clock timing). Scripted keys through GD08_KEYS; logs with GD08_UILOG=1, GD08_SFXLOG=1, GD08_SHOTLOG=1.
- All positions are px in the 1280x720 frame; colours are RGB 0-255; times are ms or s as stated.
- Evidence root: `~/gd-scratch/gd08/fa/` (`sbs/` side-by-side sheets, `orig/` original stills and recordings, `ours/` ours, `logs/` our logs, `tools/` scripts, `notes/` the raw notes of each pass, `BRIEF.md` how to run both). In the items, paths starting with `fa/`, `sbs/`, `orig/`, `ours/`, `logs/` or `tools/` are under that root.
- Reproduce helpers: original input `fa/tools/p.sh <buttons>` (a = green/confirm, b = red/back), still `fa/tools/s.sh NAME`, recording `fa/tools/rec4.py`; original boot + sign-in + modifiers `fa/tools/nc_restore.sh` or `fa/tools/nb2_go.sh`; ours `fa/tools/ours.sh` (headless), `fa/tools/oursx.sh` and `. fa/tools/run.inc; run NAME <tokens>` (real window, tokens: key names, wN waits, sLABEL stills).
- Five passes: lead (boot, attract, main menus), A (menus and flows), B and B2 (in-song), C and D (Tour, creator, Rock Shop). Later passes corrected earlier ones; the corrected items were removed: the "drum fill gems not scored" item was a capture artefact (ours ends on 99,925 = original), the "hub Confirm after Down" item is really A3 "PLAY CHALLENGE opens the tour gig guide", and the "bodies narrower" item is kept in its measured form (male default only).

## Emulator limits that shaped the coverage (not port bugs)

- Character skin, face and hand textures are drawn as rainbow noise by the emulator: skin was never compared.
- No audio can be captured from the emulator: every sound item is ours-only, judged for plausibility.
- The microphone does not work: the original cannot sing; vocals were compared for layout only.
- Tutorial lessons and the calibration countdown hang in the emulator after their first screens.
- Usually only the first song after an emulator boot plays; some songs hang even then. One boot per song.
- The emulator froze when a slider or colour strip was pushed repeatedly at its end stop.
- Random elements (camera shot within a category, band members, video-venue palettes) differ per play: such comparisons use averages over many matched times and are marked "check" where one run per side was all there was.

## Top 15 (fix order)

1. Rock Shop is unusable: black room with no rocker, category and item card drawn over each other with template text, no money shown, every purchase refused, no purchase flow; Hair Salon, Tattoos / Face Paint (Art Maker), Make-up, Instruments and My Closet are all broken the same way (blockers, Tour pass 1 and 2).
2. Tutorials give a black screen with no input; Practice Mode shows empty section lists and never starts; Calibration cannot get past its intro screen (blockers, Menus).
3. Big Rock Ending is not played: no ending lanes, no ENDING BONUS counter or emblem, wrong final score (blocker, In-song pass 2).
4. PLAY CHALLENGE opens the tour gig guide (the challenge screens do not exist); BAND PROFILE is empty; Make a Setlist in the gig guide has no song chooser and then hangs on an empty stage (blockers, Tour).
5. Song end: no win sequence. In the menus' flow the venue turns flat green behind the track for about 6 s; started directly, the track and HUD stay over the win shot; the band has no win animation, no end flames, no gold fold-away (major).
6. Song failed in a 3D venue: no lose camera shot, no lose animation, the track just disappears (major).
7. Song list buttons: short Yellow (next category) does nothing, holding Yellow shows no category menu, Green acts on press so "hold to make a setlist" never triggers; Make A Setlist panel and its undo are wrong; hold-scroll has no 1000 ms initial delay (major).
8. Big club lighting about 20 % darker (luma 37.4 vs 46.7 over 31 matched times in Saville Row / big_club_08): haze, stage wash and the red look are missing; far-shot crowd softer, less green, 20 % less motion (major).
9. Music-video venues: palettes and schedule differ in all four; video_04 uses a salmon/pink ground the original never shows; video_01 is 25-40 % darker (major).
10. Solo: result text is always "GOOD SOLO!" / "5000 POINTS"; the percentage box empties before the solo ends; HUD stars never turn gold (major).
11. Character creator: face / hair / facial-hair values missing or shown as internal ids (male and female); eye colour and skin swatch strips and hair colour popups missing; CHANGE CAMERA ANGLE dead (the original cycles 4 cameras); a new rocker is always the same instead of random; the male default body is 0.65-0.8x as wide as the original (major).
12. Lobbies: CHOOSE CHARACTER lists only "(random)" (no session musicians, no preview); Tug of War / Score Duel lobbies have a red diagonal band, wrong slot icons and a wrong PRESS START bar; a second controller cannot join the Tour lobby (major).
13. Tour: venue list rows are blank, VIEW SETLIST and VIEW PROFILE do nothing, the new-venue offer page is skipped, a locked venue can be opened, CHOOSE DIFFICULTY shows a club stage instead of the city map for a saved band, band select row lacks logo and icons (major).
14. Boot and attract: the four logo cards are missing, the idle cycle replays the intro cinematic before the attract video, the attract video has no logo / PRESS START overlay (major).
15. Extras and Options: Select Venue Screen modifier has no effect and Quickplay lists every disc song; Leaderboards flow and pages wrong or empty; Modify Game lacks the three LOCKED rows and the confirm dialog's feature line; Credits text differs; Vocal Options value and slider defaults wrong (major).

## Venue names

The original's SELECT VENUE names map to our venue ids in id order (Charles Pub = small_club_01 ... The Underground = small_club_08, Ramp Arts = big_club_01 ... Saville Row = big_club_08); the full table is in the supporting section "Venue name mapping" near the end.

## Areas not audited (summary; details per pass at the end)

- All original audio: mix, fades, menu sounds, crowd, preview start delay.
- Vocals beyond layout (lyrics colours while singing, pitch tube states, phrase ratings, tambourine); band scoring (unison, band multiplier, saves).
- Tutorial lessons, calibration tests, Drum Trainer, Performance Mode and the locked modifiers, Xbox LIVE rows, Music Store beyond its dialog, versus modes beyond their lobbies.
- Tour beyond the second gig: other cities, world map, vehicles, staff, offers, special-rule gigs, encore.
- Band members per slot, body proportions on stage, instrument textures, drummer / strum / lip sync against the original (random members per play, skin noise); HOPO gem look, whammy, Overdrive-ready pulse, crowd hands at Overdrive; 2- and 3-player track sizes in ours; pause in ours when started with --song.
- Big rock ending with a human player and on drums / bass; fail static in a 3D venue in the original (only a video-venue fail reference exists).

## Index by severity

Counts: **17 blocker, 58 major, 46 minor, 2 reference-only** (123 items).

**Blocker**

- A3-012 Tutorials: black screen, no input
- A3-013 Practice Mode from the Training menu: section lists are empty and practice never starts
- A3-015 Practice pause menu / quit (original reference; ours unreachable)
- A3-025 Calibration cannot get past the intro screen
- A3-056 Big Rock Ending is not played: no ending lanes, no ENDING BONUS counter, no bonus emblem; the gems under it are shown and scored
- A3-067 Rock Shop: the 3D shop room and the rocker are not drawn (black background)
- A3-068 Rock Shop: category screen and item card are drawn on top of each other with template placeholder text
- A3-069 Rock Shop: money is not shown (tag shows an empty circle), and every purchase is refused
- A3-070 Rock Shop: purchase flow missing (colour pickers, Purchase? dialog, Purchased state)
- A3-073 BAND PROFILE page is empty
- A3-095 PLAY CHALLENGE opens the tour gig guide; the challenge mode screens do not exist
- A3-100 HAIR SALON: category rows drawn over a placeholder item card; hair "purchase" shows wrong popup and no price
- A3-101 TATTOOS and FACE PAINT: the Art Maker cannot be entered; leaving the slot screen leaves a screen of template text
- A3-103 MAKE-UP: same overlapped placeholder card; item popup shows an internal id
- A3-104 INSTRUMENTS: placeholder card text, no instrument list, purchase always refused
- A3-105 MY CLOSET: owned items are not listed; no ADD ART / CHOOSE COLOR / CHOOSE FINISH
- A3-116 Make a Setlist: no song chooser, and the gig then hangs on an empty stage

**Major**

- A3-001 Publisher/rating logos missing at boot
- A3-002 Title idle cycle shows the intro cinematic first instead of the attract video
- A3-003 Attract video has no logo / PRESS START overlay
- A3-008 Vocal Options: VOCAL STYLE value text missing
- A3-009 Vocal Options: MIC SENSITIVITY and MIC VOLUME default knob positions wrong
- A3-016 Quickplay song list shows every disc song; the original only lists the unlocked ones
- A3-017 Select Venue screen missing
- A3-021 Leaderboards entry dialog returns to Extras instead of opening the leaderboard menu; text replaced
- A3-023 Leaderboard song list lacks the "Career Leaderboard" row and has the Quickplay-only rows
- A3-024 Leaderboard table: header shows "0" instead of the board name, filter text differs, helpbar differs
- A3-026 Modify Game: the three LOCKED rows are missing
- A3-027 Modifier confirm dialog: the feature list line is blank
- A3-028 Select Venue Screen modifier has no effect
- A3-032 Credits text scroll shows a different credits list and title
- A3-034 Song list: NEXT CATEGORY (yellow) does nothing
- A3-035 Song list: category menu on Yellow hold is missing
- A3-036 Song list: Green acts on press; "hold to make a setlist" is missing
- A3-037 Make A Setlist: Back leaves the song list instead of undoing a pick
- A3-038 Make A Setlist: panel, picked rows and focus differ
- A3-039 Song list scrolling: no initial hold delay before auto-repeat
- A3-041 Band lobby CHOOSE CHARACTER list only has "(random)"
- A3-042 Tug of War / Score Duel lobby: red diagonal band across the room
- A3-043 Tug of War / Score Duel lobby: slot icons and the one-player state
- A3-044 Song end: no win cameras; the venue goes blank behind the track for ~6 s
- A3-047 Big club lighting is about 20 % darker; stage wash, haze and the red chorus look are missing
- A3-048 Song end: track and HUD stay on screen over the win shot; no end flames, no gold fold-away; band has no win animation
- A3-049 Fail in a 3D venue: no lose shot found, no lose animation; track just disappears
- A3-057 Solo result text is always "GOOD SOLO!" / "5000 POINTS", whatever the result
- A3-058 Solo percentage disappears before the solo ends and never shows the final value
- A3-059 HUD stars never turn gold
- A3-060 Music-video venues: palettes and their schedule differ; video_04 uses a salmon/pink background the original never shows; video_01 is 25..40 % darker
- A3-061 Crowd in far shots: softer (4x lower detail), less green, 20 % less motion
- A3-071 Rock Shop main menu: "INK & SCISSORS" and "INSTRUMENTS" wrap in the middle of a word
- A3-072 Rock Shop: CHANGE CAMERA ANGLE does nothing
- A3-074 VIEW PROFILE on the band select screen does nothing
- A3-075 Band select row: band logo tile and difficulty/member icons missing; shows the career score instead
- A3-080 CHOOSE CHARACTER popup with a saved rocker: order, header and preview differ
- A3-082 MODIFY FACE: values are missing or shown as internal ids
- A3-083 MODIFY FACE: EYE COLOR swatches missing; MODIFY BODY: SKIN swatches missing
- A3-084 Hair / facial hair: CHOOSE MAIN COLOR and CHOOSE DETAIL COLOR popups missing
- A3-087 New rocker is always the same; the original randomises look, attitude, weight and height
- A3-088 CHANGE CAMERA ANGLE does nothing in the creator
- A3-091 CHOOSE DIFFICULTY from a saved band shows a club stage instead of the Boston map
- A3-094 Walk rb_shop_items cannot start
- A3-096 LEADERBOARDS > SOLO / BAND BY SONG: the song list has no "Career Leaderboard" row and shows the Quickplay extras
- A3-097 Leaderboard pages are empty and carry the wrong header / hints
- A3-098 Back from the BAND BY FANS board goes to SELECT SONG instead of the leaderboards menu
- A3-102 "PLAYSTATION.Store" label and other template strings visible in the shop
- A3-107 CHANGE CAMERA ANGLE: the original cycles 4 cameras (reference for pass C's "does nothing" item)
- A3-108 FEMALE rocker: face type and hair names (reference) - ours shows internal ids
- A3-109 SKIN: 7 tones (reference for the missing swatch strip)
- A3-111 Body widths: the MALE default is clearly too narrow, the FEMALE default is not (firms up pass C's item)
- A3-112 A second controller shows "Join" on the bass slot, but its Confirm starts the tour for player 1
- A3-115 VIEW SETLIST does nothing
- A3-118 Venue list (CHOOSE VENUE): venue names, NEW tag, padlock and requirement lines are not drawn
- A3-119 A locked venue can be opened
- A3-120 New-venue offer page is skipped
- A3-123 Tour / career walks cannot start (stale main-menu path)

**Minor**

- A3-004 FPS counter drawn on every screen
- A3-005 Greyed DRUM TRAINER row almost invisible
- A3-006 Music Store sign-in dialog wraps one word later
- A3-007 Options submenu forgets its focus after Back from a sub-screen
- A3-010 Setting edit state: helpbar does not change to CANCEL / CONFIRM SETTING; no arrows
- A3-011 Character Data on an empty save: CHOOSE ROCKER helpbar and select sound on an empty list
- A3-014 Practice song list has the (Make A Setlist) row
- A3-018 Results screen: star icon missing next to the score
- A3-019 Song intro name card shows "Guitarist" instead of a character name
- A3-020 Song Failed: HUD lingers ~1.5 s and helpbar appears immediately
- A3-022 Leaderboard menu: TUG OF WAR and SCORE DUEL are not greyed
- A3-029 Unchecking a modifier is not shown until the focus moves
- A3-030 Performance Mode toggles without the confirm dialog (original not captured)
- A3-031 Unlock-code entry has no keyboard
- A3-033 Song list header plural: "(1 SONGS)"
- A3-045 Quickplay submenu -> song list transition: different flash colour and 0.4 s longer
- A3-046 Pause > QUIT: a LOADING screen for 7 s or more before the main menu
- A3-050 Overdrive lasts about 0.3 s longer than the energy should give
- A3-051 Overdrive award sound fires at the phrase end marker, 0.2 s after the award is shown
- A3-052 Intro sounds play up to 2 s before the track is visible
- A3-053 Intro name card and track label show "Player 1" instead of the signed-in profile name
- A3-054 Directed cuts land 0.25..0.5 s early (or late) compared with the original
- A3-055 Small club is slightly redder than the original
- A3-062 Crowd meter drops about 1.4 s earlier after the first miss
- A3-063 Venue does not brighten while the player is failed
- A3-064 Held sustain tail is thinner
- A3-065 Solo track surface is about 15 % less blue; extra sparks rise up the track during the solo
- A3-066 Unison bonus box leaves earlier
- A3-076 Band select (no band focused / fresh save): a rocker stands in the room behind the panel
- A3-077 LEADERBOARDS: TUG OF WAR and SCORE DUEL are selectable; entry message differs
- A3-078 Hub: no depth of field, no film grain; rocker larger and brightly lit
- A3-079 Hub camera drift is much smaller
- A3-081 Lobby: the ready rocker stands ~100 px further right and is slimmer
- A3-085 Edit state of list rows has no arrowheads
- A3-086 Slider edit state colour: white instead of yellow
- A3-089 Helpbar does not grow for the second hint row
- A3-090 Creator preview: no film grain, different focus falloff
- A3-092 Gig guide: the city map is ~25% darker
- A3-093 First-gig "Congratulations!" page wraps 67 px wider
- A3-099 Reference: with a modifier active the original blocks Battle of the Bands with its own message
- A3-110 WEIGHT / HEIGHT sliders have 5 positions in the original, 7 in ours
- A3-113 Results card: the award line is missing
- A3-114 Full-length Expert autoplay gig: the score differs by 1 point between two runs of ours
- A3-117 Gig guide opens with the first row focused; the original focuses the newest row
- A3-121 Second gig: "New gigs available" says 5, the original says 4
- A3-122 Second venue's gig guide: one extra NEW tag (so "5 new gigs" instead of 4); VIEW SETLIST on the locked showcase shows nothing

**Reference**

- A3-040 Sort change keeps the focused song (original); ours not verified
- A3-106 Reference (original only): drum player's INSTRUMENTS

# Items by area

## Boot, title, attract, main menu

- **A3-001 | Publisher/rating logos missing at boot** | Boot | major
  - Original: before the intro cinematic, four cards on black, centred, each about 3.4 s with a fade: ESRB "TEEN" rating card (about 0.8-4.0 s after launch), MTV Games logo (4.0-7.5 s), Harmonix logo (7.5-11.0 s), EA logo (11.0-14.25 s). The cinematic starts at 14.25 s.
  - Ours: no cards at all; the intro cinematic's first frame is on screen 0.5 s after launch.
  - Measured: 4 fps recording of the original from launch (frame-difference timeline), 0.5 s screenshots of ours.
  - Evidence: fa/sbs/orig_boot_sheet.jpg (original), fa/sbs/ours_bootmovie_sheet.jpg (ours), fa/orig/boot/.
  - Reproduce: original: launch and do not press anything. Ours: launch without GD08_SKIP_MOVIES (`fa/tools/ours.sh bootmovie 96 "500,1000,..." ""`).

- **A3-002 | Title idle cycle shows the intro cinematic first instead of the attract video** | Title / attract | major
  - Original: title idle 32 s -> black ~2 s -> attract video (gameplay footage, 117 s) -> title 35 s -> intro cinematic (94.5 s, without the logo cards) -> title ... (alternating, attract video first).
  - Ours: title idle 30 s -> intro cinematic again (98 s, right after it was shown at boot) -> title 30 s -> attract video (118 s) -> title 28 s -> cinematic ...
  - Measured: real-time recordings of both from launch with nothing pressed; original 3 fps for 300 s, ours 2 fps for 440 s; times are seconds since launch. Original: title 111.5, attract 143.5-261, title 261-296, cinematic 296. Ours: title 102, cinematic 132-230, title 232-262, attract 266-384, title 386-414, cinematic 414.
  - Evidence: fa/sbs/orig_boot2_sheet.jpg, fa/sbs/orig_title_attract_a.jpg, orig_title_attract_b.jpg (original); fa/sbs/ours_bootx_sheet.jpg (ours); recordings fa/orig/boot2, fa/ours/bootx (ours frames in this one run are offset by the capture window: crop 1138x640+71+80).
  - Reproduce: launch each and wait 7 minutes without input (ours: `fa/tools/oursx.sh bootx 440 2 ""`).

- **A3-003 | Attract video has no logo / PRESS START overlay** | Title / attract | major
  - Original: during the whole attract video a small white-outlined ROCK BAND 2 logo (about x 520-760, y 560-620) with PRESS START under it (about y 640-665) stays at the bottom centre over the footage.
  - Ours: the attract video plays full screen with nothing over it.
  - Measured: frames at matching points of the video in both.
  - Evidence: fa/sbs/boot_frames_orig_top_ours_bottom.jpg (middle column), fa/sbs/ours_attract_frames.jpg, fa/sbs/orig_boot2_sheet.jpg.
  - Reproduce: as the item above.

- **A3-004 | FPS counter drawn on every screen** | All screens (real window) | minor
  - Original: nothing in the top-left corner.
  - Ours: a green "120 FPS" text at about x 20-70, y 14-24 on the title, the menus and in game when run in a real window with default settings (not during videos). If this is a development default, it must be off in the default configuration.
  - Measured: seen in every real-window recording of this audit.
  - Evidence: fa/sbs/menus1.jpg, fa/sbs/ours_attract_frames.jpg.
  - Reproduce: ours: `fa/tools/oursx.sh x 30 2 "" GD08_SKIP_MOVIES=1`.

- **A3-005 | Greyed DRUM TRAINER row almost invisible** | Training submenu (guitar controller) | minor
  - Original: the disabled third row DRUM TRAINER is drawn as a dark grey bar with readable mid-grey text (text about RGB 70/70/70 on a 40/40/40 bar) at y 370-410.
  - Ours: the row is there but its bar and text are nearly black (text hardly readable).
  - Measured: full-resolution crop x 200-840, y 220-420 of both stills.
  - Evidence: fa/sbs/menus1_crops.jpg (top row), fa/orig/st/tr_sub.png, fa/ours/m1/st/tr_sub.jpg.
  - Reproduce: original: main > TRAINING with a guitar. Ours: `. fa/tools/run.inc; run m1 start w6 down down confirm w5 str_sub`.

- **A3-006 | Music Store sign-in dialog wraps one word later** | Main menu > MUSIC STORE dialog | minor
  - Original: line 1 ends "...you must be signed into", line 2 starts "an Xbox LIVE enabled gamer profile..." (line 1 x 275-1010).
  - Ours: line 1 ends "...signed into an", line 2 starts "Xbox LIVE enabled..." (line 1 x 258-1030).
  - Measured: crop x 190-1090, y 280-410 of both stills.
  - Evidence: fa/sbs/menus1_crops.jpg (middle row), fa/orig/st/store1.png, fa/ours/m1/st/store1.jpg.
  - Reproduce: main menu > MUSIC STORE in both.

## Menus and flows (Options, Extras, Training, Quickplay, lobbies, pause, results)

- **A3-007 | Options submenu forgets its focus after Back from a sub-screen** | Options submenu (and probably every submenu) | minor
  - Original: returning from MANAGE DATA lands on the OPTIONS submenu with MANAGE DATA still highlighted (same for GAMEPLAY SETTINGS); the Quickplay submenu also keeps BAND QUICKPLAY / TUG OF WAR / SCORE DUEL highlighted after backing out of their lobbies; the main menu keeps its row too.
  - Ours: after Back from AUDIO/VIDEO SETTINGS or MANAGE DATA the submenu is rebuilt with the first row (GAMEPLAY SETTINGS) highlighted; a following `down confirm` opens AUDIO/VIDEO again. (Main menu row IS remembered in ours.)
  - Measured: stills after Back. Original orig/st/op_after_md.png, opt_end.png (MANAGE DATA yellow), nA_tw0.png (BAND QUICKPLAY yellow after leaving the band lobby), nA_sd1.png (TUG OF WAR). Ours ours/nA_opt3/st/op_b.jpg and nA_md1/st/md_cbb.jpg (GAMEPLAY SETTINGS yellow), and in ours/nA_opt2 four consecutive "back, down, confirm" all re-entered options_console_screen (logs/oursx_nA_opt2.log).
  - Evidence: fa/nA/o4-style sheets not kept; see the stills above.
  - Reproduce: original: Options > Manage Data, b. Ours: `run x start w6 down down down confirm w4 down down confirm w4 back w3 sX`.

- **A3-008 | Vocal Options: VOCAL STYLE value text missing** | Options > Gameplay Settings > Vocal Options | major
  - Original: row 1 shows the label VOCAL STYLE (italic, yellow when focused) and, to its right at x~720-850 y~333, the current value "Scrolling" in grey-white regular type.
  - Ours: only the label; nothing is drawn where the value goes, and pressing confirm/left/right on the row never shows a value.
  - Measured: full-res crop pair (x 340-940, y 130-550).
  - Evidence: fa/sbs/nA_options_vocal_audio.jpg (top row: original | ours | -).
  - Reproduce: original Options > Gameplay Settings > Vocal Options. Ours: `run x start w6 down down down confirm w4 confirm w3 down w1 confirm w3 svo1`.

- **A3-009 | Vocal Options: MIC SENSITIVITY and MIC VOLUME default knob positions wrong** | Vocal Options | major
  - Original: MIC SENSITIVITY knob sits at ~40% of the track (knob x~752 on a track x 678..880), MIC VOLUME knob at the right end (x~862).
  - Ours: both knobs sit at the far left end of the track (x~948-950 in the crop = track start), i.e. both read as minimum.
  - Measured: knob x in the same crop of both stills (fa/sbs/nA_options_vocal_audio.jpg top row).
  - Evidence: fa/sbs/nA_options_vocal_audio.jpg
  - Reproduce: as above.

- **A3-010 | Setting edit state: helpbar does not change to CANCEL / CONFIRM SETTING; no arrows** | Vocal Options, Audio Settings | minor
  - Checked against the original afterwards: needing Confirm before left/right is CORRECT (original: Right on VOCAL STYLE without Confirm does nothing, orig/st/nA_O2.png). What differs: in the original edit state the helpbar reads red "CANCEL" / green "CONFIRM SETTING" and the value is drawn white between two small grey arrowheads ("< Scrolling >"); Confirm commits (value back to grey, label yellow), Left/Right change it (Scrolling <-> Static). In ours the helpbar stays "BACK" / "CHANGE SETTING" in the edit state (also on the Audio sliders, ours/nA_opt3/st/aa1c.jpg) and no arrowheads are drawn.
  - Evidence: fa/sbs/nA_vocal_style_edit_orig_ours.jpg; orig/st/nA_O3.png..nA_O8.png.
  - Ours: left/right on a focused slider row does nothing; Confirm enters an "edit" state (label turns white, the track turns bright white), then left/right move the knob (4 lefts moved INSTRUMENTS from the right end to ~75%), Back leaves the edit state. In Vocal Options the edit state on VOCAL STYLE leaves NO row highlighted at all (ours/nA_opt2/st/vo1c.jpg).
  - Evidence: ours/nA_opt3/st/aa1r.jpg (right ignored), aa1c.jpg (edit state), aa1clll.jpg (knob moved), aa1cb.jpg.

- **A3-011 | Character Data on an empty save: CHOOSE ROCKER helpbar and select sound on an empty list** | Options > Manage Data > Character Data | minor
  - Original: (profile with one rocker) list shows the rocker name "Ady" in the ornate font on a yellow focus bar at y~218 of the panel crop; helpbar BACK / CHOOSE ROCKER. Empty-profile state not captured.
  - Ours (fresh save): header and "CHOOSE A CHARACTER TO MODIFY:" with an empty list, helpbar still offers CHOOSE ROCKER and Confirm plays `button_select` although nothing happens.
  - Evidence: orig/st/md_char.png; ours/nA_md1/st/md_c.jpg, md_cc.jpg; logs/oursx_nA_md1.log.
  - Reproduce: ours `run x start w6 down down down confirm w4 down down confirm w4 confirm w4 smd_c confirm w3 smd_cc`.

- **A3-012 | Tutorials: black screen, no input** | Training > Tutorials > any tutorial | blocker
  - Original: after choosing a tutorial the camera sits on a 3D CRT television on a desk (VCR below with counter digits): screen dark first, then SMPTE-like colour bars, then the tutorial title drawn on the bars in outlined caps ("FREAKIN' HARD GUITAR", 3 lines), then the lesson ("LESSON 1: FRETTING" top-left of a white TV screen). Start opens PAUSED with RESUME / RESTART TUTORIAL / RESTART LESSON (grey) / PREVIOUS LESSON (grey) / NEXT LESSON / QUIT, helpbar "RETURN TO LESSON" (red) / SELECT (green); the list does not wrap.
  - Ours: after confirm on BASIC GUITAR the log reaches tutorials_loading_screen > tutorials_postloading_screen > tutorials_guitar_main_screen and plays `music_intro.cue`, but the picture stays black (frame mean RGB 0.18/0.22/0.10 of 255) for at least 35 s; Start, up/down, confirm produce no picture, no sound-log line and no screen change. Same in the real window (dummy and disk audio drivers) and headless, with GD08_SKIP_MOVIES=1 and with GD08_SKIP_BOOT=1 (movies on).
  - Measured: frame means of ours/nA_tut2/st/{tu4,tu6,tp1}.jpg; headless stills ours/nA_tut3/s_28000..57000.png all black.
  - Evidence: fa/sbs/nA_tutorial_orig_top_ours_bottom.jpg; logs/oursx_nA_tut.log, logs/ours_nA_tut3.log.
  - Reproduce: original Training > Tutorials > a. Ours: `run nA_tut start w6 down down confirm w4 confirm w5 stu1 confirm w3 stu2 w13 stu5 start w3 stp1`.

- **A3-013 | Practice Mode from the Training menu: section lists are empty and practice never starts** | Training > Practice Mode | blocker
  - Original: SELECT SONG > CHOOSE DIFFICULTY (part, then difficulty) > SELECT START SECTION: right-aligned italic caps list FULL SONG / INTRO / VERSE 1 / CHORUS 1 / MAIN RIFF 1 / VERSE 2 / CHORUS 2 ... (text right edge x~628, rows 26 px apart from y~478 at 1280x720 for Spirit in the Sky), focused row on a cyan bar; > SELECT END SECTION (same list, the chosen start row keeps a cyan bar) > SELECT SPEED (FULL SPEED, 90%..50% SPEED) > ~8 s later the practice room: fixed rehearsal-room backdrop (arched window with pink skull lights, amps, guitars on stands), track in the middle, HUD top-left "(yellow button) Change Speed / 80%", top-centre section name "INTRO", top-right "BEST 0%" above a large "0%"; no crowd meter, no score.
  - Ours: SELECT START SECTION and SELECT END SECTION show only the cyan focus bars: no row text at all (Eye of the Tiger and So What'cha Want). SELECT SPEED draws correctly, but Confirm on any speed only plays `button_select`: the log never leaves practice_sel_speed_screen and 14 s later the screen is unchanged. Practice is unreachable from the menus. Each Confirm in the section screens also logs `button_select` twice.
  - Measured: stills at each step; log tail (no goto_screen after practice_sel_speed_screen) in logs/oursx_nA_prac2.log, nA_prac3.log, nA_prac4.log (disk audio driver, same result).
  - Evidence: fa/sbs/nA_practice_orig_top_ours_bottom.jpg (top original: start section, end section, speed, practice HUD; bottom ours: empty start, empty end, speed, still on speed 30 s later).
  - Reproduce: original Training > Practice Mode > a (random song) > a > a > a (FULL SONG/INTRO) > a > down down a. Ours: `run nA_prac3 start w6 down down confirm w4 down w1 confirm w6 down down down w2 confirm w5 confirm w4 confirm w6 spr4 down w1 confirm w4 spr6 confirm w5 spr7 down down w1 confirm w14 spr10`.

- **A3-014 | Practice song list has the (Make A Setlist) row** | Training > Practice Mode > Select Song | minor
  - Original: practice list starts "(Random Song)", then the WARMUP header; no "(Make A Setlist)" row; helpbar right side shows HOLD FOR CATEGORY MENU (yellow) / CHOOSE SONG (green) and never "HOLD TO MAKE A SETLIST".
  - Ours: same list as Quickplay: "(Random Song)", "(Make A Setlist)", WARMUP...; helpbar offers HOLD TO MAKE A SETLIST.
  - Evidence: orig/st/nA_pr1.png; ours/nA_prac2/st/pr1.jpg.
  - Reproduce: Training > Practice Mode in both.

- **A3-015 | Practice pause menu / quit (original reference; ours unreachable)** | Practice pause | blocker (part of the item above)
  - Original: PAUSED: RESUME / RESTART / LEFTY MODE (checkbox) / PRACTICE NEW SECTION / NEW SONG / QUIT; no wrap; QUIT returns straight to the main menu with TRAINING highlighted, without a confirm dialog (orig/st/nA_pp0.png, nA_pp1.png, nA_pq1.png).
  - Ours: not reachable (see above).

- **A3-016 | Quickplay song list shows every disc song; the original only lists the unlocked ones** | Solo Quickplay / Practice > Select Song | major
  - Original (fresh profile, also signed out): BY DIFFICULTY headers read WARMUP (11 SONGS), APPRENTICE (7 SONGS), SOLID (1 SONG), MODERATE (1 SONG) and the list ends there (last row PDA); WARMUP order: Eye of the Tiger, Float On, Today, Hungry Like the Wolf, Cool for Cats, Pretend We're Dead, My Own Worst Enemy, We Got the Beat, That's What You Get, Rebel Girl, So What'cha Want. Band Quickplay shows WARMUP (12 SONGS).
  - Ours: WARMUP (12 SONGS) with "One Step Closer" between My Own Worst Enemy and We Got the Beat (a song the original's solo list does not offer yet), APPRENTICE (12 SONGS); the info card says "12 Songs / 12 Disc Songs".
  - Measured: header counts read from stills; original orig/st/nA_l0.png, nA_l2.png ("11 Songs / 11 Disc Songs / 0 Download Songs"), nA_y1.png, nA_y2.png, nA_y4.png, nA_fh.png; ours ours/nA_qp1/st/q1c.jpg, ours/nA_res/st/list.jpg.
  - Evidence: fa/sbs/nA_songlist_orig_ours.jpg (count visible at the right edge).
  - Note: the original's count depends on Tour progress of the profile; ours has no locked-song state in Quickplay at all (and no "unlock all songs" Modify Game row to compensate, see Modify Game item).
  - Reproduce: Quickplay > Solo Quickplay in both.

- **A3-017 | Select Venue screen missing** | Solo Quickplay after song choice (Modify Game > Select Venue Screen on) | major
  - Original: with the modifier on, choosing a song opens SELECT VENUE: dark panel x 330..940, ornate title "SELECT VENUE" at y~105, 8 visible rows (22 px pitch, first row y~137), left-aligned at x~375, focus = olive bar with white notch marks; default focus "Charles Pub" (2nd entry); the list does not wrap. Entries in order: Cable Access Video Shoot, Charles Pub, The Wall, Heebie Jeebie's, El Ocho, Jimmy Astros, De Magische Tuin, The Rails, The Underground, Bibliotheque Morte, Stockholm Synthdrome, Alice's Free Love Cafe, Il Blue Dive, ... Cheap Shot Records, Sweaty's BBQ, 504 Cypress, Catedral 22, Ramp Arts, Orion Lounge, The Salt House, The Quarter Hole, ... The Snake Pit, The Establishment, Gas Works Tavern, Saville Row, Roche De Planete, Klub Weisbrot, Mjolnir Lodge, Discoteca di Luce, ... Teatro Fantasma, Gasolina, Chronos Club, Sullivan Square, The Bison Room, La Salle de Bal Royale, Ranstad Theater, Swedisphere Theater, ... Palace Hotel Ballroom, Hancock Theater, Il Grande Teatro Della Roccia, Bay City Theater, Klauragdalsholl, The Sealth Theater, Circo de Musica, Le Maison Scramme, Wilshire Forum, The Rockacabana, Gorilla Dome, Dynamite Palace, Bennelong Opera House, Penfold Dome, Das Krapfentheater, Empire Square Garden, Sheng Li Stadium, Echo Hangar, The Manor, Abazan Arena (about 57 rows; "..." = rows scrolled past between grabs). Helpbar BACK / SELECT. Back returns to the song list.
  - Ours: no such screen and (see Modify Game item) no way to turn it on; song choice goes straight to CHOOSE DIFFICULTY.
  - Evidence: orig/st/nA_q2.png, nA_v_up.png, nA_v8.png .. nA_v76.png, nA_w2.png.
  - Reproduce: original Extras > Modify Game > Select Venue Screen (YES), Quickplay > Solo > song.

- **A3-018 | Results screen: star icon missing next to the score** | Solo Quickplay results (0 notes hit) | minor
  - Original (We Got the Beat, Medium, No Fail, nothing played): title "WE GOT THE BEAT" (ornate, centred, y~92), below it the score "0" and a star icon side by side (centres x~602 and x~705, y~178), band x 0..1280 y 245..500 with gamertag "Tester", instrument icon, italic "MEDIUM", yellow-green "0%", "0 NOTE STREAK"; helpbar CONTINUE (green). Continue opens NEW SONG (white = focused) / REPLAY / EXIT (green), helpbar SELECT; EXIT returns to the main menu.
  - Ours (same song/difficulty, ended with GD08_END_AT=15000, nothing played): identical layout and texts ("Player 1" instead of the gamertag) but only the "0" is drawn; no star icon to its right. Post-results menu and EXIT match.
  - Measured: stills; original orig/st/nA_res1.png, nA_res2.png; ours ours/nA_res/st/r1.jpg, r3.jpg..r6.jpg.
  - Caveat: ours ended at 15 s of song time, the original after the full song; if the star count shown is "stars earned" both should still show the same thing for a 0 score.
  - Reproduce: original: Modify Game No Fail on, Solo Quickplay > We Got the Beat > Guitar > Medium, do not play. Ours: `oursx.sh nA_res ... GD08_END_AT=15000` with keys `start w6 confirm w4 confirm w6 down x11 confirm w5 confirm w4 confirm`.

- **A3-019 | Song intro name card shows "Guitarist" instead of a character name** | song start, Solo Quickplay | minor
  - Original: the intro card reads the rocker's name over the player name: "Penelope McQueen / Player 1" (signed out, random session musician), icon to the left.
  - Ours: "Guitarist / Player 1".
  - Evidence: orig/nA_fail frame at +10 s (fa/nA sheet), ours/nA_qp1/st/q4.jpg, ours/nA_res frames at 50.3-53.3 s.
  - Reproduce: Solo Quickplay any song, watch the first 3 s after loading.

- **A3-020 | Song Failed: HUD lingers ~1.5 s and helpbar appears immediately** | fail sequence | minor
  - Original (PDA, Expert, nothing played): at the fail the HUD (crowd meter, star bar, track) disappears on the same camera cut; 3.2 s of fail camera; SONG FAILED text zooms out from ~2x over ~0.8 s; the helpbar (SELECT) appears ~1.6 s after the screen. Texts: section name ("verse 1a", lower case), SONG FAILED, song title, "5% complete", RETRY (yellow focus) / CHANGE DIFFICULTY / NEW SONG / PRACTICE / QUIT right-aligned at x~832; no wrap; CHANGE DIFFICULTY asks "You will lose all unsaved progress if you continue. Are you sure you want to continue?" YES / NO (NO default) and YES goes to CHOOSE DIFFICULTY.
  - Ours (Eye of the Tiger, Expert, nothing played): same texts/layout/no wrap/dialog/destination. Differences: the crowd meter and the star bar stay on screen for ~1.5 s after the track fades (58.2 -> 59.7 s of the recording); fail camera 3.0 s; zoom ~0.6 s; the helpbar is already drawn in the first zoom frame. Section name is drawn "Intro" (capital I) - the original's casing for this section was not captured.
  - Measured: 5 fps original recording orig/nA_fail (press at T0=2331443528 ms: HUD off 36.8 s, screen 40.0 s, settled 40.8 s, helpbar 41.6 s); ours 10 fps ours/nA_fail (fail 58.2 s, screen 61.2 s, settled 61.8 s).
  - Evidence: fa/sbs/nA_songfailed_orig_ours.jpg.
  - Reproduce: original (No Fail off) Solo Quickplay > song > Expert, do not play. Ours: `run nA_fail start w6 confirm w4 confirm w6 down down down confirm w5 confirm w4 down down w1 confirm w50 sF0`.

- **A3-021 | Leaderboards entry dialog returns to Extras instead of opening the leaderboard menu; text replaced** | Extras > Leaderboards | major
  - Original: dialog "You will only be able to see local leaderboards while logged out of Xbox LIVE." (2 lines, centred, y~405-425) with CONTINUE; CONTINUE opens the leaderboard menu (SOLO / BAND BY FANS / BAND BY SONG / TUG OF WAR / SCORE DUEL) directly.
  - Ours: dialog "Online leaderboards are not available in GD-Engine." (one line) with CONTINUE; CONTINUE goes BACK to the Extras submenu (log: main_leaderboard_offline_screen -> main_community_screen (back)); only a second Confirm on LEADERBOARDS opens the leaderboard menu (no dialog the second time).
  - Evidence: fa/sbs/nA_leaderboards_orig_top_ours_bottom.jpg (column 1), ours/nA_lb/st/lb2.jpg, logs/oursx_nA_lb.log.
  - Reproduce: original Extras > Leaderboards > a. Ours: `run nA_lb start w6 down down down down confirm w4 confirm w4 slb1 confirm w4 slb2`.

- **A3-022 | Leaderboard menu: TUG OF WAR and SCORE DUEL are not greyed** | Extras > Leaderboards menu | minor
  - Original (not on Xbox LIVE): rows 4 and 5 (TUG OF WAR, SCORE DUEL) are disabled: grey text on grey-transparent planks; the first three rows are orange planks.
  - Ours: all five rows are orange/enabled looking.
  - Evidence: fa/sbs/nA_leaderboards_orig_top_ours_bottom.jpg (column 2).

- **A3-023 | Leaderboard song list lacks the "Career Leaderboard" row and has the Quickplay-only rows** | Extras > Leaderboards > Solo > instrument > Select Song | major
  - Original: first row "Career Leaderboard" (focused by default; card on the left titled "CAREER LEADERBO..." with "View career scores of all players" and the Rock Band logo as art), then WARMUP (12 SONGS) and the songs; no "(Random Song)" / "(Make A Setlist)"; helpbar HOLD FOR CATEGORY MENU / CHOOSE SONG. All 12 warmup songs are listed here (locked songs included), unlike Quickplay.
  - Ours: the Quickplay list: "(Random Song)", "(Make A Setlist)", WARMUP...; helpbar HOLD FOR CATEGORY MENU / HOLD TO MAKE A SETLIST. No career leaderboard can be opened.
  - Evidence: fa/sbs/nA_leaderboards_orig_top_ours_bottom.jpg (column 3).

- **A3-024 | Leaderboard table: header shows "0" instead of the board name, filter text differs, helpbar differs** | Leaderboards table | major
  - Original: strip under the LEADERBOARDS title reads "SOLO" (x~240), board name "CAREER LEADERBOARD" or the song (x~445-665), "NOW SHOWING: LOCAL PLAYERS" (x~730-1010); first block = instrument icon (white disc, 85 px) + skull icon + "1 Tester" + score "107,118" right-aligned at x~948; below it rows on a table, own row on a yellow bar (x 412..1012, 34 px high) with rank / name / score. Helpbar: BACK (red) left; right "HOLD FOR FRIEND MENU" (yellow) over "VIEW GAMER CARD" (green); no centre item.
  - Ours (Eye of the Tiger, guitar, fresh save): strip reads "SOLO", then "0" where the board name belongs, "NOW SHOWING: ALL PLAYERS"; empty table; helpbar has a centre item "CHANGE FILTER" (select icon) and right "NEXT FRIEND" over "VIEW GAMER CARD".
  - Measured: crops y 100..360 and y 650..720 of both stills.
  - Evidence: fa/sbs/nA_leaderboard_table.jpg (rows: original table, ours table, original helpbar, ours helpbar).
  - Caveat: the original profile had one career score; ours had none, so the empty table itself is not the difference. Whether the original's helpbar alternates to NEXT FRIEND was not recorded.
  - Reproduce: original Extras > Leaderboards > a > Solo > Guitar > Career Leaderboard. Ours: `run nA_ex2 start w6 down down down down confirm w4 confirm w4 confirm w4 confirm w4 confirm w5 confirm w5 slist down down down w2 confirm w5 slt2`.

- **A3-025 | Calibration cannot get past the intro screen** | Options > Calibration Settings | blocker
  - Original: CALIBRATE SYSTEM intro (CANCEL red / CONTINUE green) -> CONTINUE -> AUDIO CALIBRATION ("This test determines the amount of Audio Latency in your system. Every time you hear a drum hit, strum.", orange "CURRENT DELAY IS 0 MS", speaker icon; helpbar CANCEL, right "SET LAG MANUALLY" yellow over "CONTINUE" green) -> yellow: MANUALLY CALIBRATE AUDIO ("Manually set the amount of audio latency to compensate by pressing Left or Right on the D-pad.", orange "< CURRENT OFFSET: 0 MS >", 5 ms per press; CANCEL / CONFIRM SETTING) -> VIDEO CALIBRATION (needle meter with a hand-and-guitar disc; same helpbar) -> MANUALLY CONFIGURE VIDEO -> CALIBRATION COMPLETE ("Congratulations, your TV is now calibrated to play Rock Band 2! Come back at any time if you feel like your playing is out of sync with the TV.", "Audio Offset: 10 MS", "Video Offset: 0 MS" in orange with icons; CANCEL / CONTINUE).
  - Ours: the CALIBRATE SYSTEM intro draws correctly (same text, same helpbar), but Confirm, Green and Yellow do nothing: no sound-log line, no screen change (log stays on cal_welcome_screen); only Back works (returns to Options). None of the five following screens can be reached.
  - Measured: 17 stills over 60 s of key presses all show the intro; logs/oursx_nA_cal.log has no goto_screen between cal_welcome_screen and options_screen (back).
  - Evidence: fa/sbs/nA_calibration_orig_top_ours_bottom.jpg (top original: intro, audio, manual audio, video; bottom ours: intro after confirm / confirm+yellow / +right / after 3 greens).
  - Reproduce: original Options > Calibration Settings > a > y. Ours: `run nA_cal start w6 down down down confirm w4 down down down w1 confirm w5 sc1 confirm w4 sc2 yellow w4 sc3`.

- **A3-026 | Modify Game: the three LOCKED rows are missing** | Extras > Modify Game | major
  - Original: 8 rows: (ENTER UNLOCK CODE), NO FAIL MODE, BREAKNECK SPEED, SELECT VENUE SCREEN, PERFORMANCE MODE, LOCKED, LOCKED, LOCKED; the LOCKED rows have no description line and a round padlock icon (white ring, ~30 px) in place of the checkbox at x~917; the list scrolls 3 rows at a time in the window and stops at the last row (no wrap).
  - Ours: the list ends at PERFORMANCE MODE (5 rows); Down on it does nothing.
  - Evidence: fa/sbs/nA_modify_orig_top_ours_bottom.jpg (top: original mg5, mg6, mg8; bottom: ours last row).
  - Reproduce: original Extras > Modify Game, down x7. Ours: `run nA_mg start w6 down down down down confirm w4 down down w1 confirm w5 smg1 down ... smg9`.

- **A3-027 | Modifier confirm dialog: the feature list line is blank** | Modify Game confirm dialog | major
  - Original: "Activating this modifier will disable the following features:" / "Saving, Achievements, Xbox LIVE Play." (No Fail Mode) or "Xbox LIVE Play." (Select Venue Screen) / "Are you sure?" then YES / NO (NO default, yellow).
  - Ours: line 1 and "Are you sure?" with an empty line between them for both modifiers; YES / NO the same.
  - Evidence: fa/sbs/nA_modify_orig_top_ours_bottom.jpg (original nf1, sv1; ours nf1, sv1).
  - Reproduce: Modify Game > No Fail Mode > confirm, in both.

- **A3-028 | Select Venue Screen modifier has no effect** | Modify Game + Solo Quickplay | major
  - (Supersedes the wording "no way to turn it on" in the Select Venue item above.) Ours has the SELECT VENUE SCREEN row and it can be checked (ours/nA_sv/st/sv2.jpg), but with it on, choosing a song still goes straight to CHOOSE DIFFICULTY (ours/nA_sv/st/ven1.jpg; log: song_select_screen -> qp_seldiff_screen). The original shows SELECT VENUE in between.
  - Reproduce: ours `run nA_sv start w6 down down down down confirm w4 down down w1 confirm w5 down down down w1 confirm w3 ssv1 up w1 confirm w3 ssv2 back w3 back w3 up up up up w1 confirm w4 confirm w6 down down down w1 confirm w5 sven1`.

- **A3-029 | Unchecking a modifier is not shown until the focus moves** | Modify Game | minor
  - Original: Confirm on a checked row unchecks the box at once (toggle shown in the next grab).
  - Ours: Confirm on checked NO FAIL MODE flashes the row orange but the tick stays drawn for at least 3.5 s; it disappears in the frame where the focus moves to another row.
  - Measured: ours/nA_mg frames 66.4 s (flash), 67.2-69.6 s (still ticked), 70.4 s (focus up, unticked).
  - Evidence: ours/nA_mg/st/nf3.jpg, nf4.jpg, uc2.jpg.

- **A3-030 | Performance Mode toggles without the confirm dialog (original not captured)** | Modify Game | minor
  - Ours: PERFORMANCE MODE checks/unchecks directly; NO FAIL MODE and SELECT VENUE SCREEN ask first. The original asks for No Fail and Select Venue; Performance Mode was not tried in the original (not audited).

- **A3-031 | Unlock-code entry has no keyboard** | Modify Game > (ENTER UNLOCK CODE) | minor
  - Original: dialog "Type in an unlock code here to unlock it on the Game Modifiers screen." CONTINUE, then the console keyboard (emulator UI here).
  - Ours: same dialog, CONTINUE returns to Modify Game; there is no way to type a code, so with the LOCKED rows absent this path is a dead end.
  - Evidence: orig/st/uc1.png; ours/nA_mg/st/uc1.jpg, uc2.jpg.

- **A3-032 | Credits text scroll shows a different credits list and title** | Extras > Credits (after the photo-strip movie) | major
  - Original: the photo movie (collage with the hand-written note, then photo-booth strips, three at a time, a new set about every 4.1 s; ~330 s of movie) is followed by scrolling text on black: title "ROCK BAND 2 CREDITS" / "HARMONIX MUSIC SYSTEMS, INC." (ornate font, centred), then PROJECT MANAGEMENT: PROJECT LEAD Kasson Crooker, SENIOR PRODUCER Michael Verrette, PRODUCERS Pete Maguire, Jason Warburg, Jason "King" Kendall, Heather Wilson, ASSOCIATE PRODUCERS Alex Rossi ...; scroll speed 53 px/s (720p). Still scrolling at 540 s (HARMONIX MANAGEMENT block).
  - Ours: the movie plays (videos/rb2_endcredits.bik, 330 s, same pictures), then the text reads "ROCK BAND CREDITS" (no "2") / "HARMONIX MUSIC SYSTEMS, INC.", PROJECT LEAD Greg LoPiccolo, SENIOR PRODUCER Tracy Rosenthal-Newsom, CREATIVE DIRECTOR Josh Randall, HARDWARE PRODUCER Daniel Sussman, PRODUCER Michael Verrette ... (a different, older staff list); scroll speed 45 px/s.
  - Measured: row-profile cross-correlation between frames 1 s apart (fa/nA/scroll.py): original orig/nA_cred2 345-520 s median 53.0 px/s (n=174); ours ours/nA_ex2 112-141 s median 45.0 px/s (n=28, min 45 max 46). The emulator ran the credits movie at roughly 88% of real time (strip names lag ours by ~12%), so the real console's scroll may be faster still.
  - Evidence: fa/sbs/nA_credits_title_orig_orig_ours.jpg (original at 334 s and 338 s | ours); orig/nA_cred2 (1 fps, 540 s), ours/nA_ex2/st/cr2.jpg..cr5.jpg, ours/nA_cred (movie, 4 fps).
  - Note: with GD08_SKIP_MOVIES=1 ours shows ~6 s of black before the text (movie skipped); not a bug.
  - Reproduce: original Extras > Credits, wait 6 min. Ours: `run nA_ex2 ... down w1 confirm w6 scr1 w6 scr2 w10 scr3` (GD08_SKIP_MOVIES=1 jumps to the text).

- **A3-033 | Song list header plural: "(1 SONGS)"** | Select Song, sorts with one-song groups (ALPHABETIC BY BAND etc.) | minor
  - Original: "(1 SONG)" for a group of one, "(2 SONGS)" otherwise.
  - Ours: "(1 SONGS)".
  - Evidence: fa/sbs/nA_songlist_band_sort_orig_top_ours_bottom.jpg.
  - Reproduce: Select Song, change sorting twice (ALPHABETIC BY BAND).

- **A3-034 | Song list: NEXT CATEGORY (yellow) does nothing** | Select Song | major
  - Original: a short Yellow press jumps the focus to the next category header (WARMUP -> APPRENTICE -> SOLID ...), header row highlighted with "(PLAY ALL)" at its right end and the info card showing "N Songs / N Disc Songs / 0 Download Songs" on a green card; Confirm on a header plays the whole category in order.
  - Ours: Yellow pressed twice on Eye of the Tiger leaves the focus on Eye of the Tiger; no sound-log line.
  - Evidence: orig/st/nA_y0.png -> nA_y1.png -> nA_y2.png; ours/nA_list/st/Y1.jpg, Y2.jpg (fa/sbs/nA_list_ours_yellow_green.jpg col 1).
  - Reproduce: Select Song, focus a song, press Yellow. Ours: `run nA_list start w6 confirm w4 confirm w6 down down down w1 yellow w2 sY1 yellow w2 sY2`.

- **A3-035 | Song list: category menu on Yellow hold is missing** | Select Song | major
  - Original: holding Yellow (visible within 1.2 s) replaces the art/info card (x 240..470, y 150..640) with a grey metal panel listing the categories of the current sort (WARMUP, APPRENTICE, SOLID, MODERATE; small caps, centred, focused one on a yellow bar); helpbar becomes BACK / SELECT; releasing selects the focused category and the list jumps to its header.
  - Ours: holding Yellow for 2 s changes nothing.
  - Evidence: fa/sbs/nA_setlist_category_orig.jpg (4th picture); ours/nA_list/st/Y3.jpg, Y4.jpg.
  - Reproduce: original: hold y 2.7 s (pad file write), grab while held. Ours: keys `+yellow w2 sY3 -yellow`.

- **A3-036 | Song list: Green acts on press; "hold to make a setlist" is missing** | Select Song | major
  - Original: a short Green press chooses the song; holding Green (between 1.2 s and 2.7 s) on a song instead starts a setlist with that song as "1." and moves the focus to the next song.
  - Ours: the song is chosen at the moment Green goes down (a 2 s hold on "(Random Song)" was on CHOOSE DIFFICULTY for a random song before the release), so the hold can never be recognised.
  - Evidence: orig/st/nA_H1.png (held 1.2 s: still the list), nA_H2.png (held 2.7 s: setlist panel); ours/nA_list/st/G1.jpg (held 2 s: CHOOSE DIFFICULTY).
  - Reproduce: ours keys `+green w2 sG1 -green`.

- **A3-037 | Make A Setlist: Back leaves the song list instead of undoing a pick** | Select Song, setlist mode | major
  - Original: in setlist mode the red button reads "UNDO SELECTION" and removes the last pick, one per press, staying on the list; with nothing picked it reads "CANCEL SETLIST" and returns to the normal list.
  - Ours: with two picks and the helpbar reading "UNDO SELECTION", Back goes straight out to the Quickplay submenu (the setlist is abandoned; a second Back reaches the main menu).
  - Evidence: fa/sbs/nA_setlist_picks_orig_top_ours_bottom.jpg (original: 1 pick, 2 picks, after one undo; ours: 1 pick, same song picked again, after Back).
  - Reproduce: ours `run nA_set2 start w6 confirm w4 confirm w6 down w1 confirm w3 down down down w1 confirm w3 sP1 confirm w3 sP2 back w3 sP3`.

- **A3-038 | Make A Setlist: panel, picked rows and focus differ** | Select Song, setlist mode | major
  - Original: Confirm on "(Make A Setlist)" replaces the art card with a numbered panel "1. (Choosing...)", "2. -", "3. -", "4. -", "5. -", "6. -"; the "(Make A Setlist)" row disappears and there is NO "(Play Setlist)" row until the first pick. After a pick: the panel reads "1. Float On", "2. (Choosing...)"; the picked song's row is greyed in the list; the focus moves on to the next song; "(Play Setlist)" appears under "(Random Song)"; helpbar centre adds "PLAY SETLIST (start icon)".
  - Ours: the panel is an empty grey box (no numbers, no "(Choosing...)", no "-" slots); "(Play Setlist)" is shown at once with an empty setlist; after a pick the panel lists the bare title ("Eye of the Tiger", no "1."), the picked row is not greyed, the focus stays on the picked song and the same song can be picked again (two "Eye of the Tiger" lines after two Confirms).
  - Also seen in ours only: Confirm on a category header in setlist mode goes to CHOOSE DIFFICULTY titled "SETLIST / 12 SONGS", and Back from there asks "Do you want to clear your setlist?" YES / NO (original behaviour for this path not captured).
  - Evidence: fa/sbs/nA_setlist_start_orig_ours.jpg, fa/sbs/nA_setlist_picks_orig_top_ours_bottom.jpg, fa/sbs/nA_setlist_category_orig.jpg; ours/nA_set/st/M1..M6.jpg.

- **A3-039 | Song list scrolling: no initial hold delay before auto-repeat** | Select Song | major
  - Original: holding Down: first step ~110 ms after the press, then nothing for 1000 ms, then continuous steps about every 83 ms (19 steps in 1570 ms, ~12 rows/s) until the last row, where it stops (no wrap; Up on "(Random Song)" also does not wrap).
  - Ours: first step, then a step every 65..100 ms straight away (no 1 s delay): 38 steps in 3.7 s going down, 46 steps in 3.1 s going up. A press held longer than 100 ms therefore moves two rows; scripted taps are instantaneous so they move one.
  - Measured: frame-diff of the list area (x 480..1040, y 170..640) at 30 fps. Original orig/nA_hold (press logged at 2335204591 ms; diffs at +109, +1109, then every frame from +1242 to +2809). Ours ours/nA_hold (diffs at 3055, 3156, 3255 ... 6755 ms on the tool's clock; hold 3.8 s).
  - Caveat: the emulator may run below real speed; the 1 s delay and the cadence could both be a little shorter on a console.
  - Reproduce: original: write "0002 0 0" to the pad file for 3 s on the song list. Ours: keys `+down w3 -down`.

- **A3-040 | Sort change keeps the focused song (original); ours not verified** | Select Song | not audited
  - Original: CHANGE SORTING keeps the same song focused in the new order and the header shows the new sort and the song's group ("ALPHABETIC BY SONG : E"). Six sorts in this order: BY DIFFICULTY, ALPHABETIC BY SONG, ALPHABETIC BY BAND, BY GENRE, BY DECADE, BY LOCATION. Ours cycles the same six in the same order (verified from the top row only: ours/nA_list/st/S1..S6.jpg); no sound is logged for the sort change in ours.

- **A3-041 | Band lobby CHOOSE CHARACTER list only has "(random)"** | Band Quickplay / Tug of War / Score Duel lobby | major
  - Original: after Join the slot opens CHOOSE CHARACTER: grey header row "SESSION MUSICIANS", then "(random)" (focused), American Phil, Buzzsaw, Dora Sullivan, Earl Stephens Jr., ... Megan Scott, Melvon Gamini, Moosejaw Boudreau, Mothership Q, Nicky Overdrive ... (right-aligned, ornate font, 5+ rows visible, panel runs down behind the helpbar); a preview rocker already stands in the slot while the list is open and the name plate above shows only "Player 1" with an empty name line.
  - Ours: the panel has only the "(random)" row (no header, no premade rockers, panel 2 rows high); no rocker is shown while the list is open; the name plate already shows a name ("Penny Twilight").
  - Evidence: fa/sbs/nA_bandlobby_choosechar_orig_ours.jpg; orig/st/nA_bq3.png, nA_bq9.png, nA_tw3.png; ours/nA_bq/st/b3.jpg, b7.jpg, ours/nA_duel/st/d3.jpg.
  - Reproduce: Quickplay > Band Quickplay > Local Quickplay > a (Join) in both.

- **A3-042 | Tug of War / Score Duel lobby: red diagonal band across the room** | Tug of War and Score Duel lobby | major
  - Original: brick arch room with neon window; no overlay.
  - Ours: a translucent bright red band about 60 px thick runs diagonally across the picture from about (610,170) to (1010,330) in every lobby frame.
  - Evidence: fa/sbs/nA_tow_lobby_orig_top_ours_bottom.jpg; ours/nA_tow/st/t2.jpg..t4.jpg, ours/nA_duel/st/d2.jpg..d6.jpg.
  - Reproduce: ours `run nA_duel start w6 confirm w4 down down down w1 confirm w6 sd1 confirm w6 sd2`.

- **A3-043 | Tug of War / Score Duel lobby: slot icons and the one-player state** | Tug of War and Score Duel lobby | major
  - Original: before joining, each of the two slots shows a 2x2 cluster of instrument icons (guitar, vocals / drums, bass) under "Join" (left, green button) and under "Connect Controller" (right); after one player has joined, the right slot shows one guitar icon with "Connect Controller", there is NO "PRESS START TO CONTINUE" bar and Start does nothing; only BACK is offered.
  - Ours: slots show a single guitar icon from the start; after one player joined the yellow "PRESS START TO CONTINUE" bar appears; Start then opens a dialog "A remote player is not ready to continue." / CONTINUE (log: mm_cannot_continue_screen); Back on that dialog plays `button_error`.
  - Evidence: fa/sbs/nA_tow_lobby_orig_top_ours_bottom.jpg (top original: mode menu, empty lobby, joined, after Start; bottom ours).
  - Reproduce: Quickplay > Tug of War > Local Multiplayer > a, a, a, start.

- **A3-044 | Song end: no win cameras; the venue goes blank behind the track for ~6 s** | song end -> results, Solo Quickplay (We Got the Beat, guitar, medium, natural end) | major
  - Original: after the last note the venue view and the HUD stay about 6 s, then the HUD is removed and 4 s of win shots play (two shots of a band member in the win pose, then two shots of the cheering crowd), then the results screen cuts in: 11 s from the last note to results.
  - Ours: about 3.5 s after the last note the whole background behind the track turns a flat green (no venue, no band) and stays so with the HUD still drawn for 6 s; then 0.5 s of black; then results. No win shots, no crowd shot. Total about 10 s. The log shows "no clip set ... win" lines for the drummer, guitarist and vocalist just before `track_end.cue`.
  - Also: the player card on the results screen reads "Player 1" in ours where the original shows the signed-in profile name ("Tester") (expected without a profile; noted only).
  - Measured: 1 fps strips, original orig/nA_wgtb (4 fps), ours ours/nA_end (6 fps): ours flat green from strip frame +4.0 s to +9.0 s, results at +10.0 s; original win shots +7.0..+10.0 s, results +11.0 s.
  - Evidence: fa/sbs/nA_motion_song_end_results_orig_top_ours_bottom.jpg.
  - Reproduce: ours: `oursx.sh nA_end 260 6 <start, confirm, confirm, down x11, confirm, confirm, confirm> ... -- --no-fail` (no GD08_END_AT: with the forced end the results come up at once).

- **A3-045 | Quickplay submenu -> song list transition: different flash colour and 0.4 s longer** | Quickplay > Solo Quickplay | minor
  - Original: at +130 ms a red tint, at +280 ms a bright yellow-orange flash covering the left two thirds, at +410..520 ms black, then the list fades in from black with a white/pink glow at the right side (+650..920 ms), settled by +1050 ms.
  - Ours: red tint +130..400 ms, full dark-red screen +530..670 ms (no yellow peak, no black), the list fades in under a red wash +800..1330 ms, settled by ~+1470 ms.
  - Measured: 30 fps recordings; activity burst length original 987 ms (motion/main_to_quickplay_to_list), ours 1434 ms (ours/nA_mot).
  - Evidence: fa/sbs/nA_motion_sub_to_list_orig_top_ours_bottom.jpg (labels = ms from the first changed frame).

- **A3-046 | Pause > QUIT: a LOADING screen for 7 s or more before the main menu** | pause menu, Quickplay | minor
  - Original: QUIT > YES reached the main menu within 8 s in the emulator (which loads at about half speed elsewhere).
  - Ours: QUIT > YES shows the band-silhouette LOADING screen for at least 7 s (the run ended while it was still up; log: meta_loading_quit_early_screen).
  - Also: 8 up/down presses in the pause menu of which only 4 moved the focus (no wrap) logged 6 `button_toggle`: a move sound is played on some presses that do not move.
  - Evidence: ours/nA_pause2/st/qt1.jpg, qt2.jpg, logs/oursx_nA_pause2.log; orig/st/nA_pq1.png, nA_pq2.png.

## In-song gameplay, HUD, venue, camera, lighting (pass 1)

- **A3-047 | Big club lighting is about 20 % darker; stage wash, haze and the red chorus look are missing** | in-song, big_club_08 (Saville Row) | major
  - Original: the stage and room are clearly lit most of the time; thick white haze behind the band in several shots; at 110 s (second chorus) the whole room is saturated red; at 85 s the stage is lit teal/blue with the guitarist fully visible; between the white flashes at 122..126 s the room sits at a mid grey level.
  - Ours: same cuts and same shot categories, but the room is darker, haze is mostly absent, and several sections stay near black with only light cones visible.
  - Measured: mean of everything outside the HUD at 31 matched song times (5..155 s, every 5 s): original RGB 57.4/43.3/36.4, luma 46.7; ours 45.4/34.9/29.5, luma 37.4 (-20 %). Saturation equal (0.47 both). Real-time recordings, top band of the frame (y<240) over 0..158 s: original mean luma 48.0, ours 41.0. Single times (luma orig vs ours): 75 s 91.6 vs 30.8; 85 s 44.6 vs 9.3 (original 37 % of pixels cyan/green, ours 3 %); 110 s 87.7 vs 46.9 (original 97 % red-hue pixels, ours 26 % red + 18 % green); 120 s 29.9 vs 9.7; 125 s 76.9 vs 35.5; 130 s 105.6 vs 34.4; 150 s 52.8 vs 31.0. Base level between flashes 122.5..126 s (top band luma per frame): original 36..39, ours 9..10. Caveat: shots are picked at random inside a category on both sides, so single times compare different framings; the averages and the long dark stretches are the robust part.
  - Evidence: sbs/nB_bc08_light1.jpg (75, 85, 110, 130 s; original top), sbs/nB_o_bc08_over.jpg; numbers from tools/nb_light.py.
  - Reproduce: original Quickplay > Solo > We Got the Beat > Saville Row > Guitar > Expert. Ours: `tools/ours.sh X 240 "s75000,s85000,s110000,s130000" "" GD08_VENUE=big_club_08 -- --song wegotthebeat --difficulty 3 --part guitar --autoplay`; rerun `python3 tools/nb_light.py orig/nB_g_bc08 ours/nB_g_bc08 10.38 0 5000,10000,...`.

- **A3-048 | Song end: track and HUD stay on screen over the win shot; no end flames, no gold fold-away; band has no win animation** | song end (ours started with --song) | major
  - Original (both venues): last gem ~153.3 s; the empty track stays until 159.2 s. At 159.2 s an orange flame glow appears under the strikeline, the camera cuts to the win shots, and the track turns into gold lane lines and folds away within about 0.5 s (gone by 160.2 s); the crowd meter leaves with it. Win cameras run 159.2 -> ~167 s (close-up of the player's character, drummer, wide shot from behind the drums with the band saluting the crowd, crowd with arms up). Results screen is up by 167.6..169.6 s. Five stars and final score stay in the HUD until the cut.
  - Ours: cut to a win shot (coop_win_b01) at 159.10 s, which is the right moment, but the track, strikeline, multiplier, score box and crowd meter stay drawn unchanged on top of it (no flames, no gold fold-away) until the run ends. The log reports four missing clip sets for the win animation (guitar, bass, drum, vocal "win" / "win_sit"), so the band keeps its previous pose/loop.
  - Measured: frames of both real-time recordings. Original rec 169.33 (sc01) / 169.6 (bc08) = 159.2 s for the cut; ours rec 165.65 = 159.10 s.
  - Evidence: sbs/nB_o_end.jpg, sbs/nB_o_bc08_end.jpg (original), sbs/nB_u_bc08_end.jpg (ours); logs/oursx_nB_x_bc08.log ("char: no clip set ... win").
  - Reproduce: play to the end. Ours: `tools/oursx.sh X 205 15 "" GD08_VENUE=big_club_08 GD08_SHOTLOG=1 -- --song wegotthebeat --difficulty 3 --part guitar --autoplay`.
  - Note: the other sub-agent already reported the menu-flow variant (no win cameras, flat green). These are the timings to match.

- **A3-049 | Fail in a 3D venue: no lose shot found, no lose animation; track just disappears** | song failed, small_club_01 | major
  - Original (reference run, nothing played, a music-video venue): crowd meter green -> yellow at ~11.4 s -> red at ~13.9 s; the track turns red 13.7..14.0 s; at ~16.9 s the picture cuts to grey TV static, the track darkens and drops away, the meter stays with a red needle; then the SONG FAILED menu.
  - Ours: meter and red track follow the same timeline (red track by 14.0 s, fail at 16.3..17.0 s; crowd loops norm 12.09 s, poor 14.68 s, danger 16.27 s, then crowd_lose). At the fail the log says "No acceptable camera shot: cats(LOSE)" and "could not find lose shot!", and four "no clip set ... lose / lose_sit" lines: the camera stays on the current wide shot, the band does not play a lose animation, the track simply vanishes (17.0 s still fully drawn with gems, 18.9 s gone). No static.
  - Measured: stills at matched song times (reference file-name time - 1.035 s).
  - Evidence: sbs/nB_fail_orig_top_ours_bottom.jpg; logs/ours_nB_fail.log.
  - Reproduce: original: Modify Game > No Fail off, play nothing. Ours: `tools/ours.sh X 50 "s14024,s16225,s17022,s18925" "" GD08_VENUE=small_club_01 -- --song wegotthebeat --difficulty 3 --part guitar`.
  - Caveat: the only original fail reference is in a music-video venue; whether the static is also used in 3D venues was not captured (No Fail had to stay on). The missing lose shot / lose clips in ours are certain.

- **A3-050 | Overdrive lasts about 0.3 s longer than the energy should give** | in-song, Overdrive | minor (check)
  - Original: deploy with 3 phrases banked: gold track from 48.75 s, pattern last seen at ~58.0..58.3 s (about 9.3..9.5 s; 24 beats at this tempo = 9.47 s). Second deploy 105.55 -> ~121.3 s.
  - Ours: sp_deployed 48.669 s -> sp_depleted 58.468 s = 9.80 s; second 105.399 -> 121.499 s.
  - Measured: gold-pattern detector on both real-time recordings (tools/nb_od2.py; end of the original's interval is fuzzy by ~0.3 s because the pattern fades) and our sfx log.
  - Evidence: orig/nB_g_bc08, ours/nB_x_bc08, logs/ours_nB_g_bc08.log.
  - Related number: final score with the two deploys: original 71,874, ours 72,070 (headless) / 72,069 (real-time); without deploy 63,389 vs 63,390.

- **A3-051 | Overdrive award sound fires at the phrase end marker, 0.2 s after the award is shown** | in-song, Overdrive phrases | minor
  - Original: the award (yellow flash of the lower track, 0.27 s on my detector, about 0.6 s to fully fade) starts one frame after the LAST GEM of the phrase is hit: 16.02, 33.75, 43.41, 59.62, 83.35, 89.75, 104.35, 112.62, 136.35 s (last gems at 15.957, 33.682, 43.371, 59.553, 83.341, 89.715, 104.288, 112.534, 136.338). A gem sitting exactly on the phrase's end tick (59.756 s) is not part of the phrase.
  - Ours: the visual flash is on time (15.89, 33.63, 43.36, 59.50, 83.30, 89.70, 104.29, 112.50, 136.30 s), but the sp_awarded sound is logged at the phrase END: 16.154, 33.884, 43.577, 59.751, 83.544, 89.917, 104.491, 112.746, 136.537 s, i.e. ~0.2 s after the flash.
  - Measured: tools/nb_od.py / nb_od2.py on both real-time recordings; chart phrase spans; logs/ours_nB_g_sc01.log.
  - Caveat: the original's audio cannot be captured here, so the sound's true moment is inferred from the visual award.

- **A3-052 | Intro sounds play up to 2 s before the track is visible** | song intro | minor (check)
  - Original: the track is not on screen during the intro shot; it rises after the cut at song 0.1..0.5 s (not there at 0.16 s, mostly up at 0.46 s), player label + instrument icon over the track until ~2.6 s, title card top-left from ~0.5 s.
  - Ours: the visuals match (track rising 0.05..0.65 s, label gone by ~2.5..3.0 s, title card from ~0.35 s), but the log plays track_unfurl at -2.0 s and nowbar_1..5 at -0.70..-0.31 s, while the intro shot is still full screen and no track is drawn.
  - Measured: frames of orig/nB_g_sc01, orig/nB_g_bc08, ours/nB_x_bc08; logs (GD08_SFXLOG=1).
  - Evidence: sbs/nB_o_intro.jpg, sbs/nB_u_bc08_intro.jpg.
  - Caveat: original audio not capturable; flagged because sound and picture are 2 s apart in ours.

- **A3-053 | Intro name card and track label show "Player 1" instead of the signed-in profile name** | song intro | minor
  - Original: card = instrument icon + the character's name (large) + the profile name ("Tester") under it, on screen from -3.0 to -0.1 s; the label over the track from 0.4 to ~2.6 s is also the profile name.
  - Ours (started with --song): character name + "Player 1"; track label "Player 1".
  - Evidence: sbs/nB_o_intro.jpg, sbs/nB_u_bc08_intro.jpg, sbs/nB_u_intro.jpg.
  - Note: the other sub-agent reported "Guitarist" for the menu flow; this is the direct-start variant.

- **A3-054 | Directed cuts land 0.25..0.5 s early (or late) compared with the original** | camera | minor
  - Original vs ours cut times: 58.65 (sc01) / 58.42 (bc08) vs 58.13 in both of ours (shots coop_dir-v13 / coop_dir_v87); 129.28 vs 129.00 (sc01); 133.54 vs 133.77 (sc01); 134.41 vs 134.16 (bc08).
  - Every other cut matches: see Matches.
  - Measured: tools/nb_cuts.py on the original recordings against "shot started" lines of GD08_SHOTLOG=1.
  - Evidence: orig/nB_g_bc08/cuts.txt, logs/ours_nB_g_sc01.log, logs/ours_nB_g_bc08.log.

- **A3-055 | Small club is slightly redder than the original** | in-song, small_club_01 | minor
  - Original: non-HUD mean RGB 37.5/31.7/25.4 (luma 32.7) over 31 matched times.
  - Ours: 42.3/33.6/24.8 (luma 35.2): red +13 %, green +6 %, blue -2 %. In the wide crowd shot at 37.5 s the left wall and crowd are strongly red in ours and neutral brown with white spots in the original.
  - Evidence: sbs/nB_sc01_shots1.jpg (last column).

## In-song gameplay (pass 2: solos, endings, misses, drums, video venues, crowd)

- **A3-056 | Big Rock Ending is not played: no ending lanes, no ENDING BONUS counter, no bonus emblem; the gems under it are shown and scored** | in-song, guitar, song with a big rock ending (Pretend We're Dead) | blocker
  - Original: at 228.3 s (the ending's start) the gems stop and the five lanes become solid colour bands (green, red, yellow, blue, orange) over the full track length; a box "ENDING BONUS" with a running counter is above the track from ~229.0 s (same place as the solo box, about x 555..725, y 177..245); the score box is frozen at 107,502 for the whole ending while the counter climbs (to 849 with autoplay, which plays nothing in the lanes). At ~235.7 s the lanes fold away, the normal track returns with the final gems (236.06, 236.19 s); when they are hit a large winged emblem carrying the bonus number (849) appears centred over the track at ~237.0 s with an orange starburst behind it and stays until the song-end cut; the score becomes 108,351 (= 107,502 + 849).
  - Ours (`--song pretendweredead --part guitar --autoplay`): the normal track with gems runs straight through 228.3..235.6 s, autoplay hits them and the score keeps rising (107,402 at 228.0 -> 112,702 at 235.25 -> final 113,102). No lanes, no ENDING BONUS box, no emblem. Final score 113,102 vs 108,351.
  - Measured: matched stills/frames at 227.75, 228.25, 228.5, 229, 230, 232, 234, 235.5, 235.75, 236, 236.25, 236.5, 237, 237.5, 238.5, 240 s; score log. Scores agree before the ending (ours 107,144 at 227.0; original 107,502 frozen from 228.3).
  - Evidence: sbs/nB2_p_bre1.jpg, sbs/nB2_p_bre2.jpg (original top, ours bottom), sbs/nB2_o_bre.jpg (original every 0.5 s, rec time); logs/ours_b2_pwd.log.
  - Reproduce: original Quickplay > Solo > Pretend We're Dead (8 x Down from "(Random Song)") > Charles Pub > Guitar > Expert, autoplay patch on. Ours: `tools/ours.sh X 420 "s228500,s230000,s234000,s237000,s238500,s252000" "" GD08_VENUE=small_club_01 GD08_SCORELOG=1 -- --song pretendweredead --difficulty 3 --part guitar --autoplay`.
  - Caveat: only the autoplay path of ours was run (direct `--song` start). The chart carries the ending marker and the five lane notes on guitar, bass and drums.

- **A3-057 | Solo result text is always "GOOD SOLO!" / "5000 POINTS", whatever the result** | in-song, end of a solo (guitar and drums) | major
  - Original: guitar solo hit 100 %: box shows "PERFECT SOLO!" (two lines, caps) from ~164.1 to ~164.9 s, an empty box for ~0.25 s, then "8,500 POINTS" from ~165.2 to ~165.8 s, box gone by 166.0 s (solo ends 162.93 s). Drum solo at 98 %: "AWESOME SOLO!" then "7,150 POINTS". The number has a thousands comma and equals the bonus added to the score.
  - Ours: same box, same place, same timing (text in at 164.0, points at 165.0, gone by 166.0), but the text is "GOOD SOLO!" and "5000 POINTS" (no comma) for both the 100 % guitar solo and the drum solo. The score itself receives the right bonus (guitar 83,450 -> 91,962 = +8,500 plus a gem, same as the original 83,255 -> 91,962; drums 82,875 -> 90,025 = +7,150), so only the two texts are wrong.
  - Measured: full-resolution crops of the box (x 520..760, y 150..260) every 0.25 s, 160..166.5 s; score log.
  - Evidence: sbs/nB2_p_solo_box_end.jpg (rows: original, ours), sbs/nB2_p_solo_end.jpg, sbs/nB2_p_drum_solo_end.jpg (top original, bottom ours).
  - Reproduce: original Today > Guitar > Expert with autoplay. Ours: `tools/ours.sh X 400 "s162750,s164250,s165250,s166000" "" GD08_VENUE=small_club_01 -- --song today --difficulty 3 --part guitar --autoplay`.

- **A3-058 | Solo percentage disappears before the solo ends and never shows the final value** | in-song, solo box | major
  - Original: the percentage stays in the box to the end of the solo and beyond: "100%" from 162.0 to 163.25 s, shrinking at 163.5 s, empty box 163.75 s, then the result text. Drums: "98%" at 133.8 s, shrinking at 134.2 s.
  - Ours: the box is empty at 162.0, 162.25, 162.5, 162.75, 163.0, 163.25, 163.5 and 163.75 s (7 stills); the last value seen is a tiny, dim "96%" at 160.0 s (original shows a full-size "96%" at that moment). Drums: tiny "95%" at 132.5 s, empty at 133.5 and 134.0 s. So the final percentage (100 %, 98 %) is never readable in ours.
  - Earlier in the solo the box matches: same position and size (inner box about x 555..725, y 177..245), same thin font, same values at 134.25..158 s (1, 2, 2, 3, 7, 10/11, 22, 28, 36, 43, 50, 57, 65, 72, 77, 87 %), blue track surface on both.
  - Evidence: sbs/nB2_p_solo_box_end.jpg, sbs/nB2_p_solo_box_mid.jpg, sbs/nB2_p_drums2.jpg.

- **A3-059 | HUD stars never turn gold** | in-song HUD, Expert | major
  - Original: the five stars are white while they are being earned (5th earned between 120 and 126 s on both sides, same ring progress at 20/40/60/80/100/120/140/160 s); at 175.4 s, at a score of about 98,100 (97,347 at 174.0 s, 98,147 at 175.38 s), all five stars turn gold at once and stay gold to the end and on the results screen (final 107,198, five gold stars).
  - Ours: the five stars stay white to the end (final 107,398), in the headless stills and in the real-time recording.
  - Measured: star row crops (x 940..1280, y 55..115) at matched times from both real-time recordings.
  - Evidence: sbs/nB2_p_stars3.jpg (original top, ours bottom: 120, 126, 132, 174, 175.4, 176, 177, 190, 207 s).
  - Reproduce: Today, Guitar, Expert, autoplay, to the end (one deploy at 64.85 s in both).

- **A3-060 | Music-video venues: palettes and their schedule differ; video_04 uses a salmon/pink background the original never shows; video_01 is 25..40 % darker** | in-song, video venues | major
  - video_01 (So What'cha Want): original = bright white studio, mean outside the HUD 127..177 (RGB about equal); ours 81..133 at the same times (5.65 s: 177 vs 108; 9.65 s: 146 vs 96; 37.65 s: 144/148/150 vs 89/83/74, i.e. darker and warmer). Ours has 15..24 % near-black pixels where the original has under 5 %. Film leader: at -2.35 s the original shows the digit "3" on the light leader card, ours shows "4" on a BLACK card.
  - video_02 (Today, poster look): same family of looks, but the colour sets differ at 8 of 11 matched times: 2.06 s teal (44,154,137) vs navy + teal (13,99,95); 6.06 and 10.06 s dark green figure on mid green (dominant 16,112,48) vs bright green on khaki (16,208,48 / 112,112,80); 14.07 s cyan vs khaki-green; 38.09 s yellow vs cyan; 46.1 s dark teal vs yellow; 54.15 and 62.16 s yellow vs dark teal; 70.17 s magenta-on-navy (80,16,48) vs navy-and-olive. Equal at 22.07 and 30.08 s (yellow). Leader frames equal (5, 3).
  - video_03 (Hungry Like the Wolf, neon on black): 4.06 s original dark navy with red outlines (mean 43,1,16) vs ours full bright red/yellow (250,60,6); 6.06 s original full green (0,218,20) vs ours black; 22.06 s original dark with a white/orange figure vs ours full red (241,18,16); the others are both mostly black with different accent colours.
  - video_04 (That's What You Get): the original uses saturated orange (240,144,16 / 240,112,16), black, red and yellow; ours shows a salmon/pink ground (dominant 240,144,112, mean 254,143,114) at 9.73, 21.72, 29.71 and 45.7 s, which is in none of the 13 reference frames (original there: olive-green, black+red, black, orange). Other times: 5.73 s orange vs black; 53.69 s yellow+black vs black; 61.68 s black+yellow vs full yellow. Leader: at -4.25 s the original still shows the "PICTURE START" card, ours already shows "5".
  - Measured: tools/nb2_vpair.py (mean RGB outside HUD/track, two dominant quantised colours with share) on the reference frame and our still at the same song ms.
  - Evidence: sbs/nB2_p_video_01.jpg .. nB2_p_video_04.jpg (original top, ours bottom, labels = song ms).
  - Reproduce: ours `tools/ours.sh X 150 "<times from b2/video_0N_times.txt>" "" GD08_VENUE=video_0N -- --song <sowhatchawant|today|hungrylikethewolf|thatswhatyouget> --difficulty 3 --part guitar --autoplay`; `python3 tools/nb2_vpair.py N out.jpg 150`.
  - Caveat: one original run per venue; if the original picks the palette order at random per play, only the colour sets themselves (video_04 salmon, video_01 brightness, video_02 greens, leader cards) are firm differences.

- **A3-061 | Crowd in far shots: softer (4x lower detail), less green, 20 % less motion** | in-song, big_club_08 (Saville Row), far band+crowd shots | major (check)
  - Original: crowd region (x 150..330 and 950..1280, y 400..720) over 9 far-shot windows, 97 frames: mean RGB 16.1/13.5/11.5, luma 14.0; 15 % of the pixels lit (max > 40), green-dominant lit pixels 5 %, red-dominant 9 %, blue 1 %; frame-to-frame change (0.2 s apart) 7.39; Laplacian variance 182 (crowd), 1210 (stage band y 120..330).
  - Ours: 15.6/12.5/11.2, luma 13.3; lit 13 %, green-dominant 1 %, red 9 %, blue 2 %; change 5.89 (-20 %); Laplacian variance 46 (crowd, 4x lower), 570 (stage, 2x lower).
  - Measured: tools/nb2_crowd.py on orig/nB_g_bc08 (song = rec - 10.38) and ours/nB_x_bc08 (song = rec - 6.55), windows 35.8-39.8, 61.6-63.0, 91.9-93.0, 106.0-107.8, 119.8-121.0, 128.2-128.8, 131.8-133.0, 135.2-137.0, 153.0-158.5 s = the far shots of our shot log (coop_bdgv_f*).
  - Evidence: sbs/nB2_p_far.jpg (mid-window frames, original top).
  - Caveat: both sides pick a random shot inside the category, so framings differ (the original was not always on a far shot in these windows); the numbers are averages over 9 windows. The green deficit agrees with the known "Saville Row crowd not green enough".

- **A3-062 | Crowd meter drops about 1.4 s earlier after the first miss** | in-song, nothing played | minor
  - Original (T = s since the track is on screen; first gem of the chart at song 9.79): bar full until T 9.4; first step to y 298 at T 9.6; it then HOLDS at y 298 for 2.0 s; from T 11.66 it falls steadily: y 330 at 12.26, 360 at 12.86, 400 at 14.06, 440 at 15.26, 480 at 16.46, bottom (y 500+) at 17.13. Bar colour green -> yellow at T 11.86 -> red at T 14.46; the track surface turns red at T 14.46. (Bar x 91..98, y 266..508.)
  - Ours: same first step (y 298 at T 9.67) but the hold lasts 0.6 s: y 310 at 10.27, 330 at 10.93, 360 at 11.67, 400 at 12.67, 440 at 13.80, 480 at 15.07, bottom at 15.73. Yellow at T 10.47, red at T 13.00, red track at T 13.07. The slope after the hold is the same (about 34.5 px/s on both).
  - Measured: tools/nb2_meter3.py / nb2_meter2.py on both real-time recordings, aligned on the first frame with the track (uncertainty +-0.2 s; the first step coincides to 0.07 s).
  - Evidence: orig/b2_noinput, ours/b2x_noinput, sbs/nB2_o_noinput_over.jpg.
  - Reproduce: original No Fail on, We Got the Beat > Guitar > Expert, touch nothing. Ours: `tools/oursx.sh X 152 15 "" GD08_VENUE=small_club_01 -- --song wegotthebeat --difficulty 3 --part guitar --no-fail`.

- **A3-063 | Venue does not brighten while the player is failed** | in-song, No Fail, nothing played, small_club_01 | minor (check)
  - Original: top band of the frame (x 160..1040, y < 240), one sample per second over T 25..105: mean RGB 45.0/37.0/31.1, luma 38.8 while failed; the same venue and song played perfectly gives 37.6/31.0/25.1, luma 32.3. So the room is about 20 % brighter (and less red) when the player is down.
  - Ours: 39.3/30.7/24.2, luma 32.5 while failed (first pass: about 35 when played perfectly), i.e. no brightening.
  - Measured: region means on orig/b2_noinput, ours/b2x_noinput, orig/nB_g_sc01.
  - Caveat: shots are random inside a category; 80 samples each.

- **A3-064 | Held sustain tail is thinner** | in-song, guitar | minor
  - Original: bright core of a held blue sustain (pixels with blue > 150) 16..20 px wide at y 380..500 (39.0 and 40.0 s); two held tails (red + yellow, 123..127 s) 19..29 px together.
  - Ours: 5..9 px for the single tail, 8..12 px for the two together, same positions (centre within 5 px), same colours and same hit glow at the strikeline.
  - Evidence: sbs/nB2_p_sus.jpg (original top; 37.5, 38, 39, 40.5, 121.5, 123, 127, 129.5 s).
  - Reproduce: Pretend We're Dead, sustains at 37.6 s (3.3 s long) and 121.1 s (two lanes, 8.2 s).

- **A3-065 | Solo track surface is about 15 % less blue; extra sparks rise up the track during the solo** | in-song, guitar solo | minor
  - Original: track surface in the solo, empty patches: RGB 4/3/52, 10/9/56, 3/4/51. Only the hit burst at the strikeline is seen.
  - Ours: 3/3/45, 11/5/45, 9/6/42. In the stills at 142, 148, 152 and 156 s small white/violet and orange sparks are spread up the lane and beside the track, far above the strikeline; none in the original frames of the same moments.
  - Evidence: sbs/nB2_p_hopo.jpg (original top; 142, 148, 152, 156, 180 s).

- **A3-066 | Unison bonus box leaves earlier** | in-song, 4 players | minor (check)
  - Original: "UNISON BONUS" box with the three instrument icons under it is on screen at 59.19 and 60.0 s, and again at 91.19 and 92.0 s.
  - Ours: on screen at 59.19, 60.0 (with a yellow burst behind it) and 91.19 s, gone at 92.0 s. Same position (text edge within 5 px).
  - Evidence: sbs/nB2_p_unison.jpg (crop x 640..1060, y 170..330).

## Tour, band and character creation, Rock Shop (pass 1)

### A. Rock Shop (ours, reached from the hub)

- **A3-067 | Rock Shop: the 3D shop room and the rocker are not drawn (black background)** | hub > ROCK SHOP, every shop screen | blocker
  - Original: every shop screen shows a bright 3D shop interior (big windows, t-shirts on the wall, red phone booth, mirrors) with the player's rocker standing at x~780-1000 (main menu) or in close-up (category / item screens), idling, with depth-of-field blur; each department has its own room/camera (clothing, tattoo parlour with a neon TATTOO sign, hair salon, guitar wall with green neon).
  - Ours: the background is plain black on the main shop menu, CLOTHING DISTRICT, the category screen and the item screen. No room, no rocker, no try-on preview. A strip of unrelated text from the song-select header ("...'S / ...SORTING METHOD...") is visible at the top right behind the ornament (x~900-1280, y~60-110).
  - Measured: mean RGB of x 640-1280, y 120-600: original 105/90/82 (main shop menu) and 99/83/69 (item screen), ours 4/4/3 and 4/4/4. Log: `goto_screen shop_screen` is entered, `rockshop_amb.cue` starts, then `UNHANDLED shop_clothing_genre_panel update`, `UNHANDLED shop_char_panel select_next_cam`, `UNKNOWN fmt_money`.
  - Evidence: fa/sbs/nC_shop.jpg, fa/sbs/nC_shop_bandsel_zoom.jpg (top row); original orig/nC/h02_shop.jpg, s01_cloth.jpg, s02_cloth_a.jpg, s03.jpg; ours ours/nC_h3/st/Shop.jpg, Cloth.jpg, Cat.jpg, Item.jpg; fa/logs/oursx_nC_h3.log.
  - Reproduce: original: hub, down x3, a. Ours: `run nC_h3 start w6 down confirm w4 confirm w6 confirm w8 confirm w4 confirm w5 start w10 down w2 down w2 down w2 confirm w8 sShop confirm w6 sCloth confirm w6 sCat confirm w6 sItem`.

- **A3-068 | Rock Shop: category screen and item card are drawn on top of each other with template placeholder text** | ROCK SHOP > CLOTHING DISTRICT > PUNK PIECES | blocker
  - Original: PUNK PIECES first shows a 3-row menu TORSO / LEGS / FEET (subtitle "PUNK PIECES" under ROCK SHOP, helpbar BACK / SELECT CATEGORY). Choosing TORSO replaces it by the item card: item name on a yellow bar ("Biohazard Boybeater"), price "$39" (grey, large), a 3-line description, helpbar BACK / CHANGE CAMERA ANGLE / PURCHASE; up/down steps through the items ("Negative Union" $79, "Flannel Ledbetter" $99 ...) and the rocker wears the focused item.
  - Ours: one screen shows everything at once, overlapping: the placeholder item name "Sonic Superstate Spikes", TORSO / LEGS / FEET drawn over it, a teal "Purchased" stamp, a price fragment, and the template description "this is where the outfit description will go this is where the outfit". The subtitle reads "{...}" instead of "PUNK PIECES". Down/confirm never show a real item name, price or description. The helpbar is empty on this screen (`helpbar shop_clothing_genre_screen:` with no entries).
  - Measured: text read from full-resolution crops.
  - Evidence: fa/sbs/nC_shop.jpg (category, item pairs); ours ours/nC_h3/st/Cat.jpg, Item.jpg, Item2.jpg, Buy2.jpg.
  - Reproduce: as above.

- **A3-069 | Rock Shop: money is not shown (tag shows an empty circle), and every purchase is refused** | ROCK SHOP, all screens | blocker
  - Original: top-right tag shows the rocker name "Ady" (y~20), "$125" under it (x~1030-1075, y~38, white ~22 px) and the instrument icon. After buying a $79 item it reads "$46". Items the band cannot afford show the price in red and replace the description by red text "You can't afford this yet. You need to get back on the road and earn more money."; PURCHASE then opens "You can't afford that yet. You're a musician, remember? You need more money to purchase this item." / CONTINUE.
  - Ours: the tag shows "Phil", the instrument icon and a small empty ring where the amount goes; no "$" amount. Confirm on the (placeholder) item always opens the "You can't afford that yet..." dialog, so nothing can be bought from the hub's shop. The dialog text and layout themselves match the original.
  - Measured: log `UNKNOWN fmt_money`; `goto_screen shop_error_money_screen` on every confirm. (The tour walk's band has $10 after its short gig; the original band had $125 = $100 start + $25.)
  - Evidence: fa/sbs/nC_shop.jpg; ours ours/nC_h3/st/Buy1.jpg, Buy5.jpg; original orig/nC/s07.jpg (Purchase? dialog), s08.jpg ($46), s10.jpg (red price), s11.jpg.
  - Reproduce: as above, then confirm.

- **A3-070 | Rock Shop: purchase flow missing (colour pickers, Purchase? dialog, Purchased state)** | ROCK SHOP item card | blocker
  - Original: PURCHASE on an affordable item opens a small silver-framed popup "CHOOSE MAIN COLOR" with 5 swatches between arrowheads (selected one has a white frame; the rocker's item recolours live), confirm -> "CHOOSE DETAIL COLOR", confirm -> framed dialog "Purchase? / <item> / $79 / YES / NO" over the card (x~212-596, y~192-586), YES -> back on the TORSO/LEGS/FEET menu with the money reduced and the rocker wearing the item. A bought item's card shows a teal blackletter "Purchased" instead of the price and the helpbar action becomes CHOOSE COLOR. Buying what is already worn (e.g. make-up "[none]") gives "Uh, that's what you have NOW!" / CONTINUE.
  - Ours: none of this is reachable (see the items above).
  - Evidence: original orig/nC/s05.jpg, s06.jpg, s07.jpg, s08.jpg, s09.jpg, s38.jpg.
  - Reproduce: original: Rock Shop > Clothing District > Punk Pieces > Torso > down > a, a, a, a.

- **A3-071 | Rock Shop main menu: "INK & SCISSORS" and "INSTRUMENTS" wrap in the middle of a word** | ROCK SHOP main | major
  - Original: 4 rows, right-aligned at x~535: "CLOTHING / DISTRICT" (2 lines, yellow when focused), "INK & / SCISSORS" (2 lines), "INSTRUMENTS" (1 line), "MY CLOSET".
  - Ours: "INK & / SCISSOR / S" (3 lines) and "INSTRUMENT / S" (2 lines); the rows below are pushed down and the line spacing gets crowded.
  - Measured: glyph size is the same in both ("INK &" 117 px wide original, 118 px ours); only the wrap width differs by about one letter.
  - Evidence: fa/sbs/nC_shop_bandsel_zoom.jpg (top), fa/sbs/nC_shop.jpg; ours ours/nC_h3/st/Shop.jpg.
  - Reproduce: as the first item.

- **A3-072 | Rock Shop: CHANGE CAMERA ANGLE does nothing** | ROCK SHOP item screens | major
  - Original: the Back/Select button ("CHANGE CAMERA ANGLE" in the centre of the helpbar) cycles through at least 4 cameras on the item screen: front close-up of the garment, back view, full-body view with the mirror, side view; each press cuts immediately.
  - Ours: `UNHANDLED shop_char_panel select_next_cam`; nothing changes (and there is no 3D view).
  - Evidence: original orig/nC/s12.jpg, s13_cam.jpg, s14_cam.jpg, s15_cam.jpg; ours ours/nC_h3/st/CamA.jpg, CamB.jpg; fa/logs/oursx_nC_h3.log.
  - Reproduce: original: item card, back button. Ours: `select` on the item screen.

### B. Band hub and its items

- **A3-073 | BAND PROFILE page is empty** | hub > BAND PROFILE (and VIEW PROFILE on band select) | blocker
  - Original: header with the band name (x 170-488, y~135), "107,118 Career Score" (x~598), difficulty letter + member icons (y~162); 4 tabs SUMMARY / ROSTER / STATS / BATTLE HISTORY at y~198 (the active one yellow, BATTLE HISTORY greyed), yellow rule at y~210. SUMMARY: three framed boxes "Logo" (placeholder BAND LOGO tile), "Quote" ("[No quote entered]"), "Change Name" (clipboard icon), and "Formed on 12/24/2026 in Boston by Tester" at y~441; helpbar BACK / VIEW GAMER CARD / SELECT. ROSTER: boxes "Members" (Ady) and "Stand-Ins / play with you when members are absent" with four "No Stand-In" rows and instrument icons.
  - Ours: only the header (band name at y~67, i.e. ~68 px higher than the original, "14,246 Career Score", icons) and the tab strip are drawn; the tab labels are covered by an ornament strip and unreadable except a faint "BATTLE HISTORY"; all four pages are blank (no boxes, no "Formed on", no roster). Left/right move the yellow tab. The helpbar shows only "VIEW GAMER CARD" (no BACK, no SELECT).
  - Measured: log `UNHANDLED tour_profile_panel set_band_data`, `UNHANDLED tour_profile_panel update_tab_focus`.
  - Evidence: fa/sbs/nC_bandsel_profile.jpg (profile_summary, profile_roster); original orig/nC/t03_profile.jpg, t04_profile_r.jpg; ours ours/nC_h4/st/Prof.jpg .. Prof4.jpg.
  - Reproduce: original: band select, y (or hub > BAND PROFILE), right. Ours: `run nC_h4 start w6 down confirm w4 confirm w6 confirm w8 confirm w4 confirm w5 start w10 down down down down w1 confirm w6 sProf right w2 sProf2`.

- **A3-074 | VIEW PROFILE on the band select screen does nothing** | Tour > Local Tour > SELECT YOUR BAND | major
  - Original: with a band row focused the helpbar shows VIEW PROFILE (yellow) / SELECT BAND (green); yellow opens the band profile (see above), b returns.
  - Ours: the helpbar shows the same two hints, but the yellow button does nothing (4 s later still the band list); the following Back then leaves to the TOUR submenu.
  - Evidence: ours ours/nC_h1/st/Sel.jpg, Profile.jpg, ProfR.jpg, Sel2.jpg; original orig/nC/t02_local.jpg, t03_profile.jpg.
  - Reproduce: ours `run nC_h1 start w6 down confirm w4 confirm w6 sSel yellow w4 sProfile`.

- **A3-075 | Band select row: band logo tile and difficulty/member icons missing; shows the career score instead** | SELECT YOUR BAND with a saved band | major
  - Original: the band row (yellow bar y~312-384) shows a ~55x55 "BAND LOGO" tile at x~350-405, y~322-377, the band name to its right and, under the name, the difficulty letter "X" with the four member icons.
  - Ours: no logo tile; the name starts further right, and the second line reads "14,246 Career Score" (small) instead of the letter and icons.
  - Evidence: fa/sbs/nC_bandsel_profile.jpg (band_select), fa/sbs/nC_shop_bandsel_zoom.jpg (bottom); original orig/nC/t02_local.jpg; ours ours/nC_h1/st/Sel.jpg.
  - Reproduce: ours as above (save with a band).

- **A3-076 | Band select (no band focused / fresh save): a rocker stands in the room behind the panel** | SELECT YOUR BAND | minor
  - Original: the practice-space room is empty (lava lamp, speaker, sofa) on this screen, with and without a saved band.
  - Ours: a guitarist stands at the left edge behind the panel (x~95-120 of the 475-wide tile, i.e. x~250-330, y~230-640 in the frame), partly hidden by the panel.
  - Evidence: fa/sbs/nC_tour_p1.jpg (sel), ours ours/nC_cr1/st/Sel.jpg, ours/nC_h1/st/Sel.jpg; original xref/round5/tour/05_after_select_device.png, orig/nC/t02_local.jpg.
  - Reproduce: ours `run x start w6 down confirm w4 confirm w6 sSel`.

- **A3-077 | LEADERBOARDS: TUG OF WAR and SCORE DUEL are selectable; entry message differs** | hub > LEADERBOARDS | minor
  - Original: dialog "You will only be able to see local leaderboards while logged out of Xbox LIVE." / CONTINUE, then the menu SOLO / BAND BY FANS / BAND BY SONG / TUG OF WAR / SCORE DUEL where the last two are dark grey (disabled).
  - Ours: dialog "Online leaderboards are not available in GD-Engine." (port wording, acceptable if intended), then the same menu with all five rows white (enabled).
  - Measured: log `UNHANDLED leaderboards set_offline`, `UNHANDLED leaderboards get_offline`.
  - Evidence: fa/sbs/nC_bandsel_profile.jpg (leaderboards, lb_msg); original orig/nC/h26.jpg, h27.jpg; ours ours/nC_h4/st/Lb.jpg, Lb2.jpg.
  - Reproduce: original: hub, LEADERBOARDS, a. Ours: nC_h4 run above then `back w5 down confirm w6 sLb confirm w5 sLb2`.

- **A3-078 | Hub: no depth of field, no film grain; rocker larger and brightly lit** | band hub | minor
  - Original: the whole room is soft (drum kit and amps clearly blurred), the rocker in the foreground is also soft and dim, and a fine animated grain covers the picture. Rocker head at x~155-290, y~303-404.
  - Ours: everything is sharp; the rocker's head is ~1.4x taller in the frame (x~180-310, y~250-390; poses differ, approximate), lit brightly with saturated skin, no grain.
  - Measured: Laplacian variance of the drum-kit area (x 250-640, y 200-520): original 32, ours 65. Grain: mean abs difference of two original frames 0.2 s apart in a static area = 1.0-1.2, ours 0.2.
  - Evidence: fa/sbs/nC_hub.jpg; original orig/nC/t25_hub.jpg, orig/nC/hubmot/; ours ours/nC_h3/st/Hub.jpg.
  - Reproduce: original: enter the hub. Ours: any nC_h* run.

- **A3-079 | Hub camera drift is much smaller** | band hub | minor
  - Original: the camera keeps drifting; a static background area (x 860-1280, y 80-400) changes by mean abs 3.5 over 4 s (grain floor 1.0).
  - Ours: the same area changes by 1.2 over 4 s (noise floor 0.2): roughly a third of the motion.
  - Evidence: orig/nC/hubmot/ (12 s at 5 fps), ours/nC_h4/f_*.jpg around the Hub mark.
  - Reproduce: record both hubs for 10 s.

### C. Lobby / character choose

- **A3-080 | CHOOSE CHARACTER popup with a saved rocker: order, header and preview differ** | band lobby (existing band) | major
  - Original: rows "[Create New]", a grey non-selectable header "MY BAND MEMBERS", then "Ady"; the focus starts on "Ady". While a saved rocker is focused he stands in the slot as a live preview (head top y~190, x~300-520); while "[Create New]" is focused no rocker is shown. The profile tag shows "Tester" and only the instrument icon until a rocker is chosen, then "Tester / Ady".
  - Ours: rows "Phil" then "[Create New]" (saved rocker first, no "MY BAND MEMBERS" header); no rocker preview while "Phil" is focused; the tag shows a second line "Penny Twilight" (a name that belongs to no saved rocker) while the popup is open, also on a fresh save.
  - Evidence: fa/sbs/nC_lobby_choosechar_existing.jpg (left = original, right = ours); original orig/nC/t22_join.jpg, t13_cc_up.jpg; ours ours/nC_h1/st/A4.jpg, ours/nC_cr1/st/Join.jpg.
  - Reproduce: original: Local Tour, select the band, a. Ours: `run nC_h1 ... confirm w8 confirm w4 sPop`.

- **A3-081 | Lobby: the ready rocker stands ~100 px further right and is slimmer** | band lobby, PRESS START TO CONTINUE | minor
  - Original: same rocker (blond, white tank top): body centre x~315, head x~270-345, y~205-290; shoulders+arms span x~205-430; upper arm ~50 px wide.
  - Ours: body centre x~410, head x~385-455, y~190-275; span x~315-505; upper arm ~38 px wide (0.76x). He overlaps the second slot's "Connect Controller" drum icon (x~500-580), which the original rocker does not reach.
  - Measured: read from the full-resolution pair; both are animated, so +-10 px.
  - Evidence: fa/sbs/nC_lobby_ready.jpg; original orig/nC/t23_ady.jpg; ours ours/nC_h2/st/Picked.jpg.
  - Reproduce: pick the saved rocker in the lobby.

### D. Character creator

- **A3-082 | MODIFY FACE: values are missing or shown as internal ids** | Rocker Maker > MODIFY FACE | major
  - Original: each row shows its value under the label in the small serif font, right-aligned at x~570: FACE TYPE "Hero", HAIR "Curtained", FACIAL HAIR "Clean Shave". Face types (12): Hero, Tourer, Meat Head, Gentleman, Wingman, Baby Face, Iron Man, Veteran, Cool Hand, Stone Jaw, Scrapper, Rocker. Hair styles (42, in list order from the default): Curtained, Long Hair, Shaggy Hair, Sleek Mop, The Quiff, Boy Toy, Classic Mop, Lazyhawk, Messy Mop, Short Punk, Stray Dog, Ziggy's Mullet, Bald Eagle, Dapper Dan, The Emover, The Pompadour, Feathered, Tailgater, Greaser, Long and Layered, The Natural, Better Off Dreads, Long Twists, Redneck, Fauxhawk, Dreadlocks, Long and Wavy, Mandana, Mohawk, Nightcat, Glamtastic, The Quill Pig, Squeeb, Closely Shorn, Gabba Gabba Hair!, Hair Metal, Hanoi Locks, Pretty Boy, Wild Curls, Afro, Crazyhawk, Chrome Dome. Facial hair (19): Clean Shave, Royale, Dirt 'Stache, Pencil 'Stache, Sideburns, Full Beard, Standard 'Stache, Chin Curtain, Chin Beard, Chin Strap, Standard Goatee, Bushy 'Stache, The Lemmy, Lamb Chops, Chopper, Long Goatee, The GG, Van Dyck, Long Beard.
  - Ours: FACE TYPE, HAIR and FACIAL HAIR show no value until the row is edited; in the edit state the value is an internal id: "head_12", "head_2", "none", "hair_long".
  - Evidence: fa/sbs/nC_modify_face.jpg (top = original, bottom = ours); original orig/nC/cyc_facetype.jpg, cyc_hair.jpg, cyc_hair2.jpg, cyc_fhair.jpg; ours ours/nC_cr1/st/Face.jpg, FtEdit.jpg, Ft1.jpg, Hair1.jpg.
  - Reproduce: original: Create New > MALE > MODIFY FACE, a, down... Ours: `run nC_cr1 ...` (see the header of this file for the script in fa/ours/nC_cr1/marks.txt).

- **A3-083 | MODIFY FACE: EYE COLOR swatches missing; MODIFY BODY: SKIN swatches missing** | MODIFY FACE, MODIFY BODY | major
  - Original: under EYE COLOR a strip of three 38x38 colour squares at x~400-540, y~285-325 (centre one framed = current); in the edit state grey arrowheads appear left and right, the centre frame turns white and left/right (or strum) scrolls the palette; the rocker's eyes change live. SKIN in MODIFY BODY has the same strip (three skin tones, x~395-530, y~435-475).
  - Ours: nothing is drawn under EYE COLOR or SKIN, in the normal and in the edit state; no visible change on the rocker when left/right are pressed there.
  - Evidence: fa/sbs/nC_modify_face.jpg, fa/sbs/nC_modify_body_home.jpg, fa/sbs/nC_body_ours_sliders.jpg; original orig/nC/c16_eye.jpg, c17_eye_r.jpg, o6.jpg; ours ours/nC_cr1/st/EyeEdit.jpg, EyeR.jpg, ours/nC_cr3/st/SkinE.jpg, SkinL.jpg.
  - Reproduce: MODIFY FACE > EYE COLOR, a, right.

- **A3-084 | Hair / facial hair: CHOOSE MAIN COLOR and CHOOSE DETAIL COLOR popups missing** | MODIFY FACE | major
  - Original: confirming a hair style or facial hair opens a silver-framed popup (x~210-610, y~425-580) "CHOOSE MAIN COLOR" with 5 swatches between arrowheads (white frame on the current one), confirm, then (hair) "CHOOSE DETAIL COLOR", confirm; the hair recolours live.
  - Ours: confirm returns straight to the row; no colour popup, so hair colour cannot be chosen in the creator.
  - Evidence: fa/sbs/nC_modify_body_home.jpg (top right = original popup); original orig/nC/c21_body.jpg, c22.jpg; ours ours/nC_cr1/st/HairSet.jpg, HairSet2.jpg.
  - Reproduce: MODIFY FACE > HAIR, a, down, a.

- **A3-085 | Edit state of list rows has no arrowheads** | Rocker Maker, MODIFY FACE | minor
  - Original: while a value is being edited (HOMETOWN, ATTITUDE, FACE TYPE, HAIR, FACIAL HAIR) the label turns white, the value turns yellow and two small light-grey arrowheads flank the row: left one at x~205 (just inside the panel's left frame), right one at x~582 (right of the value), both on the value line.
  - Ours: label white and value yellow, but no arrowheads.
  - Evidence: fa/sbs/nC_modify_body_home.jpg (middle column), fa/sbs/nC_modify_face.jpg; original orig/nC/c05_home.jpg, c13_face_a.jpg; ours ours/nC_cr1/st/HomeEdit.jpg, FtEdit.jpg.
  - Reproduce: Rocker Maker > HOMETOWN, a.

- **A3-086 | Slider edit state colour: white instead of yellow** | MODIFY BODY | minor
  - Original: editing WEIGHT or HEIGHT turns the whole slider (track and knob) yellow and the label white; one press moves the knob ~19% of the track (6 positions).
  - Ours: the track turns bright white; knob step ~17% (3 presses from the left end = 52%).
  - Evidence: original orig/nC/q1.jpg, q2.jpg, q5.jpg (crops in fa/sbs/nC_body_weight.jpg top row); ours ours/nC_cr3/st/WL1.jpg, Wmid.jpg (fa/sbs/nC_body_ours_sliders.jpg).
  - Reproduce: MODIFY BODY > WEIGHT, a, left/right.

- **A3-087 | New rocker is always the same; the original randomises look, attitude, weight and height** | CHOOSE GENDER, Rocker Maker | major
  - Original: every entry to the creator, and every change of focus between MALE and FEMALE, shows a different random rocker (seen: thin man with short dark hair and torn white T-shirt; blonde woman in black hoodie and denim skirt; man with long black hair; bald dark-skinned man; blond muscular man in the round5 reference). ATTITUDE starts on a random value (Rock, Punk, Metal seen), WEIGHT/HEIGHT knobs start at random positions (28% / 8%; 73% / 95%), skin and hair differ.
  - Ours: MALE is always the same blond muscular man in a white tank top, FEMALE always the same blonde woman; ATTITUDE always "Metal"; WEIGHT and HEIGHT knobs always at the right end.
  - Evidence: original orig/nC/c01_gender.jpg, c02_gender_f.jpg, c03_gender_m.jpg, c04_maker.jpg, o4.jpg, o5.jpg, o6.jpg, xref/round5/tour/09_create_new.png; ours ours/nC_cr1/st/Gender.jpg, GenderF.jpg, GenderM.jpg, Maker.jpg, ours/nC_cr3/st/Body.jpg.
  - Reproduce: enter the creator twice; move the focus MALE/FEMALE/MALE.

- **A3-088 | CHANGE CAMERA ANGLE does nothing in the creator** | Rocker Maker, MODIFY FACE, MODIFY BODY | major
  - Original: the helpbar offers CHANGE CAMERA ANGLE (centre, with the Back-button glyph); in the shop the same control cycles 4 cameras (creator cameras not captured: the emulator froze, see Not audited).
  - Ours: the hint is drawn, pressing Select logs `UNHANDLED practice_space_panel select_next_cam` and the camera stays.
  - Evidence: ours ours/nC_cr2/st/Maker.jpg, Cam1.jpg, Cam2.jpg, Cam3.jpg; fa/logs/oursx_nC_cr2.log.
  - Reproduce: ours `run nC_cr2 ... sMaker select w3 sCam1 select w3 sCam2`.

- **A3-089 | Helpbar does not grow for the second hint row** | Rocker Maker, MODIFY FACE/BODY (also shop item screens) | minor
  - Original: on screens with the CHANGE CAMERA ANGLE hint the helpbar is 27 px taller: its top rule sits at y=629 instead of y=656 (it is 656 on CHOOSE GENDER and the hub), and the hint is drawn in the added row at y~640-656, x~570-779.
  - Ours: the top rule stays at y=656 on the maker; the hint is drawn inside the normal bar height. (On the gig guide, which also has two hint rows, ours does move the rule: 627 vs 631 original.)
  - Measured: row of maximum mean luminance in x 300-1000, y 560-720.
  - Evidence: original orig/nC/c04_maker.jpg, c01_gender.jpg; ours ours/nC_cr1/st/Maker.jpg, Gender.jpg.
  - Reproduce: compare the gender and maker screens.

- **A3-090 | Creator preview: no film grain, different focus falloff** | CHOOSE GENDER, Rocker Maker, MODIFY FACE | minor
  - Original: animated grain over the 3D view; background (stage, pink skull lights) strongly blurred in MODIFY FACE (head close-up), moderately in the maker.
  - Ours: no grain; background blur present but the picture is cleaner and the rocker crisper.
  - Measured: Laplacian variance of the right half (x 640-1280, y 100-600), maker: original 195, ours 94; MODIFY FACE: 88 vs 44 (the original's higher value is the grain, its edges are softer).
  - Evidence: fa/sbs/nC_tour_p1.jpg (gender, maker), fa/sbs/nC_modify_face.jpg.
  - Reproduce: any creator screen.

### E. Tour map / gig flow

- **A3-091 | CHOOSE DIFFICULTY from a saved band shows a club stage instead of the Boston map** | hub > CONTINUE TOUR > gig > part/difficulty | major
  - Original: the part and difficulty panels are drawn over the 3D Boston night map (BOSTON letters, skyscrapers, a dove flying through).
  - Ours: in a fresh band (same session as band creation) the map is shown (walk shots), but when a saved band is continued the background is a brightly lit club stage with drum kit and amps (doves still fly through); the gig guide just before it does show the map.
  - Measured: seen in both runs that continued the saved band (nC_h2, nC_h5).
  - Evidence: fa/sbs/nC_bandsel_profile.jpg (seldiff); ours ours/nC_h5/st/Chal2.jpg, Chal3.jpg, ours/nC_h2/st/Chal2.jpg vs ours/nCw_rb_tour_first_gig/title_tour_23_difficulty.jpg; original xref/round5/tour/23_difficulty.png.
  - Reproduce: ours `run nC_h5 ...` (CONTINUE TOUR, confirm on Eye of the Tiger).

- **A3-092 | Gig guide: the city map is ~25% darker** | gig guide (Charles Pub) | minor
  - Original: map area right of the panel (x 820-1280, y 60-600) mean RGB 77/78/75; sky top-left (x 0-240, y 60-300) 70/70/65; the BOSTON letters glow white.
  - Ours: 57/57/56 and 44/48/45.
  - Evidence: fa/sbs/nC_bandsel_profile.jpg (gigguide), fa/sbs/nC_tour_p2.jpg; original orig/nC/g02.jpg; ours ours/nC_h5/st/Chal.jpg.
  - Reproduce: hub > CONTINUE TOUR.

- **A3-093 | First-gig "Congratulations!" page wraps 67 px wider** | START TOUR welcome page | minor
  - Original: text block x 231-973; lines break "...Welcome to / the wonderful world of touring!" and "...excitement, and / constant, non-stop, ever-present drama. Have fun!".
  - Ours: text block x 231-1040; breaks "...Welcome to the / wonderful world of touring!" and "...excitement, and constant, / non-stop, ever-present drama. Have fun!".
  - Measured: bounding box of bright text in y 150-560.
  - Evidence: fa/sbs/nC_tour_p2.jpg (welcome); original xref/round5/tour/20_after_start_tour.png; ours ours/nCw_rb_tour_first_gig/title_tour_20_welcome.jpg.
  - Reproduce: new band > START TOUR.

### F. Port test tooling

- **A3-094 | Walk rb_shop_items cannot start** | walktest | major (blocks the shop/kit/tattoo/make-up walks as evidence)
  - Ours: `--walktest rb_shop_items` fails after 60 s: "FAIL timed out waiting for main_solomode_screen (on main_quickplay_screen)"; screens visited: intro_movie_screen > splash_screen > first_time_autoload_screen > main_screen > main_quickplay_screen.
  - Evidence: fa/logs/nCw_rb_shop_items.log, fa/ours/nCw_rb_shop_items/05_main_quickplay_screen.jpg.
  - Reproduce: `tools/nc_w.sh rb_shop_items 480`.

## Tour, Rock Shop departments, creator, leaderboards (pass 2)

### A. Band hub rows

- **A3-095 | PLAY CHALLENGE opens the tour gig guide; the challenge mode screens do not exist** | hub > PLAY CHALLENGE | blocker
  - Original: (pass C reference) first visit: green full-screen welcome page with CONTINUE; then SELECT CHALLENGE DIFFICULTY over the practice room (4 tier rows, three locked with padlocks, "Local Upstart / 0 of 6 completed"); then a horizontal row of square challenge tiles; then the challenge detail (name, "3 Songs, Local Upstart", SETLIST 1-3, reward line), helpbar BACK / PLAY CHALLENGE.
  - Ours: with PLAY CHALLENGE visibly focused (yellow) and 3 s after the Down key, Confirm opens the same CHARLES PUB gig guide that CONTINUE TOUR opens (same 4 songs + setlist rows, same helpbar RETURN TO PRACTICE SPACE / VIEW SETLIST / CHOOSE SETLIST). Confirm on a song goes to CHOOSE DIFFICULTY and then into the song. No welcome page, no tiers, no tiles, no challenge detail.
  - Measured: log sequence `tour_hub_screen > tour_world_event_screen > tour_challenge_seldiff_screen > loading > game_screen` (CONTINUE TOUR gives `tour_world_seldiff_screen` instead, so the row is taken as "challenge" but shows the tour screens). Seen in 2 runs (nD_h1, nD_h2).
  - Note: this replaces pass C's item "Hub: Confirm pressed right after Down activates CONTINUE TOUR": it is not a timing problem. With 3 s between the keys the highlight is on PLAY CHALLENGE and the result is the same.
  - Evidence: fa/sbs/nD_challenge.jpg (top: original h13/h20/h22, bottom: ours hub focus, result, next screen); fa/sbs/nD_ours_playchallenge.jpg; ours/nD_h2/st/HubD.jpg, C1.jpg; ours/nD_h1/st/C1.jpg..C5.jpg; fa/logs/oursx_nD_h1.log.
  - Reproduce: original: hub, down, a. Ours: `tools/nd_run.sh nD_h2 -- $HUB sHub down w3 sHubD confirm w7 sC1`.

- **A3-096 | LEADERBOARDS > SOLO / BAND BY SONG: the song list has no "Career Leaderboard" row and shows the Quickplay extras** | hub > LEADERBOARDS > SOLO > instrument > SELECT SONG | major
  - Original: SELECT SONG opens with a first row "Career Leaderboard" (focused, yellow bar) above the first tier header; left column shows the game-logo tile and an info box "CAREER LEADERBO... / View career scores of all players"; there is no "(Random Song)" and no setlist row. Helpbar BACK / CHANGE SORTING / HOLD FOR CATEGORY MENU / CHOOSE SONG.
  - Ours: first rows are "(Random Song)" (focused) and "(Make A Setlist)", then the tier; left column shows the random-song "? ?" crate and the info box "(RANDOM SONG) Let the crowd decide your next song!". No Career Leaderboard row.
  - Measured: read from stills.
  - Evidence: fa/sbs/nD_orig_leaderboards_solo.jpg (tile 4), fa/sbs/nD_ours_hub_chal_botb_lb.jpg (row 3, tile 2); original orig/nC/d113.jpg, d120.jpg; ours ours/nD_h2/st/LbSolo2.jpg.
  - Reproduce: original: hub > LEADERBOARDS, a (dialog), a (SOLO), a (GUITAR). Ours: `tools/nd_run.sh nD_h2 -- $HUB down w3 down w3 down w3 down w3 down w3 confirm w6 confirm w5 sLb2 confirm w6 sLbSolo confirm w6 sLbSolo2`.

- **A3-097 | Leaderboard pages are empty and carry the wrong header / hints** | hub > LEADERBOARDS > any board | major
  - Original: SOLO > GUITAR > Career Leaderboard: header strip "SOLO | CAREER LEADERBOARD | NOW SHOWING: LOCAL PLAYERS" (y~80); a large first line with the instrument icon, rank badge, "1 Tester 107,118"; below it a list with the row "1 Tester 107,118" on a yellow bar; helpbar BACK / HOLD FOR FRIEND MENU / VIEW GAMER CARD. BAND BY FANS opens its board directly: header "BAND BY FANS | NOW SHOWING: LOCAL PLAYERS", band-logo tile, "1 Chewed-Up Interface 98", list row; helpbar BACK / HOLD FOR FRIEND MENU / VIEW BAND PROFILE. BAND BY SONG > Career Leaderboard: "BAND BY SONG | CAREER LEADERBOARD | LOCAL PLAYERS", "1 Chewed-Up Interface 107,118".
  - Ours: BAND BY FANS shows the frame only: header "SOLO   0   NOW SHOWING: ALL PLAYERS" (wrong board name, a stray "0", wrong filter), no rows at all although the band has fans; helpbar BACK / CHANGE FILTER / NEXT FRIEND / VIEW GAMER CARD.
  - Measured: header and helpbar crops compared 1:1; log `UNHANDLED leaderboards set_band_from_tour`, `UNHANDLED leaderboards num_data`, `set_type`, `set_track_type`, `set_player_num`.
  - Evidence: fa/sbs/nD_lb_fans_header.jpg (top two strips original, bottom two ours); fa/sbs/nD_orig_leaderboards_solo.jpg (tile 5), fa/sbs/nD_orig_leaderboards_band.jpg; ours ours/nD_h2/st/LbFans.jpg.
  - Reproduce: original: LEADERBOARDS menu, down, a. Ours: nD_h2 run (label LbFans).

- **A3-098 | Back from the BAND BY FANS board goes to SELECT SONG instead of the leaderboards menu** | hub > LEADERBOARDS > BAND BY FANS, Back | major
  - Original: b on the board returns to the LEADERBOARDS menu with BAND BY FANS focused.
  - Ours: after SOLO > instrument > song list was visited once and left with Back/Back, BAND BY FANS > Back lands on SELECT SONG (showing "(Random Song) / (Play Setlist)" rows, an empty grey art box and helpbar CANCEL SETLIST); the next Back goes to SELECT INSTRUMENT. The menu is only reached after further Backs.
  - Measured: log `tour_hub_community_screen > tour_leaderboards_screen > tour_lb_song_select_screen (back) > tour_leaderboards_seltrack_screen (back)`.
  - Evidence: ours ours/nD_h2/st/LbFans.jpg, LbSong.jpg, LbTow.jpg, End.jpg; fa/logs/oursx_nD_h2.log; original orig/nC/d118.jpg, d119.jpg.
  - Reproduce: ours: nD_h2 run (SOLO, GUITAR, back, back, down, confirm, back).

- **A3-099 | Reference: with a modifier active the original blocks Battle of the Bands with its own message** | hub > BATTLE OF THE BANDS | minor (reference; ours has no such state)
  - Original: with No Fail / Select Venue Screen on, the row opens "This mode is disabled due to modifiers." / CONTINUE (pass C captured the other message, "unable to connect...", without modifiers).
  - Ours: always the "unable to connect to Battle of the Bands..." dialog (same wording as the original's no-modifier message, CONTINUE, returns to the hub with the row still focused) - this part matches.
  - Evidence: fa/sbs/nD_orig_botb_modifiers.jpg; original orig/nC/d85.jpg; ours ours/nD_h2/st/Botb.jpg, Botb2.jpg (log `tour_no_botb_screen`).
  - Reproduce: original: Extras > Modify Game > No Fail on, hub > BATTLE OF THE BANDS.

### B. Rock Shop departments in ours (all reached from the hub; background is black in every one of them, as pass C reported for clothing)

- **A3-100 | HAIR SALON: category rows drawn over a placeholder item card; hair "purchase" shows wrong popup and no price** | ROCK SHOP > INK & SCISSORS > HAIR SALON | blocker
  - Original: HAIR SALON = 3 rows HAIR / EYEBROWS / FACIAL HAIR in the salon room with a head close-up. HAIR opens item cards (name on a yellow bar, price, description; up/down steps through styles, the rocker's hair changes live). EYEBROWS opens directly a silver-framed popup "CHOOSE COLOR" (x~224-608, y~434-572): 5 swatches between arrowheads, the centre one framed white; left/right scrolls a longer palette through the 5-swatch window (yellows > pale yellow > cream > orange > brown seen), the strip stops at the last colour (no wrap); the eyebrows recolour live.
  - Ours: the HAIR SALON screen shows HAIR / EYEBROWS / FACIAL HAIR drawn on top of a template item card ("22-Hole Glossy Leather Boots", "Three Lines", a teal "Purchased" stamp, "this is where the outfit description will go"). Confirm on HAIR opens a popup titled "CHOOSE FINISH" with one row "Long Hair" (the original's popup for hair is CHOOSE MAIN COLOR with swatches); Confirm again opens "Purchase? / Long Hair / (empty ring) / YES" - no price. No hair preview, no list of styles, no eyebrow colour popup reached.
  - Measured: log `shop_ink_screen > shop_hair_screen > UNHANDLED shop_hair_panel update > group_select_screen > UNHANDLED group_select_panel is_loading > shop_confirm_screen`; `UNKNOWN fmt_money`.
  - Evidence: fa/sbs/nD_ours_shop_hair.jpg; fa/sbs/nD_orig_shop_hair_eyebrows.jpg, fa/sbs/nD_eyebrow_colors_orig.jpg (8 presses right); original orig/nC/d47.jpg, d48.jpg, d49.jpg, orig/nD/cyc/eb_*.jpg; ours ours/nD_sA/st/1.jpg..7.jpg.
  - Reproduce: original: Rock Shop, down, a, a, down, a (eyebrows). Ours: `tools/nd_run.sh nD_sA -- $HUB down w2.5 down w2.5 down w2.5 confirm w8 sShop down w2 confirm w5 s1 confirm w5 s2 confirm w5 s3 down w3 s4 confirm w4 s5 confirm w4 s6`.

- **A3-101 | TATTOOS and FACE PAINT: the Art Maker cannot be entered; leaving the slot screen leaves a screen of template text** | ROCK SHOP > INK & SCISSORS > TATTOOS > CHEST, and > FACE PAINT | blocker
  - Original: TATTOOS > CHEST / LEFT ARM / RIGHT ARM > SELECT ART with three "NEW" slots (pass C). FACE PAINT goes straight to the same SELECT ART screen with three NEW slots and a face close-up at x~520-1280; a on a slot shows the first-time help page "USING THE ART MAKER" (title top-left, 4 short paragraphs, CONTINUE), then "Select Layer" (square skin-coloured preview at x~170-375, y~30-230, list with "(NEW)"), helpbar BACK / CHANGE CAMERA ANGLE / SELECT. b asks "Warning! You are leaving the Art Maker..." SAVE CHANGES / DISCARD CHANGES / CANCEL.
  - Ours: TATTOOS shows the CHEST / LEFT ARM / RIGHT ARM menu (correct labels). CHEST (and FACE PAINT directly) opens "SELECT ART" with a single tile labelled "NONE" (the original shows three "NEW" slots), no 3D view, and stray header strings of other screens at the top ("...GENRE::90'S", "SORTING: SORTING METHOD", a "PLAYSTATION.Store" pill). Confirm on the tile does not open the Art Maker: it returns to the previous screen, which is now drawn without its menu and with template text "MUSIC STORE ::GENRE::90'S", "MESSAGE OF THE DAY GOES HERE...", "PLAYSTATION.Store", "Gamertag". Confirm toggles between these two states forever; there is no help page, no layer list, no art categories.
  - Measured: log `shop_tattoo_screen > UNHANDLED patch_panel set_base_size > tattoo_select_screen > UNHANDLED tattoo_select_panel has_any_patches > shop_tattoo_screen (back)` repeating; face paint: `facepaint_select_screen > UNHANDLED facepaint_select_panel has_any_patches > shop_ink_screen (back)`.
  - Evidence: fa/sbs/nD_ours_shop_tattoo.jpg, fa/sbs/nD_ours_shop_makeup_facepaint.jpg (bottom row); fa/sbs/nD_orig_facepaint.jpg, nD_orig_facepaint_layers.jpg; original orig/nC/d63.jpg..d69.jpg; ours ours/nD_sB/st/*.jpg, ours/nD_sD/st/*.jpg.
  - Reproduce: original: Rock Shop > Ink & Scissors > Face Paint, a, a, b. Ours: `tools/nd_run.sh nD_sB -- $SHOP down w2 confirm w5 s1 down w2 confirm w5 s2 confirm w5 s3 confirm w5 s4 confirm w5 s5` ($SHOP = $HUB + `down w2.5 down w2.5 down w2.5 confirm w8`).

- **A3-102 | "PLAYSTATION.Store" label and other template strings visible in the shop** | ROCK SHOP: MY CLOSET screens, SELECT ART, tattoo / ink menus after Back | major
  - Original: no such text anywhere (Xbox 360 build); the top-right corner holds only the rocker tag (name, money, instrument icon).
  - Ours: a grey pill "PLAYSTATION.Store" is drawn at x~840-930, y~80-100 on every MY CLOSET screen and on SELECT ART; the strings "MUSIC STORE", "::GENRE::90'S", "MESSAGE OF THE DAY GOES HERE...", "Gamertag", "SORTING: SORTING METHOD" appear behind the top ornament (see the item above and pass C's "strip of unrelated text").
  - Evidence: fa/sbs/nD_ours_shop_closet.jpg (every tile, top right), fa/sbs/nD_ours_shop_tattoo.jpg; ours ours/nD_sF/st/1.jpg, ours/nD_sB/st/4.jpg.
  - Reproduce: ours: Rock Shop > MY CLOSET.

- **A3-103 | MAKE-UP: same overlapped placeholder card; item popup shows an internal id** | ROCK SHOP > INK & SCISSORS > MAKE-UP | blocker
  - Original: MAKE-UP = EYES / LIPS, then item cards starting with "[none]" (pass C).
  - Ours: EYES / LIPS drawn over the template card ("22-Hole Glossy Leather Boots / Three Lines", "Purchased", template description). Confirm on EYES opens a popup "CHOOSE FINISH" whose only row reads "head_4_eyes_1" (internal id). No make-up names, prices or preview.
  - Measured: log `shop_makeup_screen > UNHANDLED shop_makeup_panel update > group_select_screen`.
  - Evidence: fa/sbs/nD_ours_shop_makeup_facepaint.jpg (top row); ours ours/nD_sC/st/1.jpg..5.jpg.
  - Reproduce: ours: `tools/nd_run.sh nD_sC -- $SHOP down w2 confirm w5 down w2 down w2 confirm w5 s1 confirm w5 s2 down w3 s3 confirm w4 s4`.

- **A3-104 | INSTRUMENTS: placeholder card text, no instrument list, purchase always refused** | ROCK SHOP > INSTRUMENTS > GUITAR / BASS | blocker
  - Original: (guitar pad) GUITAR / BASS, then a guitar-wall room with green neon; card with the instrument name on the yellow bar, price and description; up/down steps through the instruments. (Drum pad: INSTRUMENTS goes straight to a DRUMS card, see the reference item below.)
  - Ours: GUITAR / BASS menu is right (labels, 2 rows). The card under GUITAR and under BASS shows the layout template text - four lines "Fender(tm) Toronado / Lets Fit Four Lines / Please C'mon noW / What more?" on the yellow bar - with the teal "Purchased" stamp over a price fragment and the template description. Down does not change it. Confirm opens "You can't afford that yet..." every time. Subtitles "GUITARS" / "BASSES" are right.
  - Measured: log `shop_guitarbass_screen > shop_instrument_screen > UNHANDLED shop_instrument_panel update > shop_error_money_screen`.
  - Evidence: fa/sbs/nD_ours_shop_instruments.jpg; ours ours/nD_sE/st/1.jpg..9.jpg.
  - Reproduce: ours: `tools/nd_run.sh nD_sE -- $SHOP down w2 down w2 confirm w5 s1 confirm w5 s2 down w3 s3 confirm w4 s4`.

- **A3-105 | MY CLOSET: owned items are not listed; no ADD ART / CHOOSE COLOR / CHOOSE FINISH** | ROCK SHOP > MY CLOSET | blocker
  - Original: MY CLOSET = CLOTHING / ACCESSORIES / HAIR / INSTRUMENTS. CLOTHING > TORSO / LEGS / FEET > card of the worn item (e.g. "Stella Singlet", description, no price), helpbar BACK / CHANGE CAMERA ANGLE / ADD ART (yellow) / CHOOSE COLOR (green). INSTRUMENTS > GUITAR / BASS > guitar-wall room, card of the owned guitar, helpbar ADD ART / CHOOSE FINISH. CHOOSE FINISH opens a popup "CHOOSE FINISH" with a one-row list ("Paint"); a -> "CHOOSE MAIN COLOR" (5 swatches between arrowheads, white frame on the current one, left/right moves it, the guitar body recolours live: black -> white seen) -> a -> "CHOOSE DETAIL COLOR" -> a -> back on the card.
  - Ours: the 4-row MY CLOSET menu is right. CLOTHING shows TORSO / LEGS / FEET over the template card ("Sonic Superstate Spikes", "Purchased", template description); Confirm on TORSO only highlights the yellow bar. No owned item name, no colour or finish popups, helpbar BACK / SELECT only. The rocker's actual outfit (white tank top, jeans, slip-ons; a Boston shirt is in the save's owned list) never appears.
  - Measured: log `charcloset_screen > UNHANDLED charcloset_panel update > shop_clothing_closet_screen > UNHANDLED shop_clothing_closet_panel update`.
  - Evidence: fa/sbs/nD_ours_shop_closet.jpg; fa/sbs/nD_orig_closet.jpg, nD_orig_closet_instruments.jpg, nD_orig_finish_colors.jpg; original orig/nC/d72.jpg..d83.jpg; ours ours/nD_sF/st/1.jpg..8.jpg.
  - Reproduce: original: Rock Shop > My Closet > Instruments > Guitar, a, a, right, a, a. Ours: `tools/nd_run.sh nD_sF -- $SHOP down w2 down w2 down w2 confirm w5 s1 confirm w5 s2 confirm w5 s3`.

- **A3-106 | Reference (original only): drum player's INSTRUMENTS** | ROCK SHOP > INSTRUMENTS with a drum controller | reference for the fix
  - Original: with a drum pad the lobby slot is the drum slot (the same saved rocker can be picked); the rocker tag shows the drum icon; ROCK SHOP > INSTRUMENTS skips the GUITAR / BASS menu and opens the card directly: subtitle "DRUMS", room with green neon and a drum kit in front of the rocker, "Hobo Crate Kit", "$13", 4-line description, helpbar BACK / CHANGE CAMERA ANGLE / PURCHASE. At this career stage it is the only kit (14 Down presses did not change the card). PURCHASE opens "CHOOSE MAIN COLOR" (5 swatches; greys, white, cream seen) and the kit shells recolour live. Button glyphs in the helpbar are round (drum pad) instead of the guitar's bars.
  - Ours: not driven with a drum pad (the INSTRUMENTS card is a placeholder anyway, see above).
  - Evidence: fa/sbs/nD_orig_drums_shop.jpg; original orig/nC/d103.jpg..d106.jpg, orig/nD/cyc/dr_*.jpg.
  - Reproduce: original: restart with XE_PADSUBTYPE=8, Tour > band > rocker > hub > Rock Shop > Instruments.

### C. Character creator

- **A3-107 | CHANGE CAMERA ANGLE: the original cycles 4 cameras (reference for pass C's "does nothing" item)** | Rocker Maker, MODIFY FACE, MODIFY BODY | major (ours: no change, already reported; numbers here are the target)
  - Original: each press of the Back button cuts immediately to the next of 4 cameras and wraps (12 presses = 3 full cycles; frames 0/4/8/12, 1/5/9, 2/6/10, 3/7/11 match pairwise). Same 4 in the maker and in MODIFY BODY. Measured on a female rocker of medium height:
    1. default: 3/4 medium shot, rocker right of the panel, head box x~795-875, y~141-212, cut at the knees.
    2. side close-up: profile from the rocker's right, head x~858-950, y~172-252, cut at the hips, arched window behind.
    3. full body, front: head x~820-870, y~172-226, feet at y~606, the whole figure between the panel and the pink light string.
    4. full body, wide, from stage left: head x~810-855, y~162-212, feet at y~612, more of the room (amp, spare guitar on a stand) visible.
    The cameras keep drifting slowly (mean abs frame difference 4-20 over 1 s in the 3D area).
  - Ours: Select does nothing (pass C); the only view is close to camera 1 but tighter (head ~110 px tall against ~70 px).
  - Measured: tools/nd_sig.py (32x28 luminance signature of x 640-1280, y 40-600; same camera = mean abs diff 3-18, different cameras = 25-48).
  - Evidence: fa/sbs/nD_creator_cams_orig.jpg (presses 1-6), fa/sbs/nD_orig_body_cams.jpg; original orig/nC/d06.jpg, d1cam1.jpg..d1cam12.jpg, d3cam1.jpg..d3cam4.jpg.
  - Reproduce: original: Create New > FEMALE > maker, back button x12.

- **A3-108 | FEMALE rocker: face type and hair names (reference) - ours shows internal ids** | Rocker Maker (FEMALE) > MODIFY FACE | major
  - Original: the female MODIFY FACE panel has 3 rows + RETURN (FACE TYPE, EYE COLOR, HAIR; no FACIAL HAIR row). Values are shown under the label at all times. Face types, 13, in list order from the default: Vamp, Amazon, Belladonna, Sprite, Doe, Diva, Muse, Rascal, Rebel, Tomboy, Twee, Artsy, Runway (wraps). Hair styles, 38, in list order from the default: The Flapper, Little Pigtails, The Pixie, Lolita, Long and Wavy, The Betty, Anime Buns, Femover, The Jacqueline, Layered, The Joan, Feathered, Punked Out, T.W.A., Asymmetrical Bob, Bouffant, Contrast Fringe, Long Twists, Dreads, Dancing Queen, Dread Falls, Long Pigtails, The Natural, Trihawk, Chrome Dome, Hairajuku, Curtained, Long Hair, Angel Wings, Casual Hipster, Short Punk, Free Locks, Hippie Bangs, Long and Straight, Pageboy, Reverse Flip, Short Spikes, Side Ponytail (wraps). The eye-colour strip is drawn (3 swatches at x~400-540, y~285-325).
  - Ours: the female panel also has the 3 rows + RETURN (row set matches). No value is shown until a row is edited; in the edit state the values are internal ids: face "head_13", "head_1", "head_4"; hair "none", "lolita", "longwavy_resource". Editing does change the head / hair model. No eye-colour strip (pass C).
  - Measured: text read from value crops (1:1).
  - Evidence: fa/sbs/nD_female_facetypes_orig.jpg, fa/sbs/nD_female_hair_orig.jpg, fa/sbs/nD_female_face_orig.jpg, fa/sbs/nD_female_face_ours.jpg; original orig/nC/d20.jpg, d21.jpg, orig/nD/cyc/ft_*.jpg, fh_*.jpg; ours ours/nD_ff/st/FaceF.jpg..Hair2.jpg.
  - Reproduce: original: Create New > FEMALE > MODIFY FACE, a, down x14; b, down, down, a, down x46. Ours: `run nD_ff start w6 down confirm w4 confirm w6 confirm w4 confirm w6 confirm w4 confirm w6 down w2 confirm w6 sMakerF down down down confirm w5 sFaceF confirm w2 sFtE down w2 sFt1 ...`.

- **A3-109 | SKIN: 7 tones (reference for the missing swatch strip)** | MODIFY BODY > SKIN | major (strip missing in ours: pass C)
  - Original: 3 swatches 38x38 at x~395-530, y~435-475, the current one in the centre with a frame (white in the edit state); left/right steps through 7 tones and wraps; the body recolours live. Centre swatch RGB in order (pressing right): 208/179/161, 191/162/120, 180/145/120, 153/115/80, 143/87/61, 98/58/35, 70/52/30, then 208/179/161 again.
  - Ours: no strip; right/left in the edit state change nothing visible (ours/nD_fb/st/SkinE.jpg, SkinR.jpg).
  - Measured: mean RGB of x 452-478, y 447-468 in 13 consecutive grabs.
  - Evidence: fa/sbs/nD_skin_swatches_orig.jpg; original orig/nC/d40.jpg, orig/nD/cyc/sk_*.jpg.
  - Reproduce: original: MODIFY BODY > SKIN, a, right x12.

- **A3-110 | WEIGHT / HEIGHT sliders have 5 positions in the original, 7 in ours** | MODIFY BODY | minor
  - Original: knob centres at x = 337, 388, 438, 489, 539 (step 50.5 px = 25% of the travel): 5 positions, for WEIGHT and HEIGHT alike. A new rocker starts on one of these (seen 25% / 50%). (Pass C's "~19%, 6 positions" was an estimate; this is measured on every press.)
  - Ours: 6 presses from the right end reach the left end (7 positions, ~17% steps; knob centres 337 and 537 at the ends, so the travel is the same).
  - Measured: tools/nd_knob.py (columns where the knob rises above the track), original orig/nD/cyc/wl_*, wr_*, hl_*, hr_*, hl2_*; ours ours/nD_fb/st/WminHmid.jpg, WmaxHmid.jpg.
  - Evidence: files above.
  - Reproduce: MODIFY BODY > WEIGHT, a, left/right one press at a time.

- **A3-111 | Body widths: the MALE default is clearly too narrow, the FEMALE default is not (firms up pass C's item)** | MODIFY BODY, creator preview | major (male), none (female)
  - Original, female (random thin rocker, tank top), full-body front camera, unit = eye line to chin: weight minimum: shoulders 1.8, waist 1.7, upper arm 0.36 (px: unit 32, shoulders 59, waist 55, arm 11); weight maximum: shoulders 3.4, waist 2.7, upper arm 0.77 (px: unit 28, shoulders 97, waist 77, arm 22). So minimum -> maximum widens shoulders x1.85, waist x1.6, upper arm x2.1. Head (hair top to chin) as the unit: shoulders 1.04 (min) and 1.45 (max).
  - Ours, female (default blonde rocker, long-sleeved shirt), same unit: weight minimum: shoulders 2.9, waist 2.0, sleeve 0.7 (px: unit 40, 117, 82, 28); weight maximum: shoulders 5.0, sleeve 1.05 (px: unit 40, 202, 42). Head as the unit: shoulders 1.06 (min), 1.68 (max). So the female body is as wide as or wider than the original's (1.0-1.5x depending on the unit; different clothes and hair, +-15%), and its min -> max ratio (x1.74 shoulders) is close to the original's (x1.85).
  - Male (pass C's stills re-measured, unit = head height hair/scalp top to chin): original (bald random rocker, T-shirt): torso at chest 1.33 heads at minimum, 1.9 at maximum; upper arm 0.23 and 0.53. Ours (default blond rocker, tank top): torso 0.87 heads at minimum, 1.4 at maximum; upper arm 0.19 and 0.39. Ours / original: torso 0.65 (min) and 0.74 (max), upper arm 0.8 and 0.74. The male chest and waist in ours look pinched at every slider position; pass C's 0.55-0.63 was a little too pessimistic but the direction holds.
  - HEIGHT (original, female, weight maximum, wide full-body camera, head kept at the same place by the camera): minimum: head top y~158, feet y~618 (460 px = 6.4 heads of 72 px); maximum: the knee and belt lines sit ~20 px lower and the feet leave the frame below the helpbar (y>629): about +5% body length from minimum to maximum, the head size does not change. Ours: height minimum vs maximum changes the figure by a similar small amount (not measured to the pixel: the preview camera in ours is the tighter medium shot and cuts the legs).
  - Measured: widths read from 2.2x-3x enlarged crops of single steady frames out of 5-frame sets per state (poses rotate; +-10% per reading, so ratios +-15%); slider positions verified with tools/nd_knob.py.
  - Evidence: fa/sbs/nD_body_zoom_wmin.jpg (original min | - | ours min | ours max), fa/sbs/nD_body_zoom_wmax.jpg (original max | - | ours max), fa/sbs/nD_body_orig_wmin.jpg, nD_body_orig_wmax.jpg, nD_body_orig_hmin_hmax_wide.jpg, nD_body_orig_hmin_hmax_front.jpg, nD_body_ours_female.jpg (ours: Wmin/Hmid, Wmax/Hmid, Wmax/Hmin, Wmax/Hmax), nD_body_male_orig_vs_ours.jpg (original min, max | ours min, max); original orig/nD/wmin_*.jpg, wmax_*.jpg, hmin_*.jpg, hmax_*.jpg, hminw_*.jpg, hmaxw_*.jpg; ours ours/nD_fb/st/*.jpg.
  - Reproduce: original: Create New > FEMALE > MODIFY BODY, back x2 (front camera), WEIGHT a, left x1 ... (never press again at an end stop: see Not audited). Ours: `run nD_fb ...` (fa/ours/nD_fb/marks.txt).

### D. Band lobby with more players

- **A3-112 | A second controller shows "Join" on the bass slot, but its Confirm starts the tour for player 1** | Tour band lobby with a second pad (GD08_VIRTUAL_PAD=1430:4748:guitar) | major (ours only: original 2-pad Tour lobby not captured; a development pad was used, re-check with a real second pad)
  - Original: not captured. (In the 4-pad band reference each pad owns a slot; a slot's own pad opens its CHOOSE CHARACTER popup.)
  - Ours: after player 1 picked the rocker, the 4th slot (bass icon, x~1090) changes from "Connect Controller" to a green bar + "Join" for the second guitar pad - as expected. Pressing that pad's green button does not open CHOOSE CHARACTER for the second player: the lobby is left for the hub (as if player 1 had pressed Start), and its next presses walk on into CONTINUE TOUR > gig guide > CHOOSE DIFFICULTY, which lists only the first player ("Phil", GUITAR / BASS). The second player never joins the band.
  - Measured: log `Controller connected: Xbox 360 Guitar (virtual) (1430:4748, Xbox 360 guitar, player 1)`, then `matchmaking_screen > tour_hub_screen > tour_world_event_screen > tour_world_seldiff_screen` on the virtual pad's three presses.
  - Evidence: fa/sbs/nD_ours_lobby_virtualpad.jpg (tile 2: Join on slot 4; tiles 3-7: what its presses did); ours ours/nD_vp/st/*.jpg; fa/logs/oursx_nD_vp.log.
  - Reproduce: `SAVEFROM=nD_gig tools/nd_run.sh nD_vp GD08_VIRTUAL_PAD=1430:4748:guitar -- start w6 down confirm w4 confirm w6 confirm w8 sLobby confirm w4 confirm w5 sPicked ja w4 sV1 ja w4 sV2 ja w4 sV3`.

### E. Tour gig, results, and the tour beyond the first gig (ours)

- **A3-113 | Results card: the award line is missing** | song results (tour and elsewhere) | minor
  - Original: under the streak line the player card shows a fourth line in the small serif font (white, centred under the card, x~292-370, y~434-455 for the short one): "Flawless" for Eye of the Tiger (100%, 800 note streak) and "Solo Legend" for My Own Worst Enemy (100%, 554 note streak).
  - Ours: same runs (Expert, 100%, same streaks): the card ends after "<n> NOTE STREAK"; no award line in either song.
  - Measured: side-by-side at half scale; everything else on the card aligns within 2 px (name, icon, EXPERT, 100%, streak, the three empty instrument icons, FINISH SET).
  - Evidence: fa/sbs/nD_results.jpg (left original, right ours); original xref/round5/tour/25_results_now.png, orig/nD/ap/a_g4.jpg; ours ours/nD_gig/st/Res2.jpg, ours/nD_t2/st/W9.jpg.
  - Reproduce: ours: `GD08_AUTOPLAY=1`, hub > CONTINUE TOUR > Eye of the Tiger > GUITAR > EXPERT (run nD_gig in tools/nd_chain2.sh; nD_t2 in tools/nd_chain3.sh).

- **A3-114 | Full-length Expert autoplay gig: the score differs by 1 point between two runs of ours** | tour gig, Eye of the Tiger, Expert guitar | minor
  - Original: 107,118, 5 stars, 100%, 800 note streak (first gig, fresh band): "You earned $25", "You gained 98 fans", "A city shirt is now in your closet!", "New gigs available: 2".
  - Ours: fresh band, headless walk (rb_tour_first_gig at full length): 107,118, 5 stars, $25, 98 fans, the city-shirt line, 2 new gigs - identical. The same song replayed in the real-window run (band that already had a 2-star result): 107,119, 5 stars, 100%, 800 note streak, "$25", "70 fans" (replay), no shirt line. So every-note-hit runs of ours can land on 107,118 or 107,119.
  - Measured: read from the results / GIG COMPLETED stills and from the saves (rb_profile.json "scores": 107118 and 107119).
  - Evidence: fa/sbs/nD_results.jpg, fa/sbs/nD_gigdone.jpg, fa/sbs/nD_ours_gig_full.jpg, fa/sbs/nD_ours_firstgig_full_done.jpg; ours ours/nDw_rb_tour_first_gig/title_tour_26_complete.jpg, ours/nD_gig/st/GigDone.jpg; saves fa/save/nDw_rb_tour_first_gig, fa/save/nD_gig.
  - Reproduce: `tools/nd_w.sh rb_tour_first_gig 540` (no GD08_TOUR_SHORT) and run nD_gig (tools/nd_chain2.sh).

- **A3-115 | VIEW SETLIST does nothing** | gig guide | major
  - Original: (pass C) yellow swings the map camera so the whole BOSTON sign shows and opens a purple-framed panel with the set's songs at x~800-1130; helpbar BACK / CHOOSE SETLIST.
  - Ours: the helpbar offers VIEW SETLIST (yellow); pressing yellow on "Make a Setlist" changes nothing in 4 s (same list, same camera); no log line.
  - Evidence: fa/sbs/nD_ours_makesetlist.jpg (row 2, tile 1); ours ours/nD_t1/st/G5.jpg, View.jpg.
  - Reproduce: ours: `SAVEFROM=nD_gig tools/nd_run.sh nD_t1 GD08_AUTOPLAY=1 GD08_END_AT=30000 -- $HUB confirm w7 sGuide down w2 down w2 down w2 down w2 down w2 sG5 yellow w4 sView`.

- **A3-116 | Make a Setlist: no song chooser, and the gig then hangs on an empty stage** | gig guide > Make a Setlist | blocker
  - Original: (pass C) Confirm opens SELECT SONG over the map with a left column "1. (Choosing...) / 2. -", the chosen songs fill it, helpbar CANCEL SETLIST / UNDO SELECTION / ...; the set starts after the last pick.
  - Ours: Confirm on "Make a Setlist" goes straight to CHOOSE DIFFICULTY with the header "MAKE A SETLIST / 2 SONG SET" (no song was chosen), then GUITAR / EXPERT, loading, and then the venue is shown with no band, no track, no HUD and nothing happening for at least 100 s (run ended there); the camera sits on one static shot of the empty club.
  - Measured: log `tour_world_event_screen > tour_world_seldiff_screen > loading_screen ... > game_screen` with no further screen; 9 stills over 100 s identical.
  - Evidence: fa/sbs/nD_ours_makesetlist.jpg (rows 2-4); ours ours/nD_t1/st/Mk1.jpg..Mk6.jpg, Load.jpg, A.jpg..F.jpg; fa/logs/oursx_nD_t1.log.
  - Reproduce: ours: nD_t1 run above, then `back w4 confirm w6 confirm w6 down down w1 confirm w5 down w1 confirm w5 confirm w6 confirm w6 confirm w15`.

- **A3-117 | Gig guide opens with the first row focused; the original focuses the newest row** | hub > CONTINUE TOUR | minor
  - Original: entering the guide after the first gig puts the focus on the last row, "Make a Setlist" (the list is scrolled so that Pretend We're Dead is the first visible row).
  - Ours: the focus is on the first row (Eye of the Tiger), list unscrolled.
  - Evidence: original orig/nC/d90.jpg; ours ours/nD_t1/st/Guide.jpg (fa/sbs/nD_ours_makesetlist.jpg tile 1).
  - Reproduce: hub > CONTINUE TOUR in a band with one 5-star gig.

- **A3-118 | Venue list (CHOOSE VENUE): venue names, NEW tag, padlock and requirement lines are not drawn** | hub > CONTINUE TOUR once a second venue is unlocked | major
  - Original: panel "CHOOSE VENUE" (title x~250-640, y~70-110) with one row per venue, right-aligned at x~590: "CHARLES PUB" (white on the yellow focus bar, y~145-190), "THE ESTABLISHMENT" followed by a small yellow italic "NEW" tag (x~590-635), "HANCOCK THEATER" in dark grey with a round padlock icon at x~612-640. Lower part of the panel: for the focused venue "<n> new gigs" (lilac, only when it has unseen gigs: "4 new gigs" on The Establishment, nothing on Charles Pub) and "<stars>/<max>" with a star badge ("10/40", "0/75"); for a locked venue instead "TO PLAY HERE YOU NEED:" and two red lines with star icons ("90 more", "20 more in Boston"). The map camera flies to the focused venue's marker (the marker building is lit yellow / pink). Bottom bar: band name, star total 10, fans 196. Helpbar RETURN TO PRACTICE SPACE / CHOOSE VENUE.
  - Ours: the panel, title, focus bar, "10/40" + star badge, bottom bar and helpbar are there, but all three rows are blank (no venue names at all, no NEW tag, no padlock). On the locked third row the header "TO PLAY HERE YOU NEED:" appears with no requirement lines under it. "2 new gigs" is shown on the first row (Charles Pub), where the original shows none.
  - Measured: 1:1 crops of x 230-870, y 20-440; log `UNHANDLED requirements.lst animate_elements`.
  - Evidence: fa/sbs/nD_choose_venue_pair.jpg (top original, bottom ours), fa/sbs/nD_orig_choose_venue.jpg, fa/sbs/nD_ours_t3_venue_locked.jpg; original orig/nD/ap/a_g7.jpg, a_g8.jpg, a_g9.jpg; ours ours/nD_t2/st/P1.jpg, ours/nD_t3/st/Guide.jpg, Row.jpg; fa/logs/oursx_nD_t3.log.
  - Reproduce: original: play a second 5-star gig, CONTINUE. Ours: `SAVEFROM=nD_t2 tools/nd_run.sh x -- $HUB confirm w7 sGuide down w1.5 down w1.5 sRow` (save fa/save/nD_t2).

- **A3-119 | A locked venue can be opened** | CHOOSE VENUE, third (locked) row, Confirm | major (original's reaction to Confirm on a locked row not captured)
  - Original: HANCOCK THEATER is greyed with a padlock and lists what is missing (see above); whether Confirm does anything on it was not pressed.
  - Ours: Confirm on the locked row opens its gig guide "HANCOCK THEATER / 1 TREMONT ST. BOSTON / CHOOSE SETLIST" with every row greyed (Mystery Setlist 4 Song Set, Make a Setlist 4 Song Set, a third greyed row, "Alternative Marathon" 5 Song Set); further Confirms do nothing; helpbar LEAVE VENUE / VIEW SETLIST / CHOOSE SETLIST.
  - Evidence: fa/sbs/nD_ours_t3_venue_locked.jpg; ours ours/nD_t3/st/Load.jpg .. P2.jpg; log `tour_world_venue_screen > tour_world_event_screen`.
  - Reproduce: ours: as the item above, then `confirm`.

- **A3-120 | New-venue offer page is skipped** | after GIG COMPLETED when a venue unlocks | major
  - Original: RETURN TO GIG GUIDE on the GIG COMPLETED page (the one that says "New venues unlocked: 1") first shows a full-screen page over a photo-style picture of a bar door with a round "BAR" sign: headline "Congratulations!" (blackletter, white, x~235-750, y~232-303; body text left-aligned at x~235 from y~320, tagline at y~600), two short paragraphs saying the booker of The Establishment invites the band, a tagline line in capitals "BIGGER VENUES = MORE FANS!", helpbar CONTINUE. CONTINUE then opens CHOOSE VENUE.
  - Ours: GIG COMPLETED > Confirm goes straight to CHOOSE VENUE; no offer page.
  - Measured: ours log `tour_world_complete_screen > meta_loading_continue_screen > meta_loading_screen > autosave_wait_screen > tour_world_venue_screen`.
  - Evidence: fa/sbs/nD_orig_gig2_done_offer.jpg (left: GIG COMPLETED, right: the offer page), fa/sbs/nD_ours_t2_gig2.jpg (last tiles), fa/sbs/nD_ours_t2_done_venue.jpg; original orig/nD/ap/a_g5.jpg, a_g6.jpg; ours ours/nD_t2/st/Done.jpg, P1.jpg.
  - Reproduce: original (autoplay patch on, no modifiers): hub > CONTINUE TOUR > My Own Worst Enemy > EXPERT, FINISH SET, RETURN TO GIG GUIDE. Ours: run nD_t2 (tools/nd_chain3.sh).

- **A3-121 | Second gig: "New gigs available" says 5, the original says 4** | GIG COMPLETED, second 5-star gig at Charles Pub (My Own Worst Enemy, Expert, 100%) | minor
  - Original: 95,726, 5 stars; "You earned $25", "You gained 98 fans", "New gigs available: 4", "New venues unlocked: 1"; afterwards the bar shows 10 stars and 196 fans.
  - Ours, clean comparison (fresh band from the full-length walk: first gig 107,118 / 98 fans, then this song): 95,727, 5 stars; "You earned $25", "You gained 98 fans", "New gigs available: 5", "New venues unlocked: 1"; afterwards 10 stars and 196 fans. Money, fans, stars and the venue unlock match; the gig count is one higher (the extra one is the NEW tag on The Establishment's Simple Mystery Setlist, see the next item).
  - Note: on the band that had first played the short 2-star gig and then replayed it, the same song paid "130 fans" (total 256): fan gains depend on the band's history, so only the fresh-band run is comparable. The original's replay behaviour was not captured.
  - Score: 95,727 in this run, 95,726 in the other run of ours and in the original (same 1-point run-to-run variation as in the Eye of the Tiger item).
  - Evidence: fa/sbs/nD_gig2_done_pair.jpg (left original, right ours), fa/sbs/nD_orig_gig2_done_offer.jpg, fa/sbs/nD_ours_t2_done_venue.jpg; original orig/nD/ap/a_g5.jpg; ours ours/nD_v2/st/Done.jpg, ours/nD_t2/st/Done.jpg; saves fa/save/nD_v2 (fans 196, money 50), fa/save/nD_t2 (fans 256).
  - Reproduce: ours: `SAVEFROM=nDw_rb_tour_first_gig tools/nd_run.sh nD_v2 GD08_AUTOPLAY=1 -- $HUB confirm w7 down w1.5 confirm w6 confirm w5 down down w1 confirm ...` after `tools/nd_w.sh rb_tour_first_gig 540`.

- **A3-122 | Second venue's gig guide: one extra NEW tag (so "5 new gigs" instead of 4); VIEW SETLIST on the locked showcase shows nothing** | CHOOSE VENUE > The Establishment | minor (tag/count), major (view panel, same cause as the VIEW SETLIST item)
  - Original: THE ESTABLISHMENT / 625 MASSACHUSETTS AVE. CAMBRIDGE / CHOOSE SETLIST: Hungry Like the Wolf (NEW), Drain You (NEW), PDA (NEW), "Battle of the Vans" (greyed, 3 Song Set), "Simple Mystery Setlist" (3 Song Set, no NEW tag), "Make a Setlist" (NEW, 3 Song Set), and a greyed last row (a showcase event). Venue row: "4 new gigs", "0/75". Helpbar LEAVE VENUE / VIEW SETLIST / CHOOSE SETLIST. Yellow on the greyed last row: the camera swings to the full BOSTON sign and a purple-framed panel (x~1025-1110 wide column at the left of the map, title in lilac blackletter, 2 lines) shows the event name, "TO PLAY, YOU NEED" and a red line with a star icon ("2 more in Boston"); helpbar BACK.
  - Ours: same header, address and the same seven rows in the same order, same greyed rows; but "Simple Mystery Setlist" also carries a NEW tag, and the venue row says "5 new gigs" (GIG COMPLETED said "New gigs available: 5" against the original's 4). Yellow on the last row changes nothing.
  - Evidence: fa/sbs/nD_orig_establishment.jpg, fa/sbs/nD_ours_u1_venue2.jpg (tiles 4-7); original orig/nD/ap/a_g10.jpg..a_g13.jpg; ours ours/nD_u1/st/Est.jpg, E1.jpg..E6.jpg, View.jpg.
  - Reproduce: ours: `SAVEFROM=nD_t2 tools/nd_run.sh nD_u1 ... -- $HUB confirm w7 sVenue down w2.5 sV1 confirm w7 sEst down w2 (x6) yellow w4 sView` (tools/nd_chain4.sh).

### F. Port test tooling met on the way

- **A3-123 | Tour / career walks cannot start (stale main-menu path)** | walktest | major (blocks automated evidence for the tour beyond the first gig)
  - Ours: `--walktest rb_tour_rules`, `rb_career`, `rb_bwt_diy` fail within 60 s: "timed out waiting for main_solomode_screen (on main_quickplay_screen)" / "main_multimode_screen (on main_tour_screen)" - the same start failure pass C saw for rb_shop_items. `rb_tour_probe` passes but only reaches the creator's gender screen. The names rb_tour_unlocked, rb_tour_solo_events, rb_bwt_buzz, rb_hometowns, rb_gig_cash, rb_band_member_on_stage are check names inside other walks, not walks ("unknown walk test").
  - Evidence: fa/logs/nCw_rb_tour_rules.log, nCw_rb_career.log, nCw_rb_bwt_diy.log, nCw_rb_tour_probe.log, fa/logs/nd_chain2.out.
  - Reproduce: `tools/nc_w.sh rb_tour_rules 240 GD08_TOUR_SHORT=1`.

# Supporting sections from each pass (captures, timing tables, sounds, matches, not audited)

### Boot, title, attract, main menu - Matches (verified equal)

- Intro cinematic content and length (94.5 s vs 97.8 s file length incl. fades); title screen art (full-frame MAD 4.4, logo region 16/16/16 vs 16/16/17); title idle time before the first video (32 s vs 30 s).
- Main menu and the QUICKPLAY / TOUR / TRAINING / OPTIONS / EXTRAS submenus: rows, order, highlight bar, header bar, griffin art, helpbar (fa/sbs/menus1.jpg). Port additions (GAMEPADS pill, ENHANCED OPTIONS row) are intentional.

### Boot, title, attract, main menu - Not audited: why

- Original audio of any kind (no capture path from the emulator).
- Logo card fade durations to the frame (4 fps capture only).

### Menus and flows - Menu motion / timing (30 fps both sides; original = ~/gd-scratch/gd08/xref/round5/motion, ours = fa/ours/nA_mot, nA_hold, nA_end)

Durations are the length of the picture-change burst in the area x 0..1280, y 60..640 (helper fa/nA/act.py, threshold 4). The time from the key press to the first changed frame could not be compared: the tool's key clock for ours has an unknown per-run offset (1.3 to 1.9 s) against the frame clock, so only durations and cadences are given for ours.

| transition | original | ours | verdict |
|---|---|---|---|
| title -> main | one cut 2.3 s after Start | one cut (first_time_autoload then main) | same shape; delay not comparable |
| main -> Options submenu | 720 ms (78..797 ms after press): logo and tiger slide out left, title bar and rows slide in, griffin flies in last | 700 ms; same order | match |
| Options submenu -> main | 400 ms | 570 ms; same order, tiger arrives one 100 ms step later | match within 0.2 s |
| main -> Quickplay submenu | 480 ms | 730 ms | ours 0.25 s longer (minor, not itemised) |
| Quickplay submenu -> song list | 990 ms, yellow flash, black | 1430 ms, red only | see item |
| song list hold Down | first step, 1000 ms pause, then a step every 83 ms | a step every 65..100 ms from the first frame | see item |
| difficulty -> loading | cut to the loading screen, 6.6 s (emulator) | cut, 3.4 s | not comparable (emulator loads slower) |
| pause open | background and PAUSED at +200 ms, rows slide up from the bottom and settle by +610 ms | +190 ms, settled by +500..600 ms | match |
| pause close (RESUME) | back in game between +310 and +600 ms | back in game by +310 ms | match within sampling |
| song end -> results | 6 s venue + 4 s win shots, cut | 3.5 s venue + 6 s flat green + 0.5 s black | see item |

Evidence strips: fa/sbs/nA_motion_main_sub_back_orig_ours.jpg (rows: original in, ours in, original back, ours back), nA_motion_pause_open_close_orig_ours.jpg, nA_motion_sub_to_list_orig_top_ours_bottom.jpg, nA_motion_song_end_results_orig_top_ours_bottom.jpg.

### Menus and flows - Sounds (ours only; GD08_SFXLOG=1). The original's audio could not be captured from the emulator, so none of this is compared.

- Every menu, list, dialog and the pause menu: move = `button_toggle`, confirm = `button_select`, back = `button_back`. Counts over all my runs: toggle 315, select 213, back 44, error 3.
- `button_error`: only seen for Back on the "A remote player is not ready to continue." dialog (Tug of War lobby). Not played for Up at the top / Down at the bottom of a list (nothing is played there, except in the pause menu where a move sound is sometimes played on a press that does not move).
- Ambience: `shell_crowd.cue` on title, main menu and on return to them; `shell_crowd_muffled.cue` on entering the song list and the practice section screens; `bwt_practice_amb.cue` on entering a band / versus lobby; `music_intro.cue` when a tutorial starts; `track_end.cue` at song end.
- No sound-log line at all for: CHANGE SORTING, Yellow (NEXT CATEGORY), checkbox toggles other than the generic select, slider knob moves, CONTINUE on the Calibration intro (dead), the song-list preview (no "preview" line exists in the log, so the preview start delay could not be read from ours' log).
- Oddities: two `button_select` per Confirm on the practice section screens and on lobby Join; `button_select` on the empty Character Data list.
- To check by ear on a console (cannot be done here): whether CHANGE SORTING, checkbox toggles and slider moves have their own sounds.

### Menus and flows - Matches (verified equal)

Bright-text bounding boxes compared with fa/nA/cmp.py (same crop both sides) agree within 1..3 px unless said otherwise.
- Main menu rows, order, focus bar and helpbar (BACK / CONFIRM); Back on main returns to the title in both.
- Options submenu rows; Gameplay Settings (LEFTY MODE checkbox, VOCAL OPTIONS); Audio/Video Settings; Audio Settings rows and slider geometry; Manage Data (CHARACTER DATA, BAND DATA, SAVE, LOAD).
- Needing Confirm before Left/Right on a setting row; lists do not wrap (original Training submenu and song list verified: no wrap; DRUM TRAINER greyed row is skipped).
- Training submenu rows; Extras submenu rows (compared by eye on stills, not measured).
- By eye on stills, not measured: Quickplay submenu (SOLO QUICKPLAY, BAND QUICKPLAY, TUG OF WAR, SCORE DUEL); Band Quickplay submenu (LOCAL QUICKPLAY, XBOX LIVE QUICKPLAY); Tug of War / Score Duel submenu (LOCAL MULTIPLAYER, PLAYER MATCH, RANKED MATCH).
- Song list layout: header, sort line, art card, info card with the difficulty dots, row height, scrollbar, helpbar texts and their alternation (HOLD FOR CATEGORY MENU / HOLD TO MAKE A SETLIST <-> NEXT CATEGORY / CHOOSE SONG); the six sorts and their order; "(Random Song)" card and text.
- Choose part (GUITAR / BASS) and CHOOSE DIFFICULTY (EASY, MEDIUM default, HARD, EXPERT; no wrap); loading screen layout (tip text, LOADING, animated guitarist bottom-left).
- Pause menu: icon + player name, PAUSED, RESUME / RESTART / LEFTY MODE checkbox / NEW SONG / QUIT, helpbar RETURN TO GAME / SELECT, the confirm dialog text and NO default for RESTART, NEW SONG and QUIT; open/close motion.
- Results and post-results menu layout (IoU 0.96); Song Failed layout; Practice SELECT SPEED layout.
- Band Quickplay lobby: room, "Join" + three "Connect Controller" slots with drum / mic / guitar icons, "PRESS START TO CONTINUE" bar, Start -> SELECT SONG, Back chain (list -> ready -> choose character -> join -> submenu), submenu focus kept.
- Credits movie content and order (collage, then photo strips); Modify Game row texts and check marks for NO FAIL MODE / BREAKNECK SPEED / SELECT VENUE SCREEN; modifier confirm dialog layout apart from the blank line itemised above.
- main -> submenu -> back motion, pause open/close motion (table above).

### Menus and flows - Not audited: why

- Drum Trainer: needs a drum controller in the emulator (restart with another pad type); greyed with a guitar in both. Not attempted (time).
- Tutorials and Calibration beyond their first screens in the original: emulator hangs there (known artifact); ours is blocked earlier anyway (items above).
- MIC SENSITIVITY / MIC VOLUME slider editing in the original: the emulator froze the moment Confirm was pressed on MIC SENSITIVITY (had to restart it), so slider step size and edit-state look of a slider are not compared.
- Band Data and the "Do what to this band?" dialog in ours: needs a save with a band; my fresh saves had none.
- "(PLAY ALL)" on a category header outside setlist mode and "focus stays on the same song after a sort change" in ours: original reference captured, ours not exercised (my script ran off the list). Picked-song re-pick in the original (whether a greyed row can be chosen again) not tested.
- Performance Mode / other LOCKED modifiers in the original: locked on the fresh profile.
- Xbox LIVE rows (XBOX LIVE QUICKPLAY, PLAYER MATCH, RANKED MATCH), Music Store beyond its dialog: no network in either.
- Tug of War / Score Duel beyond the lobby: needs a second controller.
- All original sounds and the preview-audio start delay: emulator audio not capturable; ours logs no preview line.
- Key-press-to-first-frame latency in ours: the capture tool's key clock is not aligned with its frame clock (table note).
- Credits text scroll to its end in the original (still running at 540 s) and the post-movie scroll in ours with the movie enabled (run ended at 280 s; the text was observed only with movies skipped).

### In-song gameplay, HUD, venue, camera, lighting - Captures made for this audit (all under ~/gd-scratch/gd08/fa)

| what | path | clock |
|---|---|---|
| original, guitar, Charles Pub (small_club_01), no Overdrive deploy, 15 fps (thinned to 5 fps outside key windows) | orig/nB_g_sc01/ (T0.txt) | song = rec - 10.04 (10.05..10.12 over the song) |
| original, guitar, Saville Row (big_club_08), Overdrive deployed at 48.75 and 105.55, 15 fps (thinned) | orig/nB_g_bc08/ (T0.txt, press.log, cuts.txt) | song = rec - 10.38 (10.37..10.40, no drift) |
| ours headless stills every 2.5 s, same venue, GD08_SHOTLOG/SFXLOG/SCORELOG | ours/nB_g_sc01/, ours/nB_g_bc08/, logs/ours_nB_g_sc01.log, logs/ours_nB_g_bc08.log | s_<song ms>.png |
| ours REAL-TIME window recording, big_club_08, deploys at 48.67 and 105.40, 15 fps (thinned) | ours/nB_x_bc08/, logs/oursx_nB_x_bc08.log | song = rec - 6.55 |
| ours bass / drums / 4-player band / fail (headless stills) | ours/nB_bass, nB_drums, nB_band4, nB_fail + logs/ours_nB_*.log | s_<song ms>.png |
| original references reused | ../xref/play (bass_*, drums_*, fail_*; file-name times are 1.035 s too large, see its INDEX), ../band4/b4 (4 players; song = wall - 20.81) | |

Tools written: fa/tools/nb_sync.py (song clock from autoplay hit flashes), nb_cuts.py (cut detector outside the HUD), nb_light.py (non-HUD colour statistics at matched times), nb_m.py / nb_sheet.py / nb_pair.py (sheets), nb_od.py / nb_od2.py (Overdrive look detector), nb_pick.py, nb_tl.py.

### In-song gameplay, HUD, venue, camera, lighting - Venue name mapping (original SELECT VENUE screen -> our GD08_VENUE id)

The list is NOT 8 entries: it scrolls. It holds the small clubs first, then the big clubs, in id order (names from the disc's own venue name table, confirmed by look for the two venues played):

| original name | our id | | original name | our id |
|---|---|---|---|---|
| Charles Pub | small_club_01 (played, same pub: dartboard, posters, wood) | | Ramp Arts | big_club_01 |
| The Wall | small_club_02 | | Orion Lounge | big_club_02 |
| Heebie Jeebie's | small_club_03 | | The Salt House | big_club_03 |
| El Ocho | small_club_04 (seen: skull mural) | | The Quarter Hole | big_club_04 |
| Jimmy Astros | small_club_05 | | The Snake Pit | big_club_05 |
| De Magische Tuin | small_club_06 | | The Establishment | big_club_06 |
| The Rails | small_club_07 | | Gas Works Tavern | big_club_07 |
| The Underground | small_club_08 | | Saville Row | big_club_08 (played: brick hall, light-bulb sign, big windows; 23 x Down from Charles Pub) |
| Bibliotheque Morte .. Catedral 22 | small_club_09 .. 16 | | Roche De Planete .. The Bison Room | big_club_09 .. 17 |

(Entries after Saville Row were not scrolled to; whether theatres/arenas follow was not checked.)

Emulator note for whoever captures next (not a game bug): in this Xenia build only the FIRST song after boot plays. A second song in the same session (new song, restart from pause, any venue) loads the venue and then hangs with only the crowd meter on screen and no track (seen 3 times: The Wall, The Wall restarted, El Ocho; sheet sbs/nB_o_sc02_over.jpg). One Xenia restart per song is needed.

### In-song gameplay, HUD, venue, camera, lighting - Matches (verified equal)

- Track geometry (guitar, 1 player): rail x at y 420/460/500/540/700: original 478-802, 463-817, 446-834, 430-849, 368-912; ours 477-802, 461-818, 446-833, 430-849, 367-912 (median of 17 frames each).
- Gem positions, sizes and colours at matched song times (12.5, 20, 30, 47.5 s), HOPO-less red/blue gems at 5 depths, strikeline buttons, multiplier ring 2x/4x, Overdrive bar fill: sbs/nB_track_gems_sc01.jpg. Scroll speed follows from equal gem positions at equal times.
- Static HUD: score box, stars row, crowd meter, multiplier, Overdrive bar positions and colours (region means within 2..10 levels): sbs/nB_hud_median_orig_ours.jpg.
- Score at matched times, guitar: 10 s 100/100; 20 s 4,750/4,750; 22.5 s 6,150/6,150; 30 s 10,850/10,850; 60 s 29,106/29,106; 100 s 48,250/48,150 (one gem, frame timing); 140 s 57,370/57,373; final 63,389/63,390. Star ring progress equal at 20/60/100/140 s (sbs/nB_star5.jpg).
- Bass: final 78,385 vs 78,386 (506/506), 9,158/9,158 at 29 s, blue swirl groove track and 6x badge present (sbs/nB_bass_orig_top_ours_bottom.jpg).
- Hit flash: visible 0.20 s (median, 59 isolated gems, 15 fps) on both; peak lane brightness +159 vs +153.
- Camera cuts: small_club_01 94 of 96 of our cuts have an original cut within 0.2 s (mean +0.03 s, sd 0.05); big_club_08 93 of 96 (mean +0.03 s). Shot subjects agree at the sampled times (bass close-up 10 s, drummer+guitarist 30 s, wide crowd 37.5 s).
- Overdrive deploy look: full-track yellow flash ~0.35 s, gold lane lines, gold filigree pattern fading in 0.75..1.4 s after the press, 8x badge, starburst behind the crowd-meter icon (sbs/nB_o_bc08_deploy.jpg vs sbs/nB_u_bc08_deploy.jpg). Award flash timing (see item above for the sound).
- Strobes: fast strobe 32.5..35.3 s and 2-frame white flashes every 0.4..0.8 s in 112..126 s exist on both sides (57 vs 68 brightness spikes over the song; 30 vs 37 in 105..135 s).
- Intro length: 3.3..3.4 s in both original runs; ours 3.38 s with a 100-frame intro shot (5.04 s when it draws a 150-frame shot; not enough original samples to call that a difference). HUD entrance and label timing as in the intro item.
- 4-player layout: track rail edges at y 690: 420/425, 829, 853/859 on both; at y 560: 391/395/402, 877/883/887 on both; vocal now-bar at x 309..313 on both; score box and band meter in the same place (sbs/nB_band4_orig_top_ours_bottom.jpg).
- Fail timeline up to the fail (meter colours, red track): see the fail item.

### In-song gameplay, HUD, venue, camera, lighting - Not audited: why

- Drums in detail (track, fills, kick bar timing, score at matched times): the existing drum reference's time labels do not line up with the chart (score at "14 s" equals ours at ~17.9 s), and a fresh drum run needs another emulator restart plus setup; only the final totals were compared.
- Second 3D small club (The Wall, El Ocho): the emulator hangs on any second song per boot (see emulator note); one extra boot was spent on big_club_08 instead.
- Music-video venue against ours: not re-captured (the venue screen only offers clubs); existing round-5 references were not re-compared for lack of time.
- Vocals (pitch tube colours while singing, lyric colour states, tambourine sections, vocal Overdrive): the original cannot sing in Xenia (no pitch input), so its vocal HUD is always in the "not singing / failing" state, and ours autoplays; only positions were compared. Lyric text itself was not compared.
- Band-specific scoring (unison bonus, band multiplier, saving a failed player): the original's autoplay never deploys while our autoplay band members do, so scores diverge from ~25 s (26,489 vs 26,706 at 25 s; 65,065 vs 80,214 at 45 s) and nothing can be matched.
- Band members (who appears, proportions, strum/drum/lip sync, hair/cloth), crowd density and animation states, depth of field and camera shake: characters are random per play on both sides and skin is garbage in Xenia; no like-for-like close-up pair was obtained in the time available. Not measured.
- Big_club_08 crowd colour specifically: no pair of the same crowd framing at the same time was obtained; only the whole-frame numbers in the first item.
- Overdrive "ready" pulse of the meter (original glows wide at 37.5 s where our still is dim, both glow at 42.5 s; sbs/nB_od_meter.jpg): only stills every 2.5 s for that venue, phase unknown.
- Streak messages, solo sections, big rock ending, bass-groove transitions, miss feedback / track shake, pause-resume countdown, whammy wobble, sustain-tail details: not reached.
- All audio (mix, crowd reactions, fades): cannot be captured from the original. Our logs showed nothing abnormal (0 audio underruns in every run; crowd loops change with the meter).

### In-song gameplay - Captures made (all under ~/gd-scratch/gd08/fa; each folder has a T0.txt with its clock)

| what | path | clock |
|---|---|---|
| original, guitar, Today (solo 134.06..162.93), autoplay, Overdrive deployed once (press at rec 76.01 = song 64.85) | orig/b2_today | song = rec - 11.155 (from song 25 s on; the first 20 s run 1.5 s ahead, emulator hiccup) |
| original, guitar, Pretend We're Dead (big rock ending 228.32..235.64), autoplay, no deploy | orig/b2_pwd | song = rec - 10.26 |
| original, drums, We Got the Beat, autoplay | orig/b2_drums | song = rec - 10.2 (+-0.3, set from scores) |
| original, guitar, We Got the Beat, NO autoplay, no input, No Fail on; paused at rec 122.0, resumed at rec 128.4 | orig/b2_noinput | track on screen from rec 10.93 |
| ours headless stills (s_<song ms>.jpg) + logs (shot, sfx, score) for the same songs | ours/b2_today, ours/b2_pwd, ours/b2_drums, logs/ours_b2_*.log | song ms |
| ours real-time window recordings | ours/b2x_today (deploy at 64.85), ours/b2x_noinput (--no-fail, no input) | today: song = rec - 4.61; no input: track on screen from rec 5.52 |
| ours in the four music-video venues at the reference frames' song times | ours/b2_video_01..04, b2/video_0N_times.txt | reference = ../xref/round5/video_0N_run1 |
| ours 4 players (guitar, bass, drums, vocals) | ours/b2_band4 | reference = ../band4/b4, song = wall - 20.81 |

Recordings are thinned (15 fps in the key windows, about 2..5 fps elsewhere). Our stills were converted to JPEG, so nb_m.py (which reads s_<ms>.png) needs the runs redone to rebuild the sheets; the sheets themselves are kept in sbs/nB2_*.jpg.
Tools written: tools/nb2_go.sh (boot -> sign in -> modifiers -> song, with a check montage), nb2_boot.sh, nb2_survey.py (solos / big rock endings / fills per song from the chart files), nb2_sync.py (nb_sync with SONG=<id>), nb2_pairf.py (pairs from two recordings), nb2_strip.py (one region over time), nb2_meter2.py / nb2_meter3.py (crowd meter level and colour), nb2_crowd.py (crowd colour / motion / sharpness), nb2_vpair.py (video venues), nb2_stars*.py (star row; noisy, use the sheets), nb2_thin.py, nb2_chain.sh.

Emulator notes for the next capture (not game bugs):
- "Hello There" (guitar, autoplay patch on, Charles Pub) hung twice as the FIRST song after a boot: venue and crowd meter drawn, no track, forever (orig/b2_hang). Today, Pretend We're Dead and We Got the Beat played as the first song. So the hang is tied to the song (or to something in it), not only to "second song per boot".
- No unlocked song has both a guitar solo and a big rock ending (b2/survey.txt lists every disc song: solos, endings, drum fills); two songs were needed.
- The modifiers (No Fail, Select Venue Screen) are off again after every boot; nb2_go.sh sets them.
- With the drum pad the boot may show a "How to navigate using your Drum Controller" screen first (it did once of two boots), which shifts every scripted press; step by hand and grab.
- The original's results are followed by NEW SONG / REPLAY / EXIT; EXIT returns to the main menu.

### In-song gameplay - Corrections to the first pass (nB_gameplay.md)

- "Drums autoplay: the 34 gems under drum-fill sections are never scored" is NOT a bug. Our headless run quits right after its last requested screenshot (149.09 s in that run), which cut off the last 34 gems of the chart (149.21..154.24 s). Run to the end, ours scores 99,925 with 942/942 notes = the original's 99,925. Neither autoplay plays the fills, and gems under fill sections count on both sides.
- The same effect makes any "final score" of a headless run meaningless unless the last screenshot time is after the song's end.

### In-song gameplay - Matches (verified equal)

- Guitar score at matched times, Today (original / ours): 30 s 8,975 / 8,975; 40 s 13,104 / 13,108; 60 s 25,127 / 25,127; 64 s 27,527 / 27,527; after the deploy ours is 200 ahead throughout (66 s 29,327 / 29,527 ... 160 s 82,795 / 82,994; solo bonus applied at 163.0 s on both: 92,162 / 92,362 at 163.5 s); final 107,198 / 107,398. The 200 comes from the deploy landing about 0.1 s later in the original (press latency).
- Drum score at matched times, We Got the Beat (original / ours): 60 s 35,575 / 35,575; 80 s 49,675 / 49,675; 112 s 68,775 / 68,775; 134 s (after the drum solo bonus) 90,025 / 90,025; 140 s 92,725 / 92,825; final 99,925 / 99,925. Other sample times differ by 1..5 gems, inside the +-0.3 s clock uncertainty of the drum recording.
- Drum track look at matched times (20, 41, 47.5, 60.5, 73, 80, 100, 111.5, 113, 120, 130, 140.5, 147, 153 s): orange kick bars, four lanes, fill sections drawn as full-length coloured lanes on both, blue surface and percentage box in the drum solo on both (sbs/nB2_p_drums1.jpg, nB2_p_drums2.jpg).
- Solo box while the solo runs: position, size, font and values (see item above).
- Overdrive deploy: full-track yellow flash, yellow lane lines, gold pattern fading in, 8x badge, same timing to 0.1 s (sbs/nB2_p_deploy2.jpg). Phrase award flash present on both.
- Star count over the song (white stars) and ring progress at 20..160 s.
- Song end: last gems, cut to the win shot at 209.9 s on both (the leftover track/HUD of ours is already in nB).
- Failed state under No Fail: track surface red (mean R-G 56 on both over T 30..60), meter at the bottom, bottom marker blinking with a 0.67 s period on both, gems keep scrolling, song continues.
- Streak messages: none exist in the original in Solo Quickplay (the box region above the track was checked every second from 2 to 133 s in Today); none seen in ours.
- Pause: PAUSED menu with RESUME / RESTART / LEFTY MODE / NEW SONG / QUIT and the profile name; RESUME returns to the game about 0.6 s after the press with NO countdown and no rewind (gems move in the first frame back). Open/close timing vs ours was matched by the menu pass (nA).
- 4 players: track layout, labels, title card, score box, UNISON BONUS box position at matched times (sbs/nB2_p_band4a.jpg, nB2_p_band4b.jpg).
- video_02 leader digits (5 at -3.95 s, 3 at -1.95 s) and the leader card colours of video_01/04 at -4.3 s.

### In-song gameplay - Not audited: why

- Pause in ours started with `--song`: the scripted `start` key at a wall-clock time did nothing during the song, so no paused frame of ours was captured; only the original's side and the nA result are given.
- Big rock ending with a human player (lane hits lighting up, counter growth per hit, losing the bonus by missing the last chord) and on drums/bass: autoplay plays nothing in the lanes; one boot only.
- HOPO gem look: the charts do not mark them and no clear original/ours pair of a HOPO gem was isolated; the gems in the fast solo passage look alike at the sheet's scale (sbs/nB2_p_hopo.jpg).
- Overdrive "ready" pulse of the bar and crowd hands at Overdrive: the bar is hidden behind hit flashes in most frames and crowd shots are random; no clean pair. Deploy itself matches.
- Band members per slot (gender, outfit, instrument model), body proportions in px, pose phase, instrument textures: characters are random per play on both sides (the original showed a different guitarist on each of five boots) and skin is noise in Xenia; no like-for-like close-up pair exists. Only the aggregate crowd numbers were taken.
- Crowd density by head count, spotlight beams, fog: far shots differ in framing every time; only the aggregate colour / motion / sharpness numbers were taken. Depth of field is covered only by the Laplacian numbers in the crowd item.
- Crowd and band animation while failing: not separable from random shots; the 1 s frame difference of the top band is equal (32.6 vs 32.1).
- Vocals (lyric colours, pitch tube states, phrase rating text, vocal Overdrive, tambourine markers): the original cannot sing in Xenia, so its vocal HUD is in the "not singing" state (grey past notes, red track outline) while ours autoplays (green sung notes, rating text). Only layout was comparable. Lyric text was not compared.
- Band scoring (band multiplier, saving a failed member): the original's autoplay never deploys, ours does, so scores diverge from ~25 s (26,489 vs 26,703 at 25 s; 35,728 vs 38,740 at 30 s).
- Track sizes for 2 and 3 players: reference sheets exist (../band4/b2v, b3) but ours was only run with 4 players in the time available.
- Drummer animation sync, whammy wobble, bass groove transitions: not reached.
- Second 3D venue with the new songs: all four boots used Charles Pub to keep the scripted navigation short.
- All audio: cannot be captured from the original.

### Tour, band and character creation, Rock Shop - Matches (verified equal or within noise)

- TOUR submenu (LOCAL TOUR / XBOX LIVE TOUR) and the zoom transition target; SELECT YOUR BAND panel, title, "(START A BAND) / Start a band and rock the world!", "<profile>'s Bands" header (profile name differs by design: Tester vs Player 1).
- Choose Band Owner dialog text and row ("0/24 <profile>").
- Lobby on a fresh band: 4 slots, "Join" bar + guitar icon, "Connect Controller" x3, banner with the band name on the wall, PRESS START TO CONTINUE bar (walk shot MAD 7.6 vs the reference).
- CHOOSE GENDER and ROCKER MAKER panels: position, fonts, labels (panel-area MAD 15-19, same mean colour 73/36/18 vs 70/36/19); HOMETOWN list starts at Boston and steps Boston > Chicago > Dublin (original full order: Boston, Chicago, Dublin, London, Los Angeles, Madrid, Montreal, New York, Paris, Rome, San Francisco, Seattle, Stockholm, Amsterdam, Austin, Berlin, wraps); ATTITUDE steps Metal > Goth (original cycle Rock, Punk, Metal, Goth). Back in the edit state restores the old value in both.
- MODIFY FACE / MODIFY BODY panel titles, row labels and RETURN position; WEIGHT does change the body in ours (thinner at the left end), HEIGHT knob moves.
- BAND NAME / HOMETOWN / ACCEPT / CANCEL panel; hub panel rows (START TOUR or CONTINUE TOUR, PLAY CHALLENGE, BATTLE OF THE BANDS, ROCK SHOP, BAND PROFILE, LEADERBOARDS), bottom bar (band name, difficulty letter, member icons, "<n> Career Score"); hub focus is remembered after returning from a sub-screen in both.
- Gig guide panel: CHARLES PUB / 243 BEACON ST. SOMERVILLE / CHOOSE SETLIST, four songs with artists, greyed "Simple Mystery Setlist / 2 Song Set", played row with stars and difficulty icon, bottom bar stars/fans, helpbar RETURN TO PRACTICE SPACE / VIEW SETLIST / CHOOSE SETLIST (panel mean 36/41/40 vs 35/39/39).
- CHOOSE DIFFICULTY header (song, artist), part panel (rocker name, GUITAR / BASS), EASY / MEDIUM / HARD / EXPERT with MEDIUM default.
- GIG COMPLETED page layout and lines, the first-song CONGRATULATIONS page (MAD 3.0), hub after the gig (CONTINUE TOUR).
- Tour gig intro name card now shows the rocker and profile names ("Phil / Player 1"): GAP-053 fixed.
- Leaderboards menu frame and position; "You can't afford that yet..." dialog text.
- Ours sounds on these screens: button_toggle on focus moves, button_select on confirm, button_back on back, bwt_practice_amb.cue in the practice space, rockshop_amb.cue in the shop, bwt_cityamb.cue / bwt_spaceamb.cue on the map; no failures logged.

### Tour, band and character creation, Rock Shop - Not audited: why

- Original MODIFY BODY height extremes, SKIN editing and the creator's camera angles: Xenia froze twice while a body slider was being edited (picture identical for >10 s, both times after repeated Right presses at the end of the slider); each freeze cost a restart. Weight min/max and height min were captured before the freeze.
- World map, other cities, venue list, transport/vehicle unlocks, opportunity/offer dialogs, encore and special-rule gigs: not reachable. The original band has one gig; more needs several played gigs, and the emulator only plays the first song after a boot (one restart per song, multi-song sets not possible). Ours was not explored beyond Boston either.
- A second original gig (loading, gig intro, results, GIG COMPLETED with the existing band): the round5 reference of the first gig was reused; not re-recorded.
- Ours full-length tour gig numbers ($25, 98 fans, 5 stars, "New gigs available: 2", NEW tags): only the short walk (GD08_TOUR_SHORT=1, 2 stars, $10, 56 fans) was run.
- Ours PLAY CHALLENGE, BATTLE OF THE BANDS, INK & SCISSORS, INSTRUMENTS, MY CLOSET: the two runs meant for them ended in a gig because of the hub Down+Confirm problem; no time for another run. The original references are listed in the items above.
- Original tour "EVENT FAILED" screen: not captured (ours shows INTRO|BAND ENTERS / EVENT FAILED / EYE OF THE TIGER / n% complete / RETRY / ABANDON GIG / PRACTICE and a "You will lose all unsaved progress..." YES/NO dialog; ours/nC_h5/st/Shop.jpg and Closet.jpg - the labels of that run are off because it went into a gig).
- Female rocker creator lists (hair, face types), eyebrows, face paint, drum/mic instruments and finishes, premade "session musicians" (they do not appear in the Tour lobby popup of the original; Quickplay only).
- On-stage look of the tour band against the original (instrument textures, shadows): no matched original frames in this pass beyond round5/tour/gig1.
- Original sounds: no audio capture path from Xenia.
- Band logo / band art editor (Logo box in BAND PROFILE): not opened in the original.

### Tour, Rock Shop departments, creator, leaderboards - Matches (verified equal or within noise)

- BATTLE OF THE BANDS (no modifiers case): dialog wording, CONTINUE, return to the hub with the row focused.
- LEADERBOARDS menu rows and order; SOLO > SELECT INSTRUMENT (GUITAR / BASS / DRUMS / VOCALS, GUITAR focused, same panel); the background changing from the practice-room close-up to the stage room after returning from the song list happens in the original too.
- ROCK SHOP menus' labels and row counts: INK & SCISSORS (HAIR SALON / TATTOOS / MAKE-UP / FACE PAINT), TATTOOS (CHEST / LEFT ARM / RIGHT ARM), INSTRUMENTS (GUITAR / BASS), MY CLOSET (CLOTHING / ACCESSORIES / HAIR / INSTRUMENTS); subtitles under ROCK SHOP ("INK & SCISSORS", "TATTOOS", "HAIR SALON", "MAKE-UP", "MY CLOSET", "INSTRUMENTS", "GUITARS", "BASSES", "CLOTHING"); per-department top ornaments.
- Female MODIFY FACE row set (FACE TYPE / EYE COLOR / HAIR / RETURN, no FACIAL HAIR).
- "Are you sure you want to abandon this character?" YES / NO (NO focused) on Back from the maker: same text, layout and default; NO returns to the maker (fa/sbs/nD_orig_abandon.jpg, fa/sbs/nD_ours_abandon.jpg). "You must name your character before it can be created." / CONTINUE on CREATE without a name.
- Slider travel (knob 337..539) and the female body's width range (see the body item).
- Tour gig numbers: My Own Worst Enemy, Expert guitar, all notes hit: 95,726, 5 stars, 100%, 554 note streak in both; mid-song score 2,983 (original, ~25 s) vs 2,982 (ours, same passage). Eye of the Tiger: 107,118 in the original and in ours' fresh-band walk, 5 stars, 100%, 800 note streak (ours varies by 1 point between runs, see item). "You earned $25" and "You gained 98 fans" for each of the first two 5-star songs at Charles Pub in both (fresh band; 196 fans after two); the first gig's city-shirt line and "New gigs available: 2" in both; "New venues unlocked: 1" after the second 5-star gig in both; star totals 5 and 10; venue star meters "10/40" (Charles Pub) and "0/75" (The Establishment); career score = sum of the song scores (202,845 in ours).
- GIG COMPLETED page layout: icons, line positions, hint "To become locally known, you need more stars in Boston.", RETURN TO GIG GUIDE (fa/sbs/nD_gigdone.jpg).
- Charles Pub gig guide after the first 5-star gig: six rows, NEW tags on Simple Mystery Setlist and Make a Setlist, 5 stars + difficulty icon on the played row. The Establishment gig guide: header, address, the seven rows and which are greyed.
- The created rocker plays in the tour gig: blond rocker in the white tank top with the black guitar on stage and in the intro name card ("Phil / Player 1"); the other three members are generated stand-ins, as in the original's first gig.

### Tour, Rock Shop departments, creator, leaderboards - Not audited: why

- Original Tour beyond the second gig (The Establishment's gigs, other cities, world map, vehicles, staff, opportunity offers, special-rule gigs, encore): one autoplay gig per emulator boot plus ~3 min restore each; only the second gig, the venue offer page, CHOOSE VENUE and The Establishment's guide were captured. Ours was taken equally far (two 5-star gigs, venue list, second venue guide); no city beyond Boston unlocked in either, so the world map (left/right on the venue list does nothing in ours at this stage) was not seen.
- Original second gig under No Fail without autoplay: tried first (Easy, strum bot, 1,450 points); the emulator crashed with its own crash dialog at the end of the song (fa/sbs/nD_orig_gig2_crash.jpg). The successful second gig was then played with the autoplay research patch on and no modifiers (saving enabled); the save was restored afterwards.
- Original mic (vocals) instrument list: needs the microphone device configuration; not done. Original drum list beyond the first kit: only one kit is offered at this career stage.
- Original finishes other than "Paint", and the ADD ART flow on clothes / instruments (Art Maker on an item): seen in the helpbar only.
- Original eyebrow / hair colour palette beyond the 9 colours seen: the emulator froze when Right was pressed again at the end of the colour strip (same freeze as on a body slider at its end stop); one restart lost. Full palette length not counted.
- Original reaction to Confirm on a locked venue; original VIEW SETLIST panel for a playable set at the second venue.
- Ours: challenge tiers, Art Maker layers, colour/finish popups, purchase of clothes: not reachable (see the blocker items).
- Ours BAND BY SONG board on a clean path (the run reached it only through the wrong-Back state), TUG OF WAR / SCORE DUEL leaderboards (disabled in the original).
- Ours with a drum or mic controller in the Tour lobby / shop; ours 2-player Tour lobby with a real second pad.
- Male rocker body widths with the same clothes and hair in both games: the original's new rocker is random, ours is fixed, so the ratios carry +-15%.
- Sounds of the original (no audio capture path).

