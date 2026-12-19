// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Before a song (or a setlist): the band gets ready.
//
// LEFT third: the cover (flown in from the song list's big cover; a setlist:
// the current song's cover over the next ones, and the setlist under it),
// then the song's parts: the origin game's difficulty dots, the notes and
// Star Power / Overdrive phrases of the difficulty chosen, and the rules.
// RIGHT two thirds: the song and band on top, then one column per player
// (Pads::kPlayers) in the player's colour, in steps like Rock Band's:
//   1 INSTRUMENT: the parts (the ones the chart has) and the CONTROLLER;
//   2 DIFFICULTY: EASY .. EXPERT, each with how hard it is for that part
//     (notes, notes a second, the busiest two seconds, chords, phrases);
//   3 READY.
// GREEN picks and goes on, BACK steps back (on the first step: a bound
// controller leaves, else the screen closes). START skips to READY with the
// choices shown. When every player in is READY, PLAY! starts the song. The
// card's ON / OFF joins or drops a player.
//
// Input: a controller bound to a player drives that player's column; the
// keyboard, the legend and unbound devices drive the focused column (BLUE /
// ORANGE move it; the mouse hovers it). GREEN on an unbound controller joins
// it as the next free player. The mouse: every item, the step dots (back to
// a step), ON / OFF and PLAY! are hovered and clicked.
//
// Gameplay plays one highway for now: the first ready player (in slot order)
// plays. A setlist plays its songs in turn: PlaySession::onDone(Next) brings
// the next song's chart and stems here and starts it; a song left or failed
// (Quit) comes back here; the end of the setlist and SongList go back to
// whatever opened this screen (the song list); MainMenu: App::popToRoot.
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
#include "songs/song_stats.h"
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
            pl.cursor = int(pl.part);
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
                for (int p = 0; p < Pads::kPlayers; ++p) fixDifficulty(p), fixCursor(p);
                stats_ = songStats(*ld_->chart);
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
        l.push_back({Action::Confirm, "PICK"});
        l.push_back({Action::Back, "BACK"});
        l.push_back({Action::Blue, "PREV PLAYER"});
        l.push_back({Action::Orange, "NEXT PLAYER"});
        l.push_back({Action::Gamepads, "GAMEPADS"});
        l.push_back({Action::Start, allReady() ? "PLAY!" : "READY"});
        return l;
    }

    void update(App& app, float dt) override {
        t_ += dt;
        anim_ = closing_ ? std::max(0.f, anim_ - dt * 4) : std::min(1.f, anim_ + dt * 3.2f);
        if (fly_) flyT_ = std::min(1.f, flyT_ + dt / 0.55f);
        toastT_ = std::max(0.f, toastT_ - dt);
        for (Player& pl : pl_) {
            pl.pulse = std::max(0.f, pl.pulse - dt * 3), pl.shake = std::max(0.f, pl.shake - dt * 3);
            pl.stageT = std::min(1.f, pl.stageT + dt / 0.28f);
        }
        playPulse_ = std::max(0.f, playPulse_ - dt * 2);

        // Back from a song.
        if (doneWaiting_ && app.top() == this) {
            doneWaiting_ = false, started_ = false;
            preview_.reset();
            // back to the difficulty step (START: straight to READY again)
            for (int p = 0; p < Pads::kPlayers; ++p)
                if (pl_[p].in) goStage(p, kStageDiff);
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
                    if (pl.in) pl.stage = kStageReady;
                start(app);
                return;
            }
        }
        if (autostart_ && ready_ && ld_->ok && t_ > 0.8f && !started_) {
            autostart_ = false;
            for (Player& pl : pl_)
                if (pl.in) pl.stage = kStageReady;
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
            case Action::Up: moveCursor(p, -1); break;
            case Action::Down: moveCursor(p, 1); break;
            case Action::Left:
            case Action::Right: {
                const int dir = a == Action::Left ? -1 : 1;
                if (pl.stage == kStagePart && pl.cursor == kCurDevice) cycleDevice(p, dir);
                else if (pl.stage == kStagePart && pl.cursor == kCurCard) setIn(p, false);
                break;
            }
            case Action::Blue:
            case Action::Orange:  // a bound guitar's frets: its controller
                if (pl.stage == kStagePart && pl.cursor == kCurDevice) cycleDevice(p, a == Action::Blue ? -1 : 1);
                break;
            case Action::Confirm: pickItem(app, p, pl.cursor); break;
            case Action::Start:
                if (allReady()) start(app);
                else if (!pl.ready()) sfx(Sfx::Confirm2), goStage(p, kStageReady);
                else refuse(p, "WAITING FOR THE OTHER PLAYERS");
                break;
            case Action::Back: stepBack(p, keyboardLike); break;
            default: break;
        }
    }

