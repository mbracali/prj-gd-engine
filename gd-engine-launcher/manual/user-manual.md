# Guitar Dream Universal Launcher: user manual

## What it is

The Guitar Dream Universal Launcher lists every game of the Guitar Dream
Engine project and plays the ready ones from your own disc images, inside
its own window. You need your own original discs: the launcher and the games
contain no game data.

## The list

Each row is one game: `gd-game-NN/<name>`, then its system, year, Guitar
Dream version and disc image. On the right:

- **Complete**: how much of the original game is reimplemented.
- **Play**: starts the game. It works when the game is ready to play and has
  a disc image.
- **Load ISO** / **Change ISO**: choose the game's disc image with your
  system's file dialog.
- **Explore models**: the 3D models on your disc (characters, guitars,
  drum kits, venues and more), to turn, zoom and watch them move (below).
- **Graphics**: the graphics API (Vulkan, SDL3 GPU, OpenGL3 or Local) and the
  internal resolution the game uses the next time it starts. Each button
  steps to the next choice; "Game default" lets the game choose. They are
  the same settings as the game's own Graphics Backend and Internal
  Resolution. If a game crashes or draws wrongly on your device, try
  another API here.

The light on the left: green, ready to rock (playable and a disc is known);
yellow, playable but needs a disc; grey, coming soon. A green row is lit up.

At the top right, **OFFICIAL SITE** opens the project's website,
https://guitardreamengine.com, in your browser; under it, how many games are
ready and how many disc images were found.

## Disc images

- Put them in `original_isos/` next to the launcher (on macOS, next to
  `Guitar Dream Universal Launcher.app`), or in `original_isos/` in the
  launcher's save folder (below): they are found every time it starts.
  The **folders** link at the top right (it says **where we looked** when
  nothing was found) lists every folder searched and what was in it, and
  has **Open folder** and **Look again**.
- Or **drop a disc image anywhere on the window**: the launcher reads it,
  tells you which game it is, and offers to remember it for that game and
  play. If it is not a disc of a game it knows, it says
  "We can't rock this! Sorry...".
- Or use **Load ISO** on the game's row.

The launcher recognises discs by their content, not their name.

## Controls

| | Keyboard | Gamepad | Guitar |
|---|---|---|---|
| Move | arrow keys | D-pad / left stick | strum up / down |
| Select | Enter | A | green fret |
| Back / quit | Esc | B | red fret |
| Load ISO | L | Y | yellow fret |
| Explore models | E | X | blue fret |
| Graphics | G | LB | orange fret |

You can also point and click with the mouse, and scroll with the wheel.

**Sounds**: if a Guitar Hero (PlayStation 2) disc is known, the launcher's
menus use Guitar Hero's own menu sounds, read from your disc each time it
starts (nothing is copied). Without that disc the launcher is silent.

## Playing

Press **Play**: the game opens in the same window. Its controls and options
are the game's own (see its README in `gd-engine-games/<game>/`). When you
quit the game (or close the window), you are back in the list.

## Exploring models

