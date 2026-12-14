# Changelog: gd-game-02 (gd02)

All notable changes for players. Versions follow SemVer; release tags are
`gd-game-02/vX.Y.Z`. The release workflow publishes the section whose heading
matches the tag's version. Nothing is released yet.

## [Unreleased]

## [1.1.19] - 2026-12-13

### Added
- Enhanced Options > Controls: Audio Offset and Video Offset rows, under Reset Calibration, to set your setup's delay by hand (-300 to 500 ms) when the calibration is hard to get right. Left / Right change it by 1 ms; Select switches to 10 ms steps (double arrows) and back; with the mouse or touch, click an arrow.

### Fixed
- A PS3 Guitar Hero guitar (or a Santroller in PS3 Guitar Hero mode) no longer has its yellow and blue frets swapped: it now plays like an Xbox 360 guitar. If you had rebound them by hand in Gamepads, reset that guitar's bindings to the defaults.

## [1.1.18] - 2026-11-29

### Added
- Custom Songs: play songs from your other installed Guitar Hero and Rock Band games, picked from the Custom Songs overlay on the quick-play setlist, with the band on stage and a preview as you browse.

## [1.1.17] - 2026-11-21

### Fixed
- Enhanced > HDR (Emulated / True HDR) and Cinematic Color no longer make the stages darker than the original during songs (#115).

## [1.1.16] - 2026-11-16

### Added
- Song Speed (50-200 %, the pitch kept) and Track Speed (0.5-3.5x) in Enhanced > Cheats & Enhancers.
- CHD disc images (.chd) next to .iso (#112).
- Starts in full screen when RecompLauncher opens it in Big Picture mode.

### Fixed
- The More Stats screen and the panels after a song are no longer darker than the original (#115).
- Songs played with Enhanced Autoplay no longer save records, stars, gold stars, cash or high scores (#104).
- The store: pressing Up on the first item goes to the last one.

## [1.1.15] - 2026-11-13

### Fixed
- Characters no longer look partly transparent on Vulkan and on Windows; Izzy Sparks and Pandora are lit like the others.
- Character select no longer stutters when moving between characters.
- The gauges and meters disappear when a song ends.
- Long song names in the setlist stay on one line and no longer run into the stars.
- Developer Keyboard Cheats' help lists every key, with Shift for the capital ones (#103).
- Restart Now (Enhanced > backends) starts the game again from its start, with the controllers working.


## [1.1.14] - 2026-11-10

### Added
- Enhanced: a new Accessibility section (before Cheats) with Easy Chords: a chord counts when you press any of its frets (#67). Off by default.


### Fixed
- Enhanced > Audio / Video Calibration with a large audio delay (wireless headphones, a TV soundbar): the highway now moves with the timing, as in gd01, so the notes reach the line when you hear them and register when played then (#69). With no calibration nothing changes.

## [1.1.13] - 2026-11-09

### Added
- Enhanced > Performance & Graphics: Audio Backend (local, miniaudio, OpenAL, FAudio) and Graphics Backend, now selectable, the first two rows of the section; local (the game as before) is the default, and a backend that cannot start falls back to local.
- Changing a backend asks Restart Now or Later; Restart Now starts the game again on the new backend, straight back to Enhanced Options.
- Enhanced Options shows the graphics and audio backends in use above the FPS counter.

### Fixed
- Windows: a disc in a folder or with a name outside the system's code page (accents, other alphabets) loads; the launcher recognised it but the game could not open it.

## [1.1.12] - 2026-11-05

### Fixed
- Android: songs no longer drop to 10-15 fps on phones whose graphics drivers stall on buffer updates (#55).
- The mouse wheel in lists no longer jumps back when the mouse moves slightly (#51).
- Career: Free Bird, the tour's last encore, asks its three "are you sure?" letters again before it starts.
- End-of-song stats: SP Phrases shows phrases captured out of phrases played, as in GH2.
- Unplugging the controller mid-song pauses the game with GH2's "connect a Guitar Controller" message (when the keyboard is set to the other player).
- Quick play: the last setlist no longer says to play Career Mode for more songs when every setlist is already open.
- Stage light beams are drawn per pixel as in GH2's shader: they fade softly where they meet the stage and are no longer cut off by the drum kit or props in front of them.
- Button presses are timed once per frame, as on the Xbox 360 (two strums in one frame count as one).
- X-Stream: a bass strum in the one spot GH2 ignores (302 s) is no longer an overstrum.
- Hair swings at the original's speed at any frame rate (it moved twice as fast at 120 FPS), and its strands twist as in GH2.
- Goth and rockabilly characters' eyes look somewhere new after some blinks, as in GH2.
- Letting go of a big note's sustain right away plays the crowd's "blew it" sound again, as in GH2 (a missed big note stays silent).

### Added
- Max FPS: 144 (#57).
- Enhanced > Reset Calibration: sets the audio and video delays back to 0 ms (#47).
- Enhanced > Developer Keyboard Cheats: GH2's own debug keys from its development kit (e.g. p autoplay, l lose, c next camera, h hide the HUD).

### Changed
- PC wording instead of Xbox 360, Xbox Live, console and storage-device text, in all five languages; the Xbox Live loading tips are replaced by GD-Engine tips, as in Guitar Hero.
- Loading and saving screens stay up at least 2 seconds with their animation, so the tips can be read, as in Guitar Hero.

## [0.1.11] - 2026-11-03

### Fixed
- Whammy on a sustain now bends the guitar's sound.
- Character select: the door stays closed until the character kicks it open.
- Models no longer pick up another model's mesh or texture after menus free scenes.
- Name your band: the page no longer jumps when leaving with a long name.
- Career venue select: the map scrolls to the chosen venue and the venue gets its highlight (the script's `$frame` was not read as a value).
- Name your band: the name keeps its size while typing, shrinking only past 8 letters as in the original.
- The Glitches counts as having passed every tour song: the career difficulty screen shows its songs.
- Quick play after a career song plays in the song's own venue (the venue's world was never unloaded); a venue no band has unlocked falls back as in the original.

## [0.1.10] - 2026-11-02

### Added
- Face-off: the guitarist plays the bad clips when the opponent's lead is over the original's limit and growing.
- Hair: the soft band of inside-sphere and outside-cylinder collisions.

### Fixed
- Venue select: older venues can be picked again (focus skipped hidden buttons, the original only skips disabled ones).

### Fixed
- After RESTART the track's streak flash and the HUD's peak message keep working.
- Spotlight beams point where the original's do (they shine along the
  light's own axis, follow their targets and bones, and sit under moving
  rigs), and floor spots and lens discs have the original's size and place.
- Glows, flames and smoke planes on the venues turn to the camera again.
- Spotlight beams glow as the Xbox 360's shader lights them: brightest at the
  lamp, fading over the beam, stronger the more you look along them.
- The circles some spotlights throw on the stage follow those lights.

### Added
- The help bar's dark boxes around each button and label.
- Type letters into a band's name on the keyboard (space and backspace too).
- The band and guitar volumes change at once, also on the pause screen.
- The Flaming Head cheat burns, and the guitarist's hands catch fire in a solo
  at the top of the Rock Meter, with the original's particle effects.
- The band's shadows in the spotlights' pools on the stage.
- Long hair collides with the shoulders and the head.
- Practice mode, as on the Xbox 360: pick the song, the part, the difficulty,
  a start and an end section and a speed. Below 100% the song is slowed
  (its pitch drops, as in the original), only your part is heard and a click
  track keeps time; the section names show as you play, and you can change
  speed or section from the pause and end menus.
- The track wears your character's own surface picture, and rosewood in
  practice and the tutorials, as on the Xbox 360.
- The "blew a big note" crowd sound.
- The tutorials: all three, with their narration, the tuner and the hammer-on
  and pull-off trainer, in the five languages of the disc. The game now
  follows your system's language (English, French, German, Italian or
  Spanish), as the original follows the console's.

## [0.1.9] - 2026-10-30

**The whammy bar fattens sustain tails again, as in the original.**

### Fixed
- Whammying a held sustain now makes its tail swell, as on the Xbox 360:
  the tail widens up to four times as the bar goes down and the bulges run
  down the tail as you wave it, then it settles back once you let go. The
  tail used to get thinner instead. A Star Power phrase's tail and its glow
  line fade to their whammy colours (and its sparks grow) over a few frames,
  as the original, instead of switching at once. This works the same with
  an analog whammy bar, a gamepad stick, a MIDI controller and a whammy key
  or button.

## [0.1.8] - 2026-10-29

**Universal menus: a new GAMEPADS screen, a new Enhanced Options menu, and
every screen works with any controller, the mouse and touch.**

### Added
- GAMEPADS is rebuilt as the universal Gamepad menu (the yellow fret on the
  main menu, or Enhanced Options > Gamepads): four player boxes (Guitar Hero
  II has two players; 3 and 4 are shown unavailable). Click "Player 2" to
  turn player 2 on or off. Each player picks an **Instrument** (5 Fret
  Guitar, Gamepad, Generic MIDI) and the device it is **bound to** (the
  keyboard, any gamepad or guitar, any MIDI device, or "Detect": press a
  button on the device you want). **Customize inputs** shows the device's
  buttons in two slots each, with Require Strum, the controller type (Xbox
  360 guitar, old Xbox layout, PS2 adapter, Rock Band, gamepad) and Reset;
  **Save** or **Discard** finishes. **Export** / **Import** save and load all
  your controller settings as a file.
- Generic MIDI input (Linux, Windows, macOS): any MIDI keyboard, drum pad or
  MIDI guitar can play once you bind its notes. Not on Android yet.
- Enhanced Options is rebuilt as the universal Enhanced menu: **Modes**
  buttons set many options at once (Steam Deck, Original Feel, Clean Image,
  Max Out (Full HD), Max Out (4K), Rocking on a Budget, Good Old Days, in
  sepia at the PS2's resolution); finer levels for the effects (Bokeh in
  five levels; Bloom Original / 2x / 3x; Film Grain, Ambient Occlusion and
  Blur on Star Power up to Stronger; Chromatic Aberration in levels; More
  Lights and Dust at 1.5x / 2x / 2.5x; Particles 2x; Max FPS Unlimited; Color Grading Sepia); every section can be folded;
  a scrollbar; Back, Export and Import buttons.
- The help bar adds the buttons a screen is missing (SELECT, BACK, START on
  the band name, UP / DOWN) in the original's style; all of them are
  clickable (the UP / DOWN button: its upper half is up, its lower half
  down).
- Enhanced Options > HDR (None, Emulated, True HDR; None is the default and
  the original image, unchanged), as in Guitar Hero 1.1.7. Emulated keeps
  the world in floating point (Guitar Hero II's own HDR buffer, its depth of
  field and its pass's result no longer clamp at 1.0), with an automatic
  exposure and a filmic (ACES) tone map for any screen; True HDR shows the
  same on an HDR display (Windows; Linux on a Wayland desktop whose graphics
  driver offers an scRGB or PQ surface), menus and the HUD at the screen's
  paper white. True HDR takes effect when the game starts; where it cannot
  run (macOS, Android, X11, the Steam Deck, HDR off on the display),
  Emulated is used and the help box says why. Max Out sets Emulated; Remove
  All Effects turns it off.

### Changed
- New default controls. Keyboard: frets 1-5 (or F1-F5), arrows for menus and
  strumming, Enter is Start (it still selects in the menus and pauses a
  song), Tab is Select and Star Power, Shift is the whammy. Gamepad: LT / LB
  / RB / RT / A, d-pad, either stick for the whammy, A selects and B goes
  back in the menus. A key or button bound to two things (Up is menu Up and
  Strum Up) acts once, never twice and never missed. Esc / Backspace and the
  arrows always work the menus. Your own bindings from 0.1.7 are kept.
- XInput gamepads and Rock Band guitars always play: their switches are
  gone. Touch is on by default only on the Steam Deck and Android.
- Every enhanced effect still starts off (the original look); settings saved
  by 0.1.7 keep their meaning in the new levels.
- Enhanced Options and GAMEPADS open at once: no screen transition, and the
  venue shot behind Enhanced Options is loaded at startup (after a song it
  fades in a moment after the menu appears). They used to take about a
  second to appear.

### Removed
- Add Fog to the Ground (Experimental) and Anamorphic Light Streaks are gone
  from Enhanced Options. Saved or imported settings that still have them
  load normally.

### Fixed
- Movies and the credits skip with green, red, Enter, Start, a click or a
  tap (the credits used to need Back; movies ignored red and the mouse).
- NAME YOUR BAND: any up / down (arrows, d-pad, strum bar) changes the
  letter once, green takes it, and Start or Enter always accepts the name.

## [0.1.7] - 2026-10-29

### Added
- Enhanced Options now has every Guitar Hero (gd-game-01) Enhanced Setting
  that fits Guitar Hero II: Apply Steam Deck Settings, touch controls (lanes
  on the highway and on-screen buttons), Rock Band guitars, XInput
  gamepads, Audio / Video Calibration, Sharper Text and Sprites,
  anti-aliasing (FXAA, SSAA, TAA), FSR 1 upscaling, Bokeh, particles,
  bloom, Cinematic Color, Color Grading, film grain, chromatic aberration,
  light streaks, ambient occlusion, sharpening, Blur on Star Power, band
  shadows, More Lights on Venues, dust in the light beams, ground fog (Low,
  Full, Super Fog), Disable Shaky Camera, Export / Load User Files, and the
  No Fail, Autoplay and Forgiving Hammer-ons cheats.
- Remove All Effects: one switch that turns every effect off, the original
  game's own glow, depth of field and filters too.
- Each download starts with its system's settings (desktop, Steam Deck,
  Android): window, frame rate, resolution and touch.

### Changed
- Enhanced Options start with the original Guitar Hero II look: every added
  effect (bloom, Cinematic Color, film grain, chromatic aberration, ambient
  occlusion, sharpening, Blur on Star Power, band shadows, More Lights,
  dust, ground fog, Sharper Text, the FPS counter) is off and Bokeh is
  Regular; turn them on in Enhanced Options. Settings you saved are kept.

## [0.1.6] - 2026-10-28

### Fixed
- Song start as in Guitar Hero II: the venue plays its intro shot first, then
  the fretboard extends with the original's sounds, then the music starts.
- The venue intro camera moves from the first frame when a song is started
  from the menus (it stood still until the fretboard appeared).
- Venue cameras frame their shots as Guitar Hero II does: they look at the
  band with the shot's own tilt and slide sideways to put it where the shot
  wants it, and camera paths start from the shot's first keyframe. Stone
  Henge's intro is no longer upside down (the crowd "hanging from the sky"),
  the arena's intro no longer flies under the floor, and every other shot
  frames the band where the original does.
- Venue animations that move along curves (paper planes, flash pots, swinging
  lights and more) follow their smooth paths instead of straight lines.
- Star Power: completing a phrase sets off the lightning over the frets again,
  and Star Power sustains glow blue again (the solid tails hid the glow).
- Sustain tails are solid instead of translucent; a wrong note and Star Power
  play their sounds.
- Guitar and bass necks no longer have see-through parts (Gibson Flying V and
  others).
- Career: Strutter on Medium (and other songs) no longer crash; the career
  screens are no longer darker than they should be.
- Menus: a band name grows from left to right instead of piling up its
  letters; Credits sits in its row; menu sounds are no longer silenced after
  a song; the strum icon is no longer cut in half; the Enhanced menu always
  shows the band.
- Character select: the door starts closed and locked characters show as
  locked, as in Guitar Hero II.
- Setlist: a locked encore is listed without its name, as in Guitar Hero II,
  so it no longer overlaps "Beat X/5 songs to continue".
- The Glitches band has everything unlocked.

## [0.1.5] - 2026-10-28

### Fixed
- Controllers no longer press left / right (or any direction) by themselves:
  a D-pad that SDL reads from an axis (many adapters and guitars) is now
  judged from that axis's resting value with hysteresis, a button held as the
  controller connects counts only once released, and a controller that goes
  away releases what it held. Before, the menus' key repeat kept moving.
- GAMEPADS: a menu control waiting for its new binding takes only buttons and
  keys, so a guitar's tilt or a drifting stick can no longer be bound to it.
- The venue camera no longer speeds up on fast screens: its follow filter and
  shake run in Guitar Hero II's 1/60 s steps at any frame rate (they ran once
  a frame, so 2.4 times too fast at 144 Hz), and the frame rate no longer
  changes which shots the director picks.
- Band members no longer vanish when filmed from behind or from afar: the
  lower-detail models (the behind-the-band shots ask for them) were never
  drawn.
- Guitars and basses: the guitar's shadow model was drawn over the neck,
  hiding parts of it; outfits' detail and shadow groups now merge as in
  Guitar Hero II.
- Menus: going back plays Guitar Hero II's backward transition instead of
  the forward entrance again, and screens no longer get darker after going
  back and forth (the bricks' light comes back on).
- A crash when a song ended with some outfits.
- Windows: the game writes `gd02.log` in its save folder, with the address of
  a crash, for bug reports.

### Added
- The mouse in every menu, as in Guitar Hero (gd-game-01): pointing at an
  entry highlights it, a click chooses it (a list row too), a right click goes
  back, the wheel scrolls; the help bar's items are clickable. The pointer
  hides after a few seconds, on a key or button press and during a song.
  Enhanced Options > Enable Mouse Selection turns it off. Taps on a touch
  screen are clicks.
- The main menu's yellow fret (or a gamepad's yellow Y button) opens
  GAMEPADS again, with its item in the help bar; Guitar Hero II's cheat codes
  still work (it opens once no other button follows within the codes' 750 ms).
- `GD02_KEYS` mouse items (`hover<x>_<y>`, `click<x>_<y>`, `rclick<x>_<y>`,
  `wheelup` / `wheeldown`) and axis items (`jleftx=-20000`, `ja6=0`);
  `GD02_VIRTUAL_PAD=<vid>:<pid>:dpadaxis=<rest>`; `GD02_INPUTLOG=1`; walk
  tests `mouse`, `gamepads` and `stickyaxis`.
- `GD02_PERF=1`: a frame-time breakdown in the log every 2 s (update, draw,
  present, GPU wait, draws and uploads per frame). `GD02_LOG=<file>` copies
  the log to a file.

### Changed
- GAMEPADS has Guitar Hero (gd-game-01)'s layout, flow and mouse in Guitar
  Hero II's menu font and colours (the rows no longer overlap; the mouse's
  "x" clears a binding).
- Enhanced Options looks and works like Guitar Hero's Enhanced Settings:
  collapsible sections, check boxes, dropdowns (Screen Mode, In-Game Max FPS,
  Internal Resolution), the explanation box and the mouse, over a still shot
  of the venue with the band (it no longer plays live behind the menu).
- macOS: uniforms and streamed vertices are written through unsynchronized
  buffer mappings, the path Apple's OpenGL handles without stalls
  (`GD02_GL_STREAM=map|subdata` chooses on any system).

## [0.1.4] - 2026-10-28

### Fixed
- Windows: Guitar Hero II starts again ("LoadLibrary failed (error 126)"):
  the download now carries `libwinpthread-1.dll`, which FFmpeg needs.

## [0.1.3] - 2026-10-27

### Fixed
- The band's name with the keyboard: Enter (and the keypad's Enter) now
  finishes the name, like Start, on every text entry. Before, Enter added a
  letter and a keyboard player could not create a band. Green / X still add
  letters on guitars and gamepads.

## [0.1.2] - 2026-10-27

### Added
- gd02 plays inside the Guitar Dream Universal Launcher: CMake option
  `GD02_MODULE=ON` also builds it as the launcher module `gd-game-02.so` /
  `gd-game-02.dll` (entry point `src/platform/module_entry.cpp`); the `gd02`
  program is unchanged.
- A first screen when no disc image is set: click, press Enter (or tap on
  Android) to choose your Guitar Hero II (Xbox 360) `.iso` with the system's
  file dialog, or drop it onto the window. The game remembers it, and finds an
  `.iso` lying next to the program by itself (the Steam Deck way).
- The Guitar Dream Engine badge as the icon of the window, `gd02.exe`,
  `gd02.app`, the Android app and (Linux downloads) the application menu entry.
- Downloads for Windows, Linux, Steam Deck, macOS and Android ("GD Engine 02").
- Guitar Hero II's own menus, from its scripts: the intro, title screen,
  main menu, Quick play song list, difficulty, loading, results (the Daily
  Dose), high scores with name entry, pause, options and credits.
- Guitar Hero II's highway and HUD, with sparks, the intro sequence,
  "You Rock!" and the fail wind-down; Lefty Flip.
- The intro and bonus videos (a minimal FFmpeg ships with the game, under the
  LGPL; its licence and source link are in `licenses/`).
- All eight venues behind the highway, with Guitar Hero II's camera cuts,
  light shows, spotlights, bloom and depth of field, the crowd and its
  cheering, and the encore effects.
- Progress and options saved to `career.json`, and a GAMEPADS screen to set
  up guitars and gamepads (in Options > Enhanced Options).
- The band on stage: Guitar Hero II's characters play along with the song,
  with their hands on the notes, faces, blinks and lip sync, solo walks and
  band interactions.
- Guitar Hero II's crowd, drawn the way the original does it, cheering,
  clapping and raising lighters with how well you play.
- Sound effects from the disc (menus, crowd, Star Power), with the console's
  reverb.
- Character, outfit, guitar and skin choice in Career, saved with your band,
  and the band photo in the results newspaper.
- Enhanced Options (in Options): the PC version's own settings over a live
  shot of the band on stage. Screen mode, maximum frame rate, an FPS counter
  and the internal resolution (from the PS2's 448p and the Xbox 360's 720p up
  to 4K) work now and are remembered; the others are listed for later.
- Guitar Hero II's cheats: enter the original button codes at the main menu,
  or switch them in Enhanced Options. Unlock All, Air Guitar, Performance
  Mode, Hyper Speed and the Eyeball / Monkey Head crowds work; Flaming Head
  does not burn yet.
- A band called The Glitches in every save.
- Career mode, played end to end as in Guitar Hero II: pick your band,
  difficulty, character and guitar, choose a venue on the map and play its
  setlist (scores, stars and checks on each song); pass enough songs and the
  crowd calls for an encore; finish the encore to complete the tier, get
  sponsored and drive to the next venue. Cash for every new star and every
  tier, exactly as the original pays it (easier difficulties pay too when you
  play a harder one first).
- The store: spend your cash on bonus songs, guitars, finishes, characters,
  outfits and videos, shown in the shop as in the original. What you buy is
  yours at once: bonus songs in your setlist and in Quick Play, guitars and
  finishes in Change Guitar, characters and outfits in Change Character.
  Beating a tour puts its reward guitar on sale.
- Your tours, cash and purchases are saved with each band.
- Two-player modes, through Guitar Hero II's own Multiplayer menus:
  - Co-op: lead guitar with bass or rhythm, one shared Star Power meter that
    both players must tilt (or press Select) at the same time to use, a band
    streak and multiplier, one band score and a band rock meter that fails
    the song for both. Your co-op records and bass unlocks are saved.
  - Face-off: you take turns on the song's sections, the higher score wins.
  - Pro Face-Off (unlocked by beating a tour): both of you play every note.
  - Each player picks a part, difficulty, character and guitar; scores are
    balanced between parts as in the original; the band on stage shows both
    of you.
  - Player 2 plays on a second guitar or gamepad, or on the keyboard's right
    half (H J K L ; frets, N / M strum, B Star Power, O pause) when there is
    no second controller.

### Changed
- Options is laid out like the original (Audio, Video, Manage Band, Data,
  Bonus Videos, Credits) with Enhanced Options added; GAMEPADS moved there
  from Options and the main menu.
- Green selects and red goes back with every guitar, gamepad and the
  keyboard; Back (Esc) pauses a song like Start; Esc three times on the main
  menu quits.
- The logos and videos at start-up can be skipped with a button.
- Notes are judged by Guitar Hero II's own rules (hammer-ons and pull-offs,
  chords, holding sustains), and the band's faces and lip sync keep time
  with the song.
- Store items belong to the band that bought them, as in the original; Quick
  Play offers every song and item any band has unlocked.

### Fixed
- Going back to the main menu no longer leaves its camera off to one side.
- Audio Settings shows its button help at the bottom and its whole poster.
