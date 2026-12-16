// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "data/xbox_bitmap.h"

#include <algorithm>

namespace gd::core::rb1 {

namespace {

void rgb565(uint16_t c, uint8_t out[3]) {
    const int r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
    out[0] = uint8_t(r << 3 | r >> 2);
    out[1] = uint8_t(g << 2 | g >> 4);
    out[2] = uint8_t(b << 3 | b >> 2);
}

// BC1 colour block -> 16 RGBA texels. `opaque` forces four-colour mode (BC3).
void colorBlock(const uint8_t* b, uint8_t px[16][4], bool opaque) {
    const uint16_t c0 = uint16_t(b[0] | b[1] << 8), c1 = uint16_t(b[2] | b[3] << 8);
    const uint32_t idx = uint32_t(b[4]) | uint32_t(b[5]) << 8 | uint32_t(b[6]) << 16 | uint32_t(b[7]) << 24;
    uint8_t pal[4][4];
    rgb565(c0, pal[0]);
    rgb565(c1, pal[1]);
    pal[0][3] = pal[1][3] = 255;
    const bool four = c0 > c1 || opaque;
    for (int k = 0; k < 3; ++k) {
        if (four) {
            pal[2][k] = uint8_t((2 * pal[0][k] + pal[1][k]) / 3);
            pal[3][k] = uint8_t((pal[0][k] + 2 * pal[1][k]) / 3);
        } else {
            pal[2][k] = uint8_t((pal[0][k] + pal[1][k]) / 2);
            pal[3][k] = 0;
        }
    }
    pal[2][3] = 255;
    pal[3][3] = four ? 255 : 0;
    for (int i = 0; i < 16; ++i)
        for (int k = 0; k < 4; ++k) px[i][k] = pal[(idx >> (2 * i)) & 3][k];
}

// BC3 alpha block -> 16 values.
void alphaBlock(const uint8_t* b, uint8_t out[16]) {
    const int a0 = b[0], a1 = b[1];
    uint64_t bits = 0;
    for (int i = 0; i < 6; ++i) bits |= uint64_t(b[2 + i]) << (8 * i);
    int pal[8] = {a0, a1};
    if (a0 > a1) {
        for (int i = 1; i < 7; ++i) pal[1 + i] = ((7 - i) * a0 + i * a1) / 7;
    } else {
        for (int i = 1; i < 5; ++i) pal[1 + i] = ((5 - i) * a0 + i * a1) / 5;
        pal[6] = 0;
        pal[7] = 255;
    }
    for (int i = 0; i < 16; ++i) out[i] = uint8_t(pal[(bits >> (3 * i)) & 7]);
}

}  // namespace

bool decodeXboxBitmap(const std::vector<uint8_t>& f, int& width, int& height, std::vector<uint8_t>& rgba) {
    constexpr size_t kHeader = 32;  // version 1+: 13 bytes + 19 zero bytes
    if (f.size() < kHeader || f[0] == 0) return false;
    const uint32_t encoding = uint32_t(f[2]) | uint32_t(f[3]) << 8 | uint32_t(f[4]) << 16 | uint32_t(f[5]) << 24;
    const int w = f[7] | f[8] << 8, h = f[9] | f[10] << 8;
    size_t blockBytes;
    if (encoding == 8) blockBytes = 8;         // DXT1
    else if (encoding == 24) blockBytes = 16;  // DXT5
    else return false;
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096) return false;
    const int bw = std::max(1, (w + 3) / 4), bh = std::max(1, (h + 3) / 4);
    const size_t need = size_t(bw) * size_t(bh) * blockBytes;
    if (f.size() < kHeader + need) return false;
    // The Xbox 360's 16-bit words -> the PC's BC byte order.
    std::vector<uint8_t> blocks(f.begin() + long(kHeader), f.begin() + long(kHeader + need));
    for (size_t i = 0; i + 1 < blocks.size(); i += 2) std::swap(blocks[i], blocks[i + 1]);
    rgba.assign(size_t(w) * size_t(h) * 4, 0);
    uint8_t px[16][4], a[16];
    for (int by = 0; by < bh; ++by)
        for (int bx = 0; bx < bw; ++bx) {
            const uint8_t* blk = blocks.data() + (size_t(by) * size_t(bw) + size_t(bx)) * blockBytes;
            if (blockBytes == 8) {
                colorBlock(blk, px, false);
            } else {
                alphaBlock(blk, a);
                colorBlock(blk + 8, px, true);
                for (int i = 0; i < 16; ++i) px[i][3] = a[i];
            }
            for (int i = 0; i < 16; ++i) {
                const int X = bx * 4 + (i & 3), Y = by * 4 + (i >> 2);
                if (X < w && Y < h)
                    for (int k = 0; k < 4; ++k) rgba[(size_t(Y) * size_t(w) + size_t(X)) * 4 + size_t(k)] = px[i][k];
            }
        }
    width = w, height = h;
    return true;
}

}  // namespace gd::core::rb1
