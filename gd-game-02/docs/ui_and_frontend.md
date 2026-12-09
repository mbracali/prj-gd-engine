# GH2's front end: scripts, UI objects, screens, saves and videos

How gd02 runs Guitar Hero II's own menus (M7): the game's `ui/*.dtb` scripts
on gd01's interpreter, the UI classes of the panel milos, the screen manager,
the save, and the disc's `.wmv` videos. Addresses are in `default.xex`
(`ghidra/analysis/`); **[C]** confirmed in code, **[I]** inferred.

## Script interpreter (`engine/src/script/`)

gd01's interpreter, with GH2's differences:

- `#merge` merges arrays into existing ones (`ScriptLoader::mergeArrays`);
  `#include` paths use backslashes; `HX_XBOX` and `_SHIP` are defined.
- `{new Class name (defs)}` builds an object through a registered class
  factory; the definition's arrays become handlers and property defaults.
  An unknown class logs UNKNOWN and gets a generic object.
- `handle` sends quietly; send order is script handler → natives → generic
  get / set / has / name → unhandled.
- Tasks run on units: seconds, ui_seconds, beats, tutorial seconds. The host
  sets each clock every frame (the song clock stops while paused).
- Each file is loaded with its own loader seeded with the boot macros
  (macros leaked between files otherwise).
- L1 (gd01's lesson): every unhandled message, stub, unknown class and
  script error is counted and logged (`GD02_UILOG=1`).

`--scripttest`: all 177 `.dtb` load, boot builds 251 `new` objects with no
UNKNOWN / UNHANDLED, 740 handlers smoke-run, 44 unit checks.

## UI objects and text (`scene/ui_objects`, `scene/ui_styles`, `render/text_layout`, `render/ui_view`)

- Typed classes: UIComponent (`nav_right`, `nav_down`), UILabel, UIButton,
  BandLabel v12, BandButton v10, UIList v3, CheckBox, UIPicture, UIProxy,
  BandSlider v2, BandTextEntry v3, UITrigger, ScreenMask v2, BandPlacer.
- Text chain: the component's type in `ui_objects.dta` → its
  `resource_file` milo → the template Text / Font; 649 chains resolve.
  Locales eng / fre / deu / ita / esl.
- Button colours come from the panel's normal / focus / disabled /
  selecting colours; the scale from `button.tnm` frames 1 / 2 / 3.

## Screens and panels (`engine/src/ui/`)

- `ui_manager`: screens, panels, transitions (0.5 s out, 0.5 s in [I]),
  focus, button routing, key repeat (reset while a transition runs, as in
  gd01), the help bar. `script_classes`: the
  `new` classes. `natives_*`: the game objects scripts talk to (game,
  gamecfg, player configs, beatmatch, track_panel / hud, campaign,
  song_provider, memcard, profilemgr, options, highscores, tips, synth,
  meta_music).
- Boot: splashes → `intro.wmv` → title / attract → storage (memory card
  emulation) → guitar help → main menu.
- Quick play: song list → difficulty → loading → game screen (the M6
  highway and HUD) → post show → endgame (Daily Dose) → high scores →
  complete. Pause (resume / restart / quit), lose, options, credits, bonus
  videos.
- Animate options (`{x animate (dest $frame) (period s) (range $a $b)}`):
  their elements are evaluated as they are read, as GH2's DataArray Float /
  Int evaluate a node. sel_venue's map (`venue_anims.grp`, whose frame also
  drives every `highlight_<venue>.mnm` and `banner_<venue>.tnm`) and
  nameprof's zoom depend on it (GD02-144, GD02-143).
