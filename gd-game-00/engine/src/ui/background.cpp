// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// The main menu's background: a wall of album covers, very dim and warm,
// drifting slowly (the GH7 prototype menus).
//
// THE WALL is a torus of W x H cells (cell 120 + gap 10 = 130 canvas units)
// a little bigger than the canvas, so it scrolls forever without seams and
// no cover is ever on screen twice at once. It is packed once per size:
// column by column, every free cell starts a cover of a random size (3x3,
// 2x2 or 1x1), falling back to smaller sizes where it does not fit (cells
// wrap around the torus edges) -- 1x1 always fits, so there are no holes.
//
// SONGS: each cover gets a song; the whole torus is the wall, so a song is on
// at most kMaxUses (5) covers of it at any time. Songs with the fewest uses
// go first and a song is kept off its neighbours where possible. Covers left
// without a song (only when songs x 5 < covers) are drawn as dark empty
// slots, scattered at random. When the song list changes (revision()), the
// wall is re-assigned keeping what it can, and changed covers cross-fade in a
// slow ripple.
//
// ART: a disc's own art (SongLibrary::cover) is loaded on a worker thread and
// uploaded in prepare() (2 per frame at most, cached by song, evicted when
// long unseen); without art (the normal case) a generated sleeve is drawn
// (ui/sleeve.h).
//
// PARALLAX: the pointer (mouse or a finger) pushes the wall. Moving it gives
// the wall a push the other way (pointer up -> a downward force) on top of
// the slow drift; the push decays with friction, so the wall coasts a little
// and settles back to its drift. The wall also leans a few units away from
// the pointer's position (relative to the screen centre) on a damped spring.
//
// GD00_FAKE_SONGS=N (environment) replaces the library with N made-up songs,
// to look at the wall without discs (N = 0: an empty library).
#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "app/app.h"
#include "app/registry.h"
#include "songs/library.h"
#include "ui/sleeve.h"
#include "ui/widgets.h"

