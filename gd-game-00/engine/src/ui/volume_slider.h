// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// The Volume Mix's bar (ui/volume_mix.cpp): drawn by Options > Enhanced's
// Slider rows, the pause menu's VOLUME panel and the jukebox's volume, so
// the three look and feel the same.
#include <string>

#include "render/gfx.h"

namespace gd00 {

struct VolumeBarStyle {
    float trackH = 10;   // the track's height
    float knob = 24;     // the knob's diameter (0: none)
    float hl = 0;        // 0..1 selected / hovered (brighter, a glow)
    float dim = 1;       // 0.4: not built yet (greyed)
    float alpha = 1;     // the whole bar's opacity
};

// A bar from x to x + w, centred on cy, filled to `frac` (0..1).
void drawVolumeBar(Gfx& g, float x, float cy, float w, float frac, const VolumeBarStyle& st);
// The percent (0..100, in 5 % steps) under a pointer at px on that bar.
int volumeBarPercent(float px, float x, float w);
// "80%".
std::string volumePercentText(int percent);

}  // namespace gd00
