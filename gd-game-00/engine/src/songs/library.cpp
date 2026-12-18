// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// The song library: a worker thread opens the player's discs with
// gd-engine-core's readers and lists their songs; openAudio() mixes a song's
// channels (every stem) down to stereo with the song's own pans and volumes.
#include "songs/library.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <thread>

#include "app/registry.h"
#include "audio/pitch_bend.h"
#include "game/chart_build.h"
#include "game/midi.h"
#include "gd/core/gh1/reader.h"
#include "gd/core/gh1enc/reader.h"
#include "gd/core/gh2/reader.h"
#include "gd/core/gh3/reader.h"
#include "gd/core/rb1/reader.h"

namespace gd00 {

namespace {

// One opened disc, kept for the whole run. The readers are not documented as
// thread-safe: every call into a disc (and its streams) holds `m`.
struct DiscSrc {
    std::string gameId, path;
    std::mutex m;
    std::unique_ptr<gd::core::gh1::Disc> gh1;
    std::unique_ptr<gd::core::gh1enc::Disc> gh1enc;
    std::unique_ptr<gd::core::gh2::Disc> gh2;
    std::unique_ptr<gd::core::gh3::Disc> gh3;
    std::unique_ptr<gd::core::rb1::Disc> rb1;
};

// The readers' AudioStreams share a shape but not a base class.
struct CoreStream {
    virtual ~CoreStream() = default;
    virtual int channels() const = 0;
    virtual int sampleRate() const = 0;
    virtual uint64_t lengthFrames() const = 0;
    virtual void decode(float* const* out, int frames) = 0;
    virtual void seek(uint64_t frame) = 0;
};
template <class T>
struct CoreStreamT : CoreStream {
    std::unique_ptr<T> s;
    explicit CoreStreamT(std::unique_ptr<T> p) : s(std::move(p)) {}
    int channels() const override { return s->channels(); }
    int sampleRate() const override { return s->sampleRate(); }
    uint64_t lengthFrames() const override { return s->lengthFrames(); }
    void decode(float* const* out, int frames) override { s->decode(out, frames); }
    void seek(uint64_t frame) override { s->seek(frame); }
};
template <class T>
std::unique_ptr<CoreStream> wrap(std::unique_ptr<T> p) {
    if (!p) return nullptr;
    return std::make_unique<CoreStreamT<T>>(std::move(p));
}

// A song's channels summed to stereo: gains per channel from the song's
// vols (dB, or linear for GH1) and pans (-1 .. 1, linear pan law: the centre
// plays fully on both sides, as the Harmonix games mix).
class MixedAudio : public SongAudio {
public:
    MixedAudio(std::shared_ptr<DiscSrc> disc, std::unique_ptr<CoreStream> s, std::vector<float> gl, std::vector<float> gr)
        : disc_(std::move(disc)), s_(std::move(s)), gl_(std::move(gl)), gr_(std::move(gr)) {
        nch_ = s_->channels();
        rate_ = s_->sampleRate();
        len_ = s_->lengthFrames();
        bufs_.assign(size_t(nch_), std::vector<float>(kChunk));
        ptrs_.resize(size_t(nch_));
    }
    ~MixedAudio() override {
        std::lock_guard<std::mutex> lk(disc_->m);
        s_.reset();
    }
    int sampleRate() const override { return rate_; }
    double duration() const override { return rate_ > 0 ? double(len_) / rate_ : 0; }
    int read(float* stereo, int frames) override {
        int done = 0;
        std::lock_guard<std::mutex> lk(disc_->m);
        while (done < frames) {
            if (len_ && pos_ >= len_) break;
            int n = std::min(frames - done, kChunk);
            if (len_) n = int(std::min<uint64_t>(uint64_t(n), len_ - pos_));
            for (int c = 0; c < nch_; ++c) {
                std::fill_n(bufs_[size_t(c)].begin(), n, 0.f);
                ptrs_[size_t(c)] = bufs_[size_t(c)].data();
            }
            s_->decode(ptrs_.data(), n);
            float* o = stereo + size_t(done) * 2;
            std::fill_n(o, size_t(n) * 2, 0.f);
            for (int c = 0; c < nch_; ++c) {
                const float l = gl_[size_t(c)], r = gr_[size_t(c)];
                if (l == 0 && r == 0) continue;
                const float* x = bufs_[size_t(c)].data();
                for (int i = 0; i < n; ++i) o[2 * i] += x[i] * l, o[2 * i + 1] += x[i] * r;
            }
            pos_ += uint64_t(n);
            done += n;
        }
        return done;
    }
    bool seek(double seconds) override {
        std::lock_guard<std::mutex> lk(disc_->m);
        uint64_t f = uint64_t(std::max(0.0, seconds) * rate_);
        if (len_) f = std::min(f, len_);
        s_->seek(f);
        pos_ = f;
        return true;
    }

private:
    static constexpr int kChunk = 4096;
    std::shared_ptr<DiscSrc> disc_;
    std::unique_ptr<CoreStream> s_;
    std::vector<float> gl_, gr_;
    std::vector<std::vector<float>> bufs_;
    std::vector<float*> ptrs_;
    int nch_ = 0, rate_ = 0;
    uint64_t len_ = 0, pos_ = 0;
};

template <class Meta>
void gainsFor(const Meta& m, int nch, bool linearVols, std::vector<float>& gl, std::vector<float>& gr) {
    gl.assign(size_t(nch), 0.f);
    gr.assign(size_t(nch), 0.f);
    std::set<int> crowd;
    if constexpr (requires { m.tracks; }) {
        auto it = m.tracks.find("crowd");
        if (it != m.tracks.end()) crowd.insert(it->second.begin(), it->second.end());
    }
    for (int c = 0; c < nch; ++c) {
        if (crowd.count(c)) continue;
        float v = 1.f;
        if (c < int(m.vols.size())) v = linearVols ? m.vols[size_t(c)] : std::pow(10.f, m.vols[size_t(c)] / 20.f);
        float pan;
        if (c < int(m.pans.size())) pan = std::clamp(m.pans[size_t(c)], -1.f, 1.f);
        else pan = nch % 2 == 0 ? (c % 2 ? 1.f : -1.f) : 0.f;  // unknown: stereo pairs
        if (!std::isfinite(v)) v = 1.f;
        gl[size_t(c)] = v * (pan <= 0 ? 1.f : 1.f - pan);
        gr[size_t(c)] = v * (pan >= 0 ? 1.f : 1.f + pan);
    }
}

template <class Disc>
std::unique_ptr<SongAudio> mixOf(const std::shared_ptr<DiscSrc>& src, const Disc& disc, int index, bool linearVols) {
    std::unique_ptr<CoreStream> s;
    std::vector<float> gl, gr;
    {
        std::lock_guard<std::mutex> lk(src->m);
        if (index < 0 || index >= int(disc.songs().size())) return nullptr;
        s = wrap(disc.openAudio(index));
        if (!s || s->channels() <= 0 || s->sampleRate() <= 0) return nullptr;
        gainsFor(disc.songs()[size_t(index)], s->channels(), linearVols, gl, gr);
    }
    return std::make_unique<MixedAudio>(src, std::move(s), std::move(gl), std::move(gr));
}

// Gameplay audio: MixedAudio's mix, each part's channels scaled by that
// part's gain. The gain glides linearly to its target over kRampSec (no
// clicks); targets are atomics, so setPartGain() may come from any thread.
class StemsAudio : public SongStems {
public:
    static constexpr double kRampSec = 0.03;
    StemsAudio(std::shared_ptr<DiscSrc> disc, std::unique_ptr<CoreStream> s, std::vector<float> gl, std::vector<float> gr,
               std::vector<int> partOf)
        : disc_(std::move(disc)), s_(std::move(s)), gl_(std::move(gl)), gr_(std::move(gr)), part_(std::move(partOf)) {
        nch_ = s_->channels();
        rate_ = s_->sampleRate();
        len_ = s_->lengthFrames();
        part_.resize(size_t(nch_), -1);
        bufs_.assign(size_t(nch_), std::vector<float>(kChunk));
        ptrs_.resize(size_t(nch_));
        for (auto& g : ramp_) g.assign(kChunk, 1.f);
        for (int c = 0; c < nch_; ++c)
            if (part_[size_t(c)] >= 0 && part_[size_t(c)] < int(kParts)) has_[size_t(part_[size_t(c)])] = true;
        step_ = float(1.0 / (std::max(1, rate_) * kRampSec));
        for (auto& b : bend_) b.setRate(rate_);
        for (auto& b : bus_) b.assign(size_t(kChunk) * 2, 0.f);
    }
    ~StemsAudio() override {
        std::lock_guard<std::mutex> lk(disc_->m);
        s_.reset();
    }
    int sampleRate() const override { return rate_; }
    double duration() const override { return rate_ > 0 ? double(len_) / rate_ : 0; }
    void setPartGain(Part p, float gain) override {
        if (size_t(p) < kParts) target_[size_t(p)].store(std::isfinite(gain) ? std::clamp(gain, 0.f, 1.f) : 1.f);
    }
    void setPartBend(Part p, float semitones) override {
        if (size_t(p) < kParts) bendTo_[size_t(p)].store(std::isfinite(semitones) ? std::clamp(semitones, -12.f, 0.f) : 0.f);
    }
    bool hasStem(Part p) const override { return size_t(p) < kParts && has_[size_t(p)]; }
    int read(float* stereo, int frames) override {
        int done = 0;
        std::lock_guard<std::mutex> lk(disc_->m);
        while (done < frames) {
            if (len_ && pos_ >= len_) break;
            int n = std::min(frames - done, kChunk);
            if (len_) n = int(std::min<uint64_t>(uint64_t(n), len_ - pos_));
            for (int c = 0; c < nch_; ++c) {
                std::fill_n(bufs_[size_t(c)].begin(), n, 0.f);
                ptrs_[size_t(c)] = bufs_[size_t(c)].data();
            }
            s_->decode(ptrs_.data(), n);
            for (size_t p = 0; p < kParts; ++p) {  // this chunk's per-sample gains
                const float t = target_[p].load();
                float g = cur_[p];
                float* r = ramp_[p].data();
                for (int i = 0; i < n; ++i) {
                    g = g < t ? std::min(t, g + step_) : std::max(t, g - step_);
                    r[i] = g;
                }
                cur_[p] = g;
            }
            float* o = stereo + size_t(done) * 2;
            std::fill_n(o, size_t(n) * 2, 0.f);
            // A part's stem goes through its own bus (the whammy's bend), then joins the mix.
            for (size_t p = 0; p < kParts; ++p)
                if (has_[p]) std::fill_n(bus_[p].begin(), size_t(n) * 2, 0.f);
            for (int c = 0; c < nch_; ++c) {
                const float l = gl_[size_t(c)], r = gr_[size_t(c)];
                if (l == 0 && r == 0) continue;
                const float* x = bufs_[size_t(c)].data();
                const int p = part_[size_t(c)];
                if (p < 0 || p >= int(kParts)) {
                    for (int i = 0; i < n; ++i) o[2 * i] += x[i] * l, o[2 * i + 1] += x[i] * r;
                } else {
                    const float* g = ramp_[size_t(p)].data();
                    float* b = bus_[size_t(p)].data();
                    for (int i = 0; i < n; ++i) b[2 * i] += x[i] * g[i] * l, b[2 * i + 1] += x[i] * g[i] * r;
                }
            }
            for (size_t p = 0; p < kParts; ++p) {
                if (!has_[p]) continue;
                float* b = bus_[p].data();
                bend_[p].process(b, n, bendTo_[p].load());
                for (int i = 0; i < 2 * n; ++i) o[i] += b[i];
            }
            pos_ += uint64_t(n);
            done += n;
        }
        return done;
    }
    bool seek(double seconds) override {
        std::lock_guard<std::mutex> lk(disc_->m);
        uint64_t f = uint64_t(std::max(0.0, seconds) * rate_);
        if (len_) f = std::min(f, len_);
        s_->seek(f);
        pos_ = f;
        return true;
    }

private:
    static constexpr int kChunk = 4096;
    std::shared_ptr<DiscSrc> disc_;
    std::unique_ptr<CoreStream> s_;
    std::vector<float> gl_, gr_;
    std::vector<int> part_;  // per channel: the Part it belongs to, -1 always plays
    std::vector<std::vector<float>> bufs_;
    std::vector<float*> ptrs_;
    std::array<std::vector<float>, kParts> ramp_;
    std::array<std::atomic<float>, kParts> target_{1.f, 1.f, 1.f};
    std::array<float, kParts> cur_{1.f, 1.f, 1.f};
    std::array<bool, kParts> has_{};
    std::array<std::vector<float>, kParts> bus_;  // a part's stereo, this chunk
    std::array<PitchBend, kParts> bend_;
    std::array<std::atomic<float>, kParts> bendTo_{0.f, 0.f, 0.f};
    float step_ = 0;
    int nch_ = 0, rate_ = 0;
    uint64_t len_ = 0, pos_ = 0;
};

// Which part each audio channel belongs to (-1: none, always plays), from the
// song's tracks map: guitar; bass, else rhythm; drum(s). GH1 has no tracks map:
// its guitar is the cores == 1 channels.
template <class Meta>
std::vector<int> stemParts(const Meta& m, int nch) {
    std::vector<int> part(size_t(std::max(0, nch)), -1);
    auto claim = [&](const std::vector<int>& chans, Part p) {
        for (int c : chans)
            if (c >= 0 && c < nch && part[size_t(c)] < 0) part[size_t(c)] = int(p);
    };
    if constexpr (requires { m.tracks; }) {
        auto get = [&](const char* k) -> const std::vector<int>* {
            auto it = m.tracks.find(k);
            return it == m.tracks.end() || it->second.empty() ? nullptr : &it->second;
        };
        if (auto* g = get("guitar")) claim(*g, Part::Guitar);
        if (auto* b = get("bass")) claim(*b, Part::Bass);
        else if (auto* r = get("rhythm")) claim(*r, Part::Bass);
        if (auto* d = get("drum")) claim(*d, Part::Drums);
        else if (auto* d2 = get("drums")) claim(*d2, Part::Drums);
    } else {
        for (int c = 0; c < nch && c < int(m.cores.size()); ++c)
            if (m.cores[size_t(c)] == 1) part[size_t(c)] = int(Part::Guitar);
    }
    return part;
}

template <class Disc>
std::unique_ptr<SongStems> stemsOf(const std::shared_ptr<DiscSrc>& src, const Disc& disc, int index, bool linearVols) {
    std::unique_ptr<CoreStream> s;
    std::vector<float> gl, gr;
    std::vector<int> parts;
    {
        std::lock_guard<std::mutex> lk(src->m);
        if (index < 0 || index >= int(disc.songs().size())) return nullptr;
        s = wrap(disc.openAudio(index));
        if (!s || s->channels() <= 0 || s->sampleRate() <= 0) return nullptr;
        gainsFor(disc.songs()[size_t(index)], s->channels(), linearVols, gl, gr);
        parts = stemParts(disc.songs()[size_t(index)], s->channels());
    }
    return std::make_unique<StemsAudio>(src, std::move(s), std::move(gl), std::move(gr), std::move(parts));
}

// The parts a song lists (SongInfo::parts): guitar always; bass when the
// song has a bass / rhythm stem and its reader's MIDI carries the part
// (GH2, Rocks the 80s, Rock Band); drums on Rock Band.
template <class Meta>
uint8_t partsOf(const Meta& m, const std::string& gameId) {
    uint8_t parts = 1u << unsigned(Part::Guitar);
    if constexpr (requires { m.tracks; }) {
        auto has = [&](const char* k) {
            auto it = m.tracks.find(k);
            return it != m.tracks.end() && !it->second.empty();
        };
        const bool midiBass = gameId == "gd-game-02" || gameId == "gd-game-03" || gameId == "gd-game-05";
        if (midiBass && (has("bass") || has("rhythm"))) parts |= 1u << unsigned(Part::Bass);
        if (gameId == "gd-game-05" && (has("drum") || has("drums"))) parts |= 1u << unsigned(Part::Drums);
    }
    return parts;
}

// The parts a song's MIDI really charts (exact SongInfo::parts): bass from
// PART BASS / PART RHYTHM (GH2, Rocks the 80s) or PART BASS (Rock Band), drums
// from PART DRUMS (Rock Band); a part counts when it has a gem (pitches 60..100).
// False when the MIDI is unreadable (partsOf's guess then stands).
bool midiParts(const std::vector<uint8_t>& bytes, const std::string& gameId, uint8_t& parts) {
    midi::File f;
    if (bytes.empty() || !midi::parse(bytes.data(), bytes.size(), f)) return false;
    auto charted = [&](const char* name) {
        const midi::Track* t = f.track(name);
        if (!t) return false;
        for (const midi::Event& e : t->events)
            if (e.noteOn() && e.d1 >= 60 && e.d1 <= 100 && (e.d1 - 60) % 12 < 5) return true;
        return false;
    };
    const bool rb = gameId == "gd-game-05";
    parts = 1u << unsigned(Part::Guitar);
    if (charted("PART BASS") || (!rb && charted("PART RHYTHM"))) parts |= 1u << unsigned(Part::Bass);
    if (rb && charted("PART DRUMS")) parts |= 1u << unsigned(Part::Drums);
    return true;
}

// A song's chart: the reader's guitar, bass / drums from its MIDI (game/chart_build.h).
template <class Disc>
bool chartOf(DiscSrc& src, const Disc& disc, int index, Chart& out, std::string* error, ChartCheck* check) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    decltype(disc.loadChart(0)) nc;
    std::vector<uint8_t> bytes;
    std::string bassPref = "PART BASS";
    {
        std::lock_guard<std::mutex> lk(src.m);
        if (index < 0 || index >= int(disc.songs().size())) return fail("no such song");
        nc = disc.loadChart(index);
        bytes = disc.rawMidi(index);
        if constexpr (requires { disc.songs()[0].tracks; }) {
            const auto& tr = disc.songs()[size_t(index)].tracks;
            if (!tr.count("bass") && tr.count("rhythm")) bassPref = "PART RHYTHM";
        }
    }
    if (!nc.ok) return fail("the disc's chart could not be read");
    out = {};
    guitarFromNeutral(nc, out);
    const bool rb = src.gameId == "gd-game-05";
    const bool midiBass = rb || src.gameId == "gd-game-02" || src.gameId == "gd-game-03";
    int lo = 0, hi = 0;
    const int hopo = inferHopoThreshold(hopoGaps(nc), &lo, &hi);
    if (check) *check = {}, check->hopoThreshold = hopo, check->hopoLo = lo, check->hopoHi = hi;
    out.source = gameDisplayName(src.gameId) + " chart";
    if (!bytes.empty()) {
        midi::File f;
        std::string why;
        if (midi::parse(bytes.data(), bytes.size(), f, &why)) {
            midi::TempoMap tempo;
            tempo.build(f);
            if (check) checkGuitar(nc, f, tempo, hopo, *check);
            const MidiFlavor flavor = rb ? MidiFlavor::RockBand : MidiFlavor::GuitarHero;
            if (midiBass) {
                const std::string other = bassPref == "PART BASS" ? "PART RHYTHM" : "PART BASS";
                for (const std::string& name : {bassPref, other}) {
                    if (rb && name == "PART RHYTHM") continue;
                    const midi::Track* t = f.track(name);
                    if (!t) continue;
                    buildMidiPart(*t, tempo, flavor, false, hopo, out.tracks[size_t(Part::Bass)]);
                    if (out.has(Part::Bass)) break;
                }
            }
            if (rb)  // the reader drops Rock Band's guitar solos (103): add them from the MIDI
                if (const midi::Track* t = f.track("PART GUITAR")) {
                    std::array<Track, kDifficulties> g;
                    buildMidiPart(*t, tempo, flavor, false, hopo, g);
                    for (size_t d = 0; d < kDifficulties; ++d) out.tracks[size_t(Part::Guitar)][d].solos = g[d].solos;
                }
            if (rb)
                if (const midi::Track* t = f.track("PART DRUMS"))
                    buildMidiPart(*t, tempo, flavor, true, hopo, out.tracks[size_t(Part::Drums)], codaTick(f));
            out.source += " + MIDI";
        } else {
            SDL_Log("gd00: chart: %s: MIDI unreadable (%s): guitar only", src.gameId.c_str(), why.c_str());
        }
    }
    out.length = chartLength(out);
    return true;
}

std::string canonical(const std::string& p) {
    std::error_code ec;
    auto c = std::filesystem::weakly_canonical(std::filesystem::path(p), ec);
    return ec ? p : c.string();
}

}  // namespace

