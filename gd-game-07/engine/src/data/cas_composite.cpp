// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "data/cas_composite.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>

#include <gd/core/image/decoder.h>

namespace cascomp {

bool toRgba(const gh3tex::Texture& t, std::vector<uint8_t>& out, std::string& error) {
    if (t.levels.empty() || t.width <= 0 || t.height <= 0) {
        error = "empty texture";
        return false;
    }
    const size_t n = size_t(t.width) * size_t(t.height) * 4;
    if (t.format == gfx::TexFormat::RGBA8) {
        if (t.levels[0].size() < n) {
            error = "short RGBA8 level";
            return false;
        }
        out.assign(t.levels[0].begin(), t.levels[0].begin() + std::ptrdiff_t(n));
        return true;
    }
    using gd::core::image::BlockFormat;
    BlockFormat bf;
    switch (t.format) {
    case gfx::TexFormat::BC1: bf = BlockFormat::BC1; break;
    case gfx::TexFormat::BC3: bf = BlockFormat::BC3; break;
    case gfx::TexFormat::BC5: bf = BlockFormat::BC5; break;
    default: error = "unsupported format " + t.sourceFormat; return false;
    }
    static thread_local std::unique_ptr<gd::core::image::Decoder> dec = gd::core::image::createDecoder("bcdec", &error);
    if (!dec) return false;
    gd::core::image::Image img;
    if (!dec->decodeBlocks(bf, t.width, t.height, t.levels[0].data(), t.levels[0].size(), img, error)) return false;
    out = std::move(img.pixels);
    return out.size() >= n;
}

namespace {

struct Rgba {
    int w = 0, h = 0;
    std::vector<uint8_t> px;
    // Bilinear, texel centres at (i + 0.5) / w; clamped at the edges.
    void sample(float u, float v, float o[4]) const {
        const float x = u * float(w) - 0.5f, y = v * float(h) - 0.5f;
        const float fx = std::floor(x), fy = std::floor(y);
        const float ax = x - fx, ay = y - fy;
        const int x0 = std::clamp(int(fx), 0, w - 1), x1 = std::clamp(int(fx) + 1, 0, w - 1);
        const int y0 = std::clamp(int(fy), 0, h - 1), y1 = std::clamp(int(fy) + 1, 0, h - 1);
        const uint8_t *p00 = &px[(size_t(y0) * size_t(w) + size_t(x0)) * 4], *p10 = &px[(size_t(y0) * size_t(w) + size_t(x1)) * 4];
        const uint8_t *p01 = &px[(size_t(y1) * size_t(w) + size_t(x0)) * 4], *p11 = &px[(size_t(y1) * size_t(w) + size_t(x1)) * 4];
        for (int k = 0; k < 4; ++k)
            o[k] = ((float(p00[k]) * (1 - ax) + float(p10[k]) * ax) * (1 - ay) + (float(p01[k]) * (1 - ax) + float(p11[k]) * ax) * ay) / 255.0f;
    }
};

}  // namespace

bool composite(const gh3tex::Texture& base, const std::vector<Layer>& layers, gh3tex::Texture& out, std::string& error) {
    const int W = base.width, H = base.height;
    std::vector<float> dst(size_t(W) * size_t(H) * 4, 0.0f);  // straight RGBA, starts transparent
    std::map<const gh3tex::Texture*, Rgba> decoded;
    for (const Layer& L : layers) {
        if (!L.tex) continue;
        auto it = decoded.find(L.tex);
        if (it == decoded.end()) {
            Rgba r;
            r.w = L.tex->width, r.h = L.tex->height;
            if (!toRgba(*L.tex, r.px, error)) return false;
            it = decoded.emplace(L.tex, std::move(r)).first;
        }
        const Rgba& src = it->second;
        if (const char* dir = std::getenv("GD07_CAP_DUMP")) {  // development aid: each layer's image as PNG
            static int n = 0;
            gd::core::image::Image im;
            im.width = src.w, im.height = src.h, im.pixels = src.px;
            std::vector<uint8_t> png;
            std::string e;
            if (auto enc = gd::core::image::createDecoder("stb"); enc && enc->encode(im, gd::core::image::FileFormat::PNG, png, e)) {
                char path[512];
                std::snprintf(path, sizeof path, "%s/layer%03d_f%d_c%02x%02x%02x%02x.png", dir, n++, L.flags, L.r, L.g, L.b, L.a);
                if (FILE* f = std::fopen(path, "wb")) std::fwrite(png.data(), 1, png.size(), f), std::fclose(f);
            }
        }
        const float cr = float(L.r) / 255.0f, cg = float(L.g) / 255.0f, cb = float(L.b) / 255.0f, ca = float(L.a) / 255.0f;
        const float cs = std::cos(L.rot), sn = std::sin(L.rot);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                float u = (float(x) + 0.5f) / float(W), v = (float(y) + 0.5f) / float(H);
                if (L.transform) {
                    // The layer's quad: centred at 0.5 + trans, rotated, skewed,
                    // scaled [I: spec 13 gives the units, not the order or signs].
                    const float px = u - 0.5f - L.xTrans, py = v - 0.5f - L.yTrans;
                    float qx = cs * px + sn * py, qy = -sn * px + cs * py;
                    qx -= L.xSkew * qy, qy -= L.ySkew * qx;
                    u = qx * L.xScale + 0.5f, v = qy * L.yScale + 0.5f;
                    if (u < 0 || u > 1 || v < 0 || v > 1) continue;
                }
                if (L.flags & 8) u = 1 - u;
                if (L.flags & 16) v = 1 - v;
                float t[4];
                src.sample(u, v, t);
                float sr, sg, sb;
                // Flag 4 (spec 12: "constant colour, texture alpha") painted the
        // female makeup layers (no colour: 250 grey) white, where the
        // original shows the image's own brown / purple: those layers carry
        // their colour in RGB. So flag 4 also multiplies by the texture's
        // RGB [I: matches the capture, not the spec's shader name];
        // GD07_CAP_FLAG4_SPEC=1 draws the spec's reading.
        static const bool flag4Spec = std::getenv("GD07_CAP_FLAG4_SPEC") != nullptr;
        if ((L.flags & 4) && flag4Spec) sr = cr, sg = cg, sb = cb;
                else sr = cr * t[0], sg = cg * t[1], sb = cb * t[2];  // constant colour x texture
                const float sa = t[3] * ca;
                if (sa <= 0) continue;
                // Plain alpha-over (straight alpha). Flag bits 1-2 (a layer
                // mode, likely the blend) are not known: all draw this way [I].
                float* d = &dst[(size_t(y) * size_t(W) + size_t(x)) * 4];
                const float oa = sa + d[3] * (1 - sa);
                const float kd = d[3] * (1 - sa) / oa, ks = sa / oa;
                d[0] = sr * ks + d[0] * kd, d[1] = sg * ks + d[1] * kd, d[2] = sb * ks + d[2] * kd, d[3] = oa;
            }
    }
    out = gh3tex::Texture{};
    out.key = base.key, out.width = W, out.height = H, out.format = gfx::TexFormat::RGBA8, out.sourceFormat = "8_8_8_8";
    out.usage = base.usage;
    Bytes lv(size_t(W) * size_t(H) * 4);
    for (size_t i = 0; i < lv.size(); ++i) lv[i] = uint8_t(std::clamp(dst[i], 0.0f, 1.0f) * 255.0f + 0.5f);
    out.levels.push_back(std::move(lv));
    int w = W, h = H;
    while (w > 1 || h > 1) {  // box-filtered mips
        const int nw = std::max(1, w / 2), nh = std::max(1, h / 2);
        const Bytes& p = out.levels.back();
        Bytes q(size_t(nw) * size_t(nh) * 4);
        for (int y = 0; y < nh; ++y)
            for (int x = 0; x < nw; ++x)
                for (int k = 0; k < 4; ++k) {
                    int s = 0;
                    for (int dy = 0; dy < 2; ++dy)
                        for (int dx = 0; dx < 2; ++dx)
                            s += p[(size_t(std::min(y * 2 + dy, h - 1)) * size_t(w) + size_t(std::min(x * 2 + dx, w - 1))) * 4 + size_t(k)];
                    q[(size_t(y) * size_t(nw) + size_t(x)) * 4 + size_t(k)] = uint8_t((s + 2) / 4);
                }
        out.levels.push_back(std::move(q));
        w = nw, h = nh;
    }
    out.mips = int(out.levels.size());
    return true;
}

}  // namespace cascomp
