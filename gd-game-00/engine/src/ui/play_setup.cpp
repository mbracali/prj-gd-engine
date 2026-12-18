// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Before a song: the song's card, the player's part (guitar / bass / drums,
// the ones its chart has) and difficulty, then PLAY. The chart and the stems
// are read on a worker thread while the player chooses.
#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <mutex>
#include <thread>

#include "app/app.h"
#include "app/screen.h"
#include "audio/sfx.h"
#include "core/math.h"
#include "input/pads.h"
#include "render/font.h"
#include "songs/library.h"
#include "ui/gameplay.h"
#include "ui/widgets.h"

namespace gd00 {

namespace {

constexpr unsigned kOrange = 0xf27a1a, kCream = 0xf2f0ea;

// The last choices, kept for the next song.
Part gLastPart = Part::Guitar;
Difficulty gLastDiff = Difficulty::Medium;
bool gChosen = false;

struct Loaded {
    std::mutex m;
    std::atomic<bool> done{false};
    bool ok = false;
    std::string error;
    std::shared_ptr<Chart> chart;
    std::unique_ptr<SongStems> stems;
    CoverPixels cover;
};

class PlaySetupScreen : public Screen {
public:
    PlaySetupScreen(App& app, const SongInfo& song) : app_(app), song_(song), ld_(std::make_shared<Loaded>()) {
        if (!gChosen) {
            const std::string dev = pads().playerDevice(0);
            if (!dev.empty() && pads().instrument(dev) == gi::InstrumentType::Drums) gLastPart = Part::Drums;
        }
        part_ = gLastPart, diff_ = gLastDiff;
        auto ld = ld_;
        const std::string key = song.key;
        worker_ = std::thread([ld, key] {
            auto chart = std::make_shared<Chart>();
            std::string err;
            const bool ok = SongLibrary::get().chart(key, *chart, &err);
            auto stems = ok ? SongLibrary::get().openStems(key) : nullptr;
            CoverPixels px;
            SongLibrary::get().cover(key, 512, px);
            std::lock_guard<std::mutex> lk(ld->m);
            ld->ok = ok, ld->error = err, ld->chart = std::move(chart), ld->stems = std::move(stems), ld->cover = std::move(px);
            ld->done = true;
        });
        autostart_ = std::getenv("GD00_PLAY_AUTOSTART") != nullptr;
    }
    ~PlaySetupScreen() override {
        if (worker_.joinable()) worker_.join();
        app_.gfx().destroyImage(cover_);
    }

    void prepare(App& app) override {
        if (!ready_ && ld_->done.load()) {
            std::lock_guard<std::mutex> lk(ld_->m);
            ready_ = true;
            if (ld_->cover.w > 0) cover_ = app.gfx().createImage(ld_->cover.w, ld_->cover.h, ld_->cover.rgba.data());
            if (ld_->ok) {
                // Keep the chosen part if the song has it, else the first it has.
                if (!has(part_))
                    for (Part p : {Part::Guitar, Part::Bass, Part::Drums})
                        if (has(p)) {
                            part_ = p;
                            break;
                        }
                // Dev aids (screenshots): GD00_PLAY_PART=guitar|bass|drums, GD00_PLAY_DIFF=easy..expert.
                if (const char* e = std::getenv("GD00_PLAY_PART"); e && *e) {
                    const std::string v = e;
                    const Part want = v == "drums" ? Part::Drums : v == "bass" ? Part::Bass : Part::Guitar;
                    if (has(want)) part_ = want;
                }
                if (const char* e = std::getenv("GD00_PLAY_DIFF"); e && *e) {
                    const std::string v = e;
                    diff_ = v == "easy" ? Difficulty::Easy : v == "medium" ? Difficulty::Medium : v == "hard" ? Difficulty::Hard : Difficulty::Expert;
                }
                fixDifficulty();
                sfx(Sfx::LoadData);
            } else {
                sfx(Sfx::BadChoice);
            }
        }
    }

    bool finished() const override { return (closing_ && anim_ <= 0) || started_; }

    std::vector<LegendItem> legend() const override {
        if (!ready_ || !ld_->ok) return {{Action::Back, "BACK"}};
        return {{Action::Confirm, "PLAY"}, {Action::Back, "BACK"}};
    }

    void update(App& app, float dt) override {
        t_ += dt;
        anim_ = closing_ ? std::max(0.f, anim_ - dt * 4) : std::min(1.f, anim_ + dt * 3.5f);
        if (autostart_ && ready_ && ld_->ok && t_ > 0.8f && !started_) start(app);
        // The mouse (only while on top): hover picks a row, click acts; a click
        // outside the panel goes back (also while the song is loading).
        const Pointer& p = app.pointer();
        if (closing_ || started_ || app.top() != this || !p.visible) return;
        if (p.clicked && !panel_.contains(p.x, p.y)) {
            onAction(app, Action::Back);
            return;
        }
        if (!ready_ || !ld_->ok) return;
        for (int r = 0; r < 3; ++r) {
            if (!rows_[r].contains(p.x, p.y)) continue;
            if (p.moved && sel_ != r) {
                sfx(r < sel_ ? Sfx::Up : Sfx::Down);
                sel_ = r;
            }
            if (p.clicked) {
                sel_ = r;
                if (r == 2) start(app);
                else step(p.x > rows_[r].x + rows_[r].w * 0.5f ? 1 : -1);
            }
            break;
        }
    }

