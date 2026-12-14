// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "game/foreign_songs.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

#include "data/midi.h"
#include "game/rules.h"
#include "gd/core/gh1enc/reader.h"
#include "gd/core/gh2/reader.h"
#include "gd/core/gh3/reader.h"
#include "gd/core/rb1/reader.h"

namespace {

constexpr int kOutRate = 44100;  // GH1's VGS rate

void putU32(Bytes& b, uint32_t v) {
    b.push_back(uint8_t(v)), b.push_back(uint8_t(v >> 8)), b.push_back(uint8_t(v >> 16)), b.push_back(uint8_t(v >> 24));
}

// Encodes one 28-sample block for channel `ch`, writing 16 bytes to `out`.
// Fast single pass: filter 0 (no prediction, so no cross-block state), a
// per-block shift so the loudest sample uses the nibble's full range. The
// decoder reconstructs s = int16(nibble<<12) >> shift. (Lossy, like GH1's own
// VGS, but quick enough to transcode a whole song at a loading screen.)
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

// Decodes [startFrame, startFrame+count) of a foreign stream, resamples each
// channel to GH1's rate (linear) and PS-ADPCM encodes it into VGS bytes, one
// block per channel per 28-frame step. The VGS starts at startFrame (loop it
// from 0). Templated so it serves any source reader's AudioStream
// (gh2/gh1enc/gh3/rb1).
//
// W12F-11 (#189): it streams, a 64 K-frame chunk at a time: decode, resample,
// encode every whole 28-frame step, carry the rest. It held the whole window
// as float PCM per channel plus its int16 copy (a Rock Band mogg's dozen
// channels over a song with no preview window: hundreds of MB, the Android
// crash). The output is the same bytes. `cancel` (may be null) stops it early
// (empty result).
template <class StreamT>
Bytes transcodeToVgs(StreamT& stream, uint64_t startFrame, uint64_t count, const char* id, const std::atomic<bool>* cancel) {
    const uint64_t t0 = SDL_GetTicksNS();
    const int nch = stream.channels();
    const size_t nchz = size_t(nch);
    const int rate = stream.sampleRate();
    if (nch <= 0 || count == 0 || rate <= 0) return {};
    stream.seek(startFrame);
    const bool same = rate == kOutRate;
    const double ratio = double(rate) / kOutRate;
    const size_t outFrames = same ? size_t(count) : size_t(double(count) / ratio);
    const size_t blocks = (outFrames + 27) / 28;
    Bytes vgs;
    vgs.reserve(0x80 + blocks * nchz * 16);
    for (char ch : {'V', 'g', 'S', '!'}) vgs.push_back(uint8_t(ch));
    putU32(vgs, 2);
    for (int c = 0; c < nch; ++c) putU32(vgs, uint32_t(kOutRate)), putU32(vgs, uint32_t(blocks));
    vgs.resize(0x80, 0);

    const uint64_t kChunk = 1 << 16;
    std::vector<std::vector<float>> in(nchz, std::vector<float>(size_t(kChunk)));
    std::vector<std::vector<int16_t>> stage(nchz);  // resampled, not yet encoded (under 28 + a chunk)
    std::vector<float> prev(nchz, 0.f);             // the last input sample of the previous chunk
    std::vector<float*> ptrs(nchz);
    size_t nextOut = 0;  // the next output frame to resample
    int peak = 0;        // loudest sample across channels (0 = silent transcode, e.g. GH3 without FFmpeg)
    auto emit = [&](bool last) {
        size_t have = stage[0].size(), done = 0;
        for (; done < have && (have - done >= 28 || last); done += 28) {
            const int n = int(std::min<size_t>(28, have - done));
            for (int c = 0; c < nch; ++c) {
                int16_t buf[28] = {};
                std::copy_n(stage[size_t(c)].begin() + std::ptrdiff_t(done), n, buf);
                uint8_t out[16];
                encodeBlock(buf, n, c, out);
                vgs.insert(vgs.end(), out, out + 16);
            }
        }
        for (auto& st : stage) st.erase(st.begin(), st.begin() + std::ptrdiff_t(done));
    };
    auto toS16 = [&](float v) {
        const int16_t s = int16_t(std::clamp(v, -1.f, 1.f) * 32767.f);
        peak = std::max(peak, std::abs(int(s)));
        return s;
    };
    for (uint64_t base = 0; base < count; base += kChunk) {
        if (cancel && *cancel) return {};
        const size_t n = size_t(std::min<uint64_t>(kChunk, count - base));
        for (size_t c = 0; c < nchz; ++c) {
            std::fill_n(in[c].begin(), n, 0.f);  // what does not decode stays silent
            ptrs[c] = in[c].data();
        }
        stream.decode(ptrs.data(), int(n));
        const bool lastChunk = base + n == count;
        for (size_t c = 0; c < nchz; ++c) {
            const float* x = in[c].data();
            std::vector<int16_t>& st = stage[c];
            size_t t = nextOut;
            if (same) {
                for (size_t i = 0; i < n; ++i) st.push_back(toS16(x[i]));
                t += n;
            } else {
                // in[i] at absolute index base + i; index base - 1 is prev[c].
                auto at = [&](uint64_t i) { return i < base ? prev[c] : x[size_t(i - base)]; };
                for (; t < outFrames; ++t) {
                    const double sp = double(t) * ratio;
                    const uint64_t i0 = uint64_t(sp);
                    if (i0 + 1 >= base + n && !(lastChunk && i0 + 1 >= count)) break;  // needs the next chunk
                    const double frac = sp - double(i0);
                    const float a = at(i0), b = i0 + 1 < count ? at(i0 + 1) : a;
                    st.push_back(toS16(a + float(frac) * (b - a)));
                }
            }
            prev[c] = x[n - 1];
            if (c + 1 == nchz) nextOut = t;
        }
        emit(lastChunk);
    }
    SDL_Log("additive: transcoded %s (%d ch, %d Hz -> %d Hz, %zu KB VGS, peak %.3f) in %.0f ms", id, nch, rate, kOutRate,
            vgs.size() / 1024, double(peak) / 32767.0, double(SDL_GetTicksNS() - t0) / 1e6);
    return vgs;
}

// Builds a GH1 SongInfo per song on a source disc. Every source GH1 hosts
// (gh2/gh1enc/gh3/rb1) stores `vols` in decibels (GH1 uses a linear gain), so
// the conversion is the same for all: linear = 10^(dB/20). Templated over the
// reader's Disc type.
template <class DiscT>
void appendSongs(const DiscT& disc, int discIdx, const char* prefix, const char* label, std::vector<SongInfo>& out) {
    const auto& songs = disc.songs();
    for (int j = 0; j < int(songs.size()); ++j) {
        const auto& m = songs[size_t(j)];
        SongInfo info;
        info.id = std::string(prefix) + m.id;
        info.name = m.name;
        info.artist = m.artist;
        info.animTempo = m.animTempo;
        info.previewStartMs = m.previewStartMs;
        info.previewEndMs = m.previewEndMs;
        info.foreignDisc = discIdx;
        info.foreignSong = j;
        info.foreignLabel = label;
        info.pans = m.pans;
        info.cores = m.cores;
        info.vols.resize(m.vols.size());  // source vols are dB; GH1 uses linear gain
        for (size_t c = 0; c < m.vols.size(); ++c) info.vols[c] = std::pow(10.f, m.vols[c] / 20.f);
        out.push_back(std::move(info));
    }
}

// Builds a GH1 Song from a source reader's disc: source-accurate guitar gems
// from the reader's NeutralChart, plus the tempo map from the shared MIDI
// parsed by GH1's own parser (so the on-stage band animates as for a native
// song). Templated over the reader's Disc type.
template <class DiscT>
Song chartFromDisc(const DiscT& disc, int songIdx) {
    Song song;
    const auto nc = disc.loadChart(songIdx);
    // The tempo map (tick <-> ms) must always be built: a source without a
    // performance MIDI (GH3's charts are ms-based QB, so rawMidi is empty)
    // otherwise leaves song.tempo default-constructed with no tempo points, and
    // TempoMap::msToTick then dereferences an empty vector (SP poll, venue
    // beats). build() of an empty MidiFile seeds the safe default 120 BPM / 4-4
    // map, and the source's gems already carry absolute ms, so note timing is
    // exact; only a MIDI-less source's venue beat grid is the generic default.
    MidiFile midi;  // default (empty) -> the 120 BPM / 4-4 fallback map
    try {
        const Bytes raw = disc.rawMidi(songIdx);
        if (!raw.empty()) midi = parseMidi(raw);
    } catch (...) {
    }
    song.tempo.build(midi);
    for (size_t d = 0; d < nc.difficulties.size() && d < size_t(kDifficultyCount); ++d) {
        Chart& c = song.charts[d];
        c.gems.reserve(nc.difficulties[d].gems.size());
        for (const auto& g : nc.difficulties[d].gems)
            c.gems.push_back({g.ms, g.tick, g.durationMs, g.durationTicks, g.frets, g.hopo, g.noSustain, g.players, g.phrase});
        for (const auto& p : nc.difficulties[d].phrases)
            c.phrases.push_back({p.startTick, p.endTick, p.firstGem, p.lastGem});
    }
    for (const auto& b : nc.beats) song.beats.push_back({b.ms, b.measure});
    song.endMs = nc.endMs;
    return song;
}

// Wraps a source reader's AudioStream (gh2/gh1enc/gh3/rb1 all share the same
// channels()/sampleRate()/lengthFrames()/decode()/seek() shape) as a PcmSource
// GH1's VgsStream streams and resamples on the audio thread. Templated over the
// reader's AudioStream type (one per namespace).
template <class ReaderStream>
struct ReaderPcmSource : PcmSource {
    std::unique_ptr<ReaderStream> s;
    explicit ReaderPcmSource(std::unique_ptr<ReaderStream> stream) : s(std::move(stream)) {}
    int channels() const override { return s->channels(); }
    int sampleRate() const override { return s->sampleRate(); }
    uint64_t lengthFrames() const override { return s->lengthFrames(); }
    void decode(float* const* out, int frames) override { s->decode(out, frames); }
    void seek(uint64_t frame) override { s->seek(frame); }
};

// A silent source of a fixed length: a foreign song whose audio cannot be
// decoded in this build (e.g. GH3's XMA with no FFmpeg) still loads and plays to
// completion in silence rather than failing or hanging.
struct SilentPcmSource : PcmSource {
    int ch;
    int rate;
    uint64_t frames;
    SilentPcmSource(int channels, int sampleRate, uint64_t len) : ch(channels), rate(sampleRate), frames(len) {}
    int channels() const override { return ch; }
    int sampleRate() const override { return rate; }
    uint64_t lengthFrames() const override { return frames; }
    void decode(float* const* out, int n) override {
        for (int c = 0; c < ch; ++c)
            for (int i = 0; i < n; ++i) out[c][i] = 0.f;
    }
    void seek(uint64_t) override {}
};

// Builds a PcmSource (ReaderPcmSource if the stream opened) or nullptr to let
// the caller fall back to silence.
template <class StreamPtr>
std::unique_ptr<PcmSource> wrapStream(StreamPtr stream) {
    if (!stream) return nullptr;
    using Elem = typename StreamPtr::element_type;
    return std::make_unique<ReaderPcmSource<Elem>>(std::move(stream));
}

}  // namespace

