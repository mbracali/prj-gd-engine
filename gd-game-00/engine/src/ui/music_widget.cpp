// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// The main menu's jukebox card: a generated record sleeve (with its vinyl
// peeking out), the song, a progress bar, transport buttons and "GO TO
// QUICKPLAY!", and the MASTER volume (top right, in the header's row: the
// speaker mutes / unmutes, a click or a drag on the bar sets it, the wheel
// over it steps 5 %; the same "vol_master" as Options > Volume Mix). The
// music itself is audio/music_player.cpp.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <future>
#include <string>
#include <vector>

#include "app/app.h"
#include "app/registry.h"
#include "audio/music_player.h"
#include "audio/sfx.h"
#include "render/font.h"
#include "settings/settings.h"
#include "songs/library.h"
#include "ui/volume_slider.h"
#include "ui/widgets.h"

namespace gd00 {
namespace {

constexpr Color kCard(0.07f, 0.065f, 0.06f, 0.82f);
constexpr Color kCream = Color::hex(0xf2f0ea);
constexpr Color kDim = Color::hex(0xb8b2a6);
constexpr Color kOrange = Color::hex(0xf27a1a);
constexpr Color kGlow = Color::hex(0xf28a2e);
constexpr Color kInk = Color::hex(0x14110e);

uint32_t hashOf(const std::string& s) {
    uint32_t h = 2166136261u;
    for (unsigned char c : s) h = (h ^ c) * 16777619u;
    return h;
}

// Record-sleeve colours: warm, a bit faded, never too bright.
Color sleeveColor(const std::string& key) {
    static const unsigned kPalette[] = {0x8c2f1e, 0x2f5d62, 0xb5832a, 0x4a5a2b, 0x26385e, 0x5e2f4d,
                                        0xa04a1c, 0x2e4a3a, 0x4b4f80, 0x7a3326, 0x3d6b7a, 0x6b5a2e};
    return Color::hex(kPalette[hashOf(key) % (sizeof(kPalette) / sizeof(kPalette[0]))]);
}

std::string upper(std::string s) {
    for (char& c : s)
        if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    return s;
}

std::string clock(double s) {
    if (s < 0 || !std::isfinite(s)) s = 0;
    const int t = int(s);
    char b[16];
    std::snprintf(b, sizeof b, "%d:%02d", t / 60, t % 60);
    return b;
}

Color mul(Color c, float a) { return c.alpha(a); }

// Greedy word wrap of `text` into lines no wider than `w` at `size`.
std::vector<std::string> wrap(Font& f, const std::string& text, float size, float w) {
    std::vector<std::string> lines;
    std::string cur, word;
    auto flushWord = [&] {
        if (word.empty()) return;
        std::string tryLine = cur.empty() ? word : cur + " " + word;
        if (!cur.empty() && f.measure(tryLine, size) > w) {
            lines.push_back(cur);
            cur = word;
        } else {
            cur = tryLine;
        }
        word.clear();
    };
    for (char c : text) {
        if (c == ' ') flushWord();
        else word += c;
    }
    flushWord();
    if (!cur.empty()) lines.push_back(cur);
    return lines;
}

struct Button {
    Rect r;
    float hover = 0;  // animated 0..1
    bool hot = false;
};

class Jukebox : public MusicWidget {
public:
    explicit Jukebox(App& app) {
        static bool once = false;
        if (!once) {
            once = true;
            SongLibrary::get().start(app.options().discs, app.resDir());
            onShutdown([] { SongLibrary::get().stop(); });
        }
        MusicPlayer::get().start();
        autoStart_ = MusicPlayer::get().currentSong().empty();
    }
    ~Jukebox() override {
        // Leaving the main menu: fade the music out (it resumes with the next menu).
        MusicPlayer::get().setPaused(true);
        if (gfx_ && art_.valid()) gfx_->destroyImage(art_);
    }

