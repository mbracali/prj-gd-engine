// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/vocal_highway.h"

#include <algorithm>
#include <cmath>

#include "data/qbkey.h"
#include "data/qs.h"
#include "game/chart.h"
#include "game/vocal_player.h"
#include "render/canvas.h"
#include "script/globals.h"

namespace {

// uidesc_vocals_highway (the element's own space, x from the screen's left,
// y from the highway's top) [C data]:
//   bg (window -2 + 0, 34) 1280 x 104, black, alpha 0.3;
//   top / bottom outlines (root 288 - 158 .. + 816 + 64, y 27 / 129), 16 high,
//   the sides (64 wide) fading; the line itself is the sprite's middle rows;
//   note_scale (window -2 + 3, 48), 75 high: the pitches;
//   the lyrics container (window -2 + 303, 153), just left centre;
//   lyric_bg (root 288 + 1 .. 650 + 256, y 152 centre), 30 x 1.3 high, alpha 0.4.
constexpr float kBgX0 = -2, kBgX1 = 1278, kBgY0 = 34, kBgY1 = 138;
constexpr float kLineX0 = 67, kLineX1 = 1168, kLineFade = 64, kTopLineY = 35, kBottomLineY = 137;
constexpr float kNoteY0 = 48, kNoteH = 75;
constexpr float kLyricY = 153, kStripX0 = 33, kStripX1 = 1194, kStripFade = 256;
// The now bar: now_bar (root 288 + 121, just right) 32 wide, its pitch_area
// centred 17 in: x 394 [C data]; the fireball measured at x 400 in Xenia
// (its 64 x 32 sprite at scale 0.55, just centre) [measured].
constexpr float kNowX = 400;
// The lyric text: the script puts it at the note's x, at the lyrics
// container's y + vocal_lyric_font_offset, just left top [C script
// vocals_scrolling_create_lyric]; measured in Xenia with the highway at 430:
// the x-height 580 .. 593 (the baseline 593), so the text's top 134 below
// the highway's top in our fonts [measured].
constexpr float kLyricTextY = 134;

void rgbaOf(const Globals& g, const char* name, std::array<uint8_t, 4>& out) {
    const qb::Value* v = g.find(qbkey::key(name));
    if (!v || v->type != qb::Type::Array || !v->arr || v->arr->values.size() < 4) return;
    for (size_t i = 0; i < 4; ++i) out[i] = uint8_t(std::clamp(int(v->arr->values[i].number()), 0, 255));
}
float numberOf(const Globals& g, const char* name, float fallback) {
    const qb::Value* v = g.find(qbkey::key(name));
    return v && (v->type == qb::Type::Float || v->type == qb::Type::Int) ? v->number() : fallback;
}
SDL_Color col(const std::array<uint8_t, 4>& c, float a = 1) {
    return SDL_Color{c[0], c[1], c[2], uint8_t(std::clamp(float(c[3]) * a, 0.0f, 255.0f))};
}
Vertex vx(float x, float y, SDL_Color c, float a = 1) { return Vertex{x, y, 0, 0, 0, c.r, c.g, c.b, uint8_t(float(c.a) * a)}; }

// A quad with a colour per corner (top-left, top-right, bottom-right, bottom-left).
void quad(Canvas& c, Vertex a, Vertex b, Vertex d, Vertex e, Blend blend = Blend::Alpha) {
    const Vertex q[6] = {a, b, d, a, d, e};
    c.draw(q, 6, 0, blend);
}
// A horizontal strip x0..x1, y0..y1 whose ends fade in over `fade` pixels.
void fadedStrip(Canvas& c, float x0, float x1, float y0, float y1, float fade, SDL_Color k) {
    const SDL_Color z{k.r, k.g, k.b, 0};
    quad(c, vx(x0, y0, z), vx(x0 + fade, y0, k), vx(x0 + fade, y1, k), vx(x0, y1, z));
    quad(c, vx(x0 + fade, y0, k), vx(x1 - fade, y0, k), vx(x1 - fade, y1, k), vx(x0 + fade, y1, k));
    quad(c, vx(x1 - fade, y0, k), vx(x1, y0, z), vx(x1, y1, z), vx(x1 - fade, y1, k));
}

}  // namespace

