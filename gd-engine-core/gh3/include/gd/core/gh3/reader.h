// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
//
// Reading a Guitar Hero III: Legends of Rock (gd-game-04, Xbox 360, Neversoft
// engine) disc's songs from another game (additive-songs mod, wave 2), the
// mirror of gd/core/gh2/reader.h. The GH3 readers (XDVDFS + compressed PAK,
// the QB song list, the compiled .mid.qb chart, FSB3 / XMA1 audio via FFmpeg)
// live under gd-engine-core/gh3/src, promoted from gd-game-04's own source and
// kept in the nested namespace gd::core::gh3::g3 so a host's identically named
// types (and this reader's own Disc) do not clash. Everything is read in
// memory; nothing is extracted.
//
// `vols` UNIT: decibels (dB), the same as gd/core/gh2. GH3's per-song
// guitar_playback_volume / band_playback_volume are dB; the reader reports one
// vol per audio channel in dB and the host converts to a linear gain.
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace gd::core::gh3 {

// One GH3 song, enough to list it and set up its audio in a host.
struct SongMeta {
    std::string id, name, artist, venue, character, guitar;
    int animTempo = 1;
    std::vector<float> pans;  // per audio channel, -1..1
    std::vector<float> vols;  // per audio channel, dB (see UNIT note above)
    std::vector<int> cores;   // 1 = the player's guitar channel (muted on a miss)
    std::map<std::string, std::vector<int>> tracks;  // instrument -> channels (guitar/rhythm)
    float previewStartMs = 0, previewEndMs = 0;
    // The song's career tier (1 = the first), the game's own setlist order
    // (GH3_General_Songs tier1..tierN songs [C data]); 0 for a song outside
    // the career (bonus songs). careerTiers: the career's tier count.
    int careerTier = 0, careerTiers = 0;
};

// A gem, fields identical to each game's own Gem (the host copies them).
struct NeutralGem {
    float ms = 0;
    int tick = 0;              // GH3 charts are ms-based; tick mirrors ms (no PPQ)
    float durationMs = 0;
    int durationTicks = 0;     // mirrors durationMs
    uint8_t frets = 0;
    bool hopo = false;
    bool noSustain = false;
    uint8_t players = 0;
    int phrase = -1;
};
struct NeutralPhrase {
    int startTick = 0, endTick = 0, firstGem = -1, lastGem = -1;
};
struct NeutralDifficulty {
    std::vector<NeutralGem> gems;
    std::vector<NeutralPhrase> phrases;
};
struct NeutralBeat {
    float ms = 0;
    bool measure = false;
};
struct NeutralChart {
    std::vector<NeutralDifficulty> difficulties;  // size 4 (Easy..Expert), the guitar part
    std::vector<NeutralBeat> beats;
    float endMs = 0;
    bool ok = false;
};

// A GH3 song's audio: its FSB3 bank's three stereo XMA1 stems (guitar,
// rhythm, song) decoded to float, as six channels (guitar L R, rhythm L R,
// song L R). decode() always fills `frames` (silence past the end), as
// gd/core/gh2's AudioStream.
class AudioStream {
public:
    virtual ~AudioStream() = default;
    virtual int channels() const = 0;
    virtual int sampleRate() const = 0;
    virtual uint64_t lengthFrames() const = 0;
    virtual void decode(float* const* out, int frames) = 0;
    virtual void seek(uint64_t frame) = 0;
};

// A GH3 disc opened for reading its songs. open() returns nullptr when the
// image is not a readable GH3 disc.
class Disc {
public:
    static std::unique_ptr<Disc> open(const std::string& discPath);
    ~Disc();
    Disc(const Disc&) = delete;
    Disc& operator=(const Disc&) = delete;

    const std::vector<SongMeta>& songs() const;
    std::vector<uint8_t> rawMidi(int index) const;  // the song's performance MIDI bytes, if any
    NeutralChart loadChart(int index) const;         // the guitar part, every difficulty
    std::unique_ptr<AudioStream> openAudio(int index) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    explicit Disc(std::unique_ptr<Impl> impl);
};

}  // namespace gd::core::gh3
