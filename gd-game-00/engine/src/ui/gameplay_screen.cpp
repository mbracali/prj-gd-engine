// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Playing a song: the tilted, see-through highway (res/highway), the notes
// (res/notes, res/drums) standing on it, the rules (game/rules.*: Guitar Hero
// III guitar / bass, Rock Band 1 drums), the HUD (score, multiplier, Star
// Power / Overdrive, rock meter), the pause menu and the results.
//
// Star Power / Overdrive on: every note turns the accent orange. At the top
// multiplier (4x, 6x on bass) the highway takes an orange tint, still see-through.
//
// Dev aids: GD00_AUTOPLAY=1 plays perfectly (screenshots).
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "app/app.h"
#include "app/screen.h"
#include "audio/music_player.h"
#include "audio/sfx.h"
#include "audio/song_player.h"
#include "core/math.h"
#include "game/rules.h"
#include "input/pads.h"
#include "render/font.h"
#include "ui/gameplay.h"

namespace gd00 {

namespace {

using Ctl = gi::Control;

constexpr unsigned kOrange = 0xf27a1a, kOrangeHi = 0xffa24a, kCream = 0xf2f0ea;
constexpr unsigned kGuitarLane[5] = {0x2fbf4a, 0xe0332e, 0xf2c81f, 0x2f7fe0, 0xf27a1a};
// Drums, left to right: red, yellow, blue, green (lane bits 1..4); the kick spans them.
constexpr unsigned kDrumLane[4] = {0xe0332e, 0xf2c81f, 0x2f7fe0, 0x2fbf4a};
constexpr unsigned kKickColor = 0xf27a1a;

constexpr double kLeadIn = 3.0;  // seconds of silence before the song
constexpr float kStrikeY = 930;  // the strike line (flat highway space)
constexpr float kLength = 3600;  // the highway's flat length
constexpr float kHighwayW = 640;

double aheadFor(Difficulty d) {
    switch (d) {
        case Difficulty::Easy: return 2.0;
        case Difficulty::Medium: return 1.75;
        case Difficulty::Hard: return 1.5;
        default: return 1.3;
    }
}

Color mix(Color a, Color b, float t) { return lerp(a, b, t); }

class GameplayScreen : public Screen {
public:
    GameplayScreen(App& app, PlaySession s) : app_(app), s_(std::move(s)) {
        track_ = &s_.chart->track(s_.part, s_.difficulty);
        drums_ = s_.part == Part::Drums;
        lanes_ = drums_ ? 4 : 5;
        if (const char* a = std::getenv("GD00_AUTOPLAY"); a && *a && *a != '0') autoplay_ = true;
        wasMusicPaused_ = MusicPlayer::get().paused();
        MusicPlayer::get().setPaused(true);
        pads().setMenuInput(false);
        begin(std::move(s_.stems));
    }
    ~GameplayScreen() override {
        player_.stop();
        pads().setMenuInput(true);
        if (!wasMusicPaused_) MusicPlayer::get().setPaused(false);
        Gfx& g = app_.gfx();
        for (Image* i : {&highway_, &noteBase_, &noteOver_, &hopoBase_, &hopoOver_, &padBase_, &padOver_, &kickBase_, &kickOver_})
            g.destroyImage(*i);
    }

    void prepare(App& app) override {
        if (loaded_) return;
        loaded_ = true;
        Gfx& g = app.gfx();
        const std::string r = app.resDir();
        highway_ = g.loadImage(r + "/highway/gd00_highway.png");
        noteBase_ = g.loadImage(r + "/notes/gd00_note_base.png");
        noteOver_ = g.loadImage(r + "/notes/gd00_note_overlay.png");
        hopoBase_ = g.loadImage(r + "/notes/gd00_hopo_base.png");
        hopoOver_ = g.loadImage(r + "/notes/gd00_hopo_overlay.png");
        padBase_ = g.loadImage(r + "/drums/gd00_drum_pad_base.png");
        padOver_ = g.loadImage(r + "/drums/gd00_drum_pad_overlay.png");
        kickBase_ = g.loadImage(r + "/drums/gd00_drum_kick_base.png");
        kickOver_ = g.loadImage(r + "/drums/gd00_drum_kick_overlay.png");
    }

    bool opaque() const override { return true; }
    bool finished() const override { return closing_ && fade_ <= 0; }

    std::vector<LegendItem> legend() const override {
        if (phase_ == Phase::Paused) return {{Action::Confirm, "SELECT"}, {Action::Back, "RESUME"}};
        if (phase_ == Phase::Results && resultsT_ > 1.2f) return {{Action::Confirm, "SELECT"}};
        return {};
    }

    // ------------------------------------------------------------ flow

