// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// The Jam!'s playable chart: one song's guitar, bass and drum parts at every
// difficulty, in seconds, whatever disc it came from. Built by
// SongLibrary::chart() (songs/library.cpp + game/chart.cpp) from the disc's
// own chart: the readers' guitar part and the song's Harmonix MIDI for bass
// and drums. Read by the gameplay rules (game/rules.*) and the highway.
//
// Engines (the owner's mix): guitar and bass play by Guitar Hero III's rules,
// drums (and later vocals) by Rock Band 1's. The chart is engine-neutral: it
// only says what is written.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace gd00 {

enum class Part : uint8_t { Guitar, Bass, Drums, Count };
enum class Difficulty : uint8_t { Easy, Medium, Hard, Expert, Count };

constexpr size_t kParts = size_t(Part::Count);
constexpr size_t kDifficulties = size_t(Difficulty::Count);

const char* partName(Part p);              // "GUITAR", "BASS", "DRUMS"
const char* difficultyName(Difficulty d);  // "EASY" .. "EXPERT"

// Lane bits. Guitar / bass: bit 0 green .. bit 4 orange.
// Drums (Rock Band 1 lanes): bit 0 kick, bit 1 red, bit 2 yellow, bit 3 blue,
// bit 4 green (Rock Band's 4 pads + the kick; no cymbals in Rock Band 1).
constexpr uint8_t kKick = 1u << 0;

struct Note {
    double time = 0;     // seconds from the song's start (audio time 0)
    double length = 0;   // sustain seconds, 0 for none (drums: always 0)
    uint8_t lanes = 0;   // see "Lane bits"; more than one bit = a chord
    bool hopo = false;   // guitar / bass: a hammer-on / pull-off (already resolved)
    int phrase = -1;     // index into Track::phrases (Star Power / Overdrive), -1 none
};

// A Star Power (Guitar Hero) / Overdrive (Rock Band) phrase, or a drum fill,
// or a solo: a time span.
struct Span {
    double start = 0, end = 0;
};

struct Track {
    std::vector<Note> notes;    // sorted by time; one entry per strum / hit moment
    std::vector<Span> phrases;  // Star Power / Overdrive phrases
    std::vector<Span> fills;    // drums: Overdrive activation fills (Rock Band), else empty
    std::vector<Span> solos;    // optional
    bool empty() const { return notes.empty(); }
};

struct Beat {
    double time = 0;
    bool bar = false;  // a down-beat
};

struct Chart {
    std::array<std::array<Track, kDifficulties>, kParts> tracks;
    std::vector<Beat> beats;  // the highway's beat lines
    double length = 0;        // seconds (the last note's end, or the audio's)
    std::string source;       // e.g. "Rock Band MIDI", for logs

    Track& track(Part p, Difficulty d) { return tracks[size_t(p)][size_t(d)]; }
    const Track& track(Part p, Difficulty d) const { return tracks[size_t(p)][size_t(d)]; }
    bool has(Part p) const {
        for (const Track& t : tracks[size_t(p)])
            if (!t.empty()) return true;
        return false;
    }
};

}  // namespace gd00
