// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// Builds The Jam!'s Chart (game/chart.h) from a disc's data:
//   - the guitar part from a gd-engine-core reader's NeutralChart (HOPOs,
//     sustains and Star Power already resolved by that game's rules);
//   - bass and drums from the song's Harmonix MIDI, with the same rules the
//     readers use for their guitar (chords within 10 ticks, no sustain at or
//     under 160 ticks, GH2 / Rock Band HOPO: a single-lane note whose lane is
//     not in the previous note, strictly less than the song's threshold after
//     it; neither game has forced HOPO markers).
// Used by SongLibrary::chart() (songs/library.cpp).
#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include "game/chart.h"
#include "game/midi.h"

namespace gd00 {

// Which Harmonix MIDI layout a song uses.
enum class MidiFlavor : uint8_t {
    GuitarHero,  // GH1 / GH2 / Rocks the 80s: Star Power on base + 7 of each difficulty
    RockBand,    // Rock Band 1: Overdrive 116, solos 103, drum fills 120..124 (every difficulty)
};

// A note as the MIDI wrote it, before seconds (ticks; HOPO already marked).
struct RawGem {
    int tick = 0, endTick = 0;
    uint8_t lanes = 0;
    bool hopo = false;
};

// The gems of one difficulty of a 5-lane PART track (base 60 + 12 * d, lanes
// base + 0..4), grouped and ordered exactly as the readers do. Drums: no HOPOs.
std::vector<RawGem> rawGems(const midi::Track& track, Difficulty d, int hopoTicks, bool drums);

// One whole MIDI part (every difficulty) into `out`. `codaTick`: Rock Band's
// [coda] (the Big Rock Ending, whose 120..124 lanes are not drum fills).
void buildMidiPart(const midi::Track& track, const midi::TempoMap& tempo, MidiFlavor flavor, bool drums, int hopoTicks,
                   std::array<Track, kDifficulties>& out, int codaTick = std::numeric_limits<int>::max());

// The EVENTS track's [coda] tick, or INT_MAX.
int codaTick(const midi::File& f);

// The HOPO threshold (ticks) that explains a reader's guitar HOPO flags (the
// song's songs.dtb hopo_threshold is not exposed by the readers): 170 (the
// default) when it fits, else 250 (the games' per-song override), else the
// smallest that fits. `gaps` holds (tick gap, hopo flag) of every note that
// could be a HOPO (single lane, not in the previous note).
int inferHopoThreshold(const std::vector<std::pair<int, bool>>& gaps, int* lo = nullptr, int* hi = nullptr);

// Chart::length: the last note's end over every part.
double chartLength(const Chart& c);

// A self-check of a built chart: the reader's guitar vs. our own MIDI parse
// of PART GUITAR (GD00_CHART_DUMP).
struct ChartCheck {
    bool midi = false;      // the song has a MIDI with a guitar part to compare
    int hopoThreshold = 0;  // ticks used for bass (inferred from the reader's guitar)
    int hopoLo = 0, hopoHi = 0;  // the range of thresholds that explain the reader's flags
    int compared = 0;       // notes compared (every difficulty)
    int countMismatch = 0;  // difficulties whose note counts differ
    int laneMismatch = 0, hopoMismatch = 0;
    double maxDiffMs = 0;   // the largest |reader time - our time|
};

// The guitar part from a reader's NeutralChart (any of gh1/gh1enc/gh2/gh3/rb1):
// ms -> s, no-sustain gems get length 0, phrases = first gem .. last gem end
// (phrases without gems are dropped), beats copied.
template <class NeutralChart>
void guitarFromNeutral(const NeutralChart& nc, Chart& out) {
    for (size_t d = 0; d < kDifficulties && d < nc.difficulties.size(); ++d) {
        const auto& nd = nc.difficulties[d];
        Track& t = out.tracks[size_t(Part::Guitar)][d];
        t = {};
        t.notes.reserve(nd.gems.size());
        for (const auto& g : nd.gems) {
            Note n;
            n.time = double(g.ms) / 1000.0;
            n.length = g.noSustain ? 0.0 : double(g.durationMs) / 1000.0;
            n.lanes = uint8_t(g.frets & 0x1F);
            n.hopo = g.hopo;
            t.notes.push_back(n);
        }
        for (const auto& p : nd.phrases) {
            if (p.firstGem < 0 || p.lastGem < p.firstGem || size_t(p.lastGem) >= t.notes.size()) continue;
            const int idx = int(t.phrases.size());
            double end = 0;
            for (int i = p.firstGem; i <= p.lastGem; ++i) {
                Note& n = t.notes[size_t(i)];
                if (n.phrase < 0) n.phrase = idx;
                end = std::max(end, n.time + n.length);
            }
            t.phrases.push_back({t.notes[size_t(p.firstGem)].time, end});
        }
    }
    out.beats.clear();
    out.beats.reserve(nc.beats.size());
    for (const auto& b : nc.beats) out.beats.push_back({double(b.ms) / 1000.0, b.measure});
}

// The (gap, hopo) pairs of a reader's guitar (every difficulty), for inferHopoThreshold.
template <class NeutralChart>
std::vector<std::pair<int, bool>> hopoGaps(const NeutralChart& nc) {
    std::vector<std::pair<int, bool>> v;
    for (const auto& nd : nc.difficulties)
        for (size_t i = 1; i < nd.gems.size(); ++i) {
            const auto &a = nd.gems[i - 1], &b = nd.gems[i];
            if ((a.frets & b.frets) == 0 && (b.frets & (b.frets - 1)) == 0) v.emplace_back(b.tick - a.tick, b.hopo);
        }
    return v;
}

// Compares a reader's guitar with our own parse of the MIDI's PART GUITAR.
template <class NeutralChart>
void checkGuitar(const NeutralChart& nc, const midi::File& f, const midi::TempoMap& tempo, int hopoTicks, ChartCheck& c) {
    const midi::Track* t = f.track("PART GUITAR");
    if (!t) t = f.track("T1 GEMS");  // Guitar Hero 1
    if (!t) return;
    c.midi = true;
    for (size_t d = 0; d < kDifficulties && d < nc.difficulties.size(); ++d) {
        const auto& gems = nc.difficulties[d].gems;
        const std::vector<RawGem> mine = rawGems(*t, Difficulty(d), hopoTicks, false);
        if (mine.size() != gems.size()) ++c.countMismatch;
        for (size_t i = 0; i < mine.size() && i < gems.size(); ++i) {
            const double ms = tempo.seconds(mine[i].tick) * 1000.0;
            const double diff = ms > gems[i].ms ? ms - gems[i].ms : gems[i].ms - ms;
            c.maxDiffMs = std::max(c.maxDiffMs, diff);
            c.laneMismatch += mine[i].lanes != gems[i].frets;
            c.hopoMismatch += mine[i].hopo != gems[i].hopo;
            ++c.compared;
        }
    }
}

}  // namespace gd00