private:
    // A column's steps (Rock Band's): the instrument and the controller, the
    // difficulty, ready.
    enum Stage { kStagePart, kStageDiff, kStageReady, kStages };
    // The cursor on the instrument step: the card (ON / OFF), a part, the controller.
    static constexpr int kCurCard = -1, kCurDevice = 3;
    struct Player {
        bool in = false;
        int stage = kStagePart;
        int cursor = 0;  // the instrument step: kCurCard, a Part, kCurDevice; the difficulty step: a Difficulty
        Part part = Part::Guitar;
        Difficulty diff = Difficulty::Medium;
        float pulse = 0, shake = 0, stageT = 1;
        bool ready() const { return stage == kStageReady; }
    };
    // Click boxes.
    enum Kind { kHitItem, kHitJoin, kHitPlay, kHitToggle, kHitStep };
    struct Hit {
        Rect r;
        Kind kind;
        int player = 0, index = 0;  // kHitItem: the cursor value; kHitStep: the stage
        int stage = 0;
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
            if (pl.in && !pl.ready()) return false;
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
        pl.in = in, pl.pulse = 1;
        if (p > 0) pads().setPlayerOn(p, in);
        if (in) fixPart(p), fixDifficulty(p), goStage(p, kStagePart);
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
            if (pads().instrument(dev) == IT::Drums && has(Part::Drums)) pl_[p].part = Part::Drums, fixDifficulty(p), fixCursor(p);
            focus_ = p;
            return;
        }
        refuse(-1, "EVERY PLAYER HAS A CONTROLLER");
    }

    // A column to a step; its cursor on the choice made there.
    void goStage(int p, int st) {
        Player& pl = pl_[p];
        if (pl.stage != st) pl.stageT = 0;
        pl.stage = st, pl.pulse = 1;
        fixCursor(p);
        if (st == kStageReady && allReady()) playPulse_ = 1;
    }
    void fixCursor(int p) {
        Player& pl = pl_[p];
        if (pl.stage == kStagePart && pl.cursor != kCurCard && pl.cursor != kCurDevice) pl.cursor = int(pl.part);
        if (pl.stage == kStageDiff) pl.cursor = int(pl.diff);
    }
    // Back: READY -> DIFFICULTY -> INSTRUMENT -> (a bound controller leaves; else the screen closes).
    void stepBack(int p, bool keyboardLike) {
        Player& pl = pl_[p];
        if (pl.stage > kStagePart) {
            sfx(Sfx::Back);
            goStage(p, pl.stage - 1);
            if (pl.stage == kStagePart) pl.cursor = int(pl.part);
            return;
        }
        if (!keyboardLike && p > 0) setIn(p, false);
        else close();
    }

    // Can the cursor stand on `c` in the column's step?
    bool selectable(int p, int c) const {
        const Player& pl = pl_[p];
        if (pl.stage == kStagePart) return c == kCurCard || c == kCurDevice || (c >= 0 && c < 3 && has(Part(c)));
        if (pl.stage == kStageDiff) return c >= 0 && c < 4 && hasDiff(pl.part, Difficulty(c));
        return false;
    }
    void moveCursor(int p, int d) {
        Player& pl = pl_[p];
        if (pl.stage == kStageReady) return sfx(Sfx::Oops);
        const int lo = pl.stage == kStagePart ? kCurCard : 0, hi = pl.stage == kStagePart ? kCurDevice : 3;
        for (int c = pl.cursor + d; c >= lo && c <= hi; c += d)
            if (selectable(p, c)) {
                pl.cursor = c;
                return sfx(d < 0 ? Sfx::Up : Sfx::Down);
            }
        sfx(Sfx::Oops);
    }

    std::vector<std::string> bindOptions(int p) const {
        std::vector<std::string> v = pads().devices();
        const std::string cur = pads().playerDevice(p);
        if (!cur.empty() && std::find(v.begin(), v.end(), cur) == v.end()) v.push_back(cur);
        if (p > 0) v.push_back("");
        return v;
    }
    void cycleDevice(int p, int dir) {
        const auto v = bindOptions(p);
        if (v.size() < 2) return refuse(p, "NO OTHER CONTROLLER");
        auto it = std::find(v.begin(), v.end(), pads().playerDevice(p));
        int k = it == v.end() ? 0 : int(it - v.begin());
        k = (k + dir + int(v.size())) % int(v.size());
        pads().setPlayerDevice(p, v[size_t(k)]);
        pl_[p].pulse = 1;
        sfx(dir < 0 ? Sfx::Up : Sfx::Down);
    }

    // GREEN (or a click) on an item of the column's step.
    void pickItem(App& app, int p, int item) {
        Player& pl = pl_[p];
        pl.cursor = item;
        if (pl.stage == kStagePart) {
            if (item == kCurCard) return setIn(p, !pl.in);
            if (item == kCurDevice) return cycleDevice(p, 1);
            if (!has(Part(item))) return refuse(p, "NOT IN THIS SONG");
            pl.part = Part(item);
            fixDifficulty(p);
            sfx(Sfx::Confirm);
            return goStage(p, kStageDiff);
        }
        if (pl.stage == kStageDiff) {
            if (!hasDiff(pl.part, Difficulty(item))) return refuse(p, "NOT CHARTED");
            pl.diff = Difficulty(item);
            sfx(Sfx::Confirm2);
            return goStage(p, kStageReady);
        }
        if (allReady()) start(app);
        else refuse(p, "WAITING FOR THE OTHER PLAYERS");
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
        s.hasNext = cur_ + 1 < list_.size();  // a setlist song after this one (NEXT SONG)
        s.fromCareer = false;                 // Quickplay for now
        {
            std::lock_guard<std::mutex> lk(ld_->m);
            s.chart = ld_->chart;
            s.stems = std::move(ld_->stems);
        }
        s.onDone = [this](App& a, PlayExit e) {
            switch (e) {
                case PlayExit::MainMenu: a.popToRoot(); break;  // this screen goes too
                case PlayExit::SongList:
                    // back to whatever opened this screen: gone as the song's screen closes
                    closing_ = true, anim_ = 0, started_ = false;
                    break;
                default:
                    doneWaiting_ = true;
                    doneNext_ = e == PlayExit::Next;
                    break;
            }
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
        const int who = hit->player;
        Player& pl = pl_[who];
        if (p.moved && focus_ != who) focus_ = who;
        if (p.clicked) focus_ = who, autoNext_ = false;
        switch (hit->kind) {
            case kHitJoin:
                if (p.clicked) setIn(who, true);
                break;
            case kHitToggle:
                if (p.clicked) setIn(who, !pl.in);
                break;
            case kHitStep:
                if (p.clicked && hit->index < pl.stage) {
                    sfx(Sfx::Back);
                    goStage(who, hit->index);
                }
                break;
            case kHitItem:
                if (hit->stage != pl.stage) break;
                if (p.moved && pl.cursor != hit->index && selectable(who, hit->index)) {
                    sfx(hit->index < pl.cursor ? Sfx::Up : Sfx::Down);
                    pl.cursor = hit->index;
                }
                if (!p.clicked) break;
                if (pl.stage == kStagePart && hit->index == kCurDevice) {
                    pl.cursor = kCurDevice;
                    cycleDevice(who, p.x > hit->r.x + hit->r.w * 0.5f ? 1 : -1);
                } else {
                    pickItem(app, who, hit->index);
                }
                break;
            default: break;
        }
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
            const float picW = 140;
            drawPic(g, p, x + 12, ry + 10, picW, rh - 20, on, 1.f);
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

    // The columns: the card (P1, ON / OFF), the step dots, the step's items.
    static constexpr float kColTop = 262, kColBottom = 846, kCardH = 96, kStepsH = 56;
    static constexpr float kItemTop = kColTop + kCardH + kStepsH + 4, kItemBottom = kColBottom - 14;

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
        const float colH = kColBottom - kColTop, dy = y - kColTop;
        // the column
        if (pl.in) {
            g.glow(x, y, w, colH, 16, 26 + 10 * pl.pulse, C(pc.alpha((pl.ready() ? 0.32f : 0.14f) * alpha)));
            g.roundRect(x, y, w, colH, 16, C(Color(1, 1, 1, 0.045f * alpha)));
            g.rectGradient(x, y, w, 160, C(pc.alpha(0.16f * alpha)), Color(0, 0, 0, 0));
        } else {
            g.roundRect(x, y, w, colH, 16, C(Color(1, 1, 1, 0.02f * alpha)));
        }
        g.roundRectOutline(x, y, w, colH, 16, focus ? 2.5f : 1.5f, C(pc.alpha((pl.in ? (focus ? 0.85f : 0.4f) : (focus ? 0.5f : 0.15f)) * alpha)));
        g.roundRect(x + 18, y, w - 36, 5, 2.5f, C(pc.alpha((pl.in ? 1.f : 0.35f) * alpha)));
        // the card: PLAYER N, the step, ON / OFF
        const bool cardSel = pl.in && pl.stage == kStagePart && pl.cursor == kCurCard;
        if (cardSel) {
            g.roundRect(x + 6, y + 10, w - 12, kCardH - 14, 12, C(Color(0.2f, 0.16f, 0.13f, 0.9f * alpha)));
            g.roundRectOutline(x + 6, y + 10, w - 12, kCardH - 14, 12, 2, C(pc.alpha(0.95f * alpha)));
        }
        TextStyle ts;
        ts.size = 34, ts.tracking = 0.04f, ts.align = kLeft | kMiddle, ts.color = C(Color::hex(kCream, (pl.in ? 1.f : 0.5f) * alpha));
        f.title.draw(g, "P" + std::to_string(p + 1), x + 22, y + 42, ts);
        TextStyle ss;
        ss.size = 18, ss.tracking = 0.14f, ss.align = kLeft | kMiddle;
        const std::string state = !pl.in ? "OFF" : pl.ready() ? std::string("READY!") : std::string("GETTING READY");
        ss.color = pl.ready() ? C(pc.alpha(alpha)) : C(Color::hex(kCream, (pl.in ? 0.55f : 0.35f) * alpha));
        f.bold.draw(g, state, x + 22, y + 74, ss);
        {
            const float tw = 66, th = 30, tx = x + w - tw - 16, ty = y + 42 - th * 0.5f;
            const bool hov = hoverIs(kHitToggle, p);
            g.roundRect(tx, ty, tw, th, th * 0.5f, pl.in ? C(pc.alpha(alpha)) : C(Color(0.24f, 0.22f, 0.2f, alpha)));
            if (hov) g.roundRectOutline(tx - 2, ty - 2, tw + 4, th + 4, th * 0.5f + 2, 2, C(Color::hex(kCream, 0.9f * alpha)));
            TextStyle ps;
            ps.size = 17, ps.align = kCenter | kMiddle, ps.tracking = 0.1f;
            ps.color = pl.in ? C(Color(0.06f, 0.05f, 0.04f, alpha)) : C(Color::hex(kCream, 0.6f * alpha));
            f.bold.draw(g, pl.in ? "ON" : "OFF", tx + tw * 0.5f, y + 43, ps);
            if (pl.in) hits_.push_back({Rect{tx - 6, ty - 6, tw + 12, th + 12}, kHitToggle, p});
        }
        if (focus && (pads().lastDevice() == Pads::kKeyboard || pads().lastDevice().empty() || app_.pointer().visible)) {
            TextStyle ks;
            ks.size = 24, ks.align = kRight | kMiddle, ks.color = C(Color::hex(kCream, 0.5f * alpha));
            f.icons.draw(g, f.icon(app_.pointer().visible ? "mouse" : "keyboard"), x + w - 16, y + 74, ks);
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
            hits_.push_back({Rect{x, y + kCardH, w, colH - kCardH}, kHitJoin, p});
            return;
        }
        drawSteps(g, p, x, y + kCardH, w, alpha);
        // the step's items slide in from the right
        const float k = easeOutCubic(pl.stageT);
        const float ox = (1 - k) * 28, ca = alpha * (0.15f + 0.85f * k);
        const float ix = x + 12 + ox, iw = w - 24;
        if (pl.stage == kStagePart) {
            float iy = kItemTop + dy;
            const float ih = 78;
            for (int q = 0; q < 3; ++q) {
                drawPartItem(g, p, q, ix, iy, iw, ih, ca);
                hits_.push_back({Rect{ix, iy, iw, ih}, kHitItem, p, q, kStagePart});
                iy += ih + 8;
            }
            iy += 10;
            drawDeviceItem(g, p, ix, iy, iw, 70, ca);
            hits_.push_back({Rect{ix, iy, iw, 70}, kHitItem, p, kCurDevice, kStagePart});
            TextStyle hs;
            hs.size = 17, hs.tracking = 0.12f, hs.align = kCenter | kMiddle, hs.color = C(Color::hex(kCream, 0.38f * ca));
            f.bold.draw(g, "PICK YOUR INSTRUMENT", x + w * 0.5f + ox, kItemBottom + dy - 16, hs);
        } else if (pl.stage == kStageDiff) {
            float iy = kItemTop + dy;
            const float ih = 96;
            for (int d = 0; d < 4; ++d) {
                drawDiffItem(g, p, d, ix, iy, iw, ih, ca);
                hits_.push_back({Rect{ix, iy, iw, ih}, kHitItem, p, d, kStageDiff});
                iy += ih + 8;
            }
        } else {
            drawReadyStep(g, p, x + ox, y, w, ca);
        }
    }

    // 1 - 2 - 3: done steps are ticked (a click goes back to one), the
    // current one named.
    void drawSteps(Gfx& g, int p, float x, float y, float w, float alpha) {
        Fonts& f = fonts();
        const Player& pl = pl_[p];
        const Color pc = Color::hex(kPlayerColor[p]);
        const float cy = y + 22, r = 13, step = 40;
        for (int i = 0; i < kStages; ++i) {
            const float cx = x + 32 + float(i) * step;
            const bool done = i < pl.stage, cur = i == pl.stage;
            if (i + 1 < kStages) g.rect(cx + r + 2, cy - 1, step - 2 * r - 4, 2, C(Color::hex(kCream, (done ? 0.5f : 0.14f) * alpha)));
            const bool hov = done && hoverIs(kHitStep, p, i);
            if (done) {
                g.roundRect(cx - r, cy - r, 2 * r, 2 * r, r, C(pc.alpha(alpha)));
                if (hov) g.roundRectOutline(cx - r - 3, cy - r - 3, 2 * r + 6, 2 * r + 6, r + 3, 2, C(Color::hex(kCream, 0.9f * alpha)));
                TextStyle is;
                is.size = 20, is.align = kCenter | kMiddle, is.color = C(Color::hex(kInk, alpha));
                f.icons.draw(g, f.icon(hov ? "undo" : "check"), cx, cy, is);
                hits_.push_back({Rect{cx - r - 6, cy - r - 6, 2 * r + 12, 2 * r + 12}, kHitStep, p, i});
            } else {
                if (cur) g.roundRect(cx - r, cy - r, 2 * r, 2 * r, r, C(pc.alpha(0.25f * alpha)));
                g.roundRectOutline(cx - r, cy - r, 2 * r, 2 * r, r, cur ? 2.f : 1.5f, C(cur ? pc.alpha(alpha) : Color::hex(kCream, 0.2f * alpha)));
                TextStyle ns;
                ns.size = 16, ns.align = kCenter | kMiddle, ns.color = C(Color::hex(kCream, (cur ? 1.f : 0.35f) * alpha));
                f.bold.draw(g, std::to_string(i + 1), cx, cy + 1, ns);
            }
        }
        static const char* names[kStages] = {"INSTRUMENT", "DIFFICULTY", "READY!"};
        TextStyle ls;
        ls.size = 18, ls.tracking = 0.14f, ls.align = kLeft | kMiddle, ls.color = C(pc.alpha(alpha));
        const float lx = x + 32 + float(kStages - 1) * step + r + 14;
        f.bold.draw(g, fit(f.bold, names[pl.stage], 18, x + w - 14 - lx, 0.14f), lx, cy + 1, ls);
        g.rect(x + 16, y + kStepsH - 6, w - 32, 1, C(Color::hex(kCream, 0.08f * alpha)));
    }

    bool hoverIs(Kind k, int p, int index = -99) const {
        if (hover_ < 0 || hover_ >= int(hits_.size())) return false;
        const Hit& h = hits_[size_t(hover_)];
        return h.kind == k && h.player == p && (index == -99 || h.index == index);
    }

    // An item's box: the cursor's in the player's colour.
    void itemBox(Gfx& g, int p, bool sel, float x, float y, float w, float h, float alpha) {
        const Color pc = Color::hex(kPlayerColor[p]);
        if (sel) {
            g.glow(x, y, w, h, 12, 18, C(pc.alpha(0.3f * alpha)));
            g.roundRect(x, y, w, h, 12, C(Color(0.19f, 0.16f, 0.13f, 0.98f * alpha)));
            g.roundRectOutline(x, y, w, h, 12, 2, C(pc.alpha(0.95f * alpha)));
        } else {
            g.roundRect(x, y, w, h, 12, C(Color(0, 0, 0, 0.25f * alpha)));
        }
    }

    // GUITAR / BASS / DRUMS with the picture and the origin game's rating.
    void drawPartItem(Gfx& g, int p, int q, float x, float y, float w, float h, float alpha) {
        Fonts& f = fonts();
        const Player& pl = pl_[p];
        const Part part = Part(q);
        const bool on = has(part), sel = pl.cursor == q;
        itemBox(g, p, sel, x, y, w, h, alpha);
        drawPic(g, q, x + 6, y + 6, 84, h - 12, on, alpha);
        static const char* names[3] = {"GUITAR", "BASS", "DRUMS"};
        const float tx = x + 98;
        TextStyle ns;
        ns.size = 23, ns.tracking = 0.1f, ns.align = kLeft | kMiddle, ns.color = C(Color::hex(kCream, (on ? 1.f : 0.3f) * alpha));
        f.bold.draw(g, names[q], tx, y + 27, ns);
        const SongInfo& s = list_[cur_];
        const int t = s.rbTier[q];
        TextStyle ts;
        ts.size = 14, ts.tracking = 0.1f, ts.align = kLeft | kMiddle;
        if (!on) {
            ts.color = C(Color::hex(kCream, 0.3f * alpha));
            f.bold.draw(g, "NOT IN THIS SONG", tx, y + 55, ts);
        } else if (t >= 0) {
            const float dw = drawDots(g, tx, y + 55, 14, std::min(t, 5), 5, t >= 6);
            ts.color = C(Color::hex(kCream, 0.5f * alpha));
            f.bold.draw(g, fit(f.bold, rbTierName(t), 14, x + w - 10 - (tx + dw + 6), 0.1f), tx + dw + 6, y + 56, ts);
        } else if (q == 0 && s.careerTier > 0) {
            ts.color = C(kOrange, 0.9f * alpha);
            f.bold.draw(g, "TIER " + std::to_string(s.careerTier) + " / " + std::to_string(s.careerTiers), tx, y + 56, ts);
        } else {
            ts.color = C(Color::hex(kCream, 0.3f * alpha));
            f.bold.draw(g, "NOT RATED", tx, y + 56, ts);
        }
        // the other players on this part (their colours)
        float dx = x + w - 14;
        for (int o = Pads::kPlayers - 1; o >= 0; --o)
            if (o != p && pl_[o].in && pl_[o].part == part && pl_[o].stage > kStagePart) {
                g.roundRect(dx - 10, y + 10, 10, 10, 5, C(Color::hex(kPlayerColor[o], alpha)));
                dx -= 14;
            }
        if (sel && on) {
            TextStyle cs;
            cs.size = 26, cs.align = kRight | kMiddle, cs.color = C(Color::hex(kPlayerColor[p], alpha));
            f.icons.draw(g, f.icon("chevron_right"), x + w - 6, y + h * 0.5f + 6, cs);
        }
    }

    void drawDeviceItem(Gfx& g, int p, float x, float y, float w, float h, float alpha) {
        Fonts& f = fonts();
        const bool sel = pl_[p].cursor == kCurDevice;
        const Color pc = Color::hex(kPlayerColor[p]);
        itemBox(g, p, sel, x, y, w, h, alpha);
        TextStyle ls;
        ls.size = 15, ls.tracking = 0.2f, ls.align = kLeft | kMiddle;
        ls.color = C(Color::hex(sel ? kOrangeHi : kCream, (sel ? 0.95f : 0.45f) * alpha));
        f.bold.draw(g, "CONTROLLER", x + 16, y + 19, ls);
        const std::string dev = pads().playerDevice(p);
        std::string value = dev.empty() ? "NONE" : upperOf(pads().name(dev));
        if (!dev.empty() && !pads().connected(dev)) value += " (OFF)";
        const float vy = y + h - 24;
        float vx = x + 16;
        if (!dev.empty()) {
            TextStyle is;
            is.size = 24, is.align = kLeft | kMiddle, is.color = C(pc.alpha(alpha));
            f.icons.draw(g, f.icon(dev == Pads::kKeyboard ? "keyboard" : instrumentIcon(pads().instrument(dev))), vx - 2, vy, is);
            vx += 30;
        }
        TextStyle vs;
        vs.size = 21, vs.tracking = 0.06f, vs.align = kLeft | kMiddle, vs.color = C(Color::hex(kCream, alpha));
        f.bold.draw(g, fit(f.bold, value, 21, x + w - 58 - vx, 0.06f), vx, vy + 1, vs);
        if (sel) {
            TextStyle cs;
            cs.size = 28, cs.align = kRight | kMiddle, cs.color = C(pc.alpha(alpha));
            f.icons.draw(g, f.icon("chevron_left"), x + w - 26, vy, cs);
            f.icons.draw(g, f.icon("chevron_right"), x + w - 2, vy, cs);
        }
    }

    // A difficulty with how hard it is for the player's part: a density bar
    // (notes a second; full at 8), the notes, the busiest two seconds, the
    // chords and the phrases.
    void drawDiffItem(Gfx& g, int p, int d, float x, float y, float w, float h, float alpha) {
        Fonts& f = fonts();
        const Player& pl = pl_[p];
        const Color pc = Color::hex(kPlayerColor[p]);
        const bool there = hasDiff(pl.part, Difficulty(d)), sel = pl.cursor == d;
        itemBox(g, p, sel, x, y, w, h, alpha);
        TextStyle ns;
        ns.size = 24, ns.tracking = 0.1f, ns.align = kLeft | kMiddle, ns.color = C(Color::hex(kCream, (there ? 1.f : 0.3f) * alpha));
        f.bold.draw(g, difficultyName(Difficulty(d)), x + 16, y + 22, ns);
        // four pips: the level
        for (int k = 0; k < 4; ++k) {
            const float bx = x + w - 16 - float(4 - k) * 11, bh = 7 + float(k) * 4.5f;
            g.roundRect(bx, y + 30 - bh, 7, bh, 2, k <= d ? C(pc.alpha((there ? 1.f : 0.3f) * alpha)) : C(Color::hex(kCream, 0.12f * alpha)));
        }
        TextStyle ls;
        ls.size = 17, ls.align = kLeft | kMiddle, ls.color = C(Color::hex(kCream, (sel ? 0.9f : 0.7f) * alpha));
        if (!there) {
            ls.color = C(Color::hex(kCream, 0.3f * alpha));
            f.body.draw(g, "Not charted", x + 16, y + 60, ls);
            return;
        }
        const TrackStats& st = stats_.at(pl.part, Difficulty(d));
        const float bx = x + 16, by = y + 41, bw = w - 32, bh = 6;
        g.roundRect(bx, by, bw, bh, 3, C(Color::hex(kCream, 0.08f * alpha)));
        const float kd = clampf(float(st.nps / 8.0), 0.02f, 1.f), kp = clampf(float(st.peakNps / 8.0), 0.f, 1.f);
        g.roundRect(bx, by, bw * kd, bh, 3, C(pc.alpha(alpha)));
        if (kp > kd) g.rect(bx + bw * kp - 1, by - 3, 2, bh + 6, C(Color::hex(kCream, 0.6f * alpha)));
        char nps[32];
        std::snprintf(nps, sizeof nps, "%.1f", st.nps);
        const std::string line1 = std::to_string(st.notes) + (pl.part == Part::Drums ? " HITS" : " NOTES") + "  \xC2\xB7  " + nps + " / SEC";
        f.body.draw(g, fit(f.body, line1, 17, w - 32), x + 16, y + 62, ls);
        char peak[32];
        std::snprintf(peak, sizeof peak, "%.1f", st.peakNps);
        const std::string line2 = std::to_string(st.chordPct()) + "% CHORDS  \xC2\xB7  " + std::to_string(st.phrases) +
                                  (pl.part == Part::Drums ? " OD" : " SP") + "  \xC2\xB7  PEAK " + peak;
        TextStyle l2 = ls;
        l2.size = 15, l2.color = C(Color::hex(kCream, 0.45f * alpha));
        f.body.draw(g, fit(f.body, line2, 15, w - 32), x + 16, y + 82, l2);
    }

    // READY: what the player picked (a click goes back to the difficulty)
    // and the READY badge (PLAY! when the whole band is).
    void drawReadyStep(Gfx& g, int p, float x, float y, float w, float alpha) {
        Fonts& f = fonts();
        const Player& pl = pl_[p];
        const Color pc = Color::hex(kPlayerColor[p]);
        const float dy = y - kColTop;
        const float ix = x + 12, iw = w - 24, iy = kItemTop + dy, ih = 236;
        const bool hov = hoverIs(kHitStep, p, kStageDiff) && hits_[size_t(hover_)].r.h > 100;
        g.roundRect(ix, iy, iw, ih, 12, C(Color(0, 0, 0, (hov ? 0.4f : 0.25f) * alpha)));
        if (hov) g.roundRectOutline(ix, iy, iw, ih, 12, 1.5f, C(pc.alpha(0.6f * alpha)));
        drawPic(g, int(pl.part), ix + (iw - 200) * 0.5f, iy + 12, 200, 100, true, alpha);
        TextStyle ns;
        ns.size = 28, ns.tracking = 0.12f, ns.align = kCenter | kMiddle, ns.color = C(Color::hex(kCream, alpha));
        f.bold.draw(g, partName(pl.part), ix + iw * 0.5f, iy + 134, ns);
        // the difficulty with its pips
        TextStyle ds = ns;
        ds.size = 22, ds.color = C(pc.alpha(alpha));
        const std::string dn = difficultyName(pl.diff);
        const float dw = f.bold.measure(dn, 22, 0.12f), pw = 4 * 11;
        const float dx = ix + (iw - dw - pw - 10) * 0.5f;
        ds.align = kLeft | kMiddle;
        f.bold.draw(g, dn, dx, iy + 170, ds);
        for (int k = 0; k < 4; ++k) {
            const float bx = dx + dw + 12 + float(k) * 11, bh = 7 + float(k) * 4.5f;
            g.roundRect(bx, iy + 178 - bh, 7, bh, 2, k <= int(pl.diff) ? C(pc.alpha(alpha)) : C(Color::hex(kCream, 0.12f * alpha)));
        }
        const std::string dev = pads().playerDevice(p);
        TextStyle cs;
        cs.size = 17, cs.align = kCenter | kMiddle, cs.color = C(Color::hex(kCream, 0.5f * alpha));
        f.body.draw(g, fit(f.body, dev.empty() ? "No controller" : pads().name(dev), 17, iw - 20), ix + iw * 0.5f, iy + 208, cs);
        hits_.push_back({Rect{ix, iy, iw, ih}, kHitStep, p, kStageDiff});
        // the badge
        const bool all = allReady(), focus = focus_ == p;
        const float bh = 76, by = kItemBottom + dy - bh;
        const bool bhov = hoverIs(kHitItem, p, 0);
        const float pulse = 0.5f + 0.5f * std::sin(t_ * 4.5f);
        g.glow(ix, by, iw, bh, 14, 12 + (all ? 8 * pulse : 0) + 10 * pl.pulse, C(pc.alpha(0.45f * alpha)));
        g.roundRect(ix, by, iw, bh, 14, C(pc.alpha(alpha)));
        if (bhov || focus) g.roundRectOutline(ix + 3, by + 3, iw - 6, bh - 6, 11, 2, C(Color::hex(kInk, 0.5f * alpha)));
        const char* label = all && (focus || bhov) ? "PLAY!" : "READY!";
        TextStyle st;
        st.size = 30, st.tracking = 0.16f, st.align = kCenter | kMiddle, st.color = C(Color::hex(kInk, alpha));
        const float lw = f.bold.measure(label, 30, 0.16f);
        TextStyle is;
        is.size = 30, is.align = kRight | kMiddle, is.color = st.color;
        f.icons.draw(g, f.icon(all && (focus || bhov) ? "play_arrow" : "check_circle"), ix + iw * 0.5f - lw * 0.5f - 6, by + bh * 0.5f, is);
        f.bold.draw(g, label, ix + iw * 0.5f + 17, by + bh * 0.5f + 1, st);
        hits_.push_back({Rect{ix, by, iw, bh}, kHitItem, p, 0, kStageReady});
        TextStyle hs;
        hs.size = 16, hs.tracking = 0.12f, hs.align = kCenter | kMiddle;
        hs.color = C(Color::hex(kCream, (all ? 0.45f : 0.3f + 0.25f * pulse) * alpha));
        f.bold.draw(g, all ? "BACK: CHANGE" : "WAITING FOR THE BAND", ix + iw * 0.5f, by - 22, hs);
    }

    // An instrument's picture, cropped to the instrument (the pictures are
    // 1600 x 900), centred in the box; dark when the song lacks the part.
    void drawPic(Gfx& g, int q, float x, float y, float maxW, float maxH, bool on, float alpha) {
        const Image& pic = q == 2 ? drumsPic_ : guitarPic_;
        if (!pic.valid()) return;
        const float u0 = q == 2 ? 0.13f : 0.02f, u1 = q == 2 ? 0.92f : 0.99f;
        const float v0 = q == 2 ? 0.1f : 0.21f, v1 = q == 2 ? 0.99f : 0.83f;
        const float ar = (u1 - u0) * 1600.f / ((v1 - v0) * 900.f);
        float ph = maxH, pw = ph * ar;
        if (pw > maxW) pw = maxW, ph = pw / ar;
        const float k = on ? 1.f : 0.25f;
        const Color tint = q == 1 ? Color(0.75f * k, 0.85f * k, 1.f * k, (on ? 1.f : 0.5f) * alpha) : Color(k, k, k, (on ? 1.f : 0.5f) * alpha);
        g.image(pic, x + (maxW - pw) * 0.5f, y + (maxH - ph) * 0.5f, pw, ph, C(tint), u0, v0, u1, v1);
    }

    void drawPlay(Gfx& g) {
        if (!ready_ || !ld_->ok) return;
        Fonts& f = fonts();
        const float x = kRightX, w = g.canvasW() - 72 - x;
        const float y = kColBottom + 18, h = 72;
        const bool all = allReady();
        const bool hov = hover_ >= 0 && hover_ < int(hits_.size()) && hits_[size_t(hover_)].kind == kHitPlay;
        const float pulse = 0.5f + 0.5f * std::sin(t_ * 4.5f);
        if (all) {
            g.glow(x, y, w, h, 16, 24 + 12 * pulse + 30 * playPulse_, C(kOrange, 0.5f));
            g.roundRect(x, y, w, h, 16, C(hov ? kOrangeHi : kOrange));
        } else {
            g.roundRect(x, y, w, h, 16, C(Color(1, 1, 1, 0.04f)));
            g.roundRectOutline(x, y, w, h, 16, 1.5f, C(kOrange, 0.25f));
        }
        TextStyle st;
        st.size = 38, st.tracking = 0.24f, st.align = kCenter | kMiddle;
        st.color = all ? C(Color::hex(kInk)) : C(kCream, 0.35f);
        int waiting = 0;
        for (const Player& pl : pl_) waiting += pl.in && !pl.ready() ? 1 : 0;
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
    SongStats stats_;  // the chart's, per part and difficulty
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
