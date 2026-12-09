// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

// gd::core::render screen fit (W12F-20, #150): where a game's fixed logical
// screen (1280x720 in every game) goes in the window. Fit keeps its aspect
// with black bars (the games' own letterbox / pillarbox, to the pixel as
// before); Stretch fills the whole window, so a 20:9 phone has no side bars
// (the picture is wider than the original's). Every game sizes its picture
// and maps the mouse and touch through fitRect / toLogical, so the pointer
// follows the picture in either mode. Header only, no SDL.

#include <algorithm>
#include <string>

namespace gd::core::render {

enum class ScreenFit { Fit, Stretch };

// The Enhanced setting "screen_fit": "fit" (default) or "stretch".
inline ScreenFit screenFitFromString(const std::string& v) { return v == "stretch" ? ScreenFit::Stretch : ScreenFit::Fit; }
inline const char* screenFitName(ScreenFit f) { return f == ScreenFit::Stretch ? "stretch" : "fit"; }

// The process-wide mode: the game sets it from its Enhanced setting (each
// game module has its own copy), its renderer and pointer mapping read it.
inline ScreenFit& screenFit() {
    static ScreenFit mode = ScreenFit::Fit;
    return mode;
}

struct FitRect {
    int x = 0, y = 0, w = 1, h = 1;
};

// The picture of a logicalW x logicalH screen in a winW x winH window
// (pixels, origin top-left). Fit: the largest rect of the logical aspect,
// centred (w = int(logicalW * scale), x = (winW - w) / 2, as the games did).
// Stretch: the whole window.
inline FitRect fitRect(int winW, int winH, float logicalW, float logicalH, ScreenFit mode = screenFit()) {
    FitRect r;
    if (mode == ScreenFit::Stretch) {
        r.w = std::max(1, winW), r.h = std::max(1, winH);
        return r;
    }
    const float scale = std::min(float(winW) / logicalW, float(winH) / logicalH);
    r.w = std::max(1, int(logicalW * scale));
    r.h = std::max(1, int(logicalH * scale));
    r.x = (winW - r.w) / 2;
    r.y = (winH - r.h) / 2;
    return r;
}

// The same in float (window points, e.g. SDL_GetWindowSize), not rounded:
// what the games' mouse / touch mapping used.
struct FitRectF {
    float x = 0, y = 0, w = 1, h = 1;
};
inline FitRectF fitRectF(float winW, float winH, float logicalW, float logicalH, ScreenFit mode = screenFit()) {
    FitRectF r;
    if (mode == ScreenFit::Stretch) {
        r.w = std::max(1e-4f, winW), r.h = std::max(1e-4f, winH);
        return r;
    }
    const float scale = std::max(1e-4f, std::min(winW / logicalW, winH / logicalH));
    r.w = logicalW * scale, r.h = logicalH * scale;
    r.x = (winW - r.w) * 0.5f, r.y = (winH - r.h) * 0.5f;
    return r;
}

// A window point (same units as winW / winH) to logical units.
inline void toLogical(float wx, float wy, float winW, float winH, float logicalW, float logicalH, float& lx, float& ly,
                      ScreenFit mode = screenFit()) {
    const FitRectF r = fitRectF(winW, winH, logicalW, logicalH, mode);
    lx = (wx - r.x) / r.w * logicalW;
    ly = (wy - r.y) / r.h * logicalH;
}

}  // namespace gd::core::render