std::vector<SongInfo> openForeignSongs(const std::vector<std::pair<std::string, std::string>>& extra, ForeignLibrary& lib) {
    std::vector<SongInfo> out;
    for (const auto& [gameId, path] : extra) {
        const int discIdx = int(lib.discs.size());
        if (gameId == "gd-game-02") {  // Guitar Hero 2
            auto disc = gd::core::gh2::Disc::open(path);
            if (!disc) continue;
            appendSongs(*disc, discIdx, "gh2_", "Guitar Hero II", out);
            lib.discs.push_back({ForeignEntry::Kind::Gh2, std::move(disc), nullptr, nullptr, nullptr});
        } else if (gameId == "gd-game-03") {  // Guitar Hero Encore: Rocks the 80s
            auto disc = gd::core::gh1enc::Disc::open(path);
            if (!disc) continue;
            appendSongs(*disc, discIdx, "rt80s_", "Rocks the 80s", out);
            lib.discs.push_back({ForeignEntry::Kind::Rt80s, nullptr, std::move(disc), nullptr, nullptr});
        } else if (gameId == "gd-game-04") {  // Guitar Hero III: Legends of Rock
            auto disc = gd::core::gh3::Disc::open(path);
            if (!disc) continue;
            appendSongs(*disc, discIdx, "gh3_", "Guitar Hero III", out);
            lib.discs.push_back({ForeignEntry::Kind::Gh3, nullptr, nullptr, std::move(disc), nullptr});
        } else if (gameId == "gd-game-05") {  // Rock Band 1
            auto disc = gd::core::rb1::Disc::open(path);
            if (!disc) continue;
            appendSongs(*disc, discIdx, "rb1_", "Rock Band", out);
            lib.discs.push_back({ForeignEntry::Kind::Rb1, nullptr, nullptr, nullptr, std::move(disc)});
        }
    }
    return out;
}