namespace gd00 {
namespace wall {

constexpr float kCell = 120.f, kGap = 10.f, kPitch = kCell + kGap;
constexpr int kMaxUses = 5;

struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull) {}
    uint32_t next() {
        uint64_t z = (s += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return uint32_t((z ^ (z >> 31)) >> 16);
    }
    float uni() { return float(next() & 0xFFFFFF) / float(0x1000000); }
    int below(int n) { return n <= 0 ? 0 : int(next() % uint32_t(n)); }
};

struct Tile {
    int col = 0, row = 0, size = 1;
};

struct Layout {
    int W = 0, H = 0;
    std::vector<Tile> tiles;
    std::vector<int> owner;  // cell -> tile index
    int& at(int c, int r) { return owner[size_t(((r % H + H) % H) * W + (c % W + W) % W)]; }
    int at(int c, int r) const { return owner[size_t(((r % H + H) % H) * W + (c % W + W) % W)]; }
};

// Packs a W x H torus with no holes. Sizes: 3x3 ~16 %, 2x2 ~30 % of the
// starts, the rest 1x1 (and every fallback).
Layout pack(int W, int H, uint32_t seed) {
    Layout L;
    L.W = W, L.H = H;
    L.owner.assign(size_t(W * H), -1);
    Rng rng(seed);
    auto fits = [&](int c, int r, int s) {
        if (s > W || s > H) return false;
        for (int i = 0; i < s; ++i)
            for (int j = 0; j < s; ++j)
                if (L.at(c + i, r + j) >= 0) return false;
        return true;
    };
    for (int c = 0; c < W; ++c)
        for (int r = 0; r < H; ++r) {
            if (L.at(c, r) >= 0) continue;
            float u = rng.uni();
            int s = u < 0.16f ? 3 : u < 0.46f ? 2 : 1;
            while (s > 1 && !fits(c, r, s)) --s;
            int id = int(L.tiles.size());
            L.tiles.push_back({c, r, s});
            for (int i = 0; i < s; ++i)
                for (int j = 0; j < s; ++j) L.at(c + i, r + j) = id;
        }
    return L;
}

// The tiles touching tile `t` (sides and corners, across the torus edges).
void neighbours(const Layout& L, int t, std::vector<int>& out) {
    out.clear();
    const Tile& tl = L.tiles[size_t(t)];
    for (int i = -1; i <= tl.size; ++i)
        for (int j = -1; j <= tl.size; ++j) {
            if (i >= 0 && i < tl.size && j >= 0 && j < tl.size) continue;
            int o = L.at(tl.col + i, tl.row + j);
            if (o != t && std::find(out.begin(), out.end(), o) == out.end()) out.push_back(o);
        }
}

// Gives each tile a song in 0..nSongs-1 or -1 (empty slot); see the header
// comment for the rules. `prev` (per tile, may be empty): the songs to keep
// where fair (each song keeps at most its fair share of covers).
std::vector<int> assign(const Layout& L, int nSongs, const std::vector<int>& prev, uint32_t seed) {
    const int P = int(L.tiles.size());
    std::vector<int> out(size_t(P), -1);
    if (nSongs <= 0 || P == 0) return out;
    Rng rng(seed);
    std::vector<int> order(static_cast<size_t>(P));
    for (int i = 0; i < P; ++i) order[size_t(i)] = i;
    for (int i = P - 1; i > 0; --i) std::swap(order[size_t(i)], order[size_t(rng.below(i + 1))]);
    std::vector<int> uses(size_t(nSongs), 0);
    std::vector<int> nb;
    auto nearSame = [&](int t, int song) {
        neighbours(L, t, nb);
        for (int o : nb)
            if (out[size_t(o)] == song) return true;
        return false;
    };
    const int fair = std::min(kMaxUses, (P + nSongs - 1) / nSongs);
    if (int(prev.size()) == P)
        for (int t : order) {
            int s = prev[size_t(t)];
            if (s >= 0 && s < nSongs && uses[size_t(s)] < fair && !nearSame(t, s)) out[size_t(t)] = s, ++uses[size_t(s)];
        }
    for (int t : order) {
        if (out[size_t(t)] >= 0) continue;
        neighbours(L, t, nb);
        int best = -1, bestUses = kMaxUses, fallback = -1, fallbackUses = kMaxUses;
        int start = rng.below(nSongs);
        for (int k = 0; k < nSongs; ++k) {
            int s = (start + k) % nSongs;
            int u = uses[size_t(s)];
            if (u >= bestUses && u >= fallbackUses) continue;
            bool near = false;
            for (int o : nb) near = near || out[size_t(o)] == s;
            if (!near) {
                if (u < bestUses) best = s, bestUses = u;
                if (u == 0) break;
            } else if (u < fallbackUses) {
                fallback = s, fallbackUses = u;
            }
        }
        int s = best >= 0 ? best : fallback;
        if (s >= 0) out[size_t(t)] = s, ++uses[size_t(s)];
    }
    return out;
}

// ---- self-tests -------------------------------------------------------------------

bool packIsComplete(const Layout& L) {
    std::vector<int> seen(L.owner.size(), -1);
    for (int t = 0; t < int(L.tiles.size()); ++t) {
        const Tile& tl = L.tiles[size_t(t)];
        for (int i = 0; i < tl.size; ++i)
            for (int j = 0; j < tl.size; ++j) {
                size_t k = size_t(((tl.row + j) % L.H) * L.W + (tl.col + i) % L.W);
                if (seen[k] >= 0 || L.owner[k] != t) return false;  // overlap or wrong owner
                seen[k] = t;
            }
    }
    for (int v : seen)
        if (v < 0) return false;  // a hole
    return true;
}

SelfTest tPack("background: packed wall has no holes, no overlaps, 3 sizes", [] {
    for (uint32_t seed = 1; seed <= 30; ++seed)
        for (int W : {19, 24, 40}) {
            Layout L = pack(W, 13, seed);
            if (!packIsComplete(L)) return false;
            bool has[4] = {};
            for (const auto& t : L.tiles) has[t.size] = true;
            if (!has[1] || !has[2] || !has[3]) return false;
        }
    return true;
});

SelfTest tAssign("background: no song more than 5 times, empty slots only when songs x 5 < covers", [] {
    Layout L = pack(19, 13, 7);
    const int P = int(L.tiles.size());
    for (int n : {0, 1, 3, 10, 21, 40, 200, 3000}) {
        std::vector<int> a = assign(L, n, {}, uint32_t(n) + 11);
        std::vector<int> uses(size_t(std::max(n, 1)), 0);
        int empty = 0;
        for (int s : a) {
            if (s < 0) ++empty;
            else if (s >= n || ++uses[size_t(s)] > kMaxUses) return false;
        }
        if (empty != std::max(0, P - kMaxUses * n)) return false;
        if (n >= 40) {  // plenty of songs: no song next to itself
            std::vector<int> nb;
            for (int t = 0; t < P; ++t) {
                neighbours(L, t, nb);
                for (int o : nb)
                    if (a[size_t(t)] == a[size_t(o)]) return false;
            }
        }
    }
    // re-assignment with more songs keeps most covers
    std::vector<int> a = assign(L, 40, {}, 3), b = assign(L, 44, a, 4);
    int kept = 0;
    for (int t = 0; t < P; ++t) kept += a[size_t(t)] == b[size_t(t)];
    return kept * 10 >= P * 8;
});

}  // namespace wall

