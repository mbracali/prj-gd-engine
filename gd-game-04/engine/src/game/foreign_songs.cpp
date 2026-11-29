// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "game/foreign_songs.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include <SDL3/SDL.h>

#include "audio/audio_source.h"
#include "data/qbkey.h"
#include "gd/core/gh1/reader.h"
#include "gd/core/gh1enc/reader.h"
#include "gd/core/gh2/reader.h"
#include "gd/core/rb1/reader.h"

namespace {

// Wraps a gd-engine-core reader audio stream as a GH3 mixer AudioSource. The
// reader pads silence past the end, so we clamp to the real length and report
// the frames actually produced, which the mixer uses to know the song ended.
// Templated over the reader's AudioStream type (gh1 / gh2 are the same shape).
template <class Stream>
struct ForeignAudioSource : AudioSource {
    std::unique_ptr<Stream> stream;
    uint64_t pos = 0, len = 0;
    // GD04_FOREIGN_AUDIO_PROBE=1: prove the foreign audio is non-silent — peak /
    // RMS over each ~1 s window of decoded samples, on the mixer worker thread.
    const bool probe_ = SDL_getenv("GD04_FOREIGN_AUDIO_PROBE") != nullptr;
    float winPeak_ = 0;
    double winSq_ = 0;
    uint64_t winN_ = 0, winBase_ = 0;
    explicit ForeignAudioSource(std::unique_ptr<Stream> s) : stream(std::move(s)), len(stream->lengthFrames()) {
        stream->seek(0);
    }
    int channels() const override { return stream->channels(); }
    int sampleRate() const override { return stream->sampleRate(); }
    double durationMs() const override { return sampleRate() > 0 ? double(len) * 1000.0 / double(sampleRate()) : 0.0; }
    // The reader streams seek (vorbis / xma), so the Custom Songs preview can
    // start mid-song (a foreign song has no pre-decoded preview snippet).
    bool seek(double ms) override {
        const uint64_t frame = uint64_t(std::max(0.0, ms) * double(sampleRate()) / 1000.0);
        if (frame >= len) return false;
        stream->seek(frame);
        pos = frame;
        return true;
    }
    int decode(float* const* channelBuffers, int frames) override {
        const uint64_t remain = pos < len ? len - pos : 0;
        const int n = int(std::min<uint64_t>(uint64_t(frames), remain));
        if (n <= 0) return 0;
        stream->decode(channelBuffers, n);
        if (probe_) probe(channelBuffers, n);
        pos += uint64_t(n);
        return n;
    }
    void probe(float* const* ch, int n) {
        const int c = channels();
        for (int k = 0; k < c; ++k)
            for (int i = 0; i < n; ++i) {
                const float s = ch[k][i];
                winPeak_ = std::max(winPeak_, std::fabs(s));
                winSq_ += double(s) * double(s);
            }
        winN_ += uint64_t(n);
        const uint64_t perWindow = uint64_t(sampleRate() > 0 ? sampleRate() : 44100);
        if (winN_ >= perWindow) {
            const double rms = c > 0 && winN_ > 0 ? std::sqrt(winSq_ / double(winN_ * uint64_t(c))) : 0.0;
            SDL_Log("foreign audio probe: frames %llu-%llu (%d ch), peak %.4f, rms %.4f",
                    (unsigned long long)winBase_, (unsigned long long)(winBase_ + winN_), c, double(winPeak_), rms);
            winBase_ += winN_, winN_ = 0, winPeak_ = 0, winSq_ = 0;
        }
    }
};

// Builds a GH3 Chart from a reader's NeutralChart (gh1 / gh2 are the same
// shape). Positions and sustains are carried over faithfully; GH3 recomputes
// HOPO with its own rule from the beat lines, as it does for its native songs,
// so flag20 (the 0x20 forced flip) is left clear. Star Power phrases become
// GH3 Star Power phrases. The beat lines become the chart's fretbars so the
// HOPO tolerance and the venue's beat lines have real timing.
template <class NeutralChart>
Chart buildChart(const NeutralChart& nc, const std::string& name) {
    Chart song;
    song.song = name;
    for (int d = 0; d < kDifficulties && size_t(d) < nc.difficulties.size(); ++d) {
        const auto& nd = nc.difficulties[size_t(d)];
        PartChart& pc = song.parts[size_t(Part::Guitar)];
        pc.notes[size_t(d)].reserve(nd.gems.size());
        for (const auto& g : nd.gems) {
            ChartNote n;
            n.time = int32_t(g.ms);
            n.length = g.noSustain ? 0 : int32_t(g.durationMs);
            n.frets = g.frets;
            n.flag20 = false;
            pc.notes[size_t(d)].push_back(n);
        }
        // Star Power phrases from the neutral phrases (gem index ranges).
        for (const auto& p : nd.phrases) {
            if (p.firstGem < 0 || p.lastGem < 0 || p.lastGem >= int(nd.gems.size())) continue;
            const auto& first = nd.gems[size_t(p.firstGem)];
            const auto& last = nd.gems[size_t(p.lastGem)];
            ChartPhrase ph;
            ph.time = int32_t(first.ms);
            ph.length = int32_t(last.ms + (last.noSustain ? 0 : last.durationMs)) - ph.time;
            ph.notes = p.lastGem - p.firstGem + 1;
            pc.star[size_t(d)].push_back(ph);
        }
    }
    // The beat lines -> fretbars (GH3's beat grid); a default 4/4 signature.
    song.fretbars.reserve(nc.beats.size());
    for (const auto& b : nc.beats) song.fretbars.push_back(int32_t(b.ms));
    song.timesig.push_back({0, 4, 4});
    return song;
}

}  // namespace

