# The Jam!
id = `gd-g00`

The Guitar Dream Engine's **own game**: not a re-implementation of a disc, but
a new rhythm game built on `gd-engine-core`. It ships **no copyrighted
content**: songs and covers are read in place from the player's own discs
(Rock Band, Guitar Hero I, II, III, Encore...) shared through the Guitar Dream
Universal Launcher, and later from `engine/songs/<song>/` folders.

**State**: Wave 01 (in progress): engine foundation, main menu, cover-wall
background, News & Updates and music widgets, the Enhanced menu.
Backlog: `docs/tasks/gd-backlog.md`, section gd-game-00 (GD00-xxx).

**Build** (macOS / Linux): `./local_build.sh`, or for development
`engine/tools/dev_build.sh` then `engine/build/macos/gd00.app/Contents/MacOS/gd00 --windowed`
(Linux: `engine/build/macos/gd00`). Options: `--help`.
Graphics: Vulkan by default (OpenGL3 / SDL3 GPU fallback, never a black
screen); the Mac runs OpenGL3 until MoltenVK is bundled.

**Assets**: fonts in `engine/res/fonts/` (SIL OFL / Apache 2.0, licences
alongside), the logo in `engine/res/logo/`, Material Icons for in-game icons.


**In-game instrument support**:
- [ ] Guitar
- [ ] Bass
- [ ] Drums
- [ ] Vocals
- [ ] Keys
- [ ] Real guitar/bass (MIDI)
- [ ] Real drums (MIDI)

**In-game features**:
- [ ] Single player
    - [ ] Carrer
    - [ ] Quick play
- [ ] Two players
    - [ ] Carrer
    - [ ] Quick play
- [ ] Band play
    - [ ] Carrer
    - [ ] Quick play
- [ ] Unlocks and/or in-game shops
- [ ] Character creation
- [ ] Music creation


**Enhanced features by Guitar Dream Engine**:
- Higher resolutions.
- Higher framerates.
- AI upscalers.
- Image enhancers.
- Rich image filtering.
- Easy cheat codes.
- Cut content restored.
- Extended gamepad support.
- Mods support