namespace {

using namespace wall;

// Made-up songs for GD00_FAKE_SONGS.
std::vector<SongInfo> fakeSongs(int n) {
    static const char* a[] = {"Midnight", "Electric", "Broken",  "Neon",   "Wild",    "Silver", "Burning", "Lonely",
                              "Velvet",   "Rebel",    "Thunder", "Paper",  "Golden",  "Static", "Crimson", "Hollow"};
    static const char* b[] = {"Highway", "Heart",  "Radio", "Engine", "Dreams", "Rain",   "Machine", "Summer",
                              "Riot",    "Avenue", "Ghost", "Fever",  "Signal", "Horses", "Saints",  "Revolution"};
    static const char* art[] = {"The Amplifiers", "Kate & The Volts", "Dead Batteries", "Johnny Lights",
                                "Sonic Parade",   "Mother Tongue",    "The Feedbacks",  "Lou Stratton",
                                "Velvet Sirens",  "Black Ribbon",     "The Overdrives", "Ziggy Moonstone"};
    std::vector<SongInfo> v;
    Rng rng(99);
    for (int i = 0; i < n; ++i) {
        SongInfo s;
        s.key = "fake/" + std::to_string(i);
        s.gameId = "fake";
        s.title = std::string(a[rng.below(16)]) + " " + b[rng.below(16)];
        if (rng.uni() < 0.25f) s.title += " (Live)";
        if (rng.uni() < 0.2f) s.title = std::string("The ") + s.title + " of " + b[rng.below(16)];
        s.artist = art[rng.below(12)];
        s.year = 1965 + rng.below(45);
        v.push_back(std::move(s));
    }
    return v;
}

// Loads disc art off the main thread.
class ArtLoader {
public:
    ~ArtLoader() {
        {
            std::lock_guard<std::mutex> lk(m_);
            stop_ = true;
        }
        cv_.notify_all();
        if (th_.joinable()) th_.join();
    }
    void request(int id, const std::string& key) {
        std::lock_guard<std::mutex> lk(m_);
        if (!th_.joinable()) th_ = std::thread([this] { run(); });
        todo_.push_back({id, key});
        cv_.notify_one();
    }
    // One finished cover, if any.
    bool poll(int& id, CoverPixels& px, bool& ok) {
        std::lock_guard<std::mutex> lk(m_);
        if (done_.empty()) return false;
        id = done_.front().id, ok = done_.front().ok, px = std::move(done_.front().px);
        done_.pop_front();
        return true;
    }

private:
    struct Job {
        int id;
        std::string key;
    };
    struct Done {
        int id;
        bool ok;
        CoverPixels px;
    };
    void run() {
        for (;;) {
            Job j;
            {
                std::unique_lock<std::mutex> lk(m_);
                cv_.wait(lk, [&] { return stop_ || !todo_.empty(); });
                if (stop_) return;
                j = std::move(todo_.front());
                todo_.pop_front();
            }
            Done d{j.id, false, {}};
            d.ok = SongLibrary::get().cover(j.key, 256, d.px) && d.px.w > 0 && d.px.h > 0 &&
                   d.px.rgba.size() >= size_t(d.px.w) * size_t(d.px.h) * 4;
            std::lock_guard<std::mutex> lk(m_);
            done_.push_back(std::move(d));
        }
    }
    std::mutex m_;
    std::condition_variable cv_;
    std::deque<Job> todo_;
    std::deque<Done> done_;
    bool stop_ = false;
    std::thread th_;
};

class CoverWall : public Background {
public:
    explicit CoverWall(App& app) : gfx_(&app.gfx()) {
        if (const char* e = std::getenv("GD00_FAKE_SONGS"); e && *e) fake_ = std::max(0, std::atoi(e));
    }
    ~CoverWall() override {
        for (auto& kv : art_)
            if (kv.second.img.valid()) gfx_->destroyImage(kv.second.img);
    }

