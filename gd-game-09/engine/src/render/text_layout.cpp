// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/text_layout.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cctype>
#include <cstring>
#include <set>

#include "render/scene_gpu.h"
#include "scene/milo.h"

namespace gfx {

// ---- Font -------------------------------------------------------------------

namespace {
// Card C6: the Beatles' Font 17 monospace_numbers_shadow (the HUD score)
// sets this flag, and the original lays its characters at a fixed pitch,
// but 17-18 px at 1280 x 720 where a whole cell drew 23-24 [xref
// 21_autoplay_hellogoodbye_3: "3, 821" starts at 1116 1135 1152 1169 1186,
// the comma one pitch too]: the pitch is the '0' glyph's advance (0.768
// cell: 17.9 px) [I: tabular figures as the zero's width]. Other revs keep
// a cell. GD09_FONTMONO_LEGACY=1: a cell on rev 17 too.
float fixedPitch(const scene::Font& flagged, const scene::Font& owner) {
    static const bool legacy = SDL_getenv("GD09_FONTMONO_LEGACY") != nullptr;
    if (legacy || flagged.version != 17) return 1.0f;
    const float a = owner.glyphs['0'].advance;
    return a > 0.05f && a <= 1.5f ? a : 1.0f;
}
}  // namespace

FontMetrics::FontMetrics(const scene::Font& font) : font_(font), owner_(&font) {
    // texture_owner chain (RndFont +0x34 ObjOwnerPtr; 0x821D2E40 walks it
    // to the font that owns itself).
    for (int depth = 0; depth < 8; ++depth) {
        const std::string& o = owner_->textureOwner;
        if (o.empty() || o == owner_->name || !owner_->dir) break;
        const scene::Font* next = owner_->dir->resolve<scene::Font>(o);
        if (!next || next == owner_) break;
        owner_ = next;
    }
    if (SDL_getenv("GD09_FONTLOG")) {  // development aid (C14): each font's metrics, once
        static std::set<const scene::Font*> seen;
        if (seen.insert(owner_).second) {
            const auto& g = owner_->glyphs[size_t('o')];
            SDL_Log("FONTLOG %s (owner %s): cell %.1f x %.1f, deprecated size %.2f, spacing %.3f, tex %u x %u, cell uv %.4f %.4f, mono %d, 'o' width %.3f advance %.3f", font.name.c_str(),
                    owner_->name.c_str(), double(owner_->cellSize[0]), double(owner_->cellSize[1]), double(owner_->deprecatedSize), double(owner_->spacing), owner_->texWidth,
                    owner_->texHeight, double(owner_->cellUv[0]), double(owner_->cellUv[1]), int(owner_->monospace), double(g.width), double(g.advance));
        }
    }
}

float FontMetrics::lineHeight(float size) const {
    const auto& c = owner_->cellSize;
    return c[0] > 0 ? size * c[1] / c[0] : size;
}

float FontMetrics::kerning() const { return owner_->spacing; }

float FontMetrics::kern(unsigned char prev, unsigned char c, float kerning) const {
    if (prev == 0 || c == 0 || owner_->monospace) return 0;
    float k = kerning;
    // The table's key is the first char as a byte, OR the second as a
    // signed char shifted up 8 (sign-extended): pairs ending in an accented
    // letter are stored as 0xffff..xx (fakir_regular.font: ffffe446 is
    // 'F' + 0xE4) [C data] (GD09-051).
    const uint32_t key = uint32_t(prev) | (uint32_t(int32_t(int8_t(c))) << 8);
    for (const auto& [pair, amount] : owner_->kerning)
        if (pair == key) {
            k += amount;
            break;
        }
    return k;
}

float FontMetrics::advance(unsigned char c) const { return font_.monospace ? fixedPitch(font_, *owner_) : owner_->glyphs[c].advance; }

void FontMetrics::uv(unsigned char c, float& u0, float& v0, float& u1, float& v1) const {
    const scene::Font::Glyph& g = owner_->glyphs[c];
    u0 = g.x, v0 = g.y;
    u1 = g.x + owner_->cellUv[0] * g.width;
    v1 = g.y + owner_->cellUv[1];
}

// ---- Layout -----------------------------------------------------------------

std::string applyCaps(const std::string& s, uint32_t capsMode) {
    std::string r = s;
    for (char& ch : r) {
        const int c = static_cast<signed char>(ch);
        if (capsMode == 2 && ((c > '`' && c < '{') || (c > -0x21 && c < -2))) ch = char(c - 0x20);
        else if (capsMode == 1 && ((c > '@' && c < '[') || (c > -0x41 && c < -0x22))) ch = char(c + 0x20);
    }
    return r;
}

namespace {

// The style state a line starts with and markup changes (size, italics,
// colour; 0x18 bytes from Text +0x11C).
struct RunStyle {
    float size = 1, italics = 0;
    std::array<float, 4> color{1, 1, 1, 1};
    // C12 (r7 5.2): <pre> and <nobreak> turn line breaking off while open.
    bool pre = false, nobreak = false;
};

// A markup tag at text[p] ('<'), as 0x821CF108: <sup> / </sup> (size x 0.7
// [I: GH1's factor; GH2's constant was not read]), <it> / </it> (italics
// 0.1 / 0 [I]), <color r g b a> (0..255) / </color>. Returns the position
// after the tag.
size_t parseTag(const std::string& text, size_t p, RunStyle& s, const TextStyle& base) {
    size_t q = p + 1;
    const bool open = q < text.size() && text[q] != '/';
    if (!open) ++q;
    // Case-insensitive: an all-caps label upper-cases its tags too (RB's
    // "DOLBY<SUP>(R)</SUP> DIGITAL" in the audio options).
    auto starts = [&](const char* w) {
        const size_t n = std::strlen(w);
        if (q + n > text.size()) return false;
        for (size_t k = 0; k < n; ++k)
            if (std::tolower(static_cast<unsigned char>(text[q + k])) != w[k]) return false;
        return true;
    };
    if (starts("sup")) {
        // C29 (GAP-048): RB2's superscript is 0.4 of the size, measured on the
        // audio options' DOLBY<sup>(R)</sup>: the (R) 14 x 14 px, top y 236,
        // DIGITAL from x 655 (0.7: 23 x 23, top 240, DIGITAL at 664; 0.4: 13,
        // top 236, 655) [I]. GD09_SUP_LEGACY=1: 0.7.
        // Audit 3 rules 5 §4.3: config/band.dta text_superscript_scale 0.42
        // [C data]. GD09_SUP42_LEGACY=1: 0.4.
        // C12 (r7 5.2): The Beatles' markup parser scales <sup> by 0.7 [C];
        // GD09_SUP07_LEGACY=1: rnd.dta's text_superscript_scale 0.42.
        static const float kSup = SDL_getenv("GD09_SUP07_LEGACY") ? (SDL_getenv("GD09_SUP_LEGACY") ? 0.7f : SDL_getenv("GD09_SUP42_LEGACY") ? 0.4f : 0.42f) : 0.7f;
        s.size = open ? base.size * kSup : base.size;
        q += 3;
    } else if (starts("it")) {
        s.italics = open ? 0.1f : 0.0f;
    } else if (starts("pre")) {
        s.pre = open;
    } else if (starts("nobreak")) {
        s.nobreak = open;
    } else if (starts("color")) {
        q += 5;
        if (open) {
            ++q;
            int r = 0, g = 0, b = 0, a = int(s.color[3] * 255);
            std::sscanf(text.c_str() + std::min(q, text.size()), "%d %d %d %d", &r, &g, &b, &a);
            s.color = {r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f};
        } else {
            s.color = base.color;
        }
    }
    while (q < text.size() && text[q] != '>') ++q;
    if (q < text.size()) ++q;
    return q;
}

}  // namespace

float TextLayout::maxWidth() const {
    float w = 0;
    for (const auto& l : lines) w = std::max(w, l.width);
    return w;
}

void TextLayout::extent(const TextStyle& style, float& top, float& bottom) const {
    top = bottom = 0;
    if (lines.empty()) return;
    top = lines.front().y;
    bottom = lines.back().y - style.size * style.leading;
}

// C10: some of The Beatles' locale strings carry UTF-8 (the tip "icons by
// earning": C2 A0, a no-break space), the fonts' glyphs are by byte
// (Latin-1): a two-byte sequence for U+0080..U+00FF becomes its byte, a
// no-break space a space (the tip read "iconsÂ by") [C data: the bytes].
// GD09_UTF8_LEGACY=1: as is.
static std::string latin1FromUtf8(const std::string& in) {
    static const bool legacy = SDL_getenv("GD09_UTF8_LEGACY") != nullptr;
    if (legacy) return in;
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(in[i]);
        const unsigned char n = i + 1 < in.size() ? static_cast<unsigned char>(in[i + 1]) : 0;
        if ((c == 0xC2 || c == 0xC3) && n >= 0x80 && n <= 0xBF) {
            const unsigned char b = static_cast<unsigned char>(((c & 0x03) << 6) | (n & 0x3F));
            out += b == 0xA0 ? ' ' : static_cast<char>(b);
            ++i;
        } else {
            out += static_cast<char>(c);
        }
    }
    return out;
}

