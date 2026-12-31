# gd09 r7: screen framing, track camera, difficulty display, Shea, story select, track badges, star meter

Clean-room spec, written as differences from the current gd09 engine (branch feature/wave15-insects).
Tags: [C] read from the code or the data. [I] inferred. [Q] open, needs a capture or a trace.
Code locations are in notes.md. Scripts are in r7/py (fn.sh extracts a decompiled function, mem.py and ppc.py
read the memory dumps and decode PowerPC, dirx.py / cams.py / tnm.py / near.py decode milo records).

---------------------------------------------------------------------------------------------------

## 1. Popups (Training, Options, Extras, sign-in dialog) about 210 px low

### 1.1 What the original does [C]
* PanelDir camera getter: return the dir's own `cam` if it is set, else the UI manager's camera.
  Nothing else: no camera is inherited from the parent screen and none comes from the screen's focus.
  The draw then selects that camera when it is not already the current one. If the dir has no environ,
  it selects the UI manager's environ (config `ui (env (ambient ...))`).
* The UI manager's camera is built at startup from config `ui (cam ...)`: frustum (near 1, far 1000, the
  fov in degrees converted to radians), local position (0, y, 0) with y -768, z-range from config. This
  is what the engine's `defaultCamera()` already does (fov 34.516, y -768).
* RndCam projection: the fov is the VERTICAL fov. The horizontal half-tangent is
  `tan(fov/2) / (screen_rect.h / screen_rect.w * YRatio)`, where YRatio is a table by aspect mode:
  square 1.0, regular 0.75, widescreen 0.5625, letterbox 0.75. A camera that renders to a texture
  uses the texture's height/width instead of YRatio.
* Every PanelDir is a RndDir and keeps its RndDir transform. Its objects whose parent is the dir
  (main_popup.milo: `buttons.grp`, `header.lbl` and the six lights have parent "main") move with it.
  There is no "camera-less" exception.
* `background_panel setup_screen` (background.dta) acts only on a screen that has `background_view`.
  For each other panel of the screen it calls `{$bg_dir place_in_view $dir $view}` and then
  `{$dir set cam {$bg_dir get cam}}` (and the same for every PanelDir proxy inside it).
  `place_in_view` copies the view object's WORLD transform (64 bytes) over the dir's LOCAL transform
  and marks it dirty. So for a placed panel the dir's own saved transform is replaced, not combined.

### 1.2 Data [C]
Root PanelDir transforms of camera-less panels (survey of every ui milo: r7/paneldirs.txt):

| file | cam | dir local position |
|---|---|---|
| main/main.milo | none | (0, 0, 7.52) |
| main/main_popup.milo | none | (0, 0, 137.00) |
| main/main_popup_bg.milo | none | (0, 0, 137.00) |
| gen/dialog.milo (sign-in and other dialogs) | none | (0, 0, 22.56) |
| story/story_progress_sel.milo (SELECT A STORY) | none | (0, 0, 137.33) |
| leaderboards_seltrack, accomplishments, cal_background, cal_welcome, mm_net_options, player_names_dialog, pause_options_vocal, practice_sel_section, sel_speed | none | z 137.0-137.33 |
| endgame/nextsong.milo | none | (0, 0, 43.71) |
| matchmaking/choose_char_owner.milo | none | (0, 0, 115.34) |
| options_audio / options_console | none | (65, 0, 0) |
| options_gameplay | none | (57.25, 0, 0) |
| options_global / options_vocal | none | (50.17, 0, -11.37) |
| pause/pause_bg.milo | none | (14, 0, 0) |

Screens: `main_screen_2_popup` / `main_screen_3_popup` have panels `meta background_panel
main_popup_bg_panel main_panel` (main_panel with dyn_file main_popup.milo) and NO background_view.
`story_progress_sel_screen` (panels `meta background_panel story_progress_sel_panel`) has none either.