std::vector<std::pair<std::string, std::string>> parseLauncherConfig(const std::string& text) {
    std::vector<std::pair<std::string, std::string>> out;
    std::istringstream in(text);
    std::string line;
    auto trim = [](std::string s) {
        while (!s.empty() && (s.back() == '\r' || s.back() == ' ' || s.back() == '\t')) s.pop_back();
        size_t i = 0;
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
        return s.substr(i);
    };
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line.rfind("iso.", 0) != 0) continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string id = trim(line.substr(4, eq - 4)), path = trim(line.substr(eq + 1));
        if (id.empty() || path.empty()) continue;
        out.emplace_back(id, path);
    }
    return out;
}

std::string launcherConfigPath() {
    char* pref = SDL_GetPrefPath("gd-engine", "gdul");
    if (!pref) return {};
    std::string p = std::string(pref) + "config.txt";
    SDL_free(pref);
    return p;
}

std::string gameDisplayName(const std::string& id) {
    static const std::map<std::string, std::string> names = {
        {"gd-game-01", "Guitar Hero"},
        {"gd-game-02", "Guitar Hero II"},
        {"gd-game-03", "Guitar Hero Encore: Rocks the 80s"},
        {"gd-game-04", "Guitar Hero III: Legends of Rock"},
        {"gd-game-05", "Rock Band"},
    };
    auto it = names.find(id);
    return it == names.end() ? id : it->second;
}