    void update(App& app, float dt, const Rect& r) override {
        t_ += dt;
        auto& lib = SongLibrary::get();
        auto& mp = MusicPlayer::get();
        if (lib.revision() != rev_) {
            rev_ = lib.revision();
            count_ = int(lib.songs().size());
        }
        if (autoStart_ && t_ > 1.0f && count_ > 0) {
            autoStart_ = false;
            mp.next();
        }
        if (!autoStart_ && resumeOnShow_) {
            resumeOnShow_ = false;
            if (!mp.currentSong().empty() && mp.paused()) mp.setPaused(false);
        }
        const std::string key = mp.currentSong();
        if (key != shownKey_) {
            shownKey_ = key;
            info_ = SongInfo{};
            for (const auto& s : lib.songs())
                if (s.key == key) info_ = s;
            marquee_ = 0;
            songChange_ = 0;
            // The disc's own album art (Rock Band), loaded off the UI thread.
            artWanted_ = info_.hasDiscArt;
            if (artWanted_)
                artJob_ = std::async(std::launch::async, [key] {
                    CoverPixels p;
                    SongLibrary::get().cover(key, 256, p);
                    return p;
                });
        }
        songChange_ = std::min(1.f, songChange_ + dt * 2.5f);
        playing_ = !key.empty() && !mp.paused();
        playAmt_ = approach(playAmt_, playing_ ? 1.f : 0.f, dt, 0.12f);
        if (playing_) spin_ += dt * 2.2f;
        const float lvl = mp.level();
        level_ = approach(level_, std::min(1.f, lvl * 3.f), dt, lvl * 3.f > level_ ? 0.03f : 0.12f);
        marquee_ += dt;

        layout(r);
        const Pointer& p = app.pointer();
        Button* bs[] = {&prev_, &play_, &next_, &go_};
        for (Button* b : bs) {
            const bool was = b->hot;
            b->hot = (p.visible || p.touch) && b->r.contains(p.x, p.y);
            if (b->hot && !was && !p.touch) sfx(Sfx::Down);  // the hover sound (as on the menus)
            b->hover = approach(b->hover, b->hot ? 1.f : 0.f, dt, 0.05f);
        }
        updateVolume(app, dt, p);
        if (p.clicked && (prev_.hot || play_.hot || next_.hot || go_.hot)) sfx(Sfx::Select);
        if (p.clicked) {
            if (prev_.hot) previous();
            else if (play_.hot) togglePlay();
            else if (next_.hot) next();
            else if (go_.hot && onGoToQuickplay) onGoToQuickplay(currentSong());
        }
    }

    void prepare(App& app) override {
        Gfx& g = app.gfx();
        gfx_ = &g;
        if (!artWanted_ && art_.valid()) g.destroyImage(art_);
        if (artJob_.valid() && artJob_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            CoverPixels p = artJob_.get();
            if (art_.valid()) g.destroyImage(art_);
            if (artWanted_ && p.w > 0 && p.rgba.size() >= size_t(p.w) * size_t(p.h) * 4)
                art_ = g.createImage(p.w, p.h, p.rgba.data(), true);
        }
    }