Scale check: through the UI camera (depth 768, vertical fov 34.516) one unit at the panel plane is
720 / (2 * 768 * tan(17.258 deg)) = 1.509 px at 1280x720.
* main_popup z 137 -> 206.7 px. The audit measured "about 200-210 px low".
* dialog z 22.56 -> 34.0 px. The audit measured the sign-in dialog "about 35 px low".
* story_progress_sel z 137.33 -> 207 px ("the story-select panel sits low").

### 1.3 Difference from the engine and fix
The engine (`UiView::load`, rule C4, toggle GD09_CAMLESSDIRXFM_LEGACY) drops the dir transform for every
camera-less PanelDir. That rule is wrong. It only looked right on the main menu because main.milo is
PLACED in a background view, and placing replaces the dir transform.

Correct rule:
1. A panel placed in a background view (its screen has `background_view`, the panel is not
   `background_panel`, and the view resolves): the dir transform is REPLACED by the view's world
   transform, and the camera is the backdrop's camera. The engine already draws this case with the
   camera `inverse(view) * bgCam` in panel space, so here the dir's own transform must be left out (as
   C4 does today).
2. Every other panel, with or without its own camera: KEEP the dir's own local transform (C17's rule).
   A camera-less one draws through the default UI camera.

So the camera-less check in `UiView::load` should become a "placed in a view on this screen" check,
which `UiManager::drawPanels` knows (`placed()` / `placeOthers`). Expected results: main_popup and
main_popup_bg move up 137 units (about 207 px at 720p) and cover the backdrop logo; the sign-in dialog
moves up 22.56 units (34 px); SELECT A STORY moves up 137.33 units. The options sub-panels get back
C17's x offset of 65 (C4 had dropped it for them too, because they are camera-less) [I: check whether
their screens are placed; if they are, rule 1 applies].
* [I] On a popup screen the backdrop keeps the camera of the last screen that had a background_view.
  The engine already does this (`lastBgCam_`). That matches setup_screen doing nothing.
* The sign-in dialog's fully black background is a separate issue (not covered here) [Q].

---------------------------------------------------------------------------------------------------

## 2. Loading screen, story-select panel, note track

### 2.1 Story-select panel low
Same cause as item 1 (section 1.2: z 137.33, camera-less, screen without background_view). Fixed by
the rule in 1.3.

### 2.2 Loading tip screen: zoom and black sky (not the item 1 cause)
`loading_tips_keep.milo` and the venue tip screens have their own `Cam.cam` (yfov 70 deg, near 3, far
3000) and a zero dir transform, so item 1 does not apply. What the original runs [C data]:
* `UITrigger.trg` on `ui_enter` plays two anims, both looping:
  * `PropAnim.anim` range 0..10.1, scale 0.01. At the rate's 30 fps x 0.01 = 0.3 fps one loop lasts
    about 33.7 s. Its one key set drives `CamShot.shot` `frame`: 0 at key frame 0, 60 at 5, 0 at 10
    (interp 4).
  * `color.anim` range 0..10, scale 0.02 (about 16.7 s a loop). It drives `Environ.env`
    `ambient_color`: (0.357,0.792,1.0) at 0, (0.247,0.855,0.686) at 5.4, back at 10 (linear).
* `CamShot.shot` (rev 42, near 3, far 3000, both keys fov 70 deg, focal target tip.lbl):
  key 0 at (-14.5, -395.9, -89.2), blend 60 frames, to key 1 at (13.8, -531.5, -43.1).
  So the camera starts on key 0 (the closest), pulls back to key 1 over about 16.7 s, then returns.
  The saved `Cam.cam` position (1.25, -471.3, -63.5) is NOT used while the shot runs.
* Sky: 49 `sky*.mesh` in `Group.grp`, centred near (-8, -640, -137) with a bounding radius of about
  671. The camera is INSIDE the dome (the dome runs from y -1311 to +31). `Group.grp` names
  `Environ.env` as its environ. `Environ.env` has no lights, ambient (0.263,0.843,0.729),
  fog off. Sky mats: `sky01.mat` blend src (1), colour 0.784 grey, use_environ 1, no texture, cull 1;
  the others are the same with blend 3. So the sky colour is mat colour x the group environ's ambient
  (animated by color.anim): teal / blue stripes.