    void update(App& app, float dt) override {
        (void)app;
        t_ += dt;
        fade_ = closing_ ? std::max(0.f, fade_ - dt * 3) : std::min(1.f, fade_ + dt * 2.5f);
        if (closing_) return;

        now_ = player_.time();
        if (phase_ == Phase::Playing) {
            PlayInput in = autoplay_ ? botInput() : readInput();
            if (startEdge_) pause();
            if (phase_ == Phase::Playing) {
                rules_->update(now_, in);
                held_ = drums_ ? 0 : in.frets;
                if (drums_) drumHits(in.hits);
                for (const PlayEvent& e : rules_->takeEvents()) onEvent(e);
                player_.setPartGain(s_.part, rules_->stemOn() ? 1.f : 0.12f);
                const double end = std::max(s_.chart->length, 0.0) + 1.5;
                if (now_ > end && (player_.ended() || player_.duration() <= 0 || now_ > player_.duration() + 0.5)) showResults(false);
                if (rules_->stats().failed) failT_ += dt;
                if (failT_ > 0) {
                    player_.setVolume(std::max(0.f, 1 - failT_));
                    if (failT_ > 1.4f) showResults(true);
                }
            }
        }
        if (phase_ == Phase::Results) resultsT_ += dt;

        // Animations.
        const PlayStats& st = rules_->stats();
        const bool top = st.baseMultiplier() >= st.maxMultiplier;
        accent_ = approach(accent_, top ? 1.f : 0.f, dt, 0.18f);
        spGlow_ = approach(spGlow_, st.active ? 1.f : 0.f, dt, 0.12f);
        shownScore_ = shownScore_ + (double(st.score) - shownScore_) * std::min(1.0, double(dt) * 12);
        for (float& f : flash_) f = std::max(0.f, f - dt * 4.f);
        kickFlash_ = std::max(0.f, kickFlash_ - dt * 4.f);
        missFlash_ = std::max(0.f, missFlash_ - dt * 3.f);
        spBurst_ = std::max(0.f, spBurst_ - dt * 1.6f);
        multBump_ = std::max(0.f, multBump_ - dt * 3.f);
        if (toastT_ > 0) toastT_ -= dt;
    }

    void onAction(App& app, Action a) override {
        (void)app;
        if (closing_) return;
        switch (phase_) {
            case Phase::Playing:
                if (a == Action::Back || a == Action::Start) pause();
                break;
            case Phase::Paused:
                if (a == Action::Up || a == Action::Down) {
                    const int n = 3;
                    menuSel_ = (menuSel_ + (a == Action::Up ? n - 1 : 1)) % n;
                    sfx(a == Action::Up ? Sfx::Up : Sfx::Down);
                } else if (a == Action::Back || a == Action::Start) {
                    resume();
                } else if (a == Action::Confirm) {
                    if (menuSel_ == 0) resume();
                    else if (menuSel_ == 1) restart();
                    else quit();
                }
                break;
            case Phase::Results:
                if (resultsT_ < 1.2f) break;
                if (a == Action::Up || a == Action::Down) {
                    menuSel_ ^= 1;
                    sfx(a == Action::Up ? Sfx::Up : Sfx::Down);
                } else if (a == Action::Confirm) {
                    if (menuSel_ == 0) restart();
                    else quit();
                } else if (a == Action::Back) {
                    quit();
                }
                break;
        }
    }

    void begin(std::unique_ptr<SongStems> stems) {
        rules_ = PlayRules::make(s_.part, *track_, s_.chart->beats);
        std::string err;
        if (stems) player_.start(std::move(stems), kLeadIn, err);
        else player_.start(nullptr, kLeadIn, err);
        phase_ = Phase::Playing;
        prevFrets_ = 0, prevStrum_ = prevSp_ = prevStart_ = true;  // nothing held counts until released
        prevDrums_ = 0x1f;
        failT_ = 0;
        shownScore_ = 0;
        toastT_ = 0;
        sfx(Sfx::GameStart);
    }

    void pause() {
        if (phase_ != Phase::Playing) return;
        phase_ = Phase::Paused;
        menuSel_ = 0;
        player_.setPaused(true);
        pads().setMenuInput(true);
        sfx(Sfx::Select);
    }
    void resume() {
        phase_ = Phase::Playing;
        player_.setPaused(false);
        pads().setMenuInput(false);
        prevStrum_ = prevSp_ = prevStart_ = true;
        sfx(Sfx::Back);
    }
    void restart() {
        std::string err;
        rules_ = PlayRules::make(s_.part, *track_, s_.chart->beats);
        player_.setVolume(1);
        player_.restart(kLeadIn, err);
        phase_ = Phase::Playing;
        pads().setMenuInput(false);
        prevStrum_ = prevSp_ = prevStart_ = true;
        prevDrums_ = 0x1f;
        failT_ = 0, shownScore_ = 0, toastT_ = 0, resultsT_ = 0;
        sfx(Sfx::GameStart);
    }
    void quit() {
        sfx(Sfx::Back);
        player_.stop();
        closing_ = true;
    }
    void showResults(bool failed) {
        if (phase_ == Phase::Results) return;
        phase_ = Phase::Results;
        failed_ = failed;
        resultsT_ = 0;
        menuSel_ = failed ? 0 : 1;
        player_.stop();
        pads().setMenuInput(true);
        sfx(failed ? Sfx::Fail : Sfx::Win);
    }

    // ------------------------------------------------------------ input

    PlayInput readInput() {
        PlayInput in;
        const std::string id = pads().playerDevice(s_.player);
        startEdge_ = false;
        if (id.empty()) return in;
        Pads& p = pads();
        const bool start = p.controlDown(id, Ctl::Start) || p.controlDown(id, Ctl::GuitarStart);
        startEdge_ = start && !prevStart_;
        prevStart_ = start;
        const bool spDown = p.controlDown(id, Ctl::Select) || p.controlDown(id, Ctl::GuitarSelect) || p.controlValue(id, Ctl::Gyro) > 0.6f;
        in.sp = spDown && !prevSp_;
        prevSp_ = spDown;
        if (drums_) {
            uint8_t d = 0;
            if (p.controlDown(id, Ctl::Kick)) d |= kKick;
            if (p.controlDown(id, Ctl::DrumRed)) d |= 2;
            if (p.controlDown(id, Ctl::DrumYellow) || p.controlDown(id, Ctl::CymbalYellow)) d |= 4;
            if (p.controlDown(id, Ctl::DrumBlue) || p.controlDown(id, Ctl::CymbalBlue)) d |= 8;
            if (p.controlDown(id, Ctl::DrumGreen) || p.controlDown(id, Ctl::CymbalGreen)) d |= 16;
            in.hits = uint8_t(d & ~prevDrums_);
            prevDrums_ = d;
            return in;
        }
        static constexpr Ctl frets[5] = {Ctl::Green, Ctl::Red, Ctl::Yellow, Ctl::Blue, Ctl::Orange};
        for (int i = 0; i < 5; ++i)
            if (p.controlDown(id, frets[i])) in.frets |= uint8_t(1u << i);
        const bool up = p.controlDown(id, Ctl::StrumUp), down = p.controlDown(id, Ctl::StrumDown);
        const bool strum = up || down;
        // Either direction pressed anew is a strum (a flick from up to down too).
        in.strum = (up && !prevUp_) || (down && !prevDown_);
        prevUp_ = up, prevDown_ = down;
        prevStrum_ = strum;
        in.whammy = p.controlValue(id, Ctl::Whammy);
        return in;
    }