void VocalHighway::init(const Globals& g) {
    g_ = &g;
    rgbaOf(g, "vocal_highway_normal", normal_);
    rgbaOf(g, "vocal_highway_starpower", sp_);
    rgbaOf(g, "vocal_highway_death", death_);
    rgbaOf(g, "vocal_spoken_color", spoken_);
    rgbaOf(g, "vocal_fireball_color", fireball_);
    rgbaOf(g, "vocal_scrolling_lyric_rgba", lyric_);
    rgbaOf(g, "vocal_scrolling_word_highlight", lyricNow_);
    rgbaOf(g, "vocal_scrolling_lyric_after", lyricAfter_);
    if (const qb::Value* v = g.find(qbkey::key("vocal_gem_colors")); v && v->type == qb::Type::Array && v->arr && !v->arr->values.empty()) {
        const qb::Value& c0 = v->arr->values[0];
        if (c0.type == qb::Type::Array && c0.arr && c0.arr->values.size() >= 4)
            for (size_t i = 0; i < 4; ++i) gem_[i] = uint8_t(std::clamp(int(c0.arr->values[i].number()), 0, 255));
    }
    spanMs_ = numberOf(g, "vocal_scrolling_highway_timespan", spanMs_);
    fadeStart_ = numberOf(g, "vocals_scrolling_fade_start", fadeStart_);
    fadeEnd_ = numberOf(g, "vocals_scrolling_fade_end", fadeEnd_);
    fadeAlpha_ = numberOf(g, "vocals_scrolling_fade_alpha", fadeAlpha_);
    if (const qb::Value* v = g.find(qbkey::key("vocal_lyric_font_scale")); v && v->type == qb::Type::Pair) fontSx_ = v->f[0], fontSy_ = v->f[1];
    if (const qb::Value* v = g.find(qbkey::key("vocal_lyric_font")); v && v->key) font_ = v->key;
    if (!font_) font_ = qbkey::key("fontgrid_text_a3");
}

float VocalHighway::top() const {
    const qb::Value* n = g_ ? g_->find(qbkey::key("current_num_players")) : nullptr;
    return n && n->number() > 1 ? 0.0f : 430.0f;
}