Differences to check in the engine [Q: the engine's behaviour was not run here]:
* The panel camera must follow `CamShot.shot` at the frame PropAnim.anim gives it (frame values
  0..60, in CamShot frames), with the UITrigger's scale 0.01. The engine follows a CamShot only when
  one is set through `setFrame` (C33 `animatedShot_`). If PropAnim.anim plays at 30 fps (scale lost),
  the camera swings in 0.17 s. If the CamShot is never evaluated, the camera sits at Cam.cam. Either
  would change the framing. Log the camera position over the first 3 s (GD09_UILOG) and compare it
  with the key 0 -> key 1 path above.
* Black sky: the sky meshes must be lit by `Group.grp`'s environ (ambient only, no lights), and must
  not be culled from inside. Check (a) that the group environ reaches meshes whose parent is the group,
  (b) that a material with use_environ 1 and no lights gives colour x ambient (not 0), and (c) that the
  dome's triangles face inward (cull 1 = cull back faces) [I: they must, since the original shows the
  sky from inside].
* [I] The quickplay loading in the original shows the venue art screens. Those are the
  audio_loading_screen_context screens (`loading_audio_<venue>_keep.milo`). The engine picks the tip
  context for quickplay (C4 rule). Check the original's pick against a few more quickplay songs.

### 2.3 Note track 14-16 px high
Original math [C]:
* The gem track's configuration comes from `trackpanel.milo`. TrackPanelDir picks
  `<n>_player_regular` or `<n>_player_wide` by TheRnd's aspect (widescreen = mode 2). `1_player_wide`
  record: pitch -41, fov 19, y_pos -96, z_pos 21, fade_start 70, fade_length 50, track_speed 120,
  x_offset 22.596, side_angle 6.09, own_perspective 0. (The system/run band_objects.dta values,
  pitch -44.5 / fov 21.05 / -80.98, 18.7, are editor templates and are not used.)
* `update` (track_paneldir.dta): per gem track `set_pitch`, `set_fov`, `set_cam_pos 0 y z`,
  `set_fade`, then own_perspective 0 -> `set_track_offset x_offset`, `set_side_angle`,
  `set_screen_rect_x 0`.
* `set_pitch p`: stores p (GemTrackDir `track_pitch`), takes the object named by the GemTrackDir
  property `rotater` (data: `rotater.grp`), reads its local rotation as Euler angles, replaces the
  X angle with p degrees, rebuilds the rotation. It also re-tilts the streak meter object (angle
  p + streak_meter_tilt + 90) and sets `streak.grp`'s local y from streak_meter_offset and p. Nothing
  else: `scaler.grp` keeps its saved +40 deg and `game.cam` its saved local -6 deg (the same value as
  `game_cam_setup.tnm`).
* `set_fov f`: the game camera's frustum (its own near/far kept, fov f degrees, vertical).
* `set_cam_pos x y z`: the game camera's LOCAL position.
* `set_screen_rect_x v`: the camera's screen rect x = -(((tracks - 1) * 0.5) - index) * v. 0 for one track.
* Chain (data): rig.grp (0,1,0) > cameras_top.grp > cameras.grp > rotater.grp (saved -44.5, set to
  -41) > scaler.grp (+40) > game.cam (saved local -6 deg; position set to (0,-96,21)). World pitch
  -7 deg. `camera_intro.tnm` moves cameras.grp from y 300 to 0 over frames 0..20 (rate 2, 30 fps UI
  time) with an overshoot to -6 at 15 and a 1.4 deg nod at 13, and ends at 0.
* Vertical fov 19 at 720 px is about 37.9 px per degree at the centre.

The engine already matches all of this (C9's log: world pos (0,-94.6,22.7), forward pitch -7 deg,
screen rect (0,0,1,1); `configure` uses fov 19 and the -96/21 position). So the offset is not in the
camera chain. What is left [Q]:
* The final values the original holds after the intro: cameras.grp at frame 20 is exactly 0 in the
  data, so a held intro gives no offset [C].