ForeignLibrary& foreignLibrary() {
    static ForeignLibrary lib;
    return lib;
}

std::vector<SongInfo> openForeignSongs(const std::vector<std::pair<std::string, std::string>>& extra, ForeignLibrary& lib) {
    std::vector<SongInfo> out;

    // The source game's canonical id ordinal (gd-game-01..05), so the overlay
    // lists folders in the games' launch order (wave-2 fixes rule 1).
    auto orderOf = [](ForeignKind k) {
        switch (k) {
        case ForeignKind::Gh1: return 1;
        case ForeignKind::Gh2: return 2;
        case ForeignKind::Rt80s: return 3;
        case ForeignKind::Rb1: return 5;
        }
        return 99;
    };
    auto addDisc = [&](ForeignKind kind, const std::string& label, const std::string& prefix, int discIdx, auto& songs) {
        for (int j = 0; j < int(songs.size()); ++j) {
            const auto& m = songs[size_t(j)];
            SongInfo info;
            info.name = prefix + "_" + m.id;  // namespaced so it never collides with a GH3 song
            info.checksum = qbkey::key(info.name);
            info.title = m.name;
            info.artist = m.artist;
            info.foreignDisc = discIdx;
            info.foreignSong = j;
            info.foreignOrder = orderOf(kind);
            info.foreignLabel = label;
            info.foreignPans = m.pans;
            info.foreignVols = m.vols;
            info.foreignCores = m.cores;
            // gh1 vols are linear; gh2 / Rocks the 80s / Rock Band store dB.
            info.foreignVolsDb = (kind != ForeignKind::Gh1);
            out.push_back(std::move(info));
        }
    };

    for (const auto& [gameId, path] : extra) {
        // One case per source: open the disc through that game's reader, add its
        // songs as GH3 SongInfo entries, and keep the opened disc in `lib`.
        if (gameId == "gd-game-01") {
            auto disc = gd::core::gh1::Disc::open(path);
            if (!disc) continue;
            const int discIdx = int(lib.discs.size());
            const auto& songs = disc->songs();
            addDisc(ForeignKind::Gh1, "Guitar Hero", "gh1", discIdx, songs);
            ForeignLibrary::Entry e;
            e.kind = ForeignKind::Gh1;
            e.gh1 = std::move(disc);
            lib.discs.push_back(std::move(e));
        } else if (gameId == "gd-game-02") {
            auto disc = gd::core::gh2::Disc::open(path);
            if (!disc) continue;
            const int discIdx = int(lib.discs.size());
            const auto& songs = disc->songs();
            addDisc(ForeignKind::Gh2, "Guitar Hero II", "gh2", discIdx, songs);
            ForeignLibrary::Entry e;
            e.kind = ForeignKind::Gh2;
            e.gh2 = std::move(disc);
            lib.discs.push_back(std::move(e));
        } else if (gameId == "gd-game-03") {
            auto disc = gd::core::gh1enc::Disc::open(path);
            if (!disc) continue;
            const int discIdx = int(lib.discs.size());
            const auto& songs = disc->songs();
            addDisc(ForeignKind::Rt80s, "Rocks the 80s", "rt80s", discIdx, songs);
            ForeignLibrary::Entry e;
            e.kind = ForeignKind::Rt80s;
            e.rt80s = std::move(disc);
            lib.discs.push_back(std::move(e));
        } else if (gameId == "gd-game-05") {
            auto disc = gd::core::rb1::Disc::open(path);
            if (!disc) continue;
            const int discIdx = int(lib.discs.size());
            const auto& songs = disc->songs();
            addDisc(ForeignKind::Rb1, "Rock Band", "rb1", discIdx, songs);
            ForeignLibrary::Entry e;
            e.kind = ForeignKind::Rb1;
            e.rb1 = std::move(disc);
            lib.discs.push_back(std::move(e));
        }
    }
    return out;
}

