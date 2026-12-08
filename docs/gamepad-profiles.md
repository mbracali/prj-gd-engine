# Gamepad default profiles

> Purpose: the technical setup of every default profile of the universal
> Gamepad menu (owner spec 2026-12-07 §1.1), so agents know how each
> peripheral really shows up and which bindings it gets out of the box.
> Code: `gd-engine-core/inputs` (`profiles.h` / `profiles.cpp` for the
> bindings, `devices.h` / `devices.cpp` for detection, `drums.h` for the
> Rock Band combinations). Menu spec: [spec-gamepad-menu.md](spec-gamepad-menu.md).

Every profile maps one peripheral. A player binds one device (one
instrument); a profile only fills that device's default bindings, which the
player can change in **Customize inputs** (two inputs per control).

Hardware marked **measured** was plugged into the owner's machine on
2026-12-07 (Fedora 44, kernel xpad driver, SDL 3.4.20, Wayland) and read
with an SDL3 probe and the USB descriptors in sysfs. **[web]** rows come
from public mapping guides; **[I]** marks an inference still to confirm on
hardware.

## The profiles

| Profile (in-game name) | Key in controllers.json | Peripheral | Instrument type | Require Strum |
|---|---|---|---|---|
| Keyboard (Frets on Fire like) | `keyboard` | Any keyboard | 5 Fret Guitar (any) | On |
| XInput Gamepad | `xinput_gamepad` | Wired Xbox 360 controller | Gamepad (any) | Off |
| XInput 8BitDo | `xinput_8bitdo` | 8BitDo Ultimate, 2.4 GHz dongle, XInput mode | Gamepad (any) | Off |
| XInput Guitar (Harmonix 1) | `xinput_guitar` | Rock Band 1 Xbox 360 guitar | 5 Fret Guitar | On |
| CRKD Guitar | `crkd_guitar` | CRKD guitar (late-2026 firmware), XInput mode | 5 Fret Guitar | On |
| XInput 4 Pad Drums | `xinput_drums` | Rock Band 1 Xbox 360 drums | Drums | Off |
| XInput 4 Pad Drums + Cymbals | `xinput_drums_cymbals` | Rock Band 2 Xbox 360 drums with pro cymbals | Drums | Off |
| Touch Controls | `touch` | Touch screen (Android, Steam Deck) | Any | Off |
| Generic MIDI | `generic_midi` | Any MIDI input (nothing pre-selected) | Generic MIDI | On |

Games keep their own extra types where the original needs them (PS2 guitar
through an adapter, the HID Rock Band guitars for PS3 / Wii / RB4, gd04's
"Xbox guitar (old layout)"); they are not default profiles of the spec.

## Hardware setup per profile

### Keyboard (Frets on Fire like)

- **How it shows up:** SDL keyboard events. On **Wayland, SDL merges every
  keyboard into one** ("Virtual core keyboard (seat0)"), so two physical
  keyboards cannot be told apart there (measured: laptop keyboard, a
  Bluetooth Logitech K380s and the 8BitDo dongle's keyboard interface all
  arrive as one). X11 (XInput2) and Windows (raw input) report each keyboard
  separately. See "Multiple keyboards" below.
- **Defaults:**

| Control | Key 1 | Key 2 |
|---|---|---|
| Green / Red / Yellow / Blue / Orange fret | 1 / 2 / 3 / 4 / 5 | F1 / F2 / F3 / F4 / F5 |
| Strum up / down, menu Up / Down | Up / Down arrow | |
| Start / Select | Enter / Tab | |
| Whammy | Left Shift | Right Shift |
| Gyro special trigger | Tab | |
| Small green .. orange fret (Rock Band) | 6 7 8 9 0 | F6 .. F10 |
| Effect selector up / down (Rock Band) | Left / Right arrow | |
| Red / Yellow / Blue / Green drumpad | 1 / 2 / 3 / 4 | |
| Kick drum | Space | |
| Yellow cymbal | Q (12-07 spec) | |
| Blue / Green cymbal | W / E [I: the spec lists the yellow cymbal only] | |
| Vocals Confirm / Cancel | Enter / Esc | Backspace (Cancel) |
| Vocals Start / Select / Up / Down | Enter / Tab / Up / Down | |

  The fret and drum keys overlap (1-4) on purpose: a device fires only the
  controls of its instrument type (`activeControls`), so a keyboard set to
  Drums never also strums. Fixed helpers that always work the menus: Esc /
  Backspace (back), Enter (select), the arrows.