    void update(App& app, float dt) override {
        dt = std::min(dt, 0.1f);
        t_ += dt;
        const float canvasW = std::max(app.gfx().canvasW(), 1280.f);
        int W = int(std::ceil(canvasW / kPitch)) + 4, H = int(std::ceil(1080.f / kPitch)) + 4;
        if (W != layout_.W || H != layout_.H) relayout(W, H);

        sinceAssign_ += dt;
        int rev = fake_ >= 0 ? 1 : SongLibrary::get().revision();
        if (rev != revision_ && sinceAssign_ > 2.f) {
            revision_ = rev;
            refreshSongs();
            reassign();
        }
        for (auto& s : state_) {
            if (s.delay > 0) s.delay -= dt;
            else s.fade = std::min(1.f, s.fade + dt / 1.4f);
        }

        parallax(app, dt, canvasW);

        // drift: left and slightly up, plus the pointer's push; wrapped to the torus
        const float tw = float(layout_.W) * kPitch, th = float(layout_.H) * kPitch;
        scrollX_ = std::fmod(scrollX_ + (-12.f + pushVX_) * dt + tw, tw);
        scrollY_ = std::fmod(scrollY_ + (-4.f + pushVY_) * dt + th, th);
        if (scrollX_ < 0) scrollX_ += tw;
        if (scrollY_ < 0) scrollY_ += th;
        const float ox = std::fmod(scrollX_ + leanX_ + 3 * kPitch + tw, tw);
        const float oy = std::fmod(scrollY_ + leanY_ + 3 * kPitch + th, th);
        for (size_t i = 0; i < layout_.tiles.size(); ++i) {
            const Tile& tl = layout_.tiles[i];
            TileState& s = state_[i];
            float px = std::fmod(float(tl.col) * kPitch + ox, tw) - 3 * kPitch;
            float py = std::fmod(float(tl.row) * kPitch + oy, th) - 3 * kPitch;
            s.x = px + kGap * 0.5f, s.y = py + kGap * 0.5f;
            s.sz = float(tl.size) * kCell + float(tl.size - 1) * kGap;
            s.visible = s.x < canvasW && s.x + s.sz > 0 && s.y < 1080.f && s.y + s.sz > 0;
        }
    }

    void prepare(App& app) override {
        Gfx& g = app.gfx();
        ++frame_;
        for (const auto& s : state_) {
            if (!s.visible) continue;
            for (int id : {s.song, s.prev}) {
                if (id < 0 || !pool_[size_t(id)].hasDiscArt) continue;
                auto it = art_.find(id);
                if (it == art_.end()) {
                    art_[id].requested = true;
                    loader_.request(id, pool_[size_t(id)].key);
                } else {
                    it->second.lastUsed = frame_;
                }
            }
        }
        int id;
        CoverPixels px;
        bool ok;
        for (int n = 0; n < 2 && loader_.poll(id, px, ok); ++n) {
            Art& a = art_[id];
            a.lastUsed = frame_;
            if (ok) a.img = g.createImage(px.w, px.h, px.rgba.data(), true);
        }
        if (art_.size() > 160) {
            for (auto it = art_.begin(); it != art_.end();) {
                if (frame_ - it->second.lastUsed > 600 && it->second.img.valid()) {
                    g.destroyImage(it->second.img);
                    it = art_.erase(it);
                } else {
                    ++it;
                }
            }
        }
    }