- Panels stay loaded once loaded (the port's choice), except `world_panel`:
  its milo is the song's venue (`{game get_venue}`), so it unloads when the
  game's screens (GAME_PANELS) are left, as GH2 unloads panels the next
  screen does not hold; the next song loads its own venue (GD02-148).
  set_quickplay's venue: the song's `(quickplay (venue x))` when a band in
  use has it unlocked, else its tier venue, or for a store / downloaded song
  the last open venue (0x822B86D0, 0x82284900).

### Controls in the menus

The input layer (`input/input.*`, gd01's) gives actions; `UiManager::action`
turns them into GH2's kPad buttons, the way gd01's `App::uiButton` does:

- Every controller's green fret is kPad_X (select) and its red fret kPad_Tri
  (back): a guitar's, the keyboard's 1 / 2, a joypad's LT / LB (with gamepad
  play on). The guitars' frets are the 360 guitar's A B Y X LB
  (`hx_guitar_xbox_new` [C]), so yellow / blue / orange are kPad_Circle /
  kPad_Square / kPad_L1 (the cheats' codes); a joypad's yellow / blue /
  orange (RB, RT, A) are not menu buttons, since its A already selects (it
  sent select and kPad_L1 at once before), but they still enter the codes.
- Start is kPad_Start; Star Power (Back / Select) is kPad_Select; strum and
  the D-pad move. Enter and Esc always select / go back; Enter strums in a
  song.
- In a song, Back (Esc, a joypad's B) pauses like Start (gd01); game_screen
  pauses on kPad_Start, pause_screen resumes on it (`pause.dta`).
- Esc three times in a row on the main menu quits (gd01).
- The main menu's yellow fret (any controller's; a joypad's RB, and its
  yellow Y button) opens GAMEPADS, gd01's main-menu item (the port's; the
  help bar shows a yellow GAMEPADS item before the strum bar). GH2 enters its
  cheat codes there with the same frets, so it opens once no other button
  follows within the codes' 750 ms; a completed code or any other button
  cancels it (`UiManager::yellowButton`). Clicking the help item opens it at
  once. GAMEPADS' back returns to the main menu.
- The mouse (gd01's, `docs/guidelines/universal_launcher.md` at the repository root):
  every panel's view records where it drew each button, list row, slider,
  check box, picture and text entry last frame, projected to menu units
  (`gfx::UiView::hits`). `PanelObj::mouse` focuses the component under the
  pointer, the nearest centre first, as the pad would (`component_focus`, the
  help bar updates). Only components the navigation reaches count. A list
  takes clicks only: the selection moves to the row with Up / Down presses,
  then select. A click selects. A screen with nothing to choose from
  continues on a click. The help bar's items act as their buttons. A right
  click is back (kPad_Tri) and the wheel is Up / Down. The port's own screens
  test their own rows. The pointer shows while it moves (only while the
  window has focus), hides 3 s later, on a key or button press and during a
  song (`App::updateCursor`). Enhanced Options > Enable Mouse Selection turns
  it off. Touch taps are clicks.
- The input layer (`Input`, gd01's) never presses by itself:
  - A D-pad that SDL's mapping reads from an axis (`dpleft:-a6`, common for
    adapters and guitars) is judged against that axis's rest, read as the
    controller connects and for 300 ms after, with hysteresis (half way to
    press, a third to release). SDL's own test is the middle of the range,
    whatever the rest. An axis resting off centre held left (or chattered)
    for good, and the menus' key repeat (hold 1000 ms, repeat 80 ms) moved
    sideways by itself.
  - A button held as the controller connects counts once released.
  - A controller that goes away releases what it held.
  - The menu controls' rebinding takes buttons and keys only.
- Two players (M10.2, `docs/multiplayer.md`): each controller is a pad slot;
  after the controller select a pad's buttons are its player's. Without a
  second controller the keyboard splits: player 2 on H J K L ; (frets), N / M
  (strum), B (Star Power), O (Start).
- The boot splashes skip on select, back, Start or a click / tap (the port;
  the original's can't be skipped [I]); the videos skip on Start, select,
  back or green (gd01's set; the original: Start or A [C]).

### Metacam (transitions)

GH2 loads one `ui/metacam.milo` (0x822A1070) that every panel's camera and
bricks hang from. A transition plays one of its groups over 0.5 s
(0x8229FB20): `trans_out_forward` / `trans_out_backward` leaving a screen,
`trans_in_forward` / `trans_in_backward` entering one; when no transition
runs, `trans_in_forward.grp` is set to its end, the resting pose
(0x8229FC98) [C]. The port's panel views each pose their own copy, so
`UiManager::setMetacamFrame` sets every loaded view, a view made later
replays the groups since the last reset, and `resetMetacam` runs after every
transition. (Before, only the outgoing / incoming panels were posed and
nothing was reset: going back, the main menu kept its forward exit's camera
under the backward entrance and came back off to one side.)

The backward groups hold AnimFilters on the forward TransAnims
(`in_backward.filt` -> `meta_cam_right_out.tnm`, `out_backward.filt` ->
`meta_cam_right_in.tnm`) with start 500, end 0. RndAnimFilter (Scale
0x822078D8, SetFrame 0x822079B0, Start / EndFrame 0x82207AF8 / 0x82207B80)
[C]: without a period the scale is negated when end < start, and the frame
is scale x frame + offset + (start - end), kept in the range: those filters
play the forward moves backwards. Before bug-fix 4 the port ignored the
reversal, so going back played the forward exit / entrance again.

Panel triggers: UIPanel Enter (0x82373EB8 -> 0x823737F0) sends `ui_enter`
and then `ui_enter_forward` or `ui_enter_back` (the transition's direction),
Exit (0x82374010) `ui_exit` and `ui_exit_forward` / `ui_exit_back` [C]. The
data uses the directional ones only in `meta_bricks.milo` /
`meta_bricks_on.milo`: `meta_light_off.mnm` on ui_exit_back,
`meta_light_on.mnm` on ui_enter_back. meta_bricks is a subdirectory of
main, options, training and most menus, and GH2 loads it once (ObjDirPtr
reuses a loaded directory), so its light is one state for all of them; the
port's views pose their own copies, so `UiManager::setViewFrame` gives an
animation of a shared subdirectory to every view showing the same object
(and to views made later). Before, options or training left with Back kept
their copy dark and came back darker (`--walktest back` checks the bricks'
light).

GH2 counts each panel's screens (0x823768E0); a panel no screen holds
unloads (UIPanel Unload 0x82376C90 deletes its directory) and with it the
last reference to meta_bricks, so the next panel that loads it starts from
the file's state, its light on [C]. The port keeps its panels loaded: once
a transition is over, a shared object no panel of the current (or a pushed)
screen shows forgets its frames (`UiManager::releaseSharedFrames`) [I: the
moment]. Before, the career's difficulty screen left with Back (light off)
for Choose Band came back dark, and so did every bricks screen reached
without a Back on the way (Play Live Show, the store...), until a later
Back turned the light on for a few seconds (gd-backlog GD02-077 / 081;
`--walktest career` checks the light).

### Confirmed

- Quick play list (`0x82287600` / `0x822C5A68`): the first two tiers' songs
  (encores included), plus every song a band has unlocked (bought songs
  too) and downloads; a fresh save shows 12. Rows show no score, stars or
  check (`0x822C3428` / `0x822C34E8`); the last tier song carries the
  `song_quickplay` blurb (`0x822C0070`); headers use `song_header_%s`
  (`0x822BFFF0`). The career list: docs/career_and_store.md.
- Screens (UIManager 0x8236B8B0): `push_screen` (0x8236B800) enters a
  screen over the current one, which is not exited; `pop_screen`
  (0x8236AE40) returns to it as it was. `set_focus_panel` changes a
  screen's focus panel until it enters again.
- Navigation (`0x82373A08` / `0x82374160`): nav_down / nav_right and their
  inverses, skipping disabled components; disabling moves focus on
  (`0x82374500`).
- A button selects only on kPad_X while focused (`0x823704F8`);
  `select_frames` 30.
- Back (`0x8229EED0`): kPad_Tri after the focus panel declines, to the
  screen we came from if it allows back (`0x822A0408`).
- Text entry (`0x821433B0`): X adds, Tri removes, up / down picks, Start
  finishes. Its two Texts copy the type's template and are aligned middle
  left (0x21, Update 0x82144558) whatever the template's (entry_profile.txt
  is centred): the name grows left to right. Each change moves the picked
  character and both arrows by the entered text's change of width
  (0x821424B0); the arrows keep their x and sit arrow_offset above
  (char_back) / below (char_next) the picked character's extent scaled by
  text_scale (0x82142218), the picked character scaled by text_scale
  (0x82142120). Typed keys (0x82143880): backspace, 0x20..0x7E upper-cased;
  the port takes letters, space and backspace (the digits stay the frets).
  `--walktest band` types into the name. `--walktest career` checks the name's
  start stays put and the picked character follows it.
- High score defaults (`0x822A4988`): 5 per song and difficulty, 50000 down
  to 10000, names from `highscore_dummy_N`.
- Headline tokens `0x82291428`; `is_any_button` = buttons below 16.
- Credits rows `0x8229B590`, music `0x8229B310`. Help bar `0x8229A8C0` /
  `0x8229A818` / `0x82299CD8` (partly): each item is a Copy of
  help_bar.mesh / help_bar_strum.mesh (0x82299950, 0x82299778) with its own
  transform (the strum bar is 2 wide, 64 units; drawn at the pen's own
  transform it was half as wide, "broken in half"), and help_bar.txt
  (0x822994F0), placed along the pen; each item has its background (0x82299420,
  0x82298E00, 0x82298E90, called by 0x822998D0 and 0x82299698): help_box_left
  at the icon, help_box_mid stretched under the icon's spacing and the label's
  width, help_box_right at the label's end [C]. The items are copies of
  templates under helpbar.view, parented to the metacam's camera, so the help
  bar stays on the screen while a transition moves the panels (0x82299CD8 reads
  the start meshes at enter, GD02-075).

### Inferred

- Splashes run 3 s and can't be skipped (the port skips them, above); tier headers sit in the first
  song's row; a panel's tasks end when it exits (screens keep theirs);
  screens pass unknown messages to their focus panel; a panel without
  `(focus …)` focuses its first focusable component.
- Menu music starts with MetaPanel; loops at −6 dB; previews fade 1 s.
- Results: `star_rating` as "***__", `avg_multiplier` = score ÷ base score;
  game_won fires at the chart's end with a 6 s outro, game_lost 3 s;
  `fast_intro` cuts the lead-in to 1 s.
- Volume indices default to 11 (full).
- The endgame photo is one of the player's outfit's four pictures
  (`photo_<outfit><0..3>_keep.bmp`, picked as the song loads, GamePanel
  0x822CC730 / 0x822CC9B0) on `winner_photo0.tex` [C]; see docs/band.md
  "Characters, guitars and photos".

## Save (`ui/career.*`)

GH2's Campaign::Save (`0x822869A0`, version 17, read back by `0x82287B00`)
[C]: eight band profiles, high scores, bought / unlocked items, options
(`0x822B0BC0`: lefty P1 / P2, volume indices, sync offset). gd02 keeps the
same data as `career.json` (format `gd02-save`) in the save folder, written
atomically with `career.json.bak`. Every setter marks the save dirty (L12).
Each profile also keeps per difficulty the band's look (character, outfit,
guitar, skin; the four symbols 0x822A8D00 saves) and its last difficulty
(+0x2c); the band's name (set_profile_name) and cash (`add_cash`,
`starting_cash` 50 from campaign.dta) [C]; `career_score` (each song's
best score at any difficulty, summed, 0x82287310) [C]. The character /
guitar screens: docs/band.md; the tours, cash and store items:
docs/career_and_store.md.

The Glitches (the port's, as gd01's): every save has a band named "The
Glitches" (`Career::ensureGlitches`): a fresh save in its last slot, a save
without one in its last free slot (when all eight are taken it is not
added), each time the save is read. It has GH2's default look at every
difficulty (main.dta's reset_player_settings: punk1, the first guitar and
skin) and **everything unlocked** (`campaign::unlockGlitches`, GD02-090),
written into its records as GH2's rules leave a band that won the tour at
every difficulty: every tier venue unlocked and completed (Easy's seven),
every tier song and store song unlocked, every tier song passed (three stars, so the career difficulty screen counts it: owner, 11-02), every item the store sells bought
(guitars with the tour rewards, finishes, characters, outfits, videos),
$1,000,000, and the save's pro face-off (a tour won). Its encores are
unlocked at every difficulty, Easy's too (a port rule for this band only;
GH2 never unlocks Easy's). It runs on the fresh save and on every save
read (shared code, every platform), so an older Glitches band is upgraded
and the save marked. Quick play then offers every song, as GH2 offers any
band's unlocked songs. Not included: co-op's bass rewards (the save's,
Campaign +0x4c, not a band's: presetting them would remove co-op's award
flow from every save; owner's call). Checks: `--uitest` campaign (an older
band upgraded once, everything unlocked at every difficulty) and the
walktests' career.json check.

## Port additions

### Options and Enhanced Options

- Options keeps GH2's six entries in their order (Audio Settings, Video
  Settings, Manage Band, Data Settings, Bonus Videos, Credits) and adds the
  port's **Enhanced Options** after Video Settings: a copy of Manage Band's
  button (the flattest), and the seven share the six's column down to a row
  below Credits, scaled to the closer rows (`UiManager::portPanelLoaded`).
  The rows keep options.milo's own gaps (audio 42, video 12.5, data -20,
  memory card -52, bonus -84, credits -109 [C data]: Credits is 25 below
  Bonus Videos, the others about 32 apart), Enhanced Options taking a copy
  of the video / data gap; spaced evenly before, Credits sat a few pixels
  low (GD02-069). Options shows GH2's own help bar (its `(helpbar ...)`).