    void onAction(App& app, Action a) override {
        if (closing_ || started_) return;
        if (a == Action::Back) {
            sfx(Sfx::Back);
            closing_ = true;
            return;
        }
        if (!ready_ || !ld_->ok) return;
        switch (a) {
            case Action::Up: sel_ = (sel_ + 2) % 3, sfx(Sfx::Up); break;
            case Action::Down: sel_ = (sel_ + 1) % 3, sfx(Sfx::Down); break;
            case Action::Left: step(-1); break;
            case Action::Right: step(1); break;
            case Action::Confirm:
            case Action::Start:
                if (sel_ == 2 || a == Action::Start) start(app);
                else sel_ = 2, sfx(Sfx::Down);
                break;
            default: break;
        }
    }

    bool has(Part p) const { return ld_->chart && ld_->chart->has(p); }
    bool hasDiff(Difficulty d) const { return ld_->chart && !ld_->chart->track(part_, d).empty(); }
    void fixDifficulty() {
        if (hasDiff(diff_)) return;
        for (int d = int(Difficulty::Expert); d >= 0; --d)
            if (hasDiff(Difficulty(d))) {
                diff_ = Difficulty(d);
                return;
            }
    }

    void step(int dir) {
        if (sel_ == 0) {
            int p = int(part_);
            for (int k = 0; k < 3; ++k) {
                p = (p + dir + 3) % 3;
                if (has(Part(p))) break;
            }
            if (Part(p) == part_) return sfx(Sfx::BadChoice);
            part_ = Part(p);
            fixDifficulty();
        } else if (sel_ == 1) {
            int d = int(diff_);
            for (int k = 0; k < 4; ++k) {
                d = std::clamp(d + dir, 0, 3);
                if (hasDiff(Difficulty(d))) break;
            }
            if (Difficulty(d) == diff_ || !hasDiff(Difficulty(d))) return sfx(Sfx::Oops);
            diff_ = Difficulty(d);
        } else {
            return;
        }
        sfx(dir < 0 ? Sfx::Up : Sfx::Down);
    }

    void start(App& app) {
        if (started_) return;
        started_ = true;
        gLastPart = part_, gLastDiff = diff_, gChosen = true;
        PlaySession s;
        s.song = song_;
        s.part = part_, s.difficulty = diff_;
        {
            std::lock_guard<std::mutex> lk(ld_->m);
            s.chart = ld_->chart;
            s.stems = std::move(ld_->stems);
        }
        app.push(makeGameplayScreen(app, std::move(s)));
    }

