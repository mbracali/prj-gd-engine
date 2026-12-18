// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// The Jam!'s song library: every song of the player's own discs, read in
// place through gd-engine-core's readers (gh1, gh2, gh1enc, gh3, rb1), plus,
// later, gd-game-00/engine/songs/<song>/ folders. Nothing is copied.
//
// Discs come from (in order, duplicates dropped):
//   1. the launcher's extra discs (module mode, GdHost::extra_discs),
//   2. --disc <path> arguments,
//   3. the Universal Launcher's saved discs (its config.txt iso.<game id>=),
//   4. engine/songs/ folders (future).
//
// The scan runs on a worker thread; songs() grows as discs are read. Album
// covers: a disc's own art when it has one (Rock Band), else a typographic
// sleeve generated from the title and artist (no original art involved).
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "game/chart.h"

namespace gd00 {

struct ChartCheck;  // game/chart_build.h

struct SongInfo {
    std::string key;      // unique: "<game id>/<song id>"
    std::string gameId;   // "gd-game-05" ...
    std::string title, artist, album;
    int year = 0;
    int discIndex = -1;   // into the library's disc list
    int songIndex = -1;   // into that disc's reader song list
    bool hasDiscArt = false;
    // The parts the song has a chart for: bit (1 << Part). Guitar is always
    // set; bass / drums when the song's MIDI charts them (GH2 / Rocks the 80s
    // bass = PART BASS or PART RHYTHM; Rock Band bass and drums; GH1 and GH3:
    // guitar only). A listed part may still have no stem of its own (GH2's
    // bonus songs: SongStems::hasStem() false, the bass is in the song mix).
    uint8_t parts = 1u << unsigned(Part::Guitar);
    // The origin game's own difficulty, read from the disc (the song list's
    // right panel). Rock Band: songs.dtb's rank per instrument as Rock Band's
    // tiers, 0 Warmup .. 6 Impossible (rbTierOf), -1 when the song has no
    // such part. The Guitar Hero games have no per-song rating: their career
    // tier stands in (careerTier 1.. of careerTiers; 0 = not in the career,
    // e.g. bonus songs).
    enum DiffSlot { DiffGuitar, DiffBass, DiffDrums, DiffVocals, DiffBand, DiffSlots };
    int8_t rbTier[DiffSlots] = {-1, -1, -1, -1, -1};
    int careerTier = 0, careerTiers = 0;
    bool hasDifficulty() const {
        if (careerTier > 0) return true;
        for (int8_t t : rbTier)
            if (t >= 0) return true;
        return false;
    }
};

// Rock Band's tier (0 Warmup, 1 Apprentice, 2 Solid, 3 Moderate,
// 4 Challenging, 5 Nightmare, 6 Impossible) of a songs.dtb rank for an
// instrument slot (SongInfo::DiffSlot); -1 for rank 0 (no part).
int rbTierOf(int slot, int rank);
// "WARMUP" .. "IMPOSSIBLE" ("" out of range).
const char* rbTierName(int tier);

struct CoverPixels {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;  // straight alpha, top-down
};

// A song's mixed-down playable audio: all of its stems / channels summed to
// stereo by the source (crowd excluded when the format marks it).
class SongAudio {
public:
    virtual ~SongAudio() = default;
    virtual int sampleRate() const = 0;
    virtual double duration() const = 0;  // seconds (0 when unknown)
    // Reads up to `frames` stereo frames (interleaved float L R); returns the
    // frames written, 0 at the end.
    virtual int read(float* stereo, int frames) = 0;
    virtual bool seek(double seconds) = 0;
};

// A song's audio for gameplay: the same mix as SongAudio, but each part's
// stem has its own gain (the player's part goes quiet on a miss). Channels no
// part claims (the band, the song stem) always play.
class SongStems : public SongAudio {
public:
    // 0..1, applied smoothly by the implementation (no clicks). Thread-safe.
    virtual void setPartGain(Part p, float gain) = 0;
    // The whammy: bends the part's stem by `semitones` (<= 0), gliding, in
    // time with the song (audio/pitch_bend.h). Thread-safe. 0: no bend.
    virtual void setPartBend(Part p, float semitones) { (void)p, (void)semitones; }
    // True when the song has a separate stem for this part.
    virtual bool hasStem(Part p) const = 0;
};

class SongLibrary {
public:
    static SongLibrary& get();

    // Starts the background scan (idempotent). extraDiscs: paths given on the
    // command line or by the launcher.
    void start(const std::vector<std::string>& extraDiscs, const std::string& resDir);
    void stop();  // joins the worker (App shutdown)

    // A snapshot of the songs found so far, and a counter that changes
    // whenever the list does.
    std::vector<SongInfo> songs() const;
    int revision() const;
    bool scanning() const;

    // The cover of a song as RGBA8 (disc art or generated sleeve), `size` px
    // square. Thread-safe; may be slow (call from a worker or cache it).
    bool cover(const std::string& key, int size, CoverPixels& out);

    // Opens a song's audio for playback (thread-safe). nullptr when the
    // disc cannot be read.
    std::unique_ptr<SongAudio> openAudio(const std::string& key);
    // Gameplay audio: per-part stems (thread-safe). nullptr when unreadable.
    std::unique_ptr<SongStems> openStems(const std::string& key);
    // The song's playable chart (slow: call from a worker). False with a
    // reason when the disc's chart cannot be read.
    bool chart(const std::string& key, Chart& out, std::string* error = nullptr);
    // The same, plus a self-check of the build (game/chart_build.h; dev aid).
    bool chart(const std::string& key, Chart& out, std::string* error, ChartCheck* check);

private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
    std::shared_ptr<Impl> impl();
};

// The Universal Launcher's saved discs from its config.txt text: the
// (game id, disc path) of every `iso.<game id>=<path>` line, in file order.
std::vector<std::pair<std::string, std::string>> parseLauncherConfig(const std::string& text);
// <SDL pref path gd-engine/gdul>/config.txt ("" when SDL has no pref path).
std::string launcherConfigPath();
// The display name of a game id ("gd-game-02" -> "Guitar Hero II").
std::string gameDisplayName(const std::string& gameId);

}  // namespace gd00