// Rock Band's difficulty tiers: the lowest songs.dtb rank of each tier above
// Warmup, per instrument (Rock Band's published table, the one its song lists
// and the authoring tools use: guitar 139 176 221 267 333 409 ...).
int rbTierOf(int slot, int rank) {
    static const int kTops[SongInfo::DiffSlots][6] = {
        {139, 176, 221, 267, 333, 409},  // guitar
        {135, 181, 228, 293, 364, 436},  // bass
        {124, 151, 178, 242, 345, 448},  // drums
        {132, 175, 218, 279, 353, 427},  // vocals
        {163, 215, 243, 267, 292, 345},  // band
    };
    if (rank <= 0 || slot < 0 || slot >= SongInfo::DiffSlots) return -1;
    int t = 0;
    while (t < 6 && rank >= kTops[slot][t]) ++t;
    return t;
}

const char* rbTierName(int tier) {
    static const char* kNames[7] = {"WARMUP", "APPRENTICE", "SOLID", "MODERATE", "CHALLENGING", "NIGHTMARE", "IMPOSSIBLE"};
    return tier >= 0 && tier < 7 ? kNames[tier] : "";
}

SelfTest tRbTier("songs: Rock Band ranks to tiers", [] {
    return rbTierOf(SongInfo::DiffGuitar, 0) == -1 && rbTierOf(SongInfo::DiffGuitar, 1) == 0 &&
           rbTierOf(SongInfo::DiffGuitar, 139) == 1 && rbTierOf(SongInfo::DiffGuitar, 408) == 5 &&
           rbTierOf(SongInfo::DiffGuitar, 409) == 6 && rbTierOf(SongInfo::DiffDrums, 300) == 4 &&
           std::string(rbTierName(6)) == "IMPOSSIBLE" && std::string(rbTierName(7)).empty();
});