TextLayout layoutText(const FontMetrics* font, const std::string& input, const TextStyle& style) {
    TextLayout out;
    out.text = applyCaps(latin1FromUtf8(input), style.capsMode);
    const std::string& s = out.text;
    if (!font) {
        out.lines.push_back({0, s.size(), 0, 0, 0});
        return out;
    }
    const float kerning = style.overrideKerning ? style.kerning : font->kerning();
    const float wrap = style.wrapWidth > 0 ? style.wrapWidth : 1e30f;
    // C12 (r7 5.2): the original never shows its tags; the locale's 64
    // `<it>` strings reach labels whose markup flag is off (SELECT A STORY's
    // NOT CONNECTED). A text carrying one of the parser's tags is parsed.
    // GD09_MARKUPTAGS_LEGACY=1: only with the label's markup flag.
    bool markupOn = style.markup;
    if (static const bool legacy = SDL_getenv("GD09_MARKUPTAGS_LEGACY") != nullptr; !legacy && !markupOn && s.find('<') != std::string::npos) {
        std::string low = s;
        for (char& ch : low) ch = char(std::tolower(static_cast<unsigned char>(ch)));
        for (const char* t : {"<it>", "</it>", "<sup>", "</sup>", "<pre>", "</pre>", "<nobreak>", "</nobreak>", "<color ", "</color>"})
            if (low.find(t) != std::string::npos) {
                markupOn = true;
                break;
            }
    }
    RunStyle base;
    base.size = style.size, base.italics = style.italics, base.color = style.color;
    RunStyle cur = base;
    std::vector<RunStyle> lineStyles;

    // Line breaking (0x821D0CE8).
    size_t p = 0;
    do {
        const size_t lineStart = p;
        const RunStyle lineStyle = cur;
        RunStyle atBreak = cur;
        bool tagSinceBreak = false, hyphenBreak = false;
        size_t breakPos = std::string::npos;
        float widthAtBreak = 0, x = 0, lineWidth = 0;
        unsigned char prev = 0;
        size_t lineEnd = 0;
        bool wrapped = false;
        while (true) {
            lineWidth = x;
            if (p >= s.size()) {
                lineEnd = p;
                break;
            }
            const unsigned char c = static_cast<unsigned char>(s[p]);
            if (c == ' ' || c == '\t' || prev == '-') {
                hyphenBreak = prev == '-';
                widthAtBreak = x;
                breakPos = p;
                if (tagSinceBreak) {
                    atBreak = cur;
                    tagSinceBreak = false;
                }
            } else if (c == '\n') {
                lineEnd = p;
                ++p;
                break;
            } else if (c == '<' && markupOn) {
                p = parseTag(s, p, cur, style);
                tagSinceBreak = true;
                continue;
            }
            // A word wider than the line is not split: the line breaks at the
            // next space (the Rock Shop's "INK & / SCISSORS" and "INSTRUMENTS"
            // overflow their label a little in the original, fa/orig/nC
            // h02_shop; the port drew "SCISSOR / S") [I: the reference frames].
            // GD09_WORDSPLIT_LEGACY=1: split it at the width.
            static const bool splitLegacy = std::getenv("GD09_WORDSPLIT_LEGACY") != nullptr;
            if (x != 0 && !cur.pre && !cur.nobreak && wrap < font->glyph(c).width * cur.size + x && (breakPos != std::string::npos || splitLegacy)) {
                wrapped = true;
                break;
            }
            x += (font->kern(prev, c, kerning) + font->advance(c)) * cur.size;
            ++p;
            prev = c;
        }
        if (wrapped) {
            lineEnd = p;
            if (breakPos != std::string::npos) {
                lineWidth = widthAtBreak;
                cur = atBreak;
                lineEnd = breakPos;
                p = hyphenBreak ? breakPos : breakPos + 1;
            }
        }
        out.lines.push_back({lineStart, lineEnd, 0, 0, lineWidth});
        lineStyles.push_back(lineStyle);
        if (p == lineStart && !wrapped) break;  // guard (an empty string)
    } while (p < s.size());

    // Alignment.
    const float lineH = font->lineHeight(style.size);
    out.lineHeight = lineH;
    const float n = float(out.lines.size());
    float y = 0;
    if (style.align & kAlignMiddle) y = ((n - 1) * style.leading + 1) * lineH * 0.5f;
    else if (style.align & kAlignBottom) y = ((n - 1) * style.leading + 1) * lineH;
    for (auto& l : out.lines) {
        l.x = (style.align & kAlignCenter) ? -l.width * 0.5f : (style.align & kAlignRight) ? -l.width : 0;
        l.y = y;
        y -= style.leading * lineH;
    }

    // Quads (0x821CFB28).
    for (size_t li = 0; li < out.lines.size(); ++li) {
        const TextLine& l = out.lines[li];
        RunStyle rs = lineStyles[li];
        float x = l.x;
        const float top = l.y;
        unsigned char prev = 0;
        for (size_t q = l.begin; q < l.end && q < s.size(); ++q) {
            const unsigned char c = static_cast<unsigned char>(s[q]);
            if (c == '<' && markupOn) {
                q = parseTag(s, q, rs, style) - 1;
                continue;
            }
            const float gw = font->glyph(c).width * rs.size;
            x += font->kern(prev, c, kerning) * rs.size;
            if (gw > 0 && out.verts.size() + 4 <= 65536) {
                const float lh = font->lineHeight(rs.size);
                // C12 (r7 5.2): the italic shear moves a glyph's top right by
                // italics x its height, the bottom kept [I: the pivot]. The
                // quads below add +sl at the top and -sl at the bottom, so sl
                // is half of it, the whole quad then moved right by sl.
                // GD09_ITSHEAR_LEGACY=1: +-size x italics.
                static const bool shearLegacy = SDL_getenv("GD09_ITSHEAR_LEGACY") != nullptr;
                const float sl = shearLegacy ? rs.size * rs.italics : 0.5f * lh * rs.italics;
                const float xs = shearLegacy ? 0.0f : sl;
                const float gx = x + xs;
                float u0, v0, u1, v1;
                font->uv(c, u0, v0, u1, v1);
                const uint16_t b = uint16_t(out.verts.size());
                auto vert = [&](float px, float pz, float u, float v) {
                    scene::MeshVertex mv{};
                    mv.pos[0] = px, mv.pos[1] = 0, mv.pos[2] = pz;
                    mv.normal[0] = 0, mv.normal[1] = -1, mv.normal[2] = 0;
                    for (int k = 0; k < 4; ++k) mv.color[k] = rs.color[size_t(k)];
                    mv.uv[0] = u, mv.uv[1] = v;
                    out.verts.push_back(mv);
                };
                vert(gx + sl, top, u0, v0);
                vert(gx - sl, top - lh, u0, v1);
                vert(gx - sl + gw, top - lh, u1, v1);
                vert(gx + gw + sl, top, u1, v0);
                out.faces.push_back({b, uint16_t(b + 1), uint16_t(b + 2)});
                out.faces.push_back({b, uint16_t(b + 2), uint16_t(b + 3)});
            }
            x += font->advance(c) * rs.size;
            prev = c;
        }
    }
    return out;
}

