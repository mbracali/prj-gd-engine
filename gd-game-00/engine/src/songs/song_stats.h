// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// A song's numbers, read from its playable chart (game/chart.h): how long it
// is, its tempo, and per part and difficulty how many notes, chords, Star
// Power phrases and how dense. The play setup's difficulty step and the song
// list's statistics panel show them.
//
// Reading a chart is slow (SongLibrary::chart), so the song list asks a
// SongStatsLoader: one worker reads the newest request, results are kept for
// the session (songStatsCached).
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>

#include "game/chart.h"

namespace gd00 {

struct TrackStats {
    int notes = 0;       // strums / hits (a chord counts once)
    int gems = 0;        // every gem (a chord's each)
    int chords = 0;      // notes with more than one gem (drums: kick excluded)
    int sustains = 0;    // notes held
    int hopos = 0;       // hammer-ons / pull-offs
    int phrases = 0;     // Star Power / Overdrive phrases
    int solos = 0;
    double nps = 0;      // notes per second, first to last note
    double peakNps = 0;  // the busiest two seconds
    bool empty() const { return notes == 0; }
    int chordPct() const { return notes > 0 ? (chords * 100 + notes / 2) / notes : 0; }
};

TrackStats trackStats(const Track& t, bool drums);

struct SongStats {
    double length = 0;  // seconds
    double bpm = 0;     // the song's main tempo (the median beat), 0 unknown
    int bars = 0;       // measures (the chart's down-beats)
    TrackStats part[kParts][kDifficulties];
    const TrackStats& at(Part p, Difficulty d) const { return part[size_t(p)][size_t(d)]; }
};

SongStats songStats(const Chart& c);
// The median beat's tempo (0 without beats).
double chartBpm(const Chart& c);

// The session's cache (thread-safe): true and `out` when read before.
bool songStatsCached(const std::string& key, SongStats& out, bool* failed = nullptr);

// Reads songs' stats on a worker, newest request first. One per screen.
class SongStatsLoader {
public:
    SongStatsLoader();
    ~SongStatsLoader();
    // Asks for a song (cheap; a song already cached or asked is ignored).
    void request(const std::string& key);

private:
    void run();
    std::mutex m_;
    std::condition_variable cv_;
    std::string want_;
    bool stop_ = false;
    std::thread th_;
};

}  // namespace gd00
