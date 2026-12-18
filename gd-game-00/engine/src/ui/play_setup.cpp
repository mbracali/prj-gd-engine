// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Before a song (or a setlist): the band gets ready.
//
// LEFT third: the cover (flown in from the song list's big cover; a setlist:
// the current song's cover over the next ones, and the setlist under it),
// then the song's parts: the origin game's difficulty dots, the notes and
// Star Power / Overdrive phrases of the difficulty chosen, and the rules.
// RIGHT two thirds: the song and band on top, then one column per player
// (Pads::kPlayers) in the player's colour: ON / OFF (join, drop out), the
// INSTRUMENT (the parts the chart has), the CONTROLLER (bind to), the
// DIFFICULTY, GAMEPADS (the gamepads menu over this screen) and READY. When
// every player in is READY, PLAY! starts the song.
//
// Input: a controller bound to a player drives that player's column; the
// keyboard, the legend and unbound devices drive the focused column (BLUE /
// ORANGE move it; the mouse hovers it). GREEN on an unbound controller joins
// it as the next free player. START: READY, then PLAY!
//
// Gameplay plays one highway for now: the first ready player (in slot order)
// plays. A setlist plays its songs in turn: PlaySession::onDone(next) brings
// the next song's chart and stems here and starts it; a song left or failed
// comes back here; the end of the setlist goes back to the list.
//
// The chart and the stems are read on a worker thread (the cover first);
// the menu jukebox keeps looping the song's preview (a setlist: its songs in
// turn, ui/preview.h), never a random song.
//
// Dev aids: GD00_PLAY_AUTOSTART=1 starts as soon as the chart is read;
// GD00_PLAY_PART=guitar|bass|drums and GD00_PLAY_DIFF=easy..expert for the
// first player; GD00_SETUP_PLAYERS=N turns players 2..N on (screenshots).
#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <mutex>
#include <thread>

#include "app/app.h"
#include "app/screen.h"
#include "audio/music_player.h"
#include "audio/sfx.h"
#include "core/math.h"
#include "input/pads.h"
#include "render/font.h"
#include "songs/library.h"
#include "ui/gameplay.h"
#include "ui/preview.h"
#include "ui/sleeve.h"
#include "ui/widgets.h"

namespace gd00 {

namespace {

constexpr unsigned kOrange = 0xf27a1a, kOrangeHi = 0xffa24a, kCream = 0xf2f0ea, kInk = 0x141210;
constexpr unsigned kFretGreen = 0x2fbf4a, kFretRed = 0xe0332e, kFretBlue = 0x2f7fe0;
constexpr unsigned kPlayerColor[4] = {kFretBlue, kFretGreen, kFretRed, kOrange};  // the Gamepads menu's

// Each player slot's last choices, kept for the next song.
struct Choice {
    Part part = Part::Guitar;
    Difficulty diff = Difficulty::Medium;
    bool chosen = false;
};
Choice gChoice[Pads::kPlayers];

// The song list's cover as a song is picked (setPickedCover).
struct Handoff {
    std::string key;
    Rect from;
} gHandoff;

using IT = gi::InstrumentType;
const char* instrumentIcon(IT t) {
    switch (t) {
        case IT::Guitar5: return "music_note";
        case IT::Drums: return "album";
        case IT::Vocals: return "mic";
        case IT::Gamepad: return "sports_esports";
        default: return "piano";
    }
}

std::string upperOf(std::string s) {
    for (char& c : s)
        if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    return s;
}

// One song's chart, stems and cover, read on a worker.
struct Loaded {
    std::mutex m;
    std::atomic<bool> coverDone{false}, done{false};
    bool ok = false;
    std::string error;
    std::shared_ptr<Chart> chart;
    std::unique_ptr<SongStems> stems;
    CoverPixels cover;
};

// The setlist's small covers (disc art only; the others are drawn sleeves).
struct Thumbs {
    std::mutex m;
    std::atomic<bool> done{false};
    std::vector<CoverPixels> px;
};

class PlaySetupScreen : public Screen {
public:
    PlaySetupScreen(App& app, std::vector<SongInfo> list) : app_(app), list_(std::move(list)) {
        autostart_ = std::getenv("GD00_PLAY_AUTOSTART") != nullptr;
        // Who is in: player 1, and the players on with a controller.
        int extra = 0;
        if (const char* e = std::getenv("GD00_SETUP_PLAYERS"); e && *e) extra = std::clamp(std::atoi(e), 1, Pads::kPlayers);
        for (int p = 0; p < Pads::kPlayers; ++p) {
            Player& pl = pl_[p];
            const std::string dev = pads().playerDevice(p);
            pl.in = p == 0 || (pads().playerOn(p) && !dev.empty() && pads().connected(dev)) || p < extra;
            pl.row = kRowReady;
            const Choice& c = gChoice[p];
            if (c.chosen) {
                pl.part = c.part, pl.diff = c.diff;
            } else {
                pl.diff = gChoice[0].chosen ? gChoice[0].diff : Difficulty::Medium;
                pl.part = !dev.empty() && pads().instrument(dev) == IT::Drums ? Part::Drums
                          : p == 1                                           ? Part::Bass
                          : p == 2                                           ? Part::Drums
                                                                             : Part::Guitar;
            }
        }
        if (!list_.empty() && gHandoff.key == list_[0].key && gHandoff.from.w > 0) {
            fly_ = true, flyFrom_ = gHandoff.from;
        }
        gHandoff = {};
        load(0);
        if (list_.size() > 1) {
            thumbs_ = std::make_shared<Thumbs>();
            auto th = thumbs_;
            std::vector<SongInfo> songs = list_;
            thumbWorker_ = std::thread([th, songs] {
                std::vector<CoverPixels> v(songs.size());
                for (size_t i = 0; i < songs.size(); ++i)
                    if (songs[i].hasDiscArt) SongLibrary::get().cover(songs[i].key, 256, v[i]);
                std::lock_guard<std::mutex> lk(th->m);
                th->px = std::move(v);
                th->done = true;
            });
        }
    }
    ~PlaySetupScreen() override {
        if (worker_.joinable()) worker_.join();
        if (thumbWorker_.joinable()) thumbWorker_.join();
        Gfx& g = app_.gfx();
        g.destroyImage(cover_);
        for (Image& i : thumbImg_) g.destroyImage(i);
        for (Image* i : {&guitarPic_, &drumsPic_}) g.destroyImage(*i);
    }

    // -------------------------------------------------------- loading

    void load(size_t index) {
        if (worker_.joinable()) worker_.join();
        cur_ = index;
        ready_ = false, coverReady_ = false;
        app_.gfx().destroyImage(cover_);
        cover_ = Image{};
        ld_ = std::make_shared<Loaded>();
        auto ld = ld_;
        const std::string key = list_[cur_].key;
        const bool art = list_[cur_].hasDiscArt;
        worker_ = std::thread([ld, key, art] {
            CoverPixels px;
            if (art) SongLibrary::get().cover(key, 512, px);
            {
                std::lock_guard<std::mutex> lk(ld->m);
                ld->cover = std::move(px);
            }
            ld->coverDone = true;
            auto chart = std::make_shared<Chart>();
            std::string err;
            const bool ok = SongLibrary::get().chart(key, *chart, &err);
            auto stems = ok ? SongLibrary::get().openStems(key) : nullptr;
            std::lock_guard<std::mutex> lk(ld->m);
            ld->ok = ok, ld->error = err, ld->chart = std::move(chart), ld->stems = std::move(stems);
            ld->done = true;
        });
    }