// ---- Jitter and fit ---------------------------------------------------------

HmxRand::HmxRand(uint32_t seed) {
    for (uint32_t& t : table_) {
        const uint32_t a = seed * 0x41c64e6du + 0x3039u;
        seed = a * 0x41c64e6du + 0x3039u;
        t = (seed & 0x7fff0000u) | (a >> 16);
    }
}

uint32_t HmxRand::next() {
    table_[a_] ^= table_[b_];
    const uint32_t v = table_[a_];
    if (++a_ > 0xf8) a_ = 0;
    if (++b_ > 0xf8) b_ = 0;
    return v;
}

float HmxRand::range(float lo, float hi) { return float(next() & 0xffff) * 1.5258789e-05f * (hi - lo) + lo; }

void jitterText(TextLayout& layout, uint32_t seed, float deltaX, float deltaZ, float deltaRot) {
    if (deltaX == 0 && deltaZ == 0 && deltaRot == 0) return;
    HmxRand rng(seed);
    for (size_t q = 0; q + 4 <= layout.verts.size(); q += 4) {
        const float dx = rng.range(-deltaX, deltaX);
        const float dz = rng.range(-deltaZ, deltaZ);
        const float a = rng.range(-deltaRot, deltaRot) * 0.017453292f;
        float cx = 0, cz = 0;
        for (size_t k = 0; k < 4; ++k) cx += layout.verts[q + k].pos[0], cz += layout.verts[q + k].pos[2];
        cx *= 0.25f, cz *= 0.25f;
        // Rotation about y (0x8214C240: rows (cos 0 -sin) (0 1 0) (sin 0 cos)).
        const float co = std::cos(a), si = std::sin(a);
        for (size_t k = 0; k < 4; ++k) {
            float& px = layout.verts[q + k].pos[0];
            float& pz = layout.verts[q + k].pos[2];
            const float x = px - cx, z = pz - cz;
            px = x * co + z * si + cx + dx;
            pz = -x * si + z * co + cz + dz;
        }
    }
}

