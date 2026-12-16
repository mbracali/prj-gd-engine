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

namespace gd00 {

struct SongInfo {
    std::string key;      // unique: "<game id>/<song id>"
    std::string gameId;   // "gd-game-05" ...
    std::string title, artist, album;
    int year = 0;
    int discIndex = -1;   // into the library's disc list
    int songIndex = -1;   // into that disc's reader song list
    bool hasDiscArt = false;
};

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
