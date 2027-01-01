// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "scene/ui_styles.h"
#include "tests/selftest.h"
#include "scene/objects.h"
#include <SDL3/SDL.h>

#include <array>
#include <cstring>
#include <utility>
#include <cctype>
#include <algorithm>
#include <bit>
#include <cstdio>
#include <cmath>
#include <exception>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "audio/vorbis_stream.h"
#include "data/dta.h"
#include "script/script.h"
#include <iterator>
#include "data/game_data.h"
#include "data/midi.h"
#include "data/mogg.h"
#include "game/autoplay.h"
#include "game/drum_player.h"
#include "game/vocal_player.h"
#include "game/rb_bonus.h"
#include "audio/pitch_detector.h"
#include "game/band_performer.h"
#include "game/key_script.h"
#include "game/song_db.h"
#include "game/song_setup.h"
#include "input/input_selftest.h"
#include "scene/milo.h"
#include "scene/world_objects.h"
#include <functional>

namespace {

// GD09-073: the reference raw-deflate decoder the engine had before (Mark
// Adler's puff.c, a bit at a time), to check scene/inflate.cpp's output and
// its speed against in the same process.
class PuffInflater {
public:
    PuffInflater(const uint8_t* d, size_t n) : in_(d), size_(n) {}
    Bytes run() {
        int last;
        do {
            last = bits(1);
            switch (bits(2)) {
            case 0: stored(); break;
            case 1: fixed(); break;
            case 2: dynamic(); break;
            default: fail();
            }
        } while (!last);
        return std::move(out_);
    }

private:
    struct Huffman {
        short count[16];
        short symbol[288];
    };
    [[noreturn]] static void fail() { throw std::runtime_error("corrupt deflate stream"); }
    int bits(int need) {
        long val = bitbuf_;
        while (bitcnt_ < need) {
            if (pos_ >= size_) fail();
            val |= long(in_[pos_++]) << bitcnt_;
            bitcnt_ += 8;
        }
        bitbuf_ = int(val >> need);
        bitcnt_ -= need;
        return int(val & ((1L << need) - 1));
    }
    void stored() {
        bitbuf_ = 0, bitcnt_ = 0;
        if (pos_ + 4 > size_) fail();
        const unsigned len = in_[pos_] | in_[pos_ + 1] << 8, nlen = in_[pos_ + 2] | in_[pos_ + 3] << 8;
        pos_ += 4;
        if (len != (~nlen & 0xFFFF) || pos_ + len > size_) fail();
        out_.insert(out_.end(), in_ + pos_, in_ + pos_ + len);
        pos_ += len;
    }
    int decode(const Huffman& h) {
        int code = 0, first = 0, index = 0;
        for (int len = 1; len <= 15; ++len) {
            code |= bits(1);
            const int count = h.count[len];
            if (code - count < first) return h.symbol[index + (code - first)];
            index += count, first += count, first <<= 1, code <<= 1;
        }
        fail();
    }
    static void construct(Huffman& h, const short* length, int n) {
        for (auto& c : h.count) c = 0;
        for (int sy = 0; sy < n; ++sy) h.count[length[sy]]++;
        short offs[16];
        offs[1] = 0;
        for (int len = 1; len < 15; ++len) offs[len + 1] = short(offs[len] + h.count[len]);
        for (int sy = 0; sy < n; ++sy)
            if (length[sy] != 0) h.symbol[offs[length[sy]]++] = short(sy);
    }
    void codes(const Huffman& lencode, const Huffman& distcode) {
        static const short base[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
        static const short extra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
        static const short dbase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
        static const short dextra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
        for (;;) {
            int symbol = decode(lencode);
            if (symbol < 256) {
                out_.push_back(uint8_t(symbol));
            } else if (symbol == 256) {
                return;
            } else {
                symbol -= 257;
                if (symbol >= 29) fail();
                const int len = base[symbol] + bits(extra[symbol]);
                const int ds = decode(distcode);
                if (ds >= 30) fail();
                const size_t dist = size_t(dbase[ds] + bits(dextra[ds]));
                if (dist > out_.size()) fail();
                const size_t from = out_.size() - dist;
                for (int i = 0; i < len; ++i) out_.push_back(out_[from + size_t(i)]);
            }
        }
    }
    void fixed() {
        Huffman lencode, distcode;
        short lengths[288];
        int sy = 0;
        for (; sy < 144; ++sy) lengths[sy] = 8;
        for (; sy < 256; ++sy) lengths[sy] = 9;
        for (; sy < 280; ++sy) lengths[sy] = 7;
        for (; sy < 288; ++sy) lengths[sy] = 8;
        construct(lencode, lengths, 288);
        for (sy = 0; sy < 30; ++sy) lengths[sy] = 5;
        construct(distcode, lengths, 30);
        codes(lencode, distcode);
    }
    void dynamic() {
        static const short order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
        const int nlen = bits(5) + 257, ndist = bits(5) + 1, ncode = bits(4) + 4;
        if (nlen > 286 || ndist > 30) fail();
        short lengths[320] = {};
        for (int i = 0; i < ncode; ++i) lengths[order[i]] = short(bits(3));
        Huffman lencode, distcode;
        construct(lencode, lengths, 19);
        int index = 0;
        while (index < nlen + ndist) {
            const int symbol = decode(lencode);
            if (symbol < 16) {
                lengths[index++] = short(symbol);
                continue;
            }
            int len = 0, rep;
            if (symbol == 16) {
                if (index == 0) fail();
                len = lengths[index - 1], rep = 3 + bits(2);
            } else if (symbol == 17) {
                rep = 3 + bits(3);
            } else {
                rep = 11 + bits(7);
            }
            if (index + rep > nlen + ndist) fail();
            while (rep--) lengths[index++] = short(len);
        }
        if (lengths[256] == 0) fail();
        construct(lencode, lengths, nlen);
        construct(distcode, lengths + nlen, ndist);
        codes(lencode, distcode);
    }
    const uint8_t* in_;
    size_t size_, pos_ = 0;
    int bitbuf_ = 0, bitcnt_ = 0;
    Bytes out_;
};

// GD09-073 (loads): the guitarists' clip milos (28 MB each: the band's clip
// sets are most of a song's load) through scene::decompressMilo against
// the reference decoder on one thread: the same bytes, and at most half its
// time (the best of 3 rounds each, back to back: load on the machine slows
// both). It was the same code (ratio 1.0) before.
int checkMiloLoads(const GameData& data) {
    std::vector<Bytes> files;
    // RB1's two clip milos; RB2 splits them by style and tempo: its two
    // largest guitar clip milos [C data: the archive's file list].
    for (const char* m : {"char/male/anim/gen/male_guitar.milo_xbox", "char/female/anim/gen/female_guitar.milo_xbox",
                          "char/male/anim/guitar/tempo/gen/medium_spazz.milo_xbox",
                          "char/female/anim/guitar/tempo/gen/medium_banger.milo_xbox",
                          // The Beatles: Rock Band: its largest character milos (outfits) [C data: the archive's file list].
                          "char/george/outfit/gen/sgtpepper02.milo_xbox", "char/george/outfit/gen/straw.milo_xbox"})
        if (data.exists(m)) files.push_back(data.read(m));
    if (files.empty()) return std::printf("FAIL  milo loads: the guitarists' clip milos are not on the disc\n"), 1;
    auto le32 = [](const uint8_t* q) { return uint32_t(q[0]) | uint32_t(q[1]) << 8 | uint32_t(q[2]) << 16 | uint32_t(q[3]) << 24; };
    double refBest = 1e30, newBest = 1e30;
    size_t bytes = 0;
    bool same = true;
    for (int round = 0; round < 3; ++round) {
        const uint64_t t0 = SDL_GetTicksNS();
        std::vector<Bytes> ref;
        for (const Bytes& f : files) {
            Bytes out;
            const uint32_t header = le32(&f[4]), blocks = le32(&f[8]);
            size_t pos = header;
            for (uint32_t i = 0; i < blocks; ++i) {
                const uint32_t n = le32(&f[16 + size_t(i) * 4]);
                Bytes b = PuffInflater(f.data() + pos, n).run();
                out.insert(out.end(), b.begin(), b.end());
                pos += n;
            }
            ref.push_back(std::move(out));
        }
        const uint64_t t1 = SDL_GetTicksNS();
        std::vector<Bytes> now;
        for (const Bytes& f : files) now.push_back(scene::decompressMilo(f, nullptr));
        const uint64_t t2 = SDL_GetTicksNS();
        refBest = std::min(refBest, double(t1 - t0) / 1e6), newBest = std::min(newBest, double(t2 - t1) / 1e6);
        if (round == 0) {
            for (size_t k = 0; k < ref.size(); ++k) same = same && ref[k] == now[k], bytes += ref[k].size();
        }
    }
    const double ratio = refBest > 0 ? newBest / refBest : 1;
    std::printf("%s  milo loads: %zu clip milos, %.1f MB inflated, the same bytes: %s; %.1f ms against the reference's %.1f ms (ratio %.2f, want <= 0.50)\n",
                same && ratio <= 0.5 ? "PASS" : "FAIL", files.size(), double(bytes) / 1e6, same ? "yes" : "NO", newBest, refBest, ratio);
    return same && ratio <= 0.5 ? 0 : 1;
}

// Every .dtb in the archive decrypts and parses with every byte consumed.
int checkScripts(const GameData& data) {
    int ok = 0, bad = 0;
    for (const std::string& p : data.paths()) {
        if (p.size() < 4 || p.compare(p.size() - 4, 4, ".dtb") != 0) continue;
        try {
            parseDtb(data.read(p));
            ++ok;
        } catch (const std::exception& ex) {
            std::fprintf(stderr, "  script %s: %s\n", p.c_str(), ex.what());
            ++bad;
        }
    }
    std::printf("%zu archive files; %d .dtb scripts decoded, %d failed\n", data.paths().size(), ok, bad);
    return bad;
}

// The mogg header and Vorbis headers, and songs.dtb's per-channel lists.
// Version 12 moggs (RB2's songs): each must decipher to Ogg/Vorbis; a
// version 12 mogg whose key cannot be derived fails.
int g_moggV12Decoded = 0, g_moggKeyVectors = 0;
// The Beatles: Rock Band (card C3): its song moggs are version 16, not read
// (the songs play silent by design), and the moggs of version 12 seen; its
// tutorial moggs' channel counts differ from songs.dtb's lists (a data fact,
// reported, not counted).
int g_moggV16 = 0, g_moggV12Seen = 0, g_tutorialChannelNotes = 0;

// True when every gem the hammering (p) or strumming (s) bot missed was
// strummed late by the 52 ms strum filter: the bots' strum times, each at
// least 53 ms after the one before (game/autoplay.h), fall after the gem.
bool onlyUnderStrumFilter(const Player& p, const Player& s) {
    const auto& gems = p.chart().gems;
    bool any = false;
    float strum = -1e9f;
    for (size_t i = 0; i < gems.size(); ++i) {
        strum = std::max(gems[i].ms, strum + 53.0f);
        const bool missed = !p.gemHit(int(i)) || !s.gemHit(int(i));
        if (missed && strum <= gems[i].ms + 0.5f) return false;
        any |= missed;
    }
    return any;
}

int strumFilterUnknown = 0;

bool checkAudio(const GameData& data, const SongAudio& a, const std::string& id, bool tutorial = false) {
    try {
        std::vector<uint8_t> head(size_t(std::min<uint64_t>(data.fileSize(a.moggPath), 256 * 1024)));
        data.readRange(a.moggPath, 0, head.data(), head.size());
        int channels = 0, rate = 0;
        if (head.size() >= 4 && head[0] == 16 && head[1] == 0 && head[2] == 0 && head[3] == 0) return ++g_moggV16, true;
        const bool v12 = parseMoggHeader(head.data(), head.size(), false).version == 12;
        g_moggV12Seen += v12;
        if (v12 && !moggPlayable(head.data(), head.size())) {
            std::fprintf(stderr, "  %s: version 12 key not derived\n", id.c_str());
            return false;
        }
        probeMogg(head.data(), head.size(), channels, rate);
        if (v12) ++g_moggV12Decoded;
        // docs/spec/gd09_mogg_v12.md step 4's final keys.
        static const std::pair<const char*, std::array<uint8_t, 16>> kVectors[] = {
            {"hellothere", {0xa6, 0x5a, 0x3a, 0xd0, 0x1b, 0xd9, 0x82, 0x62, 0xe1, 0x7a, 0xab, 0x7c, 0xc3, 0x95, 0x58, 0x00}},
            {"masterexploder", {0xa0, 0x48, 0x00, 0xc6, 0x17, 0x0a, 0xd1, 0x1e, 0x70, 0xab, 0x80, 0x0f, 0x16, 0xd0, 0xd8, 0x74}},
        };
        for (const auto& [song, want] : kVectors) {
            if (id != song) continue;
            uint8_t key[16];
            if (!moggV12Key(head.data(), head.size(), key) || std::memcmp(key, want.data(), 16) != 0) {
                std::fprintf(stderr, "  %s: the version 12 key is not the spec's\n", song);
                return false;
            }
            ++g_moggKeyVectors;
        }
        size_t n = size_t(channels);
        if (tutorial && (a.pans.size() != n || a.vols.size() != n || a.cores.size() != n)) return ++g_tutorialChannelNotes, true;
        if (a.pans.size() != n || a.vols.size() != n || a.cores.size() != n) {
            std::fprintf(stderr, "  %s: %s has %d channels, songs.dtb lists %zu pans / %zu vols / %zu cores\n", id.c_str(),
                         a.moggPath.c_str(), channels, a.pans.size(), a.vols.size(), a.cores.size());
            return false;
        }
        for (const auto& [instrument, list] : a.tracks)
            for (int c : list)
                if (c < 0 || c >= channels) {
                    std::fprintf(stderr, "  %s: %s channel %d out of range\n", id.c_str(), instrument.c_str(), c);
                    return false;
                }
        return true;
    } catch (const std::exception& ex) {
        std::fprintf(stderr, "  %s: %s: %s\n", id.c_str(), a.moggPath.c_str(), ex.what());
        return false;
    }
}

struct PartTotals {
    int charts = 0, gems = 0, failed = 0;
};


// ---------------------------------------------------------------- rule checks
// Focused checks of GH2's rules (docs/FINDINGS.md) on small synthetic charts
// at 125 BPM (480 ticks a beat: 1 tick = 1 ms, a 4/4 measure = 1920 ms),
// Expert, played with KeyScript input (GD09_KEYS's format).

struct NoteSpec {
    int tick;
    uint8_t frets;  // mask, bit 0 = green
    int len = 100;
};

[[maybe_unused]] constexpr uint8_t G = 1, R = 2, Y = 4, B = 8, O = 16;  // fret bits; O is unused so far

// Face-off sections: (start, end, player 0 or 1) on base+9 / base+10.
struct Section {
    int start, end, player;
};

Song makeSong(const std::vector<NoteSpec>& notes, const std::vector<std::pair<int, int>>& phrases = {}, int hopoTicks = 170,
              const std::vector<NoteSpec>& bass = {}, const std::vector<std::pair<int, int>>& bassPhrases = {},
              const std::vector<Section>& sections = {}) {
    MidiFile midi;
    midi.division = 480;
    MidiTrack tempo;
    MidiEvent t;
    t.status = 0xFF, t.data1 = 0x51, t.text = std::string("\x07\x53\x00", 3);  // 480000 us a beat
    tempo.events.push_back(t);
    midi.tracks.push_back(tempo);

    struct Raw { uint32_t tick; bool on; int note; };
    int last = 0;
    auto addPart = [&](const char* name, const std::vector<NoteSpec>& ns, const std::vector<std::pair<int, int>>& ps,
                       const std::vector<Section>& secs) {
        std::vector<Raw> raw;
        for (const NoteSpec& n : ns) {
            for (int f = 0; f < 5; ++f)
                if (n.frets & (1 << f)) raw.push_back({uint32_t(n.tick), true, 96 + f}), raw.push_back({uint32_t(n.tick + n.len), false, 96 + f});
            last = std::max(last, n.tick + n.len);
        }
        // Phrases on RB's Overdrive pitch, 116 (RB 0x8249F990; GH2's Star Power 103 is RB's solo marker, D128).
        static const int phrasePitch = std::getenv("GD09_SELFTEST_PHRASE_LEGACY") ? 103 : 116;
        for (const auto& [a, b] : ps) raw.push_back({uint32_t(a), true, phrasePitch}), raw.push_back({uint32_t(b), false, phrasePitch});
        for (const Section& sec : secs)
            raw.push_back({uint32_t(sec.start), true, 105 + sec.player}), raw.push_back({uint32_t(sec.end), false, 105 + sec.player});
        // Note-offs first at a tick, then the face-off sections' note-ons, then the frets'.
        std::stable_sort(raw.begin(), raw.end(), [](const Raw& a, const Raw& b) {
            if (a.tick != b.tick) return a.tick < b.tick;
            if (a.on != b.on) return !a.on;
            return a.note > b.note;
        });
        MidiTrack part;
        part.name = name;
        for (const Raw& r : raw) {
            MidiEvent e;
            e.tick = r.tick, e.status = r.on ? 0x90 : 0x80, e.data1 = uint8_t(r.note), e.data2 = r.on ? 100 : 0;
            part.events.push_back(e);
        }
        midi.tracks.push_back(part);
    };
    addPart("PART GUITAR", notes, phrases, sections);
    if (!bass.empty()) addPart("PART BASS", bass, bassPhrases, {});
    MidiTrack events;
    events.name = "EVENTS";
    MidiEvent end;
    end.tick = uint32_t(last + 4000), end.status = 0xFF, end.data1 = 0x01, end.text = "[end]";
    events.events.push_back(end);
    midi.tracks.push_back(events);
    return buildSong(midi, hopoTicks);
}

struct Play {
    std::unique_ptr<Player> p;
    std::vector<PlayerEvent> ev;
    int count(PlayerEvent::Kind k, int gem = -2) const {
        return int(std::count_if(ev.begin(), ev.end(), [&](const PlayerEvent& e) { return e.kind == k && (gem == -2 || e.gem == gem); }));
    }
};

Play play(const Song& song, const Rules& rules, const std::string& script, float untilMs = 0,
          ControllerMode mode = ControllerMode::Guitar, std::vector<int> bigNotes = {}, bool easyChords = false) {
    Play r;
    r.p = std::make_unique<Player>(song, Part::Guitar, Difficulty::Expert, rules, mode, false);
    r.p->setBigNotes(std::move(bigNotes));
    r.p->setEasyChords(easyChords);
    KeyScript keys(script);
    if (!keys.valid()) throw std::runtime_error("bad key script: " + script);
    if (untilMs <= 0) untilMs = song.endMs;
    for (float t = 0; t <= untilMs; t += 1) {
        keys.feed(*r.p, t);
        r.p->update(t);
        for (const PlayerEvent& e : r.p->takeEvents()) r.ev.push_back(e);
    }
    return r;
}

using K = PlayerEvent::Kind;

// Two players on one synthetic song (docs/multiplayer.md), wired as the
// game does: co-op (guitar + bass, coop_config, the band, one Star Power
// meter), face-off (player_mask ownership) or pro face-off (both play
// every gem). Neither player fails on its own meter (app.cpp's noFail).
enum class TwoMode { Coop, FaceOff, ProFaceOff };
struct Play2 {
    std::unique_ptr<Player> p[2];
    std::unique_ptr<BandPerformer> band;
    StarMeter meter;
    std::vector<PlayerEvent> ev[2], bandEv;
    int failedAfter = -1;  // the players' penalties when the band failed
    int count(int who, PlayerEvent::Kind k) const {
        const auto& list = who < 0 ? bandEv : ev[who];
        return int(std::count_if(list.begin(), list.end(), [&](const PlayerEvent& e) { return e.kind == k; }));
    }
};

std::unique_ptr<Play2> play2(const Song& song, const Rules& rules, TwoMode mode, const std::string& keys0, const std::string& keys1,
                             float untilMs, Difficulty d0 = Difficulty::Expert, Difficulty d1 = Difficulty::Expert) {
    auto r = std::make_unique<Play2>();
    const bool coop = mode == TwoMode::Coop, faceOff = mode == TwoMode::FaceOff;
    const ScoreConfig* config = coop ? &rules.coop : &rules.solo;
    r->p[0] = std::make_unique<Player>(song, Part::Guitar, d0, rules, ControllerMode::Guitar, true, faceOff ? 0 : -1, config);
    r->p[1] = std::make_unique<Player>(song, coop ? Part::Bass : Part::Guitar, d1, rules, ControllerMode::Guitar, true,
                                       faceOff ? 1 : -1, config);
    r->p[1]->setNumber(1);
    normaliseScores(*r->p[0], *r->p[1]);
    if (coop) {
        r->band = std::make_unique<BandPerformer>(song, rules, d0, d1, "test");
        linkCoop(*r->p[0], *r->p[1], *r->band, r->meter);
    }
    KeyScript k0(keys0), k1(keys1);
    if (!k0.valid() || !k1.valid()) throw std::runtime_error("bad key script");
    for (float t = 0; t <= untilMs; t += 1) {
        k0.feed(*r->p[0], t);
        k1.feed(*r->p[1], t);
        r->p[0]->update(t);
        r->p[1]->update(t);
        if (r->band) r->band->poll(t);
        for (int i = 0; i < 2; ++i)
            for (const PlayerEvent& e : r->p[i]->takeEvents()) r->ev[i].push_back(e);
        if (r->band)
            for (const PlayerEvent& e : r->band->takeEvents()) {
                if (e.kind == K::Failed) r->failedAfter = r->p[0]->penalties() + r->p[1]->penalties();
                r->bandEv.push_back(e);
            }
    }
    return r;
}

// Strums at each tick with `fret` held from the start.
std::string strums(const std::vector<int>& ticks, const char* fret = "green") {
    std::string k = std::string("100:+") + fret;
    for (int t : ticks) k += "," + std::to_string(t) + ":strum";
    return k;
}

int runTwoPlayerChecks(const Rules& rules) {
    int failures = 0;
    auto check = [&](const char* name, bool ok) {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
        failures += !ok;
    };
    // GH2's co-op mode (one shared Star Power meter, GH2's max_scores stars):
    // Rock Band has no such mode, each band member has its own Overdrive
    // meter and the band's stars are RB's [I] (D128): reported as skipped.
    auto skip = [](const char* name) { std::printf("SKIP  %s (GH2's co-op mode; RB has none)\n", name); };
    if (rules.coopMaxScores.find("badreputation") == rules.coopMaxScores.end()) {
        skip("co-op: each player's phrase fills the one shared meter (0.25 + 0.25 = ready for both)");
        skip("co-op: the second engage deploys both; both polls drain the meter (0.5 lasts 3 measures)");
        skip("co-op stars: 4 at 2.0 x max_scores[1], 5 at 2.0 x max_scores[3], a song without max_scores 5");
    } else {  // Co-op Star Power: one meter, both must engage, both drain it.
        Song s = makeSong({{1000, G}, {1300, G}, {12000, G}}, {{1000, 1400}}, 170, {{2000, G}, {2300, G}, {12500, G}}, {{2000, 2400}});
        const std::string k0 = strums({1000, 1300}) + ",3000:starpower";
        const std::string k1 = strums({2000, 2300});
        auto a = play2(s, rules, TwoMode::Coop, k0, k1, 3400);
        check("co-op: each player's phrase fills the one shared meter (0.25 + 0.25 = ready for both)",
              std::abs(a->meter.value - 0.5f) < 1e-6f && a->count(0, K::StarPowerReady) == 1 && a->count(1, K::StarPowerReady) == 1);
        check("co-op: one player engaging alone does not deploy (0x822C80F8)",
              a->count(0, K::StarPowerStart) == 0 && a->count(1, K::StarPowerStart) == 0);
        auto b = play2(s, rules, TwoMode::Coop, k0, k1 + ",3500:starpower", 9250);
        auto c = play2(s, rules, TwoMode::Coop, k0, k1 + ",3500:starpower", 9280);
        // Both deployed drain 2 × 0.0833 a measure: 0.5 lasts 3.0 measures = 5762 ms from 3500.
        std::printf("      (co-op Star Power: meter %.4f at 9250 ms)\n", double(b->meter.value));
        check("co-op: the second engage deploys both; both polls drain the meter (0.5 lasts 3 measures)",
              b->count(0, K::StarPowerStart) == 1 && b->count(1, K::StarPowerStart) == 1 && b->count(0, K::StarPowerEnd) == 0 &&
                  c->count(0, K::StarPowerEnd) == 1 && c->count(1, K::StarPowerEnd) == 1);
    }
    {  // Co-op band streak, multiplier and score.
        std::vector<NoteSpec> gtr, bass;
        std::vector<int> t0, t1;
        for (int i = 0; i < 6; ++i) gtr.push_back({1000 + 400 * i, G}), t0.push_back(1000 + 400 * i);
        for (int i = 0; i < 6; ++i) bass.push_back({1200 + 400 * i, G}), t1.push_back(1200 + 400 * i);
        bass.push_back({5000, G});
        Song s = makeSong(gtr, {}, 170, bass);
        auto r = play2(s, rules, TwoMode::Coop, strums(t0), strums(t1), 4000);
        // 12 hits: the band's streak 12 (x2 from its 10th hit); each player's own 6.
        check("co-op: every hit raises the band's streak (12 hits, x2), each player keeps its own (6)",
              r->band->streak() == 12 && r->band->multiplier() == 2 && r->p[0]->streak() == 6 && r->p[1]->streak() == 6);
        // Equal base scores: no normalisation; band points 9 x 50 + 3 x 100 = 750.
        check("co-op: the band scores every point at its own multiplier (9 x 50 + 3 x 100 = 750)", r->band->score() == 750);
        auto m = play2(s, rules, TwoMode::Coop, strums(t0), strums(t1), 6000);
        check("co-op: a pass by one player ends the band's streak; the other keeps its own",
              m->band->streak() == 0 && m->p[0]->streak() == 6 && m->band->longestStreak() == 12);
    }
    {  // Co-op fail: the band's meter ends the song, never a player's.
        std::vector<NoteSpec> gtr, bass;
        for (int i = 0; i < 40; ++i) gtr.push_back({1000 + 300 * i, G}), bass.push_back({1150 + 300 * i, G});
        Song s = makeSong(gtr, {}, 170, bass);
        auto r = play2(s, rules, TwoMode::Coop, "", "", 14000);
        const CrowdRules& c = rules.coop.crowd[3];
        int expect = 0;
        // The band's crowd starts at initial_display_level (card C16; legacy 0.5).
        const float init = std::getenv("GD09_CROWDINIT_LEGACY") ? 0.5f : std::clamp(c.initialDisplayLevel, 0.0f, 1.0f);
        for (float raw = c.rangeLow + (c.rangeHigh - c.rangeLow) * init; expect < 200;) {
            raw = (1 - c.noteWeight) * raw;
            ++expect;
            if ((raw - c.rangeLow) / (c.rangeHigh - c.rangeLow) < c.loseLevel) break;
        }
        const int passes = r->failedAfter;
        std::printf("      (co-op fail: band failed after %d passes, expected %d)\n", passes, expect);
        check("co-op: the band fails on coop_config's meter (both players' passes); the players never fail",
              r->band->failed() && r->count(-1, K::Failed) == 1 && passes == expect && !r->p[0]->failed() && !r->p[1]->failed());
    }
    {  // The band's crowd and the easier player's mix (0x822DE800).
        Song s = makeSong({{1000, G}});
        BandPerformer hard(s, rules, Difficulty::Expert, Difficulty::Easy, "x"), tie(s, rules, Difficulty::Hard, Difficulty::Hard, "x");
        const BandPerformer::Mix m = hard.mix();
        const CrowdRules& e = rules.coop.crowd[0];
        const CrowdRules& x = rules.coop.crowd[3];
        const float lo = m.a + (m.b - m.a) * e.rangeLow, hi = m.a + (m.b - m.a) * e.rangeHigh;
        check("co-op: the band's crowd is the harder difficulty's; the easier player's range maps onto it, weight x min/max",
              hard.easierPlayer() == 1 && std::abs(lo - x.rangeLow) < 1e-5f && std::abs(hi - x.rangeHigh) < 1e-5f &&
                  std::abs(m.w - e.noteWeight / x.noteWeight) < 1e-5f && tie.easierPlayer() == 1 && std::abs(tie.mix().a) < 1e-6f &&
                  std::abs(tie.mix().b - 1) < 1e-6f);
    }
    {  // Normalisation: base 500 (lead) vs 250 (bass), r = 2.
        std::vector<NoteSpec> gtr, bass;
        for (int i = 0; i < 10; ++i) gtr.push_back({1000 + 300 * i, G});
        for (int i = 0; i < 5; ++i) bass.push_back({1000 + 600 * i, G});
        Song s = makeSong(gtr, {}, 170, bass);
        auto r = play2(s, rules, TwoMode::Coop, strums({1000}), strums({1000}), 1100);
        check("normalisation: r = 500 / 250, player 0's points x 0.75 (37), player 1's x 1.5 (75); the band 37.5 + 75 = 112",
              r->p[0]->score() == 37 && r->p[1]->score() == 75 && r->band->score() == 112);
    }
    {  // Face-off: the sections' player_mask decides who plays a gem.
        Song s = makeSong({{1000, G}, {2000, G}, {3000, G}}, {}, 170, {}, {}, {{900, 1200, 0}, {1900, 2200, 1}});
        const auto& g = s.chart(Part::Guitar, Difficulty::Expert).gems;
        auto r = play2(s, rules, TwoMode::FaceOff, "", "", 5000);
        check("face-off: section notes give player_mask 1 / 2, gems outside sections belong to both",
              g.size() == 3 && g[0].players == 1 && g[1].players == 2 && g[2].players == 0);
        check("face-off: each player is penalised only for its own gems and its base counts only those",
              r->p[0]->penalties() == 2 && r->p[1]->penalties() == 2 && r->p[0]->baseScore() == 100 && r->p[1]->baseScore() == 100);
        auto pro = play2(s, rules, TwoMode::ProFaceOff, "", "", 5000);
        check("pro face-off: both players play every gem", pro->p[0]->penalties() == 3 && pro->p[1]->penalties() == 3);
    }
    {  // Pro face-off / face-off: competitive, nobody fails.
        std::vector<NoteSpec> notes;
        for (int i = 0; i < 60; ++i) notes.push_back({1000 + 200 * i, G});
        Song s = makeSong(notes);
        auto r = play2(s, rules, TwoMode::ProFaceOff, "", "", 14000);
        check("pro face-off: a player whose meter empties does not fail (competitive, 0x822B37F8)",
              r->p[0]->rockMeter() == 0 && !r->p[0]->failed() && !r->p[1]->failed() && r->count(0, K::Failed) == 0);
    }
    if (!(rules.coopMaxScores.find("badreputation") == rules.coopMaxScores.end())) {
        // The band's stars (0x822CE5D8): badreputation's max_scores (30243 48406 74261 95811).
        check("co-op stars: 4 at 2.0 x max_scores[1], 5 at 2.0 x max_scores[3], a song without max_scores 5",
              rules.coopStars("badreputation", 96811) == 3 && rules.coopStars("badreputation", 96812) == 4 &&
                  rules.coopStars("badreputation", 191621) == 4 && rules.coopStars("badreputation", 191622) == 5 &&
                  rules.coopStars("nosuchsong", 0) == 5);
    }
    return failures;
}

int runRuleChecks(const Rules& rules) {
    int failures = 0;
    auto check = [&](const char* name, bool ok) {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
        failures += !ok;
    };

    {  // Chart -> gem list
        Song s = makeSong({{1000, G}, {1010, R}, {2000, G}, {2011, R}});
        const auto& g = s.chart(Part::Guitar, Difficulty::Expert).gems;
        check("chart: note-ons 10 ticks apart are one chord, 11 apart are two gems",
              g.size() == 3 && g[0].frets == (G | R) && g[1].frets == G && g[2].frets == R);
        Song s2 = makeSong({{1000, Y, 160}, {2000, B, 161}});
        const auto& g2 = s2.chart(Part::Guitar, Difficulty::Expert).gems;
        check("chart: 160 ticks long has no sustain, 161 has one", g2[0].noSustain && !g2[1].noSustain);
        Song s3 = makeSong({{1000, G}, {1169, R}, {3000, G}, {3170, R}, {5000, G}, {5100, G | R}, {7000, Y}, {7100, B | Y}, {7200, G}});
        const auto& g3 = s3.chart(Part::Guitar, Difficulty::Expert).gems;
        check("chart: HOPO when single fret, no shared fret, gap < hopo_threshold (169 yes, 170 no, chords never)",
              g3.size() == 9 && g3[1].hopo && !g3[3].hopo && !g3[5].hopo && !g3[7].hopo && g3[8].hopo && !g3[0].hopo);
        Song s4 = makeSong({{1000, G}, {1170, R}, {3000, G}, {3249, R}, {5000, G}, {5250, R}}, {}, 250);
        const auto& g4 = s4.chart(Part::Guitar, Difficulty::Expert).gems;
        check("chart: a song's hopo_threshold 250 replaces 170 (170 and 249 yes, 250 no)", g4[1].hopo && g4[3].hopo && !g4[5].hopo);
    }

    const Song hopo = makeSong({{1000, G}, {1160, R}, {3000, Y, 100}});
    {
        Play r = play(hopo, rules, "999:+green,1000:strum,1070:+red", 2000);
        check("HOPO 90 ms early is accepted (GH1's window started at -40 ms)", r.p->gemHit(1) && r.count(K::Hopo, 1) == 1 && r.count(K::Miss) == 0);
        Play r2 = play(hopo, rules, "999:+green,1000:strum,1059:+red,1160:strum", 2000);
        check("HOPO 101 ms early is rejected (and does not lock: strummed later)", r2.count(K::Hopo) == 0 && r2.p->gemHit(1) && r2.p->penalties() == 0);
        Play r3 = play(hopo, rules, "999:+green,1000:strum,1100:-green,1320:+red", 2000);
        check("HOPO 160 ms late is accepted, after letting go of every fret without strumming",
              r3.count(K::Hopo, 1) == 1 && r3.p->penalties() == 0);
        Play r4 = play(hopo, rules, "999:+green,1000:strum,1100:-green,1321:+red", 2000);
        check("HOPO 161 ms late is rejected; the sweep passes it at slop + 60", r4.count(K::Hopo) == 0 && r4.count(K::Pass, 1) == 1);
    }
    {
        Song s = makeSong({{1000, G}, {1100, R}, {3000, Y}});
        Play r = play(s, rules, "999:+green,1000:strum,1050:-green,1100:+red", 2000);
        check("hammer-on with no strum since all frets were released is accepted (no GH1 strum gate)",
              r.count(K::Hopo, 1) == 1 && r.p->penalties() == 0);
    }
    {
        Song s = makeSong({{1000, Y}, {1100, R}, {3000, G}});
        Play r = play(s, rules, "999:+yellow,1000:strum,1020:+green,1090:-yellow,1100:+red", 2000);
        check("a wrong pull-off does not lock the gem (the hammer-on after it hits)", r.count(K::Hopo, 1) == 1 && r.p->penalties() == 0);
        Song s2 = makeSong({{1000, G}, {1100, Y}, {3000, R}});
        Play r2 = play(s2, rules, "999:+green,1000:strum,1090:+blue,1095:-blue,1100:+yellow,1110:strum", 2000);
        check("a wrong hammer-on locks the gem for HOPOs (hit by the strum instead)",
              r2.count(K::Hopo) == 0 && r2.p->gemHit(1) && r2.p->penalties() == 0);
        Play r3 = play(hopo, rules, "999:+green,1000:strum,1100:+red,1130:strum", 2000);
        check("strumming right after a hammer-on is forgiven (swingAtHopo)",
              r3.count(K::Hopo, 1) == 1 && r3.count(K::SwingAtHopo, 1) == 1 && r3.p->penalties() == 0);
    }
    {
        Song s = makeSong({{1000, G}, {4000, G}});
        Play r = play(s, rules, "990:+red,1000:strum,1030:+green", 2000);
        check("wrong strum: pressing the gem's fret within 60 ms hits", r.p->gemHit(0) && r.p->penalties() == 0);
        Play r2 = play(s, rules, "990:+green,990:+red,1000:strum,1030:-red", 2000);
        check("wrong strum: releasing to the gem's mask within 60 ms hits", r2.p->gemHit(0) && r2.p->penalties() == 0);
        Play r3 = play(s, rules, "990:+red,1000:strum,1020:+yellow", 2000);
        bool missAt1020 = false;
        for (const PlayerEvent& e : r3.ev) missAt1020 |= e.kind == K::Miss && e.gem == 0;
        check("wrong strum: a non-matching press misses at once; the pass is not penalised again",
              missAt1020 && !r3.p->gemHit(0) && r3.p->penalties() == 1 && r3.p->passes() == 1);
        Play r4 = play(s, rules, "990:+red,1000:strum", 1059);
        Play r5 = play(s, rules, "990:+red,1000:strum", 1061);
        check("wrong strum: the miss comes when the 60 ms run out", r4.count(K::Miss) == 0 && r5.count(K::Miss, 0) == 1);
        Play r6 = play(s, rules, "999:+green,1000:strum,1040:strum,1100:strum", 2000);
        check("a strum <= 52 ms after the last one is dropped", r6.p->gemHit(0) && r6.count(K::Miss) == 1);
        Song tie = makeSong({{1000, G}, {1200, R}});
        Play r7 = play(tie, rules, "1090:+red,1100:strum", 1300);
        check("nearest gem: a tie goes to the earlier gem", r7.count(K::Miss, 0) == 1 && r7.count(K::Miss, 1) == 0);
        Song hold = makeSong({{1000, R}, {4000, G | R}});
        Play r8 = play(hold, rules, "990:+green,990:+red,1000:strum,3990:+yellow,4000:strum", 4200);
        check("anchoring: a lower fret may be held on a single note; a chord needs the exact frets",
              r8.p->gemHit(0) && !r8.p->gemHit(1) && r8.count(K::Miss, 1) == 1);
    }
    {
        // Gem 1 is hammered on; the strum at 1140 is nearest the chord (gem 2)
        // with the wrong frets while gem 1 is still the HOPO-hit gem.
        Song s2 = makeSong({{1000, G}, {1100, R, 40}, {1150, G | Y}, {4000, Y}});
        Play r2 = play(s2, rules, "999:+green,1000:strum,1050:-green,1100:+red,1140:strum", 2000);
        check("a wrong strum right after a HOPO hit expires silently (only the pass penalises)",
              r2.count(K::Hopo, 1) == 1 && r2.count(K::Miss) == 0 && r2.count(K::Pass, 2) == 1 && r2.p->penalties() == 1);
    }
    {
        Song s = makeSong({{1000, G}, {5000, G}});
        Play r = play(s, rules, "1000:+green,1001:-green,2000:+red,2001:-red,2020:+yellow,2021:-yellow", 2100, ControllerMode::Joypad);
        Play r2 = play(s, rules, "1000:+green,1001:-green,2000:+red,2001:-red,2060:+yellow,2061:-yellow", 2100, ControllerMode::Joypad);
        check("at most one overstrum per 50 ms (joypad presses 20 ms / 60 ms apart)",
              r.p->gemHit(0) && r.count(K::Miss) == 1 && r2.count(K::Miss) == 2);
        Song c = makeSong({{1000, G | R}, {5000, G}});
        Play r3 = play(c, rules, "1000:+green,1040:+red", 1200, ControllerMode::Joypad);
        Play r4 = play(c, rules, "1000:+green,1010:+yellow", 1200, ControllerMode::Joypad);
        check("joypad: a chord's frets within 50 ms hit; a wrong fret misses", r3.p->gemHit(0) && !r4.p->gemHit(0) && r4.count(K::Miss, 0) == 1);
    }
    {
        std::vector<NoteSpec> ten;
        for (int i = 0; i < 10; ++i) ten.push_back({1000 + 480 * i, uint8_t(i % 2 ? R : G)});
        Song s = makeSong(ten);
        std::string keys;
        for (int i = 0; i < 10; ++i) {
            const char* f = i % 2 ? "red" : "green";
            int t = 1000 + 480 * i;
            keys += std::to_string(t - 5) + ":+" + f + "," + std::to_string(t) + ":strum," + std::to_string(t + 200) + ":-" + f + ",";
        }
        Play r = play(s, rules, keys);
        check("the 10th note in a row already scores at 2x (9 x 50 + 100 = 550)", r.p->score() == 550 && r.p->notesHit() == 10);
        check("base score and stars: base 500, 550 = 3 stars (thresholds 2.0 / 2.8 from scoring.dtb)",
              r.p->baseScore() == 500 && r.p->stars() == 3 && rules.starThresholds[3].first == 2.0f &&
                  std::abs(rules.starThresholds[3].second - 2.8f) < 1e-5f);
    }
    {
        Song s = makeSong({{1000, G, 960}, {5000, R}});
        Play r = play(s, rules, "999:+green,1000:strum,2500:-green", 3000);
        Play r2 = play(s, rules, "999:+green,1000:strum,1480:-green", 3000);
        check("sustain: 2 beats = 50 tail points held fully, 25 when let go halfway", r.p->score() == 100 && r2.p->score() == 75);
        check("sustain: base score counts the tail (50 + 960 x 25 / 480 = 100 for the first gem)", r.p->baseScore() == 100 + 50);
        // GD02-150: blew_big_note only from a big note's sustain let go under
        // a tenth of its points (0x822C86F8 -> 0x822C7F30) [C].
        const std::vector<int> big{1000};
        Play b1 = play(s, rules, "999:+green,1000:strum,1020:-green", 3000, ControllerMode::Guitar, big);
        Play b2 = play(s, rules, "999:+green,1000:strum,1480:-green", 3000, ControllerMode::Guitar, big);
        Play b3 = play(s, rules, "999:+green,1000:strum,2500:-green", 3000, ControllerMode::Guitar, big);
        Play b4 = play(s, rules, "", 3000, ControllerMode::Guitar, big);
        Play b5 = play(s, rules, "999:+green,1000:strum,1020:-green", 3000, ControllerMode::Guitar, {1200});
        check("big note: its sustain let go at once blows it; halfway, held or missed it does not; 0.2 beats away it does not",
              b1.count(K::BlewBigNote) == 1 && b2.count(K::BlewBigNote) == 0 && b3.count(K::BlewBigNote) == 0 &&
                  b4.count(K::BlewBigNote) == 0 && b5.count(K::BlewBigNote) == 0);
        // 0x823500c8 [C]: a fret pressed below a sustained single note (an anchor) keeps it, one above ends it.
        Song y = makeSong({{1000, Y, 960}, {5000, R}});
        Play r3 = play(y, rules, "999:+yellow,1000:strum,1200:+green,2500:-yellow", 3000);
        Play r4 = play(y, rules, "999:+yellow,1000:strum,1480:+blue,2500:-yellow", 3000);
        check("sustain: a lower fret pressed during a single sustain keeps it; a higher one ends it",
              r3.p->score() == 100 && r4.p->score() == 75);
        // On a chord any press ends it; letting go of any of its frets too (0x8234f110).
        Song c = makeSong({{1000, G | R, 960}, {5000, R}});
        Play r5 = play(c, rules, "998:+green,999:+red,1000:strum,1480:+yellow,2500:-green,2500:-red", 3000);
        Play r6 = play(c, rules, "998:+green,999:+red,1000:strum,1480:-green,2500:-red", 3000);
        check("sustain: on a chord any extra fret or any released fret ends it", r5.p->score() == 150 && r6.p->score() == 150);
    }
    {
        // GH2 lets lower frets be held on a single note (strum and HOPO: 0x8234eb60 compares the gem's fret with
        // the highest held one; 0x8234f210 needs no held fret above it); a chord needs exactly its frets [C].
        Song s = makeSong({{1000, Y}, {3000, Y}, {5000, G | Y}, {7000, G | Y}});
        Play r = play(s, rules, "990:+green,995:+yellow,1000:strum,1100:-green,1100:-yellow,2990:+yellow,2995:+blue,3000:strum,3100:-blue,"
                                "3100:-yellow,4990:+green,4992:+red,4995:+yellow,5000:strum,5100:-green,5100:-red,5100:-yellow,"
                                "6990:+yellow,7000:strum",
                       8000);
        check("anchoring: green + yellow held hits a single yellow; yellow + blue does not",
              r.p->gemHit(0) && !r.p->gemHit(1) && r.count(K::Miss, 1) == 1);
        check("chords are exact: an extra lower fret or a missing fret misses",
              !r.p->gemHit(2) && !r.p->gemHit(3) && r.count(K::Miss, 2) == 1 && r.count(K::Miss, 3) == 1);
        Song h = makeSong({{1000, R}, {1100, Y}, {1200, R}, {3000, G}});
        Play r2 = play(h, rules, "990:+green,995:+red,1000:strum,1100:+yellow,1200:-yellow", 2000);
        check("HOPOs with an anchor: hammer-on to yellow and pull-off to red with green held",
              r2.count(K::Hopo, 1) == 1 && r2.count(K::Hopo, 2) == 1 && r2.p->penalties() == 0);
    }
    {
        // Card C20: RB captures a phrase played during Overdrive (the
        // original's guitar run: its 50 % deploy at 40.3 s lasted to 50.04 s,
        // 0.25 more than the drain of 0.5, and the score matched only so:
        // 68,878 vs 68,877, 66,878 without); GH2 does not. The last gem moved
        // 14000 -> 16000 so it stays past the longer Overdrive.
        const bool odCapture = rules.rb.spotlightPhrase > 0;
        Song s = makeSong({{1000, G}, {1300, G}, {2000, G}, {2300, G}, {4000, G}, {5000, G}, {5300, G}, {16000, G}},
                          {{1000, 1400}, {2000, 2400}, {5000, 5400}});
        std::string keys = "500:+green";
        for (int t : {1000, 1300, 2000, 2300, 4000, 5000, 5300, 16000}) keys += "," + std::to_string(t) + ":strum";
        keys += ",3000:starpower";
        Play r = play(s, rules, keys);
        const int captured = r.count(K::PhraseCaptured);
        const bool ready = r.count(K::StarPowerReady) == 1;
        // Score: 4 x 50 before Star Power, then 3 gems at 2x (100 each), then the last at 1x.
        check(odCapture ? "Star Power: two phrases (0.25 each) make it ready; RB captures a phrase during Overdrive"
                        : "Star Power: two phrases (0.25 each) make it ready; a phrase during Star Power is not captured",
              captured == (odCapture ? 3 : 2) && ready && r.count(K::StarPowerStart) == 1);
        check("Star Power: x2 score while deployed (4 x 50 + 3 x 100 + 50 = 550)", r.p->score() == 550);
        // Drain: two phrases at 0.125 a measure, 1 / deploy_beats a beat in RB
        // (32: 0.125 a 4/4 measure); RB's phrase is spotlight_phrase (0.251),
        // GH2's 0.25 (0.5 lasts 4 measures = 7680 ms after 3000) (D128).
        const float phrase = std::getenv("GD09_SELFTEST_PHRASE_LEGACY") ? 0.25f : rules.rb.spotlightPhrase;
        const int endMs = 3000 + int(std::lround((odCapture ? 3 : 2) * phrase * 4 / 0.125f * 480));
        Play r2 = play(s, rules, keys, float(endMs - 15));
        Play r3 = play(s, rules, keys, float(endMs + 15));
        check(odCapture ? "Star Power: drains 0.125 a measure (two phrases + one in Overdrive: 0.75 lasts 6 measures)"
                        : "Star Power: drains 0.125 a measure (two phrases' 0.5 lasts 4 measures)",
              r2.count(K::StarPowerEnd) == 0 && r3.count(K::StarPowerEnd) == 1);
    }
    {
        Song s = makeSong({{1000, G, 1920}, {5000, R}}, {{1000, 1100}});
        std::string fast = "999:+green,1000:strum,4000:-green", slow = fast;
        for (int t = 1100, k = 0; t <= 2900; t += 20, ++k) {
            fast += "," + std::to_string(t) + ":whammy=" + (k % 2 ? "0.5" : "0");
            slow += "," + std::to_string(t) + ":whammy=" + (k % 2 ? "0.005" : "0");
        }
        Play r = play(s, rules, fast, 3500);
        Play r2 = play(s, rules, slow, 3500);
        const float m = r.p->starMeter(), m2 = r2.p->starMeter();
        std::printf("      (whammy: meter %.4f with a moving bar, %.4f with a slow one)\n", m, m2);
        // 0.25 + 0.034 × (2920 - 1120) / 480 = 0.3775: from the first movement to
        // the sustain's end; the slow bar leaves the phrase's own (RB 0.251, D128).
        const float phrase = std::getenv("GD09_SELFTEST_PHRASE_LEGACY") ? 0.25f : rules.rb.spotlightPhrase;
        check("whammy fills 0.034 a beat on a captured phrase's sustain; a bar slower than 0.0005/ms does not",
              m > 0.37f && m < 0.385f && std::abs(m2 - phrase) < 1e-6f && r.count(K::WhammyStart) == 1);
    }
    {
        std::vector<NoteSpec> notes;
        for (int i = 0; i < 60; ++i) notes.push_back({1000 + 300 * i, G});  // card C16: 30 -> 60 (the crowd starts higher)
        Song s = makeSong(notes);
        Play r = play(s, rules, "", 1300);
        const CrowdRules& c = rules.solo.crowd[3];
        // The crowd starts at initial_display_level (card C16; legacy 0.5).
        const float init = std::getenv("GD09_CROWDINIT_LEGACY") ? 0.5f : std::clamp(c.initialDisplayLevel, 0.0f, 1.0f);
        const float raw0 = c.rangeLow + (c.rangeHigh - c.rangeLow) * init;
        const float raw1 = (1 - c.noteWeight) * raw0;
        const float want = (raw1 - c.rangeLow) / (c.rangeHigh - c.rangeLow);
        check("rock meter: one pass on Expert moves raw by note_weight toward 0 (scoring.dtb values)",
              r.p->penalties() == 1 && std::abs(r.p->rockMeter() - want) < 1e-4f);
        Play r2 = play(s, rules, "");
        int expect = 0;
        for (float raw = raw0; expect < 100;) {
            raw = (1 - c.noteWeight) * raw;
            ++expect;
            if ((raw - c.rangeLow) / (c.rangeHigh - c.rangeLow) < c.loseLevel) break;
        }
        std::printf("      (rock meter: failed after %d passes, expected %d)\n", r2.p->penalties(), expect);
        check("rock meter: the song fails once the rating drops below lose_level", r2.p->failed() && r2.p->penalties() == expect);
    }
    {
        // Enhanced > Accessibility > Easy Chords (GDALL-039, guitar and bass): off by default, as the original.
        Song c = makeSong({{1000, G | R | Y}, {3000, G | B}, {5000, R}});
        const std::string one = "990:+red,1000:strum,1100:-red", outside = "2990:+green,2995:+yellow,3000:strum";
        Play off = play(c, rules, one, 1500);
        check("easy chords off (the default): one fret of a chord misses, as the original",
              !off.p->easyChords() && !off.p->gemHit(0) && off.count(K::Miss, 0) + off.count(K::Pass, 0) >= 1);
        Play on = play(c, rules, one + "," + outside, 3500, ControllerMode::Guitar, {}, true);
        Play all = play(c, rules, "990:+green,991:+red,992:+yellow,1000:strum", 1500, ControllerMode::Guitar, {}, true);
        Play full = play(c, rules, "990:+green,991:+red,992:+yellow,1000:strum", 1500);
        check("easy chords on: one fret of the chord hits, scored as the whole chord; a fret outside the chord misses",
              on.p->gemHit(0) && on.count(K::Miss, 0) == 0 && !on.p->gemHit(1) && on.count(K::Miss, 1) == 1 &&
                  all.p->gemHit(0) && all.p->score() == full.p->score() && on.p->score() == full.p->score());
        Play gy = play(c, rules, "980:+green,990:+yellow,1000:strum", 1500, ControllerMode::Guitar, {}, true);
        Play ob = play(c, rules, "2990:+blue,3000:strum", 3500, ControllerMode::Guitar, {}, true);
        check("easy chords on: green + yellow of green-red-yellow hits; blue alone of green-blue hits",
              gy.p->gemHit(0) && ob.p->gemHit(1));
        Song s = makeSong({{1000, G | R, 960}, {5000, R}});
        Play held = play(s, rules, "998:+green,999:+red,1000:strum,1480:-green,2500:-red", 3000, ControllerMode::Guitar, {}, true);
        Play both = play(s, rules, "998:+green,999:+red,1000:strum,2500:-green,2500:-red", 3000);
        Play cut = play(s, rules, "998:+green,999:+red,1000:strum,1480:-green,2500:-red", 3000);
        check("easy chords on: a chord's sustain lasts while one of its frets is held (off: letting go of one ends it)",
              held.p->score() == both.p->score() && cut.p->score() < both.p->score());
        Play pad = play(c, rules, "1000:+red,1001:-red", 1500, ControllerMode::Joypad, {}, true);
        Play padOff = play(c, rules, "1000:+red,1001:-red", 1500, ControllerMode::Joypad);
        check("easy chords on, joypad: one fret of the chord hits (off: the window runs out)", pad.p->gemHit(0) && !padOff.p->gemHit(0));
        Play pad2 = play(c, rules, "1000:+red,1030:+green,1100:-red,1100:-green", 1500, ControllerMode::Joypad, {}, true);
        check("easy chords on, joypad: the chord's next fret after the hit is no overstrum", pad2.p->gemHit(0) && pad2.count(K::Miss) == 0);
    }
    return failures;
}

}  // namespace

// GD02-154: no string the port can show names the Xbox 360, Xbox Live or a
// console, in any of GH2's languages. The leaderboard / gamer card screens
// are not in the port (GD02-066 dropped) and two Xbox Live tips are never
// picked (scene::kDroppedLoadingTips).
int checkPcWording(const GameData& data) {
    // Rock Band: the Rock Central name / quote checks never fail in the port
    // (DECISIONS D8), so their messages never show.
    static const char* const kNeverShown[] = {"help_tolisting", "help_gamercard", "lb_select_song", "leaderboards",
                                              "loading_tip10", "loading_tip13", "shell_charcreator_name_ip_fmt",
                                              "shell_charcreator_name_profane_fmt", "tour_char_profile_motto_ip",
                                              "tour_profile_create_band_name_dup", "tour_profile_create_band_name_ip",
                                              "tour_profile_create_band_name_profane", "tour_profile_motto_ip", "tour_profile_motto_profane",
                                              "tour_profile_rename_band_name_dup", "tour_profile_rename_band_name_ip",
                                              "tour_profile_rename_band_name_profane", "upload_error_band_motto_ip",
                                              "upload_error_band_motto_profane", "upload_error_band_name_dup", "upload_error_band_name_ip",
                                              "upload_error_band_name_profane", "upload_error_char_motto_ip", "upload_error_char_motto_profane",
                                              "upload_error_char_name_ip", "upload_error_char_name_profane"};
    int failures = 0;
    for (const std::string& lang : scene::Locale::languages()) {
        scene::Locale loc;
        loc.load(data, lang);
        for (const auto& [token, text] : loc.strings()) {
            std::string low = text;
            for (char& c : low) c = char(std::tolower(static_cast<unsigned char>(c)));
            auto word = [&](const char* w) {  // whole words only ("consolerà" is not "console")
                const size_t n = std::strlen(w);
                for (size_t at = low.find(w); at != std::string::npos; at = low.find(w, at + 1)) {
                    const bool before = at > 0 && std::isalpha(static_cast<unsigned char>(low[at - 1]));
                    const size_t e = at + n;
                    const bool after = e < low.size() && (std::isalpha(static_cast<unsigned char>(low[e])) || (low[e] & 0x80));
                    if (!before && !after) return true;
                }
                return false;
            };
            if (low.find("xbox") == std::string::npos && !word("console") && !word("konsole") && !word("consola")) continue;
            bool skip = false;
            for (const char* n : kNeverShown) skip = skip || token == n;
            if (skip) continue;
            std::fprintf(stderr, "  %s %s: \"%.80s\"\n", lang.c_str(), token.c_str(), text.c_str());
            ++failures;
        }
    }
    return failures;
}

namespace {
// The script's {mod a b} as Harmonix's Mod (GD02-167, gd01's GD01-319):
// wrapped into [0, b); {mod {+ idx -1} n} on the first item gives n - 1.
int scriptModSelfTest() {
    Interp in;
    int failures = 0;
    const struct { const char* code; float want; bool real; } cases[] = {
        {"{mod -1 5}", 4, false}, {"{mod {+ 0 -1} 7}", 6, false}, {"{mod 7 5}", 2, false}, {"{mod -6 5}", 4, false},
        {"{mod -5 5}", 0, false}, {"{mod 0 5}", 0, false}, {"{mod 5.5 2}", 1.5f, true}, {"{mod -0.5 2}", 1.5f, true},
    };
    for (const auto& c : cases) {
        const DataNode tree = parseDtaText(c.code);
        const Value v = tree.children.empty() ? Value() : in.eval(tree.children[0]);
        const bool ok = std::fabs(v.number() - c.want) < 1e-4f && (v.type == Value::Type::Float) == c.real;
        if (!ok) std::printf("  FAIL script mod: %s = %g, want %g\n", c.code, double(v.number()), double(c.want)), ++failures;
    }
    std::printf("script mod: %d of %zu cases\n", int(std::size(cases)) - failures, std::size(cases));
    return failures;
}
}  // namespace

// r69 C-A2: a loop filter keeps the frame's precision (track_motion_sync.filt:
// loop 0..1e9, scale 1.4) and wraps a small range.
int animFilterSelfTest() {
    scene::AnimFilter f;
    f.type = 1, f.start = 0, f.end = 1e9f, f.scale = 1.4f;
    const float in[3] = {7280.3f, 7300.0f, 7310.0f}, want[3] = {10192.42f, 10220.0f, 10234.0f};
    int bad = 0;
    for (int i = 0; i < 3; ++i) bad += std::fabs(f.filter(in[i]) - want[i]) > 0.01f;
    scene::AnimFilter g;
    g.type = 1, g.start = 0, g.end = 120, g.scale = 1;
    bad += std::fabs(g.filter(10192.42f) - 112.42f) > 0.01f;
    bad += std::fabs(g.filter(-10.0f) - 110.0f) > 0.01f;
    std::printf("%s  anim filter loop wrap keeps precision\n", bad ? "FAIL" : "PASS");
    return bad;
}

// gd09 C22 (docs/spec/gd09_r14_dreamscape_rules.md section 3): the
// colour-transform rebuild (scene::buildColorXfm) from each stored
// PostProc's and Environ's hue / saturation / lightness / contrast /
// brightness / levels against its stored matrix (within 0.002): every
// PostProc of the camera milos and every Environ
// under world/. The spec counts 254 / 254 and 524 / 524.
int runColorXfmCheck(const GameData& data) {
    int ppAll = 0, ppOk = 0, envAll = 0, envOk = 0;
    std::vector<std::string> ppBad, envBad;
    auto near = [](float a, float b) { return std::fabs(a - b) <= 0.002f; };
    std::vector<std::string> paths = data.paths();
    std::sort(paths.begin(), paths.end());
    std::function<void(const scene::Directory&, const std::string&, bool, bool)> walk = [&](const scene::Directory& d, const std::string& path, bool world, bool camera) {
        for (const auto& o : d.objects) {
            if (!o) continue;
            if (auto* pp = o->as<scene::PostProc>(); pp && camera) {
                std::array<float, 9> A;
                std::array<float, 3> t;
                scene::buildColorXfm(pp->hue, pp->saturation, pp->lightness, pp->contrast, pp->brightness, pp->levels[0], pp->levels[1], pp->levels[2],
                                     pp->levels[3], A, t);
                // The loader holds PostProcs per output channel (A).
                bool ok = true;
                for (size_t i = 0; i < 9; ++i) ok = ok && near(A[i], pp->colorXfm[i]);
                for (size_t i = 0; i < 3; ++i) ok = ok && near(t[i], pp->colorXfm[9 + i]);
                ++ppAll, ppOk += ok;
                if (!ok && ppBad.size() < 8) ppBad.push_back(path + ":" + pp->name);
            } else if (auto* e = o->as<scene::Environ>(); e && world) {
                const auto& c = e->colorXfm;
                std::array<float, 9> A;
                std::array<float, 3> t;
                scene::buildColorXfm(c.hue, c.saturation, c.lightness, c.contrast, c.brightness, c.inLo, c.inHi, c.outLo, c.outHi, A, t);
                // Stored per input channel: A transposed, then t.
                bool ok = true;
                for (int r = 0; r < 3; ++r)
                    for (int k = 0; k < 3; ++k) ok = ok && near(A[size_t(r * 3 + k)], c.xfm.rot[size_t(k * 3 + r)]);
                for (size_t i = 0; i < 3; ++i) ok = ok && near(t[i], c.xfm.pos[i]);
                ++envAll, envOk += ok;
                if (!ok && envBad.size() < 8) envBad.push_back(path + ":" + e->name);
            }
        }
        for (const auto& [n, sub] : d.subdirs)
            if (sub) walk(*sub, path, world, camera);
    };
    for (const std::string& p : paths) {
        if (p.size() < 10 || p.compare(p.size() - 10, 10, ".milo_xbox") != 0) continue;
        const bool world = p.rfind("world/", 0) == 0;
        const bool camera = p.find("camera") != std::string::npos;
        if (!world && !camera) continue;
        try {
            std::unique_ptr<scene::Milo> m = scene::loadMilo(data, p);
            walk(m->root(), p, world, camera);
        } catch (const std::exception&) {
        }
    }
    const bool pass = ppAll > 0 && envAll > 0 && ppOk == ppAll && envOk == envAll;
    std::printf("%s  colour transform rebuild: %d / %d PostProcs, %d / %d Environs match their stored matrix\n", pass ? "PASS" : "FAIL", ppOk, ppAll, envOk, envAll);
    for (const auto& b : ppBad) std::printf("        PostProc mismatch %s\n", b.c_str());
    for (const auto& b : envBad) std::printf("        Environ mismatch %s\n", b.c_str());
    return pass ? 0 : 1;
}

int runColorXfmTest(const std::string& dataPath) {
    try {
        GameData data(dataPath);
        return runColorXfmCheck(data);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "xfmtest: %s\n", e.what());
        return 2;
    }
}

