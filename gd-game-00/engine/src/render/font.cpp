// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/font.h"

#include <SDL3/SDL.h>

#include <cstring>
#include <fstream>
#include <sstream>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"

namespace gd00 {

namespace {

// Decodes one UTF-8 code point; advances i. Invalid bytes become U+FFFD.
uint32_t nextCodepoint(const std::string& s, size_t& i) {
    unsigned char c = (unsigned char)s[i++];
    if (c < 0x80) return c;
    int n = (c >= 0xF0) ? 3 : (c >= 0xE0) ? 2 : (c >= 0xC0) ? 1 : -1;
    if (n < 0) return 0xFFFD;
    uint32_t cp = c & (0x3F >> n);
    for (int k = 0; k < n; ++k) {
        if (i >= s.size()) return 0xFFFD;
        cp = (cp << 6) | ((unsigned char)s[i++] & 0x3F);
    }
    return cp;
}

void appendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out += char(cp);
    } else if (cp < 0x800) {
        out += char(0xC0 | (cp >> 6)), out += char(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += char(0xE0 | (cp >> 12)), out += char(0x80 | ((cp >> 6) & 0x3F)), out += char(0x80 | (cp & 0x3F));
    } else {
        out += char(0xF0 | (cp >> 18)), out += char(0x80 | ((cp >> 12) & 0x3F));
        out += char(0x80 | ((cp >> 6) & 0x3F)), out += char(0x80 | (cp & 0x3F));
    }
}

bool readFile(const std::string& path, std::vector<uint8_t>& out) {
    size_t size = 0;
    void* d = SDL_LoadFile(path.c_str(), &size);
    if (!d) return false;
    out.assign((uint8_t*)d, (uint8_t*)d + size);
    SDL_free(d);
    return true;
}

}  // namespace

Fonts& fonts() {
    static Fonts f;
    return f;
}

// ---------------------------------------------------------------- Font

Font::~Font() { delete (stbtt_fontinfo*)info_; }

bool Font::load(Atlas* atlas, const std::string& path, std::string& error) {
    // A fresh start: the launcher may run The Jam! again in the same process,
    // with a new atlas; glyphs baked into the old one are gone.
    delete (stbtt_fontinfo*)info_;
    info_ = nullptr;
    glyphs_.clear();
    pending_.clear();
    atlas_ = atlas;
    if (!readFile(path, data_)) {
        error = "cannot read font " + path;
        return false;
    }
    auto* info = new stbtt_fontinfo;
    if (!stbtt_InitFont(info, data_.data(), stbtt_GetFontOffsetForIndex(data_.data(), 0))) {
        delete info;
        error = "bad font " + path;
        return false;
    }
    info_ = info;
    int asc, desc, gap;
    stbtt_GetFontVMetrics(info, &asc, &desc, &gap);
    // 1 em = ascent - descent (what stbtt_ScaleForPixelHeight uses).
    scaleEm_ = 1.f / float(asc - desc);
    ascent_ = asc * scaleEm_, descent_ = desc * scaleEm_, lineGap_ = gap * scaleEm_;
    int x0, y0, x1, y1;
    if (stbtt_GetCodepointBox(info, 'H', &x0, &y0, &x1, &y1)) capHeight_ = y1 * scaleEm_;
    return true;
}

Font::Glyph* Font::glyph(uint32_t cp) {
    auto it = glyphs_.find(cp);
    if (it != glyphs_.end()) return it->second.baked ? &it->second : nullptr;
    glyphs_[cp] = Glyph{};
    pending_.push_back(cp);
    return nullptr;
}

float Font::kern(uint32_t a, uint32_t b) const {
    if (!info_) return 0;
    return stbtt_GetCodepointKernAdvance((stbtt_fontinfo*)info_, int(a), int(b)) * scaleEm_;
}