    void draw(Gfx& g, const Rect& r, float a) override {
        if (a <= 0.001f) return;
        layout(r);
        Fonts& f = fonts();
        // card
        g.glow(r.x, r.y, r.w, r.h, 14, 28, Color(0, 0, 0, 0.55f * a));
        g.roundRect(r.x, r.y, r.w, r.h, 14, mul(kCard, kCard.a * a));
        g.roundRectOutline(r.x, r.y, r.w, r.h, 14, 1.5f, Color(1, 0.9f, 0.8f, 0.07f * a));
        g.rectGradientH(r.x + 18, r.y, r.w * 0.55f, 2.f, mul(kOrange, 0.95f * a), mul(kOrange, 0));
        g.setAdditive(true);
        g.glow(r.x + 18, r.y, r.w * 0.3f, 2.f, 1, 10, mul(kGlow, 0.25f * a));
        g.setAdditive(false);

        const auto& lib = SongLibrary::get();
        const bool none = shownKey_.empty();
        if (none) {
            drawEmpty(g, r, a, lib.scanning() || count_ > 0);
            drawVolume(g, a);
            return;
        }

        drawSleeve(g, a);

        // header: NOW PLAYING + equaliser
        const float tx = textX_, tw = r.x + r.w - 22 - textX_;
        TextStyle hs;
        hs.size = 17, hs.tracking = 0.16f, hs.color = mul(kOrange, a);
        const float hw =
            f.bold.draw(g, playing_ ? "NOW PLAYING" : (MusicPlayer::get().loading() ? "LOADING" : "PAUSED"), tx, r.y + 16, hs);
        drawEqualiser(g, tx + hw + 10, r.y + 16 + f.bold.capHeight(17) + 3, a);
        drawVolume(g, a);

        // title + artist line, marquee when too long
        const float slide = 1 - easeOutCubic(songChange_);
        const float ta = a * (1 - slide);
        TextStyle ts;
        ts.size = 34, ts.color = mul(kCream, ta);
        marqueeText(g, f.bold, info_.title.empty() ? shownKey_ : info_.title, tx + slide * 30, r.y + 34, tw, ts);
        TextStyle as;
        as.size = 23, as.color = mul(kDim, ta);
        std::string sub = info_.artist;
        const std::string game = gameDisplayName(info_.gameId);
        if (!game.empty()) sub += (sub.empty() ? "" : "  \xc2\xb7  ") + game;
        marqueeText(g, f.body, sub, tx + slide * 30, r.y + 71, tw, as);

        // progress
        auto& mp = MusicPlayer::get();
        const double el = mp.elapsed(), du = mp.duration();
        const float frac = du > 0 ? float(std::min(1.0, el / du)) : 0.f;
        const float by = r.y + 108, bw = tw;
        g.roundRect(tx, by, bw, 4, 2, Color(1, 1, 1, 0.12f * a));
        if (frac > 0) {
            g.roundRect(tx, by, std::max(4.f, bw * frac), 4, 2, mul(kOrange, a));
            g.setAdditive(true);
            g.glow(tx + bw * frac - 3, by - 1, 6, 6, 3, 8, mul(kGlow, 0.5f * a * (0.6f + 0.4f * playAmt_)));
            g.setAdditive(false);
            g.roundRect(tx + bw * frac - 5, by - 3, 10, 10, 5, mul(kCream, a));
        }
        TextStyle cs;
        cs.size = 18, cs.color = mul(kDim, 0.9f * a), cs.tracking = 0.04f;
        f.body.draw(g, clock(el), tx, by + 10, cs);
        cs.align = kRight;
        f.body.draw(g, du > 0 ? clock(du) : "--:--", tx + bw, by + 10, cs);

        // transport
        drawIconButton(g, prev_, "skip_previous", 34, a, false);
        drawIconButton(g, play_, playing_ ? "pause" : "play_arrow", 36, a, true);
        drawIconButton(g, next_, "skip_next", 34, a, false);
        drawPill(g, a);
    }

    void togglePlay() override { MusicPlayer::get().togglePause(); }
    void next() override { MusicPlayer::get().next(); }
    void previous() override { MusicPlayer::get().previous(); }
    std::string currentSong() const override { return MusicPlayer::get().currentSong(); }

private:
    void layout(const Rect& r) {
        sleeve_ = r.h - 36;
        sleeveX_ = r.x + 18, sleeveY_ = r.y + 18;
        textX_ = sleeveX_ + sleeve_ + 60;
        const float rowY = r.y + r.h - 18 - 44;
        float x = textX_ - 6;
        prev_.r = {x, rowY, 44, 44};
        play_.r = {x + 50, rowY - 2, 48, 48};
        next_.r = {x + 104, rowY, 44, 44};
        const float pw = 228, ph = 40;
        go_.r = {r.x + r.w - 22 - pw, rowY + 2, pw, ph};
        // The volume: the header's row, right; the title's row starts below it.
        volBarW_ = 112;
        volBarX_ = r.x + r.w - 22 - volBarW_ - 6;
        volCy_ = r.y + 24;
        volIcon_ = {volBarX_ - 34, volCy_ - 15, 30, 30};
        volRect_ = {volIcon_.x - 6, r.y + 6, r.x + r.w - 10 - (volIcon_.x - 6), 34};
    }

