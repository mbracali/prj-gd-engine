# gd-engine-core/inputs

The shared **input** area (`gdcore_inputs`, namespace `gd::core::inputs`):
controls, bindings, gamepads, guitars and drums, MIDI devices.

## What is in it (wave 12, 2026-12-07)

The model of the universal Gamepad menu (docs/spec-gamepad-menu.md,
docs/gamepad-profiles.md), SDL3 only, no game types:

- `controls.h`: every bindable control in the spec's sections (General,
  5 fret guitar, Rock Band guitar, Drums, Vocals), their names and
  controllers.json keys (the first 15 unchanged from gd01), the instrument
  types, `GameCaps` (players, drums, vocals, Rock Band guitar) and
  `mappingRows()` / `activeControls()`: which INPUTS MAPPING rows a device
  of a type shows, and fires, in a game.
- `profiles.h`: the binding `Source` (the games' kinds plus the decoded
  `drum_hit` / `solo_fret`) and the 8 default profiles of the 12-07 spec
  with their default bindings.
- `devices.h`: controller detection (`detectProfile`), the Linux USB
  product string (`usbProductString`: the CRKD Guitar hides behind the Xbox
  360 pad's 045e:028e) and the "Bind to:" name.
- `drums.h`: Rock Band Xbox 360 drum kits (4 pads, pro cymbals) and the
  guitar's solo frets, decoded from their button combinations.
- `tests/inputs_tests.cpp`: `gdcore_selftest inputs`.

## Purpose

Every game reads the same kinds of devices and offers the same controller
screens (docs/guidelines/universal-menus.md, 1.2.1 "Gamepads"), but each game
has its own copy today:

- gd-game-01: `src/input/input.cpp` (keyboard, SDL gamepads, guitars, the
  virtual pad for walks), `src/input/midi_in.cpp` (RtMidi, desktop only),
  `src/ui/gamepad_panel.cpp` (controllers.json).
- gd-game-02 / 03 / 04: their own input layers on gd02's engine.
- The launcher: its own menu navigation and auto-repeat (GH3's
  SetMenuAutoRepeatTimes, GD04-114).

## Plan

1. An interface for **devices** (`Device`: id, kind, name, buttons / axes /
   frets / whammy / tilt state, rumble) and **events**, fed by SDL3 gamepad /
   joystick / keyboard / mouse events and by MIDI, with no game types: games
   map device state to their own actions.
2. **Bindings**: a data model (action id to device inputs) and its JSON form,
   shared by every game's controller screen; the file format of gd01's
   `controllers.json` as the starting point, with a migration for each game's
   current file so no player loses a binding.
3. **Guitars and drums**: the known controllers (Rock Band / Guitar Hero
   guitars and drums by USB / Bluetooth id) recognised in one table, their
   axes normalised (whammy, tilt, the RB guitar's pickup switch).
4. **MIDI** behind a backend (RtMidi on desktop; Android's MIDI API later), so
   platforms without one simply list none.
5. **Menu repeat**: the auto-repeat timing as a reusable helper.
6. A headless self-test with SDL's virtual joysticks (`SDL_AttachVirtualJoystick`)
   and recorded MIDI messages.

Games adopt it one at a time (rule 1 of engine-backend-guidelines.md); the
game's own input code stays until then. Note for the self-tests: a physical
guitar plugged in changes device counts (usual-bugs.md): tests must ignore
real devices (`SDL_GAMECONTROLLER_IGNORE_DEVICES`) or use virtual ones only.