float Font::measure(const std::string& s, float size, float tracking) {
    float w = 0;
    uint32_t prev = 0;
    for (size_t i = 0; i < s.size();) {
        uint32_t cp = nextCodepoint(s, i);
        Glyph* gl = glyph(cp);
        float adv;
        if (gl) {
            adv = gl->advance;
        } else {  // not baked yet: measure from the font directly
            int a, lsb;
            stbtt_GetCodepointHMetrics((stbtt_fontinfo*)info_, int(cp), &a, &lsb);
            adv = a * scaleEm_;
        }
        if (prev) w += kern(prev, cp) * size;
        w += (adv + tracking) * size;
        prev = cp;
    }
    if (!s.empty()) w -= tracking * size;
    return w;
}

float Font::draw(Gfx& g, const std::string& s, float x, float y, const TextStyle& st) {
    if (!info_ || s.empty()) return 0;
    float w = measure(s, st.size, st.tracking);
    uint8_t h = st.align & 3, v = st.align & 12;
    if (h == kCenter) x -= w * 0.5f;
    else if (h == kRight) x -= w;
    float base;
    if (v == kMiddle) base = y + capHeight(st.size) * 0.5f;
    else if (v == kBaseline) base = y;
    else base = y + ascent(st.size);
    uint32_t col = Gfx::pack(st.color);
    float pen = x;
    uint32_t prev = 0;
    // SDF spread of the atlas in em: the glyph quads include the padding.
    for (size_t i = 0; i < s.size();) {
        uint32_t cp = nextCodepoint(s, i);
        if (prev) pen += kern(prev, cp) * st.size;
        Glyph* gl = glyph(cp);
        if (gl) {
            if (!gl->empty) {
                float qx0 = pen + gl->x0 * st.size, qx1 = pen + gl->x1 * st.size;
                float qy0 = base + gl->y0 * st.size, qy1 = base + gl->y1 * st.size;
                float p0[4] = {3, 0, st.glow, 0}, p1[4] = {0, 0, 0, 0};
                Gfx::Vertex q[4] = {
                    {qx0, qy0, 0, gl->u0, gl->v0, col, {p0[0], p0[1], p0[2], p0[3]}, {p1[0], p1[1], p1[2], p1[3]}},
                    {qx1, qy0, 0, gl->u1, gl->v0, col, {p0[0], p0[1], p0[2], p0[3]}, {p1[0], p1[1], p1[2], p1[3]}},
                    {qx1, qy1, 0, gl->u1, gl->v1, col, {p0[0], p0[1], p0[2], p0[3]}, {p1[0], p1[1], p1[2], p1[3]}},
                    {qx0, qy1, 0, gl->u0, gl->v1, col, {p0[0], p0[1], p0[2], p0[3]}, {p1[0], p1[1], p1[2], p1[3]}},
                };
                g.quad(atlas_->image().tex, q);
            }
            pen += (gl->advance + st.tracking) * st.size;
        } else {
            int a, lsb;
            stbtt_GetCodepointHMetrics((stbtt_fontinfo*)info_, int(cp), &a, &lsb);
            pen += (a * scaleEm_ + st.tracking) * st.size;
        }
        prev = cp;
    }
    return w;
}

// ---------------------------------------------------------------- Atlas

bool Atlas::init(Gfx& g) {
    pixels_.assign(size_t(kSize) * kSize, 0);
    image_ = g.createImageR8(kSize, kSize, pixels_.data());
    shelfX_ = shelfY_ = shelfH_ = 0;
    return image_.valid();
}

void Atlas::shutdown(Gfx& g) { g.destroyImage(image_); }

bool Atlas::place(int w, int h, int& x, int& y) {
    if (shelfX_ + w + 1 > kSize) {
        shelfY_ += shelfH_ + 1;
        shelfX_ = 0, shelfH_ = 0;
    }
    if (shelfY_ + h + 1 > kSize) return false;
    x = shelfX_, y = shelfY_;
    shelfX_ += w + 1;
    shelfH_ = std::max(shelfH_, h);
    return true;
}

