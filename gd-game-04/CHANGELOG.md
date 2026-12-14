# Changelog: gd-game-04

All notable changes for players. Versions follow SemVer; release tags are
`gd-game-04/vX.Y.Z`. Nothing is released yet.

## [Unreleased]

## [1.1.11] - 2026-12-13

### Added
- Enhanced Options > Controls: Audio Offset and Video Offset rows, under Reset Calibration, to set your setup's delay by hand (-300 to 500 ms) when the calibration is hard to get right. Left / Right change it by 1 ms; Select switches to 10 ms steps (double arrows) and back; with the mouse or touch, click an arrow.

### Fixed
- Lefty Flip now works with a gamepad too: in a song its frets flip with the mirrored highway (A is green). A guitar and the keyboard keep their fret order, as in the original.
- The game's own Hyperspeed cheat (Options > Cheats) now speeds up the notes at the level you pick (1 to 5). In Enhanced Options it is the Hyperspeed Level row: each press goes up a level and past 5 it turns off, as in the original menu.
- A PS3 Guitar Hero guitar (or a Santroller in PS3 Guitar Hero mode) no longer has its yellow and blue frets swapped: it now plays like an Xbox 360 guitar. If you had rebound them by hand in Gamepads, reset that guitar's bindings to the defaults.

## [1.1.10] - 2026-11-29

### Added
- Custom Songs: play songs from your other installed Guitar Hero and Rock Band games, picked from the Custom Songs overlay (yellow fret) on the quick-play setlist. The song runs through Guitar Hero III's normal quick-play flow — a real venue with the full band — and both the setlist and Custom Songs lists preview one song at a time as you browse. The lists start collapsed, one folder per source game.

## [1.1.9] - 2026-11-21