void VocalHighway::draw(Canvas& c, const Chart& chart, const VocalPlayer& v, double now) const {
    const float H = top();
    // The bg: vocal_highway_normal / _starpower / _death (Star Power, near
    // failing) at the bg's alpha 0.3 [C data; the state's choice I].
    const auto& bg = v.starPowerActive() ? sp_ : v.health() < 0.333f ? death_ : normal_;
    c.fillRect(kBgX0, H + kBgY0, kBgX1 - kBgX0, kBgY1 - kBgY0, col(bg, 0.3f));
    // The lyric strip under it (lyric_bg_middle / _side at alpha 0.4; measured
    // 30 high, darkening white to 81: black at 0.68, the sides fading) [C data; measured].
    fadedStrip(c, kStripX0, kStripX1, H + kLyricY - 15, H + kLyricY + 15, kStripFade, SDL_Color{0, 0, 0, 173});
    // The outlines: a soft line (measured 144 / 86 / 50 grey on black over
    // three rows, the row above 60), border_rgba white, red when failing
    // (measured 144 0 0 in Xenia) [C data; the colour's trigger I].
    {
        const bool failing = v.health() < 0.333f;
        static constexpr float kRow[4] = {60, 144, 86, 50};
        for (const float ly : {kTopLineY, kBottomLineY})
            for (int r = 0; r < 4; ++r) {
                const auto a = uint8_t(kRow[r]);
                const SDL_Color k = failing ? SDL_Color{255, 0, 0, a} : SDL_Color{255, 255, 255, a};
                fadedStrip(c, kLineX0, kLineX1, H + ly - 2 + float(r), H + ly - 1 + float(r), kLineFade, k);
            }
    }
    const float pxPerMs = (1280.0f - kNowX) / spanMs_;
    auto xOf = [&](double t) { return kNowX + float(t - now) * pxPerMs; };
    // The pitches: the note scale's centre at the middle of the song's range,
    // 75 px over the range plus an octave (measured: 2.75 px a semitone, the
    // range 55 .. 70 centred at y 515.5 with the highway at 430) [C data dims; I: the C's mapping].
    const float mid = 0.5f * float(v.low() + v.high());
    const float pxPerSemi = kNoteH / float(std::max(1, v.high() - v.low()) + 12);
    auto yOf = [&](float pitch) { return H + kNoteY0 + kNoteH * 0.5f - (pitch - mid) * pxPerSemi; };
    const float x0 = kBgX0, x1 = 1280;
    // The phrase markers: 7 x (30 + the note scale's height), white rgba
    // [110 110 110 160], at the phrase's first note [C script vocals_create_phrase_marker;
    // measured: the band's height, y 467 .. 565].
    const auto& n = v.notes();
    const auto& P = v.phrases();
    for (const auto& ph : P) {
        const float x = xOf(ph.start);
        if (x < x0 - 4 || x > x1 + 4) continue;
        c.fillRect(x - 3.5f, H + kBgY0 + 3, 7, kBgY1 - kBgY0 - 6, SDL_Color{110, 110, 110, 160});
    }
    // The notes: tubes (vocal_highway_note_sung: 32 high, its tube measured 17
    // with 2 px edges in the gem colour at 0.9 and the inside at 0.38),
    // vocal_highway_note_spoken for talkies, slides slanted from the note
    // before to the note after (the sprite's skew), the gap to the next note of
    // the phrase a thin outline (vocal_highway_note_space) [C script
    // vocals_create_note; measured].
    const float half = 8.5f;
    auto tube = [&](float ax, float ay, float bx, float by, const std::array<uint8_t, 4>& k, float inside, float edge, float edgeW) {
        if (bx < x0 || ax > x1 || bx <= ax) return;
        const SDL_Color in = col(k, inside), ed = col(k, edge);
        if (inside > 0) quad(c, vx(ax, ay - half, in), vx(bx, by - half, in), vx(bx, by + half, in), vx(ax, ay + half, in));
        quad(c, vx(ax, ay - half, ed), vx(bx, by - half, ed), vx(bx, by - half + edgeW, ed), vx(ax, ay - half + edgeW, ed));
        quad(c, vx(ax, ay + half - edgeW, ed), vx(bx, by + half - edgeW, ed), vx(bx, by + half, ed), vx(ax, ay + half, ed));
    };
    auto pitchOf = [&](size_t i) -> float {  // a slide's ends: the pitches around it
        const VocalChartNote& k = n[i];
        if (k.pitch != VocalChartNote::kSlide) return float(k.pitch);
        return -1;
    };
    auto phraseOf = [&](int32_t t) {
        int idx = -1;
        for (size_t p = 0; p < P.size(); ++p)
            if (t >= P[p].start && t < P[p].end) idx = int(p);
        return idx;
    };
    // Each tube ends kGap px short of its time's end: two notes 230 ms apart
    // (67 px) show 58 px tubes 9 px apart [measured; vocal_space_width 5 does not match].
    constexpr float kGap = 9;
    for (size_t i = 0; i < n.size(); ++i) {
        const VocalChartNote& k = n[i];
        // A slide joins its neighbours with no gap (one bending tube, measured).
        const bool slideNext = (i + 1 < n.size() && n[i + 1].pitch == VocalChartNote::kSlide) || k.pitch == VocalChartNote::kSlide;
        const float ax = xOf(k.time), bx = std::max(ax + 2, xOf(k.time + k.length) - (slideNext ? 0 : kGap));
        if (bx < x0 && (i + 1 >= n.size() || xOf(n[i + 1].time) < x0)) continue;
        if (ax > x1) break;
        const bool talkie = k.pitch == VocalChartNote::kTalkie;
        const float sung = k.length > 0 ? std::min(1.0f, v.noteSung(i) / float(k.length)) : 0;
        float ay, by;
        if (k.pitch == VocalChartNote::kSlide) {
            const float pa = i > 0 ? pitchOf(i - 1) : -1, pb = i + 1 < n.size() ? pitchOf(i + 1) : -1;
            if (pa < 0 || pb < 0) continue;
            ay = yOf(pa), by = yOf(pb);
        } else {
            ay = by = talkie ? H + kNoteY0 + kNoteH * 0.5f : yOf(float(k.pitch));
        }
        tube(ax, ay, bx, by, talkie ? spoken_ : gem_, 0.38f + 0.3f * sung, 0.9f, 2);
        // The gap to the next note of the same phrase: the spacer outline
        // (notes back to back: the 9 px gap stays open).
        if (i + 1 < n.size() && !talkie) {
            const VocalChartNote& q = n[i + 1];
            if (q.pitch != VocalChartNote::kTalkie && xOf(q.time) - bx > kGap + 1 && phraseOf(k.time) >= 0 && phraseOf(k.time) == phraseOf(q.time)) {
                const float qy = q.pitch == VocalChartNote::kSlide ? by : yOf(float(q.pitch));
                tube(bx, by, xOf(q.time), qy, gem_, 0.06f, 0.5f, 1);
            }
        }
    }
    // The fireball: the singer's pitch at the now bar (vocal_fireball_bg in
    // vocal_fireball_color under a hot pink core, 64 x 32 at 0.55), hidden
    // when not singing [C data; the core's look measured: white centre, pink
    // glow, an orange rim, radius ~10].
    if (v.lastPitch() >= 0) {
        float p = v.lastPitch();
        const float target = v.targetPitch(now);
        if (target >= 0) {  // shown in the target's octave
            while (p - target > 6) p -= 12;
            while (target - p > 6) p += 12;
        } else {
            while (p > float(v.high())) p -= 12;
            while (p < float(v.low())) p += 12;
        }
        const float y = std::clamp(yOf(p), H + kBgY0 + 6, H + kBgY1 - 6);
        auto disc = [&](float r, SDL_Color in, SDL_Color out, Blend b) {
            constexpr int kSeg = 20;
            for (int s = 0; s < kSeg; ++s) {
                const float a0 = float(s) / kSeg * 6.2831853f, a1 = float(s + 1) / kSeg * 6.2831853f;
                const Vertex t[3] = {vx(kNowX, y, in), vx(kNowX + r * std::cos(a0), y + r * std::sin(a0), out),
                                     vx(kNowX + r * std::cos(a1), y + r * std::sin(a1), out)};
                c.draw(t, 3, 0, b);
            }
        };
        const SDL_Color rim = col(fireball_), pink{255, 120, 255, 255};
        // The tail: a short pink streak behind it.
        quad(c, vx(kNowX - 34, y - 2, SDL_Color{160, 40, 255, 0}), vx(kNowX, y - 6, SDL_Color{255, 120, 255, 200}),
             vx(kNowX, y + 6, SDL_Color{255, 120, 255, 200}), vx(kNowX - 34, y + 2, SDL_Color{160, 40, 255, 0}), Blend::Add);
        disc(11, rim, SDL_Color{rim.r, rim.g, rim.b, 0}, Blend::Alpha);
        disc(9, pink, SDL_Color{pink.r, pink.g, pink.b, 120}, Blend::Alpha);
        disc(5, SDL_Color{255, 255, 255, 255}, SDL_Color{255, 220, 255, 200}, Blend::Alpha);
    }
    // The lyrics: each word at its note's x on the lyric strip, just left
    // top, fontgrid_text_a3 at vocal_lyric_font_scale (0.55, 0.75) [C script
    // vocals_scrolling_create_lyric]; upcoming words in vocal_scrolling_lyric_rgba,
    // the phrase's words begun in vocal_scrolling_word_highlight, an earlier
    // phrase's in vocal_scrolling_lyric_after; left of the now bar a word fades
    // from vocals_scrolling_fade_start px to _end px behind it, to
    // vocals_scrolling_fade_alpha [C data; I: the fade's measure in px from the now bar].
    if (text_ && !chart.lyrics.empty()) {
        int cur = -1;  // the phrase under way, else the last one begun
        for (size_t p = 0; p < P.size(); ++p)
            if (double(P[p].start) <= now) cur = int(p);
        const auto& L = chart.lyrics;
        float lastEnd = -1e9f;  // a joined syllable follows the word before it
        for (size_t i = 0; i < L.size(); ++i) {
            const float x = xOf(L[i].time);
            if (x > x1) break;
            std::string w = qstr::text(L[i].text);
            const bool joined = !w.empty() && (w[0] == '=' || w[0] == '-');
            if (joined) w.erase(0, 1);
            if (w.empty()) continue;
            const float ww = width_ ? width_(font_, w, fontSy_, 0) * (fontSx_ / fontSy_) : float(w.size()) * 10.0f;
            // A word never runs into the one before: it starts after it (a
            // space after a whole word, none after a syllable joined by '=')
            // [I: the C's lyric spacing; the words sit at their notes' x in Xenia].
            const float space = joined ? 0.0f : (width_ ? width_(font_, " ", fontSy_, 0) * (fontSx_ / fontSy_) : 5.0f);
            const float tx = std::max(x, lastEnd + space);
            lastEnd = tx + ww;
            if (tx + ww < x0) continue;
            const int ph = phraseOf(L[i].time);
            std::array<uint8_t, 4> rgba = double(L[i].time) > now ? lyric_ : (ph >= 0 && ph == cur) ? lyricNow_ : lyricAfter_;
            if (tx < kNowX && double(L[i].time) <= now) {
                const float behind = kNowX - tx;
                const float f = std::clamp((behind - fadeStart_) / std::max(1.0f, fadeEnd_ - fadeStart_), 0.0f, 1.0f);
                rgba[3] = uint8_t(float(rgba[3]) * (1 - f + f * fadeAlpha_));
                if (!rgba[3]) continue;
            }
            text_(c, font_, w, tx, H + kLyricTextY, fontSy_, rgba, 0x11, Hud2D::TextStyle{0, fontSx_ / fontSy_, 0});
        }
    }
    // The last phrase's rating, for a second (vocal_phrase_qualities rgba)
    // over the band's middle [I: its place].
    if (v.lastQuality() >= 0 && now - v.lastRatedAt() < 1000 && text_) {
        const auto& q = v.qualities()[size_t(v.lastQuality())];
        const std::string word = q.text ? qstr::text(q.text) : std::string();
        if (!word.empty()) text_(c, font_, word, 640, H + kBgY0 + 6, 0.7f, q.rgba, 0x12, {});
    }
}