    void prepare(App& app) override {
        Gfx& g = app.gfx();
        if (!picsLoaded_) {
            picsLoaded_ = true;
            guitarPic_ = g.loadImage(app.resDir() + "/instruments/gd00_instrument_guitar.png");
            drumsPic_ = g.loadImage(app.resDir() + "/controllers/gd00_controller_drums.png");
        }
        if (!coverReady_ && ld_->coverDone.load()) {
            std::lock_guard<std::mutex> lk(ld_->m);
            coverReady_ = true;
            if (ld_->cover.w > 0) cover_ = g.createImage(ld_->cover.w, ld_->cover.h, ld_->cover.rgba.data());
        }
        if (thumbs_ && !thumbsReady_ && thumbs_->done.load()) {
            std::lock_guard<std::mutex> lk(thumbs_->m);
            thumbsReady_ = true;
            thumbImg_.resize(thumbs_->px.size());
            for (size_t i = 0; i < thumbs_->px.size(); ++i)
                if (thumbs_->px[i].w > 0) thumbImg_[i] = g.createImage(thumbs_->px[i].w, thumbs_->px[i].h, thumbs_->px[i].rgba.data());
        }
        if (!ready_ && ld_->done.load()) {
            std::lock_guard<std::mutex> lk(ld_->m);
            ready_ = true;
            if (ld_->ok) {
                for (int p = 0; p < Pads::kPlayers; ++p) fixPart(p);
                // Dev aids (screenshots): the first player's part and difficulty.
                if (const char* e = std::getenv("GD00_PLAY_PART"); e && *e) {
                    const std::string v = e;
                    const Part want = v == "drums" ? Part::Drums : v == "bass" ? Part::Bass : Part::Guitar;
                    if (has(want)) pl_[0].part = want;
                }
                if (const char* e = std::getenv("GD00_PLAY_DIFF"); e && *e) {
                    const std::string v = e;
                    pl_[0].diff = v == "easy" ? Difficulty::Easy : v == "medium" ? Difficulty::Medium : v == "hard" ? Difficulty::Hard : Difficulty::Expert;
                }
                for (int p = 0; p < Pads::kPlayers; ++p) fixDifficulty(p);
                sfx(Sfx::LoadData);
            } else {
                sfx(Sfx::BadChoice);
            }
        }
    }

    // -------------------------------------------------------- screen

    bool opaque() const override { return anim_ >= 1.f && !closing_; }
    bool finished() const override { return closing_ && anim_ <= 0; }

    std::vector<LegendItem> legend() const override {
        if (!ready_ || !ld_->ok) return {{Action::Back, "BACK"}};
        std::vector<LegendItem> l;
        l.push_back({Action::Confirm, "SELECT"});
        l.push_back({Action::Back, "BACK"});
        l.push_back({Action::Blue, "PREV PLAYER"});
        l.push_back({Action::Orange, "NEXT PLAYER"});
        l.push_back({Action::Gamepads, "GAMEPADS"});
        if (allReady()) l.push_back({Action::Start, "PLAY!"});
        return l;
    }

    void update(App& app, float dt) override {
        t_ += dt;
        anim_ = closing_ ? std::max(0.f, anim_ - dt * 4) : std::min(1.f, anim_ + dt * 3.2f);
        if (fly_) flyT_ = std::min(1.f, flyT_ + dt / 0.55f);
        toastT_ = std::max(0.f, toastT_ - dt);
        for (Player& pl : pl_) pl.pulse = std::max(0.f, pl.pulse - dt * 3), pl.shake = std::max(0.f, pl.shake - dt * 3);
        playPulse_ = std::max(0.f, playPulse_ - dt * 2);

        // Back from a song.
        if (doneWaiting_ && app.top() == this) {
            doneWaiting_ = false, started_ = false;
            preview_.reset();
            for (Player& pl : pl_) pl.ready = false;
            if (doneNext_ && cur_ + 1 < list_.size()) {
                load(cur_ + 1);
                autoNext_ = true, nextT_ = 0;
                flyT_ = 1, fly_ = false;
            } else if (doneNext_) {
                closing_ = true;  // the setlist (or the song) is done: back to the list
                return;
            } else {
                load(cur_);  // the stems went to the song: read them again
            }
        }
        // The setlist's next song starts by itself once read (the band stays the same).
        if (autoNext_ && ready_ && !started_ && app.top() == this) {
            nextT_ += dt;
            if (!ld_->ok) {
                autoNext_ = false;
            } else if (nextT_ > 2.2f) {
                autoNext_ = false;
                for (Player& pl : pl_)
                    if (pl.in) pl.ready = true;
                start(app);
                return;
            }
        }
        if (autostart_ && ready_ && ld_->ok && t_ > 0.8f && !started_) {
            autostart_ = false;
            for (Player& pl : pl_)
                if (pl.in) pl.ready = true;
            start(app);
            return;
        }
        // The preview: this song (a setlist: its songs in turn from this one).
        if (!started_ && !closing_) {
            std::vector<std::string> keys;
            for (size_t i = 0; i < list_.size(); ++i) keys.push_back(list_[(cur_ + i) % list_.size()].key);
            if (anim_ > 0.3f) preview_.update(dt, keys, true);
        }
        pointer(app);
    }

    // -------------------------------------------------------- input

    void onAction(App& app, Action a) override {
        if (closing_ || started_) return;
        if (!ready_ || !ld_->ok) {
            if (a == Action::Back) close();
            return;
        }
        if (autoNext_) {
            // UP NEXT: GREEN / START starts it now; anything else stays here.
            if (a == Action::Confirm || a == Action::Start) {
                nextT_ = 99;
                return;
            }
            autoNext_ = false;
            if (a == Action::Back) return sfx(Sfx::Back);
        }
        if (a == Action::Gamepads) {
            sfx(Sfx::Important);
            app.push(makeGamepadsScreen(app, false));
            return;
        }
        // Which player: a controller bound to a player drives that player;
        // the keyboard, the legend and the others drive the focused column.
        const std::string dev = pads().lastDevice();
        int p = dev.empty() || dev == Pads::kKeyboard ? -1 : pads().playerOf(dev);
        const bool unbound = !dev.empty() && dev != Pads::kKeyboard && p < 0 && pads().connected(dev);
        if (unbound && a == Action::Confirm) return joinDevice(dev);
        const bool keyboardLike = p < 0;
        if (keyboardLike) p = focus_;
        if ((a == Action::Blue || a == Action::Orange) && keyboardLike) {
            focus_ = (focus_ + (a == Action::Blue ? Pads::kPlayers - 1 : 1)) % Pads::kPlayers;
            sfx(a == Action::Blue ? Sfx::Up : Sfx::Down);
            return;
        }
        Player& pl = pl_[p];
        if (!pl.in) {
            if (a == Action::Confirm || a == Action::Start) return setIn(p, true);
            if (a == Action::Back) return close();
            return;
        }
        switch (a) {
            case Action::Up: moveRow(p, -1); break;
            case Action::Down: moveRow(p, 1); break;
            case Action::Left: stepRow(p, pl.row, -1); break;
            case Action::Right: stepRow(p, pl.row, 1); break;
            case Action::Confirm: confirmRow(app, p, pl.row); break;
            case Action::Start:
                if (allReady()) start(app);
                else if (!pl.ready) setReady(p, true);
                else refuse(p, "WAITING FOR THE OTHER PLAYERS");
                break;
            case Action::Back:
                if (pl.ready) setReady(p, false);
                else if (!keyboardLike && p > 0) setIn(p, false);
                else close();
                break;
            default: break;
        }
    }

private:
    enum Row { kRowJoin, kRowPart, kRowDevice, kRowDiff, kRowPads, kRowReady, kRows };
    struct Player {
        bool in = false, ready = false;
        int row = kRowReady;
        Part part = Part::Guitar;
        Difficulty diff = Difficulty::Medium;
        float pulse = 0, shake = 0;
    };
    // Click boxes.
    enum Kind { kHitRow, kHitJoin, kHitPlay };
    struct Hit {
        Rect r;
        Kind kind;
        int player = 0, row = 0;
    };

