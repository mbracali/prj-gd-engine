// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "game/foreign_songs.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "audio/audio_source.h"
#include "data/midi.h"
#include "gd/core/gh1/reader.h"
#include "gd/core/gh1enc/reader.h"
#include "gd/core/gh2/reader.h"
#include "gd/core/gh3/reader.h"

namespace {

// A real Rock Band venue to stand a foreign song in (its own game is in no Rock
// Band tier, so venues::forSong would otherwise hash the id). Round-robined for
// variety across the shared songs; every name is in game/venue.cpp's list.
const char* const kVenues[] = {"small_club_01", "big_club_01", "theater_01", "arena_01",
                               "small_club_07", "big_club_07", "theater_05", "arena_05"};
constexpr int kVenueCount = int(sizeof(kVenues) / sizeof(kVenues[0]));

// Wraps a gd-engine-core reader audio stream (gd::core::gh1, gh2, gh1enc, gh3) as a Rock
// Band mixer AudioSource. The reader pads silence past the end, so we clamp to
// the real length and report the frames actually produced, which the mixer uses
// to know the song ended.
template <class Stream>
struct ForeignAudioSource : AudioSource {
    std::unique_ptr<Stream> stream;
    uint64_t pos = 0, len = 0;
    explicit ForeignAudioSource(std::unique_ptr<Stream> s) : stream(std::move(s)), len(stream->lengthFrames()) {
        stream->seek(0);
    }
    int channels() const override { return stream->channels(); }
    int sampleRate() const override { return stream->sampleRate(); }
    // The real song length, so a preview's LoopSource can clamp its window to it
    // (and a preview with no stored window loops the whole song instead of
    // collapsing to zero frames). Without this the AudioSource base returns 0
    // ("unknown") and a foreign preview was silent.
    uint64_t lengthFrames() const override { return len; }
    int decode(float* const* channelBuffers, int frames) override {
        const uint64_t remain = pos < len ? len - pos : 0;
        const int n = int(std::min<uint64_t>(uint64_t(frames), remain));
        if (n <= 0) return 0;
        stream->decode(channelBuffers, n);
        pos += uint64_t(n);
        return n;
    }
    bool seek(uint64_t frame) override {
        stream->seek(frame);
        pos = frame;
        return true;
    }
};

// Copies a neutral chart (one game's reader) into a Rock Band Song's guitar
// part. The gem / phrase / beat records are the same across the games, so the
// fields copy one to one; Rock Band's extra gem fields (solo, fill) default.
template <class NeutralChart>
Song chartFrom(const NeutralChart& nc, const std::vector<uint8_t>& midiBytes) {
    Song song;
    // Build the tempo map so ms<->tick (and Star Power's tick->measure) stay
    // valid for the whole song. A default-constructed TempoMap has no entries,
    // so any conversion would read past the end and crash; build() always seeds
    // a 120 BPM / 4-4 map. GH3 ships no performance MIDI (rawMidi() is empty),
    // so without this fallback a GH3 song would crash on its first conversion.
    // GH3 gems carry absolute ms, so timing stays exact; only the band
    // animation is off for GH3 (the accepted deferred limitation). GH1 / GH2 /
    // Rocks the 80s / RB1 have real MIDI and use it.
    try {
        if (!midiBytes.empty())
            song.tempo.build(parseMidi(midiBytes));
        else
            song.tempo.build(MidiFile{});  // safe default (120 BPM, 480 ppq, 4-4)
    } catch (...) {
        song.tempo.build(MidiFile{});  // parse failed: same safe fallback
    }
    const size_t gp = size_t(Part::Guitar);
    for (size_t d = 0; d < nc.difficulties.size() && d < size_t(kDifficultyCount); ++d) {
        Chart& c = song.charts[gp][d];
        c.gems.reserve(nc.difficulties[d].gems.size());
        for (const auto& g : nc.difficulties[d].gems)
            c.gems.push_back({g.ms, g.tick, g.durationMs, g.durationTicks, g.frets, g.hopo, g.noSustain, g.players, g.phrase});
        for (const auto& p : nc.difficulties[d].phrases) c.phrases.push_back({p.startTick, p.endTick, p.firstGem, p.lastGem});
    }
    song.hasPart[gp] = true;
    for (const auto& b : nc.beats) song.beats.push_back({b.ms, b.measure});
    song.endMs = nc.endMs;
    return song;
}

}  // namespace

