# Changelog: gd-game-01 (gd01)

All notable changes for players. Versions follow SemVer; release tags are
`gd-game-01/vX.Y.Z`. The release workflow publishes the section whose heading
matches the tag's version.

## [Unreleased]

## [1.1.17] - 2026-12-13

### Added
- Enhanced Options > Controls: Audio Offset and Video Offset rows, under Reset Calibration, to set your setup's delay by hand (-300 to 500 ms) when the calibration is hard to get right. Left / Right change it by 1 ms; Select switches to 10 ms steps (double arrows) and back; with the mouse or touch, click an arrow.

### Fixed
- Going back to the menus and into another song no longer keeps the last character's HUD picture and highway surface in graphics memory (about 0.3 MB more each time the guitarist changed).
- A PS3 Guitar Hero guitar (or a Santroller in PS3 Guitar Hero mode) no longer has its yellow and blue frets swapped: it now plays like an Xbox 360 guitar. If you had rebound them by hand in Gamepads, reset that guitar's bindings to the defaults.

## [1.1.16] - 2026-11-29

### Added
- Custom Songs: play songs from your other installed Guitar Hero and Rock Band games, picked from a Custom Songs list on the quick-play setlist with a preview as you browse. Their audio now streams from the disc as the song plays, instead of a long conversion when you choose the song.

## [1.1.15] - 2026-11-21

### Added
- Hear the Songs: listen to Guitar Hero's soundtrack previews from the launcher.

## [1.1.14] - 2026-11-16