    bool has(Part p) const { return ld_->chart && ld_->chart->has(p); }
    bool hasDiff(Part p, Difficulty d) const { return ld_->chart && !ld_->chart->track(p, d).empty(); }

    void fixPart(int p) {
        Player& pl = pl_[p];
        if (has(pl.part)) return;
        for (Part q : {Part::Guitar, Part::Bass, Part::Drums})
            if (has(q)) {
                pl.part = q;
                return;
            }
    }
    void fixDifficulty(int p) {
        Player& pl = pl_[p];
        if (hasDiff(pl.part, pl.diff)) return;
        for (int d = int(Difficulty::Expert); d >= 0; --d)
            if (hasDiff(pl.part, Difficulty(d))) {
                pl.diff = Difficulty(d);
                return;
            }
    }

    int playersIn() const {
        int n = 0;
        for (const Player& pl : pl_) n += pl.in ? 1 : 0;
        return n;
    }
    bool allReady() const {
        if (!ready_ || !ld_->ok || playersIn() == 0) return false;
        for (const Player& pl : pl_)
            if (pl.in && !pl.ready) return false;
        return true;
    }

    void refuse(int p, const std::string& why) {
        sfx(Sfx::BadChoice);
        toast_ = why, toastT_ = 1.8f;
        if (p >= 0) pl_[p].shake = 1;
    }

    void setIn(int p, bool in) {
        Player& pl = pl_[p];
        if (pl.in == in) return;
        if (!in && playersIn() <= 1) return refuse(p, "ONE PLAYER AT LEAST");
        pl.in = in, pl.ready = false, pl.row = in ? kRowReady : kRowJoin, pl.pulse = 1;
        if (p > 0) pads().setPlayerOn(p, in);
        if (in) fixPart(p), fixDifficulty(p);
        sfx(in ? Sfx::Important : Sfx::Back);
    }

    // GREEN on a controller no player has: it joins as the first free player.
    void joinDevice(const std::string& dev) {
        // A player in without a controller first, then a free slot with none, then any free slot.
        int p = -1;
        for (int pass = 0; pass < 3 && p < 0; ++pass)
            for (int q = 0; q < Pads::kPlayers && p < 0; ++q) {
                const bool none = pads().playerDevice(q).empty();
                if ((pass == 0 && pl_[q].in && none) || (pass == 1 && !pl_[q].in && none) || (pass == 2 && !pl_[q].in)) p = q;
            }
        if (p >= 0) {
            pads().setPlayerDevice(p, dev);
            if (!pl_[p].in) setIn(p, true);
            else sfx(Sfx::Important), pl_[p].pulse = 1;
            if (pads().instrument(dev) == IT::Drums && has(Part::Drums)) pl_[p].part = Part::Drums, fixDifficulty(p);
            focus_ = p;
            return;
        }
        refuse(-1, "EVERY PLAYER HAS A CONTROLLER");
    }

    void setReady(int p, bool r) {
        Player& pl = pl_[p];
        pl.ready = r, pl.pulse = 1;
        sfx(r ? Sfx::Confirm2 : Sfx::Back);
        if (r && allReady()) playPulse_ = 1;
    }

    void moveRow(int p, int d) {
        Player& pl = pl_[p];
        const int to = pl.row + d;
        if (to < 0 || to >= kRows) return sfx(Sfx::Oops);
        pl.row = to;
        sfx(d < 0 ? Sfx::Up : Sfx::Down);
    }

    std::vector<std::string> bindOptions(int p) const {
        std::vector<std::string> v = pads().devices();
        const std::string cur = pads().playerDevice(p);
        if (!cur.empty() && std::find(v.begin(), v.end(), cur) == v.end()) v.push_back(cur);
        if (p > 0) v.push_back("");
        return v;
    }

    void stepRow(int p, int row, int dir) {
        Player& pl = pl_[p];
        if (row == kRowPart) {
            int q = int(pl.part);
            for (int k = 0; k < 3; ++k) {
                q = (q + dir + 3) % 3;
                if (has(Part(q))) break;
            }
            if (Part(q) == pl.part) return refuse(p, "THE SONG HAS NO OTHER PART");
            pl.part = Part(q);
            fixDifficulty(p);
        } else if (row == kRowDiff) {
            int d = int(pl.diff);
            for (int k = 0; k < 4; ++k) {
                d = std::clamp(d + dir, 0, 3);
                if (hasDiff(pl.part, Difficulty(d))) break;
            }
            if (Difficulty(d) == pl.diff || !hasDiff(pl.part, Difficulty(d))) return sfx(Sfx::Oops);
            pl.diff = Difficulty(d);
        } else if (row == kRowDevice) {
            const auto v = bindOptions(p);
            auto it = std::find(v.begin(), v.end(), pads().playerDevice(p));
            int k = it == v.end() ? 0 : int(it - v.begin());
            k = (k + dir + int(v.size())) % int(v.size());
            pads().setPlayerDevice(p, v[size_t(k)]);
        } else if (row == kRowJoin) {
            return setIn(p, !pl.in);
        } else {
            return;
        }
        pl.ready = false, pl.pulse = 1;
        sfx(dir < 0 ? Sfx::Up : Sfx::Down);
    }

    void confirmRow(App& app, int p, int row) {
        Player& pl = pl_[p];
        switch (row) {
            case kRowJoin: setIn(p, !pl.in); break;
            case kRowPart:
            case kRowDevice:
            case kRowDiff: stepRow(p, row, 1); break;
            case kRowPads:
                sfx(Sfx::Important);
                app.push(makeGamepadsScreen(app, false));
                break;
            case kRowReady:
                if (pl.ready && allReady()) start(app);
                else setReady(p, !pl.ready);
                break;
            default: break;
        }
    }

    void close() {
        if (closing_) return;
        sfx(Sfx::Back);
        closing_ = true;
    }