struct SongLibrary::Impl {
    mutable std::mutex m;
    std::vector<SongInfo> songs;
    std::vector<std::shared_ptr<DiscSrc>> discs;
    std::atomic<int> rev{0};
    std::atomic<bool> scanning{false}, quit{false};
    bool started = false;
    std::thread worker;

    // Opens `path` with the reader of `gameId` (every reader in turn when
    // the id is unknown). Returns the opened disc or nullptr.
    std::shared_ptr<DiscSrc> open(const std::string& gameId, const std::string& path) {
        auto d = std::make_shared<DiscSrc>();
        d->path = path;
        auto tryId = [&](const std::string& id) -> bool {
            d->gameId = id;
            if (id == "gd-game-01") return (d->gh1 = gd::core::gh1::Disc::open(path)) != nullptr;
            if (id == "gd-game-02") return (d->gh2 = gd::core::gh2::Disc::open(path)) != nullptr;
            if (id == "gd-game-03") return (d->gh1enc = gd::core::gh1enc::Disc::open(path)) != nullptr;
            if (id == "gd-game-04") return (d->gh3 = gd::core::gh3::Disc::open(path)) != nullptr;
            if (id == "gd-game-05") return (d->rb1 = gd::core::rb1::Disc::open(path)) != nullptr;
            return false;
        };
        try {
            if (!gameId.empty()) return tryId(gameId) ? d : nullptr;
            for (const char* id : {"gd-game-02", "gd-game-04", "gd-game-05", "gd-game-03", "gd-game-01"})
                if (quit) return nullptr;
                else if (tryId(id)) return d;
        } catch (...) {
        }
        return nullptr;
    }