    void draw(App& app, Gfx& g) override {
        (void)app;
        Fonts& f = fonts();
        const float a = easeOutCubic(anim_);
        const float W = g.canvasW(), H = g.canvasH();
        g.rect(0, 0, W, H, Color(0, 0, 0, 0.55f * a));
        const float pw = 1240, ph = 600, px = (W - pw) * 0.5f, py = (H - ph) * 0.5f - 30 + 30 * (1 - a);
        panel_ = Rect{px, py, pw, ph};
        g.glow(px, py, pw, ph, 20, 70, Color(0, 0, 0, 0.6f * a));
        g.roundRect(px, py, pw, ph, 20, Color(0.075f, 0.07f, 0.065f, 0.985f * a));
        g.roundRectOutline(px, py, pw, ph, 20, 2, Color(1, 1, 1, 0.06f * a));

        // The cover.
        const float cs = 440, cx = px + 60, cy = py + 80;
        g.glow(cx, cy, cs, cs, 8, 40, Color(0, 0, 0, 0.7f * a));
        if (cover_.valid()) g.imageSepia(cover_, cx, cy, cs, cs, 0.15f, Color(1, 1, 1, a));
        else g.roundRect(cx, cy, cs, cs, 8, Color(1, 1, 1, 0.05f * a));

        // The song.
        const float tx = cx + cs + 56, tw = px + pw - 60 - tx;
        TextStyle st;
        st.align = kLeft | kBaseline, st.size = 22, st.tracking = 0.25f, st.color = Color::hex(kOrange, a);
        f.bold.draw(g, upperOf(gameDisplayName(song_.gameId)), tx, py + 108, st);
        st.size = 52, st.tracking = 0, st.color = Color::hex(kCream, a);
        f.title.draw(g, fit(song_.title, 52, tw), tx, py + 168, st);
        st.size = 30, st.color = Color::hex(kCream, 0.6f * a);
        f.body.draw(g, fit(song_.artist + (song_.year > 0 ? "  ·  " + std::to_string(song_.year) : std::string()), 30, tw), tx, py + 210, st);

        if (!ready_ || !ld_->ok) {
            st.size = 28, st.tracking = 0.15f, st.color = Color::hex(kCream, (ready_ ? 0.8f : 0.5f + 0.3f * std::sin(t_ * 5)) * a);
            f.bold.draw(g, ready_ ? "THIS SONG'S CHART CAN'T BE READ" : "READING THE CHART...", tx, py + 320, st);
            if (ready_ && !ld_->error.empty()) {
                st.size = 22, st.tracking = 0, st.color = Color::hex(kCream, 0.45f * a);
                f.body.draw(g, fit(ld_->error, 22, tw), tx, py + 356, st);
            }
            return;
        }

        // PART, DIFFICULTY, PLAY.
        float ry = py + 270;
        for (int r = 0; r < 3; ++r) {
            const bool sel = sel_ == r;
            const float rh = r == 2 ? 70 : 62;
            rows_[r] = Rect{tx, ry, tw, rh};
            if (r == 2) {
                g.glow(tx, ry, tw, rh, 14, sel ? 30 : 10, Color::hex(kOrange, (sel ? 0.45f : 0.1f) * a));
                g.roundRect(tx, ry, tw, rh, 14, sel ? Color::hex(kOrange, a) : Color::hex(kOrange, 0.35f * a));
                TextStyle ps;
                ps.align = kCenter | kMiddle, ps.size = 36, ps.tracking = 0.2f, ps.color = sel ? Color(0.08f, 0.06f, 0.05f, a) : Color::hex(kCream, a);
                f.bold.draw(g, "PLAY!", tx + tw * 0.5f, ry + rh * 0.5f + 1, ps);
                break;
            }
            if (sel) g.glow(tx, ry, tw, rh, 12, 22, Color::hex(kOrange, 0.25f * a));
            g.roundRect(tx, ry, tw, rh, 12, sel ? Color(0.17f, 0.12f, 0.08f, a) : Color(1, 1, 1, 0.05f * a));
            if (sel) g.roundRectOutline(tx, ry, tw, rh, 12, 2, Color::hex(kOrange, 0.9f * a));
            TextStyle ls;
            ls.align = kLeft | kMiddle, ls.size = 20, ls.tracking = 0.25f, ls.color = Color::hex(kCream, 0.5f * a);
            f.bold.draw(g, r == 0 ? "PART" : "DIFFICULTY", tx + 22, ry + rh * 0.5f, ls);
            const std::string value = r == 0 ? partName(part_) : difficultyName(diff_);
            TextStyle vs;
            vs.align = kCenter | kMiddle, vs.size = 30, vs.tracking = 0.12f, vs.color = Color::hex(kCream, a);
            const float vx = tx + tw * 0.62f;
            f.bold.draw(g, value, vx, ry + rh * 0.5f + 1, vs);
            TextStyle is;
            is.align = kCenter | kMiddle, is.size = 34, is.color = Color::hex(kOrange, (sel ? 1.f : 0.4f) * a);
            f.icons.draw(g, f.icon("chevron_left"), vx - 150, ry + rh * 0.5f, is);
            f.icons.draw(g, f.icon("chevron_right"), vx + 150, ry + rh * 0.5f, is);
            ry += rh + 14;
        }
        // The chosen track's size.
        const Track& t = ld_->chart->track(part_, diff_);
        TextStyle ns;
        ns.align = kLeft | kBaseline, ns.size = 22, ns.color = Color::hex(kCream, 0.45f * a);
        int gems = 0;
        for (const Note& n : t.notes) gems += __builtin_popcount(n.lanes);
        std::string info = std::to_string(t.notes.size()) + " notes  ·  " + std::to_string(t.phrases.size()) +
                           (part_ == Part::Drums ? " Overdrive phrases" : " Star Power phrases");
        if (part_ == Part::Drums) info += "  ·  " + std::to_string(gems) + " hits";
        info += part_ == Part::Drums ? "  ·  Rock Band rules" : "  ·  Guitar Hero III rules";
        f.body.draw(g, info, tx, py + ph - 52, ns);
    }

    static std::string upperOf(std::string s) {
        for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
        return s;
    }
    std::string fit(const std::string& s, float size, float maxW) const {
        Font& f = fonts().body;
        if (f.measure(s, size) <= maxW) return s;
        std::string t = s;
        while (!t.empty() && f.measure(t + "...", size) > maxW) t.pop_back();
        return t + "...";
    }

    App& app_;
    SongInfo song_;
    std::shared_ptr<Loaded> ld_;
    std::thread worker_;
    Image cover_;
    bool ready_ = false, closing_ = false, started_ = false, autostart_ = false;
    float t_ = 0, anim_ = 0;
    int sel_ = 2;
    Part part_ = Part::Guitar;
    Difficulty diff_ = Difficulty::Medium;
    Rect rows_[3];
    Rect panel_{-1e6f, -1e6f, 2e6f, 2e6f};  // until drawn: everywhere (no click is "outside")
};

}  // namespace

std::unique_ptr<Screen> makePlaySetupScreen(App& app, const SongInfo& song) { return std::make_unique<PlaySetupScreen>(app, song); }

}  // namespace gd00
