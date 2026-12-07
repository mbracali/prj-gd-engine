// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "render/hud2d.h"

class Canvas;
class Globals;
class VocalPlayer;
struct Chart;

// GHWT's scrolling vocal highway (wave 12): a band across the top of the
// screen where the notes scroll from right to left to the now line, each a
// bar at its pitch's height, talkies in vocal_spoken_color, slides as lines
// between their neighbours; the singer's pitch is the arrow at the now line;
// the lyrics run under it (the sung word highlighted); the phrase's rating
// flashes when it ends. Its look is the scripts' data [C data
// vocal_highway_normal / _starpower / _death, vocal_gem_colors,
// vocal_spoken_color, vocal_sung_note_height, vocal_scrolling_highway_timespan,
// vocal_scrolling_lyric_rgba / _word_highlight / _after, vocal_lyric_font,
// vocal_phrase_qualities rgba]; its placement, the arrow and the comet fx
// are [I] until compared with the original in Xenia.
class VocalHighway {
public:
    void init(const Globals& g);
    void setText(Hud2D::TextFn text, Hud2D::WidthFn width) { text_ = std::move(text), width_ = std::move(width); }
    void draw(Canvas& c, const Chart& chart, const VocalPlayer& v, double now) const;

private:
    std::array<uint8_t, 4> normal_{0, 0, 0, 255}, sp_{0, 64, 64, 255}, death_{96, 0, 0, 255};
    std::array<uint8_t, 4> gem_{64, 255, 255, 255}, spoken_{100, 192, 255, 255};
    std::array<uint8_t, 4> lyric_{200, 200, 200, 255}, lyricNow_{240, 60, 240, 255}, lyricAfter_{64, 64, 64, 255};
    float noteH_ = 15, spanMs_ = 3000;
    uint32_t font_ = 0;
    Hud2D::TextFn text_;
    Hud2D::WidthFn width_;
};
