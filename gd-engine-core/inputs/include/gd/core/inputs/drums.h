// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
//
// Rock Band Xbox 360 drum kits (XInput subtype 8). The pads are the face
// buttons (A green, B red, X blue, Y yellow), the kick is the left shoulder
// (a second pedal: left stick click). A Rock Band 2 / pro kit tells cymbals
// from pads with flag buttons: right stick click = a pad was hit, right
// shoulder = a cymbal was hit; D-pad up / down tell the yellow / blue cymbal
// (the colour button is pressed too). Clone Hero's drum mapping guide and
// RB4InstrumentMapper document the same layout. A 4-pad Rock Band 1 kit has no
// cymbals and sets no flags, so every hit is a pad.
#pragma once

#include <cstdint>

namespace gd::core::inputs {

// The decoded hits (Source::Kind::DrumHit indices).
enum class DrumHit { RedPad, YellowPad, BluePad, GreenPad, Kick, YellowCymbal, BlueCymbal, GreenCymbal, Count };

// The raw buttons of the kit (SDL gamepad button state).
struct DrumButtons {
    bool a = false, b = false, x = false, y = false;  // green, red, blue, yellow
    bool leftShoulder = false, leftStick = false;     // kick, second kick
    bool rightShoulder = false, rightStick = false;   // cymbal flag, pad flag
    bool dpadUp = false, dpadDown = false;            // yellow / blue cymbal
};

// Which hits are held. `cymbals`: the kit has cymbals (pro decoding); without
// it every colour button is a pad, as a Rock Band 1 kit plays.
uint32_t decodeDrums(const DrumButtons& b, bool cymbals);  // bit i = DrumHit(i)
inline bool hitHeld(uint32_t bits, DrumHit h) { return (bits >> unsigned(h)) & 1u; }

// A Rock Band Xbox 360 guitar's solo frets: the colour button (A green, B red,
// Y yellow, X blue, left shoulder orange) with the solo flag (left stick
// click). While the flag is held the colour is a small fret, not the big one.
struct GuitarButtons {
    bool a = false, b = false, y = false, x = false, leftShoulder = false;
    bool leftStick = false;  // solo flag
};
// bit i = small fret i (0 green .. 4 orange); bigOut: the big frets held.
uint32_t decodeSoloFrets(const GuitarButtons& g, uint32_t* bigOut = nullptr);

}  // namespace gd::core::inputs