    void updateVolume(App& app, float dt, const Pointer& p) {
        const bool over = (p.visible || p.touch) && volRect_.contains(p.x, p.y);
        const bool onBar = over && p.x >= volBarX_ - 8;
        if (p.down && !volWasDown_ && onBar) volDrag_ = true;
        if (!p.down) volDrag_ = false;
        volWasDown_ = p.down;
        volHot_ = approach(volHot_, over || volDrag_ ? 1.f : 0.f, dt, 0.05f);
        volFlash_ = std::max(0.f, volFlash_ - dt * 2.f);
        int pct = settings().intValue("vol_master", 80);
        auto setPct = [&](int v) {
            v = std::clamp(v, 0, 100);
            if (v == pct) return;
            if (v > 0) unmuteTo_ = 0;
            settings().set("vol_master", std::to_string(v));
            sfx(v < pct ? Sfx::Up : Sfx::Down);  // heard at the new volume
            pct = v, volFlash_ = 1;
        };
        if (volDrag_ || (p.clicked && onBar)) setPct(volumeBarPercent(p.x, volBarX_, volBarW_));
        else if (p.clicked && over && p.x < volBarX_ - 8) {  // the speaker: mute / unmute
            if (pct > 0) {
                const int was = pct;
                setPct(0);
                unmuteTo_ = was;
            } else {
                setPct(unmuteTo_ > 0 ? unmuteTo_ : 80);
            }
        }
        if (over && p.wheel) {
            app.claimWheel();  // not Up / Down for the menu
            setPct((pct / 5 + (p.wheel > 0 ? 1 : -1)) * 5);
        }
    }

    void drawVolume(Gfx& g, float a) {
        Fonts& f = fonts();
        const int pct = settings().intValue("vol_master", 80);
        const float h = volHot_;
        const Color ic = lerp(mul(kDim, 0.9f), kGlow, h);
        if (h > 0.01f) {
            g.roundRect(volRect_.x, volRect_.y, volRect_.w, volRect_.h, volRect_.h * 0.5f, Color(1, 1, 1, 0.05f * h * a));
            // the percent, left of the speaker, while hovered
            TextStyle ps;
            ps.size = 18, ps.tracking = 0.04f, ps.align = kRight | kMiddle, ps.color = mul(kCream, h * a);
            f.bold.draw(g, volumePercentText(pct), volIcon_.x - 10, volCy_ + 1, ps);
        }
        const char* icon = pct <= 0 ? "volume_off" : pct < 34 ? "volume_mute" : pct < 67 ? "volume_down" : "volume_up";
        f.icons.draw(g, f.icon(icon), volIcon_.x + volIcon_.w * 0.5f, volCy_ + 12,
                     TextStyle{24, mul(ic, a), uint8_t(kCenter | kBaseline)});
        VolumeBarStyle bs;
        bs.trackH = 5, bs.knob = 8 + 6 * h, bs.hl = std::max(h, volFlash_), bs.alpha = a;
        drawVolumeBar(g, volBarX_, volCy_, volBarW_, float(pct) / 100.f, bs);
    }