Song loadForeignChart(const ForeignLibrary& lib, const SongInfo& info) {
    if (info.foreignDisc < 0 || info.foreignDisc >= int(lib.discs.size())) return {};
    const ForeignEntry& e = lib.discs[size_t(info.foreignDisc)];
    switch (e.kind) {
        case ForeignEntry::Kind::Gh2:
            return chartFromDisc(*e.gh2, info.foreignSong);
        case ForeignEntry::Kind::Rt80s:
            return chartFromDisc(*e.gh1enc, info.foreignSong);
        case ForeignEntry::Kind::Gh3:
            return chartFromDisc(*e.gh3, info.foreignSong);
        case ForeignEntry::Kind::Rb1:
            return chartFromDisc(*e.rb1, info.foreignSong);
    }
    return {};
}

std::unique_ptr<PcmSource> openForeignAudioSource(const ForeignLibrary& lib, const SongInfo& info, float fallbackMs) {
    if (info.foreignDisc < 0 || info.foreignDisc >= int(lib.discs.size())) return nullptr;
    const ForeignEntry& e = lib.discs[size_t(info.foreignDisc)];
    std::unique_ptr<PcmSource> src;
    switch (e.kind) {
        case ForeignEntry::Kind::Gh2:
            src = wrapStream(e.gh2->openAudio(info.foreignSong));
            break;
        case ForeignEntry::Kind::Rt80s:
            src = wrapStream(e.gh1enc->openAudio(info.foreignSong));
            break;
        case ForeignEntry::Kind::Gh3:
            src = wrapStream(e.gh3->openAudio(info.foreignSong));
            break;
        case ForeignEntry::Kind::Rb1:
            src = wrapStream(e.rb1->openAudio(info.foreignSong));
            break;
    }
    if (src) return src;
    // No decodable audio (e.g. GH3 XMA with no FFmpeg): play silently to the end
    // of the chart so the song still loads and completes — a freeze is the bug,
    // silence is acceptable. Match the track count to the song's mix (pans/cores)
    // so the mixer's per-channel setup stays consistent.
    int ch = int(info.pans.size());
    if (ch <= 0) ch = int(info.cores.size());
    if (ch <= 0) ch = 2;
    const uint64_t frames = uint64_t(double(std::max(0.f, fallbackMs)) * 44100.0 / 1000.0) + 1;
    SDL_Log("additive: %s has no decodable audio in this build; playing silently (%d ch, %.0f ms)", info.id.c_str(), ch, double(fallbackMs));
    return std::make_unique<SilentPcmSource>(ch, 44100, frames);
}

