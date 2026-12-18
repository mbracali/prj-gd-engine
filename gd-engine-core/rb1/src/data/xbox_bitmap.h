// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// A loose Xbox 360 bitmap (.png_xbox / .bmp_xbox: a song's album art,
// songs/<x>/gen/<x>_keep.png_xbox) decoded to RGBA8. The format and the
// decoder are gd-game-05's (scene/bitmap.*, docs/formats.md): a little-endian
// header (u8 version, u8 bpp, u32 encoding, u8 extra mips, u16 width, u16
// height, u16 bytes per line, 19 zero bytes), then the largest level's DXT1
// (encoding 8) or DXT5 (24) blocks in the Xbox 360's 16-bit word order.
#include <cstdint>
#include <vector>

namespace gd::core::rb1 {

// The largest level as RGBA8 (straight alpha, top-down). False for anything
// else than DXT1 / DXT5 or a short file.
bool decodeXboxBitmap(const std::vector<uint8_t>& file, int& width, int& height, std::vector<uint8_t>& rgba);

}  // namespace gd::core::rb1