### Added
- Four new Enhanced cheats, off by default: Unlock Everything, Star Power Always Full, Always Max Multiplier and Hyperspeed (#94).
- Hear the Songs: listen to the soundtrack previews from the launcher.

## [1.1.8] - 2026-11-16

### Added
- CHD disc images (.chd) next to .iso (#112).
- Starts in full screen when RecompLauncher opens it in Big Picture mode.

### Fixed
- The Star Power blur keeps the same length at any Max FPS (it was 4x shorter at 240 FPS).

## [1.1.7] - 2026-11-13

### Fixed
- Max FPS works: 120, 144, 240 and Unlimited go above 60, in the menus and in songs.
- Enhanced options that did nothing now apply: HDR (Emulated), Particles 2x, All Band Mates Cast Shadows, More Lights, Dust in Light Beams.
- The band's shadows are solid instead of grey stripes.
- Better performance, mostly in the Art Deco venue.
- Battle mode: the whammy and broken-string prompts show, so attacks can be shaken off; the battle meter is no longer upside down.
- Android: cheats can be entered by touching the frets; Unlock All Songs / Everything are buttons that unlock at once (#85).
- Restart Now (Enhanced > backends) starts the game again from its start, with the controllers working.


### Added
- Enhanced > HDR: Emulated (a filmic curve and an automatic exposure) now works; True HDR is not available yet.

### Fixed
- Enhanced > Max FPS: 120, 144, 240 and Unlimited now apply in songs (the game stayed at 60 or, in Art Deco, slowed to a crawl).
- Enhanced > Enable Particles FX: 2x now doubles the particles.
- Enhanced > All Band Mates Cast Shadows, More Lights on Venues and Dust in Light Beams: the shadows, the light pools and the dust were hidden under the stage.
- The band's shadows no longer draw grey stripes over the characters.
- Performance: the Art Deco venue's dragon and knights cost several milliseconds a frame (more at high frame rates); gameplay there is much faster.
- Battle (boss battles too): a Whammy attack shows GH3's whammy bar prompt and lifts the fret buttons until you whammy; a broken string's button is raised until repaired.

## [1.1.6] - 2026-11-10

### Added
- Enhanced: a new Accessibility section (before Cheats) with Easy Chords: a chord counts when you press any of its frets (#67). Off by default.

### Fixed
- Career: the encore after a tier's songs, the boss after its tier and the tier's completion now happen as in the original (#84).
- Keyboard: Require Strum: Off lets the frets strum, and the Whammy key works with a gamepad or guitar plugged in (#70).
- Enhanced > Audio / Video Calibration with a large audio delay (wireless headphones, a TV soundbar): the highway now moves with the timing, as in gd01, so the notes reach the line when you hear them and register when played then (#69). With no calibration nothing changes.

## [1.1.5] - 2026-11-09

### Added
- Enhanced > Performance & Graphics: Audio Backend (local, miniaudio, OpenAL, FAudio) and Graphics Backend, now selectable, the first two rows of the section; local (the game as before) is the default, and a backend that cannot start falls back to local. The song and every sound effect go through the chosen audio backend.
- Changing a backend asks Restart Now or Later; Restart Now starts the game again on the new backend, straight back to Enhanced Options with the same save.
- Enhanced Options shows the graphics and audio backends in use above the FPS counter.

### Fixed
- Windows: a disc in a folder or with a name outside the system's code page (accents, other alphabets) loads; the launcher recognised it but the game could not open it.

## [1.1.4] - 2026-11-05

### Added
- The band's shadows use GH3's two shadow cascades: sharper shadows near the camera, fading out 13-16 m away as on the 360 (GD04-106).
- Practice's Slow / Slower / Slowest speeds work: the section plays slowed (the guitar at its own pitch, the band silent, as GH3), with the notes, the highway, the venue and the intro sounds in step at every speed; the band leaves the stage and the section's name shows over the song, as GH3's practice (GD04-100).
- Practice's section menu plays the song from the highlighted section, changing as the highlight moves and stopping when the menu closes, as GH3 (GD04-105).
- Sustains look as GH3 draws them: the white-hot burst and sparks on a held fret, the rounded tail end, grey dropped tails, the blue Star Power whammy tail (GD04-084).
- Failed songs end as GH3: the highway goes at once, the band plays its lose animations, the music slows and fades, the fail menu opens over the frozen venue (GD04-088).
- Star Power's swirl ribbons; the guitarist's Star Power pose; the drummer's and singer's own win / lose animations (GD04-088).
- The battle's Lefty Flip slides the fret buttons across before flipping (GD04-088).
- The menus' 3D scenes (character select, hub, store) get GH3's screen effects and the characters' floor shadow (GD04-086).
- The career's movies play: the career intro at the first venue select, each tier's completion movie and the ending (GD04-070).
- The band reacts in battles: the attacker plays its attack, the target its hit reaction, as GH3 (GD04-077).
- The drummer's and the singer's arms and feet follow GH3's IK (GD04-078).
- Esc (Back) three times on the main menu returns to the launcher; Enhanced > Remove All Effects (GD04-074).
- Sparks and debris bounce off the stage as in GH3 (GD04-065).
- GH3's stage projectors: the round light pools where the spotlights hit the stage, with the band's shadow in them, and the encore helicopter's and crowd spotlights' light on whatever they hit (GD04-064).
- The band's twist and split helper bones (wrists, elbows, knees, hips) and the leg IK (GD04-064).
- The `volume` light beams of seven venues use GH3's own raytraced beam shader against the scene's depth; they were not drawn (GD04-063).
- The universal Gamepad menu: four player boxes (instrument, device, Customize inputs), two bindings per control with Save / Discard, Detect, Export / Import, Generic MIDI controllers (GD04-060).
- The universal Enhanced menu: one-click MODES (Steam Deck, Original Feel, Clean Image, Max Out, Rocking on a Budget, Good Old Days) and the shared sections and ranges (GD04-060).
- Every Enhanced Option that can work now does: the picture effects (bloom, anti-aliasing, FSR 1, internal resolution, colour, grain, AO, sharpening, Star Power blur, light streaks, bokeh), sharper text, the venue extras and ground fog, no shaky camera, the cheat rows, forgiving HOPOs, touch controls and cut content (GD04-054).
- Star Power's stage effects now play for every character, including the Tesla lightning from the guitar; the hearts / bats swirl (GD04-055).
- The band receives the stage lights' shadows (GD04-053).
- The band takes its intro poses during the venue intro, as GH3's play_intro_anims (GD04-049).
- Star Power effects on the band (hearts, flames, peace signs, bats...) and the 4x finger sparks (GD04-050).
- Enhanced Options: Export User Files, Load User Settings, Load User Progress (GD04-051).
- Enhanced Options: Audio / Video Calibration, Reset Calibration and Enable Particles FX (GD04-052).
- In-Game Max FPS: 144 (#57).
- Songs open with GH3's own intro: the full 8-second venue intro with its cameras (the port used the 3-second fast one), the encore's and the boss's own intros, and the pre-encore / pre-boss endings.
- Lou's finish and defeat scenes play with their animations and cameras.

### Removed
- Enhanced Options' Enable Cut Content; a saved setting is turned off (GD04-110).

### Fixed
- Strumming again while holding a sustain is an overstrum that drops the sustain, as GH3: the tail goes grey, its points and star whammy stop (GD04-108).
- The hit flames sit on the fret buttons as in GH3; they were drawn 20 px too high (only the sparks rise 20 px) (GD04-108).
- Quick play's song list shows only GH3's own help buttons, spaced as GH3 (GD04-107).
- The Enhanced menu's help buttons look like GH3's own; its band backdrop is framed on the guitarist (GD04-110).
- Another band no longer gets The Glitches' bonus-song store state when its career is loaded after theirs; saves from the first Glitches build (which bought the whole Vault save-wide) can be cleaned with `tools/save_wipe_bands.py` (GD04-096).
- Co-op's Select Controller: each controller moves to its player's shield and grows when chosen; a menu animation started over another keeps the first one's moves, as GH3 (GD04-102).
- The store's character names sit centred on the frame instead of running off its right edge: a menu keeps the width of its first layout, as GH3 (GD04-099).
- Practice's PRACTICE PART screen shows GUITAR / BASS (or LEAD / RHYTHM); the box was empty (GD04-100).
- Light beams no longer draw over the band; the stage-floor light pools no longer flicker; the beams' smoke texture loads (beams were solid white) (GD04-085).
- Depth of field and bloom cover the same part of the screen at any resolution, as at 720p on the 360 (GD04-085).
- Menus sit where GH3 puts them: the pause menu centred in its frame, Store, Cheats, Calibrate Lag and the options lists on their highlights (GD04-086).
- Every song shows its loading screen (songs after the first skipped it); no black flash after the intro animation or before the results; the legal screen no longer stutters (GD04-087).
- Star Power's effects, sounds and camera no longer fire twice; Star Power and 4x effects appear and stop as GH3's scripts say (GD04-088).
- The results magazine shows your own character, outfit and style (each body's Mag_Photo by its asset context), for every character in 1P and 2P.
- Switching characters on the character select is smooth: the next characters are read ahead, a new one loads in the background while the old one stays up, and its textures upload a few milliseconds a frame (frames of 150-300 ms before).
- The bassist's and the singer's hair no longer turns white under the stage lights: GH3's hair shader read one of its terms with the wrong sign, and its multiplications now treat 0 x anything as 0 like the console's GPU.
- Quick play no longer picks the empty test venue (a black venue for the whole song); The Glitches' unlock left it open.
- The menus' characters (character select, the hub) take the soundcheck stage's PRT light as GH3 does instead of a stray top light.
- The keyboard's Enter finishes every name entry (the high score name after a song, the band name, a new cheat), as in the other games; it still selects in the menus.
- Every pill of the help bar takes a mouse click (SELECT, BACK, DELETE, ACCEPT, UP/DOWN...), and the pause menu takes the mouse during a song.
- The guitarists' fret hands grip the neck from below with the fingers on the strings: GH3's own IK, decoded from the game (GD04-066).
- Stutters and freezes: the press-start screen no longer drops to a few frames a second, character select and the end of the loading screen no longer hitch (the venue loads in the background) (GD04-072).
- Quick play picks a new random guitarist, guitar and venue each time (GD04-071).
- The Glitches band can pick every venue (GD04-069).
- White glare over the band: Enhanced > Bloom's Original is GH3's own bloom alone (it doubled it), and the light beams blend as GH3's (GD04-068).
- Hair and other layered band materials draw with GH3's render states (no longer see-through) (GD04-067).
- Star notes turn into normal notes when their Star Power phrase is lost; Star Power's glow and big lightning sit under the highway (GD04-073).
- Lou's finish ends in every venue (it could freeze in his own) (GD04-072).
- The band receives the stage lights' shadows again, without the speckles (a missing depth bias) (GD04-064).
- The guitarist's fret hand grips the neck; it floated above it with the fingers in the air (GD04-062).
- Sustain tails are GH3's straight ribbons at its width; they were short, wide cones (GD04-062).
- Esc pauses a song and goes back in the pause menu, where Enter selects; settings from 0.0.3 move Start from Tab to Enter (GD04-062).
- The venues' scripted cameras (Backyard Bash's intro, every encore, the boss cameras) play; they started in a wrong spot (GD04-061).
- A song's preview stops when the song starts (GD04-061).
- Song previews play again on the setlist (GD04-059).
- Career venue select moves one venue per press (GD04-059).
- Removed the experimental ground fog and the light streaks; the band's self-shadowing and the approximated projector and volume lights are off (GD04-059).
- The band froze and their hands stopped: the animator ran its events out of order (GD04-058).
- The music played seconds ahead of the notes: the song clock subtracted the intro twice (GD04-058).
- The Enhanced page's backdrop is a still close-up of the band with the singer on the right, not dimmed; the FPS counter uses the game's font (GD04-058).
- Menu music played over itself and on into songs; sound events keep GH3's instance limits and the song stops the menu music (GD04-057).
- The Neversoft logo video had no sound; videos now play all their audio tracks (GD04-057).
- The band's intro stance was lost; the venue's intro crowd sound plays (GD04-057).
- The Enhanced and Gamepads pages show the band behind them, and their help items look like GH3's (GD04-057).
- Practice played the whole song instead of the chosen section; it now ends at the section's end and shows its results (GD04-043).
- The Soundcheck venue's shadow comes from its own light (SetShadowDirFromLight) (GD04-043).
- Menu sounds, menu music, crowd and every other sound effect were silent: they were dropped before reaching the audio device (GD04-048).
- Songs in some venues (z_party) ran at 3 fps on integrated GPUs: venue particles were walked by the millions every frame (GD04-046).
- The venue intro lost its first second or more: the song clock ran while the venue loaded (GD04-047).
- Android: the same buffer-update path as macOS, which phone graphics drivers handle without stalling (#55).
- The mouse wheel in menus no longer jumps back when the mouse moves slightly (#51).

## [0.0.3] - 2026-11-03

### Fixed
- Career: winning the song that unlocks a boss now leads to the boss, with its help screen first, as in GH3.
- Scripts read a missing parameter as nothing, as GH3 does (it used to fall back to a global of that name).
- Sustain tails widen with the whammy bar, as in GH3 (the bar's recent history rolls up the tail).
- The whammy bar now bends the guitar's sound while you hold a note, like the
  original's pitch shifter, and analog bars follow your hand instead of acting
  as on / off.
- Character hub: your guitarist stands next to the menu again (it was cut off
  at the left edge), and in co-op both players' characters show above their
  menus.
- Menu scripts that start other scripts now run them at once, as the original
  does, so menu animations and dialog boxes start on the right frame.

## [0.0.2] - 2026-11-01

### Added
- Santroller guitars are detected as guitars.
- Android: shake the phone to whammy, with a Shake for Whammy checkbox.

## [0.0.1] (not released)

- The engine's shell: window, disc image (picked, remembered, opened as an
  image or a folder), input, audio device, screenshots, scripted keys; copied
  from gd-game-02's engine-independent layers.
- GH3's data layer: compressed files, PAK / PAB archives, QB keys and the
  debug-name table, the QB decoder, textures, scenes / models / skins,
  animations, fonts, sounds (`--formattest`).
- Song audio (decrypted FSB3, XMA1 stems), song list and charts, GH3's
  gameplay rules (`--selftest`: all charts fully hit), `--song` with GH3's
  2D highway, the QScript VM's first cut, Bink movies, the asset audit.