* Shrink to safe: TheRnd's shrink_to_safe defaults to TRUE, and the profile's overscan option sets it
  to NOT overscan. When it is on, the presented frame is 95% of the back buffer size. A 0.95 scale
  about the centre would move the fret row (230 px below the centre) 11.5 px UP in the original, which
  is the wrong direction for this offset, and it would also show on the menus. So it is ruled out as
  the cause [I], but the capture path (Xenia's scaler) must be known before any pixel tuning.
* Next step: a Xenia GPU trace of one gameplay frame to read the track draw's view/projection
  constants and the viewport, and compare them with ours.

---------------------------------------------------------------------------------------------------

## 3. Difficulty bars: InstrumentDifficultyDisplay (.idd)

### 3.1 Record (class InstrumentDifficultyDisplay, rev 3) [C]
In load order:
| field | type | from rev | property name |
|---|---|---|---|
| rev | u32 (3) | | |
| instrument_type | symbol (string) | 0 | instrument_type |
| difficulty | i32 | 0 | difficulty |
| has_part | bool (u8) | 0 | has_part |
| instrument_color_override | object name (UIColor) | 1 | instrument_color_override |
| num_vocal_parts | i32 | 2 | num_vocal_parts |
| show_instrument | bool (u8) | 3 | show_instrument |
| then the UIComponent base record | | | |

Files with .idd objects: song_select/song_select_details.milo (5: band, guitar, drums, vocals,
bass_difficulty.idd), story/story_chapter_songselect.milo (5), seldiff.milo (4), h2h_seldiff (1),
seldiffpart_player (1), store_details (5), store_info (5).

### 3.2 Type and resource [C]
ui_objects.dta: `InstrumentDifficultyDisplay (types (default (resource_file
"resource/instrument_difficulty_display.milo") (difficulty_anim "difficulty.anim") (vocal_part_mesh
"vocal_part.mesh") (vocal_part1_mat ..2_mat ..3_mat) (instrument_label "instrument.lbl")
(no_part_label "no_part.lbl") (anim_speed 3) (set_song ($song) ...))))`.
`set_song`: difficulty = `song_mgr rank_tier_for_song $song [instrument_type]`, has_part =
`song_mgr part_plays_in_song`, num_vocal_parts = `song_mgr num_vocal_parts` for vocals else 0.

On setup the native finds in the resource dir: the anim named by difficulty_anim; the three vocal part
mats; COPIES of vocal_part.mesh, instrument.lbl and no_part.lbl (the resource originals are hidden);
anim_speed.

### 3.3 Update (after any property change) [C]
* num_vocal_parts < 1: the vocal part mesh copy hidden. Else shown with vocal_part<N>.mat (N 1..3).
* no_part label copy showing = NOT has_part.
* instrument label copy: colour override = instrument_color_override; text token =
  instrument_type [I: the label shows the instrument icon or name by its font]; showing =
  show_instrument.
* target frame = has_part ? difficulty + 1 : 0; the step size = |current frame - target|.

### 3.4 Draw (each frame) [C]
* Move the current frame toward the target by `ui_seconds_delta * anim_speed * step_size`, landing
  exactly on the target. So any change takes 1/anim_speed = 1/3 s, linearly.
* difficulty.anim SetFrame(current, blend 1).
* Each copy (instrument label, no_part label, vocal part mesh) gets the component's world transform
  and is drawn. The resource dir itself gets the component's world transform and is drawn whole.
* difficulty.anim (resource) keys: `diff_meter.mat` alpha 0 at frames 0-1, 1 from frame 2; its colour
  0.882 grey until 6, dark red (0.54,0,0) at 7; `difficulty.mesh` x from -34.97 (frames 0-1) to
  -17.18 (2), 0 (3), 16.40 (4), 32.88 (5), 48.85 (6), 65.66 (7). So rank tier 0..6 = frames 1..7
  (tier 6, the top tier, turns the bar red), and frame 0 (no part) hides the bars.

### 3.5 Song lists [C]
The song list provider's per-row hook: for the detail panel's components named
`band_difficulty.idd`, `bass_difficulty.idd`, `drums_difficulty.idd`, `guitar_difficulty.idd` and
`vocals_difficulty.idd` it sends `set_song <row song>`. seldiff sets `instrument_type` from the user's
track and calls `set_setlist`.

Engine: no decoder and no drawing (C10). Add the decoder (3.1), the type defaults (3.2), the update and
draw (3.3, 3.4), and the set_song hook (3.5).

---------------------------------------------------------------------------------------------------

## 4. Shea at night: blue in the original, brown in ours; r_n.shot black

### 4.1 Grade and lights [C data, r6 section 3 confirmed]
* The song's only post key is film_shea.pp (warm: out_lo (0.184,0.141,0.125), out_hi
  (1,0.867,0.682), bloom (1,0.6,0) intensity 1.3). The original applies the same grade. Do not change it.