    // The disc and song index of a key (nullptr when unknown).
    std::shared_ptr<DiscSrc> find(const std::string& key, int& index) {
        std::lock_guard<std::mutex> lk(m);
        for (const auto& s : songs)
            if (s.key == key) {
                index = s.songIndex;
                if (s.discIndex >= 0 && s.discIndex < int(discs.size())) return discs[size_t(s.discIndex)];
                return nullptr;
            }
        return nullptr;
    }

    template <class Disc>
    void list(const std::shared_ptr<DiscSrc>& d, int discIndex, const Disc& disc, std::vector<SongInfo>& out) {
        const auto& ss = disc.songs();
        for (size_t i = 0; i < ss.size(); ++i) {
            std::string low = ss[i].id;
            for (char& c : low) c = char(std::tolower((unsigned char)c));
            if (low.find("tutorial") != std::string::npos) continue;  // GH3 lists its lessons as songs
            SongInfo s;
            s.gameId = d->gameId;
            s.key = d->gameId + "/" + ss[i].id;
            s.title = ss[i].name.empty() ? ss[i].id : ss[i].name;
            s.artist = ss[i].artist;
            if constexpr (requires { ss[i].album; ss[i].year; }) s.album = ss[i].album, s.year = ss[i].year;
            // A disc's own album art (SongLibrary::cover), when the reader has some.
            if constexpr (requires { disc.hasAlbumArt(int(i)); }) s.hasDiscArt = disc.hasAlbumArt(int(i));
            s.parts = partsOf(ss[i], d->gameId);
            if (d->gameId == "gd-game-02" || d->gameId == "gd-game-03" || d->gameId == "gd-game-05")
                if constexpr (requires { disc.rawMidi(int(i)); }) midiParts(disc.rawMidi(int(i)), d->gameId, s.parts);
            // The game's own difficulty (SongInfo::rbTier / careerTier).
            if constexpr (requires { ss[i].rank; }) {
                static const char* kInst[SongInfo::DiffSlots] = {"guitar", "bass", "drum", "vocals", "band"};
                for (int k = 0; k < SongInfo::DiffSlots; ++k)
                    if (auto r = ss[i].rank.find(kInst[k]); r != ss[i].rank.end()) s.rbTier[k] = int8_t(rbTierOf(k, r->second));
            }
            if constexpr (requires { ss[i].careerTier; }) s.careerTier = ss[i].careerTier, s.careerTiers = ss[i].careerTiers;
            s.discIndex = discIndex;
            s.songIndex = int(i);
            out.push_back(std::move(s));
        }
    }