    void drawEmpty(Gfx& g, const Rect& r, float a, bool scanning) {
        Fonts& f = fonts();
        TextStyle st;
        const float cy = r.y + r.h * 0.5f;
        // a record icon
        const float d = 96, cx = r.x + 36 + d * 0.5f;
        g.roundRect(cx - d / 2, cy - d / 2, d, d, d / 2, Color(0.02f, 0.02f, 0.02f, 0.9f * a));
        for (int i = 1; i <= 3; ++i) {
            const float rr = d / 2 - 6 - i * 7;
            g.roundRectOutline(cx - rr, cy - rr, rr * 2, rr * 2, rr, 1, Color(1, 1, 1, 0.06f * a));
        }
        g.roundRect(cx - 16, cy - 16, 32, 32, 16, mul(kOrange, 0.85f * a));
        g.roundRect(cx - 3, cy - 3, 6, 6, 3, mul(kInk, a));
        const float tx = cx + d / 2 + 28;
        if (scanning) {
            st.size = 32, st.color = mul(kCream, a), st.align = kLeft | kBaseline;
            const int dots = int(t_ * 2.5f) % 4;
            f.bold.draw(g, std::string("Looking for songs") + std::string(size_t(dots), '.'), tx, cy - 4, st);
            st.size = 22, st.color = mul(kDim, a), st.align = kLeft | kTop;
            f.body.draw(g, "Reading your discs, it takes a moment", tx, cy + 8, st);
        } else {
            st.size = 32, st.color = mul(kCream, a), st.align = kLeft | kBaseline;
            f.bold.draw(g, "No songs found", tx, cy - 4, st);
            st.size = 22, st.color = mul(kDim, a), st.align = kLeft | kTop;
            f.body.draw(g, "Add your discs in the Guitar Dream launcher", tx, cy + 8, st);
        }
    }

    void drawSleeve(Gfx& g, float a) {
        Fonts& f = fonts();
        const float s = sleeve_, x = sleeveX_, y = sleeveY_;
        const Color base = sleeveColor(shownKey_);
        // the vinyl, sliding out while playing
        const float d = s * 0.94f, out = 14 + 26 * playAmt_;
        const float cx = x + s * 0.5f + out, cy = y + s * 0.5f;
        g.glow(cx - d / 2, cy - d / 2, d, d, d / 2, 10, Color(0, 0, 0, 0.5f * a));
        g.roundRect(cx - d / 2, cy - d / 2, d, d, d / 2, Color(0.075f, 0.072f, 0.07f, a));
        g.roundRectOutline(cx - d / 2, cy - d / 2, d, d, d / 2, 1.5f, Color(1, 1, 1, 0.16f * a));
        for (int i = 0; i < 7; ++i) {
            const float rr = d / 2 - 6 - i * 5.5f;
            g.roundRectOutline(cx - rr, cy - rr, rr * 2, rr * 2, rr, 1, Color(1, 1, 1, (i % 2 ? 0.07f : 0.13f) * a));
        }
        // a sheen that turns with the record
        {
            const float sx = cx + std::cos(spin_ * 0.5f + 0.8f) * d * 0.28f, sy = cy + std::sin(spin_ * 0.5f + 0.8f) * d * 0.28f;
            g.setAdditive(true);
            g.glow(sx - 4, sy - 4, 8, 8, 4, 16, Color(1, 0.95f, 0.85f, 0.10f * a));
            g.setAdditive(false);
        }
        const float ld = d * 0.36f;
        const Color label = lerp(base, kCream, 0.25f);
        g.roundRect(cx - ld / 2, cy - ld / 2, ld, ld, ld / 2, mul(label, a));
        const float mx = cx + std::cos(spin_) * ld * 0.3f, my = cy + std::sin(spin_) * ld * 0.3f;
        g.roundRect(mx - 3, my - 3, 6, 6, 3, mul(kInk, 0.6f * a));
        g.roundRect(cx - 2.5f, cy - 2.5f, 5, 5, 2.5f, mul(kInk, a));
        // the sleeve
        g.glow(x, y, s, s, 4, 12, Color(0, 0, 0, 0.6f * a));
        g.rectGradient(x, y, s, s, mul(lerp(base, kCream, 0.08f), a), mul(lerp(base, kInk, 0.25f), a));
        if (art_.valid()) {  // the disc's own album art (Rock Band)
            g.image(art_, x, y, s, s, Color(1, 1, 1, a));
            g.rect(x, y, s, 1, Color(1, 1, 1, 0.12f * a));
            return;
        }
        g.rect(x + 8, y + 8, 3, s - 16, Color(1, 1, 1, 0.10f * a));  // a printed stripe
        g.pushClip(x, y, s, s);
        // title: bold caps, as large as fits in 3 lines
        const float pad = 18, w = s - pad - 12;
        const std::string title = upper(info_.title.empty() ? shownKey_ : info_.title);
        float size = 30;
        std::vector<std::string> lines;
        for (; size >= 14; size -= 2) {
            lines = wrap(f.bold, title, size, w);
            bool fits = lines.size() <= 3;
            for (auto& l : lines) fits = fits && f.bold.measure(l, size) <= w;
            if (fits) break;
        }
        if (lines.size() > 3) lines.resize(3);
        TextStyle ts;
        ts.size = size, ts.color = mul(kCream, 0.96f * a);
        float ty = y + 14;
        for (auto& l : lines) {
            f.bold.draw(g, l, x + pad, ty, ts);
            ty += size * 0.92f;
        }
        TextStyle as;
        as.size = 15, as.color = mul(kCream, 0.7f * a), as.tracking = 0.08f, as.align = kLeft | kBaseline;
        const std::string artist = upper(info_.artist);
        while (as.size > 11 && f.body.measure(artist, as.size, as.tracking) > w) as.size -= 1;
        f.body.draw(g, artist, x + pad, y + s - 14, as);
        g.popClip();
        g.rect(x, y, s, 1, Color(1, 1, 1, 0.12f * a));
    }

