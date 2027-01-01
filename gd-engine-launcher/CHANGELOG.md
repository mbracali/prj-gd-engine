# Guitar Dream Universal Launcher: changes

## 1.1.21

- New game: The Beatles: Rock Band joins the launcher as a playable preview (58%): boot cards and intro movie, every menu, Quickplay and Story with saves, rewards and photos, all the venues and dreamscapes with the full band playing, the crowd, harmonies, the original camera director, lighting, bloom and colour grading, results and credits. Songs play silent for now (their audio format is not supported yet).
- On the Beatles song list the blue fret toggles bass scores as in the original; Custom Songs moved to the orange fret.

## 1.1.20

- New game: Guitar Hero: Van Halen joins the launcher as an early preview (12% playable): boot with the intro videos, the main menu and Quickplay songs with audio, highway and HUD, through to the results.
- Guitar Hero World Tour 0.0.3, tested bug by bug: the crowd is lit and faces the band, the drummer hits on the beat, and the highway gets its hit flames, Star Power sparkles and open-note flare; streak and Star Power Ready messages animate like the original.
- World Tour menus: no stray flashes when Career menus open or when you come back from a song, the startup fades in onto the amp wall, the mouse picks venues on the Career gig board, and the whole band shows behind the Enhanced and Gamepads menus.
- World Tour stage lights: soft candle glows, light flares and a thin intro beam like the original.
- Arrow keys move a menu one step per press again, even on a computer that has been on for days (#271).
- Under RecompLauncher, the launcher no longer checks for its own updates.

## 1.1.19

- Guitar Hero: Aerosmith is a real preview now: the band performs with proper ragdoll physics (hair, coats, chains and accessories stay off the body), the venues light the way the original did (light-show snapshots, projector pools, star-power Tesla bolts and butterfly wings), career cutscenes and crowd/encore moments play from the game's own scripts, autosave popups show instead of a frozen screen, and it runs smoothly on 120 Hz displays (#195–#218).
- Universal Gamepads: a new setup screen lets you see and rebind any controller across every game, with correct defaults for Xbox 360, PS3 and clone/Santroller guitars and drum kits; Lefty Flip now also works on a gamepad (#190).
- Screen Fit (Enhanced Options): choose Fit or Stretch so the picture fills wide phones correctly, with the touch and mouse lanes following it — in Guitar Hero, Guitar Hero II, Rocks the 80s, Rock Band and World Tour (#150).
- Guitar Hero World Tour looks right: the amps no longer wash out white, the band's self-shadows are softened without bleeding onto the note highway, and attract/demo mode shows a clean band-cam instead of the full gameplay HUD (#167, #169, #186).
- Guitar Hero: Metallica and the other games get another round of fidelity and stability fixes — hair, lighting, menus and saves (#165, #171, #174).
- More Enhanced Options reach more games: Audio/Video Offset rows and a Hyperspeed level setting (#162, #166, #173).
- Tutorial pause no longer freezes the controller (#123), plus many smaller menu, render and crash fixes across every game.

## 1.1.18

- Custom Songs: play songs from your other installed games across the library — Guitar Hero, Guitar Hero II, Guitar Hero Encore: Rocks the 80s, Guitar Hero III and Rock Band can each play tracks from the others, chosen from a Custom Songs list on the quick-play setlist and previewed as you browse (set the shared discs up in the launcher's Additive Music tool). In Guitar Hero III the song runs through the normal quick-play flow, in a real venue with the full band.
- Guitar Hero II: the campaign ending is fixed — the end-of-game "Death Threat Records" letter no longer fades to a black screen, and the UFO abduction finale on the Stonehenge stage now plays before it (#127).
- Guitar Hero II: the Rock Meter's drop shadow no longer lingers on screen after "You Rock" (#125).
- Tutorial mode: pausing during the tutorial no longer freezes the controller in Guitar Hero II and Guitar Hero Encore 80s (#123).
- HDR: when True HDR is on, two new sliders let you set the HDR white and black levels (#80).
- Quick access: right-click a game that has a disc loaded and choose "Add instant icon" to drop a desktop shortcut that boots that game directly (#141).
- Extra Enhanced cheats (Unlock Everything, Star Power Always Full, Always Max Multiplier, Hyperspeed) now also on Guitar Hero: Metallica (#94).
- Guitar Hero (iOS) added as a placeholder/backlog module for a future port (#139).
- Update from inside the launcher is simpler now (#114): when a newer version is out it still tells you and shows what is new, but Update now just downloads the package for your system to your Downloads folder (checked against the release's SHA-256) and leaves it there for you to install — it no longer replaces your current launcher. Android still opens the new APK in the browser.

## 1.1.17

Highlights
- Two new games join the launcher: Guitar Hero: Aerosmith and Guitar Hero World Tour — early previews, built on the Guitar Hero III and World Tour engines and read from your own discs.
- Hear the Songs: listen to any game's soundtrack previews right from the launcher.
- Explore Models is better: full screen, keyboard shortcuts with an on-screen legend, it keeps the animation when you switch characters, and it exports high-resolution PNGs with a transparent background (#95).
- Update from inside the launcher (#114): it checks GitHub for a new version at start (or from the version badge), shows what is new and, only when you say Update now, downloads, checks and installs it, keeping your discs, saves and settings. Android opens the new APK in the browser; the AppImage keeps its own updates.
- Guitar Hero: Metallica looks more like the real thing: hair that no longer clips through the band, a drum kit that animates per hit, its own two-player HUD and in-song messages, and no more freeze on a song's first frame.
- Extra Enhanced cheats (Unlock Everything, Star Power Always Full, Always Max Multiplier, Hyperspeed) now in Guitar Hero III, Aerosmith and World Tour (#94).

Details
- gd01 1.1.15: soundtrack previews in Hear the Songs.
- gd02 1.1.17: Enhanced HDR and Cinematic Color no longer darken the stage during songs (#115).
- gd03 1.1.10: the shared graphics and audio backend is the default on every platform (Vulkan on Windows, Linux, Steam Deck and Android); the others stay selectable.
- gd04 1.1.9: four new Enhanced cheats (#94); soundtrack previews.
- gd05 0.0.9: solo sections turn the highway blue, readable band and profile backgrounds, sustain tails that follow the curve, Rock Band idle poses, and the fail/save camera in band games.
- gd06 0.0.1 (new): Guitar Hero: Aerosmith debuts as an early preview, with the new Enhanced cheats.
- gd07 0.0.1 (new): Guitar Hero World Tour debuts as an early preview.
- gd10 0.0.3: realistic hair, an animated drum kit, the two-player HUD, in-song messages, and the first-frame freeze gone.
- gd24 0.0.1: Rock Band Unplugged first boot (songs on the original highway) — in development, not in the launcher bundle yet.

## 1.1.16

Highlights
- Guitar Hero: Metallica: its own in-song HUD, a dancing crowd, the band staying on stage, aligned menus and no more upside-down band in the smoke. Now 69%.
- Rock Band: a big round on the band (faces, eyes, drummer, arms, hair), cameras, the strike line, New Song and both tours. Now 78%.
- CHD disc images (.chd) work like .iso in every game (#112).
- Song Speed (50-200 %) and Track Speed in GH1, GH2 and Rocks the 80s.
- RecompLauncher: one-click install, and full screen in Big Picture mode.

Details
- Linux: the AppImage is now the main Linux download (gdul-<version>-linux-x86_64.AppImage); the .tar.gz is called gdul-<version>-portable-x86_64.tar.gz. Installed AppImages keep updating.
- gd01 1.1.14: the tutorials' pause menu with the guitar and Require Strum fixed (#98).
- gd02 1.1.16: the More Stats screen's lighting (#115), no records from Autoplay runs (#104).
- gd03 1.1.9: Android's default resolution, no more slow motion on big tablets (#105).
- gd04 1.1.8, gd05 0.0.8, gd10 0.0.2: see each game's changelog.

## 1.1.15

Highlights
- Vulkan is the default graphics backend in every game on Windows and Linux.
- Guitar Hero II: no more see-through characters, smoother character select, setlist names that fit.
- Guitar Hero III: Max FPS above 60, Enhanced options that now apply, solid band shadows, Battle mode prompts, cheats by touch on Android.
- Rock Band: the singers' faces, the song's intro shot, strike-line hit effects and the venues' lighting cues.
- Restart Now in any game's Enhanced menu starts the game again from its start, with the controllers working.

Details
- gd01 1.1.13: the shop's first item, menus scrolling after Bind to, graphics memory freed, the intro video's sound, mouse and menu fixes (#100, #98, #79).
- gd02 1.1.15, gd03 1.1.8, gd04 1.1.7, gd05 0.0.7, gd10 0.0.1: see each game's changelog.
- The site shows the latest releases and merged changes.

## 1.1.14

Highlights
- Rock Band (gd-game-05) is in, 36% complete: Solo and Band Quickplay, Solo Tour and Band World Tour, Score Duel, Tug of War, practice, tutorials, the Rock Shop and the character creator, on guitar, bass, drums and vocals (microphone), 2 to 4 players. Still rough in places.
- New Accessibility section in every game's Enhanced menu with Easy Chords: a chord counts when you press any of its frets (off by default).
- Guitar Hero III: the career's encores, bosses and tier progress now work.
- Linux: the launcher also comes as an AppImage that AppManager / AppImageUpdate can keep up to date.
- Calibration with wireless headphones or a soundbar now works in GH2, Rocks the 80s and GH3.

Details
- gd01 1.1.12: mouse and menu tweaks (one highlight at a time, song hover, one Back in Enhanced, smooth boxes, sharper fonts), Disable Menu Transitions, the band name typed on the keyboard, True HDR in Steam Deck Gaming Mode through Vulkan.
- gd02 1.1.14, gd03 1.1.7: Easy Chords; a large audio calibration moves the highway with the timing, as GH1.
- gd04 1.1.6: the career encore / boss / tier completion, the keyboard's Require Strum: Off and Whammy key, Easy Chords, the calibration fix.
- gd05 0.0.6: Rock Band with its original menus (start of the game, colours, the song list's cloth, loading icons, GAMEPADS on the main menu), keyboard play, Easy Chords.
- Android: the launcher asks for the microphone the first time it starts (Rock Band's vocals). gd-engine-core: microphone input and an opt-in Vulkan HDR swapchain.

## 1.1.13

Highlights
- New backend implementation for all games: Graphics Backend (SDL3, Vulkan, OpenGL3) and Audio Backend (miniaudio, OpenAL, FAudio) in every game's Enhanced menu, on the new shared gd-engine-core; local, the game as before, stays the default.
- Better consistency on the Enhanced menus across games: the same backend rows, Restart Now / Later pop-up and backend label everywhere.
- Preparation for mod support.
- 100+ bugs resolved in Guitar Hero III.
- Rock Band 1 is starting to boot.

Details
- Every game: Enhanced > Performance & Graphics gets Graphics Backend (local, SDL3, Vulkan, OpenGL3) and Audio Backend (local, miniaudio, OpenAL, FAudio), the new shared gd-engine-core backends. local, the game as before, stays the default; a backend that cannot start falls back to local. The new backends are experimental (tested on Linux).
- Changing a backend asks Restart Now or Later; Restart Now starts the game again inside the launcher on the new backend, back on the Enhanced menu. The Enhanced menu shows the backends in use.
- The launcher hands its window to a game on SDL3 or Vulkan and takes it back afterwards; every game module ships the OpenAL Soft library and its licences.
- Windows: a disc in a folder or with a name with accents or other alphabets now loads in every game (the launcher recognised it, the game could not open it).
- gd01 1.1.11, gd02 1.1.13, gd03 1.1.6, gd04 1.1.5: the backends above. gd02 / gd03: Back in the Enhanced menu closes an open dropdown or the calibration first.

## 1.1.12

- gd01 1.1.10: Max FPS 144, Reset Calibration, steady whammy hold, help bar mouse fixes, MODS removed from the help bar.
- gd02 1.1.12: Android frame rate fix, per-pixel stage beams, hair speed at any frame rate, developer keyboard cheats, PC wording, loading screens held 2 s.
- gd03 1.1.5: Android frame rate fix, developer keyboard cheats, PC wording, loading tips, flame effects stop as on the PS2.
- gd04 1.1.4: GH3's sustains, lighting and beams, two shadow cascades, Star Power (gems, character effects, reverb level), practice speeds and section preview, menus aligned, set list tabs, store and save fixes, sound busses, overstrum drops a sustain.
- Completeness: gd01 / gd02 / gd03 99%, gd04 96%; DJ Hero and DJ Hero 2 (gd-game-25 / 26) listed.

## 0.1.11

- gd01 1.1.9: GH1 at 100%: menu character shadows, PC wording for controller messages, end of the career and the shop walked.
- gd02 0.1.11: career venue select follows the selection, quick play venue as GH2, songs done per difficulty, band name size.
- gd03 0.0.4: venue reload fixes, Glitches profile counts.
- gd04 0.0.3: whammy tail, boss help flow, script fixes, random quick play venue.

## 0.1.10

- gd02 0.1.10: older venues can be picked again, face-off doing badly rule, hair soft band.

## 0.1.9

Games
- Guitar Hero II (gd-game-02) 0.1.9: whammying a held sustain fattens its
  tail again, as on the Xbox 360 (it used to get thinner).
- Guitar Hero Encore: Rocks the 80s (gd-game-03) 0.0.3: the whammy fattens
  held sustain tails as on the PS2; tutorials 2 and 3 play through with
  their hammer-on / pull-off trainer; career tour wins; practice keeps the
  guitar's pitch at slower speeds; the Horse Head cheat and a burning
  Flaming Head (both also in Enhanced Options); the crowd meter holds still
  where the original turns it off; mono sound as the PS2.

### Also in this version
- gd01 1.1.8: Android glare fix, shake whammy, Native (DLAA), gd01.log on Windows, song end safety.
- gd02, gd03, gd04: Santroller guitars, shake whammy.

## 0.1.8

Games
- Guitar Hero (gd-game-01) 1.1.7: the universal menus. A new GAMEPADS
  screen (four player boxes, instrument and device per player, two buttons
  per control, Save / Discard, Export / Import, Generic MIDI on Linux,
  Windows and macOS), a new Enhanced Settings menu with Modes presets and
  finer effect levels, new default controls with no double inputs, and
  every logo, movie and credit screen skippable with any button, a click or
  a tap. See universal_mechanisms.md.
  Enhanced Settings has a new HDR option: None (the original image),
  Emulated (HDR rendering tone mapped to any screen) or True HDR (an HDR
  display on Windows or a Linux Wayland desktop).
- Guitar Hero II (gd-game-02) 0.1.8: the same universal menus. The new
  GAMEPADS screen (yellow fret on the main menu), the new Enhanced Options
  (Modes presets, finer effect levels, scrollbar, Back / Export / Import),
  the same default controls, Generic MIDI, skippable movies and credits, and
  the help bar's access buttons.
  Enhanced Options has the new HDR option too.
- Guitar Hero Encore: Rocks the 80s (gd-game-03) 0.0.2: the same universal
  menus (GAMEPADS on the yellow fret, the Enhanced Options with Modes,
  scrollbar and Back / Export / Import, the default controls, Generic MIDI,
  skippable movies and credits, the help bar's access buttons), Guitar Hero
  II's Enhanced effects, HDR, touch and calibration (every effect off by
  default), and the menus' original animations (the screens' camera
  transitions and fades, the buttons' focus growth and jiggling letters,
  the looping animations).

Downloads
- The licence of RtMidi (MIT), used by the MIDI input of Guitar Hero,
  Guitar Hero II and Guitar Hero Encore: Rocks the 80s, is in the licenses
  folder of every desktop download.

## 0.1.7

Games
- New: Guitar Hero Encore: Rocks the 80s (gd-game-03, PS2) and Guitar Hero III:
  Legends of Rock (gd-game-04, Xbox 360), both 0.0.1 and playable from the
  launcher. Every build carries all four game modules.
- Guitar Hero II (gd-game-02) 0.1.7: Enhanced options start off (the original
  look).

## 0.1.6

Fixes
- Android: the launcher no longer touches the window mode (no window mode
  there: leaving full screen, sizes and the minimum size are desktop-only).
- Android: Guitar Hero (gd-game-01) is in the APK ("This launcher build has
  no gd-game-01 module" is gone). It runs with OpenGL ES 3.0, as its own APK
  does; its AI upscalers (Vulkan FSR / DLSS) are not available on Android.
- Android 15: a disc image chosen with Load ISO could not be used ("Cannot
  open /data/data/io.github.mbracali.gdul/files/original_isos", "Cannot open
  /proc/self/fd/..."). The launcher no longer copies the disc into its own
  folder (a 7 GB copy that could fail for lack of space): it reads the disc
  where it is, through the file the file dialog gave, and keeps the right to
  read it after a restart. If that right is lost or the file is not on the
  device (a cloud drive), it says so and asks to choose the disc again.
- Android: the launcher, Guitar Hero and Guitar Hero II each keep their own
  settings and saves (they shared one folder, so one game could overwrite
  the launcher's disc choices); Guitar Hero II's earlier saves come along.
- Android: "Where we look for discs" offers Load ISO instead of an "Open
  folder" button no app on Android can open.

Downloads
- Every launcher download, on every system, carries the module of every
  ready game; a build without one fails (scripts/build.sh, verify_bundle.sh),
  and the launcher says at start when a ready game's module is missing,
  whatever its manifest lists.
- Steam Deck is back: gdul-<version>-steamdeck-x86_64.tar.gz, built in
  Valve's Steam Runtime 3 ("sniper"), with every game set up for the Deck
  out of the box (Guitar Hero and Guitar Hero II: full screen at 1280 x 800,
  60 FPS, lighter effects; your saved settings still win) and STEAM-DECK.txt
  (adding it to Steam as a non-Steam game, Gaming Mode tips).

New
- Steam Deck: the launcher recognises a Deck (also the plain Linux download:
  SteamDeck=1, or the Deck's board) and tells the games, which then start
  with their Steam Deck settings; the Deck's built-in controls work in
  Gaming Mode (Steam's virtual controller) and without Steam (SDL's Steam
  Deck driver).
- Command line: --play <game> and --explore <game> start a game or its
  models at once (--iso <file> for this run's disc, -- <args> for the game,
  --exit-after to quit afterwards with the game's exit code; otherwise the
  list comes back), --list (games, versions, ready, discs found), --version,
  --help. On Windows the text goes to the terminal the launcher was started
  from.
- Explore models: characters start in their rest pose (Guitar Hero II's in a
  T-pose), so no arm or hand goes through the body; Next animation plays
  the clips, then the rest pose again. A "Show instrument" checkbox (click,
  I, or the left stick's click) shows or hides a character's guitar, bass or
  drum kit.

Games
- Guitar Hero (gd-game-01) 1.1.6 and Guitar Hero II (gd-game-02) 0.1.6 (see
  their changelogs). Guitar Hero II shows 79% complete.

## 0.1.5

New
- Guitar Hero II 0.1.5: the mouse in its menus, the GAMEPADS screen and the
  Enhanced Options laid out as in Guitar Hero, and controllers that no longer
  press left / right by themselves.

## 0.1.4

Fixes
- The launcher is always a window: after a game that ran full screen (or
  maximized it, hid the cursor or grabbed the mouse), it leaves full screen,
  waits for the system to finish (Windows and macOS do it asynchronously) and
  puts its window back at the size and place it had. It never goes full
  screen by itself.
- Steam Deck (Gaming Mode) and Steam Input: the list sees Steam's virtual
  controller, as the games do, and one press seen from two controllers at
  once acts once.

New
- Menu sounds without a Guitar Hero disc: the launcher's own, made at start
  (plucked strings and a small power-chord sting, nothing taken from a game),
  at the same loudness as the disc's. With a Guitar Hero disc it still uses
  the game's own.

## 0.1.3

Fixes
- Windows: Guitar Hero II did not start ("gd-game-02.dll: LoadLibrary failed
  (error 126)"): FFmpeg's avutil needs MinGW's libwinpthread-1.dll, which
  no download carried. It ships now (gd-game-02 0.1.4), and the download
  check follows every DLL's own imports.
- Guitar Hero (gd-game-01 1.1.4): Enter on the keyboard finishes the band
  name, like Start.

## 0.1.2

Fixes
- The Windows download has Guitar Hero II (gd-game-02) again: 0.1.1 shipped
  without its module and FFmpeg libraries. The build now stops on any failed
  step, and every download is checked for each ready game's module and
  libraries before it is published.
- An incomplete download is said at start ("This download is incomplete:
  ... please download again") and written to the log, not only when a disc
  is loaded.
- Guitar Hero II 0.1.3: Enter finishes a band's name with the keyboard.

## 0.1.1

Fixes
- Explore models no longer flickers (seen on macOS). The game module still
  draws the model with its own OpenGL context, but the launcher now reads
  that frame back and draws it with its own context, which alone presents,
  every frame cleared. Before, the two contexts drew into one window and
  the launcher drew over a back buffer whose content macOS does not keep.
- Disc images are found in more places: next to the `.app` and inside it on
  macOS; next to the app's real place when macOS runs it from a translocated
  copy (an app still where the download put it), with a notice explaining
  how to fix it; and in `original_isos/` in the launcher's save folder on
  every desktop system. The header's folders link lists each folder searched
  and what it held (or why it could not be read), with Open folder and Look
  again; the folders are written to `gdul.log` at start.

Improvements
- Menu sounds: Guitar Hero's own (move, select, play, back, error), read at
  run time from your Guitar Hero disc by the gd-game-01 module (new optional
  module export `gd_game_ui_sounds`). Silent without that disc; the audio
  device is released while a game runs.
- The header's OFFICIAL SITE pill opens https://guitardreamengine.com.
- The title reads "Guitar Dream Engine", over "UNIVERSAL LAUNCHER" and the
  version.
- The list's footer no longer shows a legend of keys (every button is
  clickable). In Explore models the footer's actions are clickable buttons,
  and the model groups open and close (click a header, or green / left /
  right on it).
- The badge no longer repeats "Guitar Dream Engine" at the bottom; every
  icon made from it is new (launcher, Android, gd-game-02, the website).

## 0.1.0

The first release: the game list, disc recognition, games run as modules in
the launcher's window, Explore models, Linux, Windows, macOS and Android.