    void draw(Gfx& g) override {
        const float W = g.canvasW();
        g.rect(0, 0, W, 1080.f, Color::hex(0x0b0a09));
        // the slow "breathing" light wandering over the wall
        const float hx = W * (0.5f + 0.42f * std::sin(t_ * 0.045f + 0.7f));
        const float hy = 540.f + 380.f * std::sin(t_ * 0.031f + 2.1f);
        const float pulse = 0.75f + 0.25f * std::sin(t_ * 0.35f);
        const float inv = 1.f / (620.f * 620.f);
        for (auto& s : state_) {
            if (!s.visible) continue;
            float cx = s.x + s.sz * 0.5f - hx, cy = s.y + s.sz * 0.5f - hy;
            float light = 1.f + 0.5f * pulse * std::exp(-(cx * cx + cy * cy) * inv);
            s.lum = kBrightness * s.bright * light * (1.f + 0.07f * std::sin(t_ * 0.4f + s.phase));
        }
        // pass 1: empty slots under everything, then the sleeves' shapes
        for (const auto& s : state_) {
            if (!s.visible) continue;
            float k = s.lum / kBrightness;
            g.roundRect(s.x, s.y, s.sz, s.sz, 3.f, scale(Color::hex(0x27221d), k));
            g.roundRect(s.x + 1.5f, s.y + 1.5f, s.sz - 3.f, s.sz - 3.f, 2.f, scale(Color::hex(0x141211), k));
            // the ghost of a record in the empty sleeve slot
            float cx = s.x + s.sz * 0.5f, cy = s.y + s.sz * 0.5f, r = s.sz * 0.36f;
            g.roundRect(cx - r, cy - r, 2 * r, 2 * r, r, scale(Color::hex(0x1d1a17), k));
            r -= std::max(1.5f, s.sz * 0.012f);
            g.roundRect(cx - r, cy - r, 2 * r, 2 * r, r, scale(Color::hex(0x151312), k));
            r = s.sz * 0.1f;
            g.roundRect(cx - r, cy - r, 2 * r, 2 * r, r, scale(Color::hex(0x1b1815), k));
        }
        forEachCover([&](const TileState& s, int id, float a) {
            if (!hasArt(id)) drawSleeveShapes(g, pool_[size_t(id)], s.x, s.y, s.sz, grade(s.lum, a));
        });
        // pass 2: disc art (one texture each)
        forEachCover([&](const TileState& s, int id, float a) {
            if (hasArt(id)) g.imageSepia(art_[id].img, s.x, s.y, s.sz, s.sz, 0.6f, grade(s.lum * 1.1f, a));
        });
        // pass 3: the sleeves' text (font atlas)
        forEachCover([&](const TileState& s, int id, float a) {
            if (!hasArt(id)) drawSleeveText(g, pool_[size_t(id)], s.x, s.y, s.sz, grade(s.lum, a));
        });
    }

private:
    static constexpr float kBrightness = 0.21f;  // the wall's overall level (sleeve colours x this)

    struct TileState {
        int song = -1, prev = -1;  // into pool_
        float fade = 1, delay = 0;
        float bright = 1, phase = 0;
        float x = 0, y = 0, sz = 0, lum = 0;
        bool visible = false;
    };
    struct Art {
        Image img;
        bool requested = false;
        uint64_t lastUsed = 0;
    };

    // The pointer's force on the wall (see PARALLAX in the header comment).
    void parallax(App& app, float dt, float canvasW) {
        const Pointer& p = app.pointer();
        const bool live = p.visible && p.x >= 0 && p.y >= 0;
        // A touch that starts somewhere else (or the mouse coming back) is a jump, not a motion.
        const bool fresh = live && (!hadPointer_ || (p.touch && p.down && !wasDown_));
        if (live && !fresh && p.moved) {
            float dx = p.x - lastPX_, dy = p.y - lastPY_;
            const float d = std::sqrt(dx * dx + dy * dy), cap = 160.f;  // one frame's motion counts up to this
            if (d > cap) dx *= cap / d, dy *= cap / d;
            pushVX_ -= dx * kPush, pushVY_ -= dy * kPush;
            const float v = std::sqrt(pushVX_ * pushVX_ + pushVY_ * pushVY_);
            if (v > kMaxPush) pushVX_ *= kMaxPush / v, pushVY_ *= kMaxPush / v;
        }
        if (live) lastPX_ = p.x, lastPY_ = p.y;
        hadPointer_ = live;
        wasDown_ = p.down;
        // Friction: the push fades in about a second.
        const float fr = std::exp(-dt / 0.38f);
        pushVX_ *= fr, pushVY_ *= fr;
        if (std::fabs(pushVX_) < 0.01f) pushVX_ = 0;
        if (std::fabs(pushVY_) < 0.01f) pushVY_ = 0;
        // Lean away from where the pointer is (a damped spring, no overshoot to speak of).
        // (It stays where the pointer was last seen: a hidden mouse does not pull it back.)
        if (live) leanTX_ = -(p.x / canvasW - 0.5f) * 2.f * kLean, leanTY_ = -(p.y / 1080.f - 0.5f) * 2.f * kLean * 0.6f;
        const float tx = std::clamp(leanTX_, -kLean, kLean), ty = std::clamp(leanTY_, -kLean, kLean);
        const float k = 38.f, c = 2.f * std::sqrt(k) * 0.95f;
        leanVX_ += ((tx - leanX_) * k - leanVX_ * c) * dt;
        leanVY_ += ((ty - leanY_) * k - leanVY_ * c) * dt;
        leanX_ += leanVX_ * dt, leanY_ += leanVY_ * dt;
    }