std::vector<SongInfo> openForeignSongs(const std::vector<std::pair<std::string, std::string>>& extra, ForeignLibrary& lib) {
    std::vector<SongInfo> out;
    int venueTurn = 0;
    // Appends the SongInfo entries for one opened disc. `metaOf(j)` gives the
    // source song's fields; `vols` is converted into Rock Band's dB.
    auto addDisc = [&](ForeignDisc disc, int count, const char* idPrefix, const char* label,
                       auto metaOf, bool volsAreLinear) {
        const int discIdx = int(lib.discs.size());
        for (int j = 0; j < count; ++j) {
            const auto& m = metaOf(j);
            SongInfo info;
            info.id = std::string(idPrefix) + m.id;  // a namespace so it never collides with a Rock Band id
            info.name = m.name;
            info.artist = m.artist;
            info.animTempo = m.animTempo;
            info.previewStartMs = m.previewStartMs;
            info.previewEndMs = m.previewEndMs;
            info.foreignDisc = discIdx;
            info.foreignSong = j;
            info.foreignLabel = label;
            info.venue = kVenues[venueTurn++ % kVenueCount];  // a real Rock Band venue, round-robined
            info.audio.pans = m.pans;
            info.audio.cores = m.cores;
            // The foreign song plays as a guitar part; its backing/bass channels
            // stay the band mix (no per-instrument tracks mapped). pans/vols/cores
            // are enough for the mixer in single play, as gd01/gd02's hosts do.
            // Rock Band's channel volume is dB (mixerTracks: gain = 10^(dB/20)).
            // GH2 / Rocks the 80s / GH3 / RB share that unit; GH1 is a linear
            // gain, so convert it (volsAreLinear true only for GH1).
            info.audio.vols.resize(m.vols.size());
            for (size_t c = 0; c < m.vols.size(); ++c)
                info.audio.vols[c] = volsAreLinear ? 20.f * std::log10(std::max(m.vols[c], 1e-5f)) : m.vols[c];
            out.push_back(std::move(info));
        }
        lib.discs.push_back(std::move(disc));
    };

    for (const auto& [gameId, path] : extra) {
        if (gameId == "gd-game-01") {  // Guitar Hero 1 (PS2): VGS audio, linear vols
            auto d = gd::core::gh1::Disc::open(path);
            if (!d) continue;
            const auto& songs = d->songs();
            ForeignDisc fd;
            fd.kind = ForeignKind::Gh1;
            fd.gh1 = std::move(d);
            const auto& list = songs;
            auto meta = [&list](int j) -> const gd::core::gh1::SongMeta& { return list[size_t(j)]; };
            addDisc(std::move(fd), int(songs.size()), "gh1_", "Guitar Hero", meta, true);
        } else if (gameId == "gd-game-02") {  // Guitar Hero 2 (Xbox 360): mogg audio, dB vols
            auto d = gd::core::gh2::Disc::open(path);
            if (!d) continue;
            const auto& songs = d->songs();
            ForeignDisc fd;
            fd.kind = ForeignKind::Gh2;
            fd.gh2 = std::move(d);
            const auto& list = songs;
            auto meta = [&list](int j) -> const gd::core::gh2::SongMeta& { return list[size_t(j)]; };
            addDisc(std::move(fd), int(songs.size()), "gh2_", "Guitar Hero II", meta, false);
        } else if (gameId == "gd-game-03") {  // Guitar Hero Encore: Rocks the 80s (PS2): VGS audio, dB vols
            auto d = gd::core::gh1enc::Disc::open(path);
            if (!d) continue;
            const auto& songs = d->songs();
            ForeignDisc fd;
            fd.kind = ForeignKind::Rt80s;
            fd.rt80s = std::move(d);
            const auto& list = songs;
            auto meta = [&list](int j) -> const gd::core::gh1enc::SongMeta& { return list[size_t(j)]; };
            addDisc(std::move(fd), int(songs.size()), "rt80s_", "Rocks the 80s", meta, false);
        } else if (gameId == "gd-game-04") {  // Guitar Hero III (Xbox 360): FSB/XMA audio (FFmpeg), dB vols
            auto d = gd::core::gh3::Disc::open(path);
            if (!d) continue;
            const auto& songs = d->songs();
            ForeignDisc fd;
            fd.kind = ForeignKind::Gh3;
            fd.gh3 = std::move(d);
            const auto& list = songs;
            auto meta = [&list](int j) -> const gd::core::gh3::SongMeta& { return list[size_t(j)]; };
            addDisc(std::move(fd), int(songs.size()), "gh3_", "Guitar Hero III", meta, false);
        }
        // Integration (supervisor) adds gd-game-05 (RB1 as a source) here.
    }
    return out;
}

