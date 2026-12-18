// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Generated album sleeves (see ui/sleeve.h). Everything is laid out in
// normalised sleeve units (0..1 across the square) and scaled at draw time,
// so the fitted text layout of a song is computed once and cached by key.
#include "ui/sleeve.h"

#include <string>
#include <unordered_map>
#include <vector>

#include "render/font.h"

namespace gd00 {
namespace {

uint32_t fnv1a(const std::string& s) {
    uint32_t h = 2166136261u;
    for (unsigned char c : s) h = (h ^ c) * 16777619u;
    return h;
}

uint32_t mix32(uint32_t x) {
    x ^= x >> 16, x *= 0x7feb352du;
    x ^= x >> 15, x *= 0x846ca68bu;
    return x ^ (x >> 16);
}

struct Palette {
    unsigned bg, accent, ink, onAccent;
};

// Muted record-sleeve colours: paper, dyes and inks that read well dimmed.
constexpr Palette kPalettes[] = {
    {0xe6d8bd, 0xb4532a, 0x2a221d, 0xf0e4cc},  // cream / rust
    {0xd2a23a, 0x2c5a5e, 0x1e1a15, 0xefe2c6},  // mustard / teal
    {0x22314a, 0xde7a5c, 0xf0e4cc, 0x22314a},  // navy / salmon
    {0x6a6a3a, 0xece0c4, 0xf1e6cc, 0x23221a},  // olive / cream
    {0x5c1e24, 0xd6a23f, 0xf0e2c6, 0x2b1a12},  // oxblood / gold
    {0x9ba78a, 0x8a3a2a, 0x23211c, 0xf0e4cc},  // sage / brick
    {0x1c1a19, 0xe6772e, 0xefe6d6, 0x1c1a19},  // charcoal / orange
    {0x7891a6, 0xebe1cd, 0x1d2731, 0x1d2731},  // dusty blue / cream
    {0x492b3f, 0xd68b8a, 0xf1e4d0, 0x2b1824},  // plum / rose
    {0x2d4939, 0xc7892d, 0xefe3c8, 0x1f2a20},  // forest / ochre
    {0xd9c7a3, 0x1e1c1a, 0x1e1c1a, 0xe9dcc2},  // sand / black
    {0x2f6b6b, 0xeadcbf, 0xefe3c8, 0x21302f},  // teal / cream
};
constexpr int kPaletteCount = int(sizeof kPalettes / sizeof kPalettes[0]);

enum Layout { kStripes, kVinyl, kInitial, kDiagonal, kSwiss, kLayoutCount };

// Where the text goes, per layout (normalised units).
struct TextSpec {
    float x, y, w;
    int maxLines;
    float start;        // first title size tried
    bool bottom;        // y is the bottom of the block (else its top)
    bool artistApart;   // artist alone, bottom-right (diagonal)
};

struct Style {
    uint32_t h;
    Palette pal;
    Layout layout;
    TextSpec text;
};

Style styleFor(const SongInfo& s) {
    Style st;
    st.h = mix32(fnv1a(s.key));
    st.pal = kPalettes[st.h % kPaletteCount];
    st.layout = Layout((st.h >> 8) % kLayoutCount);
    switch (st.layout) {
    case kStripes: st.text = {0.08f, 0.08f, 0.84f, 2, 0.14f, false, false}; break;
    case kVinyl: st.text = {0.07f, 0.06f, 0.86f, 1, 0.11f, false, false}; break;
    case kInitial: st.text = {0.08f, 0.93f, 0.84f, 2, 0.10f, true, false}; break;
    case kDiagonal: st.text = {0.08f, 0.08f, 0.80f, 3, 0.13f, false, true}; break;
    default: st.text = {0.08f, 0.93f, 0.84f, 3, 0.12f, true, false}; break;
    }
    return st;
}

std::string upper(const std::string& s) {
    std::string o = s;
    for (char& c : o)
        if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    return o;
}

// Width of `s` at size 1.
float unitWidth(Font& f, const std::string& s) { return f.measure(s, 100.f) / 100.f; }

void popUtf8(std::string& s) {
    while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80) s.pop_back();
    if (!s.empty()) s.pop_back();
}

// Trims `s` with "..." until it fits `maxW` at `size`.
std::string ellipsize(Font& f, std::string s, float size, float maxW) {
    if (unitWidth(f, s) * size <= maxW) return s;
    while (!s.empty() && unitWidth(f, s + "...") * size > maxW) popUtf8(s);
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s + "...";
}

struct Fit {
    std::vector<std::string> lines;
    float size = 0;
};

std::vector<std::string> wrap(Font& f, const std::vector<std::string>& words, float size, float maxW) {
    std::vector<std::string> lines;
    std::string cur;
    for (const auto& w : words) {
        std::string tryLine = cur.empty() ? w : cur + " " + w;
        if (!cur.empty() && unitWidth(f, tryLine) * size > maxW) {
            lines.push_back(cur);
            cur = w;
        } else {
            cur = tryLine;
        }
    }
    if (!cur.empty()) lines.push_back(cur);
    return lines;
}

Fit fitText(Font& f, const std::string& text, float maxW, int maxLines, float start, float minSize) {
    std::vector<std::string> words;
    std::string w;
    for (char c : text) {
        if (c == ' ') {
            if (!w.empty()) words.push_back(w), w.clear();
        } else {
            w += c;
        }
    }
    if (!w.empty()) words.push_back(w);
    Fit fit;
    if (words.empty()) return fit;
    for (float size = start;; size *= 0.92f) {
        auto lines = wrap(f, words, size, maxW);
        bool ok = int(lines.size()) <= maxLines;
        for (const auto& l : lines) ok = ok && unitWidth(f, l) * size <= maxW;
        if (ok || size * 0.92f < minSize) {
            if (int(lines.size()) > maxLines) {
                lines.resize(size_t(maxLines));
                std::string& last = lines.back();  // the text goes on: always "..."
                while (!last.empty() && unitWidth(f, last + "...") * size > maxW) popUtf8(last);
                while (!last.empty() && last.back() == ' ') last.pop_back();
                last += "...";
            }
            for (auto& l : lines) l = ellipsize(f, l, size, maxW);
            fit.lines = std::move(lines);
            fit.size = size;
            return fit;
        }
    }
}

struct SleeveText {
    Fit title;
    std::string artist;
    float artistSize = 0;
    std::string letter;
    float letterSize = 0;
};

const SleeveText& textFor(const SongInfo& s, const Style& st) {
    static std::unordered_map<std::string, SleeveText> cache;
    auto it = cache.find(s.key);
    if (it != cache.end()) return it->second;
    if (cache.size() > 4096) cache.clear();
    SleeveText t;
    std::string title = upper(s.title.empty() ? s.key : s.title);
    const TextSpec& ts = st.text;
    t.title = fitText(fonts().bold, title, ts.w, ts.maxLines, ts.start, 0.055f);
    t.artistSize = clampf(t.title.size * 0.6f, 0.05f, 0.075f);
    std::string artist = s.artist.empty() ? std::string("UNKNOWN ARTIST") : upper(s.artist);
    t.artist = ellipsize(fonts().body, artist, t.artistSize, ts.artistApart ? 0.6f : ts.w);
    if (st.layout == kInitial) {
        for (char c : title)
            if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
                t.letter = std::string(1, c);
                break;
            }
        if (t.letter.empty()) t.letter = "#";
        Font& f = fonts().title;
        float size = 0.56f / std::max(0.3f, f.capHeight(1.f));
        float wl = unitWidth(f, t.letter) * size;
        if (wl > 0.84f) size *= 0.84f / wl;
        t.letterSize = size;
    }
    return cache.emplace(s.key, std::move(t)).first->second;
}

