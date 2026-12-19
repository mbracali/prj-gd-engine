// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <string>
#include <vector>

// Text with accents for the online screens (docs/online.md). The canvas font
// is SDL's 8x8 debug font, which holds ASCII only: an accented letter is its
// plain letter plus a few pixels drawn above (or, for the cedilla, below) it.
// This part only works out the layout; online_lobby.cpp draws it.
// Added by the online face-off mod; not part of the original project.
namespace lobbytext {

// One font pixel of an accent, in font pixels from the string's top-left
// corner (x grows with the glyph columns, y is negative above the letters).
struct Pixel {
    int x, y;
};

struct Layout {
    std::string ascii;         // one plain character per glyph, for the canvas font
    std::vector<Pixel> marks;  // the accents
    int glyphs = 0;            // the width in glyphs (8 font pixels each)
};

// `text` may be UTF-8 or Latin-1 / Windows-1252 (the game's own song names
// are single bytes). Letters this font cannot show become their plain letter,
// anything else '?'.
Layout layout(const std::string& text);

}  // namespace lobbytext
