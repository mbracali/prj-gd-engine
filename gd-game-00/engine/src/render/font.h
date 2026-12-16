// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// SDF fonts (stb_truetype) in one shared R8 atlas. Glyphs are baked on
// demand: a glyph first met while drawing is queued and appears on the next
// frame (the App calls Fonts::upload() before the frame's layers).
//
//   fonts().title  Russo One       big headings, logo-like
//   fonts().bold   Barlow Condensed ExtraBold   menu entries, buttons
//   fonts().body   Barlow Condensed SemiBold    small text, widgets
//   fonts().icons  Material Icons  icon("play_arrow") -> the glyph string
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/math.h"
#include "render/gfx.h"

namespace gd00 {

enum Align : uint8_t {
    kLeft = 0, kCenter = 1, kRight = 2,       // horizontal
    kTop = 0, kMiddle = 4, kBaseline = 8,     // vertical (kTop: y is the top of the line box)
};

struct TextStyle {
    float size = 32;           // canvas units (cap height ~0.7 x size)
    Color color = {1, 1, 1, 1};
    uint8_t align = kLeft | kTop;
    float tracking = 0;        // extra advance per glyph, in em
    float glow = 0;            // > 0: draw a soft glow of this width (0..0.5) instead of the fill
};

class Atlas;

class Font {
public:
    bool load(Atlas* atlas, const std::string& path, std::string& error);
    // Draws UTF-8 text; returns its width in canvas units.
    float draw(Gfx& g, const std::string& utf8, float x, float y, const TextStyle& st);
    float measure(const std::string& utf8, float size, float tracking = 0);
    float ascent(float size) const { return ascent_ * size; }
    float descent(float size) const { return descent_ * size; }
    float lineHeight(float size) const { return (ascent_ - descent_ + lineGap_) * size; }
    float capHeight(float size) const { return capHeight_ * size; }

private:
    friend class Atlas;
    friend struct Fonts;
    struct Glyph {
        bool baked = false, empty = false;
        float advance = 0;       // em
        float x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // quad offsets in em from the pen (y down)
        float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
    };
    Glyph* glyph(uint32_t cp);
    float kern(uint32_t a, uint32_t b) const;

    Atlas* atlas_ = nullptr;
    std::vector<uint8_t> data_;
    void* info_ = nullptr;  // stbtt_fontinfo
    float scaleEm_ = 0;     // stbtt scale for 1 em = 1 unit
    float ascent_ = 0, descent_ = 0, lineGap_ = 0, capHeight_ = 0.7f;
    std::unordered_map<uint32_t, Glyph> glyphs_;
    std::vector<uint32_t> pending_;

public:
    Font() = default;
    Font(const Font&) = delete;
    Font& operator=(const Font&) = delete;
    ~Font();
};

// The shared SDF atlas.
class Atlas {
public:
    static constexpr int kSize = 2048;
    static constexpr int kBakePx = 56;   // glyph em size in the atlas
    static constexpr int kPad = 8;       // SDF range in atlas pixels
    bool init(Gfx& g);
    void shutdown(Gfx& g);
    // Bakes the queued glyphs of `fonts` and uploads the dirty rows.
    void upload(Gfx& g, Font* const* fonts, int count);
    const Image& image() const { return image_; }

private:
    friend class Font;
    bool place(int w, int h, int& x, int& y);
    Image image_;
    std::vector<uint8_t> pixels_;
    int shelfX_ = 0, shelfY_ = 0, shelfH_ = 0;
    int dirtyY0_ = kSize, dirtyY1_ = 0;
};

struct Fonts {
    Atlas atlas;
    Font title, bold, body, icons;
    bool load(Gfx& g, const std::string& resDir, std::string& error);
    void upload(Gfx& g);
    void shutdown(Gfx& g);
    // A Material Icons glyph by its name ("play_arrow"), as a UTF-8 string
    // for icons.draw(); empty when unknown.
    std::string icon(const std::string& name) const;

private:
    std::unordered_map<std::string, uint32_t> iconCodepoints_;
};

Fonts& fonts();

}  // namespace gd00