    void run(std::vector<std::pair<std::string, std::string>> sources) {
        for (auto& [gameId, path] : sources) {
            if (quit) break;
            const uint64_t t0 = SDL_GetTicks();
            std::error_code ec;
            if (!std::filesystem::exists(path, ec)) {
                SDL_Log("gd00: songs: %s: disc not found (%s)", gameId.empty() ? "disc" : gameId.c_str(), path.c_str());
                continue;
            }
            auto d = open(gameId, path);
            if (!d) {
                SDL_Log("gd00: songs: %s: not a readable disc (%s)", gameId.empty() ? "disc" : gameId.c_str(), path.c_str());
                continue;
            }
            std::vector<SongInfo> found;
            int idx;
            {
                std::lock_guard<std::mutex> lk(m);
                idx = int(discs.size());
            }
            {
                std::lock_guard<std::mutex> lk(d->m);
                if (d->gh1) list(d, idx, *d->gh1, found);
                if (d->gh1enc) list(d, idx, *d->gh1enc, found);
                if (d->gh2) list(d, idx, *d->gh2, found);
                if (d->gh3) list(d, idx, *d->gh3, found);
                if (d->rb1) list(d, idx, *d->rb1, found);
            }
            size_t added = 0, rated = 0;
            for (const auto& s : found) rated += s.hasDifficulty() ? 1 : 0;
            {
                std::lock_guard<std::mutex> lk(m);
                discs.push_back(d);
                std::set<std::string> have;
                for (const auto& s : songs) have.insert(s.key);
                for (auto& s : found)
                    if (have.insert(s.key).second) songs.push_back(std::move(s)), ++added;
            }
            ++rev;
            SDL_Log("gd00: songs: %s (%s): %zu songs (%zu with the game's difficulty) in %llu ms", gameDisplayName(d->gameId).c_str(),
                    path.c_str(), added, rated, (unsigned long long)(SDL_GetTicks() - t0));
        }
        scanning = false;
        ++rev;
    }
};