### XInput Gamepad — wired Xbox 360 controller (measured)

- USB `045e:028e`, bcdDevice `0114`, product "Controller", manufacturer
  "©Microsoft Corporation". XInput descriptor (`0x21`):
  `11 21 00 01 01 25 81 14 …` — subtype byte (offset 4) **`01` = gamepad**.
- SDL: name "Xbox 360 Controller", gamepad type XBOX360, joystick type
  GAMEPAD, 11 buttons, 6 axes, 1 hat, standard mapping.
- **Defaults (Guitar Hero 1's joypad mode):** Green = LT (axis past 75%),
  Red = LB, Yellow = RB, Blue = RT, Orange = A; strum and menus = D-pad up /
  down; Whammy = left or right stick X; Gyro (Star Power) = Back; Start =
  Start; Select = Back. Drums mirror the frets (green pad LT, red LB, yellow
  RB, blue RT, kick A) [I: GH1 had no drums]. Vocals: A confirm, B cancel.

### XInput 8BitDo — 8BitDo Ultimate (measured)

- The owner's unit is an **8BitDo Ultimate 2 Wireless** (the spec says
  "Ultimate 3"): USB `2dc8:310b` through its 2.4 GHz dongle, product "8BitDo
  Ultimate 2 Wireless Controller for PC". Interface 0 is XInput (subtype
  `01` = gamepad); interfaces 1-2 are a HID keyboard and mouse (its extra
  buttons can type keys / move the pointer: those arrive as keyboard / mouse,
  never as the pad).
- SDL: name "8BitDo Ultimate 2 Wireless Controller", gamepad type XBOX360,
  standard Xbox mapping.
- **Defaults:** the same as XInput Gamepad (it is detected by vendor
  `0x2dc8`, so it gets its own profile name).

### XInput Guitar (Harmonix 1) — Rock Band 1 Xbox 360 guitar (measured)

- USB `1bad:0002`, bcdDevice `0103`, product "Harmonix Guitar for Xbox 360".
  XInput descriptor `11 21 10 01 06 25 81 14 …` — subtype **`06` = guitar**.
- SDL: name "Harmonix Rock Band Guitar", gamepad type XBOX360, but joystick
  type **GAMEPAD** (the xpad driver hides the subtype): detected by vendor
  `0x1bad` (Harmonix) / `0x1430` (RedOctane).