    // Perfect play for screenshots: the notes' frets in the window, a strum on each.
    PlayInput botInput() {
        PlayInput in;
        startEdge_ = false;
        const auto& notes = track_->notes;
        while (botNext_ < notes.size() && notes[botNext_].time < now_ - 0.05) ++botNext_;
        if (botNext_ < notes.size()) {
            const Note& n = notes[botNext_];
            if (drums_) {
                if (n.time <= now_) in.hits = n.lanes, ++botNext_;
            } else {
                if (n.time <= now_ + 0.02) {
                    in.frets = n.lanes;
                    if (n.time <= now_) in.strum = true, botFrets_ = n.lanes, ++botNext_;
                }
            }
        }
        if (!drums_) {
            // Hold sustains.
            for (size_t i = botNext_; i-- > 0 && i + 8 > botNext_;) {
                const Note& n = notes[i];
                if (n.length > 0 && n.time + n.length > now_) in.frets |= n.lanes;
            }
            if (!in.frets) in.frets = 0;
            in.whammy = 0.5f + 0.5f * std::sin(float(now_) * 18);
        }
        in.sp = rules_->stats().energy >= 0.5f && !rules_->stats().active;
        return in;
    }

    void drumHits(uint8_t hits) {
        for (int l = 1; l < 5; ++l)
            if (hits & (1u << l)) flash_[l - 1] = std::max(flash_[l - 1], 0.35f);
        if (hits & kKick) kickFlash_ = std::max(kickFlash_, 0.35f);
    }

    void onEvent(const PlayEvent& e) {
        switch (e.kind) {
            case PlayEvent::Hit:
                for (int l = 0; l < 5; ++l) {
                    if (!(e.lanes & (1u << l))) continue;
                    if (drums_) {
                        if (l == 0) kickFlash_ = 1;
                        else flash_[l - 1] = 1;
                    } else {
                        flash_[l] = 1;
                    }
                }
                streakToast();
                break;
            case PlayEvent::Miss:
            case PlayEvent::Overstrum: missFlash_ = 1; break;
            case PlayEvent::PhraseDone: toast(drums_ ? "OVERDRIVE +" : "STAR POWER +", 0.9f); break;
            case PlayEvent::SpReady: toast(drums_ ? "OVERDRIVE READY!" : "STAR POWER READY!", 1.6f); break;
            case PlayEvent::SpOn:
                spBurst_ = 1;
                toast(drums_ ? "OVERDRIVE!" : "STAR POWER!", 1.4f);
                sfx(Sfx::Confirm2);
                break;
            case PlayEvent::MultUp: multBump_ = 1; break;
            default: break;
        }
    }

    void streakToast() {
        const int s = rules_->stats().streak;
        if (s > 0 && (s == 50 || (s % 100 == 0))) toast(std::to_string(s) + " NOTE STREAK!", 1.4f);
    }
    void toast(std::string s, float secs) { toast_ = std::move(s), toastT_ = secs, toastLen_ = secs; }

    // ------------------------------------------------------------ geometry

    float cx() const { return app_.gfx().canvasW() * 0.5f; }
    float laneW() const { return kHighwayW / float(lanes_); }
    float laneX(int lane) const { return cx() - kHighwayW * 0.5f + (float(lane) + 0.5f) * laneW(); }
    double ahead() const { return aheadFor(s_.difficulty); }
    float yOf(double t) const { return kStrikeY - float((t - now_) / ahead()) * kLength; }
    Mat4 tilt() const { return tiltTransform(cx(), kStrikeY, 0, -1.0f, 1650); }
    Vec2 proj(float x, float y) const { return projectPoint(tilt(), x, y); }
    // A sprite standing at (x, y) on the highway, `w` flat units wide: where and how wide it shows.
    void billboard(float x, float y, float w, Vec2& at, float& sw) const {
        at = proj(x, y);
        const Vec2 l = proj(x - w * 0.5f, y), r = proj(x + w * 0.5f, y);
        sw = r.x - l.x;
    }

    // ------------------------------------------------------------ draw

    void draw(App& app, Gfx& g) override {
        (void)app;
        const float a = easeOutCubic(fade_);
        const float W = g.canvasW(), H = g.canvasH();
        // The cover wall stays faintly behind, dimmed.
        g.rect(0, 0, W, H, Color(0.025f, 0.022f, 0.02f, 0.86f * a));
        g.glow(W * 0.5f - 500, H * 0.35f, 1000, 400, 200, 300, Color::hex(kOrange, 0.05f * a + 0.10f * accent_ * a), 1.f);

        drawHighway(g, a);
        drawStrike(g, a);
        drawNotes(g, a);
        drawEffects(g, a);
        drawHud(g, a);
        if (phase_ == Phase::Paused) drawPause(g, a);
        if (phase_ == Phase::Results) drawResults(g, a);
    }

