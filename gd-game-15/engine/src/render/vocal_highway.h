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

// GHWT's scrolling vocal highway (wave 12): a translucent band across the
// screen where the notes scroll from right to left to the now bar, each a
// tube at its pitch's height (joined to the next note of its phrase), talkies
// in vocal_spoken_color, slides as slanted tubes; phrase starts carry a grey
// marker; the singer's pitch is the fireball at the now bar; the lyrics sit
// under the band, each word at its note's x (the words sung highlighted).
// Its layout is the vocals_highway desc (uidesc_vocals_highway: the bg 1280 x
// 104 at y 34 in black at alpha 0.3, the outlines at y 27 / 129, the note
// scale at (1, 48) 75 high, the now bar at x 288 + 121, the lyrics container
// at y 153), placed by vocals_create_highway at (0, 430) when one player is
// on screen and at (0, 0) otherwise (a band: the top of the screen) [C data,
// script]; its colours the scripts' data [C data vocal_highway_normal /
// _starpower / _death, vocal_gem_colors, vocal_spoken_color,
// vocal_scrolling_highway_timespan, vocal_scrolling_lyric_rgba /
// _word_highlight / _after, vocal_lyric_font / _scale, vocals_scrolling_fade_*,
// vocal_fireball_color, vocal_phrase_qualities rgba, vocals_create_phrase_marker].
// Measured against the original in Xenia (docs/FINDINGS.md "Wave 12 look"):
// the pitch scale, the now bar's x, the tube and lyric strip looks; the
// phrase rating's place is [I].
class VocalHighway {
public:
    void init(const Globals& g);
    void setText(Hud2D::TextFn text, Hud2D::WidthFn width) { text_ = std::move(text), width_ = std::move(width); }
    void draw(Canvas& c, const Chart& chart, const VocalPlayer& v, double now) const;
    // The highway's y: 430 with one player on screen, else 0 (vocals_create_highway's
    // Pos by GameMode_GetNumPlayers, read from current_num_players) [C script].
    float top() const;

private:
    const Globals* g_ = nullptr;
    std::array<uint8_t, 4> normal_{0, 0, 0, 255}, sp_{0, 64, 64, 255}, death_{96, 0, 0, 255};
    std::array<uint8_t, 4> gem_{64, 255, 255, 255}, spoken_{100, 192, 255, 255}, fireball_{255, 128, 0, 255};
    std::array<uint8_t, 4> lyric_{200, 200, 200, 255}, lyricNow_{240, 60, 240, 255}, lyricAfter_{64, 64, 64, 255};
    float spanMs_ = 3000, fadeStart_ = 150, fadeEnd_ = 400, fadeAlpha_ = 0;
    float fontSx_ = 0.55f, fontSy_ = 0.75f;
    uint32_t font_ = 0;
    Hud2D::TextFn text_;
    Hud2D::WidthFn width_;
};