Bytes loadForeignVgs(const ForeignLibrary& lib, const SongInfo& info) {
    return loadForeignVgsWindow(lib, info, 0, 0);  // 0,0 = the whole song
}

Bytes loadForeignVgsWindow(const ForeignLibrary& lib, const SongInfo& info, float startMs, float endMs, float maxMs, float* lengthMs,
                           const std::atomic<bool>* cancel) {
    if (lengthMs) *lengthMs = 0;
    if (info.foreignDisc < 0 || info.foreignDisc >= int(lib.discs.size())) return {};
    const ForeignEntry& e = lib.discs[size_t(info.foreignDisc)];
    auto window = [&](auto stream) -> Bytes {
        if (!stream || (cancel && *cancel)) return {};
        const uint64_t total = stream->lengthFrames();
        const double rate = stream->sampleRate();
        uint64_t start = 0, end = total;
        if (!(endMs <= startMs && startMs <= 0)) {
            start = uint64_t(std::max(0.f, startMs) * rate / 1000.0);
            end = endMs > startMs ? uint64_t(double(endMs) * rate / 1000.0) : total;
            if (total) {
                start = std::min(start, total);
                end = std::min(std::max(end, start + 1), total);
            }
        }
        if (maxMs > 0 && rate > 0) end = std::min(end, start + uint64_t(double(maxMs) * rate / 1000.0));
        if (end <= start) return {};
        Bytes vgs = transcodeToVgs(*stream, start, end - start, info.id.c_str(), cancel);
        if (lengthMs && !vgs.empty()) *lengthMs = float(double(end - start) * 1000.0 / rate);
        return vgs;
    };
    switch (e.kind) {
        case ForeignEntry::Kind::Gh2:
            return window(e.gh2->openAudio(info.foreignSong));
        case ForeignEntry::Kind::Rt80s:
            return window(e.gh1enc->openAudio(info.foreignSong));
        case ForeignEntry::Kind::Gh3:
            return window(e.gh3->openAudio(info.foreignSong));
        case ForeignEntry::Kind::Rb1:
            return window(e.rb1->openAudio(info.foreignSong));
    }
    return {};
}