    void drawHighway(Gfx& g, float a) {
        g.setTransform(tilt());
        const float x0 = cx() - kHighwayW * 0.5f;
        const float near = kStrikeY + 150, far = kStrikeY - kLength;
        // See-through, with an orange tint at the top multiplier.
        Color tint = mix(Color(0.50f, 0.50f, 0.55f, 0.62f), Color(0.95f, 0.50f, 0.16f, 0.62f), accent_);
        tint = mix(tint, Color(0.85f, 0.55f, 0.25f, 0.62f), spGlow_ * 0.4f);
        tint.a *= a;
        // A faint backing under the see-through highway: orange at the top multiplier.
        Color back = mix(Color(0.10f, 0.10f, 0.115f, 0.50f), Color(0.55f, 0.24f, 0.05f, 0.42f), accent_);
        g.rect(x0, far, kHighwayW, near - far, back.alpha(a));
        if (highway_.valid()) {
            const float tileH = kHighwayW * float(highway_.h) / float(highway_.w);
            // Scrolls with the song: a tile's phase from the song time.
            const float scroll = std::fmod(float(now_ / ahead()) * kLength, tileH);
            const float u1 = drums_ ? 0.8f : 1.f;  // drums: four of its five lanes, stretched
            for (float yb = near + scroll; yb > far;) {
                float yt = yb - tileH;
                float v0 = 0, v1 = 1;
                float top = std::max(yt, far), bot = std::min(yb, near + 0.f);
                if (bot > top) {
                    v0 = (top - yt) / tileH, v1 = (bot - yt) / tileH;
                    g.image(highway_, x0, top, kHighwayW, bot - top, tint, 0, v0, u1, v1);
                }
                yb = yt;
            }
        } else {
            g.rect(x0, far, kHighwayW, near - far, tint);
        }
        // Beat lines.
        for (const Beat& b : s_.chart->beats) {
            const float y = yOf(b.time);
            if (y > near) continue;
            if (y < far) break;
            g.rect(x0, y - (b.bar ? 4 : 2), kHighwayW, b.bar ? 8 : 4, Color::hex(kCream, (b.bar ? 0.30f : 0.12f) * a));
        }
        // Drum fills asking for Overdrive.
        if (drums_)
            for (size_t f = 0; f < track_->fills.size(); ++f) {
                if (!rules_->fillShown(int(f))) continue;
                const Span& s = track_->fills[f];
                const float yt = yOf(s.end), yb = yOf(s.start);
                if (yb < far || yt > near) continue;
                g.rect(x0, std::max(yt, far), kHighwayW, std::min(yb, near) - std::max(yt, far), Color::hex(kOrange, 0.16f * a));
                g.rect(x0, yt - 5, kHighwayW, 10, Color::hex(kOrangeHi, 0.8f * a));
            }
        // Rails, glowing orange at the top multiplier.
        const Color rail = mix(Color::hex(kCream, 0.55f), Color::hex(kOrangeHi, 0.95f), std::max(accent_, spGlow_)).alpha(a);
        g.rect(x0 - 10, far, 10, near - far, rail);
        g.rect(x0 + kHighwayW, far, 10, near - far, rail);
        if (accent_ > 0.01f || spGlow_ > 0.01f) {
            g.setAdditive(true);
            const Color gl = Color::hex(kOrange, 0.35f * std::max(accent_, spGlow_) * a);
            g.glow(x0 - 10, far, 10, near - far, 5, 40, gl);
            g.glow(x0 + kHighwayW, far, 10, near - far, 5, 40, gl);
            g.setAdditive(false);
        }
        // Sustains (on the highway's surface).
        for (size_t i = firstVisible(); i < track_->notes.size(); ++i) {
            const Note& n = track_->notes[i];
            if (yOf(n.time) < far) break;
            if (n.length <= 0 || drums_) continue;
            const NoteView& v = rules_->notes()[i];
            const double from = v.hitLanes ? std::max(now_, n.time) : n.time;
            const double cut = v.sustainCut >= 0 ? v.sustainCut : 1e9;
            const float yb = std::min(near, yOf(from)), yt = std::max(far, yOf(n.time + n.length));
            if (yb <= yt) continue;
            const bool dead = v.missed || v.sustainCut >= 0;
            const bool live = v.sustaining;
            for (int l = 0; l < 5; ++l) {
                if (!(n.lanes & (1u << l))) continue;
                Color c = noteColor(l, n.phrase >= 0, false);
                if (dead) c = Color(0.35f, 0.33f, 0.31f, 0.7f);
                const float wob = live ? 3.f * std::sin(t_ * 40 + float(l)) : 0.f;
                const float w = live ? 26 : 20;
                g.rect(laneX(l) - w * 0.5f + wob, yt, w, yb - yt, c.alpha(a * (dead ? 0.6f : 0.9f)));
                if (live) {
                    g.setAdditive(true);
                    g.glow(laneX(l) - w * 0.5f, yt, w, yb - yt, 8, 26, c.alpha(0.5f * a));
                    g.setAdditive(false);
                }
                (void)cut;
            }
        }
        // The far end fades into the dark.
        g.rectGradient(x0 - 12, far, kHighwayW + 24, 520, Color(0.025f, 0.022f, 0.02f, a), Color(0.025f, 0.022f, 0.02f, 0));
        g.resetTransform();
    }

    size_t firstVisible() const {
        const auto& n = track_->notes;
        const double t0 = now_ - 0.25 * ahead();
        return size_t(std::lower_bound(n.begin(), n.end(), t0, [](const Note& x, double t) { return x.time + x.length < t && x.time < t; }) - n.begin());
    }

    Color laneColor(int lane) const { return Color::hex(drums_ ? (lane == 0 ? kKickColor : kDrumLane[lane - 1]) : kGuitarLane[lane]); }

