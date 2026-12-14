# Universal mechanisms

The owner's "Universal menus" requirements of 2026-10-29: the mechanisms and
menus every game in this project must have, so that a player finds them the
same in every game. **This file is the reference for every game**; the owner
updates it from time to time. The general rules for every task (section 0 of
the requirements) are in
[docs/guidelines/general_guidelines.md](general_guidelines.md); how the
port's own screens look and behave in detail (gd-game-01 is the reference) is
in [docs/guidelines/universal_launcher.md](universal_launcher.md).

- **Context:** these rules create consistency across all the games we
  decompile and rebuild.
- **Outliers:** some games have needs of their own, but these rules are the
  starting point for every game.
- Where a game cannot do something, it says so in its own docs and backlog.

Implemented so far: **gd-game-01** (1.1.7), **gd-game-02** (0.1.9) and
**gd-game-03** (0.0.3). The
reference components are gd-game-01's: `engine/src/input/input.*` (the
universal controls and their bindings), `engine/src/input/midi_in.*`
(Generic MIDI through RtMidi), `engine/src/ui/gamepad_panel.cpp` (1.2.1),
`EnhancedPanel` in `engine/src/ui/select_panels.cpp` with `enhancedPreset` /
`migrateEnhanced` in `engine/src/app.cpp` (1.2.2), the help bar's Universal
Access Buttons (`addAccessButtons` in `engine/src/ui/ui_system.cpp`), and the
walks in `tools/walks.sh`. gd-game-02 copies them: the same `input.*` and
`midi_in.*`, `ui/gamepad_panel.cpp`, `ui/enhanced_panel.cpp`
(`enhancedPreset`, `migrateEnhanced`), the access buttons in `HelpBarPanel`
(`ui/panels.cpp`), and its `--walktest` walks (gamepads, gamepads_pad,
enhanced, mouse, cheats, band, logo_skip). gd-game-03 copies gd-game-02's (its engine
came from gd-game-02): the same `input.*`, `midi_in.*` and
`ui/gamepad_panel.cpp`, `ui/enhanced_panel.cpp` with gd-game-02's effects
chain (`render/enhanced_fx`, `enhanced_lights`, `hdr_output`,
`image_enhance`, the post chain's hooks) and calibration, the access
buttons, and the walks gamepads, gamepads_pad, enhanced, mouse, band and
logo_skip.

## 1.1 Universal behaviours

These behaviours are the default in every game.

### 1.1.1 Logo and credit screens

- The player can skip every credit, logo and movie screen.
- Any of these skips it: the **green fret**, the **red fret**, a **left
  mouse click**, a **touch** on the screen, **Enter** or **Start**. Watch out
  for gamepad inputs.

### 1.1.2 Band naming

The band-naming screens have caused recurring problems; they can be tricky.

- The screen works with **any up and down input** (d-pad, strum bar, arrow
  keys, on-screen buttons).
- **Start** and **Enter** are enough to confirm and move on to the next
  screen.
- When a letter needs confirming, the **green fret** always confirms it.

### 1.1.3 Navigation in menus

- Every game supports the **mouse and touch** by default: the player can
  click every option of the game with either.
- Some screens get clunky because of the way they were originally made, so
  the port adds workarounds to get through the menus: the **Universal Access
  Buttons (UAB)**:
  - **Up**: moves up in any menu of any game.
  - **Down**: moves down in any menu of any game.
  - **Start**: gives the Start input in any game.
  - **Confirm**: the same as the green fret; OK in any menu.
  - **Cancel**: the same as the red fret; cancel in any menu.
  - **Gamepads**: partly a necessity, partly an enhancement. Mostly on the
    main screen, there is always a way to set up the gamepads (see 1.2.1).
    Older games make this simple; newer ones can make it a mess.
- **Warning:** some games already show Confirm and Cancel; add them only
  where needed.
- How each family of games does it:
  - **Guitar Hero games:** almost every Guitar Hero game shows its commands
    in a bar at the bottom of the screen. Integrate the UAB into it: (1) the
    games show each command as a **pill** (background + icon + label), and
    the UAB (2) follow that pattern; (3) the pills have an orientation and
    order that look good on screen, and the UAB (4) match it so they look
    natural in the original game.
  - **Rock Band games:** their screens are more varied and hard to fit to one
    rule, Rock Band 3 above all. When their time comes, work it out by
    iterating and asking the owner, always with suggestions.

### 1.1.4 Default control mapping

Every game has default mappings set from the start; players count on them.
This is the general rule for control mapping, closely tied to the Gamepad
menu (1.2.1).

- Players set their inputs and choose their type. The types supported now:
  **5 fret guitar**, **Drums**, **Vocals**, **Gamepad**, **Generic MIDI
  input**.
  - **Generic MIDI:** show the input, bind it to a player and capture its
    inputs. Nothing is pre-selected for this kind of instrument. Players will
    probably need the keyboard to help: Backspace, Enter, Up and Down are the
    helpers.
- Rock Band 3 supports MIDI guitars and synths; we do not support them out of
  the box. If the engine recognises their inputs, fine, but players are on
  their own.
- A player binds **one instrument**: no player uses several inputs at once
  (see 1.2.1).
- **Mouse buttons can never be mapped.**

#### Keyboard

The defaults most players use.

| Original input | Key 1 | Key 2 | Notes |
|---|---|---|---|
| Green fret | 1 | F1 | Watch out for double inputs |
| Red fret | 2 | F2 | Watch out for double inputs |
| Yellow fret | 3 | F3 | Watch out for double inputs |
| Blue fret | 4 | F4 | Watch out for double inputs |
| Orange fret | 5 | F5 | |
| Red drumpad | 1 | -- | |
| Yellow drumpad | 2 | -- | |
| Blue drumpad | 3 | -- | |
| Green drumpad | 4 | -- | |
| Kick drum | Space | -- | |
| Yellow cymbal | Q | -- | 12-07 spec (was F2, which is also Red fret Key 2) |
| Blue cymbal | W | -- | Follows Q (wave 12) |
| Green cymbal | E | -- | Follows Q (wave 12) |
| Up | Up arrow | -- | Watch out for double inputs |
| Down | Down arrow | -- | Watch out for double inputs |
| Strum up | Up arrow | -- | Watch out for double inputs |
| Strum down | Down arrow | -- | Watch out for double inputs |
| Start | Enter | -- | |
| Select | Tab | -- | |
| Whammy | Shift | -- | |
| Effect selector up (mostly Rock Band guitars) | Left arrow | -- | Rock Band only, only in songs |
| Effect selector down (mostly Rock Band guitars) | Right arrow | -- | Rock Band only, only in songs |
| Gyro special trigger (special) | Tab | -- | |
| Small green fret | 6 | F6 | Rock Band only |
| Small red fret | 7 | F7 | Rock Band only |
| Small yellow fret | 8 | F8 | Rock Band only |
| Small blue fret | 9 | F9 | Rock Band only |
| Small orange fret | 0 | F10 | Rock Band only |

| Option | Effect | Type | Default |
|---|---|---|---|
| Require strum | Guitar gameplay: notes need a strum | Check box | **On** |

#### Touch controls

A smaller set, for smaller screens.

| Original input | Key 1 | Key 2 | Notes |
|---|---|---|---|
| Green fret | Virtual button at the bottom of the screen | -- | |
| Red fret | Virtual button at the bottom of the screen | -- | |
| Yellow fret | Virtual button at the bottom of the screen | -- | |
| Blue fret | Virtual button at the bottom of the screen | -- | |
| Orange fret | Virtual button at the bottom of the screen | -- | |
| Red drumpad | Virtual button at the bottom of the screen | -- | |
| Yellow drumpad | Virtual button at the bottom of the screen | -- | |
| Blue drumpad | Virtual button at the bottom of the screen | -- | |
| Green drumpad | Virtual button at the bottom of the screen | -- | |
| Kick drum | Virtual button at the bottom of the screen | -- | |
| Yellow cymbal | -- | -- | |
| Blue cymbal | -- | -- | |
| Green cymbal | -- | -- | |
| Up | Virtual button at the right of the screen | -- | Watch out for double inputs |
| Down | Virtual button at the right of the screen | -- | Watch out for double inputs |
| Strum up | Virtual button at the right of the screen | -- | Watch out for double inputs |
| Strum down | Virtual button at the right of the screen | -- | Watch out for double inputs |
| Start | Virtual button at the right of the screen | -- | Watch out for double inputs |
| Select | Virtual button at the right of the screen | -- | Watch out for double inputs |
| Whammy | -- | -- | |
| Effect selector up (mostly Rock Band guitars) | -- | -- | |
| Effect selector down (mostly Rock Band guitars) | -- | -- | |
| Gyro special trigger (special) | Two fingers on the left of the screen | -- | |
| Small green / red / yellow / blue / orange fret | -- | -- | |

| Option | Effect | Type | Default |
|---|---|---|---|
| Require strum | Guitar gameplay: notes need a strum | Check box | **Off** |

#### XInput gamepad

Simpler: the PlayStation 2's default layout. PS2 button names are used here;
every gamepad has something similar.

| Original input | Key 1 | Key 2 | Notes |
|---|---|---|---|
| Green fret | L2 | -- | |
| Red fret | L1 | -- | |
| Yellow fret | R1 | -- | |
| Blue fret | R2 | -- | |
| Orange fret | X (Cross) | -- | |
| Red drumpad | L2 | -- | |
| Yellow drumpad | L1 | -- | |
| Blue drumpad | R1 | -- | |
| Green drumpad | R2 | -- | |
| Kick drum | X (Cross) | -- | |
| Yellow cymbal | Square | -- | |
| Blue cymbal | Triangle | -- | |
| Green cymbal | Circle | -- | |
| Up | D-pad up | -- | Watch out for double inputs |
| Down | D-pad down | -- | Watch out for double inputs |
| Strum up | D-pad up | -- | Watch out for double inputs |
| Strum down | D-pad down | -- | Watch out for double inputs |
| Start | Start | -- | Watch out for double inputs |
| Select | Select | -- | Watch out for double inputs |
| Whammy | Left analog stick | Right analog stick | Watch out for double inputs |
| Effect selector up / down (mostly Rock Band guitars) | -- | -- | |
| Gyro special trigger (special) | Select | -- | Watch out for double inputs |
| Small green / red / yellow / blue / orange fret | -- | -- | |

| Option | Effect | Type | Default |
|---|---|---|---|
| Require strum | Guitar gameplay: notes need a strum | Check box | **Off** |

Fixes to the requirements' tables (accepted by the owner on 2026-10-29): the
gamepad's blue fret is R2 (the table said L2), the gamepad's green drumpad is
R2 (it said L2), and the third "Yellow cymbal" row of each table is the
**Green cymbal** (Circle on the gamepad, F4 on the keyboard).

#### Guitar Hero and Rock Band original instruments

Map what makes sense for each instrument (looking it up on the web is fine).

#### Generic inputs

We cannot map every input device out there, so the engine lets the player
connect anything and map its buttons as they wish. The **Require strum**
option is a must here too.

## 1.2 Universal menus

Moved to [universal-menus.md](universal-menus.md) (owner, 1.1.13): the
GAMEPADS menu, the Enhanced menu and the help bar's access buttons, every
game. The Enhanced menu's backend options (Graphics backend, Audio backend)
are in [engine-backend-guidelines.md](engine-backend-guidelines.md).

## HDR (2026-10-30)

One Enhanced option, **HDR** (`hdr`), in Performance & graphics after Show
FPS Counter; no other HDR settings (no sliders: paper white and headroom
come from the system). Every game copies it (gd-game-01 1.1.7, gd-game-02
0.1.8 first; gd-game-03 0.0.2 ported it from gd-game-02; later games port it
from gd-game-02).

| Value | Behaviour |
|---|---|
| **None** (`none`, the default) | The original image, unchanged: the SDR chain draws exactly the same pixels as without the option |
| **Emulated** (`emulated`) | The 3D scene (venue, band, their effects) draws into an RGBA16F target, so lights, additive effects and bloom keep values above 1.0. After ambient occlusion and bloom, an auto exposure (the scene's log-average luminance, mip-reduced on the GPU, eased over about a second, half the difference to the key and within -0.5 .. +0.5 stop, so dark venues and menus do not pump) and the ACES filmic tone map (Narkowicz's fit) bring it to SDR; cinematic colour, grading, anti-aliasing, upscaling, sharpening, aberration and grain then run as before. The highway, HUD and menus are drawn after it, untouched |
| **True HDR** (`true`) | The same, output to an HDR display: the frame draws into an RGBA16F target and is converted at the end for the window's HDR surface, the UI at the display's paper white (SDL's `SDL_PROP_WINDOW_SDR_WHITE_LEVEL_FLOAT`), the scene's highlights up to its headroom (`SDL_PROP_WINDOW_HDR_HEADROOM_FLOAT`; the tone map's shoulder reaches it), re-read on `SDL_EVENT_WINDOW_HDR_STATE_CHANGED`. Windows: a floating-point (WGL RGBA16F) pixel format, composed as scRGB (linear, 1.0 = 80 nits). Linux: Wayland only, an EGL RGBA16F surface with `EGL_EXT_gl_colorspace_scrgb_linear`, else `EGL_EXT_gl_colorspace_bt2020_pq` (+ `EGL_EXT_surface_SMPTE2086_metadata`) |

Fallback (one behaviour for every game): **True HDR is always selectable and
never greyed**; where it cannot run, the game uses **Emulated** and the help
box's "Now:" line says why (macOS and Android: no OpenGL HDR path; X11 and
the Steam Deck's game mode: no HDR surface; no scRGB / PQ colour space in
the driver's EGL; no floating-point window; HDR off for the display). The
surface is chosen when the window is made, so choosing True HDR takes effect
the next time the game starts (until then: Emulated, and the help says so);
leaving it is immediate. A window or context that cannot be made with the
HDR surface is made again without it: never a crash or a black window. The
log says which path was taken (`hdr: scRGB surface`, `hdr: unavailable
(<reason>), using Emulated`). A temporal AI upscaler (FSR 3.1 / DLSS) takes
an 8-bit image, so with one the highlights are tone mapped to SDR.

Modes: Original Feel, Steam Deck, Clean Image, Rocking on a Budget and Good
Old Days set None; Max Out (Full HD) and Max Out (4K) set Emulated (gd-game-02's
Remove All Effects turns HDR off with every other effect). An
`enhanced.json` or settings file without `hdr` loads as None; Export, Load
User Settings and the value checks include it.

## Accessibility (2026-11-10, #67, GDALL-039)

A section of the Enhanced menu, **Accessibility**, just before Cheats &
enhancers, in every game (owner, #67). Its options are Enhanced options:
**off by default**, so the original gameplay stays exactly as it is unless a
player turns one on. Saved in `enhanced.json`, written by Export User Files
and read by Load User Settings like every other option (a file without the
key loads as off). No Mode button changes them.

**Easy Chords** (`easy_chords`; gd-game-01 stores a boolean, the others
`off` / `on`), for keyboards (key rollover, F1-F5 far apart) and
accessibility. Help text: "A chord counts when you press any of its frets
(one or more of them, none outside the chord). Off, as the original: every
fret of the chord."

- **On:** a chord gem (2 to 5 frets) is hit when the held frets are a
  non-empty part of the chord's frets: one fret of it is enough, a fret
  outside the chord misses (green + yellow on a green-red-yellow chord hits;
  green + orange + yellow on a green-orange chord misses). Everything else
  stays each game's own: the strum and its windows, the 60 ms wrong-strum
  grace (GH2 / Encore / RB) or the form-before / after-strumming windows
  (GH3), HOPO and tap rules (chords stay strummed where the original says
  so), and single notes with their anchoring.
- **Frets that strum** (a joypad, or Require Strum off): the first fret of
  the chord hits it at once; the chord's other frets pressed while it is
  still in its window are not overstrums.
- **Sustains:** a chord's sustain lasts while any of its frets is held; a
  fret outside the chord pressed during it ends it, as before.
- **Score:** the hit scores as if the whole chord were played (the head and
  the sustain's points count every fret of the chord), so the score and
  the stars do not drop with the option on.
- **Rock Band (gd-game-05):** guitar and bass only; drums and vocals are
  never affected.
- **Off:** the judge runs exactly as before (every fret of the chord, no
  other). Self-tests in every game check it: off (a fresh save), one fret of
  a chord misses; on, one fret hits and scores as the whole chord, a fret
  outside the chord misses, the sustain lasts on one fret. Walks check the
  save, Export and Load User Settings (gd-game-01 `easy_chords`, gd-game-02 /
  03 `enhanced`, gd-game-04 `mouse`, gd-game-05 `rb_enhanced`).

## Decisions taken for gd-game-01 (2026-10-29)

- gd-game-01 implemented this first; gd-game-02 (0.1.8) copies its
  components. gd-game-03 and gd-game-04 are next.
- **Enhanced visual effects still default to off** (the original look, the
  "Original feel" mode), as decided earlier for every module; the Modes are
  presets that set many options at once.
- **XInput gamepads and Rock Band guitars are always on**: their switches are
  gone. Mouse selection is on by default; touch is on by default only on
  Steam Deck and Android.
- **Generic MIDI** uses RtMidi (MIT, vendored in
  `gd-game-01/engine/third_party/rtmidi/`): ALSA on Linux, WinMM on Windows,
  CoreMIDI on macOS. Android shows MIDI as unavailable for now; a Linux
  build without the ALSA headers does too.
- Guitar Hero has **two players**, and neither drums, vocals nor synth: the
  Instrument dropdown offers 5 Fret Guitar, Gamepad (a gamepad plays the
  guitar part, so its mapping shows the 5 fret guitar section too) and
  Generic MIDI; players 3 and 4 are listed as unavailable; the Rock Band,
  drum and vocal sections of 1.2.1.2 are not shown.
- 1.1.6 and older `enhanced.json` and `controllers.json` files still load:
  their values are mapped to the new ones (for example Bloom High is 3x,
  Chromatic Aberration on is Medium).

## Removed from every game's Enhanced menu (2026-10-30)

The owner removed two options from the Enhanced menu of every game; they
**must not be added to future games** (gd-game-03, gd-game-04 and later):

- **Add Fog to the Ground (Experimental)** (`ground_fog`), with its height
  fog and the volumetric Super Fog (light shafts);
- **Anamorphic Light Streaks** (`light_streaks`).

Their code, shaders, presets and tests are gone from gd-game-01 (1.1.7)
and gd-game-02 (0.1.8). An `enhanced.json` or an imported settings file
that still has these keys loads normally: the keys are ignored and dropped.
(The original games' own environment fog, and note streaks in gameplay, are
unrelated and stay.)

## Decisions taken for gd-game-02 (2026-10-29)

- The same behaviour, layout, names and defaults as gd-game-01, in Guitar
  Hero II's menus, font and colours. Guitar Hero II has **two players**:
  players 3 and 4 are listed as unavailable; the Instrument dropdown offers
  5 Fret Guitar, Gamepad and Generic MIDI.
- Kept from gd-game-02's own menus: a pad's **Controller Type** row in
  Customize inputs (Guitar Hero II's Xbox 360, old Xbox, PS2-adapter, Rock
  Band and gamepad layouts), and **Remove All Effects** (the last row of
  Performance & graphics), with Color Grading (and Sepia), Sharpening and
  Disable Shaky Camera.
- The keyboard's Enter is Start (the keyboard table): it selects in the
  menus and pauses a song; unbound, Enter still strums in a song.
- 0.1.7 `enhanced.json` and `controllers.json` files still load, mapped to
  the new values as gd-game-01's 1.1.6 files are.

## Decisions taken for gd-game-03 (2026-10-30)

- The same behaviour, layout, names and defaults as gd-game-02 0.1.8, in
  Guitar Hero Encore's menus, font and colours. Two players (3 and 4
  unavailable); the Instrument dropdown offers 5 Fret Guitar, Gamepad and
  Generic MIDI; a pad's Controller Type row is kept, as in gd-game-02.
- The Enhanced menu lists every option of the table, in its order, with
  gd-game-02's effects ported (GD03-043 / GD03-047): touch, calibration,
  Sharper Text, anti-aliasing, FSR 1, HDR, the visual effects, the venue
  extras, Remove All Effects, No Fail, Autoplay and Forgiving HOPOs; the
  Modes set them as gd-game-02's do. Every effect is off by default (Bokeh
  Medium and Particles Original are the game's own), HDR None; the effects
  work in 4:3 and 16:9. Still greyed: Enable Cut Content (gd-game-03 0.0.3:
  nothing unused on the disc to restore) and FSR 3.1 / DLSS (gd-game-01's
  Vulkan upscaler). The Flaming Head cheat burns from 0.0.3, and Encore's
  own Horse Head cheat is in Cheats & Enhancers. Kept from
  gd-game-03's own menu: **Widescreen (16:9)** after Resolution (4:3 is the
  default, as on the PS2). Ground Fog and Light Streaks are not there.
- The port's universal menus open without a transition (also skipping the
  old screen's exit); the game's own screens without a transition still
  see the old screen's exit, as on the PS2 (gd-game-03 marks its universal
  menus `port_universal_menu`; gd-game-02 skips the exit for any screen
  without a transition).
- 0.0.1 `enhanced.json` and `controllers.json` files still load (the XInput /
  Rock Band switches are dropped).