Color tinted(unsigned rgb, const Color& t, float a = 1.f) {
    Color c = Color::hex(rgb, a);
    return {c.r * t.r, c.g * t.g, c.b * t.b, c.a * t.a};
}

void circle(Gfx& g, float cx, float cy, float r, Color c) { g.roundRect(cx - r, cy - r, 2 * r, 2 * r, r, c); }

}  // namespace

void drawSleeveShapes(Gfx& g, const SongInfo& s, float x, float y, float size, Color tint) {
    if (size <= 1.f || tint.a <= 0.003f) return;
    Style st = styleFor(s);
    const Palette& p = st.pal;
    const float S = size;
    auto X = [&](float u) { return x + u * S; };
    auto Y = [&](float v) { return y + v * S; };
    uint32_t v = mix32(st.h ^ 0x9e3779b9u);  // variant bits
    auto vf = [&](int shift) { return float((v >> shift) & 255) / 255.f; };

    g.rect(x, y, S, S, tinted(st.layout == kInitial ? p.accent : p.bg, tint));
    switch (st.layout) {
    case kStripes: {
        int n = 3 + int(v % 3);
        float yy = 0.50f + 0.12f * vf(4);
        float hgt = 0.075f;
        const unsigned cols[3] = {p.accent, p.ink, p.onAccent};
        for (int i = 0; i < n && yy < 0.97f; ++i) {
            float hh = std::min(hgt, 0.97f - yy);
            g.rect(x, Y(yy), S, hh * S, tinted(cols[i % 3] == p.bg ? p.accent : cols[i % 3], tint));
            yy += hh + 0.025f;
            hgt *= 0.72f;
        }
        break;
    }
    case kVinyl: {
        float cx = 0.5f + 0.06f * (vf(4) - 0.5f), cy = 0.62f, r = 0.33f;
        circle(g, X(cx), Y(cy), (r + 0.006f) * S, tinted(0x3a3633, tint));
        circle(g, X(cx), Y(cy), r * S, tinted(0x141211, tint));
        for (float rr : {0.29f, 0.245f, 0.2f}) {
            circle(g, X(cx), Y(cy), rr * S, tinted(0x221f1d, tint));
            circle(g, X(cx), Y(cy), (rr - 0.008f) * S, tinted(0x141211, tint));
        }
        circle(g, X(cx), Y(cy), 0.11f * S, tinted(p.accent == 0x1e1c1a ? 0xb4532a : p.accent, tint));
        circle(g, X(cx), Y(cy), 0.012f * S, tinted(p.bg, tint));
        break;
    }
    case kInitial: {
        // a thin rule above the text block
        g.rect(X(0.08f), Y(0.70f), 0.84f * S, std::max(1.f, 0.008f * S), tinted(p.onAccent, tint, 0.6f));
        break;
    }
    case kDiagonal: {
        float a0 = 0.78f + 0.14f * vf(4), a1 = 0.25f + 0.2f * vf(12);
        Gfx::Vertex q[4];
        float pts[4][2] = {{X(0), Y(a0)}, {X(1), Y(a1)}, {X(1), Y(1)}, {X(0), Y(1)}};
        uint32_t c = Gfx::pack(tinted(p.accent, tint));
        for (int i = 0; i < 4; ++i) q[i] = {pts[i][0], pts[i][1], 0, 0.5f, 0.5f, c, {0, 0, 0, 0}, {0, 0, 0, 0}};
        g.quad(g.white(), q);
        g.line(X(0), Y(a0 - 0.03f), X(1), Y(a1 - 0.03f), std::max(1.f, 0.01f * S), tinted(p.ink, tint, 0.8f));
        break;
    }
    default: {  // Swiss blocks
        float bx = 0.08f, by = 0.08f, bw = 0.46f + 0.12f * vf(4), bh = 0.34f + 0.1f * vf(12);
        g.rect(X(bx), Y(by), bw * S, bh * S, tinted(p.accent, tint));
        float r = 0.13f + 0.05f * vf(20);
        float cx = std::min(0.92f - r, bx + bw), cy = std::min(0.6f - r, by + bh);
        cx = std::max(cx, 0.08f + r), cy = std::max(cy, 0.08f + r);
        circle(g, X(cx), Y(cy), r * S, tinted(p.ink, tint, 0.92f));
        g.rect(X(0.80f), Y(0.08f), 0.12f * S, 0.12f * S, tinted(p.onAccent == p.bg ? p.ink : p.onAccent, tint, 0.85f));
        break;
    }
    }
    // printed-card finish: light from the top, a darker bottom, a worn edge
    g.rectGradient(x, y, S, S * 0.45f, Color(tint.r, tint.g, tint.b, 0.07f * tint.a), Color(tint.r, tint.g, tint.b, 0));
    g.rectGradient(x, y + S * 0.55f, S, S * 0.45f, Color(0, 0, 0, 0), Color(0, 0, 0, 0.22f * tint.a));
    float e = std::max(1.f, S * 0.006f);
    g.rect(x, y, S, e, Color(tint.r, tint.g, tint.b, 0.10f * tint.a));
    g.rect(x, y + S - e, S, e, Color(0, 0, 0, 0.25f * tint.a));
}