    void drawEqualiser(Gfx& g, float x, float baseY, float a) {
        const float h = 15;
        for (int i = 0; i < 4; ++i) {
            const float wob = 0.5f + 0.5f * std::sin(t_ * (7.f + i * 2.3f) + i * 1.7f) * std::sin(t_ * (3.1f + i) + i);
            const float v = playAmt_ * (0.25f + 0.75f * std::clamp(level_ * (0.6f + 0.6f * wob), 0.f, 1.f));
            const float bh = 2 + (h - 2) * v;
            g.rect(x + i * 6, baseY - bh, 4, bh, mul(kOrange, (0.5f + 0.5f * playAmt_) * a));
        }
    }

    void marqueeText(Gfx& g, Font& font, const std::string& text, float x, float y, float w, TextStyle st) {
        const float tw = font.measure(text, st.size, st.tracking);
        g.pushClip(x, y - 4, w, st.size * 1.3f);
        if (tw <= w) {
            font.draw(g, text, x, y, st);
        } else {
            const float gap = 60, loop = tw + gap, speed = 40;
            const float wait = 2.0f;  // hold the start before scrolling
            const float cycle = wait + loop / speed;
            const float tt = std::fmod(marquee_, cycle);
            const float off = tt < wait ? 0 : (tt - wait) * speed;
            font.draw(g, text, x - off, y, st);
            font.draw(g, text, x - off + loop, y, st);
        }
        g.popClip();
        if (tw > w) {  // soft edges
            g.rectGradientH(x, y - 4, 14, st.size * 1.3f, mul(Color(0.07f, 0.065f, 0.06f, 1), st.color.a * 0.8f), mul(kCard, 0));
            g.rectGradientH(x + w - 24, y - 4, 24, st.size * 1.3f, mul(kCard, 0), mul(Color(0.07f, 0.065f, 0.06f, 1), st.color.a * 0.8f));
        }
    }