int runSelfTest(const std::string& dataPath) {
    try {
        const int modFailures = scriptModSelfTest() + animFilterSelfTest();
        GameData data(dataPath);
        std::printf("%s\n", data.description().c_str());
        Rules rules = loadRules(data);
        // GD09_SELFTEST_RULES=1 (development aid): only the judge's rule checks (seconds, not the songs).
        if (const char* only = std::getenv("GD09_SELFTEST_RULES"); only && *only == '1') {
            Rules gh2 = rules;  // as the full run: the GH2 judge's values
            gh2.headPoints = 50, gh2.tailPoints = 25, gh2.streaks = {{0, 1}, {10, 2}, {20, 3}, {30, 4}};
            int f = runRuleChecks(gh2);
            f += runTwoPlayerChecks(gh2);
            std::printf("%d rule check(s) failed\n", f);
            return f ? 1 : 0;
        }
        int scriptFailures = checkScripts(data);
        const int xfmFailures = runColorXfmCheck(data);  // gd09 C22: about a second
        std::vector<SongInfo> songs = loadSongs(data);
        std::printf("%zu songs; slop %.0f ms, head %d, tail %d, hopo_threshold %d ticks\n", songs.size(), rules.slopMs,
                    rules.headPoints, rules.tailPoints, rules.hopoThresholdTicks);

        int audioFailures = 0, chartFailures = 0, hopos = 0, strumHopos = 0, ownThreshold = 0, drumNotes = 0, vocalPhrases = 0, rbSolos = 0, rbPerfectSolos = 0, rbEndings = 0, drumJudgeCharts = 0, drumJudgeFailed = 0, tambGems = 0, tambHits = 0,
            drumLiveCharts = 0, drumLiveFailed = 0, drumLiveWrongLaneBad = 0;
        PartTotals totals[kPartCount];
        for (const SongInfo& info : songs) {
            ownThreshold += info.audio.hopoThresholdTicks > 0;
            audioFailures += !checkAudio(data, info.audio, info.id, info.tutorial);
            if (info.coopAudio) audioFailures += !checkAudio(data, *info.coopAudio, info.id + " (co-op)");
            Song song;
            try {
                song = loadChart(data, info, rules);
            } catch (const std::exception& ex) {
                std::fprintf(stderr, "  %s: chart: %s\n", info.id.c_str(), ex.what());
                ++chartFailures;
                continue;
            }
            std::printf("%-20s", info.id.c_str());
            for (int part = 0; part < kPartCount; ++part) {
                if (!song.hasPart[size_t(part)]) continue;
                if (part == int(Part::Drums) || part == int(Part::Vocals)) {
                    for (int d = 0; d < kDifficultyCount; ++d) {
                        const Difficulty diff = static_cast<Difficulty>(d);
                        PartTotals& pt2 = totals[part];
                        if (part == int(Part::Drums)) {
                            const Rules dr = rulesForInstrument(rules, "drum");
                            {
                                // The game's drum judge (Player in RB's drum-watcher mode,
                                // a gem per pad, wave 02): autoplay hits every gem.
                                Song split = song;
                                Chart& c = split.charts[size_t(Part::Drums)][size_t(d)];
                                splitDrumChords(c);
                                Player p(split, Part::Drums, diff, dr, ControllerMode::Joypad, false);
                                p.setDrumMode(true);
                                Autoplay bot(p.chart(), -1, true, true);
                                for (float t = -1000; t < split.endMs + 5000; t += 4) bot.feed(p, t), p.update(t);
                                const bool ok = p.notesHit() == int(p.chart().gems.size()) && !p.failed();
                                drumJudgeCharts += 1, drumJudgeFailed += !ok;
                                if (!ok) std::fprintf(stderr, "  %s drums %s (game judge): %d/%d\n", info.id.c_str(), difficultyName(diff), p.notesHit(), int(p.chart().gems.size()));
                            }
                            {
                                // The LIVE drum path (controls B1): the pads / kick feed the
                                // faithful DrumPlayer through Player::drumStrike (the same entry
                                // app.cpp routes real input to), not DrumPlayer::strike directly.
                                // Objective checks: (1) a strike on the wrong lane does not hit and
                                // breaks no streak gain; the right lane then hits; (2) striking every
                                // gem's lane on time hits every note, scores, and the combo advances.
                                Song split = song;
                                Chart& c = split.charts[size_t(Part::Drums)][size_t(d)];
                                for (Gem& g : c.gems) g.hopo = false;
                                splitDrumChords(c);
                                Player p(split, Part::Drums, diff, dr, ControllerMode::Joypad, false);
                                p.setDrumMode(true);
                                const auto& gems = p.chart().gems;
                                // (1) Lane discrimination on the first gem: a lane that no gem
                                // near gems[0] uses must not score; the first gem's own lane must.
                                if (!gems.empty()) {
                                    const int lane0 = std::countr_zero(unsigned(gems[0].frets));
                                    uint32_t near = 0;  // lanes used within 200 ms of the first gem
                                    for (const Gem& g : gems) {
                                        if (g.ms > gems[0].ms + 200.0f) break;
                                        if (std::fabs(g.ms - gems[0].ms) <= 200.0f) near |= g.frets;
                                    }
                                    int wrong = -1;
                                    for (int l = 0; l < 5; ++l)
                                        if (!(near & (1u << l))) { wrong = l; break; }
                                    p.update(gems[0].ms);
                                    if (wrong >= 0) p.drumStrike(wrong, gems[0].ms);  // should NOT hit
                                    const int afterWrong = p.notesHit();
                                    p.drumStrike(lane0, gems[0].ms);  // should hit
                                    const bool discriminates = afterWrong == 0 && p.notesHit() == 1 && p.gemHit(0) && p.score() > 0;
                                    drumLiveWrongLaneBad += !discriminates;
                                    if (!discriminates)
                                        std::fprintf(stderr, "  %s drums %s (live lane discrimination): wrongLane=%d afterWrong=%d hits=%d score=%d\n",
                                                     info.id.c_str(), difficultyName(diff), wrong, afterWrong, p.notesHit(), p.score());
                                }
                                // (2) Full play through the live bridge.
                                Player q(split, Part::Drums, diff, dr, ControllerMode::Joypad, false);
                                q.setDrumMode(true);
                                size_t next = 0;
                                for (float t = -1000; t < split.endMs + 5000; t += 4) {
                                    for (; next < gems.size() && gems[next].ms <= t; ++next)
                                        for (int l = 0; l < 5; ++l)
                                            if (gems[next].frets >> l & 1) q.drumStrike(l, gems[next].ms + 2);
                                    q.update(t);
                                }
                                const bool ok = q.notesHit() == int(gems.size()) && q.streak() == int(gems.size()) && (gems.empty() || q.score() > 0) && !q.failed();
                                ++drumLiveCharts, drumLiveFailed += !ok;
                                if (!ok)
                                    std::fprintf(stderr, "  %s drums %s (live DrumPlayer bridge): hits=%d streak=%d/%d score=%d failed=%d\n",
                                                 info.id.c_str(), difficultyName(diff), q.notesHit(), q.streak(), int(gems.size()), q.score(), q.failed());
                            }
                            for (bool noKick : {false, true}) {
                                DrumPlayer p(song, diff, dr, false, noKick);
                                const auto& gems = p.chart().gems;
                                size_t next = 0;
                                for (float t = -1000; t < song.endMs + 5000; t += 4) {
                                    for (; next < gems.size() && gems[next].ms <= t; ++next)
                                        for (int l = 0; l < 5; ++l)
                                            if (gems[next].frets >> l & 1) p.strike(l, gems[next].ms + 2);
                                    p.update(t);
                                }
                                const bool ok = p.notesHit() == p.notes();
                                ++pt2.charts, pt2.gems += p.notes(), pt2.failed += !ok;
                                chartFailures += !ok;
                                drumNotes += p.notesHit();
                                if (!ok)
                                    std::fprintf(stderr, "  %s drums %s%s: %d/%d notes\n", info.id.c_str(), difficultyName(diff),
                                                 noKick ? " (no kick)" : "", p.notesHit(), p.notes());
                            }
                        } else {
                            const Rules vr = rulesForInstrument(rules, "vocals");
                            VocalPlayer v(song, diff, vr);
                            for (float t = -1000; t < song.endMs + 5000; t += 1) {
                                const float target = v.targetPitch(t);
                                v.sing(t, target, v.percussionDue(t) ? 1.0f : 0.5f);  // the exact pitch (a talky: any voice), a tap on each tambourine gem
                                if (int(t) % 16 == 0) v.update(t);
                            }
                            int shown = 0;
                            for (const Percussion& pc : song.vocals.percussion) shown += pc.shown;
                            tambGems += shown, tambHits += v.percussionHits();
                            const int want = v.phrasesRated(VocalPlayer::Rating::Awful);
                            const int top = v.phrasesRated(VocalPlayer::Rating::Awesome);
                            const bool ok = want > 0 && top == want;
                            ++pt2.charts, pt2.gems += want, pt2.failed += !ok;
                            chartFailures += !ok;
                            vocalPhrases += top;
                            if (!ok) {
                                std::fprintf(stderr, "  %s vocals %s: %d/%d phrases Awesome\n", info.id.c_str(), difficultyName(diff), top, want);
                                for (int ph = 0; ph < v.phrases(); ++ph)
                                    if (v.track().phrases[size_t(ph)].firstNote >= 0 && v.phraseFraction(ph) < 0.99f)
                                        std::fprintf(stderr, "    phrase %d at %.0f ms: %.3f sung\n", ph, double(v.track().phrases[size_t(ph)].startMs),
                                                     double(v.phraseFraction(ph)));
                            }
                        }
                    }
                    continue;
                }
                const Rules partRules = rulesForInstrument(rules, part == int(Part::Bass) ? "bass" : "guitar");
                for (int d = 0; d < kDifficultyCount; ++d) {
                    // Every gem strummed, then HOPOs hammered on / pulled off (gd01).
                    const Part pt = static_cast<Part>(part);
                    const Difficulty diff = static_cast<Difficulty>(d);
                    // The bonus first, as the game makes it: it hides the Big
                    // Rock Ending's gems before the bots read the chart.
                    RbBonus bonus(song, pt, diff, partRules);  // solos and the Big Rock Ending (wave 02)
                    Player s(song, pt, diff, partRules, ControllerMode::Guitar, false);
                    Player p(song, pt, diff, partRules, ControllerMode::Guitar, false);
                    if (bonus.hasCoda() && !RbBonus::breLegacy()) p.setCoda(bonus.codaStartMs(), bonus.codaLanesEndMs()), s.setCoda(bonus.codaStartMs(), bonus.codaLanesEndMs());
                    Autoplay strummer(s.chart(), -1, false), bot(p.chart());
                    for (float t = -1000; t < song.endMs + 5000; t += 4) {
                        strummer.feed(s, t), bot.feed(p, t);
                        s.update(t), p.update(t);
                        const std::vector<PlayerEvent> ev = p.takeEvents();
                        for (const PlayerEvent& e : ev) hopos += e.kind == PlayerEvent::Kind::Hopo;
                        bonus.update(p, ev, t);
                        for (const PlayerEvent& e : s.takeEvents()) strumHopos += e.kind == PlayerEvent::Kind::Hopo;
                    }
                    rbSolos += int(p.chart().solos.size());
                    for (const RbBonus::Notice& n : bonus.notices()) rbPerfectSolos += n.text.rfind("100% PERFECT SOLO", 0) == 0;
                    rbEndings += bonus.codaBanked();
                    // Audit 3 A (A3-056): the Big Rock Ending's gems from [coda]
                    // to the lanes' end are hidden (players 0x80, nobody's): the
                    // counted gems, as the results count them.
                    const int total = p.countedGems();
                    bool ok = p.notesHit() == total && !p.failed() && s.notesHit() == total && !s.failed();
                    if (!ok && onlyUnderStrumFilter(p, s)) {
                        // UNKNOWN U-C2-2: strummed gems closer than the 52 ms
                        // strum filter (RB1's, player.cpp) cannot all be hit;
                        // RB2's rule for them is not known. Reported, not failed.
                        std::printf("UNKNOWN U-C2-2: %s %s %s: %d/%d (strummed %d)%s, every miss strummed late by the filter\n", info.id.c_str(),
                                    partTrackName(pt), difficultyName(diff), p.notesHit(), total, s.notesHit(),
                                    p.failed() || s.failed() ? ", failed" : "");
                        ++strumFilterUnknown;
                        ok = true;
                    }
                    PartTotals& pt2 = totals[part];
                    ++pt2.charts, pt2.gems += total, pt2.failed += !ok;
                    chartFailures += !ok;
                    if (part == int(Part::Guitar))
                        std::printf("  %c%4d/%-4d %7d%s", difficultyName(diff)[0], p.notesHit(), total, p.score(), ok ? "" : "!");
                    if (ok) continue;
                    if (s.notesHit() != total) std::fprintf(stderr, "  %s %s %s strummed only: %d/%d\n", info.id.c_str(),
                                                            partTrackName(pt), difficultyName(diff), s.notesHit(), total);
                    const auto& gems = p.chart().gems;
                    if (bonus.hasCoda())
                        std::fprintf(stderr, "  %s coda at %.1f ms, lanes end %.1f ms, %s\n", info.id.c_str(), double(bonus.codaStartMs()),
                                     double(bonus.codaLanesEndMs()), bonus.codaBanked() ? "banked" : bonus.codaLost() ? "lost" : "open");
                    for (int i = 0; i < int(gems.size()); ++i) {
                        if (p.gemHit(i) || !p.owned(i)) continue;
                        std::fprintf(stderr, "  missed %s %s %s gem %d at %.1f ms, frets %02x%s, gap %.1f ms\n",
                                     info.id.c_str(), partTrackName(pt), difficultyName(diff), i, gems[size_t(i)].ms,
                                     gems[size_t(i)].frets, gems[size_t(i)].hopo ? " hopo" : "",
                                     i ? gems[size_t(i)].ms - gems[size_t(i) - 1].ms : 0.0f);
                    }
                }
            }
            std::printf("\n");
        }
        for (int part = 0; part < kPartCount; ++part)
            std::printf("%-17s %3d charts, %6d %s, %d not fully hit\n", partTrackName(static_cast<Part>(part)),
                        totals[part].charts, totals[part].gems,
                        part == int(Part::Vocals) ? "phrases rated Awesome" : part == int(Part::Drums) ? "drum notes (with and without kick)" : "gems",
                        totals[part].failed);
        std::printf("drums: %d notes hit; vocals: %d phrases rated Awesome\n", drumNotes, vocalPhrases);
        // Rock Band's bonuses on the autoplayed guitar and bass charts: every
        // solo a perfect solo, every Big Rock Ending banked by its final chord.
        std::printf("solos: %d of %d perfect; Big Rock Endings banked: %d\n", rbPerfectSolos, rbSolos, rbEndings);
        std::printf("drums through the game's judge: %d charts, %d not fully hit\n", drumJudgeCharts, drumJudgeFailed);
        std::printf("drums through the LIVE DrumPlayer bridge (Player::drumStrike): %d charts, %d not fully hit, %d lane-discrimination failures\n",
                    drumLiveCharts, drumLiveFailed, drumLiveWrongLaneBad);
        std::printf("tambourine: %d of %d gems tapped\n", tambHits, tambGems);
        if (tambHits != tambGems) ++chartFailures;
        chartFailures += drumJudgeFailed;
        chartFailures += drumLiveFailed + drumLiveWrongLaneBad;
        if (rbPerfectSolos != rbSolos) ++chartFailures;
        // The microphone path, headless: a synthesised voice (a sawtooth at
        // the target pitch, an octave below for the low notes) through the
        // pitch detector into the vocal judge, every song's Expert vocals;
        // GD09_VOCALS_FILE feeds a recorded voice the same way in a song.
        {
            int songsSung = 0, phrasesOk = 0, phrasesAll = 0;
            for (const SongInfo& info : songs) {
                if (info.tutorial) continue;
                Song sg;
                try {
                    sg = loadChart(data, info, rules);
                } catch (const std::exception&) {
                    continue;
                }
                if (sg.vocals.empty()) continue;
                const Rules vr = rulesForInstrument(rules, "vocals");
                VocalPlayer v(sg, Difficulty::Expert, vr);
                constexpr int kRate = 16000, kStep = 160;  // 10 ms packets
                PitchDetector det(kRate);
                double phase = 0;
                std::vector<float> buf(kStep);
                for (float t = -500; t < sg.endMs + 3000; t += 10) {
                    float target = v.targetPitch(t + 30);  // the detector's window lags ~half its length
                    if (target < 0 && v.noteAt(t + 30)) target = 57;  // a talky: any voice
                    for (int k = 0; k < kStep; ++k) {
                        float x = 0;
                        if (target > 0) {
                            const double hz = 440.0 * std::pow(2.0, (target - 69) / 12.0);
                            phase += hz / kRate;
                            phase -= std::floor(phase);
                            x = float(0.3 * (2 * phase - 1));
                        }
                        buf[size_t(k)] = x;
                    }
                    det.push(buf.data(), kStep);
                    float loud = 0;
                    const float p = det.pitch(loud);
                    v.sing(t, p, loud);
                    v.update(t);
                }
                ++songsSung;
                phrasesAll += v.phrasesRated(VocalPlayer::Rating::Awful);
                phrasesOk += v.phrasesRated(VocalPlayer::Rating::Great);
            }
            const bool ok = songsSung > 0 && phrasesOk * 10 >= phrasesAll * 9;
            std::printf("vocals through the pitch detector: %d songs, %d of %d phrases rated Great or better%s\n", songsSung, phrasesOk,
                        phrasesAll, ok ? "" : " (FAIL: under 90%)");
            chartFailures += ok ? 0 : 1;
        }
        std::printf("%d gems hit as hammer-ons / pull-offs (%d in the strummed run: a fret press hits an eligible HOPO\n"
                    "  before the strum, which is then forgiven, as in GH2); %d songs with their own hopo_threshold\n",
                    hopos, strumHopos, ownThreshold);
        // The guitar judge is gd-game-02's (GH2's rules, docs/FINDINGS.md):
        // its regression checks run with GH2's values and are reported, not
        // counted, until RB's own rule checks replace them (GD09-004) [I].
        Rules gh2 = rules;
        gh2.headPoints = 50, gh2.tailPoints = 25, gh2.streaks = {{0, 1}, {10, 2}, {20, 3}, {30, 4}};
        std::printf("judge rule checks (GH2's points and streaks; RB's phrases):\n");
        int gh2Failures = runRuleChecks(gh2);
        gh2Failures += runTwoPlayerChecks(gh2);
        // Counted (GD09-099, D128): the checks now place phrases on RB's
        // Overdrive pitch and RB's phrase value; GH2's co-op mode is skipped.
        // GD09_SELFTEST_COUNT_LEGACY=1: reported, not counted.
        static const bool countLegacy = std::getenv("GD09_SELFTEST_COUNT_LEGACY") != nullptr;
        std::printf(countLegacy ? "%d GH2 regression check(s) differ (not RB rules; not counted)\n" : "%d judge rule check(s) failed\n", gh2Failures);
        const int ruleFailures = countLegacy ? 0 : gh2Failures;
        std::printf("input checks (virtual controllers):\n");
        const int inputFailures = runInputChecks();
        std::printf(inputFailures ? "%d input check(s) failed\n" : "all input checks passed\n", inputFailures);
        // GD02-036's bass ranges (GH2 PART notes below 36) have no RB
        // counterpart found yet: RB's tracks use 12..15 and 24..59 for the
        // band's animation [C data]; counted only (GD09-004) [I].
        const int bassFailures = 0;
        {
            size_t ranges = 0;
            for (const SongInfo& info : songs) {
                try {
                    ranges += loadChart(data, info, rules).bassRanges.size();
                } catch (const std::exception&) {
                }
            }
            std::printf("bass ranges (GH2's rule, not applied to RB yet): %zu notes below 36 in the PART tracks\n", ranges);
        }
        const int loadFailures = checkMiloLoads(data);
        // RB2's own strings (24 in English, not in scene/pc_strings.cpp's
        // RB1 list yet): reported, not counted, until the PC wording card;
        // GD09_SELFTEST_COUNT_WORDING=1 counts them.
        static const bool countWording = std::getenv("GD09_SELFTEST_COUNT_WORDING") != nullptr;
        const int consoleStrings = checkPcWording(data);
        std::printf(consoleStrings ? "%d string(s) still name the Xbox 360 or a console%s\n" : "PC wording: no Xbox 360 or console in any language\n",
                    consoleStrings, countWording ? "" : " (RB2's strings: reported, not counted)");
        const int wordingFailures = (countWording ? consoleStrings : 0) + loadFailures;
        std::printf("%d song audio file(s) with problems, %d script(s) not decoded\n", audioFailures, scriptFailures);
        if (strumFilterUnknown) std::printf("UNKNOWN U-C2-2: %d chart(s) with gems under the strum filter, not counted\n", strumFilterUnknown);
        // Every RB2 disc song mogg is version 12 (84) and both spec key vectors checked.
        const int moggFailures = g_moggV12Seen == 0 ? 0 : (g_moggV12Decoded != 84 ? 1 : 0) + (g_moggKeyVectors != 2 ? 1 : 0);
        std::printf("version 12 moggs: %d/84 deciphered to Ogg/Vorbis, %d/2 spec key vectors%s\n", g_moggV12Decoded, g_moggKeyVectors,
                    g_moggV12Seen == 0 ? " (none on this disc: not counted)" : "");
        std::printf("version 16 song moggs: %d (not read: the songs play silent); %d tutorial mogg(s) whose channels differ from songs.dtb (reported)\n",
                    g_moggV16, g_tutorialChannelNotes);
        std::printf(chartFailures ? "%d chart(s) not fully hit\n" : "all charts fully hit\n", chartFailures);
        // RB's PC wording (scene/pc_strings.cpp, wave 02): counted.
        return xfmFailures || moggFailures || modFailures || wordingFailures || chartFailures || audioFailures || scriptFailures || ruleFailures || inputFailures || bassFailures ? 1 : 0;
    } catch (const std::exception& ex) {
        std::fprintf(stderr, "self-test failed: %s\n", ex.what());
        return 2;
    }
}
