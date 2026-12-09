// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
//
// Recognising controllers: which default profile a connected device gets
// (docs/gamepad-profiles.md "Detection"). One table for every game.
#pragma once

#include <cstdint>
#include <string>

#include <SDL3/SDL_joystick.h>

#include "gd/core/inputs/profiles.h"

namespace gd::core::inputs {

// What can be known about a joystick without opening it.
struct DeviceIdentity {
    uint16_t vendor = 0, product = 0, version = 0;
    std::string sdlName;     // SDL's name (often a generic "Xbox 360 Controller")
    std::string usbProduct;  // the USB product string, "" when unknown
    int joystickType = 0;    // SDL_JoystickType
};

// The USB product string of an SDL joystick (Linux: from sysfs through its
// /dev/input/eventN path; elsewhere ""). Wired XInput guitars and drum kits
// often reuse the Xbox 360 pad's USB id (045e:028e) and the Linux xpad driver
// hides their XInput subtype; the CRKD Guitar even leaves the subtype out of
// its descriptor. Their product string still says what they are.
std::string usbProductString(SDL_JoystickID id);
DeviceIdentity identify(SDL_JoystickID id);

// The default profile for a joystick: a guitar (by SDL type, USB id or
// name), a drum kit (4-pad or with cymbals), the 8BitDo, else a gamepad.
ProfileId detectProfile(const DeviceIdentity& d);

// The PS3 Guitar Hero guitars (USB id 12ba:0100: the GH3 / World Tour / GH5
// PS3 guitars, Santroller boards in PS3 Guitar Hero mode) report their frets
// as yellow, green, red, blue, orange in bits 0..4; the Rock Band ones
// (12ba:0200, the Wii 1bad:0004 / 3010) as blue, green, red, yellow, orange
// [I: the PlasticBand report layouts]. SDL's PS3 driver
// (SDL_hidapi_ps3.c, HandleStatePacket19) passes bits 0..3 on as Square
// West, Cross South, Circle East, Triangle North, so on a Guitar Hero one
// yellow comes as West (X) and blue as North (Y): the Xbox guitar layout
// every game binds (yellow Y, blue X) with the two swapped (W12F-35).
bool swapsYellowBlue(uint16_t vendor, uint16_t product);

// An SDL mapping string ("guid,name,a:b0,...") with its x and y targets
// swapped; anything else kept as it is.
std::string swapMappingXY(const std::string& mapping);

// Call before SDL_OpenGamepad: a gamepad swapsYellowBlue() names gets its SDL
// mapping with x and y swapped (once a process: SDL keeps the new mapping for
// its GUID), so it reads as an Xbox guitar (yellow North, blue West) in
// every game's guitar profile and in the Gamepads screen. True when the
// device is such a guitar (mapped now or before).
bool normalizeGuitarLayout(SDL_JoystickID id);

// The name to show in "Bind to:": the USB product string when SDL's name is a
// generic one hiding a guitar or drum kit ("CRKD Guitar"), else SDL's name.
std::string displayName(const DeviceIdentity& d);

// Multiple keyboards (12-07 spec, docs/gamepad-profiles.md "Multiple
// keyboards"): SDL gives each keyboard its own SDL_KeyboardID on Windows and
// native X11, so two players can each have one. X11 also lists virtual ones
// ("Virtual core keyboard", "... XTEST keyboard"), XWayland one
// "xwayland-keyboard", and Wayland merges every keyboard into one seat: those
// are never a player's own keyboard.
bool isPhysicalKeyboard(const std::string& sdlName);

// Automated tests (selftests, walks: GDALL-083) see only the virtual pads
// they attach themselves (SDL_AttachVirtualJoystick): a real guitar or pad
// plugged in would take Player 1 and change the device order the walks
// expect. Call before SDL_Init. It hides every physical joystick and gamepad
// through SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT (a list naming no real
// device: SDL's device backends drop the rest, its virtual driver never
// checks the list). GD_TEST_REAL_PADS=1 keeps the real ones.
void hidePhysicalControllersForTests();

// A test run: a "--<name>test" argument (--selftest, --walktest, --uitest,
// --chartest ...) or the walks' injected keys (keysEnv, e.g. "GD07_KEYS",
// set). Then hidePhysicalControllersForTests(). Call from main, before SDL_Init.
void hidePhysicalControllersIfTestRun(int argc, char** argv, const char* keysEnv);

}  // namespace gd::core::inputs