    void drawIconButton(Gfx& g, const Button& b, const char* icon, float size, float a, bool primary) {
        Fonts& f = fonts();
        const float cx = b.r.x + b.r.w * 0.5f, cy = b.r.y + b.r.h * 0.5f, h = b.hover;
        TextStyle st;
        st.size = size, st.align = kCenter | kMiddle;
        if (primary) {
            const float d = b.r.w;
            g.setAdditive(true);
            g.glow(b.r.x, b.r.y, d, d, d / 2, 10 + 8 * h, mul(kGlow, (0.25f + 0.45f * h) * a));
            g.setAdditive(false);
            g.roundRect(b.r.x, b.r.y, d, d, d / 2, mul(lerp(kOrange, kGlow, h), a));
            st.color = mul(kInk, a);
        } else {
            if (h > 0.01f) {
                g.setAdditive(true);
                g.glow(b.r.x + 6, b.r.y + 6, b.r.w - 12, b.r.h - 12, (b.r.w - 12) / 2, 12, mul(kGlow, 0.45f * h * a));
                g.setAdditive(false);
            }
            st.color = mul(lerp(kCream, kGlow, h), a);
        }
        f.icons.draw(g, f.icon(icon), cx, cy + size * 0.5f, TextStyle{st.size, st.color, uint8_t(kCenter | kBaseline)});
    }

    void drawPill(Gfx& g, float a) {
        Fonts& f = fonts();
        const Rect& r = go_.r;
        const float h = go_.hover;
        if (h > 0.01f) {
            g.setAdditive(true);
            g.glow(r.x, r.y, r.w, r.h, r.h / 2, 16, mul(kGlow, 0.5f * h * a));
            g.setAdditive(false);
        }
        g.roundRect(r.x, r.y, r.w, r.h, r.h / 2, mul(kOrange, h * a));
        g.roundRectOutline(r.x, r.y, r.w, r.h, r.h / 2, 2, mul(kOrange, a));
        const Color fg = lerp(kCream, kInk, h);
        TextStyle ts;
        ts.size = 22, ts.color = mul(fg, a), ts.tracking = 0.06f, ts.align = kLeft | kMiddle;
        const std::string label = "GO TO QUICKPLAY!";
        const float iconW = 26, gap = 8, tw = f.bold.measure(label, 22, 0.06f);
        const float x0 = r.x + (r.w - iconW - gap - tw) * 0.5f, cy = r.y + r.h * 0.5f;
        f.icons.draw(g, f.icon("queue_music"), x0 + iconW * 0.5f, cy + 13, TextStyle{26, mul(fg, a), uint8_t(kCenter | kBaseline)});
        f.bold.draw(g, label, x0 + iconW + gap, cy, ts);
    }

    float t_ = 0, marquee_ = 0, songChange_ = 1, playAmt_ = 0, spin_ = 0, level_ = 0;
    int rev_ = -1, count_ = 0;
    bool autoStart_ = true, playing_ = false, resumeOnShow_ = true;
    std::string shownKey_;
    Image art_;  // the shown song's album art, when its disc has some
    std::future<CoverPixels> artJob_;
    bool artWanted_ = false;
    Gfx* gfx_ = nullptr;
    SongInfo info_;
    float sleeve_ = 164, sleeveX_ = 0, sleeveY_ = 0, textX_ = 0;
    Button prev_, play_, next_, go_;
    // the volume (layout(): the header's row, right)
    Rect volRect_, volIcon_;
    float volBarX_ = 0, volBarW_ = 112, volCy_ = 0, volHot_ = 0, volFlash_ = 0;
    bool volDrag_ = false, volWasDown_ = false;
    int unmuteTo_ = 0;  // the volume before the speaker muted it
};

}  // namespace

std::unique_ptr<MusicWidget> MusicWidget::create(App& app) { return std::make_unique<Jukebox>(app); }

}  // namespace gd00
