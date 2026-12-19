// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// The GH3 song reader façade (gd/core/gh3/reader.h), mirror of gd/core/gh2.
// The public API lives in gd::core::gh3; the promoted GH3 readers live in the
// nested gd::core::gh3::g3 so this file's Disc does not clash with g3::Disc.
#include "gd/core/gh3/reader.h"

#include <algorithm>
#include <string>

#include "audio/song_stream.h"
#include "data/disc.h"
#include "data/qbkey.h"
#include "game/chart.h"
#include "game/note_track.h"
#include "game/song_db.h"
#include "game/tuning.h"
#include "script/globals.h"

namespace gd::core::gh3 {

namespace {

// A GH3 song's six-channel FSB3/XMA stream (guitar L R, rhythm L R, song L R)
// wrapped as a reader AudioStream. SongStream decodes whatever stems exist
// (silence for a missing one) and reports the longest stem's length; we clamp
// decode() to `frames`, padding silence past the end.
struct SongAudioStream : AudioStream {
    std::unique_ptr<g3::SongStream> s;
    int rate = 44100;
    uint64_t len = 0;
    bool started = false;
    explicit SongAudioStream(std::unique_ptr<g3::SongStream> stream) : s(std::move(stream)) {
        rate = s->sampleRate();
        len = s->length();
    }
    int channels() const override { return s->channels(); }
    int sampleRate() const override { return rate; }
    uint64_t lengthFrames() const override { return len; }
    void decode(float* const* out, int frames) override {
        started = true;
        const int n = s->decode(out, frames);  // less than asked at the very end
        for (int c = 0; c < s->channels(); ++c)
            for (int i = std::max(0, n); i < frames; ++i) out[c][i] = 0.f;
    }
    // SongStream seeks by selecting the XMA packet holding the time, and only
    // before the first decode (GH3's own mid-song start). A fresh seek(0) at
    // the start of playback is the common path; later seeks are best effort.
    void seek(uint64_t frame) override {
        if (frame == 0 && started) return;  // already streaming from the start
        s->seek(double(frame) * 1000.0 / double(rate ? rate : 44100));
    }
};

// The career's tiers (GH3_General_Songs: num_tiers, tier1..tierN = {songs
// = [<song> ...]}, the setlist's order [C data]): each song's tier, 1-based,
// and the tier count. A song is matched by its checksum (gh3_songlist's key).
void readCareerTiers(const g3::Globals& g, const g3::SongDb& db, std::vector<SongMeta>& meta) {
    namespace qb = g3::qb;
    namespace qbkey = g3::qbkey;
    const qb::Value* root = g.find(qbkey::key("GH3_General_Songs"));
    if (!root || root->type != qb::Type::Struct || !root->st) return;
    int tiers = 0;
    if (const qb::Value* n = g.field(*root->st, qbkey::key("num_tiers")); n && n->type == qb::Type::Int) tiers = n->i;
    if (tiers <= 0 || tiers > 32) return;
    for (int t = 1; t <= tiers; ++t) {
        const qb::Value* tier = g.field(*root->st, qbkey::key("tier" + std::to_string(t)));
        if (tier && tier->type == qb::Type::KeyPtr) tier = g.resolve(*tier);
        if (!tier || tier->type != qb::Type::Struct || !tier->st) continue;
        const qb::Value* songs = g.field(*tier->st, qbkey::key("songs"));
        if (songs && songs->type == qb::Type::KeyPtr) songs = g.resolve(*songs);
        if (!songs || songs->type != qb::Type::Array || !songs->arr) continue;
        for (const qb::Value& k : songs->arr->values) {
            if (k.type != qb::Type::Key) continue;
            for (SongMeta& m : meta) {
                const g3::SongInfo* s = db.find(m.id);
                if (m.careerTier == 0 && (s ? s->checksum : qbkey::key(m.id)) == k.key) m.careerTier = t;
            }
        }
    }
    for (SongMeta& m : meta) m.careerTiers = tiers;
}

}  // namespace

struct Disc::Impl {
    std::unique_ptr<g3::Disc> disc;
    std::unique_ptr<g3::Globals> globals;
    g3::SongDb db;
    g3::Tuning tuning;
    std::vector<SongMeta> meta;
};

Disc::Disc(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Disc::~Disc() = default;

std::unique_ptr<Disc> Disc::open(const std::string& discPath) {
    auto impl = std::make_unique<Impl>();
    try {
        std::string err;
        impl->disc = g3::Disc::open(discPath, err);
        if (!impl->disc) return nullptr;
        impl->globals = std::make_unique<g3::Globals>();
        impl->globals->load(*impl->disc);           // throws if qb.pak is missing (not a GH3 disc)
        if (!impl->db.load(*impl->globals)) return nullptr;  // no gh3_songlist -> not GH3
        impl->tuning.load(*impl->globals);
        for (const g3::SongInfo& s : impl->db.songs()) {
            if (s.name.empty()) continue;
            SongMeta m;
            m.id = s.name;                 // the file stem, a stable per-disc id
            m.name = s.title.empty() ? s.name : s.title;
            m.artist = s.artist;
            m.venue = "";                  // GH3 picks its zone from scripts; the host assigns a venue
            m.animTempo = 1;
            // Six channels: guitar L R, rhythm L R, song L R (SongStream's layout).
            m.pans = {-1, 1, -1, 1, -1, 1};
            const float gv = s.guitarVolume, bv = s.bandVolume;  // dB
            m.vols = {gv, gv, bv, bv, bv, bv};
            m.cores = {1, 1, 0, 0, 0, 0};  // the player's guitar stem mutes on a miss
            m.tracks["guitar"] = {0, 1};
            m.tracks["rhythm"] = {2, 3};
            impl->meta.push_back(std::move(m));
        }
    } catch (...) {
        return nullptr;
    }
    if (impl->meta.empty()) return nullptr;
    try {
        readCareerTiers(*impl->globals, impl->db, impl->meta);
    } catch (...) {
    }
    return std::unique_ptr<Disc>(new Disc(std::move(impl)));
}

const std::vector<SongMeta>& Disc::songs() const { return impl_->meta; }

// GH3 has no separate standard performance MIDI (the animation lives in the
// compiled <song>.mid.qb). A host that drives the band from a shared MIDI gets
// nothing here; the song still plays with a native venue and band.
std::vector<uint8_t> Disc::rawMidi(int) const { return {}; }

NeutralChart Disc::loadChart(int index) const {
    NeutralChart out;
    if (index < 0 || index >= int(impl_->meta.size())) return out;
    try {
        const g3::SongInfo& info = impl_->db.songs()[size_t(index)];
        const g3::Chart chart = g3::loadChart(*impl_->disc, info.name);
        const float scale =
            info.hammerOnMeasureScale > 0 ? info.hammerOnMeasureScale : impl_->tuning.defaultHammerOnMeasureScale;
        out.difficulties.resize(size_t(g3::kDifficulties));
        float endMs = 0;
        for (int d = 0; d < g3::kDifficulties; ++d) {
            // buildTrack computes GH3's natural HOPO (XOR the 0x20 flip) and the
            // "sustain" rule (length > half a beat), faithfully to the engine.
            const g3::NoteTrack nt = g3::buildTrack(chart, g3::Part::Guitar, d, impl_->tuning, scale);
            NeutralDifficulty& nd = out.difficulties[size_t(d)];
            nd.gems.reserve(nt.notes.size());
            for (const g3::TrackNote& g : nt.notes) {
                NeutralGem gem;
                gem.ms = float(g.time);
                gem.tick = g.time;  // ms-based chart: tick mirrors ms
                gem.durationMs = float(g.length);
                gem.durationTicks = g.length;
                gem.frets = g.frets;
                gem.hopo = g.hopo;
                gem.noSustain = !g.sustain;
                gem.players = 0;
                gem.phrase = g.phrase;
                nd.gems.push_back(gem);
                if (g.time + g.length > endMs) endMs = float(g.time + g.length);
            }
            // Star Power phrases -> neutral phrases (gem index range per phrase).
            for (size_t pi = 0; pi < nt.phrases.size(); ++pi) {
                const g3::ChartPhrase& p = nt.phrases[pi];
                NeutralPhrase np;
                np.startTick = p.time;
                np.endTick = p.time + p.length;
                for (int gi = 0; gi < int(nd.gems.size()); ++gi)
                    if (nd.gems[size_t(gi)].phrase == int(pi)) {
                        if (np.firstGem < 0) np.firstGem = gi;
                        np.lastGem = gi;
                    }
                nd.phrases.push_back(np);
            }
        }
        // Beat lines from the chart's fretbars; a fretbar that starts a measure
        // (from the time signatures) is a measure line.
        out.beats.reserve(chart.fretbars.size());
        size_t sig = 0;
        int sinceMeasure = 0;
        for (size_t i = 0; i < chart.fretbars.size(); ++i) {
            while (sig + 1 < chart.timesig.size() && chart.timesig[sig + 1].time <= chart.fretbars[i]) ++sig;
            const int num = (sig < chart.timesig.size() && chart.timesig[sig].num > 0) ? chart.timesig[sig].num : 4;
            const bool measure = (sinceMeasure % num) == 0;
            if (measure) sinceMeasure = 0;
            ++sinceMeasure;
            out.beats.push_back({float(chart.fretbars[i]), measure});
        }
        out.endMs = endMs;
        out.ok = true;
    } catch (...) {
        out = {};
    }
    return out;
}

std::unique_ptr<AudioStream> Disc::openAudio(int index) const {
    if (index < 0 || index >= int(impl_->meta.size())) return nullptr;
    try {
        const g3::SongInfo& info = impl_->db.songs()[size_t(index)];
        std::string err;
        auto stream = g3::SongStream::open(*impl_->disc, info.name, err);
        if (!stream) return nullptr;
        return std::make_unique<SongAudioStream>(std::move(stream));
    } catch (...) {
        return nullptr;
    }
}

}  // namespace gd::core::gh3