    void start(App& app) {
        if (started_ || !ready_ || !ld_->ok) return;
        if (!allReady()) return refuse(-1, "EVERY PLAYER MUST BE READY");
        // One highway for now: the first ready player plays.
        int who = 0;
        for (int p = 0; p < Pads::kPlayers; ++p)
            if (pl_[p].in) {
                who = p;
                break;
            }
        for (int p = 0; p < Pads::kPlayers; ++p)
            if (pl_[p].in) gChoice[p] = {pl_[p].part, pl_[p].diff, true};
        started_ = true;
        sfx(Sfx::Important);
        PlaySession s;
        s.song = list_[cur_];
        s.part = pl_[who].part, s.difficulty = pl_[who].diff, s.player = who;
        {
            std::lock_guard<std::mutex> lk(ld_->m);
            s.chart = ld_->chart;
            s.stems = std::move(ld_->stems);
        }
        s.onDone = [this](App&, bool next) {
            doneWaiting_ = true;
            doneNext_ = next;
        };
        SDL_Log("gd00: play setup: song %d of %d, %s, player %d on %s %s", int(cur_) + 1, int(list_.size()),
                s.song.key.c_str(), who + 1, partName(s.part), difficultyName(s.difficulty));
        app.push(makeGameplayScreen(app, std::move(s)));
    }

    // -------------------------------------------------------- the mouse

    void pointer(App& app) {
        const Pointer& p = app.pointer();
        hover_ = -1;
        if (closing_ || started_ || app.top() != this || !p.visible || anim_ < 0.6f) return;
        const Hit* hit = nullptr;
        for (const Hit& h : hits_)
            if (h.r.contains(p.x, p.y)) hit = &h;
        if (!hit) return;
        hover_ = int(hit - hits_.data());
        if (hit->kind == kHitPlay) {
            if (p.clicked) start(app);
            return;
        }
        const int pl = hit->player;
        if (p.moved && focus_ != pl) focus_ = pl;
        if (hit->kind == kHitJoin) {
            if (p.clicked) focus_ = pl, setIn(pl, true);
            return;
        }
        if (p.moved && pl_[pl].row != hit->row) {
            sfx(hit->row < pl_[pl].row ? Sfx::Up : Sfx::Down);
            pl_[pl].row = hit->row;
        }
        if (!p.clicked) return;
        focus_ = pl, pl_[pl].row = hit->row;
        autoNext_ = false;
        if (hit->row == kRowPart || hit->row == kRowDiff || hit->row == kRowDevice)
            stepRow(pl, hit->row, p.x > hit->r.x + hit->r.w * 0.5f ? 1 : -1);
        else
            confirmRow(app, pl, hit->row);
    }

    // -------------------------------------------------------- drawing

    Color C(unsigned hex, float a = 1) const { return Color::hex(hex, a * a_); }
    Color C(Color c) const { return c.alpha(a_); }

    std::string fit(Font& font, const std::string& s, float size, float maxW, float tracking = 0) const {
        if (font.measure(s, size, tracking) <= maxW) return s;
        std::string t = s;
        while (!t.empty() && font.measure(t + "...", size, tracking) > maxW) {
            t.pop_back();
            while (!t.empty() && (static_cast<unsigned char>(t.back()) & 0xC0) == 0x80) t.pop_back();
        }
        return t + "...";
    }

    // A song's cover: the disc's art when read, else its generated sleeve.
    void drawCoverOf(Gfx& g, size_t i, float x, float y, float s, float alpha) {
        const Image* img = nullptr;
        if (i == cur_ && cover_.valid()) img = &cover_;
        else if (i < thumbImg_.size() && thumbImg_[i].valid()) img = &thumbImg_[i];
        if (img) {
            g.image(*img, x, y, s, s, Color(1, 1, 1, alpha));
        } else if (list_[i].hasDiscArt && !(i == cur_ ? coverReady_ : thumbsReady_)) {
            g.roundRect(x, y, s, s, 4, Color(0.12f, 0.11f, 0.1f, alpha));
        } else {
            drawSleeve(g, list_[i], x, y, s, alpha);
        }
    }

    void draw(App& app, Gfx& g) override {
        (void)app;
        const float e = easeOutCubic(anim_);
        a_ = e;
        hits_.clear();
        const float W = g.canvasW(), H = g.canvasH();
        g.rect(0, 0, W, H, Color(0.035f, 0.032f, 0.03f, 0.93f * e));
        g.rectGradient(0, 0, W, 220, Color(0, 0, 0, 0.5f * e), Color(0, 0, 0, 0));
        g.rectGradientH(0, 0, kLeftW + 120, H, Color(0.95f, 0.48f, 0.1f, 0.04f * e), Color(0.95f, 0.48f, 0.1f, 0));
        // the column divider
        g.rect(kRightX - 44, 70, 2, H - 200, C(Color(1, 1, 1, 0.06f)));
        drawLeft(g);
        drawHeader(g);
        drawPlayers(g);
        drawPlay(g);
        drawToast(g);
        drawCoverFlight(g);
    }

    static constexpr float kLeftX = 72, kLeftW = 520, kRightX = 680, kTopY = 72;

    // ---- the left third

    Rect coverRect() const {
        const bool set = list_.size() > 1;
        const float s = set ? 300 : 420;
        return Rect{kLeftX + (set ? 0 : (kLeftW - s) * 0.5f), kTopY + 12, s, s};
    }

    void drawLeft(Gfx& g) {
        Fonts& f = fonts();
        const Rect cr = coverRect();
        const float slide = (1 - a_) * -60;
        // the setlist's next covers peek out behind the current one
        if (list_.size() > 1) {
            for (int k = std::min<int>(3, int(list_.size()) - 1); k >= 1; --k) {
                const size_t i = (cur_ + size_t(k)) % list_.size();
                const float s = cr.w - float(k) * 36;
                const float x = cr.x + slide + float(k) * 70, y = cr.y + float(k) * 18;
                g.glow(x, y, s, s, 4, 20, C(Color(0, 0, 0, 0.6f)));
                drawCoverOf(g, i, x, y, s, a_);
                g.rect(x, y, s, s, C(Color(0, 0, 0, 0.2f + 0.15f * float(k))));
            }
        }
        if (!fly_ || flyT_ >= 1) {
            g.glow(cr.x + slide, cr.y, cr.w, cr.h, 6, 40, C(Color(0, 0, 0, 0.75f)));
            g.glow(cr.x + slide, cr.y, cr.w, cr.h, 6, 60, C(kOrange, 0.1f));
            drawCoverOf(g, cur_, cr.x + slide, cr.y, cr.w, a_);
            g.roundRectOutline(cr.x + slide, cr.y, cr.w, cr.h, 2, 1.5f, C(Color(1, 1, 1, 0.1f)));
        }
        float y = cr.y + cr.h + 26;
        // the setlist under the cover
        if (list_.size() > 1) {
            const size_t shown = std::min<size_t>(list_.size(), 5);
            const size_t first = std::min(cur_ > 1 ? cur_ - 1 : 0, list_.size() - shown);
            for (size_t i = first; i < first + shown; ++i) {
                const bool now = i == cur_, done = i < cur_;
                const float rh = 38, cy = y + rh * 0.5f;
                if (now) g.roundRect(kLeftX + slide - 8, y, kLeftW + 16, rh, 8, C(kOrange, 0.16f));
                TextStyle ns;
                ns.size = 22, ns.align = kCenter | kMiddle, ns.color = now ? C(kOrange) : C(kCream, done ? 0.3f : 0.6f);
                f.bold.draw(g, std::to_string(i + 1), kLeftX + slide + 14, cy + 1, ns);
                TextStyle ts;
                ts.size = 24, ts.align = kLeft | kMiddle, ts.color = C(kCream, now ? 1.f : done ? 0.35f : 0.7f);
                const std::string line = list_[i].title + "  \xC2\xB7  " + list_[i].artist;
                f.bold.draw(g, fit(f.bold, line, 24, kLeftW - 90), kLeftX + slide + 40, cy + 1, ts);
                if (done || now) {
                    TextStyle is;
                    is.size = 22, is.align = kRight | kMiddle, is.color = now ? C(kOrange) : C(kCream, 0.35f);
                    f.icons.draw(g, f.icon(now ? "play_arrow" : "check"), kLeftX + slide + kLeftW, cy, is);
                }
                y += rh + 2;
            }
            y += 16;
        }
        drawParts(g, kLeftX + slide, y, kLeftW, 956 - y);
    }

