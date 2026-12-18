// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "songs/song_stats.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <map>
#include <vector>

#include "app/registry.h"
#include "songs/library.h"

namespace gd00 {

TrackStats trackStats(const Track& t, bool drums) {
    TrackStats s;
    s.notes = int(t.notes.size());
    s.phrases = int(t.phrases.size());
    s.solos = int(t.solos.size());
    for (const Note& n : t.notes) {
        const int g = __builtin_popcount(n.lanes);
        s.gems += g;
        const int pads = drums ? __builtin_popcount(unsigned(n.lanes & ~kKick)) : g;
        if (pads > 1) ++s.chords;
        if (n.length > 0) ++s.sustains;
        if (n.hopo) ++s.hopos;
    }
    if (s.notes > 1) {
        const double span = t.notes.back().time - t.notes.front().time;
        if (span > 0.5) s.nps = double(s.notes) / span;
        // the busiest two seconds
        size_t a = 0;
        int best = 0;
        for (size_t b = 0; b < t.notes.size(); ++b) {
            while (t.notes[b].time - t.notes[a].time > 2.0) ++a;
            best = std::max(best, int(b - a + 1));
        }
        s.peakNps = best / 2.0;
    }
    return s;
}

double chartBpm(const Chart& c) {
    std::vector<double> d;
    for (size_t i = 1; i < c.beats.size(); ++i) {
        const double dt = c.beats[i].time - c.beats[i - 1].time;
        if (dt > 0.1 && dt < 3) d.push_back(dt);
    }
    if (d.empty()) return 0;
    std::nth_element(d.begin(), d.begin() + long(d.size() / 2), d.end());
    return 60.0 / d[d.size() / 2];
}

SongStats songStats(const Chart& c) {
    SongStats s;
    s.length = c.length;
    s.bpm = chartBpm(c);
    for (const Beat& b : c.beats) s.bars += b.bar ? 1 : 0;
    for (size_t p = 0; p < kParts; ++p)
        for (size_t d = 0; d < kDifficulties; ++d) s.part[p][d] = trackStats(c.tracks[p][d], Part(p) == Part::Drums);
    return s;
}

// ------------------------------------------------------------ the cache

namespace {
struct Cache {
    std::mutex m;
    std::map<std::string, SongStats> ok;
    std::map<std::string, bool> failed;
};
Cache& cache() {
    static Cache c;
    return c;
}
}  // namespace

bool songStatsCached(const std::string& key, SongStats& out, bool* failed) {
    Cache& c = cache();
    std::lock_guard<std::mutex> lk(c.m);
    if (failed) *failed = c.failed.count(key) > 0;
    auto it = c.ok.find(key);
    if (it == c.ok.end()) return false;
    out = it->second;
    return true;
}

SongStatsLoader::SongStatsLoader() : th_([this] { run(); }) {}

SongStatsLoader::~SongStatsLoader() {
    {
        std::lock_guard<std::mutex> lk(m_);
        stop_ = true;
    }
    cv_.notify_all();
    if (th_.joinable()) th_.join();
}

void SongStatsLoader::request(const std::string& key) {
    {
        Cache& c = cache();
        std::lock_guard<std::mutex> lk(c.m);
        if (c.ok.count(key) || c.failed.count(key)) return;
    }
    std::lock_guard<std::mutex> lk(m_);
    if (want_ == key) return;
    want_ = key;
    cv_.notify_all();
}

void SongStatsLoader::run() {
    for (;;) {
        std::string key;
        {
            std::unique_lock<std::mutex> lk(m_);
            cv_.wait(lk, [this] { return stop_ || !want_.empty(); });
            if (stop_) return;
            key = std::move(want_);
            want_.clear();
        }
        {
            Cache& c = cache();
            std::lock_guard<std::mutex> lk(c.m);
            if (c.ok.count(key) || c.failed.count(key)) continue;
        }
        Chart chart;
        std::string err;
        const bool ok = SongLibrary::get().chart(key, chart, &err);
        Cache& c = cache();
        std::lock_guard<std::mutex> lk(c.m);
        if (ok) c.ok[key] = songStats(chart);
        else c.failed[key] = true;
    }
}

namespace {
SelfTest tStats("song stats: notes, chords, density, tempo", [] {
    Chart c;
    Track& t = c.track(Part::Guitar, Difficulty::Expert);
    for (int i = 0; i < 11; ++i) {
        Note n;
        n.time = i * 0.5, n.lanes = i % 2 ? 0x3 : 0x1, n.length = i == 0 ? 1.0 : 0, n.hopo = i == 3;
        t.notes.push_back(n);
    }
    t.phrases.push_back({0, 1});
    Track& d = c.track(Part::Drums, Difficulty::Expert);
    d.notes.push_back({0, 0, uint8_t(kKick | 0x2), false, -1});  // kick + red: not a chord
    d.notes.push_back({1, 0, 0x6, false, -1});                    // red + yellow: a chord
    for (int i = 0; i < 9; ++i) c.beats.push_back({i * 0.5, i % 4 == 0});
    c.length = 5;
    const SongStats s = songStats(c);
    const TrackStats& g = s.at(Part::Guitar, Difficulty::Expert);
    const TrackStats& dr = s.at(Part::Drums, Difficulty::Expert);
    return g.notes == 11 && g.gems == 16 && g.chords == 5 && g.sustains == 1 && g.hopos == 1 && g.phrases == 1 &&
           g.nps > 2.19 && g.nps < 2.21 && g.peakNps == 2.5 && g.chordPct() == 45 && dr.chords == 1 && dr.gems == 4 &&
           s.bpm > 119.9 && s.bpm < 120.1 && s.bars == 3 && s.at(Part::Bass, Difficulty::Easy).empty() && s.length == 5;
});
}  // namespace

}  // namespace gd00
