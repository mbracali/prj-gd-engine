// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// The song list (makeSongListScreen): every song of the library that passes
// the caller's filter, grouped under the game (disc) it comes from by
// default, or by title / artist / year (BLUE cycles). Between the Guitar
// Hero 7 prototype's "My Songs" (charcoal, cream frame bars, an orange glowing
// row, sepia art) and Rock Band 3's list (dense rows, group headers, a big
// detail panel, quick group jumps, the preview after a short idle).
//
// LEFT: the rows (sleeve, title, artist, year, G / B / D / V parts with the
// origin game's difficulty dots under each), the current group's header
// pinned on top. RIGHT: the selected song's big cover with its record sliding
// out, the facts, and the song's statistics: length, tempo, solos, the band's
// rating, and per part the game's rating with the EXPERT chart's notes,
// density, chords and phrases (the chart read on a worker once the selection
// settles: songs/song_stats.h).
// Up / Down move, Left / Right jump between groups, ORANGE picks at random,
// CONFIRM calls SongListOptions::onPick, YELLOW opens the Gamepads. GREEN
// held (half a second; a long press or the row's + with the mouse) adds the
// song to the setlist or takes it out (the order numbers on the covers, the
// tray bottom right); with a setlist, CONFIRM / START plays it and BACK
// clears it (onPickSetlist, else the play setup with the setlist). BLUE
// tapped changes the order; BLUE held (half a second) opens the search box
// (ui/text_entry.h: the keyboard, or letters picked with the frets): one box
// for a band, a song or a game, case and accents ignored; BACK clears it.
// The list follows the library while it scans (the selection is kept by key).
// The ratings are the origin game's own (SongInfo::rbTier / careerTier;
// vocals: Rock Band's songs only). The mouse: every row, header, the sort, the search, the
// panel's cover, game and preview are hovered and clicked.
//
// Dev aids: GD00_FAKE_SONGS=N lists N made-up songs spread over the games;
// GD00_SONG_SEARCH=<text> opens the list with that search.
#include <SDL3/SDL.h>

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
#include "input/pads.h"
#include "render/font.h"
#include "render/gfx.h"
#include "songs/library.h"
#include "songs/song_stats.h"
#include "ui/preview.h"
#include "ui/sleeve.h"
#include "ui/text_entry.h"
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

// ------------------------------------------------------------ search

// Lower case, accents dropped (Latin-1 letters, UTF-8 or raw), punctuation
// dropped, spaces kept: "Motörhead" -> "motorhead", "Guns N' Roses" -> "guns n
// roses", "AC/DC" -> "acdc".
std::string fold(const std::string& s) {
    // U+00C0 .. U+00FF folded to ASCII ('*' and '/' are x and the division sign: dropped)
    static const char kLatin[65] = "aaaaaaaceeeeiiiidnooooo*ouuuuytsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
    std::string out;
    out.reserve(s.size());
    auto put = [&](char c) {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out += c;
        else if (c == ' ' && !out.empty() && out.back() != ' ') out += c;
    };
    for (size_t i = 0; i < s.size(); ++i) {
        const auto c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) {
            put(c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c == '\t' ? ' ' : char(c));
        } else if (c == 0xC3 && i + 1 < s.size() && (static_cast<unsigned char>(s[i + 1]) & 0xC0) == 0x80) {
            put(kLatin[static_cast<unsigned char>(s[++i]) - 0x80]);  // UTF-8 U+00C0 .. U+00FF
        } else if (c >= 0xC0 && (i + 1 >= s.size() || (static_cast<unsigned char>(s[i + 1]) & 0xC0) != 0x80)) {
            put(kLatin[c - 0xC0]);  // a raw Latin-1 letter
        } else if (c >= 0xC0) {
            out += char(c);  // another UTF-8 letter: kept as is (its continuation bytes follow)
        } else if ((c & 0xC0) == 0x80) {
            out += char(c);
        }
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

// True when every word of the (folded) query is in the song's title, artist
// or game name.
bool matches(const SongInfo& s, const std::string& foldedQuery) {
    if (foldedQuery.empty()) return true;
    const std::string hay = fold(s.title) + " | " + fold(s.artist) + " | " + fold(gameDisplayName(s.gameId));
    size_t i = 0;
    while (i < foldedQuery.size()) {
        size_t j = foldedQuery.find(' ', i);
        if (j == std::string::npos) j = foldedQuery.size();
        if (j > i && hay.find(foldedQuery.substr(i, j - i)) == std::string::npos) return false;
        i = j + 1;
    }
    return true;
}

SelfTest tSearch("song list: search by band, song or game, accents ignored", [] {
    SongInfo s;
    s.gameId = "gd-game-01", s.title = "Ace of Spades", s.artist = "Mot\xC3\xB6rhead";
    SongInfo t;
    t.gameId = "gd-game-05", t.title = "Don't Fear the Reaper", t.artist = "Blue \xD6yster Cult";  // raw Latin-1
    return fold("  Guns N' Roses ") == "guns n roses" && fold("AC/DC") == "acdc" && matches(s, fold("MOTORHEAD")) &&
           matches(s, fold("spades motor")) && matches(s, fold("guitar hero")) && !matches(s, fold("rock band")) &&
           matches(t, fold("dont fear")) && matches(t, fold("oyster")) && matches(t, fold("Rock Band")) &&
           !matches(t, fold("spades")) && matches(t, "");
});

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

// ------------------------------------------------------------ difficulty dots

// A row's parts: 0 guitar, 1 bass, 2 drums (SongInfo::parts), 3 vocals (a
// Rock Band song: songs.dtb rates its vocals; the Guitar Hero games have none).
bool hasPart(const SongInfo& s, int part) {
    if (part == 3) return s.rbTier[SongInfo::DiffVocals] >= 0;
    return s.parts & (1u << unsigned(part));
}

// A row's dots for a part (0..5; -1: not rated or no such part): Rock Band's
// tier per instrument (vocals too; IMPOSSIBLE: five, `devil`), a Guitar Hero song's
// guitar: its career tier spread over the five.
int partDots(const SongInfo& s, int part, bool& devil) {
    devil = false;
    if (!hasPart(s, part)) return -1;
    const int t = s.rbTier[part];
    if (t >= 0) {
        devil = t >= 6;
        return std::min(t, 5);
    }
    if (part == 0 && s.careerTier > 0 && s.careerTiers > 0)
        return std::clamp((s.careerTier * 5 + s.careerTiers - 1) / s.careerTiers, 1, 5);
    return -1;  // not rated
}

SelfTest tDots("song list: a row's difficulty dots (Rock Band tiers, Guitar Hero career tier)", [] {
    SongInfo rb;
    rb.parts = 7;
    rb.rbTier[0] = 0, rb.rbTier[1] = 3, rb.rbTier[2] = 6;
    SongInfo gh;
    gh.parts = 3, gh.careerTier = 7, gh.careerTiers = 8;
    bool d0 = true, d1 = true, d2 = false, d3 = true;
    const bool ok = partDots(rb, 0, d0) == 0 && !d0 && partDots(rb, 1, d1) == 3 && partDots(rb, 2, d2) == 5 && d2;
    gh.careerTier = 1;
    const int low = partDots(gh, 0, d3);
    gh.careerTier = 8;
    rb.rbTier[SongInfo::DiffVocals] = 2;
    const bool vox = partDots(rb, 3, d0) == 2 && partDots(gh, 3, d3) == -1;
    return ok && vox && low == 1 && partDots(gh, 0, d3) == 5 && partDots(gh, 1, d3) == -1 && partDots(gh, 2, d3) == -1;
});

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
        if (const char* e = std::getenv("GD00_SONG_SEARCH"); e && *e) query_ = e;
        selKey_ = opt_.selectKey;
        refresh(true);
    }
    ~SongList() override {
        Gfx& g = app_.gfx();
        for (auto& kv : art_)
            if (kv.second.img.valid()) g.destroyImage(kv.second.img);
    }

    bool opaque() const override { return true; }
    bool finished() const override { return closing_ && anim_ <= 0.f; }

    std::vector<LegendItem> legend() const override {
        std::vector<LegendItem> l;
        if (!setlist_.empty()) l.push_back({Action::Confirm, "PLAY SETLIST  \xC2\xB7  HOLD: ADD / REMOVE"});
        else if (sel_ >= 0) l.push_back({Action::Confirm, "PLAY  \xC2\xB7  HOLD: SETLIST"});
        l.push_back({Action::Back, !query_.empty() ? "CLEAR SEARCH" : !setlist_.empty() ? "CLEAR SETLIST" : "BACK"});
        if (total_ > 0) l.push_back({Action::Blue, std::string("SORT: ") + sortName(sort_) + "  \xC2\xB7  HOLD: SEARCH"});
        if (songs_.size() > 1) l.push_back({Action::Orange, "RANDOM"});
        l.push_back({Action::Gamepads, "GAMEPADS"});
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
                // Tap or hold: decided in update() (greenHeld()), like BLUE.
                greenDown_ = true, greenT_ = 0;
                break;
            case Action::Start: pick(app); break;
            case Action::Back:
                if (!query_.empty()) setQuery("", true);  // a search first: BACK clears it
                else if (!setlist_.empty()) clearSetlist();
                else close();
                break;
            case Action::Blue:
                // Tap or hold: decided in update() when the button is let go
                // or has been held long enough (blueHeld()).
                blueDown_ = true, blueT_ = 0;
                break;
            case Action::Gamepads:
                sfx(Sfx::Select);
                app.push(makeGamepadsScreen(app, false));
                break;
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
        // BLUE: a tap changes the order, a hold opens the search.
        if (blueDown_) {
            if (app.top() != this || closing_) {
                blueDown_ = false;
            } else if (!blueHeld()) {
                blueDown_ = false;
                cycleSort();
            } else if ((blueT_ += dt) >= kHoldSecs) {
                blueDown_ = false;
                openSearch(app);
            }
        }
        // GREEN: a tap plays (the setlist when there is one), a hold adds the
        // song to the setlist or takes it out.
        if (greenDown_) {
            if (app.top() != this || closing_) {
                greenDown_ = false;
            } else if (!greenHeld()) {
                greenDown_ = false;
                pick(app);
            } else if ((greenT_ += dt) >= kHoldSecs) {
                greenDown_ = false;
                toggleSetlist(sel_);
            }
        }
        for (auto& kv : setPop_) kv.second = std::max(0.f, kv.second - dt * 2.5f);
        trayIn_ = approach(trayIn_, setlist_.empty() ? 0.f : 1.f, dt, 0.06f);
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
        // The preview: the selected song starts after a short idle (Rock Band)
        // and loops (never a random song of the jukebox).
        if (fake_ < 0 && sel_ >= 0 && idle_ > 0.3f && app.top() == this) stats_.request(selKey());
        if (fake_ < 0 && sel_ >= 0 && idle_ > 1.1f && app.top() == this && !closing_) {
            previewed_ = selKey();
            preview_.update(dt, {previewed_}, true);
        }
        if (app.top() == this) pointer(app, dt);
        else hover_ = kNoHit, pressRow_ = -1;
    }

    void prepare(App& app) override {
        Gfx& g = app.gfx();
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
        drawSetlistTray(g);
        drawFlash(g);
    }