Chart loadForeignChart(const ForeignLibrary& lib, const SongInfo& info) {
    if (info.foreignDisc < 0 || info.foreignDisc >= int(lib.discs.size())) return {};
    const ForeignLibrary::Entry& e = lib.discs[size_t(info.foreignDisc)];
    if (e.kind == ForeignKind::Gh1 && e.gh1) return buildChart(e.gh1->loadChart(info.foreignSong), info.name);
    if (e.kind == ForeignKind::Gh2 && e.gh2) return buildChart(e.gh2->loadChart(info.foreignSong), info.name);
    if (e.kind == ForeignKind::Rt80s && e.rt80s) return buildChart(e.rt80s->loadChart(info.foreignSong), info.name);
    if (e.kind == ForeignKind::Rb1 && e.rb1) return buildChart(e.rb1->loadChart(info.foreignSong), info.name);
    return {};
}

std::unique_ptr<AudioSource> loadForeignAudio(const ForeignLibrary& lib, const SongInfo& info) {
    if (info.foreignDisc < 0 || info.foreignDisc >= int(lib.discs.size())) return nullptr;
    const ForeignLibrary::Entry& e = lib.discs[size_t(info.foreignDisc)];
    if (e.kind == ForeignKind::Gh1 && e.gh1) {
        auto s = e.gh1->openAudio(info.foreignSong);
        if (!s) return nullptr;
        return std::make_unique<ForeignAudioSource<gd::core::gh1::AudioStream>>(std::move(s));
    }
    if (e.kind == ForeignKind::Gh2 && e.gh2) {
        auto s = e.gh2->openAudio(info.foreignSong);
        if (!s) return nullptr;
        return std::make_unique<ForeignAudioSource<gd::core::gh2::AudioStream>>(std::move(s));
    }
    if (e.kind == ForeignKind::Rt80s && e.rt80s) {
        auto s = e.rt80s->openAudio(info.foreignSong);
        if (!s) return nullptr;
        return std::make_unique<ForeignAudioSource<gd::core::gh1enc::AudioStream>>(std::move(s));
    }
    if (e.kind == ForeignKind::Rb1 && e.rb1) {
        auto s = e.rb1->openAudio(info.foreignSong);
        if (!s) return nullptr;
        return std::make_unique<ForeignAudioSource<gd::core::rb1::AudioStream>>(std::move(s));
    }
    return nullptr;
}

std::vector<uint8_t> loadForeignMidi(const ForeignLibrary& lib, const SongInfo& info) {
    if (info.foreignDisc < 0 || info.foreignDisc >= int(lib.discs.size())) return {};
    const ForeignLibrary::Entry& e = lib.discs[size_t(info.foreignDisc)];
    try {
        if (e.kind == ForeignKind::Gh1 && e.gh1) return e.gh1->rawMidi(info.foreignSong);
        if (e.kind == ForeignKind::Gh2 && e.gh2) return e.gh2->rawMidi(info.foreignSong);
        if (e.kind == ForeignKind::Rt80s && e.rt80s) return e.rt80s->rawMidi(info.foreignSong);
        if (e.kind == ForeignKind::Rb1 && e.rb1) return e.rb1->rawMidi(info.foreignSong);
    } catch (...) {
    }
    return {};
}