### Added
- Song Speed (50-200 %, the pitch kept) and Track Speed (0.5-3.5x) in Enhanced > Cheats & Enhancers.
- CHD disc images (.chd) next to .iso (#112).
- Starts in full screen when RecompLauncher opens it in Big Picture mode.

### Fixed
- The tutorials' pause menu works with the guitar, gamepad and keyboard, and shows the cursor on the mouse (#98).
- Require Strum no longer stops working after using a guitar's d-pad in the menus (#98).

## [1.1.13] - 2026-11-13

### Fixed
- The shop: pressing Up on the first item now goes to the last one instead of showing "_shop_desc" and $0 (#100).
- Menus no longer keep scrolling by themselves after changing "Bind to" on the Gamepads screen (#100).
- Venues, characters and menus now free their graphics memory when they close (local backend) (#100).
- The intro video's sound no longer pops (#79).
- The mouse cursor shows only in the menus and hides during songs or when a guitar, gamepad or key is used; no white pixels around the bottom buttons; the tutorial's dark background covers the whole screen; one Back button (the original); characters can be picked with the mouse; the menu highlight follows the mouse only over the items (#98).
- Restart Now (Enhanced > backends) starts the game again from its start, with the controllers working.


## [1.1.12] - 2026-11-10

### Added
- Enhanced: a new Accessibility section (before Cheats) with Easy Chords: a chord counts when you press any of its frets (#67). Off by default.
- Enhanced > Performance & Graphics: Disable Menu Transitions (off by default) (#76).
- The band name can be typed on the keyboard (#76).

### Fixed
- Mouse: one highlight at a time when hovering the help bar; hovering a song lights its row; the Enhanced menu has one Back; the backend label no longer sits on SELECT; smooth help bar boxes; Sharper Text & Sprites makes the menu fonts crisper (#76).
- True HDR in Steam Deck Gaming Mode through the Vulkan backend; the reason for falling back is logged and shown (#80).
- The guitar's mute when a sustain is let go early matches GH1 exactly, now guarded by a self-test (#77).

## [1.1.11] - 2026-11-09

### Added
- Enhanced > Performance & Graphics: Graphics Backend (local, SDL3, Vulkan, OpenGL3) and Audio Backend (local, miniaudio, OpenAL, FAudio), the first two rows of the section; local (the game as before) is the default.
- Changing a backend asks Restart Now or Later; Restart Now starts the game again on the new backend, straight back to Enhanced Settings.
- Enhanced Settings shows the graphics and audio backends in use above the FPS counter.

### Fixed
- Windows: a disc in a folder or with a name outside the system's code page (accents, other alphabets) loads; the launcher recognised it but the game could not open it.

## [1.1.10] - 2026-11-05

### Added
- Max FPS: 144 (#57).
- Enhanced > Reset Calibration: sets the audio and video delays back to 0 ms (#47).
- The help bar's buttons light up under the mouse (#51).

### Fixed
- A whammy key or button held on a long note now holds the bar down, a steady bend like a guitar's lever, instead of wobbling (#56).
- The main menu's GAMEPADS button opens GAMEPADS on a click (#51).
- The mouse wheel in lists (Enhanced Settings) no longer jumps back when the mouse moves slightly (#51).

### Removed
- The MODS item in the main menu's help bar (mods will be handled outside the game); the help bar stays evenly spaced.

## [1.1.9] - 2026-11-03

### Fixed
- Menu characters cast their shadow from the menu's shadow light, as in the original.
- Controller messages no longer mention console controller ports.

### Tests
- New walks: the Unlock Shop purchase and the campaign's final song (win screens, Battle Axe, cash award); the gamepad Detect walk clicks the right list entry again.

## [1.1.8] - 2026-11-01

### Added
- Android: shake the phone to whammy (patch by shenbolado1, issue #42).
- Upscaling Quality > Native (DLAA): DLSS 4 or FSR 3.1 as anti-aliasing at full resolution (issue #40).
- Santroller guitars are detected as guitars (issue #28).
- gd01.log in the save folder on Windows, with a crash line, for bug reports.
- Android: Shake for Whammy checkbox in Enhanced Settings.
- Walk song_end: a whole song on autoplay through to the results.

### Fixed
- Android: lens flares no longer shine through walls and the band (issue #31).
- The game no longer waits forever for the guitarist's win clip after a song (safety for issue #43).
- DLSS 4 is no longer offered on builds without it (the Windows release).

## [1.1.7] - 2026-10-29

**Universal menus: a new GAMEPADS screen, a new Enhanced Settings menu, and
every screen works with any controller, the mouse and touch.**

### Changed
- GAMEPADS now opens with the yellow fret on the main menu, as in every game.
- Color Grading (now with Sepia), Sharpening and Disable Shaky Camera are back
  in Enhanced Settings.

### Added
- GAMEPADS is rebuilt as the universal Gamepad menu: four player boxes
  (Guitar Hero has two players; 3 and 4 are shown unavailable). Click
  "Player 2" to turn player 2 on or off. Each player picks an
  **Instrument** (5 Fret Guitar, Gamepad, Generic MIDI) and the device it is
  **bound to** (the keyboard, any gamepad or guitar, any MIDI device, or
  "Detect": press a button on the device you want). **Customize inputs**
  shows the device's buttons in two slots each, with Require Strum and Reset;
  **Save** or **Discard** finishes. **Export** / **Import** save and load all
  your controller settings as a file.
- Generic MIDI input (Linux, Windows, macOS): any MIDI keyboard, drum pad or
  MIDI guitar can play once you bind its notes. Not on Android yet.
- Enhanced Settings is rebuilt as the universal Enhanced menu: **Modes**
  buttons set many options at once (Steam Deck, Original Feel, Clean Image,
  Max Out (Full HD), Max Out (4K), Rocking on a Budget, Good Old Days, in
  sepia at the PS2's resolution); finer levels for the effects (Bloom
  Original / 2x / 3x; Film Grain, Ambient Occlusion and Blur on Star Power up
  to Stronger; Chromatic Aberration in levels; More Lights and Dust at
  1.5x / 2x / 2.5x; Particles 2x; Max FPS Unlimited); a scrollbar; Back, Export and Import buttons; the band shot in
  a medium venue with the singer in focus and the guitarist and drummer
  behind him, showing every change at once.
- The help bar adds the buttons a screen is missing (CONFIRM, BACK, START on
  the band name, UP / DOWN) in the original's style; all of them are
  clickable (the UP / DOWN button: its upper half is up, its lower half
  down).
- Enhanced Settings > HDR (None, Emulated, True HDR; None is the default and
  the original image, unchanged). Emulated renders the venue and the band in
  floating point, so lights and glows keep their full brightness, with an
  automatic exposure and a filmic (ACES) tone map for any screen; True HDR
  shows the same on an HDR display (Windows; Linux on a Wayland desktop whose
  graphics driver offers an scRGB or PQ surface), menus and the HUD at the
  screen's paper white. True HDR takes effect when the game starts; where it
  cannot run (macOS, Android, X11, the Steam Deck, HDR off on the display),
  Emulated is used and the help box says why. Max Out sets Emulated.

### Changed
- New default controls. Keyboard: frets 1-5 (or F1-F5), arrows for menus and
  strumming, Enter is Start (and still selects in the menus), Tab is Select
  and Star Power, Shift is the whammy. Gamepad: L2 / L1 / R1 / R2 / Cross,
  d-pad, either stick for the whammy. A key or button bound to two things
  (Up is menu Up and Strum Up) acts once, never twice and never missed.
  Esc / Backspace and the arrows always work the menus. Your own bindings
  from 1.1.6 are kept.
- XInput gamepads and Rock Band guitars always play: their switches are
  gone. Touch is on by default only on the Steam Deck and Android.
- Every enhanced effect now starts off (the original look); settings saved
  by 1.1.6 keep their meaning in the new levels.
- Enhanced Settings and GAMEPADS open at once: no screen transition, and the
  band shot behind Enhanced Settings is loaded at startup. They used to take
  about a second to appear.

### Removed
- Add Fog to the Ground (Experimental) and Anamorphic Light Streaks are gone
  from Enhanced Settings. Saved or imported settings that still have them
  load normally.

### Fixed
- Logos, the intro movie and the credits skip with green, red, Enter, Start,
  a click or a tap (the credits used to need Back; the movie ignored red and
  the mouse).
- NAME YOUR BAND: any up / down (arrows, d-pad, strum bar) changes the
  letter, green takes it, and Start or Enter always accepts the name.

## [1.1.6] - 2026-10-28

**The guitarist moves freely again, as in the original.**

### Fixed
- The lead guitarist is no longer pulled back to his spot. An extra
  correction that the original does not have kept easing him back to the
  walk spot every frame, and he jumped back to it at camera cuts, so a
  spin or a walk could look like a force was dragging him to one point.
  As in the original, he now stays where a walk ends, and only straightens
  up when his next move is about to start.
- Spins and other moves that turn around now finish the whole turn instead
  of stopping part way.
- Snapping a move to the beat no longer moves or turns the guitarist.
- Walks pick their stop move the way the original does.
- Face-off guitarists keep their spot the way the original does.

## [1.1.5] - 2026-10-28

**The band moves as in the original, and notes only count once the song starts.**

### Fixed
- Band movement, checked again against the original game:
  - Each venue now only allows the moves the original allows there (some
    Star Power, intro and win moves are left out in the basement, the small
    clubs, the theatre, the festival or the arena), and only the moves of the
    song's tempo; walking moves only where the venue allows walks.
  - The guitarist plays his "doing badly" moves whenever the rock meter is
    below 20%, even before he starts playing (face-off: when well behind the
    other player), and no longer changes moves when a wail or a solo ends.
  - The guitarist slows down and speeds up with the songs that ask for it
    (7 songs), like the rest of the band.
  - The drummer and keyboard player keep time with the bar, so in songs with
    3/4, 5/4 or 7/4 bars they no longer drift off the beat.
  - The career's final win plays its own celebration move again.
  - Star Power moves no longer cut in while one is still blending out.
  - Face-off: only the drummer is on stage with the two guitarists.
- Strumming or fretting during the venue intro no longer plays miss sounds
  or counts as a mistake: as in the original, the guitar is only read once
  the song starts (the highway is fully out by then). Frets held at that
  moment count.
- The song clock now allows for the audio device's buffer (about 20 ms), so
  notes heard and notes judged line up better; the hit window itself is the
  original's (±100 ms strums, −40..+160 ms hammer-ons and pull-offs).
- After the win explosion, the highway pieces disappear once the explosion
  is over instead of staying on screen (wide screens).

## [1.1.4] - 2026-10-28

### Fixed
- Enter on the keyboard finishes a name (band name, high score) like Start;
  before, it only added another letter and Start was Tab.

## [1.1.3] - 2026-10-25

**Lefty Flip works, and PS2 guitars on adapters play as guitars.**

### Fixed
- Lefty Flip (Options > Game Settings, per player) did nothing. As in the
  original: the highway is mirrored (green on the right, the gems, tails,
  fret buttons and hit effects too), a gamepad's frets take the original's
  lefty order (Cross, R2, R1, L1, L2), and a guitar's strum moves the menus
  the other way. Touch lanes follow the mirrored highway. (#15)
- Game Settings (Lefty Flip, the band / guitar / sound effects volumes,
  stereo) were not saved: they were lost when the game restarted. Leaving the
  screen now saves them, as in the original.
- PS2 guitars on USB adapters that say they are a PlayStation 3 pad played
  like a gamepad (each fret strummed, the strum bar did nothing). GAMEPADS has
  a **Type** for each controller: Auto, Gamepad, PS2 guitar (adapter), Xbox
  guitar or Rock Band guitar. Choose "PS2 guitar (adapter)" and the guitar
  plays with its strum bar, with the original's PS2 guitar buttons. It is
  remembered for that controller.

### Added
- The version (e.g. "v1.1.3") in the top-right corner of the main title
  screen.
- A controller report for bug reports: GAMEPADS writes
  `controllers-report.txt` in the save folder (its path is shown on the
  screen) with every controller's name, USB id, SDL mapping, type, player and
  buttons, and the last raw button / axis presses.

### Removed
- "Replace Textures" in Enhanced Settings (never built; dropped from the
  roadmap).

## [1.1.2] - 2026-10-25

**macOS: the black screen is fixed.** On Macs, songs, venues and the
Enhanced Settings menu showed a black screen while the menus and the highway
still drew. They now show the full venue, band and lighting. Windows, Linux,
Steam Deck and Android players see no change.

### Fixed
- macOS: the venue, the band and the 3D scenes (in a song and behind
  Enhanced Settings) were black. One post-processing shader ("super fog") used
  a name Apple's OpenGL compiler reserves, so the whole effects chain failed
  to start and the scene was never shown. The shader is fixed, and if an
  effects shader ever fails to compile on a graphics driver again, the game
  now draws the scene without effects instead of a black screen.

### Added
- `--shadertest`: compiles every shader on this computer's graphics driver
  and reports any that fail (no game data needed). The macOS local build runs
  it before packaging.

## [1.1.1] - 2026-10-23

### Added
- Touch: on-screen Up / Down / START buttons at the right edge of the menus
  and a pause button in a song. By default they appear once you touch the
  screen, and hide again when a keyboard or controller is used.
- Touch: two-finger swipes move up and down in the menus; in a song, swipe
  up deploys Star Power and swipe down pauses (both can be changed).
- The touch screen is listed in GAMEPADS ("Touch Screen", always P1), with
  its settings: on-screen buttons (when touched / always / off), each swipe
  (Star Power / pause / nothing) and the pause corner (top right / top left /
  none).
- Controllers SDL has no mapping for get a generic one, so every connected
  controller shows in GAMEPADS and can be set up there.
- Linux and Steam Deck downloads add the game, with its icon, to the
  desktop's application menu on the first start, so the window and taskbar
  show the icon (set `GD01_NO_DESKTOP_ENTRY=1` to skip). This replaces
  `add-to-app-menu.sh`.

### Fixed
- One press counted two or three times in the menus (most visible on the
  Steam Deck): a controller seen twice (the device and Steam's virtual copy),
  or Steam's desktop layout typing Enter for A, now acts once.
- The Steam Deck's controls missing when the game is started from Steam:
  Steam's virtual gamepad is now used when Steam hides the real one.
- In the menus a tap clicks when the finger lifts and only if it did not
  slide, so swipes no longer click by accident.
- GAMEPADS fits more controllers (the rows shrink instead of running into the
  live input box).
- Icons: the small sizes (taskbar, title bar, file lists, launchers) show the
  badge's centre so the letters stay readable; the Windows icon uses classic
  bitmaps; the Android adaptive icon fills its shape without a black ring.

### Changed
- Android: touch controls are always on (a phone may have no other control).
- Texts: "GD01" in the loading, save and splash texts is now "GD-Engine", and
  "BRACA DEVELOPER" is now "GD-Engine Devs".
- The splash line says "free and source-available" (the licence is not an
  open-source one).
- The credits: the GH1RE project's developers (mbracali, Anthropic Claude),
  the open-source thanks, the beta testers (now with Viajor, ogabrielluiz and
  Arthur Brum) and the original heroes, before the original game's credits.

## [1.1.0] - 2026-10-23

### Added
- The Guitar Dream Engine icon: on the Windows `.exe`, the macOS app, the
  Android launcher (adaptive on Android 8+), the game window and the first
  screen. The Linux and Steam Deck downloads include `gd01.png` and
  `add-to-app-menu.sh` (adds the game, with its icon, to the app menu).
- Steam Deck download (`gd01-<version>-steamdeck.tar.gz`): built in Valve's
  Steam Runtime, so it runs from Game Mode as a non-Steam game; starts with
  the handheld settings; finds an `.iso` copied into its folder by itself.
- Every download starts with settings tuned for its system (see the README,
  "Default settings").
- Bloom has a Medium level.
- A `.iso` next to the program is used automatically on the first start.

### Changed
- Steam Deck Mode is now a button, "Apply Steam Deck Settings": it sets every
  option to the handheld values once, and nothing is locked afterwards.
- Every controller drives the menus: a second gamepad, a guitar or the
  keyboard can select, not just player 1's.
- On screens with nothing to choose ("press any button", the boot logos), a
  click or a tap continues; on a phone the touch screen is enough.
- An option with only two values is a check box ("Forgiving Hammer-ons &
  Pull-offs").
- The Android app's version now follows the game's (1.1.0), so new
  versions install as updates over the old one.

### Kept
- The Glitches, the ninth band with everything unlocked, is in every
  download (Choose Band / Load Band).

## [1.0.0] - 2026-10-23

First release of Guitar Hero (PS2) on Guitar Dream Engine.

### Added
- Easy start: download, extract, run, then click the window (or press
  Enter) and pick your Guitar Hero (PS2) `.iso`. Dropping the file on the
  window still works, and the game remembers it.
- The Linux download runs on any distribution from 2022 on, with nothing
  to install (SDL3 is included).
- The Android app is signed with the project's release key, so later
  versions install as updates.

### Changed
- The program is now called `gd01` (Guitar Dream Engine, game 01); it was
  `gh1re`. Saves and settings move to the `gd-engine/gd01` folder and are
  copied from the old `gh1re` folder on the first start. On Android the app
  is now `io.github.mbracali.gd01` ("GD Engine 01") and installs beside the old one.
- Developer variables are `GD01_*`; the old `GH1RE_*` names still work for now.
- NVIDIA DLSS is no longer bundled with the source: `tools/fetch_dlss.sh`
  downloads it from NVIDIA. Builds without it fall back to FSR 3.1 / FSR 1.

### Also added
- The credits start with the Guitar Dream Engine attribution.
- Every download carries the licence (`LICENSE`, `LICENSE-ADDITIONAL-TERMS.md`)
  and the third-party licences.

### Already in the engine at import
- Career (6 tiers, store, unlocks), Quickplay, two-player, tutorials, 47 songs
  on the original highway, venues, band, crowd, camera and lighting from the
  user's disc.
- Original gameplay rules: hit window, hammer-ons and pull-offs (with an
  optional Forgiving mode), scoring, Star Power, rock meter.
- Enhanced settings: high resolutions and frame rates, AI upscaling (FSR 1,
  FSR 3.1, DLSS), post-processing (bloom, fog, colour grading, film grain,
  Star Power blur and more), controller mapping, guitar controllers, touch.
- Linux, Windows, macOS (untested) and Android builds.
