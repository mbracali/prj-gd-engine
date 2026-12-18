// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// A generated album sleeve for songs without original art (most of them):
// deterministic from SongInfo::key: a muted record-sleeve palette, one of five
// layouts (stripes, vinyl, big initial, diagonal split, Swiss blocks), the
// title in fonts().bold caps and the artist in fonts().body, fitted to the size.
// Reads well from ~100 to ~500 canvas units.
#include "render/gfx.h"
#include "songs/library.h"

namespace gd00 {

// The whole sleeve, clipped to its square (x, y, size), at `alpha`.
void drawSleeve(Gfx& g, const SongInfo& s, float x, float y, float size, float alpha);

// The same in two passes, for walls of many sleeves: all shapes first (one
// batch on the white texture), then all text (one batch on the font atlas).
// Neither pass draws outside the square, so no clip is needed. `tint`
// multiplies every colour (rgb: brightness / grade, a: alpha).
void drawSleeveShapes(Gfx& g, const SongInfo& s, float x, float y, float size, Color tint);
void drawSleeveText(Gfx& g, const SongInfo& s, float x, float y, float size, Color tint);

}  // namespace gd00