- **Defaults (Rock Band 1):** Green A, Red B, Yellow Y, Blue X, Orange LB;
  strum D-pad up / down; Whammy right stick X; tilt (Gyro / Star Power)
  right stick Y [I, as gd04] plus Back; Start / Select = Start / Back.
  **Solo frets** = the colour button **with the left stick click held** (the
  guitar's solo flag; `decodeSoloFrets`, source kind `solo_fret`). The
  pickup / effect switch is not bound by default [I: its axis to be read on
  the owner's guitar].

### CRKD Guitar (measured)

- **It hides behind the Xbox 360 pad's USB id:** `045e:028e`, bcdDevice
  `0572`, product **"CRKD Guitar"**, manufacturer "CRKD". Its XInput
  descriptor is 16 bytes, `10 21 10 01 24 81 78 …`, and **has no subtype
  byte at all**, so even reading the descriptor cannot tell it is a guitar.
- SDL: name "Xbox 360 Controller", gamepad type XBOX360, joystick type
  GAMEPAD — identical to a real pad. Before wave 12 every game treated it as
  a gamepad and listed it as a second "Xbox 360 Controller".
- **Detection:** on Linux the USB product string is read from sysfs through
  the device's `/dev/input/eventN` path (`usbProductString`); "guitar" in it
  makes it a guitar and "crkd" picks this profile; "Bind to:" shows "CRKD
  Guitar". On Windows, XInput itself reports the guitar subtype to SDL
  [I: not checked on Windows].
- **Defaults:** the XInput guitar layout (frets A B Y X LB, D-pad strum,
  right stick X whammy, right stick Y tilt + Back) without solo frets [I:
  button order to confirm with a press-every-button capture on the owner's
  CRKD].

### XInput 4 Pad Drums — Rock Band 1 Xbox 360 drums [web]

- XInput subtype **`08` = drum kit** (Microsoft XUSB docs); Harmonix vendor
  `0x1bad`. Not connected on 2026-12-07.
- Layout (Clone Hero drum mapping guide): Green pad A, Red pad B, Blue pad
  X, Yellow pad Y, kick pedal LB, second kick left stick click.
- **Defaults:** the pads and kick through the decoded `drum_hit` sources
  (`decodeDrums(…, cymbals = false)`: every colour hit is a pad). In the
  menus the pads are also the frets (green confirms, red cancels); Start /
  Back / D-pad as on a pad.

### XInput 4 Pad Drums + Cymbals — Rock Band 2 Xbox 360 drums [web]

- The same kit with the pro cymbal expansion. A hit is a **combination**:
  the colour button plus a flag — right stick click = a pad was hit, RB = a
  cymbal was hit; D-pad up = the yellow cymbal, D-pad down = the blue one;
  the green cymbal is A with the cymbal flag. Red has no cymbal.
- **Defaults:** `decodeDrums(…, cymbals = true)` turns the combinations into
  the four pads, the kick and the yellow / blue / green cymbals, so a pad
  and a cymbal of the same colour never fire each other. Detection cannot
  tell a pro kit from a 4-pad one, so a detected kit starts as "XInput 4
  Pad Drums" and the player picks "+ Cymbals".

### Touch Controls

- On-screen buttons drawn by the game (Android, Steam Deck; off on
  desktop). Frets: virtual buttons on the highway lanes; drum pads the same,
  with the kick drawn below the drum pads; Up / Down / Start / Select at the
  right edge; Gyro: two fingers on the left. No Whammy (Shake for Whammy on
  Android), no small frets, no cymbals (universal_mechanisms.md 1.1.4).
  No bindings in `defaults()`: the game owns the touch layout.

### Generic MIDI

- Any MIDI port (RtMidi: ALSA / WinMM / CoreMIDI; none on Android).
  **Nothing pre-selected**: the player captures every control. The keyboard
  stays usable as the helper (Backspace, Enter, Up, Down).

## Detection order (`detectProfile`)

1. A drum kit — SDL joystick type DRUM_KIT, or "drum" in SDL's name or the
   USB product string → XInput 4 Pad Drums.
2. A guitar — SDL type GUITAR, "guitar" in either name, or a Harmonix
   (`0x1bad`) / RedOctane (`0x1430`) vendor → CRKD Guitar when "crkd" is in
   either name, else XInput Guitar (Harmonix 1).
3. 8BitDo vendor `0x2dc8` → XInput 8BitDo.
4. Anything else → XInput Gamepad.

The games run their own extra checks first (HID Rock Band guitars by USB id,
PS2 adapters by name, Santroller boards), as before.

## Multiple keyboards

The spec wants several keyboards to be separate devices (two players on
two keyboards). SDL 3 gives each keyboard an id (`SDL_KeyboardID`) on
Windows and X11 [I: not tested here], but under **Wayland all keyboards share one id**
(measured). So: per-keyboard devices work where the platform reports them;
on Wayland the keyboards act as one device (the split keyboard, `--kb2p`,
stays the way to put two players on keyboards there).

Implemented in every booting game (wave 12): when SDL reports two or more
physical keyboards (`isPhysicalKeyboard` skips X11's "Virtual core" /
XTEST and XWayland's), each is also listed in "Bind to:" as "Keyboard:
<name>" (`kbd:<SDL id>`, saved as `keyboard:<name>`). Bound to a player it
plays with its own keys, bindings and Require Strum; a keyboard without a
player keeps working as the shared "Keyboard". Reading `/dev/input` directly
would see every keyboard on Wayland too, but needs the `input` group (which
can read every keystroke), so it is not used.

## Checking a profile on hardware

`tools/padcapture/padcapture.c` asks for each input in turn and prints the
raw buttons / axes / hats that moved and their SDL gamepad names:

    cc tools/padcapture/padcapture.c -o padcapture $(pkg-config --cflags --libs sdl3)
    ./padcapture crkd guitar      # or: harmonix guitar, 8bitdo pad, drum drums

## Sources

- Measured: SDL3 probe + `/sys/bus/usb/devices/*/descriptors` on the owner's
  machine, 2026-12-07.
- [Clone Hero drum mapping guide](https://wiki.clonehero.net/link/41) — the
  Xbox 360 drum buttons, pad / cymbal flags.
- [Microsoft: DirectInput and XUSB devices](https://learn.microsoft.com/en-ie/Windows/Win32/xinput/directinput-and-xusb-devices)
  — XInput subtypes (guitar 6, drum kit 8).
- [docs/guidelines/universal_mechanisms.md](guidelines/universal_mechanisms.md)
  §1.1.4 — the keyboard and touch tables.
