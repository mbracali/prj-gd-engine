// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "tests/replay.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <exception>
#include <filesystem>
#include <map>
#include <fstream>
#include <array>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "data/disc.h"
#include "data/qb.h"
#include "data/qbkey.h"
#include "data/venue.h"
#include "game/chart.h"
#include "game/match.h"
#include "game/song_db.h"
#include "game/tuning.h"
#include "script/globals.h"
#include "ui/port_settings.h"

// The tape format and the replay rule: gd-game-06/docs/spec/tapes.md.
// Fed per line: delta (the frame time), buttons, strum, whammy. The song
// timer starts at the lead-in and advances by delta once per line (a double
// adding each line's 32-bit delta). Compared after each frame: every
// "compare" field of section 3. Nothing here reads the wall clock, a frame
// delta of the host or a host random number.
namespace {

namespace fs = std::filesystem;

// The song timer's lead-in: -8.000 s (spec/boot.md; where it comes from is
// UNKNOWN there, the one value given).
constexpr double kLeadInS = -8.0;
// The boss tapes' venue (tapes.md "script draws seeded by the lab": z_hof).
constexpr const char* kBossZone = "z_hof";

// One line's fields as their raw JSON text, in the spec's order.
const char* const kKeys[] = {"tick",   "song_time",  "delta",      "buttons",         "strum", "whammy",
                             "random", "judged_hit_calls", "hit_note_events", "notes_hit", "score", "streak",
                             "multiplier", "star_power", "star_power_active", "meter", "total_notes",
                             "star_power_button", "whammy_raw", "tilt"};
constexpr size_t kKeyCount = sizeof kKeys / sizeof kKeys[0];
// tapes.md 4: format 1 ends at total_notes, format 2 adds star_power_button,
// format 3 adds whammy_raw after it, format 5 adds tilt after that.
constexpr size_t kFormat1Keys = 17;

// Reads one line; `format` gets 1, 2, 3 or 5 from the keys present.
bool parseLine(const std::string& s, std::vector<std::string>& v, int& format, std::string& err) {
    v.assign(kKeyCount, std::string());
    size_t o = 0;
    if (s.empty() || s[o++] != '{') return err = "not an object", false;
    for (size_t k = 0; k < kKeyCount; ++k) {
        const std::string want = std::string("\"") + kKeys[k] + "\":";
        if (s.compare(o, want.size(), want) != 0) return err = std::string("expected key ") + kKeys[k], false;
        o += want.size();
        size_t e = o;
        if (e < s.size() && s[e] == '[') {
            int depth = 0;
            bool str = false;
            for (; e < s.size(); ++e) {
                if (str) {
                    if (s[e] == '\\') ++e;
                    else if (s[e] == '"') str = false;
                } else if (s[e] == '"') str = true;
                else if (s[e] == '[') ++depth;
                else if (s[e] == ']' && --depth == 0) { ++e; break; }
            }
        } else {
            while (e < s.size() && s[e] != ',' && s[e] != '}') ++e;
        }
        v[k] = s.substr(o, e - o);
        o = e;
        if (o < s.size() && s[o] == '}' && k + 1 >= kFormat1Keys) {  // the line's last key
            format = k + 1 == kFormat1Keys ? 1 : k + 1 == kFormat1Keys + 1 ? 2 : k + 1 == kFormat1Keys + 2 ? 3 : 5;
            ++o;
            break;
        }
        if (o >= s.size() || s[o] != ',' || k + 1 == kKeyCount) return err = std::string("after ") + kKeys[k], false;
        ++o;
    }
    if (o != s.size()) return err = "text after the object", false;
    return true;
}

// Format 4 (tapes.md "Format 4: two players"): player 1's line of format 1
// or 3, then a last key "p2": player 2's keys. Splits the line into player
// 1's object and player 2's object text; false when there is no p2.
bool splitP2(const std::string& s, std::string& p1, std::string& p2) {
    const std::string key = ",\"p2\":{";
    const size_t at = s.rfind(key);
    if (at == std::string::npos || s.size() < 2 || s.compare(s.size() - 2, 2, "}}") != 0) return false;
    p1 = s.substr(0, at) + "}";
    p2 = s.substr(at + key.size() - 1, s.size() - 1 - (at + key.size() - 1));
    return true;
}

// Player 2's object, its values stored at the indices of kKeys (the same
// names): buttons .. total_notes, then on controller tapes star_power_button
// and whammy_raw (and on a format 5 player tilt). `controller`: those
// expected; `tilt` (out): the object ends with tilt.
bool parseP2(const std::string& s, std::vector<std::string>& v, bool controller, bool& tilt, std::string& err) {
    static const size_t kIdx[] = {3, 4, 5, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19};
    tilt = controller && s.find(",\"tilt\":") != std::string::npos;
    const size_t count = controller ? (tilt ? 16 : 15) : 13;
    v.assign(kKeyCount, std::string());
    size_t o = 0;
    if (s.empty() || s[o++] != '{') return err = "p2: not an object", false;
    for (size_t j = 0; j < count; ++j) {
        const size_t k = kIdx[j];
        const std::string want = std::string("\"") + kKeys[k] + "\":";
        if (s.compare(o, want.size(), want) != 0) return err = std::string("p2: expected key ") + kKeys[k], false;
        o += want.size();
        size_t e = o;
        while (e < s.size() && s[e] != ',' && s[e] != '}') ++e;
        v[k] = s.substr(o, e - o);
        o = e;
        if (j + 1 == count) {
            if (o >= s.size() || s[o] != '}') return err = "p2: keys after " + std::string(kKeys[k]), false;
            ++o;
        } else {
            if (o >= s.size() || s[o] != ',') return err = std::string("p2: after ") + kKeys[k], false;
            ++o;
        }
    }
    if (o != s.size()) return err = "p2: text after the object", false;
    return true;
}

// buttons: one hex digit a fret, green 0x10000 .. orange 0x1 -> bit 0 green .. bit 4 orange.
uint8_t fretsOf(long b) {
    uint8_t f = 0;
    for (int i = 0; i < 5; ++i)
        if ((b >> (4 * (4 - i))) & 0xF) f |= uint8_t(1u << i);
    return f;
}

std::string fmtFloat(float f) {
    char b[48];
    std::snprintf(b, sizeof b, "%.9g", double(f));
    return b;
}

struct Name {
    std::string song, difficulty, inputs;
    int diff = -1;
    // Format 4: <mode>-<p1 part>-<p1 difficulty>-<p2 part>-<p2 difficulty>.
    std::string mode;  // "" one player; coop (p2_coop), qp2p (p2_quickplay), faceoff, battle, boss
    std::array<Part, 2> part{Part::Guitar, Part::Guitar};
    std::array<int, 2> diffs{-1, -1};
};

int difficultyOf(const std::string& s) {
    for (int d = 0; d < kDifficulties; ++d) {
        std::string dn = difficultyName(d);
        for (char& c : dn) c = char(std::tolower(static_cast<unsigned char>(c)));
        if (dn == s) return d;
    }
    return -1;
}
// <song>_[<part>_]<difficulty>_<inputs>_<n>.jsonl; <part> = rhythm or bass
// (gameplay-bass.md 1: the bass tapes, e.g. dreampolice_rhythm_expert_bot),
// or guitar; none = guitar. No song on the disc ends in _rhythm/_bass/_guitar.
bool parseName(const std::string& file, Name& n) {
    std::string stem = fs::path(file).filename().string();
    if (stem.size() < 7 || stem.compare(stem.size() - 6, 6, ".jsonl") != 0) return false;
    stem.resize(stem.size() - 6);
    std::vector<std::string> parts;
    for (size_t a = 0, b; a <= stem.size(); a = b + 1) {
        b = stem.find('_', a);
        if (b == std::string::npos) b = stem.size();
        parts.push_back(stem.substr(a, b - a));
    }
    if (parts.size() < 4) return false;
    n.inputs = parts[parts.size() - 2];
    n.difficulty = parts[parts.size() - 3];
    size_t songParts = parts.size() - 3;
    if (songParts >= 2) {
        const std::string& p = parts[songParts - 1];
        if (p == "rhythm" || p == "bass" || p == "guitar") {
            n.part[0] = n.part[1] = p == "guitar" ? Part::Guitar : Part::Rhythm;
            --songParts;
        }
    }
    for (size_t i = 0; i < songParts; ++i) n.song += (i ? "_" : "") + parts[i];
    if (n.difficulty.find('-') != std::string::npos) {
        std::vector<std::string> f;
        for (size_t a = 0, b; a <= n.difficulty.size(); a = b + 1) {
            b = n.difficulty.find('-', a);
            if (b == std::string::npos) b = n.difficulty.size();
            f.push_back(n.difficulty.substr(a, b - a));
        }
        // The boss form (tapes.md 1): boss-<p1 part>-<p1 difficulty>; player
        // 2 is the song's boss, its columns not recorded (one-player lines).
        if (f.size() == 3 && f[0] == "boss") {
            if (f[1] != "guitar") return false;  // the boss battle is guitar against the boss's rhythm
            n.mode = f[0];
            n.diff = difficultyOf(f[2]);
            n.diffs = {n.diff, n.diff};  // the boss's tables are read by player 1's difficulty
            return n.diff >= 0 && !n.song.empty();
        }
        if (f.size() != 5 || (f[0] != "coop" && f[0] != "qp2p" && f[0] != "faceoff" && f[0] != "battle")) return false;
        n.mode = f[0];
        for (int p = 0; p < 2; ++p) {
            const std::string& part = f[size_t(1 + 2 * p)];
            if (part != "guitar" && part != "bass") return false;
            n.part[size_t(p)] = part == "bass" ? Part::Rhythm : Part::Guitar;
            n.diffs[size_t(p)] = difficultyOf(f[size_t(2 + 2 * p)]);
            if (n.diffs[size_t(p)] < 0) return false;
        }
        n.diff = n.diffs[0];
        return !n.song.empty();
    }
    n.diff = difficultyOf(n.difficulty);
    n.diffs = {n.diff, n.diff};
    return n.diff >= 0 && !n.song.empty();
}

// The quickplay fail menu's input (screens.md 2.1; notes round 27, Q2):
// RETRY SONG, NEW SONG, QUIT, focus on RETRY SONG, wrapping. Each frame
// sends at most one event: the first newly pressed mapped button (green A
// = choose, red B, yellow Y, blue X, orange LB), else the newly pressed
// strum's direction. The tapes record the strum with no direction: taken
// as down (next item). The held-direction repeat delay is UNKNOWN (no
// tape holds a strum that long): no repeat.
struct FailMenu {
    enum class Pick { None, Retry, Other };
    uint8_t prevFrets = 0;
    bool prevStrum = false;
    int focus = 0;
    static constexpr int kItems = 3;
    void track(uint8_t frets, bool strum) { prevFrets = frets, prevStrum = strum, focus = 0; }
    Pick input(uint8_t frets, bool strum) {
        const uint8_t pressed = uint8_t(frets & ~prevFrets);
        const bool strumPressed = strum && !prevStrum;
        prevFrets = frets, prevStrum = strum;
        if (pressed) {
            if (!(pressed & 1u)) return Pick::None;  // another button's event takes the slot
            return focus == 0 ? Pick::Retry : Pick::Other;
        }
        if (strumPressed) focus = (focus + 1) % kItems;
        return Pick::None;
    }
    std::string focusName() const { return focus == 1 ? "NEW SONG" : "QUIT"; }
};

struct Context {
    std::unique_ptr<Disc> disc;
    Globals globals;
    SongDb songs;
    Tuning tuning;
};

// One tape; prints its end line. Returns true when identical.
bool replayTape(Context& cx, const std::string& path, std::string& group) {
    const std::string name = fs::path(path).filename().string();
    auto end = [&](const std::string& what) {
        std::printf("replay: %s: %s\n", name.c_str(), what.c_str());
        return false;
    };
    Name nm;
    group = "guitar";
    if (!parseName(path, nm))
        return end("cannot read the name (<song>_[<part>_]<difficulty>_<inputs>_<n>.jsonl, or <song>_<mode>-<part>-<difficulty>-<part>-<difficulty>_<inputs>_<n>.jsonl, or <song>_boss-<part>-<difficulty>_<inputs>_<n>.jsonl)");
    // `two`: the lines carry a p2 object (format 4). A boss tape is a
    // two-player match written as one-player lines (tapes.md 1).
    const bool boss = nm.mode == "boss";
    const bool two = !nm.mode.empty() && !boss;
    if (!nm.mode.empty()) group = nm.mode;
    else if (nm.part[0] == Part::Rhythm) group = "bass";
    const SongInfo* song = nullptr;
    for (const SongInfo& s : cx.songs.songs())
        if (s.name == nm.song) song = &s;
    if (!song) return end("no song " + nm.song + " on this disc");
    Chart chart;
    try {
        chart = loadChart(*cx.disc, song->name);
    } catch (const std::exception& e) {
        return end(std::string("chart: ") + e.what());
    }
    // As the song screen sets up one player's quickplay (ui/song_screen.cpp):
    // guitar, or bass on the rhythm charts and star phrases (gameplay-bass.md 1);
    // format 4: the two players of the name's mode, parts and difficulties.
    MatchSetup ms;
    const bool coop = nm.mode == "coop" || nm.mode == "qp2p";
    ms.mode = boss ? GameMode::Boss : !two ? GameMode::Solo : coop ? GameMode::Coop : nm.mode == "faceoff" ? GameMode::FaceOff : GameMode::Battle;
    ms.coopNetworkDeploy = two && nm.mode == "coop";  // p2_coop recorded offline (gameplay-notes-r2.md B3)
    ms.players = two || boss ? 2 : 1;
    ms.part = nm.part;
    ms.difficulty = nm.diffs;
    ms.autoplay = {false, false};
    ms.hopoScale = song->hammerOnMeasureScale > 0 ? song->hammerOnMeasureScale : cx.tuning.defaultHammerOnMeasureScale;
    ms.useCoopTracks = song->useCoopNotetracks;
    // The 360's input offset: xenon_input_offset (-66 ms) + the song's; the
    // tapes are the 360's, whose windows sit 0.066 s later (gameplay-guitar.md 5).
    // (The live port leaves xenon_input_offset out, D7.)
    ms.inputOffsetMs = float(cx.tuning.xenonInputOffset + song->inputOffset);
    // tapes.md "Speed": `<inputs>` ending in `-slow` / `-slower` / `-slowest`
    // ran at the speed factor 0.8 / 0.6666667 / 0.5, set before the song
    // (current_speedfactor, G-34; gameplay-guitar.md 12). Taken from the name:
    // the delta x 60 rule is not exact in float32 at 0.8 and 0.6666667
    // (f32(delta x 60) = 0.8000001, 0.66666675).
    auto endsWith = [&](const char* suf) {
        const size_t k = std::strlen(suf);
        return nm.inputs.size() >= k && nm.inputs.compare(nm.inputs.size() - k, k, suf) == 0;
    };
    if (endsWith("-slow")) ms.speed = 0.8f;
    else if (endsWith("-slower")) ms.speed = 0.6666667f;
    else if (endsWith("-slowest")) ms.speed = 0.5f;
    // The 360's gem offset (Round 23): xenon_gem_offset (-66) + the song's,
    // in the create_gem and fill_input_array leads.
    ms.gemOffsetMs = platformGemOffset(&cx.globals, cx.tuning, song->gemOffset, false);
    // The tape's script generator, kept across fail-menu retries (restart_song
    // draws from it; a retry builds a new Match on it).
    ScriptRandom scriptRandom;
    ms.random = &scriptRandom;
    // The boss form: the song's props name its boss (`boss`, as the song
    // start sets current_boss and boss_battle = 1).
    uint32_t bossProps = 0;
    double leadInS = kLeadInS;
    if (boss) {
        if (const qb::Value* props = cx.globals.find(qbkey::key("gh3_songlist_props")); props && props->st)
            if (const qb::Value* ss = cx.globals.field(*props->st, qbkey::key(song->name)); ss && ss->st)
                if (const qb::Value* b = ss->st->find(qbkey::key("boss"))) bossProps = b->key;
        if (!bossProps) return end("the song " + song->name + " has no boss");
        // The lead-in: the quickplay intro's length in the tape's venue
        // (tapes.md: z_hof), `<zone>_<type>_Transition.time` (stage.md 2.6).
        // The venue table is in the zone's own QB files, else the default.
        std::unique_ptr<venue::Venue> zone;
        try {
            zone = venue::load(*cx.disc, kBossZone);
        } catch (const std::exception& e) {
            return end(std::string(kBossZone) + ": " + e.what());
        }
        const qb::Value* tr = zone->find(zone->key("_Intro_Transition"));
        if (!tr || !tr->st) tr = cx.globals.find(qbkey::key("Default_Intro_Transition"));
        const qb::Value* tm = tr && tr->st ? tr->st->find(qbkey::key("time")) : nullptr;
        if (!tm) return end("no intro transition time");
        leadInS = -double(tm->number()) / 1000.0;
        // Each highway's travel (scroll_time x p2_scroll_time_factor -
        // destroy_time), as the song screen's highways give it.
        for (int p = 0; p < 2; ++p) ms.travelMs[size_t(p)] = gemLeadMs(&cx.globals, nm.diff, true, 0, 0.0);
    }
    auto match = std::make_unique<Match>();
    std::string err;
    if (!match->start(chart, cx.tuning, &cx.globals, ms, bossProps, err)) return end("cannot start: " + err);
    for (int p = 0; p < match->players(); ++p) match->player(p).clearEvents();
    // The song's end as the song screen runs it (SongEnd, gameplay-guitar.md 8).
    SongEnd songEnd;
    songEnd.start(SongEnd::endTimeMs(chart, song->useCoopNotetracks), leadInS * 1000.0, SongEnd::winDelayMs(cx.globals),
                  SongEnd::wonTransitionMs(cx.globals));
    songEnd.setBattle(ms.mode == GameMode::Battle);  // the sudden-death song end (Round 17)

    std::ifstream in(path, std::ios::binary);
    if (!in) return end("cannot open the tape");
    std::string line;
    std::vector<std::string> v;
    double t = leadInS;
    size_t n = 0;
    size_t randomLines = 0;  // lines whose random column is not empty (diagnostic)
    auto randomInfo = [&]() {
        std::printf("replay: %s: info: random column (diagnostic, not compared): %zu lines with draws, ours none\n", name.c_str(), randomLines);
        return false;
    };
    int format = 0;
    // tapes.md 4: a bot tape's inputs of line N are judged on line N + 1
    // (gameplay-guitar.md 2), so they are fed one frame later; line 0 of a
    // bot tape gets no input. Controller tapes feed line N into frame N.
    // "bot" and its variants ("bot-30fps": the bot at another frame time).
    const bool bot = nm.inputs == "bot" || nm.inputs.rfind("bot-", 0) == 0;
    FrameInput late, late2;
    std::vector<std::string> v2;
    std::string p1Text, p2Text;
    // tapes.md "Format 4", mixed tapes: player 1 bot (format 1 keys), the p2
    // object in controller form; the bot rule follows the player (p1 one
    // frame late, p2 on its own line). Fixed by line 0.
    bool mixed = false;
    FailMenu menu;
    bool prevStrum = false, prevStrum2 = false;
    long retryLine = -1;      // L: the line the fail menu's Retry was taken on
    float heldMeter = 0;      // the failed meter, shown until the reset line
    // The failed song's players, still shown on L + 2: the tapes' player
    // columns (total_notes, seed7 line 10954) reset from L + 3.
    std::unique_ptr<Match> failedMatch;
    bool p1HasHit = false;  // two players: player 1 has had a judged hit (hit counters below)
    while (std::getline(in, line)) {
        int lineFormat = 0;
        const bool hasP2 = splitP2(line, p1Text, p2Text);
        if (hasP2 != two) return end("line " + std::to_string(n) + (two ? ": no p2 object in a two-player tape" : ": a p2 object in a one-player tape"));
        if (!parseLine(hasP2 ? p1Text : line, v, lineFormat, err)) return end("line " + std::to_string(n) + ": not a format 1, 2, 3, 4 or 5 line (" + err + ")");
        if (two && lineFormat == 2) return end("line " + std::to_string(n) + ": format 4 holds a format 1, 3 or 5 line");
        if (two && n == 0) mixed = lineFormat == 1 && p2Text.find("\"star_power_button\":") != std::string::npos;
        bool p2Tilt = false;
        if (two && !parseP2(p2Text, v2, lineFormat >= 3 || mixed, p2Tilt, err)) return end("line " + std::to_string(n) + ": " + err);
        if (n == 0) format = lineFormat;
        if (lineFormat != format) return end("line " + std::to_string(n) + ": format " + std::to_string(lineFormat) + " in a format " + std::to_string(format) + " tape");
        if (std::atol(v[0].c_str()) != long(n)) return end("line " + std::to_string(n) + ": tick is " + v[0]);
        // Feed.
        const float delta = std::strtof(v[2].c_str(), nullptr);
        FrameInput fi;
        fi.frets = fretsOf(std::atol(v[3].c_str()));
        // The strum column is the strum bar's state: a strum held over
        // consecutive lines is one strum, judged on its first line (seed7 /
        // seed10: no second line of a held strum ever costs meter, 111 of
        // 111; notes round 27 Q2 2, "the same strum still held").
        const bool strumHeld = std::atoi(v[4].c_str()) != 0;
        fi.strum = strumHeld && !prevStrum;
        prevStrum = strumHeld;
        // The quickplay fail menu's Retry (notes round 27, Q2; screens.md
        // 2.1). k = lines since the press (L): L and L + 1 held (the kill's
        // 2-game-frame wait); on L + 2 the song starts again: clock -3.000
        // (fast intro 3000 ms), slow motion; L + 2 .. L + 7 paused (p = 2
        // stream polls, the crowd-sound wait, the transition wait, the
        // unpause frame); L + 8 is the first moving line.
        const long k = retryLine >= 0 ? long(n) - retryLine : -1;
        if (k == 2) {
            heldMeter = match->player(0).stats().health;
            failedMatch = std::move(match);
            match = std::make_unique<Match>();
            if (!match->start(chart, cx.tuning, &cx.globals, ms, bossProps, err)) return end("cannot restart: " + err);
            for (int p = 0; p < match->players(); ++p) match->player(p).clearEvents();
            songEnd.start(SongEnd::endTimeMs(chart, song->useCoopNotetracks), -3000.0, SongEnd::winDelayMs(cx.globals),
                          SongEnd::wonTransitionMs(cx.globals));
            songEnd.setBattle(ms.mode == GameMode::Battle);
            t = -3.0;
        }
        const bool retrying = k >= 0 && k < 8;
        if (k >= 8) retryLine = -1;
        if (k == 3) failedMatch.reset();
        // The song-won transition over, the timer stops (SongEnd).
        if (!retrying && songEnd.timerRuns()) t += double(delta);
        // The fail menu takes input from H, the first line after the pause
        // (one player; the two-player fail menus are not replayed).
        if (!two && retryLine < 0 && match->outcome() == Match::Outcome::Failed && !songEnd.timerRuns()) {
            switch (menu.input(fi.frets, strumHeld)) {
            case FailMenu::Pick::None: break;
            case FailMenu::Pick::Retry:
                retryLine = long(n);
                // restart_song's loading screen (restart mode): 2 script random
                // draws, the tip source and the tip (their ranges do not move
                // the generator).
                scriptRandom.draw(1), scriptRandom.draw(1);
                break;
            case FailMenu::Pick::Other:
                return end("line " + std::to_string(n) + ": the fail menu chose " + menu.focusName() + ", not RETRY SONG (not replayed)");
            }
        } else {
            menu.track(fi.frets, strumHeld);
        }
        // The whammy bar position (gameplay-guitar.md 7): format 3's whammy_raw
        // / 32768. Formats 1 and 2 record on/off only, no position (tapes.md
        // 4): fed as a bar at rest, so no whammy star power (bot tapes too).
        fi.whammy = format >= 3 ? float(std::atol(v[18].c_str())) / 32768.0f : 0.0f;
        // Format 2, 3 and 5: the star power button (a one-frame press deploys).
        fi.starPower = format >= 2 && std::atoi(v[17].c_str()) != 0;
        // Tilt (gameplay-guitar.md 11, tapes.md 4): the lab's guitar is kind A;
        // format 5's raw tilt axis, 0 (no tilt) on tapes without the key. The
        // autoplay never reads the tilt.
        fi.tiltDevice = !bot;
        fi.tiltValue = tiltReading(format == 5 ? int(std::atol(v[19].c_str())) : 0);
        if (bot || mixed) std::swap(fi, late);
        // Format 4: player 2's input, read the same way (one frame late on bot tapes).
        FrameInput fi2;
        if (two) {
            fi2.frets = fretsOf(std::atol(v2[3].c_str()));
            const bool strumHeld2 = std::atoi(v2[4].c_str()) != 0;
            fi2.strum = strumHeld2 && !prevStrum2;
            prevStrum2 = strumHeld2;
            const bool p2Controller = format >= 3 || mixed;
            fi2.whammy = p2Controller ? float(std::atol(v2[18].c_str())) / 32768.0f : 0.0f;
            fi2.starPower = p2Controller && std::atoi(v2[17].c_str()) != 0;
            fi2.tiltDevice = p2Controller;
            fi2.tiltValue = tiltReading(p2Tilt ? int(std::atol(v2[19].c_str())) : 0);
            if (bot && !mixed) std::swap(fi2, late2);
        }
        // Revision 2 tapes (tapes.md "Random column revisions"): the battle
        // scripts' random requests take this line's `gen` values, in order.
        if (ms.mode == GameMode::Battle || boss) {
            // `"gen:<value>@attack"` / `"gen:<value>@string"`, each kind in order.
            std::deque<int32_t> attack, string;
            const std::string& rcol = v[6];
            for (size_t p = rcol.find("\"gen:"); p != std::string::npos; p = rcol.find("\"gen:", p + 5)) {
                char* e = nullptr;
                const int32_t value = int32_t(std::strtol(rcol.c_str() + p + 5, &e, 10));
                const std::string kind(e, std::strcspn(e, "\""));
                if (kind == "@attack") attack.push_back(value);
                else if (kind == "@string") string.push_back(value);
            }
            // GD06_REPLAY_GEN_SWAP=1: a line's two attack values taken in the
            // other order (which belongs to which player: UNKNOWN, tapes.md).
            static const bool swapPicks = std::getenv("GD06_REPLAY_GEN_SWAP") != nullptr;
            if (swapPicks && attack.size() == 2) std::swap(attack[0], attack[1]);
            match->setRandomFeed(std::move(attack), std::move(string));
        }
        // Won: nothing is left to judge (as the song screen's tick).
        const bool playing = !retrying && match->outcome() == Match::Outcome::None;
        if (playing && !songEnd.won()) match->frame(t * 1000.0, double(delta) * 1000.0, {fi, fi2});
        // Failed on this frame: the song-lost transition, then the timer stops (G-28).
        if (retrying) {
        } else if (playing && ms.mode == GameMode::Boss && match->outcome() == Match::Outcome::Failed) {
            songEnd.bossKo(SongEnd::lostTransitionMs(cx.globals), delta);  // pause, 0.2 s, then the transition (Round 30 5)
        } else if (playing && match->outcome() == Match::Outcome::Failed) songEnd.failed(SongEnd::lostTransitionMs(cx.globals), t);
        // A battle KO on this frame: the song-won transition from it (Round 19).
        else if (playing && ms.mode == GameMode::Battle && match->outcome() != Match::Outcome::None) songEnd.battleKo(t);
        else songEnd.frame(delta, *match, t);
        // The random column is diagnostic, not compared (tapes.md "Random
        // draws": venue particle draws); our guitar core draws none.
        if (v[6] != "[]") ++randomLines;
        // Compare, in the spec's order: player 1, then player 2 (format 4).
        char tb[48];
        std::snprintf(tb, sizeof tb, "%.9f", t);
        if (v[1] != tb) {
            char b[512];
            std::snprintf(b, sizeof b, "first difference at line %zu (song time %s s): song_time expected %s, found %s", n, v[1].c_str(), v[1].c_str(), tb);
            end(b);
            return randomInfo();
        }
        Match& shown = k == 2 && failedMatch ? *failedMatch : *match;
        // The two hit counters: each player's judged hits of the frame.
        int hitsOf[2] = {0, 0};
        for (int pi = 0; pi < shown.players() && pi < 2; ++pi) {
            for (const PlayerEvent& e : shown.player(pi).events())
                if (e.kind == PlayerEvent::Kind::Hit) ++hitsOf[pi];
            shown.player(pi).clearEvents();
        }
        // A boss tape's two hit counters count the boss's hits too (tapes.md 1, the boss form).
        if (boss) hitsOf[0] += hitsOf[1], hitsOf[1] = 0;
        // Two players: until player 1 has had a judged hit (its hits of this
        // frame count, judged before player 2's), player 2's hits are in
        // player 1's columns. Measured on every two-player tape: the
        // early-miss pairs (coop easy lines 2366-2472, qp2p medium
        // 1391-...: player 2 hits, player 1 not yet) and the first hit line
        // of the others (both hit on one line: each its own). How the lab
        // tells the players apart is not in the spec (tapes.md "Format 4").
        if (two && !boss) {
            if (hitsOf[0] > 0) p1HasHit = true;
            if (!p1HasHit) hitsOf[0] += hitsOf[1], hitsOf[1] = 0;
        }
        // A boss tape records player 1 only (the boss's columns are not taped).
        for (int pi = 0; pi < (boss ? 1 : shown.players()); ++pi) {
            const std::vector<std::string>& w = pi ? v2 : v;
            Player& p = shown.player(pi);
            const int hits = hitsOf[pi < 2 ? pi : 0];
            const PlayerStats& st = p.stats();
            struct Cmp {
                size_t k;
                bool same;
                std::string found;
            };
            auto i = [&](size_t k, long found) { return Cmp{k, std::atol(w[k].c_str()) == found, std::to_string(found)}; };
            auto f = [&](size_t k, float found) { return Cmp{k, std::strtof(w[k].c_str(), nullptr) == found, fmtFloat(found)}; };
            const Cmp cmp[] = {
                i(7, hits),  // a hit judged: our judge raises one Hit event a note
                i(8, hits),
                i(9, st.notesHit),
                f(10, float(st.scoreExact)),
                i(11, st.currentRun),
                i(12, st.multiplier()),
                f(13, st.starPower),
                i(14, st.starPowerActive ? 1 : 0),
                // The meter keeps the failed value on L + 2 and L + 3 and is 1
                // from L + 4 (the tapes). OPEN (notes round 27, Q2 4): the
                // scripts set the player meter on L + 5 (crowd_reset after the
                // 1-frame sound wait); L + 4 fits the tapes, as if the column
                // follows the crowd value set at crowd_reset's start.
                f(15, pi == 0 && (k == 2 || k == 3) ? heldMeter : st.health),
                i(16, st.totalNotes),
            };
            for (const Cmp& c : cmp)
                if (!c.same) {
                    char b[512];
                    std::snprintf(b, sizeof b, "first difference at line %zu (song time %s s): %s%s expected %s, found %s", n, v[1].c_str(),
                                  two ? (pi ? "p2 " : "p1 ") : "", kKeys[c.k], w[c.k].c_str(), c.found.c_str());
                    end(b);
                    return randomInfo();
                }
        }
        ++n;
    }
    if (!n) return end("empty tape");
    std::printf("replay: %s: identical (%zu lines)\n", name.c_str(), n);
    // G-30 / G-29: base score before play and the stars the song-won script
    // would give this score (the tapes carry neither: info, not compared).
    for (int p = 0; p < match->players(); ++p)
        std::printf("replay: %s: info: %sbase score %.0f, score %.0f, stars %d\n", name.c_str(), two ? (p ? "p2 " : "p1 ") : "",
                    match->baseScore(p), double(match->player(p).stats().scoreExact),
                    Match::stars(double(match->player(p).stats().scoreExact), match->baseScore(p)));
    randomInfo();
    return true;
}

}  // namespace