* The blue is in the lighting, over a scene that is bright enough to survive the warm grade:
  * field.lit (1.31,1.27,1.8), range 3500, in Outfield.env, infield.env and infield_intro.env.
  * stadium_lights_seats.env: seats_right01.lit (0.639,0.733,0.98) range 6500;
    crowd_lights_left (0.374,0.398,0.6) and crowd_lights_right (0.325,0.275,0.6), range 2300,
    falloff start 1500.
  * stage.env ambient (0.467,0.502,0.6); stadium_lights_field.env light_stand_L (1.6 x3) /
    light_stand_R / R01; scoreboard.env ambient (0,0,0.137).
  * Crowd tiers: Crowd_low_tier.env (blue-white points, ranges 1000-4500), Crowd_mid_tier.env
    ambient 0.471, Crowd_upper_tier.env.
  * crowd.env (0.11,0.102,0.051) and Crowd_group.env (0.122,0.094,0.012) are WARM. If the stands and
    crowd fall back to these instead of their tier environs, they come out brown.
  * Fog is off in every Shea environ. No environ has use_color_adjust. So neither fog nor a colour
    adjust makes it blue.
  * Point light falloff: full colour up to falloff_start, linear to 0 at range. The engine does the
    same (shader: `1 - clamp((d - start) / (range - start))`).
* Sky / background: `skybox_lights.mesh` (illumn.mat), `stadium_roof`, `lights_ring` / `lights_ring01`,
  the 40+ `crowd_*` meshes and `field_noperpixel.mesh` are all in `shea_geom`. field.mesh is stored
  hidden and field_noperpixel.mesh shown; most shots add field_noperpixel.mesh to their show list.
* Why ours is brown [I]: the grade's out_lo (0.184,0.141,0.125) is a brown floor, so any area our
  frame leaves black or near black comes out flat brown, and warm-lit areas get warmer. C9 measured
  the stadium blue with the post off. So the brown means our pre-grade scene is darker than the
  original's in the stands and sky. The checks, in order: (1) each stand and crowd mesh is drawn with
  the environ of the group it is in (tier environs, stadium_lights_seats.env), not crowd.env;
  (2) all the lights of an environ are used (seats_right01 range 6500 lights the far stands);
  (3) illumn / self-lit materials (skybox_lights, light stands) draw at full colour.
  Target from r6: I Feel Fine at 89.8 s, RGB about (80,104,178).

### 4.2 r_n.shot draws black at s20
Data [C]: `r_n.shot` (BandCamShot rev 27, CamShot rev 42): near 10, far 10000, camera at
(7.31, 252.31, -18.54), no parent, focal ringo bone_neck, fov 0.252 rad. hide_list
`stage_lights01.mesh`, `stage_lights_illumn01.mesh`, `john`; show_list `field_noperpixel.mesh`;
flags 0x743FF (facing bits 0x4000).
Meshes around the camera (r7/py/near.py, bounding spheres):
* `stage_lights01.mesh` centre (1,273,-19), radius 31.6: the camera is 20 units from its centre, inside
  its sphere, and it is right in front of the lens. Its child `stage_lights_illumn01.mesh` (parent
  stage_lights01.mesh) the same. Both are in the shot's hide list, so the original does not draw them.
