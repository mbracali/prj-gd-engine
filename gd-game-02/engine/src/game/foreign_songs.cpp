// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "game/foreign_songs.h"

#include <algorithm>
#include <cstdint>

#include "audio/audio_source.h"
#include "data/midi.h"
#include "gd/core/gh1/reader.h"
#include "gd/core/gh1enc/reader.h"
#include "gd/core/gh3/reader.h"
#include "gd/core/rb1/reader.h"

namespace {

// Wraps a gd-engine-core reader audio stream as a GH2 mixer AudioSource. The
// reader pads silence past the end, so we clamp to the real length and report
// the frames actually produced, which the mixer uses to know the song ended.
// Templated over the reader's AudioStream type (gh1 / gh1enc / gh3 / rb1 all
// share the same virtual interface).
template <class Stream>
struct ForeignAudioSource : AudioSource {
    std::unique_ptr<Stream> stream;
    uint64_t pos = 0, len = 0;
    explicit ForeignAudioSource(std::unique_ptr<Stream> s) : stream(std::move(s)), len(stream->lengthFrames()) {
        stream->seek(0);
    }
    int channels() const override { return stream->channels(); }
    int sampleRate() const override { return stream->sampleRate(); }
    // The real song length, so LoopSource can clamp a preview window to it (and
    // so a preview with no stored window loops the whole song instead of
    // collapsing to zero frames). Without this the base returns 0 ("unknown"),
    // which made a GH3 foreign preview — whose reader exposes no preview
    // offsets — silent.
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

// Builds a GH2 Song from a reader's NeutralChart and its raw performance MIDI
// (gh1 / gh1enc / gh3 / rb1 all share the same NeutralChart shape). The MIDI,
// parsed with GH2's own parser, drives the tempo map, the on-stage band and
// the camera/lighting exactly as for a native song (best effort: a song with
// no readable MIDI still plays, just without the band). Gems already carry
// absolute ms, so the chart is copied field for field.
template <class NeutralChart>
Song buildSong(const NeutralChart& nc, const std::vector<uint8_t>& midiBytes) {
    Song song;
    bool tempoBuilt = false;
    try {
        if (!midiBytes.empty()) {
            const MidiFile midi = parseMidi(midiBytes);
            song.tempo.build(midi);
            tempoBuilt = true;
            parseBandAndEvents(midi, song);  // BAND DRUMS/BASS, TRIGGERS, EVENTS -> venueNotes + sections
        }
    } catch (...) {
    }
    if (!tempoBuilt) {
        // No standard performance MIDI (GH3's band/venue data is compiled QB,
        // not a MIDI, so gd/core/gh3's reader returns no bytes), or the MIDI
        // failed to parse. Without a tempo map TempoMap::msToTick dereferences
        // an empty vector and the player crashes, so build a default one. Its
        // division 500 with the default 120 BPM makes tick == ms, matching the
        // ms-based neutral charts a MIDI-less source carries (GH3 gems mirror
        // ms in tick). The song plays with a real venue; only the MIDI-driven
        // band animation and section markers are absent.
        MidiFile fallback;
        fallback.division = 500;
        song.tempo.build(fallback);
    }
    const size_t gp = size_t(Part::Guitar);
    for (size_t d = 0; d < nc.difficulties.size() && d < size_t(kDifficultyCount); ++d) {
        Chart& c = song.charts[gp][d];
        c.gems.reserve(nc.difficulties[d].gems.size());
        for (const auto& g : nc.difficulties[d].gems)
            c.gems.push_back({g.ms, g.tick, g.durationMs, g.durationTicks, g.frets, g.hopo, g.noSustain, g.players, g.phrase});
        for (const auto& p : nc.difficulties[d].phrases)
            c.phrases.push_back({p.startTick, p.endTick, p.firstGem, p.lastGem});
    }
    song.hasPart[gp] = true;
    for (const auto& b : nc.beats) song.beats.push_back({b.ms, b.measure});
    song.endMs = nc.endMs;
    return song;
}

// A foreign disc's raw performance MIDI, switched on the entry's kind.
std::vector<uint8_t> entryRawMidi(const ForeignLibrary::Entry& e, int index) {
    try {
        if (e.kind == ForeignKind::Gh1 && e.gh1) return e.gh1->rawMidi(index);
        if (e.kind == ForeignKind::Rt80s && e.rt80s) return e.rt80s->rawMidi(index);
        if (e.kind == ForeignKind::Gh3 && e.gh3) return e.gh3->rawMidi(index);
        if (e.kind == ForeignKind::Rb1 && e.rb1) return e.rb1->rawMidi(index);
    } catch (...) {
    }
    return {};
}

}  // namespace

std::vector<SongInfo> openForeignSongs(const std::vector<std::pair<std::string, std::string>>& extra, ForeignLibrary& lib) {
    std::vector<SongInfo> out;

    // Turns one disc's songs into GH2 SongInfo entries. `label`/`prefix` namespace
    // the ids so a foreign id never collides with a GH2 one. vols are fed in GH2's
    // own convention (dB) exactly as GH2 does for its native songs: Rocks the 80s,
    // GH3 and Rock Band all store dB (GH1 is linear in its header), and GH2 passes
    // the reader's vols straight through as the GH1 path already does.
    auto addDisc = [&](const std::string& label, const std::string& prefix, int discIdx, const auto& songs) {
        for (int j = 0; j < int(songs.size()); ++j) {
            const auto& m = songs[size_t(j)];
            SongInfo info;
            info.id = prefix + "_" + m.id;  // a namespace so it never collides with a GH2 id
            info.name = m.name;
            info.artist = m.artist;
            info.animTempo = m.animTempo;
            info.previewStartMs = m.previewStartMs;
            info.previewEndMs = m.previewEndMs;
            info.foreignDisc = discIdx;
            info.foreignSong = j;
            info.foreignLabel = label;
            // A real performance venue (a foreign song is in no campaign tier, so
            // venues::forSong would fall back to "battle" — the two-player battle
            // stage, which frames no band). Rotate the normal stages for variety.
            static const char* const kVenues[] = {"small1", "small2", "theatre", "fest", "big", "arena", "stone"};
            info.venue = kVenues[size_t(j) % (sizeof(kVenues) / sizeof(kVenues[0]))];
            // Audio channel layout (the chart and audio come from the reader).
            info.audio.pans = m.pans;
            info.audio.vols = m.vols;    // dB, as GH2's own songs
            info.audio.cores = m.cores;  // 1 = guitar channel (muted on a miss)
            out.push_back(std::move(info));
        }
    };

    for (const auto& [gameId, path] : extra) {
        // One case per source. Each opens the matching reader; a wrong disc
        // (open() returns nullptr) is skipped cleanly.
        if (gameId == "gd-game-01") {
            auto disc = gd::core::gh1::Disc::open(path);
            if (!disc) continue;
            const int discIdx = int(lib.discs.size());
            addDisc("Guitar Hero", "gh1", discIdx, disc->songs());
            ForeignLibrary::Entry e;
            e.kind = ForeignKind::Gh1;
            e.gh1 = std::move(disc);
            lib.discs.push_back(std::move(e));
        } else if (gameId == "gd-game-03") {
            auto disc = gd::core::gh1enc::Disc::open(path);
            if (!disc) continue;
            const int discIdx = int(lib.discs.size());
            addDisc("Rocks the 80s", "rt80s", discIdx, disc->songs());
            ForeignLibrary::Entry e;
            e.kind = ForeignKind::Rt80s;
            e.rt80s = std::move(disc);
            lib.discs.push_back(std::move(e));
        } else if (gameId == "gd-game-04") {
            auto disc = gd::core::gh3::Disc::open(path);
            if (!disc) continue;
            const int discIdx = int(lib.discs.size());
            addDisc("Guitar Hero III", "gh3", discIdx, disc->songs());
            ForeignLibrary::Entry e;
            e.kind = ForeignKind::Gh3;
            e.gh3 = std::move(disc);
            lib.discs.push_back(std::move(e));
        } else if (gameId == "gd-game-05") {
            auto disc = gd::core::rb1::Disc::open(path);
            if (!disc) continue;
            const int discIdx = int(lib.discs.size());
            addDisc("Rock Band", "rb1", discIdx, disc->songs());
            ForeignLibrary::Entry e;
            e.kind = ForeignKind::Rb1;
            e.rb1 = std::move(disc);
            lib.discs.push_back(std::move(e));
        }
    }
    return out;
}

Song loadForeignChart(const ForeignLibrary& lib, const SongInfo& info) {
    if (info.foreignDisc < 0 || info.foreignDisc >= int(lib.discs.size())) return Song{};
    const ForeignLibrary::Entry& e = lib.discs[size_t(info.foreignDisc)];
    const std::vector<uint8_t> midiBytes = entryRawMidi(e, info.foreignSong);
    if (e.kind == ForeignKind::Gh1 && e.gh1) return buildSong(e.gh1->loadChart(info.foreignSong), midiBytes);
    if (e.kind == ForeignKind::Rt80s && e.rt80s) return buildSong(e.rt80s->loadChart(info.foreignSong), midiBytes);
    if (e.kind == ForeignKind::Gh3 && e.gh3) return buildSong(e.gh3->loadChart(info.foreignSong), midiBytes);
    if (e.kind == ForeignKind::Rb1 && e.rb1) return buildSong(e.rb1->loadChart(info.foreignSong), midiBytes);
    return Song{};
}

std::unique_ptr<AudioSource> loadForeignAudio(const ForeignLibrary& lib, const SongInfo& info) {
    if (info.foreignDisc < 0 || info.foreignDisc >= int(lib.discs.size())) return nullptr;
    const ForeignLibrary::Entry& e = lib.discs[size_t(info.foreignDisc)];
    if (e.kind == ForeignKind::Gh1 && e.gh1) {
        auto s = e.gh1->openAudio(info.foreignSong);
        if (!s) return nullptr;
        return std::make_unique<ForeignAudioSource<gd::core::gh1::AudioStream>>(std::move(s));
    }
    if (e.kind == ForeignKind::Rt80s && e.rt80s) {
        auto s = e.rt80s->openAudio(info.foreignSong);
        if (!s) return nullptr;
        return std::make_unique<ForeignAudioSource<gd::core::gh1enc::AudioStream>>(std::move(s));
    }
    if (e.kind == ForeignKind::Gh3 && e.gh3) {
        auto s = e.gh3->openAudio(info.foreignSong);
        if (!s) return nullptr;
        return std::make_unique<ForeignAudioSource<gd::core::gh3::AudioStream>>(std::move(s));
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
    return entryRawMidi(lib.discs[size_t(info.foreignDisc)], info.foreignSong);
}
