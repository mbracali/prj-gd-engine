// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// The song list (makeSongListScreen): every song of the library that passes
// the caller's filter, grouped under the game (disc) it comes from by
// default, or by title / artist / year (BLUE cycles). Between the Guitar
// Hero 7 prototype's "My Songs" (charcoal, cream frame bars, an orange glowing
// row, sepia art) and Rock Band 3's list (dense rows, group headers, a big
// detail panel, quick group jumps, the preview after a short idle).
//
// LEFT: the rows (sleeve, title, artist, year, G / B / D parts), the current
// group's header pinned on top. RIGHT: the selected song's big cover with its
// record sliding out, the facts and the instrument tiles.
// Up / Down move, Left / Right jump between groups, ORANGE picks at random,
// CONFIRM calls SongListOptions::onPick. The list follows the library while
// it scans (the selection is kept by key).
//
// Dev aid: GD00_FAKE_SONGS=N lists N made-up songs spread over the games.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "app/app.h"
#include "app/registry.h"
#include "app/screen.h"
#include "audio/music_player.h"
#include "audio/sfx.h"
#include "core/math.h"
#include "render/font.h"
#include "render/gfx.h"
#include "songs/library.h"
#include "ui/sleeve.h"
#include "ui/widgets.h"

namespace gd00 {
namespace {

constexpr unsigned kOrange = 0xf27a1a, kOrangeHi = 0xffa24a;
constexpr unsigned kCream = 0xf2f0ea, kCreamBar = 0xe6dcc4, kInk = 0x141210;

constexpr float kHeadH = 56, kSongH = 72, kGap = 4;
constexpr float kStripY = 182, kStripH = 46;  // SORTING BY / the count, over the list
constexpr float kListTop = 240, kListBottom = 932;  // the list's view (canvas y)
constexpr float kBarTop = 164, kBarBottom = 946, kBarH = 10;

// ------------------------------------------------------------ sorting / grouping

enum class SortBy { Game, Title, Artist, Year, Count };

const char* sortName(SortBy s) {
    switch (s) {
        case SortBy::Game: return "GAME";
        case SortBy::Title: return "TITLE";
        case SortBy::Artist: return "ARTIST";
        case SortBy::Year: return "YEAR";
        default: return "";
    }
}

std::string upper(std::string s) {
    for (char& c : s)
        if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    return s;
}

// Lower case, a leading "The " / "A " and punctuation dropped (Rock Band style).
std::string sortKey(const std::string& s) {
    std::string t;
    for (char c : s) t += (c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : c;
    for (const char* art : {"the ", "a "})
        if (t.rfind(art, 0) == 0 && t.size() > std::char_traits<char>::length(art)) t = t.substr(std::char_traits<char>::length(art));
    size_t i = 0;
    while (i < t.size() && !std::isalnum(static_cast<unsigned char>(t[i])) && static_cast<unsigned char>(t[i]) < 0x80) ++i;
    return t.substr(i);
}

std::string letterOf(const std::string& s) {
    const std::string k = sortKey(s);
    if (k.empty() || !(k[0] >= 'a' && k[0] <= 'z')) return "#";
    return std::string(1, char(k[0] - 'a' + 'A'));
}

std::string groupOf(const SongInfo& s, SortBy by) {
    switch (by) {
        case SortBy::Game: return upper(gameDisplayName(s.gameId));
        case SortBy::Title: return letterOf(s.title);
        case SortBy::Artist: return letterOf(s.artist);
        case SortBy::Year: return s.year > 0 ? std::to_string(s.year / 10 * 10) + "S" : "YEAR UNKNOWN";
        default: return "";
    }
}

// One line of the list: a group header or a song (index into the songs).
struct Row {
    bool header = false;
    int song = -1;
    int group = 0;      // index of the group (0..)
    int count = 0;      // header: songs in the group
    std::string label;  // header: the group's name
};

// Sorts `songs` in place for `by` and returns the rows, a header before each group.
std::vector<Row> buildRows(std::vector<SongInfo>& songs, SortBy by) {
    auto byTitle = [](const SongInfo& a, const SongInfo& b) {
        const std::string ka = sortKey(a.title), kb = sortKey(b.title);
        return ka != kb ? ka < kb : a.key < b.key;
    };
    std::stable_sort(songs.begin(), songs.end(), [&](const SongInfo& a, const SongInfo& b) {
        switch (by) {
            case SortBy::Game:
                if (a.gameId != b.gameId) return a.gameId < b.gameId;
                break;
            case SortBy::Artist: {
                const std::string ka = sortKey(a.artist), kb = sortKey(b.artist);
                if (ka != kb) return ka < kb;
                break;
            }
            case SortBy::Year:
                if (a.year != b.year) return (a.year > 0 ? a.year : 99999) < (b.year > 0 ? b.year : 99999);
                break;
            default: break;
        }
        return byTitle(a, b);
    });
    std::vector<Row> rows;
    int head = -1;
    std::string last;
    for (size_t i = 0; i < songs.size(); ++i) {
        const std::string gname = groupOf(songs[i], by);
        if (head < 0 || gname != last) {
            Row h;
            h.header = true, h.label = gname, h.group = head < 0 ? 0 : rows[size_t(head)].group + 1;
            head = int(rows.size());
            rows.push_back(h);
            last = gname;
        }
        Row r;
        r.song = int(i), r.group = rows[size_t(head)].group;
        rows.push_back(r);
        ++rows[size_t(head)].count;
    }
    return rows;
}

SelfTest tSort("song list: grouped by game, then title / artist / year", [] {
    auto mk = [](const char* key, const char* game, const char* title, const char* artist, int year) {
        SongInfo s;
        s.key = key, s.gameId = game, s.title = title, s.artist = artist, s.year = year;
        return s;
    };
    std::vector<SongInfo> v = {mk("a", "gd-game-02", "Woman", "Wolfmother", 2005),
                               mk("b", "gd-game-01", "The Killing Moon", "Echo", 1984),
                               mk("c", "gd-game-02", "Carry On Wayward Son", "Kansas", 1976),
                               mk("d", "gd-game-01", "Ace of Spades", "Motorhead", 1980),
                               mk("e", "gd-game-05", "\"Heroes\"", "David Bowie", 0)};
    std::vector<Row> r = buildRows(v, SortBy::Game);
    bool ok = r.size() == 8 && r[0].header && r[0].count == 2 && r[0].label == "GUITAR HERO" &&
              v[size_t(r[1].song)].key == "d" && v[size_t(r[2].song)].key == "b" && r[3].header &&
              r[3].label == "GUITAR HERO II" && r[3].group == 1 && v[size_t(r[4].song)].key == "c" && r[6].group == 2;
    r = buildRows(v, SortBy::Title);  // "The Killing Moon" files under K, "Heroes" under H
    ok = ok && r[0].label == "A" && r[2].label == "C" && r[4].label == "H" && r[6].label == "K";
    r = buildRows(v, SortBy::Year);  // unknown years last
    ok = ok && r[0].label == "1970S" && r.back().song >= 0 && v[size_t(r.back().song)].key == "e" &&
         r[r.size() - 2].label == "YEAR UNKNOWN";
    return ok && letterOf("99 Problems") == "#" && sortKey("A Day in the Life") == "day in the life";
});

// Made-up songs (GD00_FAKE_SONGS) spread over the games, for screenshots.
std::vector<SongInfo> fakeSongs(int n) {
    static const char* a[] = {"Midnight", "Electric", "Broken",  "Neon",   "Wild",    "Silver", "Burning", "Lonely",
                              "Velvet",   "Rebel",    "Thunder", "Paper",  "Golden",  "Static", "Crimson", "Hollow"};
    static const char* b[] = {"Highway", "Heart",  "Radio", "Engine", "Dreams", "Rain",   "Machine", "Summer",
                              "Riot",    "Avenue", "Ghost", "Fever",  "Signal", "Horses", "Saints",  "Revolution"};
    static const char* art[] = {"The Amplifiers", "Kate & The Volts", "Dead Batteries", "Johnny Lights",
                                "Sonic Parade",   "Mother Tongue",    "The Feedbacks",  "Lou Stratton",
                                "Velvet Sirens",  "Black Ribbon",     "The Overdrives", "Ziggy Moonstone"};
    static const char* games[] = {"gd-game-01", "gd-game-02", "gd-game-03", "gd-game-04", "gd-game-05"};
    std::vector<SongInfo> v;
    unsigned x = 12345;
    auto rnd = [&](unsigned m) { x = x * 1103515245u + 12345u; return (x >> 16) % m; };
    for (int i = 0; i < n; ++i) {
        SongInfo s;
        s.key = "fake/" + std::to_string(i);
        s.gameId = games[rnd(5)];
        s.title = std::string(a[rnd(16)]) + " " + b[rnd(16)];
        if (rnd(4) == 0) s.title += " (Live)";
        s.artist = art[rnd(12)];
        s.album = std::string(b[rnd(16)]) + " " + a[rnd(16)];
        s.year = rnd(10) == 0 ? 0 : 1965 + int(rnd(45));
        s.parts = uint8_t(1u << unsigned(Part::Guitar));
        if (rnd(3) != 0) s.parts |= uint8_t(1u << unsigned(Part::Bass));
        if (s.gameId == std::string("gd-game-05") || rnd(4) == 0) s.parts |= uint8_t(1u << unsigned(Part::Drums));
        v.push_back(std::move(s));
    }
    return v;
}

// ------------------------------------------------------------ covers

// Loads disc art off the UI thread; the big cover jumps the queue.
class CoverLoader {
public:
    ~CoverLoader() {
        {
            std::lock_guard<std::mutex> lk(m_);
            stop_ = true;
        }
        cv_.notify_all();
        if (th_.joinable()) th_.join();
    }
    void request(const std::string& id, const std::string& key, int size, bool urgent) {
        std::lock_guard<std::mutex> lk(m_);
        if (!th_.joinable()) th_ = std::thread([this] { run(); });
        if (urgent) todo_.push_front({id, key, size});
        else todo_.push_back({id, key, size});
        cv_.notify_one();
    }
    bool poll(std::string& id, CoverPixels& px, bool& ok) {
        std::lock_guard<std::mutex> lk(m_);
        if (done_.empty()) return false;
        id = std::move(done_.front().id), ok = done_.front().ok, px = std::move(done_.front().px);
        done_.pop_front();
        return true;
    }

private:
    struct Job {
        std::string id, key;
        int size;
    };
    struct Done {
        std::string id;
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
            d.ok = SongLibrary::get().cover(j.key, j.size, d.px) && d.px.w > 0 && d.px.h > 0 &&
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

// ------------------------------------------------------------ the screen

class SongList : public Screen {
public:
    SongList(App& app, SongListOptions opt) : app_(app), opt_(std::move(opt)) {
        if (const char* e = std::getenv("GD00_FAKE_SONGS"); e && *e) fake_ = std::max(0, std::atoi(e));
        selKey_ = opt_.selectKey;
        refresh(true);
    }
    ~SongList() override {
        Gfx& g = app_.gfx();
        for (auto& kv : art_)
            if (kv.second.img.valid()) g.destroyImage(kv.second.img);
        for (Image* i : {&guitarPic_, &drumsPic_}) g.destroyImage(*i);
    }

    bool opaque() const override { return true; }
    bool finished() const override { return closing_ && anim_ <= 0.f; }

    std::vector<LegendItem> legend() const override {
        std::vector<LegendItem> l;
        if (sel_ >= 0) l.push_back({Action::Confirm, "PLAY"});
        l.push_back({Action::Back, "BACK"});
        if (!songs_.empty()) l.push_back({Action::Blue, std::string("SORT: ") + sortName(sort_)});
        if (songs_.size() > 1) l.push_back({Action::Orange, "RANDOM"});
        return l;
    }

    // -------------------------------------------------------- input

    void onAction(App& app, Action a) override {
        if (closing_ || anim_ < 0.2f) return;
        switch (a) {
            case Action::Up: step(-1); break;
            case Action::Down: step(+1); break;
            case Action::Left: jumpGroup(-1); break;
            case Action::Right: jumpGroup(+1); break;
            case Action::Confirm:
            case Action::Start: pick(app); break;
            case Action::Back: close(); break;
            case Action::Blue: {
                if (songs_.empty()) return sfx(Sfx::BadChoice);
                sort_ = SortBy((int(sort_) + 1) % int(SortBy::Count));
                sfx(Sfx::Confirm2);
                refresh(false);
                scroll_ = scrollTarget_;  // a new order: no long glide
                barY_ = rowTop(sel_);
                flash(std::string("SORTED BY ") + sortName(sort_));
                break;
            }
            case Action::Orange:
                if (songs_.size() > 1) {
                    int r;
                    do r = int(std::rand() % int(rows_.size()));
                    while (rows_[size_t(r)].header || r == sel_);
                    select(r);
                    sfx(Sfx::Select);
                    flash(groupLabel(sel_));
                }
                break;
            default: break;
        }
    }

    // -------------------------------------------------------- update

    void update(App& app, float dt) override {
        t_ += dt;
        anim_ = closing_ ? std::max(0.f, anim_ - dt / 0.24f) : std::min(1.f, anim_ + dt / 0.42f);
        // Follow the library while it scans.
        const auto& lib = SongLibrary::get();
        if (fake_ < 0 && (lib.revision() != revision_ || lib.scanning() != scanning_)) refresh(false);
        scrollTarget_ = clampScroll(scrollTarget_);
        scroll_ = approach(scroll_, scrollTarget_, dt, 0.05f);
        barY_ = approach(barY_, rowTop(sel_), dt, 0.03f);
        tick_ = approach(tick_, 0, dt, 0.06f);
        flashT_ = std::max(0.f, flashT_ - dt);
        idle_ += dt;
        coverIn_ = std::min(1.f, coverIn_ + dt / 0.35f);
        vinyl_ = approach(vinyl_, idle_ > 0.45f ? 1.f : 0.f, dt, idle_ > 0.45f ? 0.12f : 0.04f);
        if (MusicPlayer::get().currentSong() == selKey() && !MusicPlayer::get().paused()) spin_ += dt * 2.0f;
        const float lvl = MusicPlayer::get().level();
        level_ = approach(level_, std::min(1.f, lvl * 3.f), dt, lvl * 3.f > level_ ? 0.03f : 0.12f);
        // The preview: the selected song starts after a short idle (Rock Band).
        if (fake_ < 0 && sel_ >= 0 && idle_ > 1.1f && previewed_ != selKey() && app.top() == this && !closing_) {
            previewed_ = selKey();
            if (MusicPlayer::get().currentSong() != previewed_ || MusicPlayer::get().paused()) MusicPlayer::get().play(previewed_);
        }
        if (app.top() == this) pointer(app);
    }

    void prepare(App& app) override {
        Gfx& g = app.gfx();
        if (!picsLoaded_) {
            picsLoaded_ = true;
            guitarPic_ = g.loadImage(app.resDir() + "/instruments/gd00_instrument_guitar.png");
            drumsPic_ = g.loadImage(app.resDir() + "/controllers/gd00_controller_drums.png");
        }
        ++frame_;
        // Request what is on screen: the rows' small covers and the big one.
        auto want = [&](int song, int size, bool urgent) {
            if (song < 0 || !songs_[size_t(song)].hasDiscArt) return;
            const std::string id = songs_[size_t(song)].key + "@" + std::to_string(size);
            auto it = art_.find(id);
            if (it == art_.end()) {
                art_[id].lastUsed = frame_;
                loader_.request(id, songs_[size_t(song)].key, size, urgent);
            } else {
                it->second.lastUsed = frame_;
            }
        };
        if (sel_ >= 0) want(rows_[size_t(sel_)].song, 512, true);
        for (int i = firstVisible(); i >= 0 && i < int(rows_.size()) && rowTop(i) - scroll_ < kListBottom - kListTop; ++i)
            if (!rows_[size_t(i)].header) want(rows_[size_t(i)].song, 128, false);
        std::string id;
        CoverPixels px;
        bool ok;
        for (int n = 0; n < 3 && loader_.poll(id, px, ok); ++n) {
            Art& a = art_[id];
            a.lastUsed = frame_, a.done = true;
            if (ok) a.img = g.createImage(px.w, px.h, px.rgba.data(), true);
        }
        if (art_.size() > 160) {
            for (auto it = art_.begin(); it != art_.end();) {
                if (frame_ - it->second.lastUsed > 600 && it->second.done) {
                    if (it->second.img.valid()) g.destroyImage(it->second.img);
                    it = art_.erase(it);
                } else {
                    ++it;
                }
            }
        }
    }

    // -------------------------------------------------------- draw

    void draw(App& app, Gfx& g) override {
        (void)app;
        const float e = easeOutCubic(anim_);
        a_ = e;
        if (e <= 0.001f) return;
        hits_.clear();
        const float W = g.canvasW(), H = g.canvasH();
        listX_ = 64, listW_ = std::min(1060.f, W * 0.56f);
        detailX_ = listX_ + listW_ + 72, detailW_ = W - 72 - detailX_;

        // The charcoal page: the cover wall only just shows through.
        g.rect(0, 0, W, H, Color(0.035f, 0.032f, 0.03f, 0.86f * e));
        g.rectGradient(0, 0, W, 200, Color(0, 0, 0, 0.5f * e), Color(0, 0, 0, 0));
        g.rectGradientH(detailX_ - 40, 0, W - detailX_ + 40, H, Color(0.95f, 0.48f, 0.1f, 0), Color(0.95f, 0.48f, 0.1f, 0.035f * e));

        drawHeader(g);
        drawFrameBars(g);
        drawStrip(g);
        drawList(g);
        drawDetail(g);
        drawFlash(g);
    }

private:
    struct Art {
        Image img;
        long lastUsed = 0;
        bool done = false;
    };
    struct Hit {
        float x, y, w, h;
        int row;
    };

    // -------------------------------------------------------- data

    std::string selKey() const { return sel_ >= 0 ? songs_[size_t(rows_[size_t(sel_)].song)].key : std::string(); }
    const SongInfo* selSong() const { return sel_ >= 0 ? &songs_[size_t(rows_[size_t(sel_)].song)] : nullptr; }

    void refresh(bool first) {
        const auto& lib = SongLibrary::get();
        revision_ = lib.revision(), scanning_ = lib.scanning();
        const std::string keep = sel_ >= 0 ? selKey() : selKey_;
        std::vector<SongInfo> all = fake_ >= 0 ? fakeSongs(fake_) : lib.songs();
        songs_.clear();
        for (auto& s : all)
            if (!opt_.filter || opt_.filter(s)) songs_.push_back(std::move(s));
        std::map<std::string, bool> games;
        for (const auto& s : songs_) games[s.gameId] = true;
        games_ = int(games.size());
        rows_ = buildRows(songs_, sort_);
        tops_.assign(rows_.size() + 1, 0.f);
        for (size_t i = 0; i < rows_.size(); ++i) tops_[i + 1] = tops_[i] + (rows_[i].header ? kHeadH : kSongH) + kGap;
        const int was = sel_;
        sel_ = -1;
        for (size_t i = 0; i < rows_.size(); ++i)
            if (!rows_[i].header && songs_[size_t(rows_[i].song)].key == keep) sel_ = int(i);
        if (sel_ < 0) sel_ = rows_.size() > 1 ? 1 : -1;
        if (sel_ >= 0) selKey_ = selKey();
        if (first || was < 0) {
            scrollTarget_ = clampScroll(rowTop(sel_) - (kListBottom - kListTop) * 0.35f);
            scroll_ = scrollTarget_;
            barY_ = rowTop(sel_);
            idle_ = 0, coverIn_ = 0;
        } else {
            follow();
        }
    }

    float rowTop(int i) const { return i >= 0 && size_t(i) < tops_.size() ? tops_[size_t(i)] : 0.f; }
    float rowH(int i) const { return rows_[size_t(i)].header ? kHeadH : kSongH; }
    float contentH() const { return tops_.empty() ? 0.f : tops_.back(); }
    float clampScroll(float s) const { return std::clamp(s, 0.f, std::max(0.f, contentH() - (kListBottom - kListTop) + 8)); }
    int firstVisible() const {
        if (rows_.empty()) return -1;
        auto it = std::upper_bound(tops_.begin(), tops_.end(), scroll_);
        return std::clamp(int(it - tops_.begin()) - 1, 0, int(rows_.size()) - 1);
    }
    std::string groupLabel(int row) const {
        for (int i = row; i >= 0; --i)
            if (rows_[size_t(i)].header) return rows_[size_t(i)].label;
        return "";
    }

    // Keeps the selected row comfortably inside the view.
    void follow() {
        if (sel_ < 0) return;
        const float view = kListBottom - kListTop, margin = kSongH * 1.6f + kHeadH;
        const float y = rowTop(sel_);
        if (y - scrollTarget_ < margin) scrollTarget_ = y - margin;
        if (y + kSongH - scrollTarget_ > view - kSongH * 1.6f) scrollTarget_ = y + kSongH - view + kSongH * 1.6f;
        scrollTarget_ = clampScroll(scrollTarget_);
    }

    void select(int row) {
        if (row == sel_ || row < 0) return;
        sel_ = row;
        selKey_ = selKey();
        tick_ = 1, idle_ = 0, coverIn_ = 0;
        follow();
    }

    void step(int d) {
        if (sel_ < 0) return sfx(Sfx::BadChoice);
        int i = sel_ + d;
        while (i >= 0 && i < int(rows_.size()) && rows_[size_t(i)].header) i += d;
        if (i < 0 || i >= int(rows_.size())) return sfx(Sfx::Oops);
        select(i);
        sfx(d < 0 ? Sfx::Up : Sfx::Down);
    }

    // RIGHT: the next group's first song; LEFT: this group's first song, or the previous group's.
    void jumpGroup(int d) {
        if (sel_ < 0) return sfx(Sfx::BadChoice);
        int head = sel_;
        while (head > 0 && !rows_[size_t(head)].header) --head;
        int target = -1;
        if (d > 0) {
            for (int i = sel_ + 1; i < int(rows_.size()); ++i)
                if (rows_[size_t(i)].header) {
                    target = i + 1;
                    break;
                }
        } else if (sel_ > head + 1) {
            target = head + 1;
        } else {
            for (int i = head - 1; i >= 0; --i)
                if (rows_[size_t(i)].header) {
                    target = i + 1;
                    break;
                }
        }
        if (target < 0 || target >= int(rows_.size())) return sfx(Sfx::Oops);
        select(target);
        sfx(d < 0 ? Sfx::Up : Sfx::Down);
        flash(groupLabel(sel_));
    }

    void pick(App& app) {
        const SongInfo* s = selSong();
        if (!s) return sfx(Sfx::BadChoice);
        sfx(Sfx::Important);
        if (opt_.onPick) opt_.onPick(app, *s);
    }

    void close() {
        if (closing_) return;
        sfx(Sfx::Back);
        closing_ = true;
    }

    void flash(const std::string& s) {
        flashText_ = s;
        flashT_ = 1.1f;
    }

    void pointer(App& app) {
        const Pointer& p = app.pointer();
        if (!p.visible || closing_ || anim_ < 0.6f || (!p.moved && !p.clicked)) return;
        const Hit* hit = nullptr;
        for (const Hit& h : hits_)
            if (p.x >= h.x && p.x <= h.x + h.w && p.y >= h.y && p.y <= h.y + h.h) hit = &h;
        if (!hit) return;
        if (hit->row == -2) {  // the big cover: play it
            if (p.clicked) pick(app);
            return;
        }
        int row = hit->row;
        if (rows_[size_t(row)].header) {
            if (!p.clicked) return;
            row += 1;  // a header: its first song
        }
        if (row != sel_) {
            sfx(row < sel_ ? Sfx::Up : Sfx::Down);
            select(row);
        } else if (p.clicked) {
            pick(app);
        }
    }

    // -------------------------------------------------------- drawing helpers

    Color C(unsigned hex, float a = 1) const { return Color::hex(hex, a * a_); }
    Color C(Color c) const { return c.alpha(a_); }

    std::string fit(Font& font, const std::string& s, float size, float maxW, float tracking = 0) const {
        if (font.measure(s, size, tracking) <= maxW) return s;
        std::string t = s;
        while (!t.empty() && font.measure(t + "...", size, tracking) > maxW) {
            t.pop_back();
            while (!t.empty() && (static_cast<unsigned char>(t.back()) & 0xC0) == 0x80) t.pop_back();  // UTF-8
        }
        while (!t.empty() && t.back() == ' ') t.pop_back();
        return t + "...";
    }

    const Image* artFor(const SongInfo& s, int size) const {
        if (!s.hasDiscArt) return nullptr;
        auto it = art_.find(s.key + "@" + std::to_string(size));
        if (it != art_.end() && it->second.img.valid()) return &it->second.img;
        if (size != 128) return artFor(s, 128);  // the small one until the big one arrives
        return nullptr;
    }

    // A cover: the disc's art, or the generated sleeve; `sepia` 0..1 and `dim` 0..1.
    void drawCover(Gfx& g, const SongInfo& s, float x, float y, float size, float sepia, float dim, float alpha,
                   bool text = true) {
        const float k = 1 - dim;
        if (const Image* img = artFor(s, size > 200 ? 512 : 128)) {
            g.imageSepia(*img, x, y, size, size, sepia, Color(k, k * 0.97f, k * 0.92f, alpha));
            return;
        }
        // sepia-ish grade for the sleeve: warm and darker
        const Color tint(k * (1 - 0.1f * sepia), k * (1 - 0.18f * sepia), k * (1 - 0.32f * sepia), alpha);
        drawSleeveShapes(g, s, x, y, size, tint);
        if (text) drawSleeveText(g, s, x, y, size, tint);
    }

    // -------------------------------------------------------- header + frame

    void drawHeader(Gfx& g) {
        Fonts& f = fonts();
        const float slide = (1 - a_) * -30;
        const float x = listX_, y = 42 + slide;
        g.glow(x, y + 6, 8, 74, 4, 14, C(kOrange, 0.5f));
        g.roundRect(x, y + 6, 8, 74, 4, C(kOrange));
        TextStyle st;
        st.size = 66, st.color = C(kCream), st.tracking = 0.04f;
        const float tw = f.title.draw(g, opt_.title, x + 28, y, st);
        // counts next to the title
        std::string sub = opt_.subtitle;
        if (sub.empty()) {
            if (songs_.empty()) sub = scanning_ ? "Reading your discs..." : "No songs yet";
            else if (sort_ == SortBy::Game) sub = "Every song of your discs, grouped by the game it comes from.";
            else sub = std::string("Every song of your discs, by ") + (sort_ == SortBy::Year ? "decade." : sort_ == SortBy::Title ? "title." : "artist.");
        }
        st = TextStyle{};
        st.size = 28, st.color = C(kCream, 0.55f);
        f.body.draw(g, sub, x + 30, y + 74, st);
        (void)tw;

        // right: the library still scanning
        if (scanning_ && fake_ < 0) {
            const float rx = g.canvasW() - 64, cy = y + 52;
            TextStyle is;
            is.size = 34, is.align = kRight | kMiddle, is.color = C(kOrange, 0.6f + 0.4f * std::sin(t_ * 5));
            f.icons.draw(g, f.icon("album"), rx, cy, is);
            TextStyle ss;
            ss.size = 24, ss.tracking = 0.12f, ss.align = kRight | kMiddle, ss.color = C(kOrange, 0.9f);
            f.bold.draw(g, "READING DISCS", rx - 48, cy + 1, ss);
        }
    }

    // GH7's strip over the list: SORTING BY (BLUE changes it) and the count.
    void drawStrip(Gfx& g) {
        Fonts& f = fonts();
        const float x = listX_ - 6, w = listW_ + 12, y = kStripY, cy = y + kStripH * 0.5f + 1;
        const float in = easeOutCubic(clampf(anim_ * 1.2f, 0, 1));
        g.rect(x, y, w * in, kStripH, C(Color(0.11f, 0.1f, 0.095f, 0.95f)));
        g.rect(x, y + kStripH - 2, w * in, 2, C(Color(0, 0, 0, 0.5f)));
        g.roundRect(x + 16, cy - 8, 16, 16, 8, C(Color::hex(0x2f7fe0, in)));
        TextStyle st;
        st.size = 26, st.tracking = 0.1f, st.align = kLeft | kMiddle, st.color = C(kCream, in);
        const float lw = f.bold.draw(g, "SORTING BY", x + 44, cy, st);
        st.color = C(kCream, 0.6f * in), st.tracking = 0.08f;
        f.bold.draw(g, sortName(sort_), x + 44 + lw + 14, cy, st);
        const std::string n = std::to_string(songs_.size());
        st.align = kRight | kMiddle, st.color = C(kCream, 0.6f * in);
        const float sw = f.bold.draw(g, songs_.size() == 1 ? "SONG" : "SONGS", x + w - 18, cy, st);
        st.color = C(kCream, in);
        const float nw = f.bold.draw(g, n, x + w - 18 - sw - 10, cy, st);
        if (games_ > 1) {
            st.color = C(kCream, 0.6f * in);
            const std::string gm = std::to_string(games_) + " GAMES   \xC2\xB7";
            f.bold.draw(g, gm, x + w - 18 - sw - 10 - nw - 14, cy, st);
        }
    }

    // The GH7 prototype's thick cream bars above and below the list, with an
    // orange glint running along them.
    void drawFrameBars(Gfx& g) {
        const float W = g.canvasW();
        const float grow = easeOutCubic(clampf(anim_ * 1.3f, 0, 1));
        for (float y : {kBarTop, kBarBottom}) {
            const float w = W * grow;
            const float x = y == kBarTop ? 0 : W - w;
            g.rect(x, y + 3, w, kBarH, C(Color(0, 0, 0, 0.45f)));
            g.rect(x, y, w, kBarH, C(kCreamBar, 0.95f));
            g.rect(x, y, w, 2, C(Color(1, 1, 1, 0.35f)));
        }
        const float sw = std::fmod(t_ * 0.18f, 1.6f) - 0.3f;
        if (sw > 0 && sw < 1) {
            g.setAdditive(true);
            const float sx = sw * W;
            g.rectGradientH(sx - 160, kBarTop, 160, kBarH, Color(1, 0.6f, 0.2f, 0), C(Color(1, 0.6f, 0.2f, 0.5f)));
            g.rectGradientH(sx, kBarTop, 160, kBarH, C(Color(1, 0.6f, 0.2f, 0.5f)), Color(1, 0.6f, 0.2f, 0));
            g.setAdditive(false);
        }
    }

    // -------------------------------------------------------- the list

    void drawList(Gfx& g) {
        const float x = listX_, w = listW_;
        if (rows_.empty()) return drawEmpty(g, x, w);
        g.pushClip(x - 40, kListTop - 4, w + 80, kListBottom - kListTop + 8);
        const int first = firstVisible();
        const float view = kListBottom - kListTop;
        // the selection bar (glides between rows)
        const float by = kListTop + barY_ - scroll_;
        if (sel_ >= 0) {
            const float pulse = 0.5f + 0.5f * std::sin(t_ * 4.2f);
            g.glow(x - 6, by, w + 12, kSongH, 10, 24 + 8 * pulse, C(kOrange, 0.5f));
            g.rectGradientH(x - 6, by, w + 12, kSongH, C(kOrange), C(kOrangeHi, 0.88f));
            g.rect(x - 6, by, w + 12, 3, C(kCream, 0.85f));
            const float sw = std::fmod(t_ * 0.5f, 2.4f) - 0.3f;
            if (sw > 0 && sw < 1) {
                g.setAdditive(true);
                const float sx = x + sw * (w - 120);
                g.rectGradientH(sx, by, 60, kSongH, Color(1, 1, 1, 0), C(Color(1, 1, 1, 0.2f)));
                g.rectGradientH(sx + 60, by, 60, kSongH, C(Color(1, 1, 1, 0.2f)), Color(1, 1, 1, 0));
                g.setAdditive(false);
            }
        }
        int pinned = -1;  // the group header to pin on top
        for (int i = first; i >= 0 && i < int(rows_.size()); ++i) {
            const float ry = rowTop(i) - scroll_;
            if (ry > view) break;
            const Row& r = rows_[size_t(i)];
            // the rows come in from the left one after the other
            const float k = clampf((anim_ - 0.03f * float(std::max(0, i - first))) / 0.6f, 0, 1);
            const float in = easeOutCubic(k);
            const float rx = x - (1 - in) * 160;
            const float alpha = in;
            if (r.header) drawHeaderRow(g, r, rx, kListTop + ry, w, alpha);
            else drawSongRow(g, i, rx, kListTop + ry, w, alpha);
            hits_.push_back({x, std::max(kListTop, kListTop + ry), w, rowH(i), i});
        }
        // the pinned header (Rock Band): the current group's name stays on top
        if (first >= 0 && !(rows_[size_t(first)].header && rowTop(first) >= scroll_ - 1)) {
            for (int i = first; i >= 0; --i)
                if (rows_[size_t(i)].header) {
                    pinned = i;
                    break;
                }
        }
        if (pinned >= 0) {
            // pushed up by the next header
            float py = kListTop;
            for (int i = first + 1; i < int(rows_.size()) && rowTop(i) - scroll_ < kHeadH + 8; ++i)
                if (rows_[size_t(i)].header) py = std::min(py, kListTop + rowTop(i) - scroll_ - kHeadH - kGap);
            g.rect(x - 40, py - 4, w + 80, kHeadH + 6, C(Color(0.045f, 0.041f, 0.038f, 0.98f)));
            g.rectGradient(x - 40, py + kHeadH + 2, w + 80, 16, C(Color(0, 0, 0, 0.5f)), Color(0, 0, 0, 0));
            drawHeaderRow(g, rows_[size_t(pinned)], x, py, w, easeOutCubic(anim_));
            hits_.push_back({x, py, w, kHeadH, pinned});
        }
        g.popClip();
        // the last row fades into the frame bar
        g.rectGradient(x - 40, kListBottom - 36, w + 80, 40, Color(0.035f, 0.032f, 0.03f, 0), C(Color(0.035f, 0.032f, 0.03f, 0.9f)));
        drawScrollbar(g, x + w + 26, view);
    }

    // A group header: GH7's grey band, the game's name, its song count.
    void drawHeaderRow(Gfx& g, const Row& r, float x, float y, float w, float alpha) {
        Fonts& f = fonts();
        const float by = y + 6, bh = kHeadH - 8, cy = by + bh * 0.5f + 1;
        g.rectGradientH(x, by, w, bh, C(Color(0.24f, 0.225f, 0.21f, 0.92f * alpha)), C(Color(0.16f, 0.15f, 0.14f, 0.85f * alpha)));
        g.rect(x, by, w, 1.5f, C(Color(1, 1, 1, 0.12f * alpha)));
        g.rect(x, by, 6, bh, C(kOrange, alpha));
        TextStyle is;
        is.size = 28, is.align = kLeft | kMiddle, is.color = C(kOrange, alpha);
        const bool game = sort_ == SortBy::Game;
        f.icons.draw(g, f.icon(game ? "album" : sort_ == SortBy::Year ? "history" : "sort_by_alpha"), x + 20, cy, is);
        TextStyle st;
        st.size = 30, st.tracking = 0.08f, st.align = kLeft | kMiddle, st.color = C(kCream, alpha);
        f.bold.draw(g, fit(f.bold, r.label, 30, w - 230, 0.08f), x + 58, cy, st);
        st.size = 24, st.tracking = 0.12f, st.align = kRight | kMiddle, st.color = C(kCream, 0.55f * alpha);
        const std::string n = std::to_string(r.count) + (r.count == 1 ? " SONG" : " SONGS");
        f.bold.draw(g, n, x + w - 18, cy, st);
    }

    void drawSongRow(Gfx& g, int i, float x, float y, float w, float alpha) {
        Fonts& f = fonts();
        const Row& r = rows_[size_t(i)];
        const SongInfo& s = songs_[size_t(r.song)];
        const bool sel = i == sel_;
        const float cy = y + kSongH * 0.5f;
        if (!sel && (i & 1)) g.rect(x, y, w, kSongH, C(Color(1, 1, 1, 0.018f * alpha)));
        const float nudge = sel ? 14 + tick_ * 10 : 0;
        // cover
        const float cs = kSongH - 14, cx = x + 10 + nudge;
        if (sel) g.glow(cx, y + 7, cs, cs, 4, 10, C(Color(0, 0, 0, 0.5f * alpha)));
        g.pushClip(cx, y + 7, cs, cs);
        drawCover(g, s, cx, y + 7, cs, sel ? 0.f : 0.75f, sel ? 0.f : 0.35f, a_ * alpha, false);
        g.popClip();
        // parts + year on the right
        const float partsW = 3 * 34 + 2 * 6;
        const float px = x + w - 16 - partsW;
        drawParts(g, s.parts, px, cy, sel, alpha);
        TextStyle ys;
        ys.size = 26, ys.align = kRight | kMiddle;
        ys.color = sel ? C(Color::hex(kInk, 0.75f * alpha)) : C(kCream, 0.45f * alpha);
        if (s.year > 0) f.body.draw(g, std::to_string(s.year), px - 22, cy + 1, ys);
        // title + artist
        const float tx = cx + cs + 20, room = px - 22 - 70 - tx;
        TextStyle ts;
        ts.size = 34, ts.align = kLeft | kMiddle, ts.tracking = 0.01f;
        ts.color = sel ? C(Color::hex(kInk, alpha)) : C(kCream, 0.95f * alpha);
        f.bold.draw(g, fit(f.bold, s.title, 34, room, 0.01f), tx, cy - 12, ts);
        TextStyle as;
        as.size = 24, as.align = kLeft | kMiddle;
        as.color = sel ? C(Color::hex(kInk, 0.72f * alpha)) : C(kCream, 0.5f * alpha);
        f.body.draw(g, fit(f.body, s.artist.empty() ? "Unknown artist" : s.artist, 24, room), tx, cy + 18, as);
    }

    // G / B / D pills: lit when the song has the part.
    void drawParts(Gfx& g, uint8_t parts, float x, float cy, bool sel, float alpha) {
        Fonts& f = fonts();
        static const char* letters[3] = {"G", "B", "D"};
        for (int p = 0; p < 3; ++p) {
            const bool has = parts & (1u << unsigned(p));
            const float px = x + float(p) * 40, d = 30;
            Color fill, text;
            if (sel) {
                fill = has ? Color::hex(kInk, 0.85f) : Color(0, 0, 0, 0);
                text = has ? Color::hex(kOrangeHi) : Color::hex(kInk, 0.35f);
                if (!has) g.roundRectOutline(px, cy - d * 0.5f, d, d, d * 0.5f, 1.5f, C(Color::hex(kInk, 0.3f * alpha)));
            } else {
                fill = has ? Color::hex(kCream, 0.14f) : Color(0, 0, 0, 0);
                text = has ? Color::hex(kCream, 0.9f) : Color::hex(kCream, 0.18f);
                if (!has) g.roundRectOutline(px, cy - d * 0.5f, d, d, d * 0.5f, 1.5f, C(Color::hex(kCream, 0.12f * alpha)));
            }
            if (has) g.roundRect(px, cy - d * 0.5f, d, d, d * 0.5f, C(fill.alpha(alpha)));
            TextStyle st;
            st.size = 22, st.align = kCenter | kMiddle, st.color = C(text.alpha(alpha));
            f.bold.draw(g, letters[p], px + d * 0.5f, cy + 1, st);
        }
    }

    void drawScrollbar(Gfx& g, float x, float view) {
        const float total = contentH();
        if (total <= view) return;
        const float h = view;
        g.roundRect(x, kListTop, 6, h, 3, C(Color(1, 1, 1, 0.07f)));
        // a tick per group
        for (size_t i = 0; i < rows_.size(); ++i)
            if (rows_[i].header) g.rect(x - 3, kListTop + tops_[i] / total * h, 12, 2, C(kCreamBar, 0.25f));
        const float th = std::max(40.f, view / total * h), ty = kListTop + scroll_ / std::max(1.f, total - view) * (h - th);
        g.glow(x, ty, 6, th, 3, 8, C(kOrange, 0.35f));
        g.roundRect(x, ty, 6, th, 3, C(kOrange));
    }

    void drawEmpty(Gfx& g, float x, float w) {
        Fonts& f = fonts();
        const float cx = x + w * 0.5f, cy = (kListTop + kListBottom) * 0.5f - 20;
        const bool busy = scanning_ && fake_ < 0;
        // a record, spinning while the discs are read
        const float r = 120;
        g.glow(cx - r, cy - 150 - r, 2 * r, 2 * r, r, 40, C(kOrange, busy ? 0.18f : 0.08f));
        g.roundRect(cx - r, cy - 150 - r, 2 * r, 2 * r, r, C(Color(0.07f, 0.065f, 0.06f, 1)));
        for (int k = 1; k < 6; ++k) {
            const float gr = r - 10 - float(k) * 14;
            g.roundRectOutline(cx - gr, cy - 150 - gr, 2 * gr, 2 * gr, gr, 1.2f, C(Color(1, 1, 1, 0.05f)));
        }
        g.roundRect(cx - 34, cy - 184, 68, 68, 34, C(kOrange, busy ? 0.95f : 0.5f));
        g.roundRect(cx - 5, cy - 155, 10, 10, 5, C(Color(0.07f, 0.065f, 0.06f, 1)));
        if (busy) {
            const float ang = t_ * 3.f;
            const float ex = cx + std::cos(ang) * (r - 22), ey = cy - 150 + std::sin(ang) * (r - 22);
            g.glow(ex - 4, ey - 4, 8, 8, 4, 10, C(Color(1, 1, 1, 0.5f)));
        }
        TextStyle st;
        st.size = 52, st.align = kCenter | kTop, st.tracking = 0.04f, st.color = C(kCream);
        const char* title = busy ? "READING YOUR DISCS" : (opt_.filter ? "NO SONGS HERE" : "NO SONGS YET");
        f.title.draw(g, title, cx, cy + 10, st);
        st = TextStyle{};
        st.size = 28, st.align = kCenter | kTop, st.color = C(kCream, 0.55f);
        const char* line1 = busy ? "The songs appear here as each disc is read." : opt_.filter
                                       ? "None of your songs fits this list."
                                       : "Add your game discs in the Universal Launcher:";
        const char* line2 = busy ? "Nothing is copied: The Jam! plays them in place."
                                 : opt_.filter ? "" : "The Jam! finds their songs and plays them in place.";
        f.body.draw(g, line1, cx, cy + 82, st);
        f.body.draw(g, line2, cx, cy + 118, st);
    }

    // -------------------------------------------------------- the detail panel

    void drawDetail(Gfx& g) {
        Fonts& f = fonts();
        const SongInfo* s = selSong();
        const float slide = (1 - a_) * 120;
        const float x = detailX_ + slide, w = detailW_;
        const float cs = std::min(384.f, w * 0.58f);
        const float cx = x, cy = kStripY;
        if (!s) {
            // an empty sleeve
            g.roundRectOutline(cx, cy, cs, cs, 6, 2, C(kCream, 0.12f));
            TextStyle is;
            is.size = 120, is.align = kCenter | kMiddle, is.color = C(kCream, 0.1f);
            f.icons.draw(g, f.icon("library_music"), cx + cs * 0.5f, cy + cs * 0.5f, is);
            return;
        }
        const float in = easeOutCubic(coverIn_);
        // the record slides out of the sleeve once the selection settles
        const float vr = cs * 0.47f;
        const float vx = cx + cs * 0.5f + vinyl_ * cs * 0.5f, vy = cy + cs * 0.5f;
        g.glow(vx - vr, vy - vr, 2 * vr, 2 * vr, vr, 26, C(Color(0, 0, 0, 0.6f * vinyl_)));
        g.roundRect(vx - vr, vy - vr, 2 * vr, 2 * vr, vr, C(Color(0.06f, 0.055f, 0.05f, 1)));
        g.roundRectOutline(vx - vr, vy - vr, 2 * vr, 2 * vr, vr, 2, C(Color(1, 1, 1, 0.14f)));
        for (int k = 0; k < 9; ++k) {
            const float gr = vr - 8 - float(k) * (vr * 0.07f);
            g.roundRectOutline(vx - gr, vy - gr, 2 * gr, 2 * gr, gr, 1.2f, C(Color(1, 1, 1, 0.07f + 0.03f * float(k & 1))));
        }
        // a light streak on the grooves, turning while it plays
        {
            const float ang = spin_;
            const float lx = std::cos(ang) * vr * 0.6f, ly = std::sin(ang) * vr * 0.6f;
            g.setAdditive(true);
            g.glow(vx + lx - 6, vy + ly - 6, 12, 12, 6, vr * 0.35f, C(Color(1, 0.9f, 0.8f, 0.05f * vinyl_)));
            g.glow(vx - lx - 6, vy - ly - 6, 12, 12, 6, vr * 0.35f, C(Color(1, 0.9f, 0.8f, 0.05f * vinyl_)));
            g.setAdditive(false);
        }
        const float lr = vr * 0.32f;
        g.roundRect(vx - lr, vy - lr, 2 * lr, 2 * lr, lr, C(kOrange));
        g.roundRectOutline(vx - lr * 0.7f, vy - lr * 0.7f, lr * 1.4f, lr * 1.4f, lr * 0.7f, 1.5f, C(Color::hex(kInk, 0.3f)));
        g.roundRect(vx - 6, vy - 6, 12, 12, 6, C(Color(0.06f, 0.055f, 0.05f, 1)));
        // the sleeve
        const float pop = (1 - in) * 18;
        g.glow(cx, cy, cs, cs, 6, 40, C(Color(0, 0, 0, 0.75f)));
        g.glow(cx, cy, cs, cs, 6, 70, C(kOrange, 0.12f * in));
        g.pushClip(cx - pop * 0.5f, cy - pop * 0.5f, cs + pop, cs + pop);
        drawCover(g, *s, cx - pop * 0.5f, cy - pop * 0.5f, cs + pop, 0.f, 0.f, a_ * (0.25f + 0.75f * in));
        g.popClip();
        g.roundRectOutline(cx, cy, cs, cs, 2, 1.5f, C(Color(1, 1, 1, 0.1f)));
        hits_.push_back({cx, cy, cs, cs, -2});

        // the facts
        float ty = cy + cs + 30;
        TextStyle ts;
        ts.size = 54, ts.tracking = 0.02f, ts.color = C(kCream);
        float size = 54;
        const std::string title = upper(s->title);
        const float tw = f.title.measure(title, size, 0.02f);
        if (tw > w) size = std::max(36.f, size * w / tw);
        ts.size = size;
        f.title.draw(g, fit(f.title, title, size, w, 0.02f), x, ty, ts);
        ty += size * 1.12f + 4;
        TextStyle ar;
        ar.size = 36, ar.tracking = 0.02f, ar.color = C(kOrange);
        f.bold.draw(g, fit(f.bold, s->artist.empty() ? "Unknown artist" : s->artist, 36, w, 0.02f), x, ty, ar);
        ty += 48;
        std::string facts;
        if (!s->album.empty()) facts = s->album;
        if (s->year > 0) facts += (facts.empty() ? "" : "   \xC2\xB7   ") + std::to_string(s->year);
        TextStyle fs;
        fs.size = 28, fs.color = C(kCream, 0.6f);
        if (!facts.empty()) f.body.draw(g, fit(f.body, facts, 28, w), x, ty, fs), ty += 40;
        // the game it comes from
        TextStyle gs;
        gs.size = 24, gs.tracking = 0.1f, gs.align = kLeft | kMiddle, gs.color = C(kCream, 0.85f);
        const std::string game = upper(gameDisplayName(s->gameId));
        const float gw = std::min(w, f.bold.measure(game, 24, 0.1f) + 64);
        g.roundRect(x, ty + 4, gw, 40, 20, C(Color(1, 1, 1, 0.06f)));
        g.roundRectOutline(x, ty + 4, gw, 40, 20, 1.5f, C(kCreamBar, 0.2f));
        TextStyle gi;
        gi.size = 24, gi.align = kLeft | kMiddle, gi.color = C(kOrange);
        f.icons.draw(g, f.icon("album"), x + 12, ty + 24, gi);
        f.bold.draw(g, fit(f.bold, game, 24, gw - 56, 0.1f), x + 44, ty + 25, gs);
        drawPreview(g, x + gw + 22, ty + 24, *s);
        drawInstruments(g, x, kListBottom - 96, w, s->parts);
    }

    // PREVIEW: a little equaliser while the selected song plays.
    void drawPreview(Gfx& g, float x, float cy, const SongInfo& s) {
        if (fake_ >= 0) return;
        Fonts& f = fonts();
        const auto& mp = MusicPlayer::get();
        const bool playing = mp.currentSong() == s.key && !mp.paused();
        const bool loading = playing && mp.loading();
        const bool waiting = !playing && previewed_ != s.key;
        if (!playing && !waiting) return;
        for (int b = 0; b < 4; ++b) {
            float h = 6;
            if (playing && !loading) h = 6 + 20 * level_ * (0.5f + 0.5f * std::sin(t_ * (7.f + float(b) * 2.3f) + float(b)));
            g.roundRect(x + float(b) * 9, cy + 13 - h, 6, h, 2, C(kOrange, playing ? 1.f : 0.4f));
        }
        TextStyle st;
        st.size = 22, st.tracking = 0.14f, st.align = kLeft | kMiddle, st.color = C(kCream, playing ? 0.8f : 0.4f);
        f.bold.draw(g, loading ? "LOADING" : playing ? "PREVIEW" : "", x + 46, cy + 1, st);
    }

    // GUITAR / BASS / DRUMS tiles with the instrument pictures.
    void drawInstruments(Gfx& g, float x, float y, float w, uint8_t parts) {
        Fonts& f = fonts();
        static const char* names[3] = {"GUITAR", "BASS", "DRUMS"};
        const float gap = 14, tw = (w - 2 * gap) / 3, th = 96;
        for (int p = 0; p < 3; ++p) {
            const bool has = parts & (1u << unsigned(p));
            const float tx = x + float(p) * (tw + gap);
            g.roundRect(tx, y, tw, th, 12, C(Color(1, 1, 1, has ? 0.06f : 0.025f)));
            g.roundRectOutline(tx, y, tw, th, 12, 1.5f, has ? C(kOrange, 0.55f) : C(kCream, 0.08f));
            const Image& pic = p == 2 ? drumsPic_ : guitarPic_;
            if (pic.valid()) {
                // crop to the instrument (the pictures are 1600 x 900)
                const float u0 = p == 2 ? 0.13f : 0.02f, u1 = p == 2 ? 0.92f : 0.99f;
                const float v0 = p == 2 ? 0.1f : 0.21f, v1 = p == 2 ? 0.99f : 0.83f;
                const float ar = (u1 - u0) * 1600.f / ((v1 - v0) * 900.f);
                float ph = th - 30, pw = ph * ar;
                if (pw > tw - 20) pw = tw - 20, ph = pw / ar;
                const float k = has ? 1.f : 0.25f;
                Color tint = p == 1 ? Color(0.75f * k, 0.85f * k, 1.f * k, has ? 1.f : 0.5f) : Color(k, k, k, has ? 1.f : 0.5f);
                g.image(pic, tx + (tw - pw) * 0.5f, y + 8 + (th - 30 - ph) * 0.5f, pw, ph, C(tint), u0, v0, u1, v1);
            }
            TextStyle st;
            st.size = 20, st.tracking = 0.16f, st.align = kCenter | kMiddle;
            st.color = has ? C(kCream, 0.9f) : C(kCream, 0.25f);
            f.bold.draw(g, names[p], tx + tw * 0.5f, y + th - 14, st);
        }
    }

    // A big group name / sort over the list for a moment (group jumps, sort).
    void drawFlash(Gfx& g) {
        if (flashT_ <= 0 || flashText_.empty()) return;
        Fonts& f = fonts();
        const float life = 1.1f - flashT_;
        const float k = std::min(1.f, life / 0.12f) * std::min(1.f, flashT_ / 0.35f);
        const float cx = listX_ + listW_ * 0.5f, cy = (kListTop + kListBottom) * 0.5f;
        const float size = 64 * (1 + 0.08f * (1 - easeOutCubic(std::min(1.f, life / 0.25f))));
        float tw = f.title.measure(flashText_, size, 0.04f);
        float sz = size;
        if (tw > listW_ - 120) sz *= (listW_ - 120) / tw, tw = listW_ - 120;
        const float bw = tw + 100, bh = sz + 56;
        g.glow(cx - bw * 0.5f, cy - bh * 0.5f, bw, bh, 16, 40, C(Color(0, 0, 0, 0.7f * k)));
        g.roundRect(cx - bw * 0.5f, cy - bh * 0.5f, bw, bh, 16, C(Color(0.07f, 0.065f, 0.06f, 0.95f * k)));
        g.rect(cx - bw * 0.5f, cy - bh * 0.5f, bw, 6, C(kCreamBar, k));
        g.rect(cx - bw * 0.5f, cy + bh * 0.5f - 6, bw, 6, C(kCreamBar, k));
        TextStyle st;
        st.size = sz, st.tracking = 0.04f, st.align = kCenter | kMiddle, st.color = C(kOrange, k);
        f.title.draw(g, flashText_, cx, cy + 2, st);
    }

    // -------------------------------------------------------- state

    App& app_;
    SongListOptions opt_;
    int fake_ = -1;
    std::vector<SongInfo> songs_;
    std::vector<Row> rows_;
    std::vector<float> tops_;  // row tops in content units (+ the end)
    int sel_ = -1, games_ = 0, revision_ = -1;
    bool scanning_ = false;
    std::string selKey_, previewed_;
    SortBy sort_ = SortBy::Game;
    float t_ = 0, anim_ = 0, a_ = 0, scroll_ = 0, scrollTarget_ = 0, barY_ = 0, tick_ = 0;
    float idle_ = 0, coverIn_ = 0, vinyl_ = 0, spin_ = 0, level_ = 0;
    float flashT_ = 0;
    std::string flashText_;
    bool closing_ = false;
    float listX_ = 64, listW_ = 1000, detailX_ = 1140, detailW_ = 700;
    std::vector<Hit> hits_;
    std::map<std::string, Art> art_;
    CoverLoader loader_;
    long frame_ = 0;
    bool picsLoaded_ = false;
    Image guitarPic_, drumsPic_;
};

}  // namespace

std::unique_ptr<Screen> makeSongListScreen(App& app, SongListOptions opt) {
    return std::make_unique<SongList>(app, std::move(opt));
}

}  // namespace gd00
