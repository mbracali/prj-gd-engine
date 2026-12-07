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

}  // namespace gd::core::inputs
