// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "gd/core/inputs/drums.h"

namespace gd::core::inputs {

uint32_t decodeDrums(const DrumButtons& b, bool cymbals) {
    uint32_t bits = 0;
    auto set = [&](DrumHit h) { bits |= 1u << unsigned(h); };
    if (b.leftShoulder || b.leftStick) set(DrumHit::Kick);
    if (!cymbals) {  // Rock Band 1: four pads, no flags
        if (b.b) set(DrumHit::RedPad);
        if (b.y) set(DrumHit::YellowPad);
        if (b.x) set(DrumHit::BluePad);
        if (b.a) set(DrumHit::GreenPad);
        return bits;
    }
    // Pro kit. The cymbal flag with a D-pad direction names the yellow / blue
    // cymbal even when a pad is hit at the same time (both flags set); without
    // a direction, a colour under the cymbal flag alone is its cymbal.
    const bool cym = b.rightShoulder, pad = b.rightStick;
    const bool yCym = b.y && cym && (b.dpadUp || !pad);
    const bool bCym = b.x && cym && (b.dpadDown || !pad);
    const bool gCym = b.a && cym && (!pad || !(yCym || bCym));
    if (b.b) set(DrumHit::RedPad);  // red has no cymbal
    if (b.y) set(yCym ? DrumHit::YellowCymbal : DrumHit::YellowPad);
    if (b.x) set(bCym ? DrumHit::BlueCymbal : DrumHit::BluePad);
    if (b.a) set(gCym ? DrumHit::GreenCymbal : DrumHit::GreenPad);
    return bits;
}

uint32_t decodeSoloFrets(const GuitarButtons& g, uint32_t* bigOut) {
    const bool frets[5] = {g.a, g.b, g.y, g.x, g.leftShoulder};
    uint32_t solo = 0, big = 0;
    for (unsigned i = 0; i < 5; ++i)
        if (frets[i]) (g.leftStick ? solo : big) |= 1u << i;
    if (bigOut) *bigOut = big;
    return solo;
}

}  // namespace gd::core::inputs