Song loadForeignChart(const ForeignLibrary& lib, const SongInfo& info) {
    if (info.foreignDisc < 0 || info.foreignDisc >= int(lib.discs.size())) return {};
    const ForeignDisc& fd = lib.discs[size_t(info.foreignDisc)];
    switch (fd.kind) {
        case ForeignKind::Gh1:
            return chartFrom(fd.gh1->loadChart(info.foreignSong), fd.gh1->rawMidi(info.foreignSong));
        case ForeignKind::Rt80s:
            return chartFrom(fd.rt80s->loadChart(info.foreignSong), fd.rt80s->rawMidi(info.foreignSong));
        case ForeignKind::Gh3:
            // GH3 has no performance MIDI; chartFrom builds a safe fallback tempo map.
            return chartFrom(fd.gh3->loadChart(info.foreignSong), fd.gh3->rawMidi(info.foreignSong));
        case ForeignKind::Gh2:
        default:
            return chartFrom(fd.gh2->loadChart(info.foreignSong), fd.gh2->rawMidi(info.foreignSong));
    }
}

std::unique_ptr<AudioSource> loadForeignAudio(const ForeignLibrary& lib, const SongInfo& info) {
    if (info.foreignDisc < 0 || info.foreignDisc >= int(lib.discs.size())) return nullptr;
    const ForeignDisc& fd = lib.discs[size_t(info.foreignDisc)];
    switch (fd.kind) {
        case ForeignKind::Gh1: {
            auto s = fd.gh1->openAudio(info.foreignSong);
            if (!s) return nullptr;
            return std::make_unique<ForeignAudioSource<gd::core::gh1::AudioStream>>(std::move(s));
        }
        case ForeignKind::Rt80s: {
            auto s = fd.rt80s->openAudio(info.foreignSong);
            if (!s) return nullptr;
            return std::make_unique<ForeignAudioSource<gd::core::gh1enc::AudioStream>>(std::move(s));
        }
        case ForeignKind::Gh3: {
            auto s = fd.gh3->openAudio(info.foreignSong);
            if (!s) return nullptr;
            return std::make_unique<ForeignAudioSource<gd::core::gh3::AudioStream>>(std::move(s));
        }
        case ForeignKind::Gh2:
        default: {
            auto s = fd.gh2->openAudio(info.foreignSong);
            if (!s) return nullptr;
            return std::make_unique<ForeignAudioSource<gd::core::gh2::AudioStream>>(std::move(s));
        }
    }
}

std::vector<uint8_t> loadForeignMidi(const ForeignLibrary& lib, const SongInfo& info) {
    if (info.foreignDisc < 0 || info.foreignDisc >= int(lib.discs.size())) return {};
    const ForeignDisc& fd = lib.discs[size_t(info.foreignDisc)];
    try {
        switch (fd.kind) {
            case ForeignKind::Gh1:
                return fd.gh1->rawMidi(info.foreignSong);
            case ForeignKind::Rt80s:
                return fd.rt80s->rawMidi(info.foreignSong);
            case ForeignKind::Gh3:
                return fd.gh3->rawMidi(info.foreignSong);  // empty: GH3 has no performance MIDI (band won't animate)
            case ForeignKind::Gh2:
            default:
                return fd.gh2->rawMidi(info.foreignSong);
        }
    } catch (...) {
        return {};
    }
}