std::array<float, 2> fitScale(const TextLayout& layout, const TextStyle& style, uint32_t mode, float width, float height) {
    std::array<float, 2> s{1, 1};
    if (mode == 0 || layout.text.empty()) return s;
    const float w = layout.maxWidth();
    if (!(w > 0)) return s;
    // A box side of 0 does not constrain (helpbar.milo's icon labels:
    // kFitJust with width and height 0 drew at scale 0).
    float sx = width > 0 ? width / w : 1, sz = 1;
    float top, bottom;
    layout.extent(style, top, bottom);
    // RB measures the height in the font's cell aspect: the lines' extent
    // times cell height / cell width (RndText size RB 0x82214FE8: *(font +
    // 0x104c) / *(font + 0x1048)) [C] (GD09-051: the song list's names,
    // fakir 59 x 84, size 30 in a 30 high box, shrink to 28).
    const float aspect = style.size > 0 && layout.lineHeight > 0 ? layout.lineHeight / style.size : 1.0f;
    // C38 (GAP-051): the lines' spacing is already in that aspect
    // (lineHeight = size x cell aspect), only the last line's size x
    // leading is scaled (the first-boot dialogs' msg.lbl, 4 lines of size
    // 16 in a 90 high box: the original keeps size 16; the whole extent
    // scaled made 104 and shrank it to 0.85) [I: the original's frames].
    // GD09_FITH_LEGACY=1: the whole extent scaled.
    static const bool fitLegacy = std::getenv("GD09_FITH_LEGACY") != nullptr;
    const float last = style.size * style.leading;
    const float h = fitLegacy ? std::fabs(bottom - top) * aspect : std::max(0.0f, std::fabs(bottom - top) - last) + last * aspect;
    if (h > 0 && height > 0) sz = height / h;
    if (mode == 2) {
        // BandLabel's fit (RB 0x8226DDA8): the text size goes down 0.2 at a
        // time from text_size until the text fits the box [C].
        float k = std::min({sx, sz, 1.0f});
        if (k < 1.0f && style.size > 0) {
            const float steps = std::ceil((style.size - style.size * k) / 0.2f - 1e-3f);
            k = std::max(0.0f, style.size - 0.2f * steps) / style.size;
        }
        sx = sz = k;
    }
    return {sx, sz};
}

