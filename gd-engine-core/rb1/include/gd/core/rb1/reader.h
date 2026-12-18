// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
//
// Reading a Rock Band 1 (gd-game-05, Xbox 360) disc's songs from another game
// (additive-songs mod, GitHub #58; wave 2 contract docs/guidelines/
// additive-wave2-contract.md), the Rock Band sibling of gd/core/gh2/reader.h.
// Rock Band is Harmonix's own engine, a different franchise from the Guitar
// Hero titles, but its on-disc data maps cleanly onto the neutral contract the
// Guitar Hero readers already use: an Xbox 360 ARK archive (gen/main.hdr +
// main_*.ark), songs.dtb (the song list, audio layout), Harmonix MIDI (the
// chart and the band/venue performance), and .mogg audio = Ogg Vorbis decoded
// with stb_vorbis (Rock Band's moggs are AES-128-CTR encrypted, version 11;
// the reader decrypts them in memory). These readers live under
// gd-engine-core/rb1/src, promoted from gd-game-05's own source and kept in
// namespace gd::core::rb1 so a host's identically named types do not clash.
// Everything is read in memory from the player's own disc; nothing is extracted.
//
// Rock Band chart vs Guitar Hero (host maps NeutralGem straight across):
//   - Guitar lanes are the same: bit 0 green .. bit 4 orange.
//   - HOPO: the chart is marked with the song's hopo_threshold (songs.dtb, else
//     170 ticks, as GH2), plus Rock Band's forced HOPO on/off markers; the
//     final per-gem flag is in NeutralGem::hopo. (GH1 uses a 169-tick gap.)
//   - Rock Band's guitar track also carries solos, drum fills and the Big Rock
//     Ending lanes; those are NOT part of the neutral gem and are dropped. Only
//     the playable PART GUITAR gems, sustains, Overdrive phrases and beat lines
//     cross to the host.
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace gd::core::rb1 {

// One Rock Band song, enough to list it and set up its audio in a host.
struct SongMeta {
    std::string id, name, artist, venue;
    std::string album;  // songs.dtb album_name (may be empty)
    int year = 0;       // songs.dtb year_released (0 when unknown)
    std::string character, guitar;  // Rock Band has no per-song character/guitar (the player's band is CAS); left empty.
    int animTempo = 1;
    std::vector<float> pans;  // per audio channel, -1 (left) .. 1 (right)
    std::vector<float> vols;  // per audio channel, dB (Rock Band's songs.dtb volume, as GH2/GH3; GH1 is linear)
    std::vector<int> cores;   // 1 = the player's guitar channel (muted on a miss)
    std::map<std::string, std::vector<int>> tracks;  // instrument -> channels (guitar/bass/drum/vocals/...)
    float previewStartMs = 0, previewEndMs = 0;
    // songs.dtb (rank (drum 300) (guitar 285) (bass 0) (vocals 260) (band 287)):
    // the song's difficulty rank per instrument ("guitar", "bass", "drum",
    // "vocals", "band"); 0 or absent = no such part [C data].
    std::map<std::string, int> rank;
    bool unlockable = false;  // (unlockable TRUE): a bonus song the tours unlock [C data]
};

// A gem, fields identical to each game's own Gem (the host copies them). HOPO
// and the no-sustain flag are already resolved by Rock Band's rules.
struct NeutralGem {
    float ms = 0;
    int tick = 0;
    float durationMs = 0;
    int durationTicks = 0;
    uint8_t frets = 0;     // bit 0 green .. bit 4 orange
    bool hopo = false;
    bool noSustain = false;
    uint8_t players = 0;   // player-section ownership bits
    int phrase = -1;       // Overdrive phrase index, or -1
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
    bool measure = false;  // a down-beat (bar line)
};
// A Rock Band song's chart, one entry per difficulty (0 Easy .. 3 Expert), the
// guitar part. The host also gets rawMidi() to build its own tempo map.
struct NeutralChart {
    std::vector<NeutralDifficulty> difficulties;  // size 4
    std::vector<NeutralBeat> beats;
    float endMs = 0;
    bool ok = false;
};

// A Rock Band song's audio: its .mogg (Ogg Vorbis) channels decoded to float.
// decode() always fills `frames` (silence past the end), as gd/core/gh2's.
class AudioStream {
public:
    virtual ~AudioStream() = default;
    virtual int channels() const = 0;
    virtual int sampleRate() const = 0;
    virtual uint64_t lengthFrames() const = 0;
    virtual void decode(float* const* out, int frames) = 0;
    virtual void seek(uint64_t frame) = 0;
};

// A Rock Band 1 disc opened for reading its songs. open() returns nullptr when
// the image is not a readable Rock Band 1 disc.
class Disc {
public:
    static std::unique_ptr<Disc> open(const std::string& discPath);
    ~Disc();
    Disc(const Disc&) = delete;
    Disc& operator=(const Disc&) = delete;

    const std::vector<SongMeta>& songs() const;
    std::vector<uint8_t> rawMidi(int index) const;  // the song's MIDI bytes (host tempo map + band/venue)
    NeutralChart loadChart(int index) const;         // the guitar part, every difficulty
    std::unique_ptr<AudioStream> openAudio(int index) const;
    // The song's album art (songs/<x>/gen/<x>_keep.png_xbox) as RGBA8,
    // straight alpha, top-down. False when the song has none: Rock Band 1's
    // own disc has none (album art came with Rock Band 2 and the downloads).
    bool hasAlbumArt(int index) const;
    bool albumArt(int index, int& width, int& height, std::vector<uint8_t>& rgba) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    explicit Disc(std::unique_ptr<Impl> impl);
};

}  // namespace gd::core::rb1
