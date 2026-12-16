// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// Menu input, the same for keyboard, gamepad / guitar, mouse and touch
// (docs/guidelines/universal_mechanisms.md, universal-menus.md):
//   Confirm = green / A / Enter / Space     Back = red / B / Esc / Backspace / right click
//   Start   = Start / Enter                 Gamepads = yellow / Y / F2
//   Blue    = blue / X / Tab                Orange = orange / LB / Q
//   Up/Down/Left/Right = d-pad, strum, stick, arrows (held keys repeat).
// The mouse: hover focuses, left click confirms what is under it, right click
// is Back, the wheel sends Up/Down. A touch is a click.
#include <cstdint>

namespace gd00 {

enum class Action : uint8_t { None, Up, Down, Left, Right, Confirm, Back, Start, Gamepads, Blue, Orange };

struct Pointer {
    float x = -1, y = -1;     // canvas units
    bool visible = false;     // the mouse moved recently (hides after 3 s, on any key / pad press)
    bool moved = false;       // moved this frame
    bool clicked = false;     // left click (or tap) this frame
    bool rightClicked = false;
    bool down = false;        // left button held
    int wheel = 0;            // notches this frame (+ = up)
    bool touch = false;       // the last pointer event was a touch
};

}  // namespace gd00