// ---- Drawing ----------------------------------------------------------------

struct TextDrawer::Entry {
    const void* key = nullptr;
    std::vector<scene::MeshVertex> verts;
    std::string text;
    GpuMesh gpu;
    bool used = false;
};

TextDrawer::TextDrawer(SceneCache& cache) : cache_(cache) {}

TextDrawer::~TextDrawer() {
    for (auto& e : entries_) {
        if (e->gpu.vertices) cache_.device().destroyBuffer(e->gpu.vertices);
        if (e->gpu.indices) cache_.device().destroyBuffer(e->gpu.indices);
    }
}

void TextDrawer::collect() {
    for (auto it = entries_.begin(); it != entries_.end();) {
        if (!(*it)->used) {
            if ((*it)->gpu.vertices) cache_.device().destroyBuffer((*it)->gpu.vertices);
            if ((*it)->gpu.indices) cache_.device().destroyBuffer((*it)->gpu.indices);
            it = entries_.erase(it);
        } else {
            (*it)->used = false;
            ++it;
        }
    }
}

namespace {
bool sameVerts(const std::vector<scene::MeshVertex>& a, const std::vector<scene::MeshVertex>& b) {
    return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(scene::MeshVertex)) == 0);
}
}  // namespace

void TextDrawer::draw(MaterialRenderer& r, const void* key, const scene::Font& font, const TextLayout& layout, const Mat4& world,
                      const float* matColor, const float* tint) {
    if (layout.faces.empty()) return;
    Entry* e = nullptr;
    for (auto& x : entries_)
        if (x->key == key) e = x.get();
    if (!e) {
        entries_.push_back(std::make_unique<Entry>());
        e = entries_.back().get();
        e->key = key;
    }
    e->used = true;
    const scene::Mat* mat = font.dir ? font.dir->resolve<scene::Mat>(font.mat) : nullptr;
    // A prelit font material (RB's Chalet in track_shared.milo) takes its
    // colour from the vertices, not the material: the text's colour goes
    // into them (GD09-030: the port's orange titles and gold names were
    // drawn white) [I: RndText colours its vertices].
    const bool vertexColor = matColor && mat && cache_.material(*mat).prelit;
    std::vector<scene::MeshVertex> tinted;
    if (vertexColor) {
        tinted = layout.verts;
        for (scene::MeshVertex& v : tinted)
            for (int k = 0; k < 3; ++k) v.color[k] = matColor[k];  // the state's colour replaces the text's (BandTextComp)
    }
    const std::vector<scene::MeshVertex>& verts = vertexColor ? tinted : layout.verts;
    if (!e->gpu.vertices || !sameVerts(e->verts, verts)) {
        if (e->gpu.vertices) cache_.device().destroyBuffer(e->gpu.vertices);
        if (e->gpu.indices) cache_.device().destroyBuffer(e->gpu.indices);
        scene::Mesh m;
        m.verts = verts;
        m.faces = layout.faces;
        const std::vector<float> v = packVertices(m);
        e->gpu = GpuMesh{};
        e->gpu.vertices = cache_.device().createBuffer(BufferKind::Vertex, v.size() * sizeof(float), v.data(), false);
        e->gpu.indices = cache_.device().createBuffer(BufferKind::Index, layout.faces.size() * 6, layout.faces.data(), false);
        e->gpu.indexCount = int(layout.faces.size() * 3);
        e->gpu.tangents = true;
        e->verts = verts;
    }
    const Mat4 bones[1] = {world};
    if (!mat) {
        Material plain;
        DrawContext ctx{1};
        ctx.hdr = hdr;
        r.draw(e->gpu, bones, plain, ctx);
        return;
    }
    for (int pass = 0; mat && pass < 4; ++pass) {
        Material m = cache_.material(*mat);
        if (matColor && pass == 0)
            for (int k = 0; k < 3; ++k) m.color[k] = matColor[k];
        if (tint) {
            for (int k = 0; k < 3; ++k) m.color[k] *= tint[k];
            m.alpha *= tint[3];
        }
        if (probes && pass == 0) {
            TextProbe p = probeStyle;
            p.name = probeName, p.mat = mat, p.world = world, p.verts = verts, p.faces = layout.faces, p.m = m, p.env = r.lightEnv();
            p.drawViewProj = r.camera().viewProj(false), p.targetW = r.viewportW(), p.targetH = r.viewportH();
            probes->push_back(std::move(p));
        }
        DrawContext ctx{1};
        ctx.hdr = hdr;
        if (unlit) m.useEnviron = false;
        r.draw(e->gpu, bones, m, ctx);
        if (mat->nextPass.empty() || !mat->dir) break;
        const scene::Mat* next = mat->dir->resolve<scene::Mat>(mat->nextPass);
        mat = next != mat ? next : nullptr;
    }
}

}  // namespace gfx
