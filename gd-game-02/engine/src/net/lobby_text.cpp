// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "net/lobby_text.h"

#include <cstdint>

namespace lobbytext {

namespace {

enum class Accent { None, Acute, Grave, Circumflex, Tilde, Diaeresis, Ring, Cedilla };

struct Glyph {
    char base = '?';
    Accent accent = Accent::None;
};

// The Latin-1 letters U+00C0..U+00FF: the plain letter and the accent.
// ('?' stands for what has no plain letter here.)
struct LatinRow {
    char base;
    Accent accent;
};
constexpr LatinRow kLatin[64] = {
    {'A', Accent::Grave},      {'A', Accent::Acute},      {'A', Accent::Circumflex}, {'A', Accent::Tilde},
    {'A', Accent::Diaeresis},  {'A', Accent::Ring},       {'A', Accent::None},       {'C', Accent::Cedilla},
    {'E', Accent::Grave},      {'E', Accent::Acute},      {'E', Accent::Circumflex}, {'E', Accent::Diaeresis},
    {'I', Accent::Grave},      {'I', Accent::Acute},      {'I', Accent::Circumflex}, {'I', Accent::Diaeresis},
    {'D', Accent::None},       {'N', Accent::Tilde},      {'O', Accent::Grave},      {'O', Accent::Acute},
    {'O', Accent::Circumflex}, {'O', Accent::Tilde},      {'O', Accent::Diaeresis},  {'x', Accent::None},
    {'O', Accent::None},       {'U', Accent::Grave},      {'U', Accent::Acute},      {'U', Accent::Circumflex},
    {'U', Accent::Diaeresis},  {'Y', Accent::Acute},      {'P', Accent::None},       {'s', Accent::None},
    {'a', Accent::Grave},      {'a', Accent::Acute},      {'a', Accent::Circumflex}, {'a', Accent::Tilde},
    {'a', Accent::Diaeresis},  {'a', Accent::Ring},       {'a', Accent::None},       {'c', Accent::Cedilla},
    {'e', Accent::Grave},      {'e', Accent::Acute},      {'e', Accent::Circumflex}, {'e', Accent::Diaeresis},
    {'i', Accent::Grave},      {'i', Accent::Acute},      {'i', Accent::Circumflex}, {'i', Accent::Diaeresis},
    {'d', Accent::None},       {'n', Accent::Tilde},      {'o', Accent::Grave},      {'o', Accent::Acute},
    {'o', Accent::Circumflex}, {'o', Accent::Tilde},      {'o', Accent::Diaeresis},  {'/', Accent::None},
    {'o', Accent::None},       {'u', Accent::Grave},      {'u', Accent::Acute},      {'u', Accent::Circumflex},
    {'u', Accent::Diaeresis},  {'y', Accent::Acute},      {'p', Accent::None},       {'y', Accent::Diaeresis},
};

// A code point as a glyph: ASCII, the Latin-1 letters and the typographic
// marks a song title can hold.
Glyph glyphOf(uint32_t cp) {
    if (cp >= 32 && cp < 127) return {char(cp), Accent::None};
    if (cp >= 0xC0 && cp <= 0xFF) return {kLatin[cp - 0xC0].base, kLatin[cp - 0xC0].accent};
    switch (cp) {
    case 0xA0: return {' ', Accent::None};
    case 0xA1: return {'!', Accent::None};
    case 0xBF: return {'?', Accent::None};
    case 0xAA: return {'a', Accent::None};
    case 0xBA: return {'o', Accent::None};
    case 0xB7: return {'.', Accent::None};
    case 0x2018: case 0x2019: return {'\'', Accent::None};
    case 0x201C: case 0x201D: return {'"', Accent::None};
    case 0x2013: case 0x2014: return {'-', Accent::None};
    case 0x2026: return {'.', Accent::None};
    default: return {'?', Accent::None};
    }
}

// Windows-1252's 0x80..0x9F, the few a title can hold; the rest are '?'.
uint32_t cp1252(uint8_t b) {
    switch (b) {
    case 0x85: return 0x2026;
    case 0x91: case 0x92: return 0x2019;
    case 0x93: case 0x94: return 0x201C;
    case 0x96: case 0x97: return 0x2013;
    default: return 0xFFFD;
    }
}

// Decodes one character: UTF-8 when the bytes form it, else one Latin-1 byte.
uint32_t next(const std::string& s, size_t& i) {
    const uint8_t b = uint8_t(s[i]);
    if (b < 0x80) return ++i, b;
    size_t extra = 0;
    uint32_t cp = 0;
    if ((b & 0xE0) == 0xC0) extra = 1, cp = b & 0x1F;
    else if ((b & 0xF0) == 0xE0) extra = 2, cp = b & 0x0F;
    else if ((b & 0xF8) == 0xF0) extra = 3, cp = b & 0x07;
    bool valid = extra > 0 && i + extra < s.size();
    if (valid)
        for (size_t k = 1; k <= extra; ++k) {
            const uint8_t c = uint8_t(s[i + k]);
            if ((c & 0xC0) != 0x80) {
                valid = false;
                break;
            }
            cp = (cp << 6) | (c & 0x3F);
        }
    if (valid) return i += extra + 1, cp;
    ++i;
    return b >= 0xA0 ? b : cp1252(b);  // a single byte: Latin-1 / Windows-1252
}

bool tallLower(char c) { return c == 'i' || c == 'j' || c == 'b' || c == 'd' || c == 'f' || c == 'h' || c == 'k' || c == 'l' || c == 't'; }
bool lower(char c) { return c >= 'a' && c <= 'z'; }

}  // namespace

Layout layout(const std::string& text) {
    Layout out;
    for (size_t i = 0; i < text.size();) {
        const Glyph g = glyphOf(next(text, i));
        const int col = out.glyphs++ * 8;
        out.ascii.push_back(g.base);
        if (g.accent == Accent::None) continue;
        // Capitals and tall letters start at the glyph's first row; the rest of
        // the lowercase two rows lower, so their accents sit two rows lower too.
        const int drop = lower(g.base) && !tallLower(g.base) ? 2 : 0;
        auto put = [&](int x, int y) { out.marks.push_back({col + x, y + drop}); };
        switch (g.accent) {
        case Accent::Acute: put(4, -3), put(3, -2); break;
        case Accent::Grave: put(2, -3), put(3, -2); break;
        case Accent::Circumflex: put(3, -3), put(2, -2), put(4, -2); break;
        case Accent::Tilde: put(1, -2), put(2, -3), put(3, -2), put(4, -3); break;
        case Accent::Diaeresis: put(2, -3), put(4, -3); break;
        case Accent::Ring: put(3, -4), put(2, -3), put(4, -3), put(3, -2); break;
        case Accent::Cedilla: out.marks.push_back({col + 3, 7}), out.marks.push_back({col + 3, 8}), out.marks.push_back({col + 2, 9}); break;
        case Accent::None: break;
        }
    }
    return out;
}

}  // namespace lobbytext
