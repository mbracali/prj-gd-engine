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

// The band's placement [I: GHWT's vocal highway sits across the top].
constexpr float kX0 = 40, kX1 = 1240, kY0 = 60, kY1 = 220, kNowX = 260, kLyricY = 232;

void rgbaOf(const Globals& g, const char* name, std::array<uint8_t, 4>& out) {
    const qb::Value* v = g.find(qbkey::key(name));
    if (!v || v->type != qb::Type::Array || !v->arr || v->arr->values.size() < 4) return;
    for (size_t i = 0; i < 4; ++i) out[i] = uint8_t(std::clamp(int(v->arr->values[i].number()), 0, 255));
}
SDL_Color col(const std::array<uint8_t, 4>& c, float a = 1) { return SDL_Color{c[0], c[1], c[2], uint8_t(float(c[3]) * a)}; }

}  // namespace

void VocalHighway::init(const Globals& g) {
    rgbaOf(g, "vocal_highway_normal", normal_);
    rgbaOf(g, "vocal_highway_starpower", sp_);
    rgbaOf(g, "vocal_highway_death", death_);
    rgbaOf(g, "vocal_spoken_color", spoken_);
    rgbaOf(g, "vocal_scrolling_lyric_rgba", lyric_);
    rgbaOf(g, "vocal_scrolling_word_highlight", lyricNow_);
    rgbaOf(g, "vocal_scrolling_lyric_after", lyricAfter_);
    if (const qb::Value* v = g.find(qbkey::key("vocal_gem_colors")); v && v->type == qb::Type::Array && v->arr && !v->arr->values.empty()) {
        const qb::Value& c0 = v->arr->values[0];
        if (c0.type == qb::Type::Array && c0.arr && c0.arr->values.size() >= 4)
            for (size_t i = 0; i < 4; ++i) gem_[i] = uint8_t(std::clamp(int(c0.arr->values[i].number()), 0, 255));
    }
    if (const qb::Value* v = g.find(qbkey::key("vocal_sung_note_height")); v && v->type != qb::Type::None) noteH_ = v->number();
    if (const qb::Value* v = g.find(qbkey::key("vocal_scrolling_highway_timespan")); v && v->type != qb::Type::None) spanMs_ = v->number();
    if (const qb::Value* v = g.find(qbkey::key("vocal_lyric_font")); v && v->key) font_ = v->key;
    if (!font_) font_ = qbkey::key("fontgrid_text_a3");
}