void Atlas::upload(Gfx& g, Font* const* fonts, int count) {
    for (int f = 0; f < count; ++f) {
        Font& font = *fonts[f];
        if (font.pending_.empty() || !font.info_) continue;
        auto* info = (stbtt_fontinfo*)font.info_;
        float scale = font.scaleEm_ * kBakePx;
        for (uint32_t cp : font.pending_) {
            Font::Glyph& gl = font.glyphs_[cp];
            int adv, lsb;
            stbtt_GetCodepointHMetrics(info, int(cp), &adv, &lsb);
            gl.advance = adv * font.scaleEm_;
            gl.baked = true;
            int w = 0, h = 0, xo = 0, yo = 0;
            unsigned char* sdf = stbtt_GetCodepointSDF(info, scale, int(cp), kPad, 128, 128.f / kPad, &w, &h, &xo, &yo);
            if (!sdf || w <= 0 || h <= 0) {
                gl.empty = true;
                if (sdf) stbtt_FreeSDF(sdf, nullptr);
                continue;
            }
            int ax, ay;
            if (!place(w, h, ax, ay)) {
                SDL_Log("gd00: font atlas full (glyph U+%04X dropped)", cp);
                gl.empty = true;
                stbtt_FreeSDF(sdf, nullptr);
                continue;
            }
            for (int r = 0; r < h; ++r) std::memcpy(&pixels_[size_t(ay + r) * kSize + ax], sdf + size_t(r) * w, size_t(w));
            stbtt_FreeSDF(sdf, nullptr);
            dirtyY0_ = std::min(dirtyY0_, ay);
            dirtyY1_ = std::max(dirtyY1_, ay + h);
            float inv = 1.f / kBakePx;
            gl.x0 = xo * inv, gl.y0 = yo * inv;
            gl.x1 = (xo + w) * inv, gl.y1 = (yo + h) * inv;
            gl.u0 = float(ax) / kSize, gl.v0 = float(ay) / kSize;
            gl.u1 = float(ax + w) / kSize, gl.v1 = float(ay + h) / kSize;
        }
        font.pending_.clear();
    }
    if (dirtyY1_ > dirtyY0_) {
        g.updateImageR8(image_, 0, dirtyY0_, kSize, dirtyY1_ - dirtyY0_, &pixels_[size_t(dirtyY0_) * kSize]);
        dirtyY0_ = kSize, dirtyY1_ = 0;
    }
}

// ---------------------------------------------------------------- Fonts

bool Fonts::load(Gfx& g, const std::string& res, std::string& error) {
    if (!atlas.init(g)) {
        error = "font atlas";
        return false;
    }
    const std::string dir = res + "/fonts/";
    if (!title.load(&atlas, dir + "RussoOne-Regular.ttf", error)) return false;
    if (!bold.load(&atlas, dir + "BarlowCondensed-ExtraBold.ttf", error)) return false;
    if (!body.load(&atlas, dir + "BarlowCondensed-SemiBold.ttf", error)) return false;
    if (!icons.load(&atlas, dir + "MaterialIcons-Regular.ttf", error)) return false;
    std::vector<uint8_t> cps;
    if (readFile(dir + "MaterialIcons-Regular.codepoints", cps)) {
        std::istringstream in(std::string(cps.begin(), cps.end()));
        std::string name, hex;
        while (in >> name >> hex) iconCodepoints_[name] = uint32_t(std::strtoul(hex.c_str(), nullptr, 16));
    }
    // Warm the atlas with printable ASCII so the first frames have text.
    std::string ascii;
    for (char c = 32; c < 127; ++c) ascii += c;
    for (Font* f : {&title, &bold, &body}) f->measure(ascii, 1);
    for (Font* f : {&title, &bold, &body})
        for (size_t i = 0; i < ascii.size();) f->glyph(nextCodepoint(ascii, i));
    upload(g);
    return true;
}

void Fonts::upload(Gfx& g) {
    Font* all[] = {&title, &bold, &body, &icons};
    atlas.upload(g, all, 4);
}

void Fonts::shutdown(Gfx& g) { atlas.shutdown(g); }

std::string Fonts::icon(const std::string& name) const {
    auto it = iconCodepoints_.find(name);
    if (it == iconCodepoints_.end()) return {};
    std::string s;
    appendUtf8(s, it->second);
    return s;
}

}  // namespace gd00