    // Star Power on: every note is orange. A phrase's notes shine whiter.
    Color noteColor(int lane, bool phrase, bool forDrums) const {
        (void)forDrums;
        if (spGlow_ > 0.5f) return Color::hex(kOrange);
        Color c = laneColor(lane);
        if (phrase) c = mix(c, Color(1, 1, 1, 1), 0.55f + 0.15f * std::sin(t_ * 6));
        return c;
    }

    void sprite(Gfx& g, const Image& base, const Image& over, float x, float y, float w, Color c, float a) {
        Vec2 at;
        float sw;
        billboard(x, y, w, at, sw);
        const float sh = sw * float(std::max(1, base.h)) / float(std::max(1, base.w));
        if (base.valid()) g.image(base, at.x - sw * 0.5f, at.y - sh * 0.62f, sw, sh, c.alpha(a));
        if (over.valid()) g.image(over, at.x - sw * 0.5f, at.y - sh * 0.62f, sw, sh, Color(1, 1, 1, a));
    }

    void drawStrike(Gfx& g, float a) {
        // A bright bar across, then the targets standing on it.
        g.setTransform(tilt());
        const float x0 = cx() - kHighwayW * 0.5f;
        g.rect(x0, kStrikeY - 6, kHighwayW, 12, Color::hex(kCream, 0.55f * a));
        if (drums_ && kickFlash_ > 0) {
            g.setAdditive(true);
            g.glow(x0, kStrikeY - 10, kHighwayW, 20, 10, 50, Color::hex(kKickColor, 0.6f * kickFlash_ * a));
            g.setAdditive(false);
        }
        g.resetTransform();
        for (int l = 0; l < lanes_; ++l) {
            const int lane = drums_ ? l + 1 : l;
            const bool held = drums_ ? flash_[l] > 0.2f : (held_ & (1u << l)) != 0;
            Color c = laneColor(lane);
            Color body = held ? c : mix(Color(0.08f, 0.08f, 0.09f, 1), c, 0.28f);
            if (drums_) sprite(g, padBase_, padOver_, laneX(l), kStrikeY, laneW() * 0.86f, body, a * 0.95f);
            else sprite(g, noteBase_, noteOver_, laneX(l), kStrikeY, laneW() * 0.86f, body, a * 0.95f);
        }
    }

    void drawNotes(Gfx& g, float a) {
        const auto& notes = track_->notes;
        const auto& views = rules_->notes();
        const float far = kStrikeY - kLength;
        size_t first = firstVisible(), last = first;
        while (last < notes.size() && yOf(notes[last].time) > far) ++last;
        // Far to near: the nearer notes on top.
        for (size_t i = last; i-- > first;) {
            const Note& n = notes[i];
            const NoteView& v = views[i];
            if (v.hidden) continue;
            const float y = yOf(n.time);
            if (y > kStrikeY + 140) continue;
            const float fadeIn = std::clamp((y - far - 120) / 480.f, 0.f, 1.f);
            const bool phrase = n.phrase >= 0;
            if (drums_) {
                if ((n.lanes & kKick) && !(v.hitLanes & kKick)) {
                    Color c = noteColor(0, phrase, true);
                    if (v.missed) c = Color(0.3f, 0.28f, 0.27f, 1);
                    sprite(g, kickBase_, kickOver_, cx(), y, kHighwayW * 0.98f, c, a * fadeIn * (v.missed ? 0.6f : 1.f));
                }
                for (int l = 1; l < 5; ++l) {
                    if (!(n.lanes & (1u << l)) || (v.hitLanes & (1u << l))) continue;
                    Color c = noteColor(l, phrase, true);
                    if (v.missed) c = Color(0.3f, 0.28f, 0.27f, 1);
                    sprite(g, padBase_, padOver_, laneX(l - 1), y, laneW() * 0.9f, c, a * fadeIn * (v.missed ? 0.6f : 1.f));
                }
                continue;
            }
            if (v.hitLanes) continue;
            for (int l = 0; l < 5; ++l) {
                if (!(n.lanes & (1u << l))) continue;
                Color c = noteColor(l, phrase, false);
                if (v.missed) c = Color(0.3f, 0.28f, 0.27f, 1);
                const float w = laneW() * (n.hopo ? 0.84f : 0.92f);
                sprite(g, n.hopo ? hopoBase_ : noteBase_, n.hopo ? hopoOver_ : noteOver_, laneX(l), y, w, c, a * fadeIn * (v.missed ? 0.6f : 1.f));
                if (phrase && spGlow_ < 0.5f && !v.missed) {
                    Vec2 at;
                    float sw;
                    billboard(laneX(l), y, w, at, sw);
                    g.setAdditive(true);
                    g.glow(at.x - sw * 0.4f, at.y - sw * 0.2f, sw * 0.8f, sw * 0.3f, sw * 0.15f, sw * 0.3f, Color::hex(kCream, 0.25f * a * fadeIn));
                    g.setAdditive(false);
                }
            }
        }
    }