void VocalHighway::draw(Canvas& c, const Chart& chart, const VocalPlayer& v, double now) const {
    // The band: its colour by state (Star Power, near failing, normal), translucent [I: alpha].
    const auto& bg = v.starPowerActive() ? sp_ : v.health() < 0.333f ? death_ : normal_;
    c.fillRect(kX0, kY0, kX1 - kX0, kY1 - kY0, col(bg, 0.6f));
    c.fillRect(kNowX - 1, kY0, 3, kY1 - kY0, SDL_Color{255, 255, 255, 200});
    const float pxPerMs = (kX1 - kNowX) / spanMs_;
    const int lo = v.low() - 2, hi = v.high() + 2;
    auto yOf = [&](float pitch) { return kY1 - 10 - (pitch - float(lo)) / float(std::max(1, hi - lo)) * (kY1 - kY0 - 20); };
    auto xOf = [&](double t) { return kNowX + float(t - now) * pxPerMs; };
    // The notes (sung on pitch: brighter).
    const auto& n = v.notes();
    for (size_t i = 0; i < n.size(); ++i) {
        const VocalChartNote& k = n[i];
        const float x0 = xOf(k.time), x1 = xOf(k.time + k.length);
        if (x1 < kX0 || x0 > kX1) continue;
        const float a = std::clamp(x0, kX0, kX1), b = std::clamp(x1, kX0, kX1);
        if (k.pitch == VocalChartNote::kSlide) {
            // A slide: a line from the note before to the note after.
            if (i == 0 || i + 1 >= n.size()) continue;
            const VocalChartNote &p = n[i - 1], &q = n[i + 1];
            const float sx = xOf(p.time + p.length), ex = xOf(q.time), sy = yOf(float(p.pitch)), ey = yOf(float(q.pitch));
            const int steps = 12;
            for (int s = 0; s < steps; ++s) {
                const float f = float(s) / steps, x = sx + (ex - sx) * f;
                if (x < kX0 || x > kX1) continue;
                c.fillRect(x, sy + (ey - sy) * f - noteH_ * 0.25f, std::max(1.0f, (ex - sx) / steps), noteH_ * 0.5f, col(gem_, 0.8f));
            }
            continue;
        }
        const bool talkie = k.pitch == VocalChartNote::kTalkie;
        const float y = talkie ? (kY0 + kY1) * 0.5f : yOf(float(k.pitch));
        const float sung = k.length > 0 ? std::min(1.0f, v.noteSung(i) / float(k.length)) : 0;
        c.fillRect(a, y - noteH_ * 0.5f, std::max(2.0f, b - a), noteH_, col(talkie ? spoken_ : gem_, 0.55f + 0.45f * sung));
    }
    // The singer's pitch at the now line [I: an arrow; GHWT's own arrow sprite not read].
    if (v.lastPitch() >= 0) {
        float p = v.lastPitch();
        const float target = v.targetPitch(now);
        if (target >= 0) {  // shown in the target's octave
            while (p - target > 6) p -= 12;
            while (target - p > 6) p += 12;
        } else {
            while (p > float(hi)) p -= 12;
            while (p < float(lo)) p += 12;
        }
        const SDL_Color ac = v.onPitch() ? SDL_Color{255, 255, 255, 255} : SDL_Color{255, 160, 40, 255};
        const float y = std::clamp(yOf(p), kY0 + 4, kY1 - 4);
        for (int r = 0; r < 8; ++r) c.fillRect(kNowX - 16 + float(r) * 2, y - float(8 - r), 2, float(2 * (8 - r)), ac);
    }
    // The lyrics of the phrase under way (and the next one), the word being sung highlighted.
    if (text_ && !chart.lyrics.empty()) {
        const int ph = std::max(0, v.phraseAt(now) >= 0 ? v.phraseAt(now) : v.phraseAt(now + 1500));
        if (size_t(ph) < v.phrases().size()) {
            const auto& P = v.phrases()[size_t(ph)];
            std::string before, current, after;
            const auto& L = chart.lyrics;
            for (size_t i = 0; i < L.size(); ++i) {
                if (L[i].time < P.start || L[i].time >= P.end) continue;
                std::string w = qstr::text(L[i].text);
                // "=syl": a syllable of the word before [C data: the songs' .mid.qs, e.g. "po" "=lice"].
                const bool joined = !w.empty() && (w[0] == '=' || w[0] == '-');
                if (joined) w.erase(0, 1);
                if (!w.empty() && w.back() == '-') w.pop_back();
                const bool started = double(L[i].time) <= now;
                const bool nextStarted = i + 1 < L.size() && double(L[i + 1].time) <= now && L[i + 1].time < P.end;
                std::string& dst = !started ? after : nextStarted ? before : current;
                if (!dst.empty() && !joined) dst += ' ';
                dst += w;
            }
            const float scale = 0.55f;
            float x = kNowX - 40;
            auto put = [&](const std::string& s, const std::array<uint8_t, 4>& rgba) {
                if (s.empty()) return;
                text_(c, font_, s, x, kLyricY, scale, rgba, 0x11, {});
                x += (width_ ? width_(font_, s + " ", scale, 0) : float(s.size() + 1) * 14.0f * scale * 2);
            };
            put(before, lyricAfter_);
            put(current, lyricNow_);
            put(after, lyric_);
        }
    }
    // The last phrase's rating, for a second (vocal_phrase_qualities rgba).
    if (v.lastQuality() >= 0 && now - v.lastRatedAt() < 1000 && text_) {
        const auto& q = v.qualities()[size_t(v.lastQuality())];
        const std::string word = q.text ? qstr::text(q.text) : std::string();
        if (!word.empty()) text_(c, font_, word, (kX0 + kX1) * 0.5f, kY0 + 8, 0.7f, q.rgba, 0x21, {});
    }
}
