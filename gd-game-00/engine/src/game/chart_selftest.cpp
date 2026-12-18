// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Self-tests of the MIDI reader and the chart builders (synthetic MIDI), and
// the GD00_CHART_DUMP dev aid: with --selftest, GD00_CHART_DUMP=<song key> or
// "all" scans the player's discs and prints every chart's counts plus the
// reader-vs-MIDI guitar timing check.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "app/registry.h"
#include "game/chart.h"
#include "game/chart_build.h"
#include "game/midi.h"
#include "songs/library.h"

namespace gd00 {

namespace {

// ---- a tiny MIDI writer for the tests ----------------------------------------------
struct TrackW {
    struct Ev {
        uint32_t tick;
        std::vector<uint8_t> b;
    };
    std::vector<Ev> evs;
    TrackW& name(const std::string& n) {
        std::vector<uint8_t> b{0xFF, 0x03, uint8_t(n.size())};
        b.insert(b.end(), n.begin(), n.end());
        evs.push_back({0, b});
        return *this;
    }
    TrackW& tempo(uint32_t tick, uint32_t us) {
        evs.push_back({tick, {0xFF, 0x51, 3, uint8_t(us >> 16), uint8_t(us >> 8), uint8_t(us)}});
        return *this;
    }
    TrackW& text(uint32_t tick, const std::string& t) {
        std::vector<uint8_t> b{0xFF, 0x01, uint8_t(t.size())};
        b.insert(b.end(), t.begin(), t.end());
        evs.push_back({tick, b});
        return *this;
    }
    // A note on at `tick`, off at `tick + len` (the off as note-on velocity 0 when `zeroOff`).
    TrackW& note(uint32_t tick, uint32_t len, int pitch, bool zeroOff = false) {
        evs.push_back({tick, {0x90, uint8_t(pitch), 100}});
        evs.push_back({tick + len, {uint8_t(zeroOff ? 0x90 : 0x80), uint8_t(pitch), 0}});
        return *this;
    }
    std::vector<uint8_t> body() const {
        std::vector<Ev> s = evs;
        std::stable_sort(s.begin(), s.end(), [](const Ev& a, const Ev& b) { return a.tick < b.tick; });
        std::vector<uint8_t> out;
        uint32_t last = 0;
        for (const Ev& e : s) {
            uint32_t d = e.tick - last;
            last = e.tick;
            uint8_t tmp[5];
            int n = 0;
            tmp[n++] = uint8_t(d & 0x7F);
            while (d >>= 7) tmp[n++] = uint8_t(0x80 | (d & 0x7F));
            while (n) out.push_back(tmp[--n]);
            out.insert(out.end(), e.b.begin(), e.b.end());
        }
        out.insert(out.end(), {0x00, 0xFF, 0x2F, 0x00});
        return out;
    }
};

void be32(std::vector<uint8_t>& o, uint32_t v) {
    for (int s = 24; s >= 0; s -= 8) o.push_back(uint8_t(v >> s));
}

std::vector<uint8_t> fileOf(const std::vector<std::vector<uint8_t>>& bodies, uint16_t division = 480) {
    std::vector<uint8_t> o{'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 1, uint8_t(bodies.size() >> 8), uint8_t(bodies.size()),
                           uint8_t(division >> 8), uint8_t(division)};
    for (const auto& b : bodies) {
        o.insert(o.end(), {'M', 'T', 'r', 'k'});
        be32(o, uint32_t(b.size()));
        o.insert(o.end(), b.begin(), b.end());
    }
    return o;
}

bool near(double a, double b, double eps = 1e-9) { return std::fabs(a - b) <= eps; }

bool parseBytes(const std::vector<uint8_t>& b, midi::File& f) { return midi::parse(b.data(), b.size(), f); }

// ---- tests ---------------------------------------------------------------------------
SelfTest tTempo("chart: MIDI tempo changes -> seconds", [] {
    TrackW t0;
    t0.tempo(0, 500000).tempo(960, 250000).tempo(1920, 1000000);  // 120, 240, 60 BPM
    midi::File f;
    if (!parseBytes(fileOf({t0.body()}), f) || f.truncated) return false;
    midi::TempoMap m;
    m.build(f);
    return near(m.seconds(0), 0) && near(m.seconds(480), 0.5) && near(m.seconds(960), 1.0) && near(m.seconds(1440), 1.25) &&
           near(m.seconds(1920), 1.5) && near(m.seconds(2400), 2.5);
});

SelfTest tRunning("chart: MIDI running status, sysex and meta skipped", [] {
    std::vector<uint8_t> body{
        0x00, 0xFF, 0x03, 0x04, 'P', 'A', 'R', 'T',  // name
        0x00, 0xF0, 0x02, 0x01, 0xF7,                // sysex, skipped
        0x00, 0x90, 0x60, 0x64,                      // note on 96
        0x0A, 0x61, 0x64,                            // running status: note on 97 at 10
        0x78, 0x60, 0x00,                            // running: 96 off (velocity 0) at 130
        0x00, 0xC0, 0x05,                            // program change: one data byte
        0x00, 0x81, 0x61, 0x00,                      // note off 97, channel 1
        0x00, 0xFF, 0x2F, 0x00};
    midi::File f;
    if (!parseBytes(fileOf({body}), f) || f.tracks.size() != 1 || f.truncated) return false;
    const auto& e = f.tracks[0].events;
    int on = 0, off = 0;
    for (const auto& x : e) on += x.noteOn(), off += x.noteOff();
    return f.tracks[0].name == "PART" && on == 2 && off == 2 && e.size() == 6 && e[2].tick == 10 && e[2].d1 == 0x61 &&
           e[3].tick == 130 && e[3].noteOff();
});

// The full test song: tempo track, EVENTS with [coda], PART GUITAR, PART BASS, PART DRUMS.
std::vector<uint8_t> testSong() {
    TrackW t0, ev, gtr, bass, drums;
    t0.tempo(0, 500000);
    ev.name("EVENTS").text(0, "[music_start]").text(9600, "[coda]");
    gtr.name("PART GUITAR");
    // Expert (base 96): green+red chord at 0 / 5 ticks (one note), then
    // yellow at 160 (hopo: different lane, gap 160 < 170), blue at 330 (gap 170:
    // not hopo), blue at 400 (same lane: not), green at 480 (hopo; sustain 480 ticks).
    gtr.note(0, 120, 96).note(5, 120, 97).note(160, 60, 98).note(330, 60, 99).note(400, 60, 99).note(480, 480, 96, true);
    gtr.note(0, 100, 116 - 0).note(0, 1, 60);  // Overdrive over the first note; easy green at 0
    bass.name("PART BASS").note(0, 60, 96).note(100, 60, 97).note(200, 161, 98).note(1000, 160, 99);
    bass.note(90, 200, 116);  // Overdrive over the notes at 100 and 200
    drums.name("PART DRUMS");
    // Expert drums: kick + red at 0, yellow at 60 (no hopo on drums), green at 120.
    drums.note(0, 30, 96).note(0, 30, 97).note(60, 30, 98).note(120, 30, 100);
    drums.note(2000, 480, 120).note(2000, 480, 121).note(2000, 480, 122).note(2000, 480, 123).note(2000, 480, 124);
    drums.note(9600, 960, 120).note(9600, 960, 124);  // Big Rock Ending: not a fill
    drums.note(0, 130, 116).note(4000, 480, 103).note(4000, 10, 72);  // overdrive, solo, medium kick
    return fileOf({t0.body(), ev.body(), gtr.body(), bass.body(), drums.body()});
}

SelfTest tChords("chart: chords grouped, HOPO threshold, sustains", [] {
    midi::File f;
    if (!parseBytes(testSong(), f)) return false;
    midi::TempoMap m;
    m.build(f);
    std::array<Track, kDifficulties> g;
    buildMidiPart(*f.track("PART GUITAR"), m, MidiFlavor::RockBand, false, 170, g);
    const auto& n = g[size_t(Difficulty::Expert)].notes;
    if (n.size() != 5 || g[size_t(Difficulty::Easy)].notes.size() != 1) return false;
    return n[0].lanes == 0b11 && !n[0].hopo && near(n[0].length, 0) &&                   // chord
           n[1].lanes == 0b100 && n[1].hopo && near(n[1].time, 160.0 / 960.0) &&         // hopo
           n[2].lanes == 0b1000 && !n[2].hopo &&                                         // gap 170: not
           n[3].lanes == 0b1000 && !n[3].hopo &&                                         // same lane: not
           n[4].lanes == 0b1 && n[4].hopo && near(n[4].length, 0.5) &&                   // gap 80, new lane: hopo; sustain
           n[0].phrase == 0 && n[1].phrase == -1 && g[size_t(Difficulty::Expert)].phrases.size() == 1;
});

SelfTest tHopoForced("chart: HOPO from the song's threshold; inferred from the reader's flags", [] {
    midi::File f;
    if (!parseBytes(testSong(), f)) return false;
    const midi::Track* t = f.track("PART GUITAR");
    auto at250 = rawGems(*t, Difficulty::Expert, 250, false);  // a song with hopo_threshold 250
    bool ok = at250.size() == 5 && at250[1].hopo && at250[2].hopo && !at250[3].hopo;
    // 170 fits these flags; with a 200-tick hopo, 170 no longer fits -> the smallest that does.
    ok = ok && inferHopoThreshold({{160, true}, {170, false}, {480, false}}) == 170;
    ok = ok && inferHopoThreshold({{200, true}, {240, false}}) == 201;
    ok = ok && inferHopoThreshold({{240, true}, {480, false}}) == 250;
    ok = ok && inferHopoThreshold({}) == 170;
    ok = ok && inferHopoThreshold({{100, false}, {200, true}}) == 170;  // contradictory: the default
    return ok;
});

SelfTest tBass("chart: bass sustains and Overdrive phrase spans", [] {
    midi::File f;
    if (!parseBytes(testSong(), f)) return false;
    midi::TempoMap m;
    m.build(f);
    std::array<Track, kDifficulties> b;
    buildMidiPart(*f.track("PART BASS"), m, MidiFlavor::RockBand, false, 170, b);
    const Track& x = b[size_t(Difficulty::Expert)];
    if (x.notes.size() != 4 || x.phrases.size() != 1) return false;
    return x.notes[1].hopo && x.notes[2].hopo && !x.notes[3].hopo && near(x.notes[2].length, 161.0 / 960.0) &&
           near(x.notes[3].length, 0) && x.notes[0].phrase == -1 && x.notes[1].phrase == 0 && x.notes[2].phrase == 0 &&
           near(x.phrases[0].start, 100.0 / 960.0) && near(x.phrases[0].end, 361.0 / 960.0);
});

SelfTest tDrums("chart: drum lanes, kick, fills (not the Big Rock Ending), solos", [] {
    midi::File f;
    if (!parseBytes(testSong(), f)) return false;
    midi::TempoMap m;
    m.build(f);
    std::array<Track, kDifficulties> d;
    if (codaTick(f) != 9600) return false;
    buildMidiPart(*f.track("PART DRUMS"), m, MidiFlavor::RockBand, true, 170, d, codaTick(f));
    const Track& x = d[size_t(Difficulty::Expert)];
    if (x.notes.size() != 3) return false;
    bool ok = x.notes[0].lanes == (kKick | 0b10) && x.notes[1].lanes == 0b100 && !x.notes[1].hopo &&
              x.notes[2].lanes == 0b10000 && near(x.notes[0].length, 0);
    ok = ok && x.fills.size() == 1 && near(x.fills[0].start, 2000.0 / 960.0) && near(x.fills[0].end, 2480.0 / 960.0);
    ok = ok && x.solos.size() == 1 && x.phrases.size() == 1 && x.notes[0].phrase == 0 && x.notes[2].phrase == 0;
    const Track& med = d[size_t(Difficulty::Medium)];
    ok = ok && med.notes.size() == 1 && med.notes[0].lanes == kKick && med.fills.size() == 1;
    return ok;
});

SelfTest tGhStarPower("chart: Guitar Hero Star Power on base + 7", [] {
    TrackW t0, b;
    t0.tempo(0, 500000);
    b.name("PART RHYTHM").note(0, 60, 96).note(480, 60, 97).note(0, 100, 103).note(0, 60, 84).note(0, 100, 91);
    midi::File f;
    if (!parseBytes(fileOf({t0.body(), b.body()}), f)) return false;
    midi::TempoMap m;
    m.build(f);
    std::array<Track, kDifficulties> out;
    buildMidiPart(*f.track("PART RHYTHM"), m, MidiFlavor::GuitarHero, false, 170, out);
    const Track& x = out[size_t(Difficulty::Expert)];
    const Track& h = out[size_t(Difficulty::Hard)];
    return x.notes.size() == 2 && x.phrases.size() == 1 && x.notes[0].phrase == 0 && x.notes[1].phrase == -1 &&
           x.solos.empty() && h.notes.size() == 1 && h.phrases.size() == 1;
});

SelfTest tTruncated("chart: a truncated or garbled MIDI never crashes", [] {
    const std::vector<uint8_t> full = testSong();
    size_t ok = 0;
    for (size_t n = 0; n <= full.size(); ++n) {
        midi::File f;
        if (midi::parse(full.data(), n, f)) {
            midi::TempoMap m;
            m.build(f);
            for (const midi::Track& t : f.tracks) {
                std::array<Track, kDifficulties> out;
                buildMidiPart(t, m, MidiFlavor::RockBand, false, 170, out);
            }
            ok += f.truncated == (n < full.size());
        } else {
            ok += n < full.size();
        }
    }
    // Garbage after a valid header.
    std::vector<uint8_t> junk = fileOf({std::vector<uint8_t>{0x00, 0x60, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}});
    midi::File f;
    const bool junkOk = midi::parse(junk.data(), junk.size(), f) && f.truncated && f.tracks.size() == 1 &&
                        f.tracks[0].events.empty();
    return ok == full.size() + 1 && junkOk && !midi::parse(nullptr, 0, f);
});

SelfTest tNeutral("chart: reader guitar -> Chart (ms -> s, no-sustain, phrases)", [] {
    struct G {
        float ms;
        int tick;
        float durationMs;
        uint8_t frets;
        bool hopo, noSustain;
        int phrase;
    };
    struct P {
        int firstGem, lastGem;
    };
    struct D {
        std::vector<G> gems;
        std::vector<P> phrases;
    };
    struct B {
        float ms;
        bool measure;
    };
    struct NC {
        std::vector<D> difficulties;
        std::vector<B> beats;
    } nc;
    nc.difficulties.resize(4);
    nc.difficulties[3].gems = {{1000, 0, 500, 1, false, false, 0}, {1250, 0, 100, 2, true, true, 0}, {2000, 0, 0, 5, false, true, -1}};
    nc.difficulties[3].phrases = {{0, 1}, {-1, -1}};
    nc.beats = {{0, true}, {500, false}};
    Chart c;
    guitarFromNeutral(nc, c);
    const Track& x = c.track(Part::Guitar, Difficulty::Expert);
    return x.notes.size() == 3 && near(x.notes[0].time, 1.0) && near(x.notes[0].length, 0.5) && near(x.notes[1].length, 0) &&
           x.notes[1].hopo && x.notes[2].lanes == 5 && x.phrases.size() == 1 && near(x.phrases[0].start, 1.0) &&
           near(x.phrases[0].end, 1.5) && x.notes[1].phrase == 0 && x.notes[2].phrase == -1 && c.beats.size() == 2 &&
           c.beats[0].bar && near(c.beats[1].time, 0.5) && near(chartLength(c), 2.0);
});

// ---- GD00_CHART_DUMP -----------------------------------------------------------------
void dumpTrack(const Track& t, const char* part, const char* diff) {
    int chords = 0, hopos = 0, sustains = 0;
    for (const Note& n : t.notes) chords += (n.lanes & (n.lanes - 1)) != 0, hopos += n.hopo, sustains += n.length > 0;
    std::printf("    %-6s %-6s notes %4zu chords %4d hopos %4d sustains %4d phrases %2zu fills %2zu solos %2zu  %7.3f .. %7.3f s\n",
                part, diff, t.notes.size(), chords, hopos, sustains, t.phrases.size(), t.fills.size(), t.solos.size(),
                t.notes.empty() ? 0.0 : t.notes.front().time, t.notes.empty() ? 0.0 : t.notes.back().time);
}

SelfTest tDump("chart: GD00_CHART_DUMP (real discs; skipped when unset)", [] {
    const char* want = std::getenv("GD00_CHART_DUMP");
    if (!want || !*want) return true;
    SongLibrary& lib = SongLibrary::get();
    lib.start({}, "");
    const uint64_t t0 = SDL_GetTicks();
    while (lib.scanning() && SDL_GetTicks() - t0 < 600000) SDL_Delay(50);
    const std::string key = want;
    int songs = 0, failed = 0, bad = 0;
    double worst = 0;
    for (const SongInfo& s : lib.songs()) {
        if (key != "all" && s.key != key && s.gameId != key) continue;
        ++songs;
        Chart c;
        ChartCheck chk;
        std::string err;
        const uint64_t c0 = SDL_GetTicks();
        if (!lib.chart(s.key, c, &err, &chk)) {
            std::printf("  %s: CHART FAILED: %s\n", s.key.c_str(), err.c_str());
            ++failed;
            continue;
        }
        std::printf("  %s \"%s\" (%s) parts%s%s%s length %.1f s, %zu beats, %llu ms\n", s.key.c_str(), s.title.c_str(),
                    c.source.c_str(), s.parts & 1 ? " G" : "", s.parts & 2 ? " B" : "", s.parts & 4 ? " D" : "", c.length,
                    c.beats.size(), (unsigned long long)(SDL_GetTicks() - c0));
        if (key != "all")
            for (size_t p = 0; p < kParts; ++p)
                for (size_t d = 0; d < kDifficulties; ++d)
                    dumpTrack(c.tracks[p][d], partName(Part(p)), difficultyName(Difficulty(d)));
        else
            for (size_t p = 0; p < kParts; ++p) {
                const Track& x = c.tracks[p][size_t(Difficulty::Expert)];
                if (!x.empty()) dumpTrack(x, partName(Part(p)), "EXPERT");
            }
        if (key != "all") {  // the gameplay audio too
            auto st = lib.openStems(s.key);
            if (!st) {
                std::printf("    stems: not openable (no decoder for this disc's audio?)\n");
            } else {
                std::vector<float> buf(2 * 4800);
                st->setPartGain(Part::Guitar, 0.f);
                const int got = st->read(buf.data(), 4800);
                float peak = 0;
                for (float v : buf) peak = std::max(peak, std::fabs(v));
                std::printf("    stems: %d Hz, %.1f s, stems guitar %d bass %d drums %d, read %d frames (peak %.3f)\n",
                            st->sampleRate(), st->duration(), int(st->hasStem(Part::Guitar)), int(st->hasStem(Part::Bass)),
                            int(st->hasStem(Part::Drums)), got, peak);
            }
        }
        if (chk.midi)
            std::printf("    guitar reader vs MIDI: %d notes, max |dt| %.4f ms, count mismatches %d, lanes %d, hopos %d (threshold %d, fits %d..%d)\n",
                        chk.compared, chk.maxDiffMs, chk.countMismatch, chk.laneMismatch, chk.hopoMismatch, chk.hopoThreshold,
                        chk.hopoLo, chk.hopoHi);
        else
            std::printf("    guitar reader vs MIDI: no MIDI guitar part to compare\n");
        worst = std::max(worst, chk.maxDiffMs);
        bool mismatch = chk.maxDiffMs > 1.0 || chk.countMismatch || chk.laneMismatch;
        for (size_t p = 0; p < kParts; ++p) {
            const bool listed = (s.parts >> p) & 1, has = c.has(Part(p));
            if (listed != has) {
                std::printf("    PARTS MISMATCH: %s listed %d, chart has %d\n", partName(Part(p)), int(listed), int(has));
                mismatch |= listed && !has;  // advertising an empty part is the error
            }
        }
        bad += mismatch;
    }
    std::printf("  chart dump: %d song(s), %d failed, %d with problems, worst guitar timing %.4f ms\n", songs, failed, bad, worst);
    lib.stop();
    return songs > 0 && failed == 0 && bad == 0;
});

}  // namespace

}  // namespace gd00