    // The song's parts: the origin game's rating, the chosen difficulty's
    // notes and phrases, the rules, and who plays it.
    void drawParts(Gfx& g, float x, float y, float w, float h) {
        Fonts& f = fonts();
        const SongInfo& s = list_[cur_];
        TextStyle hs;
        hs.size = 20, hs.tracking = 0.22f, hs.align = kLeft | kMiddle, hs.color = C(kCream, 0.45f);
        f.bold.draw(g, "THE PARTS", x, y + 10, hs);
        y += 30, h -= 30;
        const float gap = 10, rh = std::clamp((h - 2 * gap) / 3, 70.f, 124.f);
        static const char* names[3] = {"GUITAR", "BASS", "DRUMS"};
        for (int p = 0; p < 3; ++p) {
            const Part part = Part(p);
            const bool on = ready_ && ld_->ok ? has(part) : bool(s.parts & (1u << unsigned(p)));
            const float ry = y + float(p) * (rh + gap);
            g.roundRect(x, ry, w, rh, 12, C(Color(1, 1, 1, on ? 0.05f : 0.02f)));
            // who plays it (their colours)
            float px = x + w - 14;
            bool taken = false;
            for (int q = Pads::kPlayers - 1; q >= 0; --q)
                if (pl_[q].in && pl_[q].part == part) {
                    taken = true;
                    g.roundRect(px - 34, ry + 12, 34, 24, 12, C(kPlayerColor[q]));
                    TextStyle ps;
                    ps.size = 16, ps.align = kCenter | kMiddle, ps.tracking = 0.04f, ps.color = C(Color::hex(kInk));
                    f.bold.draw(g, "P" + std::to_string(q + 1), px - 17, ry + 25, ps);
                    px -= 40;
                }
            g.roundRectOutline(x, ry, w, rh, 12, 1.5f, taken ? C(kOrange, 0.5f) : C(kCream, on ? 0.1f : 0.05f));
            // the picture
            const Image& pic = p == 2 ? drumsPic_ : guitarPic_;
            const float picW = 140, picH = rh - 20;
            if (pic.valid()) {
                const float u0 = p == 2 ? 0.13f : 0.02f, u1 = p == 2 ? 0.92f : 0.99f;
                const float v0 = p == 2 ? 0.1f : 0.21f, v1 = p == 2 ? 0.99f : 0.83f;
                const float ar = (u1 - u0) * 1600.f / ((v1 - v0) * 900.f);
                float ph = picH, pw = ph * ar;
                if (pw > picW) pw = picW, ph = pw / ar;
                const float k = on ? 1.f : 0.25f;
                const Color tint = p == 1 ? Color(0.75f * k, 0.85f * k, 1.f * k, on ? 1.f : 0.5f) : Color(k, k, k, on ? 1.f : 0.5f);
                g.image(pic, x + 12 + (picW - pw) * 0.5f, ry + (rh - ph) * 0.5f, pw, ph, C(tint), u0, v0, u1, v1);
            }
            const float tx = x + 12 + picW + 16;
            TextStyle ns;
            ns.size = 26, ns.tracking = 0.12f, ns.align = kLeft | kMiddle, ns.color = C(kCream, on ? 1.f : 0.3f);
            const float nw = f.bold.draw(g, names[p], tx, ry + 24, ns);
            // the origin game's rating
            const int t = s.rbTier[p];
            float dx = tx + nw + 14;
            if (on && t >= 0) {
                dx += drawDots(g, dx, ry + 24, 18, std::min(t, 5), 5, t >= 6) + 6;
                TextStyle ts;
                ts.size = 16, ts.tracking = 0.12f, ts.align = kLeft | kMiddle, ts.color = C(kCream, 0.5f);
                f.bold.draw(g, rbTierName(t), dx, ry + 25, ts);
            } else if (on && p == 0 && s.careerTier > 0) {
                TextStyle ts;
                ts.size = 17, ts.tracking = 0.12f, ts.align = kLeft | kMiddle, ts.color = C(kOrange, 0.9f);
                f.bold.draw(g, "CAREER TIER " + std::to_string(s.careerTier) + " / " + std::to_string(s.careerTiers), dx, ry + 25, ts);
            } else if (on) {
                TextStyle ts;
                ts.size = 16, ts.tracking = 0.12f, ts.align = kLeft | kMiddle, ts.color = C(kCream, 0.3f);
                f.bold.draw(g, "NOT RATED", dx, ry + 25, ts);
            }
            TextStyle ls;
            ls.size = 21, ls.align = kLeft | kMiddle, ls.color = C(kCream, on ? 0.6f : 0.25f);
            if (!on) {
                f.body.draw(g, "Not in this song's chart", tx, ry + 58, ls);
                continue;
            }
            if (!ready_ || !ld_->ok) {
                f.body.draw(g, ready_ ? "Chart unreadable" : "Reading the chart...", tx, ry + 58, ls);
                continue;
            }
            // the difficulty shown: the hardest a player chose for it, else the hardest charted
            Difficulty d = Difficulty::Easy;
            bool chosen = false;
            for (const Player& pl : pl_)
                if (pl.in && pl.part == part && (!chosen || pl.diff > d)) d = pl.diff, chosen = true;
            if (!chosen)
                for (int k = int(Difficulty::Expert); k >= 0; --k)
                    if (hasDiff(part, Difficulty(k))) {
                        d = Difficulty(k);
                        break;
                    }
            const Track& tr = ld_->chart->track(part, d);
            int gems = 0;
            for (const Note& n : tr.notes) gems += __builtin_popcount(n.lanes);
            std::string info = std::string(difficultyName(d)) + ":  " + std::to_string(tr.notes.size()) + " notes  \xC2\xB7  " +
                               std::to_string(tr.phrases.size()) + (part == Part::Drums ? " Overdrive" : " Star Power");
            if (part == Part::Drums) info += "  \xC2\xB7  " + std::to_string(gems) + " hits";
            f.body.draw(g, fit(f.body, info, 21, x + w - 14 - tx), tx, ry + 56, ls);
            if (rh >= 96) {
                TextStyle es;
                es.size = 17, es.tracking = 0.14f, es.align = kLeft | kMiddle, es.color = C(kOrange, 0.8f);
                f.bold.draw(g, part == Part::Drums ? "ROCK BAND RULES" : "GUITAR HERO III RULES", tx, ry + 86, es);
            }
        }
    }