**Explore models** (blue) opens the disc's 3D models in the same window: the
list on the left, grouped (for Guitar Hero II: characters, crowd, guitars
and basses, drum kits, venues, venue props; for Guitar Hero: guitarists, band,
crowd, guitars, venues), and the chosen model on the right, slowly turning
on a turntable. Characters stand in their rest pose (Guitar Hero II's in a T-pose, arms
out; Guitar Hero's with their arms down);
**Next animation** plays each of their animations (idle first), then the
rest pose again. A character with a guitar, bass or drum kit has a **Show
instrument** checkbox under its name: untick it to see the character alone. Click a
group's header (or press green on it) to close or open it; left and right
on a header close and open it too. The buttons at the bottom (Show, Back,
Reset view, Next animation, Turntable) can be clicked.

| | Keyboard | Mouse | Gamepad | Guitar |
|---|---|---|---|---|
| Choose a model | arrow keys up / down | click | D-pad / left stick | strum |
| Search | / or F, then type | click the search box | | |
| Turn | arrow keys left / right | drag | right stick | |
| Zoom | + / - | wheel over the model | triggers | |
| Move (pan) | | right or middle drag, Shift + drag | right shoulder + right stick | |
| Reset the view | R | double-click | Y, right stick click | yellow fret |
| Next animation | N, Tab | | X | blue fret |
| Show instrument on / off | I | click the checkbox | left stick click | |
| Light darker / brighter | [ / ] | the Light slider, its - / + (double-click the slider: 100%) | right shoulder + D-pad down / up | |
| Turntable on / off | T | | left shoulder | orange fret |
| Back to the list | Esc | right click on the list | B | red fret |

Esc first clears the search; pressing it again goes back to the list.

## Steam Deck

Use the Steam Deck download (`gdul-<version>-steamdeck-x86_64.tar.gz`): its
games start set up for the Deck (full screen at 1280 x 800, 60 FPS, lighter
effects). In Desktop Mode extract it, put your discs in its `original_isos/`
folder, then Steam > Games > Add a Non-Steam Game to My Library > Browse >
choose `Guitar Dream Universal Launcher`. Play it from Gaming Mode; the Deck's
buttons work as a gamepad. `STEAM-DECK.txt` in the download has the details
and tips (the icon, the on-screen keyboard, starting a game straight from
Steam). The other Linux download works on the Deck too and recognises it.

## Starting a game from a terminal

```
"Guitar Dream Universal Launcher" --play gd-game-02                 # Guitar Hero II at once
"Guitar Dream Universal Launcher" --play gd01 --iso ~/gh.iso --exit-after
"Guitar Dream Universal Launcher" --explore gd-game-01              # its models
"Guitar Dream Universal Launcher" --list                            # games, versions, discs found
```

After the game you are back in the list, unless you add `--exit-after`
(then the launcher closes, with the game's exit code). `--iso` uses that disc
for this run only. Anything after `--` goes to the game itself. `--help`
lists every option; on Windows run it from a terminal (Command Prompt or
PowerShell) to see the text.

## Updates

The launcher tells you when a new version is out. At start it asks GitHub for
the latest release (only the release's public page data; no account, nothing
about you is sent). When a newer version is out it shows **Update available**
with the version and its highlights:

- **Download**: saves this system's package to your **Downloads** folder,
  checked against the release's `SHA256SUMS.txt`. When it is done, **Open
  folder** shows it there. Install it yourself as you would any download — the
  launcher never changes your current install, so your `original_isos/`,
  saves and settings stay exactly as they are.
- **Skip this version**: no more prompts for that version.
- **Later**: asks again at the next start.

Nothing is downloaded until you pick **Download**.

Click the version badge next to UNIVERSAL LAUNCHER (or press U) for the
**Updates** menu: **Check for updates** now, and turn the check at start off
or on (saved in `update.txt` in the save folder). Without a network the check
fails quietly (one line in `gdul.log`).

- **Windows, Linux (.tar.gz / AppImage), Steam Deck, macOS**: the package is
  saved to your Downloads folder; extract or run it to install the new
  version. The Steam Deck download stays the Steam Deck download.
- **Android**: **Download** opens the new APK in your browser; open it to
  install over the current one (Android may ask you to allow installs from the
  browser). Your discs and saves stay.
- **RecompLauncher**: it updates the launcher itself; no check, no prompt.

## Your files

The launcher keeps its settings and a log in your user folder:

- Linux: `~/.local/share/gd-engine/gdul/`
- Windows: `%APPDATA%\gd-engine\gdul\`
- macOS: `~/Library/Application Support/gd-engine/gdul/`
- Android: the app's own storage (removed with the app)

On **macOS** put your disc images in `original_isos/` next to
`Guitar Dream Universal Launcher.app`. If they are not found, the app is
probably still where the download put it: macOS then runs it from a hidden
temporary copy (App Translocation) and the launcher tells you so. Move the
app to another folder with the Finder (Applications, say; take
`original_isos/` along or keep the discs in the save folder's
`original_isos/`) and open it again, or in Terminal run
`xattr -dr com.apple.quarantine "/path/to/Guitar Dream Universal Launcher.app"`.
If macOS asks whether the launcher may read your Downloads, Documents or
Desktop folder, allow it when your discs are there. On **Android** use Load ISO and pick
your disc image wherever it is on the device (Downloads, an SD card...): the
launcher reads it where it is, nothing is copied, and remembers it after a
restart. Keep the file where it was; if you move or delete it, or Android
withdraws the permission, Play says so: pick it again with Load ISO. A file
on a cloud drive must be downloaded to the device first. Every ready game
plays on Android (Guitar Hero and Guitar Hero II).

`config.txt` remembers the disc image chosen for each game; `gdul.log` has
one line per action (date, user, action); `logs/` the games' messages of
their last run. Each game keeps its own saves and settings in its own folder
(`gd-engine/gd01`, `gd-engine/gd02`).

## Problems

- A game is not lit: check that its disc image is in `original_isos/` or
  load it with Load ISO; the row says which disc it uses, and the folders
  link at the top right says where the launcher looked.
- A game does not start: the launcher shows why; `gdul.log` and
  `logs/<game>.log` in the folder above have the details. Please include them
  when you report a problem.