- Audio Settings' help bar: audio_settings_panel shows it from its
  FOCUS_MSG (`update_help_display`); the port now sends a panel's own
  component_focus for the focus it enters with [I: UIPanel Enter sets the
  focus, 0x82376140]. Its poster (game_settings.milo, 40 units higher than
  Video Settings' and taller) had its top and top tape above the picture:
  the port lowers the poster, tapes, title and sliders by 24 units [I: not
  compared with a capture].
- **Enhanced Options** (`ui/enhanced_panel.*`, screen
  `enhanced_options_screen` in `ui/port_screens.cpp`): gd01's Enhanced
  Settings list in its sections and order, drawn in GH2's menu font
  (helveticablack) and colours (gold, white focus, the posters' red-orange
  titles) on a dark glass box, with the focused setting's explanation
  bottom right and GH2's help bar (select, back, up / down). Select (or
  left / right) changes the focused setting; a guitar needs only the frets
  and the strum bar. Its layout, widgets and flow are gd01's Enhanced
  Settings: collapsible sections (Steam Deck starts collapsed), separators,
  check boxes, dropdowns, framed buttons, the warning sign on rows not built
  yet, the explanation box bottom right, the mouse, and the page sliding with
  the transition (`ui/port_draw.*`;
  `docs/guidelines/universal_launcher.md` at the repository root). The names keep "AND",
  since helveticablack has no `&`. Every gd01 Enhanced Setting that fits
  GH2 works (GDALL-015; the parity table is in
  `docs/guidelines/universal_launcher.md` "Enhanced options: parity"), with
  gd01's explanations, `needs` rows (Upscaling Quality with AI Upscaling,
  Dust with More Lights), dropdown options gd02 lacks shown "(not available
  yet)" (FSR 3.1, DLSS: gd01's Vulkan upscaler), the status line under the
  title and gd01's calibration overlay. Values are saved in `enhanced.json`
  (format `gd02-enhanced`, every value a string) next to `career.json` and
  applied at once (`App::applyEnhanced`, `App::applyEnhancedLook`):
  - **Defaults** (`ui::enhancedProfile`, laid out as gd01's
    `profileValues`): one table with the desktop, Steam Deck
    (`-DGD02_STEAM_DECK=ON`, or a launcher on a Deck: `GD02_HANDHELD=1`) and
    Android columns; Apply Steam Deck Settings writes the Deck column once.
    Every visual effect defaults off in every column, the original look
    (GD02-130): Bokeh Regular (GH2's own depth of field), particles on,
    shake on, every port effect, Sharper Text and the FPS counter off; the
    columns differ only in window, frame rate, resolution and touch. A saved
    `enhanced.json` keeps its values (only unset or invalid keys take the
    defaults).
  - **Controls**: Touch (`Input::setTouch`; always on on Android; the
    track's lanes on the screen for the fingers, `TrackView::lanes` ->
    `Input::setTouchLanes`; the on-screen buttons, `App::drawTouchButtons`),
    Rock Band guitars (`Input::setRockBand`), XInput gamepads that play
    (`Input::setGamepadPlay`).
  - **Audio / Video Calibration** (gd01's): `audio_offset` is subtracted
    from the watcher's input offset (with GH2's own sync offset) and the
    track is drawn that much later with it (#69, as gd01: the gems reach the
    line when they are heard), `video_offset` draws the track that much
    ahead (`Player::calibratedDrawMs`). GH2's own sync offset moves the
    judging only, as the original's watcher `+0x2c` [C].
  - **Picture**: Internal Resolution draws every frame into an off-screen
    target of that height (`RenderDevice::setInternalHeight`); Sharper Text
    and Sprites decodes and upscales the menus' textures made after it is
    on (`render/image_enhance.*`, `SceneCache::setEnhance`); Particles FX
    (`ParticleRenderer::setEnabled`); Bokeh (None skips GH2's depth of
    field, Stronger focuses nearer and blurs wider, `PostFx::end`); the
    port's post chain after GH2's own (`render/enhanced_fx.*`: bloom,
    cinematic colour, grading, grain, chromatic aberration, ambient
    occlusion, sharpening, Blur on Star Power, FXAA / SSAA / TAA (the camera jittered, `Camera::jitterX`), FSR 1);
    Remove All Effects (gd02's own row, GDALL-002) turns all of them off,
    GH2's bloom, depth of field, noise and colour transform too, and the
    camera shake.
  - **Enhancers**: band shadows, More Lights' pools, beams and fill, Dust
    (`render/enhanced_lights.*`, drawn after the venue's list; the shadow is
    a soft blob until GH2's shadow pass exists, GD02-050), Disable Shaky
    Camera (`CameraDirector::setShake`: the shake still runs, unseen).
  - **User files**: Export (a folder: `GD02-user-settings.json`,
    `GD02-user-progress.json`), Load User Settings (each value checked),
    Load User Progress (`Career::fromJson`, then written); SDL's dialogs, or
    `GD02_DIALOG=<path>` (a folder answers the loads with its files).
  - **Cheats**: No Fail Mode and Autoplay (as `--no-fail` / `--autoplay`),
    Forgiving Hammer-ons and Pull-offs (`Player::setForgivingHopos`: no
    lock after a wrong hammer-on, a HOPO whose fret is held plays itself
    [I: the port's]); Enable Cut Content stays greyed (gd01 has none).
  The PS2's GH2 drew 640 × 448 (gd01's docs); the 360's draws 1280 × 720
  (0x823032C8 sets the back buffer 720 tall, 1280 or 960 wide [C]).
- The still backdrop (`App::menuBackdrop`, gd01's posed band): the second
  venue (small1) loads when the screen enters. Its band runs 45 fixed 33 ms
  steps (1.5 s), from a quarter into the first song of its tier, silent, under
  the venue's chorus light preset, and then nothing updates again (up to 5 s
  more while the singer has not shown). The camera (the owner's rule in
  `docs/guidelines/universal_launcher.md`, gd01's pose as the model) is a still
  close-up of the singer's head, put right of the list's box (0.3 of the
  half width right of the centre, 0.25 up), from the audience's side 0.3
  rad round to one flank, 2.6 x the band's half width away (140..220
  units, never under 110: a close director shot at that moment put the
  camera inside the singer and the shot showed no one, GD02-074), so the
  drummer and the guitarist stand behind and beside the singer [I: the
  port's framing]. The panel darkens the shot slightly. The venue unloads
  when the screen exits. `--walktest enhanced` (twice) and `lose` (after a
  song) check the singer is in the right half of the shot.
- GAMEPADS screen: gd01's panel (layout, rows, flow, live highlight,
  rebinding, per-controller type, the mouse and its "x" that clears a
  binding), in GH2's menu font and colours (`ui/port_draw.*`). It opens with
  the main menu's yellow fret (above) or Enhanced Options > Gamepads; back
  returns where it came from. The help bar's yellow icon is the green one
  recoloured: the disc's `hb_fret3.tex` is an unused placeholder without
  alpha.

### Cheats

- Developer Keyboard Cheats (Enhanced, GD02-045): GH2's development-kit keys
  (`config/cheats.dta` `quick_cheats` keyboard; CheatMgr 0x8235C610 loads
  them, the retail game never enables them). With the row on, a key that is
  not bound to a keyboard control runs its entry (`UiManager::keyCheat`; F-keys
  are KB_F1.. 401..412, digits and characters as typed with Shift). Their
  scripts (`cheats_funcs.dta`) run as GH2's; `{player0 lose}` fails the song,
  `{player0 win <n>}` ends it won [I: the star count is not forced]; debug
  overlays (`rnd show_overlay`) only log. Walk `dev_cheats`.

GH2's long cheats (`config/long_cheats.dta`, in gh2.dta's `(long_cheats
...)`) run as the original's CheatsManager (0x8235B5B0) [C]: every button
pressed (any controller, the joypad's yellow / blue / orange too) goes into
a list of the last 16; a press more than 750 ms after the previous one
starts the list afresh and completes nothing; when the latest presses are a
cheat's buttons its script runs and the list starts afresh. The scripts
themselves check the main menu (`CHEATS_ALLOWED`), set the variables, show
GH2's "CHEAT ENABLED / DISABLED" message and play `cheat` / `cheat_off`.
The codes (G_* = the 360 guitar's frets):

| Cheat (GH2's name) | Code | In gd02 |
|---|---|---|
| Unlock All (saving disabled) | B Y O R Y O B Y B Y B Y B Y B Y | works (`campaign set_all_access`, `$disable_save`) |
| Air Guitar | Y B Y O Y B | works: `$cheat_guitar` is every guitarist's guitar (0x822B6250 [C]), `air_guitar.milo` |
| Performance Mode | B B Y B B O B B | works: the track's and HUD's scripts hide them (the HUD's `on_reset` now runs after its reset, 0x8268E440) |
| Hyper Speed | B O Y O B O Y Y | works: track_speed × 1.5 (0x826967B8 [C]) |
| Flaming Head | Y O Y Y O Y Y O | the code works, nothing burns: the band's particles are STUBs (`gd-backlog.md`) |
| Eyeball Head Crowd | Y O B B B O Y | works (char_objects.dta's crowd `enter`) |
| Monkey Head Crowd | O Y B B Y O B B | works |

(Y yellow, B blue, O orange, R red.) GH2 also names a Horse Head cheat
(`cheat_horse_head_mode`) with no code (cut). Enhanced Options' CHEATS
section lists the seven with GH2's names and toggles the same variables
(`UiManager::setCheat`; Flaming Head greyed); like GH2, cheats are not saved
(the title screen's `reset_all_cheats` turns them off).

### Other

- Leaderboards without Xbox Live shows a port message. Xbox Live calls
  (achievements, leaderboards, marketplace, sign-in) are whitelisted stubs
  (`engine/tests/ui_stubs.txt`).
- PC wording (GD02-154): `scene/pc_strings.cpp` rewrites every string that
  names the Xbox 360, Xbox Live, a console or a storage device, in the five
  languages, as gd-game-01 does; the two Xbox Live loading tips are never
  picked and six GD-Engine tips join every pool. `--selftest` checks that no
  shown string still names them.
- Loading and saving screens hold (GD02-155): `loading_screen`,
  `practice_loading_screen`, `tut_loading_screen`, `meta_loading_screen`,
  `saving_screen`, `normal_save_screen`, `normal_load_screen` and the startup
  load / create screens stay up at least 2 s of UI time, animating, before
  the next screen starts (`UiManager::holdingLoadScreen`), as gd-game-01's
  memory-card rule: the port loads at once, where the Xbox 360 took seconds.
  The quick play walk checks it (`load_hold`).

## Videos (`engine/src/video/`)

The disc's `videos/intro.wmv`, `hmx.wmv`, `wg.wmv` are ASF with WMV3 (VC-1
Main) 720×480 video and WMA v2 44.1 kHz stereo [C data]. MetaPanel
`play_movie` (`0x822A1850` → `0x822A1630`, player `0x82311310`) [C] is a
blocking modal loop, skipped by Start or A, with two extra frames at the end.

gd02 decodes with FFmpeg 7.1.5, built from source (release signature
checked) with only the ASF demuxer and the WMV3 / WMA v2 decoders, LGPL only,
and shipped as shared libraries with `licenses/FFmpeg-LICENSE.LGPL-2.1.txt`
and `FFmpeg-NOTICE.txt` (source link). The mixer's clock drives the pictures;
the YUV planes are converted in our own shader. The pictures are
byte-identical to a reference FFmpeg decode. Built with `GD02_VIDEO=0`, the
videos are skipped. gd02 links FFmpeg directly, so it needs the libraries
next to it to start.

## Tests and development aids

- `--uitest`: 237 `new` objects, 82 panel milos, 357 component names checked
  in reachable handlers.
- `--walktest quickplay|lose|pause|attract|career|career_full|career_song|career_practice|practice|practice_menus|tutorial|tutorial1|tutorial2|tutorial3|options|flaming_head|back|enhanced|cheats|mouse|gamepads|stickyaxis`: drives the menus
  with scripted input and checks the screen order, the score in
  `career.json` and the endgame photo (quickplay), the band's look in
  `career.json` (career: Choose Band > NEW BAND, character / outfit / guitar / skin
  screens; career_full: the first tier, the encore and the store, see
  docs/career_and_store.md), zero unhandled / unknown / script errors, and that every stub
  is whitelisted. quickplay also skips the splashes with a button, pause
  resumes with Start once, back goes main → Options → Audio Settings →
  back → back and checks the main menu's camera and scene are where they
  were. enhanced goes main → Options → Enhanced Options and changes every
  option with the pad (calibration with timed presses, Export / Load with
  `GD02_DIALOG`), checking each one's value, `enhanced.json` and what is in
  effect (`UiHost::enhancedState`: the post chain's passes, particles,
  shake, input, the venue extras' counts), then back → back; cheats
  enters Air Guitar and Hyper Speed's codes at the main menu (on), then Air
  Guitar's again after a pause (off), then sets GH2's cheats from Enhanced
  Options > CHEATS; quickplay and career check the fresh
  `career.json` has The Glitches.
  mouse goes main → Options → Enhanced Options with the mouse alone
  (hover, clicks, a dropdown option, Apply Steam Deck Settings, right
  click, the help bar's BACK);
  gamepads opens GAMEPADS with the keyboard's yellow fret, rebinds the
  keyboard's Whammy to E (saved in `controllers.json`), goes back, then
  clicks the help bar's GAMEPADS; stickyaxis plugs in a virtual adapter
  whose D-pad is an axis resting at -32768 (no left / right press in 2 s;
  moved, one right press). Wave B adds: quickplay / pause / lose check a
  menu sound plays after the song; career checks the band name grows left
  to right, the difficulty screen comes back lit after Back -> Choose Band
  -> the band, and the locked portraits; enhanced (twice) and lose (after
  the song) check the backdrop's band. Not covered: held keys, volume sliders, lefty,
  the credits ending, bonus videos.
- `GD02_UILOG=1`, `GD02_SCREEN=<screen>`, `GD02_SKIP_BOOT=1`,
  `GD02_SKIP_MOVIES=1`, `GD02_DEBUG_MENU=1` (the old song list),
  `GD02_AUTOPLAY=1`, `GD02_SAVE_DIR`, `GD02_SHOTS=<dir>`. `GD02_KEYS` menu
  items are wall-clock (`<ms>:confirm`, `+key` / `-key`, `p2`), song items
  `s<ms>:…`; `<ms>:k<SDL key name>` (`kTab`, `kReturn`, `k1`) is a real
  key and `<ms>:j<SDL button>` (`ja`, `jstart`, `jdpup`) a button of
  `GD02_VIRTUAL_PAD`'s controller, both through the input layer (bindings,
  the frets' menu buttons) instead of straight to the menus;
  `<ms>:j<axis>=<v>` (`jleftx=-20000`, `ja6=0` the controller's own axis 6)
  moves one of its axes; `hover<x>_<y>`, `click<x>_<y>`, `rclick<x>_<y>`
  (menu units), `wheelup` / `wheeldown` are the mouse.
  `GD02_VIRTUAL_PAD=<vid>:<pid>:dpadaxis=<rest>` is a pad whose D-pad is its
  axes 6 / 7, axis 6 resting at `<rest>`. `GD02_INPUTLOG=1` logs every input
  action. `GD02_SAVE_DIR` also holds `controllers.json`.

## Not done

- Sound effects play (docs/audio_and_charts.md section 4) without the
  reverb sends, the ADSR envelopes or the mute cheat (`synth
  set_master_vol`).
- `turn_off_ambient` / `reset_ambient` are no-ops in GH2 too (0x8229FE78 only
  answers them, [C]): the receipt's light is its own milo's.
- Tutorial and practice: see "Training" below.
  The career and the store: docs/career_and_store.md.
- The main menu's words are stacked tightly (re-checked in bug-fix 3: rows
  14 units apart, each `fit_text` 1 into 9 units tall against size 30 ×
  leading 0.7 (Text +0x11c × +0x100, 0x821CFF08), not the glyphs' height):
  BandButton `fit_text`
  kStretched (0x8214C7B0) scales each into its width × height box, the
  height against size × leading (0x821CFF08) while a glyph is size × the
  font's cell height / width tall (0x821CFB28), inside main_buttons.view's
  own (0.55, 1, 1.9) scale. All of it matches the code; not compared with
  a capture of the original yet (Q1).

## Training: practice
- ui/practice.dta: song -> part (guitar / bass or rhythm) -> difficulty ->
  start and end section (`game practice_section_provider`: row 0 full_song,
  then the EVENTS track's `[section x]`, each to the next; rows before the
  start and sections with no gem of the chart inactive; `gamecfg
  get_section_bounds`, `set (practice_sections n)`) -> speed (the song's
  `practice_speeds`, else sound.dta's default_speeds, `0x822cee60`) [C].
- modes.dta's song_block is `song`, or `song_coop` for another part; the mogg
  is played at the speed, the clock at the speed, background silent below
  100% (FINDINGS). The player counts only the sections' gems, `practice_end`
  comes at the end section's end, music_fader fades the music [C].
- The metronome is click_parser (TRIGGERS 24..26) below 100%, the section
  names events_parser (EVENTS, echo) [C]; sounds from sfx/practice_bank.
- The surface is track/surfaces/rosewood_keep.bmp: modes.dta's
  track_surface_override (0x82693620); in the other modes the player's
  character's own bitmap (+0x3c), which the port now also draws [C].
- `--walktest practice`, `practice_menus`, `career_practice`.

## Training: tutorials
- ui/tutorials.dta and tutorial_*.dta run on TutorialPanel (0x8228BCE0 natives):
  play_vo plays sound.dta's streaming_vo events (tutorial/streams/eng/*.mogg) one
  at a time: dropped while the current stream plays, replacing one still
  loading or paused; is_vo_playing is "a stream exists" [C]. The tuner (0x822AD3C8:
  three strums on a held fret tune it, tuning_hit_vo) and the hopo trainer
  (0x822AC4B0: a strum starts a try, each hammer-on / pull-off within 1000 ms the
  next note, s20601..5) read player 0's frets and strums [C].
- Narration in five languages: the file layer puts the language in every
  path's `/eng/` (0x82276048) [C]; the language is the console's (0x82271390 /
  0x82275468: eng fre deu ita esl, others eng) [C]. The port takes the
  system's first preferred language [I]; GD02_LANGUAGE forces it. The menus'
  locale, `{system_language}` textures and venue pictures follow.
- A lesson moves on with next_lesson (same song) or switch_to_song (`game
  exit`, `game load_song`, `game enter`). The lessons hear the gameplay
  through sinks (`add_sink`, everything else exported): player_matcher<n> gets
  gem_hit_callback ($slot $hopoable $hopoed, 0x822E2748), gem_miss_callback
  ($slot_hit $real_slot $timing_error, 0x822E2B10) and gem_pass_callback
  (0x822E2FD0), the hopo / swingAtHopo handlers' hopo_callback and
  swingAtHopo_callback; player<n> held_note_released_callback, and player.dta's
  handlers whammy / star / phrase callbacks; `game add_sink x star_power_start`
  the Star Power start and stop [C]. A new song starts with no sinks.
- Star Power natives: fill_star_power, empty_star_power, set_star_power,
  set_star_power_deploy_rate, set_star_power_phrase_boost,
  set_whammystarpowerenabled, set_mercuryswitchenabled (0x822C7060) [C].
- `options set_mute_fx`: get_fx_volume then answers -96 dB (0x822B0F08) [C];
  UILabel set_wrap_width sets the Text's wrap [C]; kTaskTutorialSeconds runs
  while the panel is not paused.
- The lessons pause the beatmatch (`beatmatch set_paused`, 0x822CECC0 ->
  0x822E1F30) around their voice-overs: that turns each player's controller
  off, so a strum there is no overstrum (the port took it as one and muted the
  guitar track until the next hit, #123) [C]; the frets held meanwhile reach
  the player when it is on again [I]. modes.dta's `(tutorial
  (crowd_rating_active FALSE))`: a tutorial cannot fail (it went to
  lose_screen) [C]. `{x animate (loop a b)}` (0x821E8EC8) plays its range over
  and over (the lessons' pulsing `t1_highlights.view`) [C].
- `--walktest tutorial` (pause and quit; lesson 2 timed out with nothing
  played: no fail, three strums with the beatmatch paused dropped, the
  highlights looping), `tutorial1` (the 6 lessons of the
  first, charts 102..105), `tutorial2` (202..204: Star Power, whammy, wail),
  `tutorial3` (205, 206: hammer-ons and pull-offs).

## Volumes
`options set band_volume_idx ...` reach the song or preview at once
(0x822B0F40 -> 0x822CE830 / 0x822CE938): the mixer's part volumes. The options
screens set them on the way back; the pause screen's during a song.