    void drawEffects(Gfx& g, float a) {
        g.setAdditive(true);
        for (int l = 0; l < lanes_; ++l) {
            const float f = flash_[l];
            if (f <= 0) continue;
            Vec2 at;
            float sw;
            billboard(laneX(l), kStrikeY, laneW(), at, sw);
            const Color c = spGlow_ > 0.5f ? Color::hex(kOrangeHi) : laneColor(drums_ ? l + 1 : l);
            const float h = sw * (0.6f + 1.4f * f);
            g.glow(at.x - sw * 0.3f, at.y - h, sw * 0.6f, h, sw * 0.3f, sw * 0.5f, c.alpha(0.55f * f * a), 1.f);
            g.glow(at.x - sw * 0.45f, at.y - sw * 0.2f, sw * 0.9f, sw * 0.3f, sw * 0.2f, sw * 0.3f, Color(1, 1, 1, 0.5f * f * a), 1.f);
        }
        if (spBurst_ > 0) {
            const float r = 900 * (1 - spBurst_) + 120;
            const Vec2 c = proj(cx(), kStrikeY);
            g.glow(c.x - r, c.y - r * 0.4f, 2 * r, r * 0.8f, r * 0.4f, 120, Color::hex(kOrange, 0.5f * spBurst_ * a));
        }
        g.setAdditive(false);
        if (missFlash_ > 0) {
            const float W = g.canvasW();
            g.rectGradientH(0, 0, 160, g.canvasH(), Color(0.8f, 0.1f, 0.08f, 0.22f * missFlash_ * a), Color(0.8f, 0.1f, 0.08f, 0));
            g.rectGradientH(W - 160, 0, 160, g.canvasH(), Color(0.8f, 0.1f, 0.08f, 0), Color(0.8f, 0.1f, 0.08f, 0.22f * missFlash_ * a));
        }
    }

    // ------------------------------------------------------------ HUD

    void drawHud(Gfx& g, float a) {
        Fonts& f = fonts();
        const PlayStats& st = rules_->stats();
        const Vec2 sl = proj(cx() - kHighwayW * 0.5f, kStrikeY), sr = proj(cx() + kHighwayW * 0.5f, kStrikeY);

        // Left of the strike line: the score, the multiplier and the streak.
        const float lx = sl.x - 70;
        TextStyle ts;
        ts.align = kRight | kBaseline;
        ts.size = 64, ts.color = Color::hex(kCream, a);
        char buf[64];
        std::snprintf(buf, sizeof buf, "%lld", (long long)std::llround(shownScore_));
        f.title.draw(g, buf, lx, sl.y - 190, ts);
        ts.size = 22, ts.tracking = 0.2f, ts.color = Color::hex(kCream, 0.5f * a);
        f.bold.draw(g, "SCORE", lx, sl.y - 256, ts);

        // The multiplier badge: a ring filling toward the next step.
        const float mx = lx - 230, my = sl.y - 60, mr = 50 * (1 + 0.15f * multBump_);
        const bool top = st.baseMultiplier() >= st.maxMultiplier;
        const Color ring = st.active ? Color::hex(kOrange) : top ? Color::hex(kOrangeHi) : Color::hex(kCream);
        g.roundRect(mx - mr, my - mr, 2 * mr, 2 * mr, mr, Color(0.05f, 0.045f, 0.04f, 0.9f * a));
        const int segs = 10;
        for (int k = 0; k < segs; ++k) {
            const float ang = -1.5708f + 6.2832f * (float(k) + 0.5f) / segs;
            const bool on = top || float(k) < st.multiplierProgress * segs - 0.01f;
            const float rx = mx + std::cos(ang) * (mr + 10), ry = my + std::sin(ang) * (mr + 10);
            g.roundRect(rx - 5, ry - 5, 10, 10, 5, (on ? ring : Color(1, 1, 1, 0.15f)).alpha(a));
        }
        g.roundRectOutline(mx - mr, my - mr, 2 * mr, 2 * mr, mr, 3, ring.alpha(0.8f * a));
        if (st.active || top) {
            g.setAdditive(true);
            g.glow(mx - mr, my - mr, 2 * mr, 2 * mr, mr, 30, Color::hex(kOrange, 0.4f * a));
            g.setAdditive(false);
        }
        TextStyle ms;
        ms.align = kCenter | kMiddle, ms.size = 48 * (1 + 0.15f * multBump_), ms.color = ring.alpha(a);
        std::snprintf(buf, sizeof buf, "%dx", st.multiplier);
        f.title.draw(g, buf, mx, my + 2, ms);
        ts.align = kRight | kBaseline, ts.size = 30, ts.tracking = 0.05f, ts.color = Color::hex(kCream, 0.85f * a);
        std::snprintf(buf, sizeof buf, "%d", st.streak);
        f.bold.draw(g, buf, lx, sl.y - 76, ts);
        ts.size = 18, ts.tracking = 0.2f, ts.color = Color::hex(kCream, 0.45f * a);
        f.bold.draw(g, "STREAK", lx, sl.y - 46, ts);

        // Right of the strike line: Star Power / Overdrive and the rock meter.
        const float rx = sr.x + 60, ry = sl.y - 320;
        const float bw = 26, bh = 300;
        g.roundRect(rx, ry, bw, bh, 8, Color(0.05f, 0.045f, 0.04f, 0.9f * a));
        const float e = std::clamp(st.energy, 0.f, 1.f);
        const Color ec = st.active ? Color::hex(kOrangeHi) : e >= 0.5f ? Color::hex(kOrange) : Color::hex(kOrange, 0.65f);
        g.roundRect(rx + 4, ry + 4 + (bh - 8) * (1 - e), bw - 8, (bh - 8) * e, 5, ec.alpha(a));
        for (int k = 1; k < 4; ++k) g.rect(rx + 2, ry + bh * float(k) / 4, bw - 4, 2, Color(0, 0, 0, 0.6f * a));
        if (e >= 0.5f || st.active) {
            g.setAdditive(true);
            g.glow(rx, ry + bh * (1 - e), bw, bh * e, 8, 24 + 10 * std::sin(t_ * 6), Color::hex(kOrange, 0.4f * a));
            g.setAdditive(false);
        }
        TextStyle ls;
        ls.align = kCenter | kTop, ls.size = 16, ls.tracking = 0.15f, ls.color = Color::hex(kCream, 0.5f * a);
        f.bold.draw(g, drums_ ? "OD" : "SP", rx + bw * 0.5f, ry + bh + 10, ls);

        const float qx = rx + 52;
        g.roundRect(qx, ry, bw, bh, 8, Color(0.05f, 0.045f, 0.04f, 0.9f * a));
        g.rectGradient(qx + 4, ry + 4, bw - 8, bh - 8, Color(0.18f, 0.75f, 0.3f, 0.55f * a), Color(0.85f, 0.15f, 0.1f, 0.55f * a));
        const float ny = ry + 4 + (bh - 8) * (1 - st.rock);
        g.roundRect(qx - 6, ny - 5, bw + 12, 10, 5, Color::hex(kCream, a));
        f.bold.draw(g, "ROCK", qx + bw * 0.5f, ry + bh + 10, ls);

        // The song across the top, and how far in.
        const float W = g.canvasW();
        const double len = std::max(1.0, std::max(s_.chart->length, player_.duration()));
        const float prog = float(std::clamp(now_ / len, 0.0, 1.0));
        g.rect(0, 0, W, 4, Color(1, 1, 1, 0.08f * a));
        g.rect(0, 0, W * prog, 4, Color::hex(kOrange, 0.9f * a));
        const float intro = float(std::clamp(1.0 - (now_ - 2.0) / 1.0, 0.0, 1.0));
        const float cardA = a * std::max(intro, 0.35f);
        TextStyle tt;
        tt.align = kLeft | kBaseline, tt.size = 40, tt.color = Color::hex(kCream, cardA);
        f.title.draw(g, s_.song.title, 64, 86, tt);
        tt.size = 26, tt.color = Color::hex(kCream, 0.6f * cardA);
        std::string sub = s_.song.artist + "  ·  " + partName(s_.part) + " " + difficultyName(s_.difficulty);
        f.body.draw(g, sub, 64, 124, tt);
        g.rect(46, 52, 6, 76, Color::hex(kOrange, cardA));

        // Count-in.
        if (now_ < 0 && phase_ == Phase::Playing) {
            const int n = int(std::ceil(-now_));
            if (n <= 3) {
                const float k = float(-now_ - std::floor(-now_));
                TextStyle cs;
                cs.align = kCenter | kMiddle, cs.size = 150 + 60 * (1 - k), cs.color = Color::hex(kCream, a * k);
                f.title.draw(g, std::to_string(n), W * 0.5f, 430, cs);
                if (n != lastCount_) {
                    lastCount_ = n;
                    sfx(n == 1 ? Sfx::Count2 : Sfx::Count1);
                }
            }
        }

        // Toasts.
        if (toastT_ > 0) {
            const float k = std::clamp(toastT_ / 0.25f, 0.f, 1.f) * std::clamp((toastLen_ - toastT_) / 0.12f, 0.f, 1.f);
            TextStyle os;
            os.align = kCenter | kMiddle, os.size = 58, os.tracking = 0.04f, os.color = Color::hex(kOrangeHi, a * k);
            const float y = 300 - 20 * (1 - k);
            os.glow = 0.35f;
            os.color = Color::hex(kOrange, 0.6f * a * k);
            f.title.draw(g, toast_, W * 0.5f, y, os);
            os.glow = 0;
            os.color = Color::hex(kCream, a * k);
            f.title.draw(g, toast_, W * 0.5f, y, os);
        }
        if (autoplay_) {
            TextStyle bs;
            bs.align = kRight | kBaseline, bs.size = 22, bs.tracking = 0.2f, bs.color = Color::hex(kOrange, 0.8f * a);
            f.bold.draw(g, "AUTOPLAY", W - 64, 70, bs);
        }
    }