private:
    struct Art {
        Image img;
        long lastUsed = 0;
        bool done = false;
    };
    // Click boxes: a row index (>= 0) or one of these.
    enum : int {
        kNoHit = -1000,
        kCover = -2,
        kSort = -3,
        kSearch = -4,
        kClear = -5,
        kGame = -6,
        kPreview = -7,
        kTrayPlay = -8,
        kTrayClear = -9,
        kAddBase = -100000,  // kAddBase - row: a row's + / - (setlist)
        kTrayBase = -200000, // kTrayBase - i: the setlist tray's song i
    };
    struct Hit {
        float x, y, w, h;
        int row;
    };
    static constexpr float kHoldSecs = 0.5f;
    static constexpr size_t kSetlistMax = 20;
    static constexpr float kPartW = 46, kPartGap = 6;  // a row's G / B / D / V with their dots
    static constexpr float kStatsH = 232;  // the statistics panel

    // -------------------------------------------------------- data

    std::string selKey() const { return sel_ >= 0 ? songs_[size_t(rows_[size_t(sel_)].song)].key : std::string(); }
    const SongInfo* selSong() const { return sel_ >= 0 ? &songs_[size_t(rows_[size_t(sel_)].song)] : nullptr; }

    void refresh(bool first) {
        const auto& lib = SongLibrary::get();
        revision_ = lib.revision(), scanning_ = lib.scanning();
        const std::string keep = sel_ >= 0 ? selKey() : selKey_;
        std::vector<SongInfo> all = fake_ >= 0 ? fakeSongs(fake_) : lib.songs();
        songs_.clear();
        total_ = 0;
        const std::string q = fold(query_);
        for (auto& s : all)
            if (!opt_.filter || opt_.filter(s)) {
                ++total_;
                if (matches(s, q)) songs_.push_back(std::move(s));
            }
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
        if (!setlist_.empty()) {
            sfx(Sfx::Important);
            setPickedCover(setlist_.front().key, coverRect_);
            if (opt_.onPickSetlist) opt_.onPickSetlist(app, setlist_);
            else app.push(makePlaySetupScreen(app, setlist_));
            return;
        }
        const SongInfo* s = selSong();
        if (!s) return sfx(Sfx::BadChoice);
        sfx(Sfx::Important);
        setPickedCover(s->key, coverRect_);
        if (opt_.onPick) opt_.onPick(app, *s);
    }

    // -------------------------------------------------------- the setlist

    int setlistIndex(const std::string& key) const {
        for (size_t i = 0; i < setlist_.size(); ++i)
            if (setlist_[i].key == key) return int(i);
        return -1;
    }

    // Adds the row's song to the setlist, or takes it out.
    void toggleSetlist(int row) {
        if (row < 0 || row >= int(rows_.size()) || rows_[size_t(row)].header) return sfx(Sfx::BadChoice);
        const SongInfo& s = songs_[size_t(rows_[size_t(row)].song)];
        const int at = setlistIndex(s.key);
        if (at >= 0) {
            setlist_.erase(setlist_.begin() + at);
            sfx(Sfx::Back);
            flash(setlist_.empty() ? "SETLIST CLEARED" : "REMOVED FROM SETLIST");
        } else {
            if (setlist_.size() >= kSetlistMax) {
                flash("THE SETLIST IS FULL");
                return sfx(Sfx::BadChoice);
            }
            setlist_.push_back(s);
            sfx(Sfx::Confirm2);
            setPop_[s.key] = 1;
            flash("SETLIST  \xC2\xB7  " + std::to_string(setlist_.size()) + (setlist_.size() == 1 ? " SONG" : " SONGS"));
        }
    }

    void clearSetlist() {
        setlist_.clear();
        sfx(Sfx::Back);
        flash("SETLIST CLEARED");
    }

    // GREEN (Confirm) still held on the device that pressed it: a bound
    // green fret, the pad's A, or the keyboard's Enter / Space.
    bool greenHeld() const {
        Pads& p = pads();
        const std::string& id = p.lastDevice();
        if (id.empty()) return false;
        if (p.controlDown(id, gi::Control::Green)) return true;
        if (id == Pads::kKeyboard) {
            const bool* k = SDL_GetKeyboardState(nullptr);
            return k && (k[SDL_SCANCODE_RETURN] || k[SDL_SCANCODE_KP_ENTER] || k[SDL_SCANCODE_SPACE]);
        }
        return p.rawButton(id, SDL_GAMEPAD_BUTTON_SOUTH);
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

    // BLUE still held on the device that pressed it: a bound blue fret
    // (Pads::controlDown), the pad's X, or the keyboard's Tab / X helpers.
    // The App sends presses only; a click on the legend is a tap.
    bool blueHeld() const {
        Pads& p = pads();
        const std::string& id = p.lastDevice();
        if (id.empty()) return false;
        if (p.controlDown(id, gi::Control::Blue)) return true;
        if (id == Pads::kKeyboard) {
            const bool* k = SDL_GetKeyboardState(nullptr);
            return k && (k[SDL_SCANCODE_TAB] || k[SDL_SCANCODE_X]);
        }
        return p.rawButton(id, SDL_GAMEPAD_BUTTON_WEST);
    }

    void cycleSort() {
        if (songs_.empty()) return sfx(Sfx::BadChoice);
        sort_ = SortBy((int(sort_) + 1) % int(SortBy::Count));
        sfx(Sfx::Confirm2);
        refresh(false);
        scroll_ = scrollTarget_;  // a new order: no long glide
        barY_ = rowTop(sel_);
        flash(std::string("SORTED BY ") + sortName(sort_));
    }

    // The search box (ui/text_entry.h): filters as the player types; OK keeps
    // the search, CANCEL clears it.
    void openSearch(App& app) {
        if (total_ == 0) return sfx(Sfx::BadChoice);
        sfx(Sfx::Select);
        TextEntryOptions o;
        o.title = "SEARCH SONGS";
        o.subtitle = "A band, a song or a game";
        o.initial = query_;
        o.placeholder = "Type a band, a song or a game";
        o.okLabel = "SEARCH";
        o.maxLength = 32;
        o.allowEmpty = true;
        o.onChange = [this](App&, const std::string& t) { setQuery(t, false); };
        o.onOk = [this](App&, const std::string& t) { setQuery(t, false); };
        o.onCancel = [this](App&) { setQuery("", false); };
        app.push(makeTextEntryScreen(app, std::move(o)));
    }

    void setQuery(const std::string& q, bool withSound) {
        std::string t = q;
        while (!t.empty() && t.back() == ' ') t.pop_back();
        while (!t.empty() && t.front() == ' ') t.erase(t.begin());
        if (t == query_) return;
        const bool cleared = t.empty();
        query_ = t;
        refresh(false);
        if (sel_ >= 0) {
            scrollTarget_ = clampScroll(rowTop(sel_) - (kListBottom - kListTop) * 0.35f);
            scroll_ = scrollTarget_;
            barY_ = rowTop(sel_);
        }
        if (withSound) sfx(Sfx::Back), flash(cleared ? "SEARCH CLEARED" : query_);
    }

    void pointer(App& app, float dt) {
        const Pointer& p = app.pointer();
        hover_ = kNoHit;
        const bool pressed = p.down && !prevDown_;
        prevDown_ = p.down;
        if (!p.visible || closing_ || anim_ < 0.6f || app.top() != this) {
            pressRow_ = -1;
            return;
        }
        const Hit* hit = nullptr;
        for (const Hit& h : hits_)  // the last box drawn is on top
            if (p.x >= h.x && p.x <= h.x + h.w && p.y >= h.y && p.y <= h.y + h.h) hit = &h;
        // A long press on a song (mouse or touch) adds it to the setlist / takes it out.
        if (pressed) {
            pressRow_ = hit && hit->row >= 0 && !rows_[size_t(hit->row)].header ? hit->row : -1;
            pressT_ = 0, pressFired_ = false, pressX_ = p.x, pressY_ = p.y;
        }
        if (pressRow_ >= 0 && p.down && !pressFired_) {
            pressT_ += dt;
            if (std::fabs(p.x - pressX_) > 24 || std::fabs(p.y - pressY_) > 24) pressRow_ = -1;
            else if (pressT_ >= kHoldSecs) {
                pressFired_ = true;
                if (pressRow_ != sel_) select(pressRow_);
                toggleSetlist(pressRow_);
            }
        }
        if (p.clicked && pressFired_) {  // the long press's release: not a click
            pressFired_ = false, pressRow_ = -1;
            return;
        }
        if (!p.down) pressRow_ = -1;
        if (!hit) return;
        hover_ = hit->row;
        if (!p.clicked) {
            // Hovering a song focuses it (input.h); the rest only lights up.
            if (p.moved && hit->row >= 0 && !rows_[size_t(hit->row)].header && hit->row != sel_) {
                sfx(hit->row < sel_ ? Sfx::Up : Sfx::Down);
                select(hit->row);
            }
            return;
        }
        switch (hit->row) {
            case kCover: return pick(app);
            case kSort: return cycleSort();
            case kSearch: return openSearch(app);
            case kClear: return setQuery("", true);
            case kGame: return jumpToGame();
            case kPreview: return togglePreview();
            case kTrayPlay: return pick(app);
            case kTrayClear: return clearSetlist();
            default: break;
        }
        if (hit->row <= kTrayBase) {  // a setlist cover in the tray: taken out
            const int at = kTrayBase - hit->row;
            if (at < int(setlist_.size())) setlist_.erase(setlist_.begin() + at), sfx(Sfx::Back);
            return;
        }
        if (hit->row <= kAddBase) {  // a row's + / -
            const int r = kAddBase - hit->row;
            if (r != sel_) select(r);
            return toggleSetlist(r);
        }
        int row = hit->row;
        if (row < 0) return;
        if (rows_[size_t(row)].header) row += 1;  // a header: its first song
        if (row >= int(rows_.size())) return;
        if (row != sel_) {
            sfx(row < sel_ ? Sfx::Up : Sfx::Down);
            select(row);
        } else {
            pick(app);
        }
    }

    // The panel's game: the list grouped by game, at this game's songs.
    void jumpToGame() {
        const SongInfo* s = selSong();
        if (!s) return;
        if (sort_ != SortBy::Game) {
            sort_ = SortBy::Game;
            refresh(false);
            scroll_ = scrollTarget_;
            barY_ = rowTop(sel_);
        }
        int head = sel_;
        while (head > 0 && !rows_[size_t(head)].header) --head;
        if (head + 1 < int(rows_.size()) && head + 1 != sel_) select(head + 1);
        sfx(Sfx::Select);
        flash(groupLabel(sel_));
    }

    // The panel's PREVIEW: play the selected song now, or pause it.
    void togglePreview() {
        if (fake_ >= 0 || sel_ < 0) return;
        auto& mp = MusicPlayer::get();
        if (mp.currentSong() == selKey()) mp.togglePause();
        else mp.play(selKey());
        previewed_ = selKey();
        sfx(Sfx::Select);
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
            if (songs_.empty() && !query_.empty() && total_ > 0) sub = "No song matches the search.";
            else if (songs_.empty()) sub = scanning_ ? "Reading your discs..." : "No songs yet";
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

    // GH7's strip over the list: SORTING BY (BLUE tapped, or a click), the
    // search (BLUE held, or a click; its X clears it) and the count.
    void drawStrip(Gfx& g) {
        Fonts& f = fonts();
        const float x = listX_ - 6, w = listW_ + 12, y = kStripY, cy = y + kStripH * 0.5f + 1;
        const float in = easeOutCubic(clampf(anim_ * 1.2f, 0, 1));
        g.rect(x, y, w * in, kStripH, C(Color(0.11f, 0.1f, 0.095f, 0.95f)));
        g.rect(x, y + kStripH - 2, w * in, 2, C(Color(0, 0, 0, 0.5f)));
        const Color blue = Color::hex(0x2f7fe0);
        TextStyle st;
        st.size = 26, st.tracking = 0.1f, st.align = kLeft | kMiddle, st.color = C(kCream, in);
        // SORTING BY <order>: a button
        const float lw = f.bold.measure("SORTING BY", 26, 0.1f), sw0 = f.bold.measure(sortName(sort_), 26, 0.08f);
        const float sortW = 44 + lw + 14 + sw0 + 16;
        if (hover_ == kSort) g.roundRect(x + 4, y + 5, sortW, kStripH - 10, 8, C(Color(1, 1, 1, 0.07f * in)));
        g.roundRect(x + 16, cy - 8, 16, 16, 8, C(blue.alpha(in)));
        f.bold.draw(g, "SORTING BY", x + 44, cy, st);
        st.color = C(kCream, (hover_ == kSort ? 0.95f : 0.6f) * in), st.tracking = 0.08f;
        f.bold.draw(g, sortName(sort_), x + 44 + lw + 14, cy, st);
        hits_.push_back({x + 4, y + 4, sortW, kStripH - 8, kSort});

        // the count on the right
        st.tracking = 0.08f;
        const std::string n = query_.empty() ? std::to_string(songs_.size())
                                             : std::to_string(songs_.size()) + " OF " + std::to_string(total_);
        const char* unit = (query_.empty() ? songs_.size() : total_) == 1 ? "SONG" : "SONGS";
        st.align = kRight | kMiddle, st.color = C(kCream, 0.6f * in);
        const float uw = f.bold.draw(g, unit, x + w - 18, cy, st);
        st.color = C(kCream, in);
        const float nw = f.bold.draw(g, n, x + w - 18 - uw - 10, cy, st);
        float countX = x + w - 18 - uw - 10 - nw;
        if (games_ > 1 && query_.empty()) {
            st.color = C(kCream, 0.6f * in);
            const std::string gm = std::to_string(games_) + " GAMES   \xC2\xB7";
            countX -= 14 + f.bold.draw(g, gm, countX - 14, cy, st);
        }

        // the search chip between them
        const float sx = x + 4 + sortW + 14, room = countX - 24 - sx;
        if (room < 120) return;
        const bool on = !query_.empty();
        const float ch = 34, chy = cy - ch * 0.5f;
        TextStyle qs;
        qs.size = 24, qs.tracking = on ? 0.02f : 0.12f, qs.align = kLeft | kMiddle;
        const std::string label = on ? fit(f.bold, "\xE2\x80\x9C" + query_ + "\xE2\x80\x9D", 24, room - 90, 0.02f) : "SEARCH";
        const float tw = f.bold.measure(label, 24, qs.tracking);
        const float cw = std::min(room, 44 + tw + (on ? 48 : 18));
        const bool hov = hover_ == kSearch;
        g.roundRect(sx, chy, cw, ch, ch * 0.5f, C(on ? Color::hex(kOrange, 0.16f * in) : Color(1, 1, 1, (hov ? 0.1f : 0.04f) * in)));
        g.roundRectOutline(sx, chy, cw, ch, ch * 0.5f, 1.5f,
                           on ? C(kOrange, (hov ? 0.9f : 0.55f) * in) : C(kCream, (hov ? 0.5f : 0.16f) * in));
        // BLUE held: the chip fills up until the box opens
        if (blueDown_ && blueT_ > 0.08f) {
            const float k = clampf(blueT_ / kHoldSecs, 0, 1);
            g.pushClip(sx, chy, cw * k, ch);
            g.roundRect(sx, chy, cw, ch, ch * 0.5f, C(blue.alpha(0.45f * in)));
            g.popClip();
        }
        TextStyle is;
        is.size = 24, is.align = kLeft | kMiddle, is.color = on ? C(kOrangeHi, in) : C(kCream, (hov ? 0.9f : 0.55f) * in);
        f.icons.draw(g, f.icon("search"), sx + 12, cy, is);
        qs.color = on ? C(kCream, in) : C(kCream, (hov ? 0.9f : 0.55f) * in);
        f.bold.draw(g, label, sx + 42, cy, qs);
        hits_.push_back({sx, chy, on ? cw - 40 : cw, ch, kSearch});
        if (on) {
            const float bx = sx + cw - 34;
            const bool hc = hover_ == kClear;
            if (hc) g.roundRect(bx, chy + 3, 28, 28, 14, C(kOrange, 0.5f * in));
            is.align = kCenter | kMiddle, is.size = 22, is.color = C(kCream, (hc ? 1.f : 0.7f) * in);
            f.icons.draw(g, f.icon("close"), bx + 14, cy, is);
            hits_.push_back({bx - 4, chy, 36, ch, kClear});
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
            if (r.header) drawHeaderRow(g, r, rx, kListTop + ry, w, alpha, hover_ == i);
            else drawSongRow(g, i, rx, kListTop + ry, w, alpha);
            // the click box: only the part inside the list's view
            const float top = std::max(kListTop, kListTop + ry), bottom = std::min(kListBottom, kListTop + ry + rowH(i));
            if (bottom - top > 4) hits_.push_back({x, top, w, bottom - top, i});
        }
        for (const Hit& h : addHits_)
            if (h.y >= kListTop && h.y + h.h <= kListBottom) hits_.push_back(h);
        addHits_.clear();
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
            drawHeaderRow(g, rows_[size_t(pinned)], x, py, w, easeOutCubic(anim_), hover_ == pinned);
            hits_.push_back({x, py, w, kHeadH, pinned});
        }
        g.popClip();
        // the last row fades into the frame bar
        g.rectGradient(x - 40, kListBottom - 36, w + 80, 40, Color(0.035f, 0.032f, 0.03f, 0), C(Color(0.035f, 0.032f, 0.03f, 0.9f)));
        drawScrollbar(g, x + w + 26, view);
    }

    // A group header: GH7's grey band, the game's name, its song count.
    void drawHeaderRow(Gfx& g, const Row& r, float x, float y, float w, float alpha, bool hov = false) {
        Fonts& f = fonts();
        const float by = y + 6, bh = kHeadH - 8, cy = by + bh * 0.5f + 1;
        const float lift = hov ? 0.06f : 0.f;  // hovered: a little lighter (a click goes to its first song)
        g.rectGradientH(x, by, w, bh, C(Color(0.24f + lift, 0.225f + lift, 0.21f + lift, 0.92f * alpha)),
                        C(Color(0.16f + lift, 0.15f + lift, 0.14f + lift, 0.85f * alpha)));
        if (hov) g.roundRectOutline(x, by, w, bh, 2, 1.5f, C(kOrange, 0.5f * alpha));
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
        // the setlist: the song's number on its cover
        const int inSet = setlistIndex(s.key);
        if (inSet >= 0) {
            auto it = setPop_.find(s.key);
            const float pop = it == setPop_.end() ? 0.f : it->second;
            const float bd = 30 * (1 + 0.35f * pop), bx = cx - 8 - (bd - 30) * 0.5f, byy = y + 2 - (bd - 30) * 0.5f;
            g.glow(bx, byy, bd, bd, bd * 0.5f, 10, C(Color(0, 0, 0, 0.6f * alpha)));
            g.roundRect(bx, byy, bd, bd, bd * 0.5f, sel ? C(Color::hex(kInk, alpha)) : C(kOrange, alpha));
            g.roundRectOutline(bx, byy, bd, bd, bd * 0.5f, 2, C(kCream, 0.9f * alpha));
            TextStyle ns;
            ns.size = 19 * (1 + 0.35f * pop), ns.align = kCenter | kMiddle;
            ns.color = sel ? C(kOrangeHi, alpha) : C(Color::hex(kInk, alpha));
            f.bold.draw(g, std::to_string(inSet + 1), bx + bd * 0.5f, byy + bd * 0.5f + 1, ns);
            if (!sel) g.rect(x, y + 6, 3, kSongH - 12, C(kOrange, 0.8f * alpha));
        }
        // GREEN held on the selected song: the row fills until it joins (or leaves) the setlist
        if (sel && greenDown_ && greenT_ > 0.08f) {
            const float k = clampf(greenT_ / kHoldSecs, 0, 1);
            g.rect(x - 6, y + kSongH - 6, (w + 12) * k, 6, C(Color::hex(kInk, 0.55f * alpha)));
        }
        if (pressRow_ == i && !pressFired_ && pressT_ > 0.12f) {
            const float k = clampf(pressT_ / kHoldSecs, 0, 1);
            g.rect(x - 6, y + kSongH - 6, (w + 12) * k, 6, sel ? C(Color::hex(kInk, 0.55f * alpha)) : C(kOrange, 0.8f * alpha));
        }
        // parts (with the origin game's difficulty) + year on the right
        const float partsW = 4 * kPartW + 3 * kPartGap;
        const float px = x + w - 14 - partsW;
        drawParts(g, s, px, cy, sel, alpha);
        float yearRight = px - 18;
        // the mouse's + / - (setlist) on the hovered row
        const bool rowHov = hover_ == i || hover_ == kAddBase - i;
        if (rowHov && !app_.pointer().touch) {
            const float bd = 38, bx = px - 16 - bd;
            const bool hb = hover_ == kAddBase - i;
            const Color ink = Color::hex(kInk);
            g.roundRect(bx, cy - bd * 0.5f, bd, bd, bd * 0.5f,
                        sel ? C(ink.alpha((hb ? 0.9f : 0.25f) * alpha)) : C(Color::hex(kOrange, (hb ? 0.95f : 0.22f) * alpha)));
            TextStyle is;
            is.size = 26, is.align = kCenter | kMiddle;
            is.color = sel ? C(Color::hex(hb ? kOrangeHi : kInk, alpha)) : C(Color::hex(hb ? kInk : kCream, alpha));
            f.icons.draw(g, f.icon(inSet >= 0 ? "playlist_remove" : "playlist_add"), bx + bd * 0.5f, cy, is);
            addHits_.push_back({bx - 4, cy - bd * 0.5f - 4, bd + 8, bd + 8, kAddBase - i});
            yearRight = bx - 14;
        }
        TextStyle ys;
        ys.size = 26, ys.align = kRight | kMiddle;
        ys.color = sel ? C(Color::hex(kInk, 0.75f * alpha)) : C(kCream, 0.45f * alpha);
        if (s.year > 0) f.body.draw(g, std::to_string(s.year), yearRight, cy + 1, ys);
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

    // G / B / D: a small pill per part (lit when the song has it) and, under
    // it, the origin game's difficulty as five little dots: Rock Band's tier
    // per instrument (IMPOSSIBLE: five red), a Guitar Hero song's guitar: its
    // career tier spread over the five.
    void drawParts(Gfx& g, const SongInfo& s, float x, float cy, bool sel, float alpha) {
        Fonts& f = fonts();
        static const char* letters[4] = {"G", "B", "D", "V"};
        for (int p = 0; p < 4; ++p) {
            const bool has = hasPart(s, p);
            const float px = x + float(p) * (kPartW + kPartGap), mid = px + kPartW * 0.5f;
            const float d = 24, py = cy - 24;
            Color fill, text;
            if (sel) {
                fill = has ? Color::hex(kInk, 0.85f) : Color(0, 0, 0, 0);
                text = has ? Color::hex(kOrangeHi) : Color::hex(kInk, 0.35f);
                if (!has) g.roundRectOutline(mid - d * 0.5f, py, d, d, d * 0.5f, 1.5f, C(Color::hex(kInk, 0.3f * alpha)));
            } else {
                fill = has ? Color::hex(kCream, 0.14f) : Color(0, 0, 0, 0);
                text = has ? Color::hex(kCream, 0.9f) : Color::hex(kCream, 0.18f);
                if (!has) g.roundRectOutline(mid - d * 0.5f, py, d, d, d * 0.5f, 1.5f, C(Color::hex(kCream, 0.12f * alpha)));
            }
            if (has) g.roundRect(mid - d * 0.5f, py, d, d, d * 0.5f, C(fill.alpha(alpha)));
            TextStyle st;
            st.size = 17, st.align = kCenter | kMiddle, st.color = C(text.alpha(alpha));
            f.bold.draw(g, letters[p], mid, py + d * 0.5f + 1, st);
            if (!has) continue;
            // the dots
            bool devil = false;
            const int n = partDots(s, p, devil);
            const float dd = 7, step = 9, dx = mid - (4 * step + dd) * 0.5f, dy = cy + 13;
            for (int k = 0; k < 5; ++k) {
                const float ex = dx + float(k) * step;
                if (n >= 0 && k < n) {
                    const Color on = devil ? Color::hex(0xe0332e) : sel ? Color::hex(kInk, 0.9f) : Color::hex(kOrange);
                    g.roundRect(ex, dy - dd * 0.5f, dd, dd, dd * 0.5f, C(on.alpha(alpha)));
                } else {
                    const Color off = sel ? Color::hex(kInk, n < 0 ? 0.18f : 0.35f) : Color::hex(kCream, n < 0 ? 0.1f : 0.25f);
                    g.roundRectOutline(ex, dy - dd * 0.5f, dd, dd, dd * 0.5f, 1.2f, C(off.alpha(alpha)));
                }
            }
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
        const bool search = !query_.empty() && total_ > 0;
        const char* title = search ? "NO MATCHES" : busy ? "READING YOUR DISCS" : (opt_.filter ? "NO SONGS HERE" : "NO SONGS YET");
        f.title.draw(g, title, cx, cy + 10, st);
        st = TextStyle{};
        st.size = 28, st.align = kCenter | kTop, st.color = C(kCream, 0.55f);
        const char* line1 = busy ? "The songs appear here as each disc is read." : opt_.filter
                                       ? "None of your songs fits this list."
                                       : "Add your game discs in the Universal Launcher:";
        const char* line2 = busy ? "Nothing is copied: The Jam! plays them in place."
                                 : opt_.filter ? "" : "The Jam! finds their songs and plays them in place.";
        if (search) {
            f.body.draw(g, fit(f.body, "Nothing on your discs matches \xE2\x80\x9C" + query_ + "\xE2\x80\x9D.", 28, w - 40), cx, cy + 82, st);
            f.body.draw(g, "Hold BLUE to search again, or BACK to clear the search.", cx, cy + 118, st);
            return;
        }
        f.body.draw(g, line1, cx, cy + 82, st);
        f.body.draw(g, line2, cx, cy + 118, st);
    }

    // -------------------------------------------------------- the detail panel

    void drawDetail(Gfx& g) {
        Fonts& f = fonts();
        const SongInfo* s = selSong();
        const float slide = (1 - a_) * 120;
        const float x = detailX_ + slide, w = detailW_;
        // The bottom: the song's statistics (drawStats). The cover gives way
        // when the facts need the room.
        const float statsY = kListBottom - kStatsH;
        float factsH = 30 + 54 * 1.12f + 4 + 48 + 48;  // gap, title, artist, game pill
        if (s && (!s->album.empty() || s->year > 0)) factsH += 40;
        const float roomTop = statsY - 14 - kStripY - factsH;
        const float cs = std::clamp(roomTop, 220.f, std::min(384.f, w * 0.58f));
        const float cx = x, cy = kStripY;
        coverRect_ = Rect{cx, cy, cs, cs};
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
        if (hover_ == kCover) {  // hovered: PLAY
            g.rect(cx, cy, cs, cs, C(Color(0, 0, 0, 0.35f)));
            g.roundRectOutline(cx, cy, cs, cs, 2, 3, C(kOrange, 0.9f));
            g.roundRect(cx + cs * 0.5f - 48, cy + cs * 0.5f - 48, 96, 96, 48, C(kOrange, 0.92f));
            TextStyle ps;
            ps.size = 72, ps.align = kCenter | kMiddle, ps.color = C(Color::hex(kInk));
            f.icons.draw(g, f.icon("play_arrow"), cx + cs * 0.5f + 2, cy + cs * 0.5f, ps);
        }
        hits_.push_back({cx, cy, cs, cs, kCover});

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
        // the game it comes from (a click: the list at that game's songs)
        const bool gh = hover_ == kGame;
        TextStyle gs;
        gs.size = 24, gs.tracking = 0.1f, gs.align = kLeft | kMiddle, gs.color = C(kCream, gh ? 1.f : 0.85f);
        const std::string game = upper(gameDisplayName(s->gameId));
        const float gw = std::min(w * 0.7f, f.bold.measure(game, 24, 0.1f) + 64);
        g.roundRect(x, ty + 4, gw, 40, 20, C(Color(1, 1, 1, gh ? 0.12f : 0.06f)));
        g.roundRectOutline(x, ty + 4, gw, 40, 20, 1.5f, gh ? C(kOrange, 0.8f) : C(kCreamBar, 0.2f));
        TextStyle gi;
        gi.size = 24, gi.align = kLeft | kMiddle, gi.color = C(kOrange);
        f.icons.draw(g, f.icon("album"), x + 12, ty + 24, gi);
        f.bold.draw(g, fit(f.bold, game, 24, gw - 56, 0.1f), x + 44, ty + 25, gs);
        hits_.push_back({x, ty + 4, gw, 40, kGame});
        drawPreview(g, x + gw + 22, ty + 24, *s);
        drawStats(g, x, statsY, w, *s);
    }

    // PREVIEW: a little equaliser while the selected song plays; a click
    // plays it now or pauses it.
    void drawPreview(Gfx& g, float x, float cy, const SongInfo& s) {
        if (fake_ >= 0) return;
        Fonts& f = fonts();
        const auto& mp = MusicPlayer::get();
        const bool current = mp.currentSong() == s.key;
        const bool playing = current && !mp.paused();
        const bool loading = playing && mp.loading();
        const bool hov = hover_ == kPreview;
        const char* label = loading ? "LOADING" : playing ? "PREVIEW" : hov || (current && mp.paused()) ? "PLAY PREVIEW" : "";
        TextStyle st;
        st.size = 22, st.tracking = 0.14f, st.align = kLeft | kMiddle;
        const float lw = f.bold.measure(label, 22, 0.14f);
        const float bw = 46 + lw + 14, by = cy - 20;
        if (hov) {
            g.roundRect(x - 10, by, bw + 10, 40, 20, C(Color(1, 1, 1, 0.08f)));
            g.roundRectOutline(x - 10, by, bw + 10, 40, 20, 1.5f, C(kOrange, 0.7f));
        }
        if (playing) {
            for (int b = 0; b < 4; ++b) {
                float h = 6;
                if (!loading) h = 6 + 20 * level_ * (0.5f + 0.5f * std::sin(t_ * (7.f + float(b) * 2.3f) + float(b)));
                g.roundRect(x + float(b) * 9, cy + 13 - h, 6, h, 2, C(kOrange));
            }
        } else {
            TextStyle is;
            is.size = 30, is.align = kLeft | kMiddle, is.color = C(kOrange, hov ? 1.f : 0.6f);
            f.icons.draw(g, f.icon("play_arrow"), x - 2, cy, is);
        }
        st.color = C(kCream, playing || hov ? 0.85f : 0.45f);
        f.bold.draw(g, label, x + 46, cy + 1, st);
        hits_.push_back({x - 10, by, std::max(bw + 10, 60.f), 40, kPreview});
    }

    // -------------------------------------------------------- difficulty

    // Rock Band's dots (Material "fiber_manual_record" / "radio_button_unchecked"):
    // tiers 1..5 fill the dots, WARMUP none, IMPOSSIBLE five red ones.
    // Returns the width drawn.
    float drawDots(Gfx& g, float x, float cy, float size, int filled, int count, bool devil, float alpha) {
        Fonts& f = fonts();
        TextStyle st;
        st.size = size, st.align = kLeft | kMiddle;
        const float step = size * 0.86f;
        for (int i = 0; i < count; ++i) {
            const bool on = i < filled;
            st.color = on ? (devil ? C(Color::hex(0xe0332e, alpha)) : C(kOrange, alpha)) : C(kCream, 0.28f * alpha);
            f.icons.draw(g, f.icon(on ? "fiber_manual_record" : "radio_button_unchecked"), x + float(i) * step, cy, st);
        }
        return float(count) * step;
    }

    // -------------------------------------------------------- the statistics

    // "3:45"
    static std::string clockOf(double secs) {
        const int s = int(secs + 0.5);
        return std::to_string(s / 60) + ":" + (s % 60 < 10 ? "0" : "") + std::to_string(s % 60);
    }

    // The bottom of the panel: the song's numbers. Tiles (LENGTH, TEMPO,
    // SOLOS, the band's rating or the career tier), then a row per part: the
    // origin game's rating, and at EXPERT the notes, notes a second, chords
    // and Star Power / Overdrive phrases (read from the chart on a worker:
    // songs/song_stats.h).
    void drawStats(Gfx& g, float x, float y, float w, const SongInfo& s) {
        Fonts& f = fonts();
        SongStats st;
        bool failed = false;
        const bool have = fake_ < 0 && songStatsCached(s.key, st, &failed);
        const bool busy = fake_ < 0 && !have && !failed;
        const std::string none = "\xE2\x80\x94";
        const float pulse = 0.45f + 0.3f * std::sin(t_ * 5);
        g.roundRect(x, y, w, kStatsH, 14, C(Color(1, 1, 1, 0.035f)));
        g.roundRectOutline(x, y, w, kStatsH, 14, 1.5f, C(kCreamBar, 0.1f));
        // the tiles
        int solos = 0;
        if (have)
            for (size_t p = 0; p < kParts; ++p) solos = std::max(solos, st.part[p][size_t(Difficulty::Expert)].solos);
        struct Tile {
            const char* icon;
            const char* label;
            std::string value;
        };
        std::vector<Tile> tiles = {
            {"schedule", "LENGTH", have && st.length > 0 ? clockOf(st.length) : none},
            {"speed", "TEMPO", have && st.bpm > 0 ? std::to_string(int(st.bpm + 0.5)) + " BPM" : none},
            solos > 0 ? Tile{"star", "SOLOS", std::to_string(solos)}
                      : Tile{"straighten", "MEASURES", have && st.bars > 0 ? std::to_string(st.bars) : none},
        };
        if (s.rbTier[SongInfo::DiffBand] >= 0) tiles.push_back({"groups", "BAND", rbTierName(s.rbTier[SongInfo::DiffBand])});
        else if (s.careerTier > 0)
            tiles.push_back({"stairs", "CAREER TIER", std::to_string(s.careerTier) + " OF " + std::to_string(s.careerTiers)});
        else tiles.push_back({"album", "YEAR", s.year > 0 ? std::to_string(s.year) : none});
        const float pad = 16, tg = 10, th = 58, tw = (w - 2 * pad - tg * float(tiles.size() - 1)) / float(tiles.size());
        for (size_t i = 0; i < tiles.size(); ++i) {
            const float tx = x + pad + float(i) * (tw + tg), ty = y + 14;
            g.roundRect(tx, ty, tw, th, 10, C(Color(0, 0, 0, 0.25f)));
            TextStyle is;
            is.size = 26, is.align = kLeft | kMiddle, is.color = C(kOrange, 0.9f);
            f.icons.draw(g, f.icon(tiles[i].icon), tx + 10, ty + th * 0.5f, is);
            TextStyle ls;
            ls.size = 14, ls.tracking = 0.16f, ls.align = kLeft | kMiddle, ls.color = C(kCream, 0.45f);
            f.bold.draw(g, tiles[i].label, tx + 44, ty + 17, ls);
            TextStyle vs;
            vs.size = 22, vs.tracking = 0.04f, vs.align = kLeft | kMiddle;
            vs.color = busy && tiles[i].value == none ? C(kCream, pulse) : C(kCream, 0.95f);
            f.bold.draw(g, fit(f.bold, busy && tiles[i].value == none ? "..." : tiles[i].value, 22, tw - 52, 0.04f), tx + 44, ty + 40, vs);
        }
        // the parts
        const float c0 = x + pad + 4, c1 = x + w * 0.22f, c3 = x + w * 0.64f, c4 = x + w * 0.79f, c5 = x + w - pad - 4;
        float ry = y + 14 + th + 20;
        TextStyle hs;
        hs.size = 14, hs.tracking = 0.14f, hs.align = kLeft | kMiddle, hs.color = C(kCream, 0.4f);
        f.bold.draw(g, "PART", c0, ry, hs);
        f.bold.draw(g, "THE GAME'S RATING", c1, ry, hs);
        hs.align = kRight | kMiddle;
        f.bold.draw(g, "NOTES (EXPERT)", c3 - 14, ry, hs);
        f.bold.draw(g, "PER SEC", c4 - 14, ry, hs);
        f.bold.draw(g, "CHORDS  \xC2\xB7  SP", c5, ry, hs);
        ry += 11;
        static const char* names[4] = {"GUITAR", "BASS", "DRUMS", "VOCALS"};
        static const char* icons[4] = {"music_note", "graphic_eq", "album", "mic"};
        const float rh = 29;
        for (int p = 0; p < 4; ++p) {
            const bool on = hasPart(s, p);
            const float cy = ry + rh * 0.5f;
            if (p & 1) g.rect(x + 8, ry, w - 16, rh, C(Color(1, 1, 1, 0.025f)));
            TextStyle is;
            is.size = 20, is.align = kLeft | kMiddle, is.color = C(kOrange, on ? 0.9f : 0.25f);
            f.icons.draw(g, f.icon(icons[p]), c0, cy, is);
            TextStyle ns;
            ns.size = 19, ns.tracking = 0.1f, ns.align = kLeft | kMiddle, ns.color = C(kCream, on ? 0.9f : 0.25f);
            f.bold.draw(g, names[p], c0 + 28, cy + 1, ns);
            // the rating
            TextStyle ts;
            ts.size = 15, ts.tracking = 0.1f, ts.align = kLeft | kMiddle, ts.color = C(kCream, 0.5f);
            const int t = s.rbTier[p];
            if (on && t >= 0) {
                const float dw = drawDots(g, c1, cy, 15, std::min(t, 5), 5, t >= 6, 1.f);
                f.bold.draw(g, rbTierName(t), c1 + dw + 8, cy + 1, ts);
            } else if (on && p == 0 && s.careerTier > 0) {
                ts.color = C(kOrange, 0.9f);
                f.bold.draw(g, "CAREER TIER " + std::to_string(s.careerTier) + " / " + std::to_string(s.careerTiers), c1, cy + 1, ts);
            } else {
                ts.color = C(kCream, on ? 0.35f : 0.2f);
                f.bold.draw(g, on ? "NOT RATED" : (p == 3 ? "NO VOCALS" : "NOT IN THIS SONG"), c1, cy + 1, ts);
            }
            // the chart's numbers (vocals: none yet)
            TextStyle vs;
            vs.size = 21, vs.align = kRight | kMiddle, vs.color = C(kCream, 0.85f);
            std::string n = none, nps = none, more = none;
            if (busy && on && p < 3) {
                n = nps = more = "...";
                vs.color = C(kCream, pulse);
            } else if (have && on && p < 3) {
                const TrackStats& e = st.at(Part(p), Difficulty::Expert);
                if (!e.empty()) {
                    char b[16];
                    std::snprintf(b, sizeof b, "%.1f", e.nps);
                    n = std::to_string(e.notes), nps = b;
                    more = std::to_string(e.chordPct()) + "%  \xC2\xB7  " + std::to_string(e.phrases);
                }
            }
            if (!on || p == 3) vs.color = C(kCream, 0.2f);
            f.body.draw(g, n, c3 - 14, cy + 1, vs);
            f.body.draw(g, nps, c4 - 14, cy + 1, vs);
            f.body.draw(g, more, c5, cy + 1, vs);
            ry += rh;
        }
    }

    // The setlist tray (top right, by the title): its covers in
    // order (a click takes one out), the count, PLAY and clear.
    void drawSetlistTray(Gfx& g) {
        if (trayIn_ < 0.01f || setlist_.empty()) return;
        Fonts& f = fonts();
        const float k = easeOutCubic(trayIn_);
        const float W = g.canvasW(), h = 62, y = 62 - (1 - k) * 40, cy = y + h * 0.5f;
        const size_t shown = std::min<size_t>(setlist_.size(), 6);
        const float cs = 46, cgap = 8;
        const float playW = 150, clearW = 44;
        TextStyle ls;
        ls.size = 22, ls.tracking = 0.14f, ls.align = kLeft | kMiddle;
        const std::string count = std::to_string(setlist_.size()) + (setlist_.size() == 1 ? " SONG" : " SONGS");
        const float labelW = std::max(f.bold.measure("SETLIST", 22, 0.14f), f.bold.measure(count, 18, 0.12f));
        const bool more = setlist_.size() > shown;
        const float coversW = float(shown) * (cs + cgap) + (more ? 50 : 0);
        const float w = 20 + 34 + labelW + 20 + coversW + 10 + playW + 8 + clearW + 12;
        const float x = W - 64 - w - (scanning_ && fake_ < 0 ? 290 : 0);  // the scan's READING DISCS on the right
        g.glow(x, y, w, h, 14, 24, C(Color(0, 0, 0, 0.6f * k)));
        g.roundRect(x, y, w, h, 14, C(Color(0.1f, 0.09f, 0.085f, 0.97f * k)));
        g.roundRectOutline(x, y, w, h, 14, 1.5f, C(kOrange, 0.5f * k));
        TextStyle is;
        is.size = 30, is.align = kLeft | kMiddle, is.color = C(kOrange, k);
        f.icons.draw(g, f.icon("queue_music"), x + 16, cy, is);
        ls.color = C(kCream, k);
        f.bold.draw(g, "SETLIST", x + 54, cy - 11, ls);
        TextStyle cs2;
        cs2.size = 18, cs2.tracking = 0.12f, cs2.align = kLeft | kMiddle, cs2.color = C(kOrange, 0.9f * k);
        f.bold.draw(g, count, x + 54, cy + 13, cs2);
        float bx = x + 54 + labelW + 20;
        for (size_t i = 0; i < shown; ++i) {
            const SongInfo& s = setlist_[i];
            const float ty = cy - cs * 0.5f;
            const bool hov = hover_ == kTrayBase - int(i);
            g.pushClip(bx, ty, cs, cs);
            drawCover(g, s, bx, ty, cs, 0.f, hov ? 0.5f : 0.f, a_ * k, false);
            g.popClip();
            g.roundRectOutline(bx, ty, cs, cs, 2, 1.5f, hov ? C(kOrange, k) : C(Color(1, 1, 1, 0.15f * k)));
            TextStyle ns;
            ns.size = 17, ns.align = kCenter | kMiddle, ns.color = C(Color::hex(kInk, k));
            g.roundRect(bx - 5, ty - 5, 20, 20, 10, C(kOrange, k));
            f.bold.draw(g, std::to_string(i + 1), bx + 5, ty + 5 + 1, ns);
            if (hov) {
                TextStyle xs;
                xs.size = 26, xs.align = kCenter | kMiddle, xs.color = C(kCream, k);
                f.icons.draw(g, f.icon("close"), bx + cs * 0.5f, cy, xs);
            }
            hits_.push_back({bx, ty, cs, cs, kTrayBase - int(i)});
            bx += cs + cgap;
        }
        if (more) {
            TextStyle ms;
            ms.size = 22, ms.tracking = 0.06f, ms.align = kLeft | kMiddle, ms.color = C(kCream, 0.6f * k);
            f.bold.draw(g, "+" + std::to_string(setlist_.size() - shown), bx + 2, cy + 1, ms);
            bx += 50;
        }
        // PLAY
        const float px = bx + 10, ph = 42, py = cy - ph * 0.5f;
        const bool hp = hover_ == kTrayPlay;
        const float pulse = 0.5f + 0.5f * std::sin(t_ * 4.2f);
        g.glow(px, py, playW, ph, ph * 0.5f, 14 + 6 * pulse, C(kOrange, (hp ? 0.6f : 0.3f) * k));
        g.roundRect(px, py, playW, ph, ph * 0.5f, C(hp ? kOrangeHi : kOrange, k));
        TextStyle ps;
        ps.size = 24, ps.tracking = 0.12f, ps.align = kLeft | kMiddle, ps.color = C(Color::hex(kInk, k));
        TextStyle pi;
        pi.size = 30, pi.align = kLeft | kMiddle, pi.color = C(Color::hex(kInk, k));
        f.icons.draw(g, f.icon("playlist_play"), px + 14, cy, pi);
        f.bold.draw(g, "PLAY", px + 54, cy + 1, ps);
        hits_.push_back({px, py, playW, ph, kTrayPlay});
        // clear
        const float qx = px + playW + 8;
        const bool hc = hover_ == kTrayClear;
        g.roundRect(qx, py, clearW, ph, ph * 0.5f, C(Color(1, 1, 1, (hc ? 0.16f : 0.06f) * k)));
        TextStyle xs;
        xs.size = 24, xs.align = kCenter | kMiddle, xs.color = C(kCream, (hc ? 1.f : 0.6f) * k);
        f.icons.draw(g, f.icon("delete"), qx + clearW * 0.5f, cy, xs);
        hits_.push_back({qx, py, clearW, ph, kTrayClear});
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
    SongStatsLoader stats_;  // the selected song's numbers (the panel's bottom)
    SortBy sort_ = SortBy::Game;
    float t_ = 0, anim_ = 0, a_ = 0, scroll_ = 0, scrollTarget_ = 0, barY_ = 0, tick_ = 0;
    float idle_ = 0, coverIn_ = 0, vinyl_ = 0, spin_ = 0, level_ = 0;
    float flashT_ = 0;
    std::string flashText_;
    bool closing_ = false;
    float listX_ = 64, listW_ = 1000, detailX_ = 1140, detailW_ = 700;
    std::vector<Hit> hits_, addHits_;
    std::map<std::string, Art> art_;
    CoverLoader loader_;
    long frame_ = 0;
    // search (BLUE held) and the pointer
    std::string query_;
    size_t total_ = 0;  // songs before the search
    bool blueDown_ = false;
    float blueT_ = 0;
    int hover_ = kNoHit;
    // the setlist (GREEN held, a long press, a row's +)
    std::vector<SongInfo> setlist_;
    std::map<std::string, float> setPop_;  // a song just added: its badge pops
    bool greenDown_ = false;
    float greenT_ = 0;
    int pressRow_ = -1;
    float pressT_ = 0, pressX_ = 0, pressY_ = 0;
    bool pressFired_ = false, prevDown_ = false;
    PreviewLoop preview_;
    float trayIn_ = 0;
    Rect coverRect_{760, 182, 384, 384};  // the big cover (the play setup flies it)
};

}  // namespace

std::unique_ptr<Screen> makeSongListScreen(App& app, SongListOptions opt) {
    return std::make_unique<SongList>(app, std::move(opt));
}

}  // namespace gd00
