// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "game/foreign_songs.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "data/midi.h"
#include "game/chart.h"
#include "gd/core/gh1/reader.h"
#include "gd/core/gh2/reader.h"
#include "gd/core/gh3/reader.h"
#include "gd/core/rb1/reader.h"

namespace {

constexpr int kOutRate = 44100;  // Rocks the 80s's VGS rate

void putU32(Bytes& b, uint32_t v) {
    b.push_back(uint8_t(v)), b.push_back(uint8_t(v >> 8)), b.push_back(uint8_t(v >> 16)), b.push_back(uint8_t(v >> 24));
}

// Encodes one 28-sample block for channel `ch`, writing 16 bytes to `out`.
// Fast single pass (the gd-game-01 host encoder): filter 0 (no prediction, so
// no cross-block state), a per-block shift so the loudest sample uses the
// nibble's full range. The decoder reconstructs s = int16(nibble<<12) >> shift.
void encodeBlock(const int16_t* s, int n, int ch, uint8_t out[16]) {
    int maxAbs = 1;
    for (int i = 0; i < n; ++i) maxAbs = std::max(maxAbs, std::abs(int(s[i])));
    int shift = 0;
    for (int sh = 12; sh >= 0; --sh)  // the largest shift (finest step) that does not clip the nibble
        if ((maxAbs >> (12 - sh)) <= 7) {
            shift = sh;
            break;
        }
    const int d = 12 - shift;
    for (int i = 0; i < 16; ++i) out[i] = 0;
    out[0] = uint8_t(shift);  // filter 0
    out[1] = uint8_t(ch & 0x7F);
    for (int i = 0; i < 28; ++i) {
        const int sample = i < n ? s[i] : 0;
        const int q = std::clamp(d > 0 ? (sample + (1 << (d - 1))) >> d : sample, -8, 7);
        out[2 + i / 2] |= uint8_t((q & 0x0F) << ((i & 1) * 4));
    }
}

// Linear resample one channel from srcRate to kOutRate.
std::vector<int16_t> resample(const std::vector<float>& in, int srcRate) {
    if (in.empty()) return {};
    if (srcRate == kOutRate) {
        std::vector<int16_t> out(in.size());
        for (size_t i = 0; i < in.size(); ++i) out[i] = int16_t(std::clamp(in[i], -1.f, 1.f) * 32767.f);
        return out;
    }
    const double ratio = double(srcRate) / kOutRate;
    const size_t outN = size_t(double(in.size()) / ratio);
    std::vector<int16_t> out(outN);
    for (size_t t = 0; t < outN; ++t) {
        const double sp = double(t) * ratio;
        const size_t i0 = size_t(sp);
        const double frac = sp - double(i0);
        const float a = in[i0], b = i0 + 1 < in.size() ? in[i0 + 1] : a;
        out[t] = int16_t(std::clamp(a + float(frac) * (b - a), -1.f, 1.f) * 32767.f);
    }
    return out;
}

// Decodes [startFrame, startFrame+count) of a foreign stream, resamples each
// channel to Rocks the 80s's rate and PS-ADPCM encodes it into VGS bytes, one
// block per channel per 28-frame step. The VGS starts at startFrame (loop it
// from 0). Templated so it serves any source reader's AudioStream.
template <class StreamT>
Bytes transcodeToVgs(StreamT& stream, uint64_t startFrame, uint64_t count, const char* id) {
    const uint64_t t0 = SDL_GetTicksNS();
    const int nch = stream.channels();
    const size_t nchz = size_t(nch);
    const int rate = stream.sampleRate();
    if (nch <= 0 || count == 0) return {};
    stream.seek(startFrame);
    std::vector<std::vector<float>> pcm(nchz);
    for (auto& v : pcm) v.assign(size_t(count), 0.f);
    {
        std::vector<float*> ptrs(nchz);
        const uint64_t kChunk = 1 << 16;
        for (uint64_t pos = 0; pos < count; pos += kChunk) {
            const int want = int(std::min<uint64_t>(kChunk, count - pos));
            for (int c = 0; c < nch; ++c) ptrs[size_t(c)] = pcm[size_t(c)].data() + pos;
            stream.decode(ptrs.data(), want);
        }
    }
    std::vector<std::vector<int16_t>> res(nchz);
    size_t outFrames = 0;
    for (int c = 0; c < nch; ++c) {
        res[size_t(c)] = resample(pcm[size_t(c)], rate);
        outFrames = std::max(outFrames, res[size_t(c)].size());
    }
    pcm.clear();
    pcm.shrink_to_fit();
    const size_t blocks = (outFrames + 27) / 28;
    Bytes vgs;
    vgs.reserve(0x80 + blocks * size_t(nch) * 16);
    for (char ch : {'V', 'g', 'S', '!'}) vgs.push_back(uint8_t(ch));
    putU32(vgs, 2);
    for (int c = 0; c < nch; ++c) putU32(vgs, uint32_t(kOutRate)), putU32(vgs, uint32_t(blocks));
    vgs.resize(0x80, 0);
    for (size_t blk = 0; blk < blocks; ++blk) {
        for (int c = 0; c < nch; ++c) {
            const auto& r = res[size_t(c)];
            int16_t buf[28] = {};
            const size_t base = blk * 28;
            int n = 0;
            for (; n < 28 && base + size_t(n) < r.size(); ++n) buf[n] = r[base + size_t(n)];
            uint8_t out[16];
            encodeBlock(buf, n, c, out);
            vgs.insert(vgs.end(), out, out + 16);
        }
    }
    SDL_Log("additive: transcoded %s (%d ch, %d Hz -> %d Hz, %zu KB VGS) in %.0f ms", id, nch, rate, kOutRate,
            vgs.size() / 1024, double(SDL_GetTicksNS() - t0) / 1e6);
    return vgs;
}

// Builds a Rocks the 80s Song from a source reader's disc: source-accurate
// guitar gems from the reader's NeutralChart, plus the band / venue animation
// and tempo map from the shared MIDI parsed by Rocks the 80s's own buildSong.
// Best effort — a song whose MIDI cannot be parsed still plays, without the band.
template <class DiscT>
Song chartFromDisc(const DiscT& disc, int songIdx) {
    Song song;
    const auto nc = disc.loadChart(songIdx);
    bool builtTempo = false;
    try {
        const std::vector<uint8_t> midiBytes = disc.rawMidi(songIdx);
        if (!midiBytes.empty()) {
            const MidiFile midi = parseMidi(midiBytes);
            Song full = buildSong(midi, 170);  // Rocks the 80s's default hopo_threshold
            song.tempo = std::move(full.tempo);
            song.venueNotes = std::move(full.venueNotes);
            song.events = std::move(full.events);
            song.bigNotes = full.bigNotes;
            builtTempo = true;
        }
    } catch (...) {
    }
    // A default-constructed TempoMap has no entries, so msToTick / tickToMs (the
    // Star-Power poll, the track view) would dereference an empty vector and
    // crash. A source whose chart is ms-based and ships no performance MIDI (GH3:
    // rawMidi() is empty), or whose MIDI could not be parsed, lands here: give it
    // an identity tempo map (1 tick == 1 ms) so its ms-based gems and beats stay
    // consistent. 480000 us/beat at 480 ticks/beat is exactly 1 ms per tick.
    if (!builtTempo) {
        MidiFile identity;
        identity.division = 480;
        MidiTrack t0;
        MidiEvent tempoEv;
        tempoEv.tick = 0;
        tempoEv.status = 0xFF;
        tempoEv.data1 = 0x51;  // set-tempo meta event
        tempoEv.text = std::string("\x07\x53\x00", 3);  // 0x075300 = 480000 us/beat
        t0.events.push_back(tempoEv);
        identity.tracks.push_back(std::move(t0));
        song.tempo.build(identity);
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

// Rotating native performance venues for foreign songs (config/gh2.dta's
// venues, minus "battle", which frames no band). See venues::names().
const std::string& rotateVenue(size_t j) {
    static const std::vector<std::string> kVenues = {"small1", "small2", "theatre", "fest", "arena"};
    return kVenues[j % kVenues.size()];
}

// Fills a native SongAudio from a source song. `volsLinear` converts a linear
// gain to Rocks the 80s's dB; otherwise the vols are already dB.
void fillAudio(SongAudio& a, const std::vector<float>& pans, const std::vector<float>& vols, const std::vector<int>& cores,
               const std::map<std::string, std::vector<int>>& tracks, bool volsLinear) {
    a.pans = pans;
    a.cores = cores;
    a.vols.resize(vols.size());
    for (size_t c = 0; c < vols.size(); ++c)
        a.vols[c] = volsLinear ? 20.f * std::log10(std::max(1e-4f, vols[c])) : vols[c];
    if (!tracks.empty()) {
        a.tracks = tracks;
    } else {
        // No instrument->channel map (gd-game-01 does not expose one): the core
        // (guitar) channels are the player's part, muted on a miss.
        std::vector<int> guitar;
        for (size_t c = 0; c < cores.size(); ++c)
            if (cores[c] == 1) guitar.push_back(int(c));
        if (!guitar.empty()) a.tracks["guitar"] = guitar;
    }
}

}  // namespace

std::vector<SongInfo> openForeignSongs(const std::vector<std::pair<std::string, std::string>>& extra, ForeignLibrary& lib) {
    std::vector<SongInfo> out;
    size_t rotate = 0;
    for (const auto& [gameId, path] : extra) {
        if (gameId == "gd-game-01") {  // Guitar Hero 1
            auto disc = gd::core::gh1::Disc::open(path);
            if (!disc) continue;
            const int discIdx = int(lib.discs.size());
            const auto& songs = disc->songs();
            for (int j = 0; j < int(songs.size()); ++j) {
                const gd::core::gh1::SongMeta& m = songs[size_t(j)];
                SongInfo info;
                info.id = "gh1_" + m.id;
                info.name = m.name;
                info.artist = m.artist;
                info.animTempo = m.animTempo;
                info.previewStartMs = m.previewStartMs;
                info.previewEndMs = m.previewEndMs;
                info.foreignDisc = discIdx;
                info.foreignSong = j;
                info.foreignLabel = "Guitar Hero";
                info.venue = rotateVenue(rotate++);
                fillAudio(info.audio, m.pans, m.vols, m.cores, {}, /*volsLinear=*/true);  // GH1 vols are linear
                out.push_back(std::move(info));
            }
            lib.discs.push_back({ForeignEntry::Kind::Gh1, std::move(disc), nullptr, nullptr, nullptr});
        } else if (gameId == "gd-game-02") {  // Guitar Hero 2
            auto disc = gd::core::gh2::Disc::open(path);
            if (!disc) continue;
            const int discIdx = int(lib.discs.size());
            const auto& songs = disc->songs();
            for (int j = 0; j < int(songs.size()); ++j) {
                const gd::core::gh2::SongMeta& m = songs[size_t(j)];
                SongInfo info;
                info.id = "gh2_" + m.id;
                info.name = m.name;
                info.artist = m.artist;
                info.animTempo = m.animTempo;
                info.previewStartMs = m.previewStartMs;
                info.previewEndMs = m.previewEndMs;
                info.foreignDisc = discIdx;
                info.foreignSong = j;
                info.foreignLabel = "Guitar Hero II";
                info.venue = rotateVenue(rotate++);
                fillAudio(info.audio, m.pans, m.vols, m.cores, m.tracks, /*volsLinear=*/false);  // GH2 vols are dB
                out.push_back(std::move(info));
            }
            lib.discs.push_back({ForeignEntry::Kind::Gh2, nullptr, std::move(disc), nullptr, nullptr});
        } else if (gameId == "gd-game-04") {  // Guitar Hero III: Legends of Rock
            auto disc = gd::core::gh3::Disc::open(path);
            if (!disc) continue;
            const int discIdx = int(lib.discs.size());
            const auto& songs = disc->songs();
            for (int j = 0; j < int(songs.size()); ++j) {
                const gd::core::gh3::SongMeta& m = songs[size_t(j)];
                SongInfo info;
                info.id = "gh3_" + m.id;
                info.name = m.name;
                info.artist = m.artist;
                info.animTempo = m.animTempo;
                info.previewStartMs = m.previewStartMs;
                info.previewEndMs = m.previewEndMs;
                info.foreignDisc = discIdx;
                info.foreignSong = j;
                info.foreignLabel = "Guitar Hero III";
                info.venue = rotateVenue(rotate++);
                fillAudio(info.audio, m.pans, m.vols, m.cores, m.tracks, /*volsLinear=*/false);  // GH3 vols are dB
                out.push_back(std::move(info));
            }
            lib.discs.push_back({ForeignEntry::Kind::Gh3, nullptr, nullptr, std::move(disc), nullptr});
        } else if (gameId == "gd-game-05") {  // Rock Band 1
            auto disc = gd::core::rb1::Disc::open(path);
            if (!disc) continue;
            const int discIdx = int(lib.discs.size());
            const auto& songs = disc->songs();
            for (int j = 0; j < int(songs.size()); ++j) {
                const gd::core::rb1::SongMeta& m = songs[size_t(j)];
                SongInfo info;
                info.id = "rb1_" + m.id;
                info.name = m.name;
                info.artist = m.artist;
                info.animTempo = m.animTempo;
                info.previewStartMs = m.previewStartMs;
                info.previewEndMs = m.previewEndMs;
                info.foreignDisc = discIdx;
                info.foreignSong = j;
                info.foreignLabel = "Rock Band";
                info.venue = rotateVenue(rotate++);
                fillAudio(info.audio, m.pans, m.vols, m.cores, m.tracks, /*volsLinear=*/false);  // Rock Band vols are dB
                out.push_back(std::move(info));
            }
            lib.discs.push_back({ForeignEntry::Kind::Rb1, nullptr, nullptr, nullptr, std::move(disc)});
        }
        // Pool: gd-game-01 (GH1), gd-game-02 (GH2), gd-game-04 (GH3), gd-game-05 (Rock Band 1).
    }
    return out;
}

Song loadForeignChart(const ForeignLibrary& lib, const SongInfo& info) {
    if (info.foreignDisc < 0 || info.foreignDisc >= int(lib.discs.size())) return {};
    const ForeignEntry& e = lib.discs[size_t(info.foreignDisc)];
    switch (e.kind) {
        case ForeignEntry::Kind::Gh1:
            return chartFromDisc(*e.gh1, info.foreignSong);
        case ForeignEntry::Kind::Gh2:
            return chartFromDisc(*e.gh2, info.foreignSong);
        case ForeignEntry::Kind::Gh3:
            return chartFromDisc(*e.gh3, info.foreignSong);
        case ForeignEntry::Kind::Rb1:
            return chartFromDisc(*e.rb1, info.foreignSong);
    }
    return {};
}

Bytes loadForeignVgs(const ForeignLibrary& lib, const SongInfo& info) {
    return loadForeignVgsWindow(lib, info, 0, 0);  // 0,0 = the whole song
}

Bytes loadForeignVgsWindow(const ForeignLibrary& lib, const SongInfo& info, float startMs, float endMs) {
    if (info.foreignDisc < 0 || info.foreignDisc >= int(lib.discs.size())) return {};
    const ForeignEntry& e = lib.discs[size_t(info.foreignDisc)];
    auto window = [&](auto stream) -> Bytes {
        if (!stream) return {};
        const uint64_t total = stream->lengthFrames();
        if (endMs <= startMs && startMs <= 0) return transcodeToVgs(*stream, 0, total, info.id.c_str());
        const double rate = stream->sampleRate();
        uint64_t start = uint64_t(std::max(0.f, startMs) * rate / 1000.0);
        uint64_t end = endMs > startMs ? uint64_t(double(endMs) * rate / 1000.0) : total;
        if (total) {
            start = std::min(start, total);
            end = std::min(std::max(end, start + 1), total);
        }
        if (end <= start) return {};
        return transcodeToVgs(*stream, start, end - start, info.id.c_str());
    };
    switch (e.kind) {
        case ForeignEntry::Kind::Gh1:
            return window(e.gh1->openAudio(info.foreignSong));
        case ForeignEntry::Kind::Gh2:
            return window(e.gh2->openAudio(info.foreignSong));
        case ForeignEntry::Kind::Gh3:
            return window(e.gh3->openAudio(info.foreignSong));
        case ForeignEntry::Kind::Rb1:
            return window(e.rb1->openAudio(info.foreignSong));
    }
    return {};
}

std::vector<uint8_t> loadForeignMidi(const ForeignLibrary& lib, const SongInfo& info) {
    if (info.foreignDisc < 0 || info.foreignDisc >= int(lib.discs.size())) return {};
    const ForeignEntry& e = lib.discs[size_t(info.foreignDisc)];
    try {
        switch (e.kind) {
            case ForeignEntry::Kind::Gh1:
                return e.gh1->rawMidi(info.foreignSong);
            case ForeignEntry::Kind::Gh2:
                return e.gh2->rawMidi(info.foreignSong);
            case ForeignEntry::Kind::Gh3:
                return e.gh3->rawMidi(info.foreignSong);
            case ForeignEntry::Kind::Rb1:
                return e.rb1->rawMidi(info.foreignSong);
        }
    } catch (...) {
    }
    return {};
}