    static constexpr float kPush = 0.25f;     // wall speed (units/s) per unit of pointer motion
    static constexpr float kMaxPush = 60.f;   // the strongest push (units/s); the drift is ~13
    static constexpr float kLean = 8.f;       // the lean at a screen edge (units)

    static Color scale(Color c, float k) { return {c.r * k, c.g * k, c.b * k, c.a}; }
    // warm, sepia-ish dimming
    static Color grade(float lum, float a) { return {lum * 1.0f, lum * 0.86f, lum * 0.68f, a}; }

    bool hasArt(int id) const {
        auto it = art_.find(id);
        return it != art_.end() && it->second.img.valid();
    }

    // Visible covers with their alpha: the previous song fading out, the new one in.
    template <class F>
    void forEachCover(F&& f) {
        for (const auto& s : state_) {
            if (!s.visible) continue;
            float e = easeInOutCubic(s.fade);
            if (s.prev >= 0 && e < 1.f) f(s, s.prev, 1.f - e);
            if (s.song >= 0 && e > 0.f) f(s, s.song, e);
        }
    }

    void relayout(int W, int H) {
        layout_ = pack(W, H, 0x6a6d21u);
        state_.assign(layout_.tiles.size(), TileState{});
        Rng rng(1234);
        for (auto& s : state_) s.bright = 0.78f + 0.4f * rng.uni(), s.phase = rng.uni() * 6.2832f;
        if (revision_ != -1) reassign();  // keep showing songs (new layout ripples in)
    }

    void refreshSongs() {
        std::vector<SongInfo> list = fake_ >= 0 ? fakeSongs(fake_) : SongLibrary::get().songs();
        active_.clear();
        for (auto& s : list) {
            auto it = poolIndex_.find(s.key);
            int id;
            if (it == poolIndex_.end()) {
                id = int(pool_.size());
                poolIndex_.emplace(s.key, id);
                pool_.push_back(s);
            } else {
                id = it->second;
                pool_[size_t(id)] = s;
            }
            active_.push_back(id);
        }
    }

    void reassign() {
        sinceAssign_ = 0;
        std::vector<int> toActive(pool_.size(), -1);
        for (int i = 0; i < int(active_.size()); ++i) toActive[size_t(active_[size_t(i)])] = i;
        std::vector<int> prev(state_.size(), -1);
        for (size_t i = 0; i < state_.size(); ++i)
            if (state_[i].song >= 0) prev[i] = toActive[size_t(state_[i].song)];
        std::vector<int> a = assign(layout_, int(active_.size()), prev, uint32_t(++assignCount_) * 7919u);
        Rng rng(uint64_t(assignCount_) + 5);
        for (size_t i = 0; i < state_.size(); ++i) {
            int song = a[i] >= 0 ? active_[size_t(a[i])] : -1;
            TileState& s = state_[i];
            if (song == s.song) continue;
            s.prev = s.fade < 0.5f ? s.prev : s.song;  // mid-fade: keep the one mostly shown
            s.song = song;
            s.fade = 0;
            s.delay = rng.uni() * 2.2f;
        }
    }

    Gfx* gfx_;
    int fake_ = -1;
    Layout layout_;
    std::vector<TileState> state_;
    std::vector<SongInfo> pool_;  // every song seen (append only), indexed by TileState::song
    std::unordered_map<std::string, int> poolIndex_;
    std::vector<int> active_;     // pool ids of the current song list
    int revision_ = -1, assignCount_ = 0;
    float sinceAssign_ = 100.f, t_ = 0, scrollX_ = 0, scrollY_ = 0;
    // parallax
    float pushVX_ = 0, pushVY_ = 0, leanX_ = 0, leanY_ = 0, leanVX_ = 0, leanVY_ = 0, leanTX_ = 0, leanTY_ = 0, lastPX_ = 0, lastPY_ = 0;
    bool hadPointer_ = false, wasDown_ = false;
    std::unordered_map<int, Art> art_;
    uint64_t frame_ = 0;
    ArtLoader loader_;
};

}  // namespace

std::unique_ptr<Background> Background::create(App& app) { return std::make_unique<CoverWall>(app); }

}  // namespace gd00