SongLibrary& SongLibrary::get() {
    static SongLibrary l;
    return l;
}

std::shared_ptr<SongLibrary::Impl> SongLibrary::impl() {
    static std::once_flag once;
    std::call_once(once, [this] { impl_ = std::make_shared<Impl>(); });
    return impl_;
}

void SongLibrary::start(const std::vector<std::string>& extraDiscs, const std::string&) {
    auto im = impl();
    std::lock_guard<std::mutex> lk(im->m);
    if (im->started) return;
    im->started = true;
    std::vector<std::pair<std::string, std::string>> sources;
    std::set<std::string> seen;
    auto add = [&](const std::string& id, const std::string& path) {
        if (seen.insert(canonical(path)).second) sources.emplace_back(id, path);
    };
    for (const auto& p : extraDiscs) add("", p);
    std::string cfg = launcherConfigPath();
    if (!cfg.empty()) {
        std::ifstream f(cfg);
        if (f) {
            std::stringstream ss;
            ss << f.rdbuf();
            for (auto& [id, path] : parseLauncherConfig(ss.str())) {
                if (id == "gd-game-01" || id == "gd-game-02" || id == "gd-game-03" || id == "gd-game-04" ||
                    id == "gd-game-05")
                    add(id, path);
                // other games (World Tour, Metallica...) have no reader yet (GD00-008)
            }
        }
    }
    SDL_Log("gd00: songs: scanning %zu disc(s)", sources.size());
    im->scanning = true;
    im->worker = std::thread([im, sources] { im->run(sources); });
}

void SongLibrary::stop() {
    auto im = impl();
    im->quit = true;
    if (im->worker.joinable()) im->worker.join();
}

std::vector<SongInfo> SongLibrary::songs() const {
    auto im = const_cast<SongLibrary*>(this)->impl();
    std::lock_guard<std::mutex> lk(im->m);
    return im->songs;
}

int SongLibrary::revision() const { return const_cast<SongLibrary*>(this)->impl()->rev; }
bool SongLibrary::scanning() const { return const_cast<SongLibrary*>(this)->impl()->scanning; }

// A song's album art from its disc (Rock Band's reader: songs/<x>/gen/<x>_keep.png_xbox;
// Rock Band 1's own disc has none, its downloads and later discs do),
// scaled to `size` x `size`. False when its disc has none: the UI then draws a
// generated sleeve. Called off the UI thread (the cover wall's loader).
bool SongLibrary::cover(const std::string& key, int size, CoverPixels& out) {
    auto im = impl();
    std::shared_ptr<DiscSrc> d;
    int index = -1;
    {
        std::lock_guard<std::mutex> lk(im->m);
        for (const auto& s : im->songs)
            if (s.key == key) {
                if (!s.hasDiscArt) return false;
                if (s.discIndex >= 0 && s.discIndex < int(im->discs.size())) d = im->discs[size_t(s.discIndex)];
                index = s.songIndex;
                break;
            }
    }
    if (!d) return false;
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
    {
        std::lock_guard<std::mutex> lk(d->m);
        if (!d->rb1 || !d->rb1->albumArt(index, w, h, rgba)) return false;
    }
    if (size <= 0 || (w == size && h == size)) {
        out.w = w, out.h = h, out.rgba = std::move(rgba);
        return true;
    }
    // Bilinear to size x size (the art is square, 256 px on Rock Band's disc).
    out.w = out.h = size;
    out.rgba.assign(size_t(size) * size_t(size) * 4, 0);
    for (int y = 0; y < size; ++y) {
        const float fy = std::max(0.f, (float(y) + 0.5f) * float(h) / float(size) - 0.5f);
        const int y0 = std::min(h - 1, int(fy)), y1 = std::min(h - 1, y0 + 1);
        const float ty = fy - float(y0);
        for (int x = 0; x < size; ++x) {
            const float fx = std::max(0.f, (float(x) + 0.5f) * float(w) / float(size) - 0.5f);
            const int x0 = std::min(w - 1, int(fx)), x1 = std::min(w - 1, x0 + 1);
            const float tx = fx - float(x0);
            for (int k = 0; k < 4; ++k) {
                auto at = [&](int xx, int yy) { return float(rgba[(size_t(yy) * size_t(w) + size_t(xx)) * 4 + size_t(k)]); };
                const float top = at(x0, y0) + (at(x1, y0) - at(x0, y0)) * tx;
                const float bot = at(x0, y1) + (at(x1, y1) - at(x0, y1)) * tx;
                out.rgba[(size_t(y) * size_t(size) + size_t(x)) * 4 + size_t(k)] = uint8_t(top + (bot - top) * ty + 0.5f);
            }
        }
    }
    return true;
}