    // Rock Band's dots; returns the width drawn.
    float drawDots(Gfx& g, float x, float cy, float size, int filled, int count, bool devil) {
        Fonts& f = fonts();
        TextStyle st;
        st.size = size, st.align = kLeft | kMiddle;
        const float step = size * 0.86f;
        for (int i = 0; i < count; ++i) {
            const bool on = i < filled;
            st.color = on ? (devil ? C(kFretRed) : C(kOrange)) : C(kCream, 0.28f);
            f.icons.draw(g, f.icon(on ? "fiber_manual_record" : "radio_button_unchecked"), x + float(i) * step, cy, st);
        }
        return float(count) * step;
    }

    // ---- the right two thirds

    void drawHeader(Gfx& g) {
        Fonts& f = fonts();
        const SongInfo& s = list_[cur_];
        const float x = kRightX, w = g.canvasW() - 72 - x, slide = (1 - a_) * -30;
        float y = kTopY + 12 + slide;
        TextStyle st;
        st.align = kLeft | kTop, st.size = 22, st.tracking = 0.25f, st.color = C(kOrange);
        std::string over = upperOf(gameDisplayName(s.gameId));
        if (list_.size() > 1)
            over = "SETLIST  \xC2\xB7  SONG " + std::to_string(cur_ + 1) + " OF " + std::to_string(list_.size()) + "  \xC2\xB7  " + over;
        f.bold.draw(g, over, x, y, st);
        y += 36;
        const std::string title = upperOf(s.title);
        float size = 64;
        const float tw = f.title.measure(title, size, 0.02f);
        if (tw > w) size = std::max(40.f, size * w / tw);
        st.size = size, st.tracking = 0.02f, st.color = C(kCream);
        f.title.draw(g, fit(f.title, title, size, w, 0.02f), x, y, st);
        y += size * 1.1f + 2;
        st = TextStyle{};
        st.align = kLeft | kTop, st.size = 34, st.tracking = 0.02f, st.color = C(kOrange);
        const float aw = f.bold.draw(g, fit(f.bold, s.artist.empty() ? "Unknown artist" : s.artist, 34, w * 0.7f, 0.02f), x, y, st);
        std::string facts;
        if (!s.album.empty()) facts = s.album;
        if (s.year > 0) facts += (facts.empty() ? "" : "  \xC2\xB7  ") + std::to_string(s.year);
        if (!facts.empty()) {
            st.size = 28, st.tracking = 0, st.color = C(kCream, 0.5f);
            f.body.draw(g, fit(f.body, "   " + facts, 28, w - aw - 20), x + aw + 8, y + 4, st);
        }
        // the setlist's next song starting by itself
        if (autoNext_ && !started_) {
            TextStyle ns;
            ns.size = 22, ns.tracking = 0.16f, ns.align = kRight | kTop, ns.color = C(kCream, 0.6f + 0.3f * std::sin(t_ * 5));
            f.bold.draw(g, ready_ ? "UP NEXT  \xC2\xB7  STARTING..." : "UP NEXT  \xC2\xB7  READING THE CHART...", x + w, kTopY + 12 + slide, ns);
        }
    }

    static constexpr float kColTop = 262, kCardH = 104, kRowH = 84, kRowGap = 10, kPadsH = 58, kReadyH = 74;

    float rowY(int row) const {
        float y = kColTop + kCardH + 14;
        for (int r = kRowPart; r < row; ++r) y += (r == kRowPads ? kPadsH : kRowH) + kRowGap;
        return y;
    }
    float rowH(int row) const { return row == kRowPads ? kPadsH : row == kRowReady ? kReadyH : kRowH; }

    void drawPlayers(Gfx& g) {
        const float x0 = kRightX, w = g.canvasW() - 72 - x0, gap = 20;
        const float cw = (w - gap * float(Pads::kPlayers - 1)) / float(Pads::kPlayers);
        if (!ready_ || !ld_->ok) {
            Fonts& f = fonts();
            TextStyle st;
            st.size = 30, st.tracking = 0.15f, st.align = kLeft | kTop;
            st.color = C(kCream, ready_ ? 0.85f : 0.5f + 0.3f * std::sin(t_ * 5));
            f.bold.draw(g, ready_ ? "THIS SONG'S CHART CAN'T BE READ" : "READING THE CHART...", x0, kColTop + 20, st);
            if (ready_ && !ld_->error.empty()) {
                st.size = 24, st.tracking = 0, st.color = C(kCream, 0.45f);
                f.body.draw(g, fit(f.body, ld_->error, 24, w), x0, kColTop + 66, st);
            }
            return;
        }
        for (int p = 0; p < Pads::kPlayers; ++p) {
            const float k = clampf((anim_ - 0.08f * float(p)) / 0.6f, 0, 1);
            const float in = easeOutCubic(k);
            const float sx = std::sin(pl_[p].shake * 30) * 10 * pl_[p].shake;
            drawColumn(g, p, x0 + float(p) * (cw + gap) + sx, kColTop + (1 - in) * 50, cw, in);
        }
    }