void drawSleeveText(Gfx& g, const SongInfo& s, float x, float y, float size, Color tint) {
    if (size <= 1.f || tint.a <= 0.003f) return;
    Style st = styleFor(s);
    const Palette& p = st.pal;
    const SleeveText& t = textFor(s, st);
    const float S = size;
    const TextSpec& ts = st.text;
    unsigned ink = st.layout == kInitial ? p.onAccent : p.ink;
    if (st.layout == kInitial && !t.letter.empty()) {
        TextStyle ls;
        ls.size = t.letterSize * S;
        ls.color = tinted(p.bg, tint);
        ls.align = kLeft | kBaseline;
        fonts().title.draw(g, t.letter, x + 0.08f * S, y + (0.08f + 0.56f) * S, ls);
    }
    float lineStep = t.title.size * 0.98f;
    float artistGap = t.artistSize * 0.35f;
    float blockH = lineStep * float(t.title.lines.size()) + (ts.artistApart ? 0 : artistGap + t.artistSize);
    float ty = ts.bottom ? ts.y - blockH : ts.y;
    TextStyle tt;
    tt.size = t.title.size * S;
    tt.color = tinted(ink, tint);
    for (const auto& l : t.title.lines) {
        fonts().bold.draw(g, l, x + ts.x * S, y + ty * S, tt);
        ty += lineStep;
    }
    TextStyle as;
    as.size = t.artistSize * S;
    if (ts.artistApart) {
        as.color = tinted(p.onAccent, tint, 0.9f);
        as.align = kRight | kTop;
        fonts().body.draw(g, t.artist, x + 0.92f * S, y + (0.92f - t.artistSize) * S, as);
    } else {
        as.color = tinted(ink, tint, 0.75f);
        fonts().body.draw(g, t.artist, x + ts.x * S, y + (ty + artistGap) * S, as);
    }
}

void drawSleeve(Gfx& g, const SongInfo& s, float x, float y, float size, float alpha) {
    g.pushClip(x, y, size, size);
    Color tint(1, 1, 1, alpha);
    drawSleeveShapes(g, s, x, y, size, tint);
    drawSleeveText(g, s, x, y, size, tint);
    g.popClip();
}

}  // namespace gd00