std::unique_ptr<SongAudio> SongLibrary::openAudio(const std::string& key) {
    auto im = impl();
    std::shared_ptr<DiscSrc> d;
    int index = -1;
    {
        std::lock_guard<std::mutex> lk(im->m);
        for (const auto& s : im->songs)
            if (s.key == key) {
                if (s.discIndex >= 0 && s.discIndex < int(im->discs.size())) d = im->discs[size_t(s.discIndex)];
                index = s.songIndex;
                break;
            }
    }
    if (!d) return nullptr;
    try {
        if (d->gh1) return mixOf(d, *d->gh1, index, true);
        if (d->gh1enc) return mixOf(d, *d->gh1enc, index, false);
        if (d->gh2) return mixOf(d, *d->gh2, index, false);
        if (d->gh3) return mixOf(d, *d->gh3, index, false);
        if (d->rb1) return mixOf(d, *d->rb1, index, false);
    } catch (...) {
    }
    return nullptr;
}

std::unique_ptr<SongStems> SongLibrary::openStems(const std::string& key) {
    int index = -1;
    auto d = impl()->find(key, index);
    if (!d) return nullptr;
    try {
        if (d->gh1) return stemsOf(d, *d->gh1, index, true);
        if (d->gh1enc) return stemsOf(d, *d->gh1enc, index, false);
        if (d->gh2) return stemsOf(d, *d->gh2, index, false);
        if (d->gh3) return stemsOf(d, *d->gh3, index, false);
        if (d->rb1) return stemsOf(d, *d->rb1, index, false);
    } catch (...) {
    }
    return nullptr;
}

bool SongLibrary::chart(const std::string& key, Chart& out, std::string* error) { return chart(key, out, error, nullptr); }

bool SongLibrary::chart(const std::string& key, Chart& out, std::string* error, ChartCheck* check) {
    int index = -1;
    auto d = impl()->find(key, index);
    if (!d) {
        if (error) *error = "unknown song " + key;
        return false;
    }
    try {
        if (d->gh1) return chartOf(*d, *d->gh1, index, out, error, check);
        if (d->gh1enc) return chartOf(*d, *d->gh1enc, index, out, error, check);
        if (d->gh2) return chartOf(*d, *d->gh2, index, out, error, check);
        if (d->gh3) return chartOf(*d, *d->gh3, index, out, error, check);
        if (d->rb1) return chartOf(*d, *d->rb1, index, out, error, check);
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    } catch (...) {
    }
    if (error) *error = "the disc's chart could not be read";
    return false;
}

namespace {
// Stems: a part's gain glides (no step larger than one ramp step), the
// unclaimed channel keeps playing, and the target is reached in ~30 ms.
SelfTest tStemsRamp("songs: stems gain ramps without clicks", [] {
    struct Ones : CoreStream {  // 2 channels of constant 1.0
        int channels() const override { return 2; }
        int sampleRate() const override { return 1000; }
        uint64_t lengthFrames() const override { return 0; }
        void decode(float* const* out, int frames) override {
            for (int c = 0; c < 2; ++c) std::fill_n(out[c], frames, 1.f);
        }
        void seek(uint64_t) override {}
    };
    // ch 0 = guitar, panned left; ch 1 = the song, panned right.
    StemsAudio a(std::make_shared<DiscSrc>(), std::make_unique<Ones>(), {1.f, 0.f}, {0.f, 1.f}, {int(Part::Guitar), -1});
    if (!a.hasStem(Part::Guitar) || a.hasStem(Part::Drums)) return false;
    std::vector<float> buf(2 * 100);
    a.read(buf.data(), 10);
    bool ok = buf[0] == 1.f && buf[1] == 1.f;
    a.setPartGain(Part::Guitar, 0.f);
    a.read(buf.data(), 100);  // 100 ms at 1 kHz: the ramp is 30 samples
    float prev = 1.f;
    const float step = 1.f / 30.f + 1e-4f;
    for (int i = 0; i < 100; ++i) {
        const float l = buf[size_t(2 * i)];
        ok = ok && l <= prev && prev - l <= step && buf[size_t(2 * i + 1)] == 1.f;
        prev = l;
    }
    ok = ok && buf[2 * 28] > 0.f && buf[2 * 31] == 0.f && buf[2 * 99] == 0.f;
    a.setPartGain(Part::Guitar, 1.f);
    a.read(buf.data(), 100);
    return ok && buf[0] > 0.f && buf[0] < 0.1f && buf[2 * 99] == 1.f;
});

SelfTest tLauncherCfg("songs: launcher config parser", [] {
    auto v = parseLauncherConfig(
        "# Guitar Dream Universal Launcher settings\n"
        "iso.gd-game-01=/a/b c/GH (USA).iso\r\n"
        "playtime.gd-game-04=601\n"
        "  iso.gd-game-04 = /x/gh3.iso  \n"
        "iso.=nothing\n"
        "iso.gd-game-05=\n"
        "garbage line\n");
    return v.size() == 2 && v[0].first == "gd-game-01" && v[0].second == "/a/b c/GH (USA).iso" &&
           v[1].first == "gd-game-04" && v[1].second == "/x/gh3.iso";
});
}  // namespace

}  // namespace gd00