    void panel(Gfx& g, float x, float y, float w, float h, float a) {
        g.glow(x, y, w, h, 18, 60, Color(0, 0, 0, 0.6f * a));
        g.roundRect(x, y, w, h, 18, Color(0.075f, 0.07f, 0.065f, 0.97f * a));
        g.roundRectOutline(x, y, w, h, 18, 2, Color(1, 1, 1, 0.06f * a));
    }

    void menuRows(Gfx& g, const std::vector<std::string>& rows, float x, float y, float w, float a) {
        Fonts& f = fonts();
        for (size_t i = 0; i < rows.size(); ++i) {
            const bool sel = int(i) == menuSel_;
            const float ry = y + float(i) * 74;
            if (sel) {
                g.glow(x, ry, w, 60, 12, 26, Color::hex(kOrange, 0.35f * a));
                g.roundRect(x, ry, w, 60, 12, Color::hex(kOrange, a));
            } else {
                g.roundRect(x, ry, w, 60, 12, Color(1, 1, 1, 0.05f * a));
            }
            TextStyle st;
            st.align = kCenter | kMiddle, st.size = 30, st.tracking = 0.12f;
            st.color = sel ? Color(0.08f, 0.06f, 0.05f, a) : Color::hex(kCream, 0.8f * a);
            f.bold.draw(g, rows[i], x + w * 0.5f, ry + 31, st);
        }
    }

    void drawPause(Gfx& g, float a) {
        const float W = g.canvasW(), H = g.canvasH();
        g.rect(0, 0, W, H, Color(0, 0, 0, 0.55f * a));
        const float pw = 520, ph = 380, px = (W - pw) * 0.5f, py = (H - ph) * 0.5f - 20;
        panel(g, px, py, pw, ph, a);
        Fonts& f = fonts();
        TextStyle st;
        st.align = kCenter | kBaseline, st.size = 54, st.color = Color::hex(kCream, a);
        f.title.draw(g, "PAUSED", W * 0.5f, py + 86, st);
        menuRows(g, {"RESUME", "RESTART", "QUIT"}, px + 50, py + 130, pw - 100, a);
    }