    void drawColumn(Gfx& g, int p, float x, float y, float w, float alpha) {
        Fonts& f = fonts();
        const Player& pl = pl_[p];
        const Color pc = Color::hex(kPlayerColor[p]);
        const bool focus = focus_ == p;
        const float colH = rowY(kRowReady) + kReadyH - kColTop;
        const float dy = y - kColTop;
        // the column
        if (pl.in) {
            g.glow(x, y, w, colH, 16, 26 + 10 * pl.pulse, C(pc.alpha((pl.ready ? 0.32f : 0.14f) * alpha)));
            g.roundRect(x, y, w, colH, 16, C(Color(1, 1, 1, 0.045f * alpha)));
            g.rectGradient(x, y, w, 160, C(pc.alpha(0.16f * alpha)), Color(0, 0, 0, 0));
        } else {
            g.roundRect(x, y, w, colH, 16, C(Color(1, 1, 1, 0.02f * alpha)));
        }
        g.roundRectOutline(x, y, w, colH, 16, focus ? 2.5f : 1.5f, C(pc.alpha((pl.in ? (focus ? 0.85f : 0.4f) : (focus ? 0.5f : 0.15f)) * alpha)));
        g.roundRect(x + 18, y, w - 36, 5, 2.5f, C(pc.alpha((pl.in ? 1.f : 0.35f) * alpha)));
        // the card: PLAYER N, the controller's instrument, ON / OFF
        const bool cardSel = pl.in && pl.row == kRowJoin;
        if (cardSel) {
            g.roundRect(x + 6, y + 10, w - 12, kCardH - 14, 12, C(Color(0.2f, 0.16f, 0.13f, 0.9f * alpha)));
            g.roundRectOutline(x + 6, y + 10, w - 12, kCardH - 14, 12, 2, C(pc.alpha(0.95f * alpha)));
        }
        TextStyle ts;
        ts.size = 34, ts.tracking = 0.04f, ts.align = kLeft | kMiddle, ts.color = C(Color::hex(kCream, (pl.in ? 1.f : 0.5f) * alpha));
        f.title.draw(g, "P" + std::to_string(p + 1), x + 22, y + 44, ts);
        TextStyle ss;
        ss.size = 19, ss.tracking = 0.14f, ss.align = kLeft | kMiddle;
        const char* state = !pl.in ? "OFF" : pl.ready ? "READY!" : "GETTING READY";
        ss.color = pl.ready ? C(pc.alpha(alpha)) : C(Color::hex(kCream, (pl.in ? 0.55f : 0.35f) * alpha));
        f.bold.draw(g, state, x + 22, y + 78, ss);
        {
            const float tw = 66, th = 30, tx = x + w - tw - 16, ty = y + 44 - th * 0.5f;
            g.roundRect(tx, ty, tw, th, th * 0.5f, pl.in ? C(pc.alpha(alpha)) : C(Color(0.24f, 0.22f, 0.2f, alpha)));
            TextStyle ps;
            ps.size = 17, ps.align = kCenter | kMiddle, ps.tracking = 0.1f;
            ps.color = pl.in ? C(Color(0.06f, 0.05f, 0.04f, alpha)) : C(Color::hex(kCream, 0.6f * alpha));
            f.bold.draw(g, pl.in ? "ON" : "OFF", tx + tw * 0.5f, y + 45, ps);
        }
        if (focus && (pads().lastDevice() == Pads::kKeyboard || pads().lastDevice().empty() || app_.pointer().visible)) {
            TextStyle ks;
            ks.size = 24, ks.align = kRight | kMiddle, ks.color = C(Color::hex(kCream, 0.5f * alpha));
            f.icons.draw(g, f.icon(app_.pointer().visible ? "mouse" : "keyboard"), x + w - 16, y + 78, ks);
        }
        if (!pl.in) {
            // JOIN
            const float cy = y + colH * 0.5f + 20;
            const bool hov = hoverIs(kHitJoin, p);
            const float r = 54;
            g.glow(x + w * 0.5f - r, cy - r, 2 * r, 2 * r, r, hov ? 30 : 16, C(pc.alpha((hov ? 0.5f : 0.2f) * alpha)));
            g.roundRect(x + w * 0.5f - r, cy - r, 2 * r, 2 * r, r, C(pc.alpha((hov ? 0.9f : 0.22f) * alpha)));
            TextStyle is;
            is.size = 64, is.align = kCenter | kMiddle, is.color = hov ? C(Color::hex(kInk, alpha)) : C(pc.alpha(alpha));
            f.icons.draw(g, f.icon("person_add"), x + w * 0.5f, cy, is);
            TextStyle js;
            js.size = 30, js.tracking = 0.16f, js.align = kCenter | kMiddle, js.color = C(Color::hex(kCream, 0.9f * alpha));
            f.bold.draw(g, "JOIN", x + w * 0.5f, cy + r + 34, js);
            TextStyle hs;
            hs.size = 20, hs.align = kCenter | kMiddle, hs.color = C(Color::hex(kCream, 0.45f * alpha));
            f.body.draw(g, "Press GREEN on a controller", x + w * 0.5f, cy + r + 70, hs);
            f.body.draw(g, "or click here", x + w * 0.5f, cy + r + 96, hs);
            hits_.push_back({Rect{x, y, w, colH}, kHitJoin, p, kRowJoin});
            return;
        }
        hits_.push_back({Rect{x, y, w, kCardH}, kHitRow, p, kRowJoin});
        for (int r = kRowPart; r < kRows; ++r) {
            const float ry = rowY(r) + dy, rh = rowH(r);
            drawRow(g, p, r, x + 12, ry, w - 24, rh, alpha);
            hits_.push_back({Rect{x + 12, ry, w - 24, rh}, kHitRow, p, r});
        }
    }

    bool hoverIs(Kind k, int p, int row = -1) const {
        if (hover_ < 0 || hover_ >= int(hits_.size())) return false;
        const Hit& h = hits_[size_t(hover_)];
        return h.kind == k && h.player == p && (row < 0 || h.row == row);
    }

    void drawRow(Gfx& g, int p, int r, float x, float y, float w, float h, float alpha) {
        Fonts& f = fonts();
        const Player& pl = pl_[p];
        const Color pc = Color::hex(kPlayerColor[p]);
        const bool sel = pl.row == r;
        const float cy = y + h * 0.5f;
        if (r == kRowReady) {
            const bool all = allReady();
            const Color fill = pl.ready ? pc : Color(1, 1, 1, 0.06f);
            if (sel || pl.ready) g.glow(x, y, w, h, 14, sel ? 26 : 14, C(pc.alpha((sel ? 0.45f : 0.25f) * alpha)));
            g.roundRect(x, y, w, h, 14, C(fill.alpha(alpha)));
            g.roundRectOutline(x, y, w, h, 14, sel ? 3 : 1.5f, C(pc.alpha((sel ? 1.f : 0.5f) * alpha)));
            TextStyle st;
            st.size = 30, st.tracking = 0.16f, st.align = kCenter | kMiddle;
            st.color = pl.ready ? C(Color::hex(kInk, alpha)) : C(Color::hex(kCream, alpha));
            const char* label = pl.ready ? (all && sel ? "PLAY!" : "READY!") : "READY?";
            TextStyle is;
            is.size = 30, is.align = kRight | kMiddle, is.color = st.color;
            const float lw = f.bold.measure(label, 30, 0.16f);
            f.icons.draw(g, f.icon(pl.ready ? "check_circle" : "radio_button_unchecked"), x + w * 0.5f - lw * 0.5f - 8, cy, is);
            f.bold.draw(g, label, x + w * 0.5f + 17, cy + 1, st);
            return;
        }
        if (sel) {
            g.glow(x, y, w, h, 12, 20, C(pc.alpha(0.3f * alpha)));
            g.roundRect(x, y, w, h, 12, C(Color(0.19f, 0.16f, 0.13f, 0.98f * alpha)));
            g.roundRectOutline(x, y, w, h, 12, 2, C(pc.alpha(0.95f * alpha)));
        } else {
            g.roundRect(x, y, w, h, 12, C(Color(0, 0, 0, 0.25f * alpha)));
        }
        if (r == kRowPads) {
            TextStyle is;
            is.size = 28, is.align = kLeft | kMiddle, is.color = C(Color::hex(sel ? kOrangeHi : kCream, (sel ? 1.f : 0.6f) * alpha));
            f.icons.draw(g, f.icon("sports_esports"), x + 16, cy, is);
            TextStyle st;
            st.size = 22, st.tracking = 0.16f, st.align = kLeft | kMiddle, st.color = C(Color::hex(kCream, (sel ? 1.f : 0.6f) * alpha));
            f.bold.draw(g, "GAMEPADS", x + 56, cy + 1, st);
            return;
        }
        TextStyle ls;
        ls.size = 16, ls.tracking = 0.2f, ls.align = kLeft | kMiddle, ls.color = C(Color::hex(sel ? kOrangeHi : kCream, (sel ? 0.95f : 0.45f) * alpha));
        const char* label = r == kRowPart ? "INSTRUMENT" : r == kRowDevice ? "CONTROLLER" : "DIFFICULTY";
        f.bold.draw(g, label, x + 16, y + 20, ls);
        std::string value;
        const char* icon = nullptr;
        if (r == kRowPart) {
            value = partName(pl.part);
            icon = pl.part == Part::Drums ? "album" : pl.part == Part::Bass ? "graphic_eq" : "music_note";
        } else if (r == kRowDevice) {
            const std::string dev = pads().playerDevice(p);
            value = dev.empty() ? "NONE" : upperOf(pads().name(dev));
            if (!dev.empty() && !pads().connected(dev)) value += " (OFF)";
            if (!dev.empty()) icon = dev == Pads::kKeyboard ? "keyboard" : instrumentIcon(pads().instrument(dev));
        } else {
            value = difficultyName(pl.diff);
        }
        const float vy = y + h - 30;
        float vx = x + 16;
        if (icon) {
            TextStyle is;
            is.size = 26, is.align = kLeft | kMiddle, is.color = C(pc.alpha(alpha));
            f.icons.draw(g, f.icon(icon), vx - 2, vy, is);
            vx += 32;
        }
        TextStyle vs;
        vs.size = r == kRowDevice ? 22 : 28, vs.tracking = 0.06f, vs.align = kLeft | kMiddle, vs.color = C(Color::hex(kCream, alpha));
        const float room = x + w - 44 - vx;
        f.bold.draw(g, fit(f.bold, value, vs.size, room, 0.06f), vx, vy + 1, vs);
        if (r == kRowDiff) {
            // four pips: the level, and which levels the chart has
            for (int d = 0; d < 4; ++d) {
                const float bx = x + w - 16 - float(4 - d) * 12, bh = 8 + float(d) * 5;
                const bool there = hasDiff(pl.part, Difficulty(d));
                const bool lit = d <= int(pl.diff);
                g.roundRect(bx, y + 26 - bh, 8, bh, 2,
                            lit ? C(pc.alpha(alpha)) : C(Color::hex(kCream, (there ? 0.25f : 0.08f) * alpha)));
            }
        }
        if (sel) {
            TextStyle cs;
            cs.size = 30, cs.align = kRight | kMiddle, cs.color = C(pc.alpha(alpha));
            f.icons.draw(g, f.icon("chevron_left"), x + w - 26, vy, cs);
            f.icons.draw(g, f.icon("chevron_right"), x + w - 2, vy, cs);
        }
    }