* `white_horse_stage.mesh` (saw horses, centre (10,235,-65), radius 346), `line_06.mesh` (cables,
  chords.mat, centre (4,284,-22)), `stage_top.mesh` / `stage_boarder.mesh` (stage top at z about -23,
  so the camera is 4.5 units above it, looking 13.8 deg up).
* The near plane is 10, so anything closer than 10 units is clipped in the original. The engine uses
  the shot's near (`camera_director.cpp`), so the near plane is not the difference [C].
Differences to check [Q]:
* Whether the engine's hide list reaches these two meshes: they sit in the inline `shea_geom`
  directory, and `World::venue().find` must resolve names inside it. Log the hide list result for
  r_n.shot (the director's `world: shot ...` line prints it).
* Shot choice: the facing rule (r6 2.2) lets r_n follow p_n.shot (facing 0x1000). The original's
  frame at s20 matches r_n01's framing (facing 0x2000), so either the original's previous shot had
  facing 0x4000 or its round-robin order differs. Compare the shot sequence before s20 with a Xenia
  recording.
* If both are right and it is still black, take a GPU trace of the frame.

---------------------------------------------------------------------------------------------------

## 5. Story select rows and `<it>` markup

### 5.1 SELECT A STORY row grouping [C]
`story_progress_sel_panel` (BandSelectPanel) gives `band.lst` the native band provider. Its rows are
16-byte entries {kind, user, save, slot}. Built on refresh:
1. One spacer row (kind 5).
2. For each connected local user, in user order, one block:
   * user type 3 [I: the network / remote case]: spacer, spacer, kind 3 (information:
     `story_saveselect_notconnected`), spacer.
   * not signed in: spacer, spacer, kind 2 (information: `story_saveselect_notsignedin`), spacer.
   * signed in, no profile saves allowed [I: guest]: spacer, spacer, kind 4 (information:
     `story_saveselect_guest`), spacer.
   * signed-in profile: ONE spacer, then one row per save slot of that profile (the slot count comes
     from the profile): kind 0 (a save: user, save, slot) or kind 1 (empty slot: user, slot).
3. If the session is not `local_network`, two more spacer rows at the end.
Row text by column: kind 0: `timestamp` (the save's date with `date_format`), `chapternum`
(`story_complete` when the story is complete, else the save's chapter name), `photos_progress`
(`story_saveselect_photos_progress` with count / total), `slot_number`
(`story_saveselect_slot1`..`slot5` for slot 0..4). Kind 1: `empty` -> `story_saveselect_empty`,
`slot_number` as above. Kinds 2/3/4: `information` as listed. Kind 6: `instruction` ->
`band_chooser_join`. Kinds 5 and 7: blank. A second list (`players.lst`, the player entry provider)
gives `padnum` (pad number + 1), `gamertag` (sign-in / connect prompt by the user state) and an icon column per user [I: column meanings from their names].
Default position (`get_default_pos`): the save row whose save is the current story save; else the save
row with the newest timestamp; else the first save row; else 0. `reset_list_position` selects it with
the first visible row at max(0, pos - 2).
Engine: beatles_story.cpp builds its own grouping (C10 notes it is wrong). Rebuild it as above.

### 5.2 Text markup [C]
The RndText markup parser handles these tags (a leading `/` closes; everything up to `>` is consumed):
* `<sup>` / `</sup>`: size x 0.7 / back to the base size.
* `<it>` / `</it>`: italic SHEAR 0.1 / 0 (same font, slanted glyphs) [I: the shear moves a glyph's top
  right by 0.1 x its height; the exact pivot is not read].
* `<pre>` / `</pre>`: a preformatted flag on / off [I: no wrapping or whitespace collapsing].
* `<color r g b a>` (0-255 each, `a` defaults to the current alpha) / `</color>`: back to the text's
  own colour.
* `<nobreak>` / `</nobreak>`: line breaking off / back to the text's setting.
64 English locale strings use `<it>` (memorabilia captions and titles: "Outfit Design, <it>Sgt.
Pepper</it>"). Engine: prints the tags raw (C10). Parse them in text layout and apply the shear for
italics; never draw the tag text.

---------------------------------------------------------------------------------------------------

## 6. Track start badges and the star meter

### 6.1 Player name and instrument badge [C]
* Objects: `trackpanel.milo` holds `player_intro_01..03` (RndDir `track/player_intro.milo`). The
  track configuration places them (1_player_wide: player_intro_01 shown, local position
  (0.021, 0, -1.261), scale 1.5; 02 and 03 hidden). The dir holds `intro.grp` with `icon.lbl`
  (instrument icon character) and `player_name.lbl`, `talk.mesh`, its own `Cam.cam`, `fade.env`.
* Setup (native, per track): send `reset` to the dir (reset.trig: pop.anim, talk.anim, fade.anim to
  their starts), `set_icon <instrument icon char>` (player_intro.dta: `icon.lbl set icon`; the editor
  uses "G", "B", "D", "V"), and set `player_name.lbl` to the player's name.
* Trigger: the track's PlayIntro sends `intro` (local player) or `intro_remote` to the dir, unless
  the player is out. track_panel.dta calls `play_intro` from `intro_skip` and `on_extend`.
  `intro` runs `icon_trigger intro.trig`: if enabled and not `gamemode disable_player_intro`, a
  script task after 0.01 UI seconds triggers it.
* intro.trig: `pop.anim` 0..81 and `fade.anim` 0..1. pop.anim scales `intro.grp`: 0 at 0,
  1.3 at 5, 1.0 at 10, 0.998 from 11 to 69, 1.0 at 70, 1.3 at 75, 0 at 80 (interp 2), i.e. it pops
  in, holds about 2 s and pops out (2.7 s at 30 fps). fade.anim sets `fade.env` fade_max 1 -> 0.5.
  The badge "rises" with the track because the track itself comes in (camera_intro.tnm, 2.3).
* Engine: not drawn. Add the setup, the trigger from play_intro and the pop.anim.

### 6.2 Star meter: filled stars [C]
* Objects: `trackpanel.milo` > `scoreboard` (scoreboard.milo) > `stars.grp` with `star1..star5`
  (each a `score_star.milo`: `star_top.mesh`, `star_awarded.mesh`, `meter_wipe.mesh`, `sweep.mnm`,
  `full.trig`, `reset.trig`, `star_switch.anim`, `star_scale.tnm`), plus `gold_star_01..05.lbl`,
  `gold_stars.anim`/`.trig`/`.env` and `stars_offset.tnm`.
* `star_switch.anim`: frames 0-8.2 show `star_top.mesh` (the outline star: what ours shows for earned
  stars); from frame 9 `star_awarded.mesh` shows and star_top hides; `star_meter_wipe.mat` colour
  (0.933,0.925,0.725) -> (1,1,0.839) at 10. `full.trig` plays star_scale.tnm and star_switch.anim to
  their ends. `reset.trig` puts sweep.mnm, star_scale.tnm and star_switch.anim back.
* Script (scoreboard.dta) `set_num_stars $stars` (fractional stars, called by the native HUD):
  * stars 0: show star 1.
  * stars >= max_stars (5): once, `gold_stars.trig` and the star sound; gold = 1.
  * else, when stars >= current_star + 1: the current star's `sweep.mnm` frame 1, its `full.trig`,
    the sound, current_star + 1, and if current_star < max_stars - 1: show the next star,
    `stars_offset.tnm animate (dest current_star * 10)`, and the next star's sweep.mnm at
    `sweep_pct - 1`.
  * otherwise (current_star < max_stars - 1): sweep_pct = stars - current_star, and the current
    star's sweep.mnm frame = min(sweep_pct, 0.95): the ring fills.
  * `reset`: current_star 0, gold 0, every star hidden at frame 0 and its reset.trig, stars_offset.tnm
    frame 0, score 1 then 0, `set_num_stars 0.0`, gold_stars.anim frame 0.
* Engine: earned stars show star_top (dark teal outline) because full.trig / star_switch.anim never run.
  Drive the scoreboard through this script (or the same steps natively) with the fractional star
  count. The harmony "large ring" overlap is probably the missing `stars_offset.tnm` dest animation
  and the star_scale.tnm end state [I].