int runReplay(const std::string& discPath, const std::string& tape, const std::string& folder) {
    Context cx;
    std::string error;
    cx.disc = Disc::open(discPath, error);
    if (!cx.disc) {
        std::fprintf(stderr, "replay: %s\n", error.c_str());
        return 2;
    }
    try {
        cx.globals.load(*cx.disc);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "replay: globals: %s\n", e.what());
        return 2;
    }
    if (!cx.songs.load(cx.globals) || !cx.tuning.load(cx.globals)) {
        std::fprintf(stderr, "replay: the song list or the gameplay tuning is missing\n");
        return 2;
    }
    // GD06_ENHANCED_ALL=0|1|cheats (gate 9, docs/spec/universal.md): replay
    // with every Enhanced option off (0), every option on but the gameplay
    // cheats (1), or every option on (cheats). Applied as the game applies
    // them (applyEnhancedGlobals); nothing is saved. Unset: the statics' own
    // defaults, as before.
    if (const char* ea = std::getenv("GD06_ENHANCED_ALL")) {
        const std::string mode = ea;
        static const char* const kCheats[] = {"hopo_mode", "easy_chords", "cheat_multiplier", "cheat_full_sp",
                                              "cheat_unlock_all", "autoplay", "no_fail"};
        EnhancedStore st;
        st.load("");
        for (const EnhancedSetting& e : enhancedSettings()) {
            if (e.values.empty()) continue;  // the offsets stay 0 (calibration, not an option)
            const bool cheat = std::any_of(std::begin(kCheats), std::end(kCheats),
                                           [&](const char* k) { return std::strcmp(k, e.key) == 0; });
            std::string v = e.values.back();
            if (mode == "0" || (mode == "1" && cheat)) {
                v = e.values.front();  // "off" or "none" when the setting has one
                for (const char* x : e.values)
                    if (std::strcmp(x, "none") == 0) v = x;
                for (const char* x : e.values)
                    if (std::strcmp(x, "off") == 0) v = x;
            }
            st.set(e.key, v);
        }
        applyEnhancedGlobals(st);
        std::printf("replay: Enhanced options: %s\n", mode == "0" ? "all off" : mode == "1" ? "all on but the cheats" : "all on");
    }
    std::vector<std::string> tapes;
    if (!tape.empty()) tapes.push_back(tape);
    if (!folder.empty()) {
        std::error_code ec;
        std::vector<std::string> found;
        for (const auto& e : fs::directory_iterator(folder, ec))
            if (e.is_regular_file(ec) && e.path().extension() == ".jsonl") found.push_back(e.path().string());
        if (ec) {
            std::fprintf(stderr, "replay: %s: %s\n", folder.c_str(), ec.message().c_str());
            return 2;
        }
        std::sort(found.begin(), found.end());
        tapes.insert(tapes.end(), found.begin(), found.end());
    }
    // Per group: one player's guitar, then bass (formats 1-3), then each two-player mode (format 4).
    std::map<std::string, std::pair<size_t, size_t>> groups;
    size_t same = 0;
    for (const std::string& t : tapes) {
        std::string group;
        const bool ok = replayTape(cx, t, group);
        same += ok ? 1 : 0;
        auto& g = groups[group];
        g.first += ok ? 1 : 0, ++g.second;
    }
    if (!folder.empty() || tapes.size() > 1)
        for (const char* gname : {"guitar", "bass", "coop", "qp2p", "faceoff", "battle", "boss"})
            if (auto it = groups.find(gname); it != groups.end())
                std::printf("%s: %zu of %zu tapes identical\n", gname, it->second.first, it->second.second);
    return same == tapes.size() && !tapes.empty() ? 0 : 1;
}