    void drawPlay(Gfx& g) {
        if (!ready_ || !ld_->ok) return;
        Fonts& f = fonts();
        const float x = kRightX, w = g.canvasW() - 72 - x;
        const float y = rowY(kRowReady) + kReadyH + 30, h = 80;
        const bool all = allReady();
        const bool hov = hover_ >= 0 && hover_ < int(hits_.size()) && hits_[size_t(hover_)].kind == kHitPlay;
        const float pulse = 0.5f + 0.5f * std::sin(t_ * 4.5f);
        if (all) {
            g.glow(x, y, w, h, 16, 30 + 14 * pulse + 30 * playPulse_, C(kOrange, 0.5f));
            g.roundRect(x, y, w, h, 16, C(hov ? kOrangeHi : kOrange));
        } else {
            g.roundRect(x, y, w, h, 16, C(Color(1, 1, 1, 0.04f)));
            g.roundRectOutline(x, y, w, h, 16, 1.5f, C(kOrange, 0.25f));
        }
        TextStyle st;
        st.size = 40, st.tracking = 0.24f, st.align = kCenter | kMiddle;
        st.color = all ? C(Color::hex(kInk)) : C(kCream, 0.35f);
        int waiting = 0;
        for (const Player& pl : pl_) waiting += pl.in && !pl.ready ? 1 : 0;
        const std::string label = all ? (list_.size() > 1 ? "PLAY THE SETLIST!" : "PLAY!")
                                      : "WAITING FOR " + std::to_string(waiting) + (waiting == 1 ? " PLAYER" : " PLAYERS");
        if (!all) st.size = 28;
        f.bold.draw(g, label, x + w * 0.5f, y + h * 0.5f + 1, st);
        hits_.push_back({Rect{x, y, w, h}, kHitPlay, 0, 0});
    }

    void drawToast(Gfx& g) {
        if (toastT_ <= 0 || toast_.empty()) return;
        Fonts& f = fonts();
        const float k = std::min(1.f, toastT_ / 0.3f);
        TextStyle st;
        st.size = 22, st.tracking = 0.14f, st.align = kRight | kMiddle, st.color = C(kOrangeHi, k);
        f.bold.draw(g, toast_, g.canvasW() - 72, kColTop - 26, st);
    }

    // The cover flies from the song list's big cover into its place.
    void drawCoverFlight(Gfx& g) {
        if (!fly_ || flyT_ >= 1) return;
        const float k = easeInOutCubic(flyT_);
        const Rect to = coverRect();
        const float x = lerpf(flyFrom_.x, to.x, k), y = lerpf(flyFrom_.y, to.y, k) - std::sin(k * 3.14159f) * 30;
        const float s = lerpf(flyFrom_.w, to.w, k);
        g.glow(x, y, s, s, 6, 40 + 30 * std::sin(k * 3.14159f), Color(0, 0, 0, 0.75f));
        drawCoverOf(g, cur_, x, y, s, 1.f);
        g.roundRectOutline(x, y, s, s, 2, 1.5f, Color(1, 1, 1, 0.12f));
    }

    App& app_;
    std::vector<SongInfo> list_;
    size_t cur_ = 0;
    std::shared_ptr<Loaded> ld_;
    std::thread worker_, thumbWorker_;
    std::shared_ptr<Thumbs> thumbs_;
    std::vector<Image> thumbImg_;
    Image cover_, guitarPic_, drumsPic_;
    bool picsLoaded_ = false, coverReady_ = false, thumbsReady_ = false;
    bool ready_ = false, closing_ = false, started_ = false, autostart_ = false;
    bool doneWaiting_ = false, doneNext_ = false, autoNext_ = false;
    float t_ = 0, anim_ = 0, a_ = 0, nextT_ = 0, playPulse_ = 0;
    Player pl_[Pads::kPlayers];
    int focus_ = 0, hover_ = -1;
    std::vector<Hit> hits_;
    std::string toast_;
    float toastT_ = 0;
    bool fly_ = false;
    Rect flyFrom_;
    float flyT_ = 0;
    PreviewLoop preview_;
};

}  // namespace

void setPickedCover(const std::string& songKey, const Rect& from) { gHandoff = {songKey, from}; }

std::unique_ptr<Screen> makePlaySetupScreen(App& app, const SongInfo& song) {
    return std::make_unique<PlaySetupScreen>(app, std::vector<SongInfo>{song});
}
std::unique_ptr<Screen> makePlaySetupScreen(App& app, std::vector<SongInfo> setlist) {
    return std::make_unique<PlaySetupScreen>(app, std::move(setlist));
}

}  // namespace gd00