    void drawResults(Gfx& g, float a) {
        const float W = g.canvasW(), H = g.canvasH();
        const float k = easeOutCubic(std::clamp(resultsT_ / 0.6f, 0.f, 1.f));
        g.rect(0, 0, W, H, Color(0, 0, 0, 0.6f * a * k));
        const float pw = 900, ph = 640, px = (W - pw) * 0.5f, py = (H - ph) * 0.5f - 20 + 40 * (1 - k);
        const float pa = a * k;
        panel(g, px, py, pw, ph, pa);
        Fonts& f = fonts();
        const PlayStats& st = rules_->stats();
        TextStyle hs;
        hs.align = kLeft | kBaseline, hs.size = 26, hs.tracking = 0.25f, hs.color = Color::hex(failed_ ? 0xe0332e : kOrange, pa);
        f.bold.draw(g, failed_ ? "SONG FAILED" : "SONG COMPLETE", px + 56, py + 70, hs);
        hs.size = 46, hs.tracking = 0, hs.color = Color::hex(kCream, pa);
        f.title.draw(g, s_.song.title, px + 56, py + 124, hs);
        hs.size = 26, hs.color = Color::hex(kCream, 0.55f * pa);
        f.body.draw(g, s_.song.artist + "  ·  " + partName(s_.part) + " " + difficultyName(s_.difficulty), px + 56, py + 162, hs);

        // Score, count-up.
        const float c = std::clamp((resultsT_ - 0.3f) / 0.9f, 0.f, 1.f);
        char buf[64];
        std::snprintf(buf, sizeof buf, "%lld", (long long)std::llround(double(st.score) * easeOutCubic(c)));
        TextStyle ss;
        ss.align = kLeft | kBaseline, ss.size = 96, ss.color = Color::hex(kCream, pa);
        f.title.draw(g, buf, px + 56, py + 290, ss);
        // Stars from the score against the chart's base score.
        const int stars = starsOf(st);
        for (int s = 0; s < 5; ++s) {
            const bool on = s < stars && !failed_;
            const float sx = px + pw - 56 - float(5 - s) * 62, sy = py + 220;
            TextStyle is;
            is.align = kCenter | kMiddle, is.size = 56, is.color = (on ? Color::hex(kOrange) : Color(1, 1, 1, 0.12f)).alpha(pa);
            f.icons.draw(g, f.icon("star"), sx + 28, sy + 30, is);
        }
        const int pct = st.total > 0 ? int(std::lround(100.0 * st.hit / st.total)) : 0;
        struct Fact {
            const char* label;
            std::string value;
        };
        const Fact facts[4] = {{"NOTES HIT", std::to_string(pct) + "%"},
                               {"BEST STREAK", std::to_string(st.bestStreak)},
                               {drums_ ? "OVERDRIVE PHRASES" : "STAR POWER PHRASES", std::to_string(st.phrasesHit) + " / " + std::to_string(track_->phrases.size())},
                               {"MISSED", std::to_string(st.missed + st.overstrums)}};
        for (int i = 0; i < 4; ++i) {
            const float fx = px + 56 + float(i) * 200, fy = py + 340;
            g.roundRect(fx, fy, 184, 96, 12, Color(1, 1, 1, 0.045f * pa));
            TextStyle l;
            l.align = kLeft | kBaseline, l.size = 16, l.tracking = 0.15f, l.color = Color::hex(kCream, 0.5f * pa);
            f.bold.draw(g, facts[i].label, fx + 16, fy + 32, l);
            l.size = 40, l.tracking = 0, l.color = Color::hex(kCream, pa);
            f.title.draw(g, facts[i].value, fx + 16, fy + 80, l);
        }
        if (resultsT_ > 1.2f) {
            const float ma = pa * std::clamp((resultsT_ - 1.2f) / 0.3f, 0.f, 1.f);
            menuRows(g, {"RETRY", "CONTINUE"}, px + 56, py + 470, 380, ma);
        }
    }

    int starsOf(const PlayStats& st) const {
        const double base = double(st.total) * (drums_ ? 25 : 50);
        if (base <= 0) return 3;
        const double r = double(st.score) / base;
        return r >= 2.8 ? 5 : r >= 2.0 ? 4 : r >= 1.2 ? 3 : r >= 0.6 ? 2 : 1;
    }

    enum class Phase { Playing, Paused, Results };

    App& app_;
    PlaySession s_;
    const Track* track_ = nullptr;
    bool drums_ = false;
    int lanes_ = 5;
    bool autoplay_ = false;
    bool wasMusicPaused_ = true;
    bool loaded_ = false;
    Image highway_, noteBase_, noteOver_, hopoBase_, hopoOver_, padBase_, padOver_, kickBase_, kickOver_;

    SongPlayer player_;
    std::unique_ptr<PlayRules> rules_;
    Phase phase_ = Phase::Playing;
    double now_ = -kLeadIn;
    float t_ = 0, fade_ = 0;
    bool closing_ = false, failed_ = false;
    float failT_ = 0, resultsT_ = 0;
    int menuSel_ = 0;

    // input edges
    uint8_t prevFrets_ = 0, prevDrums_ = 0, held_ = 0;
    bool prevStrum_ = false, prevUp_ = true, prevDown_ = true, prevSp_ = true, prevStart_ = true, startEdge_ = false;
    size_t botNext_ = 0;
    uint8_t botFrets_ = 0;

    // effects
    float flash_[5] = {};
    float kickFlash_ = 0, missFlash_ = 0, spBurst_ = 0, multBump_ = 0;
    float accent_ = 0, spGlow_ = 0;
    double shownScore_ = 0;
    std::string toast_;
    float toastT_ = 0, toastLen_ = 1;
    int lastCount_ = 0;
};

}  // namespace

std::unique_ptr<Screen> makeGameplayScreen(App& app, PlaySession session) {
    return std::make_unique<GameplayScreen>(app, std::move(session));
}

}  // namespace gd00
