// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// The Rocks the 80s song reader façade (gd/core/gh1enc/reader.h): opens a Rocks
// the 80s disc, lists its real songs, and hands a host each song's chart, raw
// MIDI and VGS audio. Built on the readers promoted into this area (data/*,
// game/*, audio/*). Mirror of gd/core/gh1 and gd/core/gh2.
#include "gd/core/gh1enc/reader.h"

#include <algorithm>
#include <cctype>
#include <string>

#include "audio/vgs_stream.h"
#include "data/dta.h"
#include "data/game_data.h"
#include "data/midi.h"
#include "game/chart.h"
#include "game/song_db.h"

namespace gd::core::gh1enc {

namespace {
// Drop any non-song that might survive loadSongs (the disc's real set is
// already filtered, but keep the same guard as gd/core/gh1 and gh2).
bool isRealSong(const SongInfo& s) {
    static const char* kSkip[] = {"tutorial", "credits", "synctest", "practice_", "debug", "placeholder", "test"};
    for (const char* k : kSkip)
        if (s.id.find(k) != std::string::npos) return false;
    return true;
}

struct VgsAudioStream : AudioStream {
    VgsStream vgs;
    explicit VgsAudioStream(Bytes data) : vgs(std::move(data)) {}
    int channels() const override { return vgs.channels(); }
    int sampleRate() const override { return vgs.sampleRate(); }
    uint64_t lengthFrames() const override { return vgs.lengthFrames(); }
    void decode(float* const* out, int frames) override {
        const int n = vgs.decode(out, frames);  // pads shorter channels; clear any tail
        for (int c = 0; c < vgs.channels(); ++c)
            for (int i = std::max(0, n); i < frames; ++i) out[c][i] = 0.f;
    }
    void seek(uint64_t frame) override { vgs.seek(frame); }
};
// The career's tiers (config/campaign.dta: (order (<tier> <song> ...) ...),
// on its own or under (campaign ...)) [C data]: each song's tier, 1-based,
// and the tier count. A disc without the file keeps every song at 0.
void readCareerTiers(const GameData& data, std::vector<SongMeta>& meta) {
    DataNode root;
    bool ok = false;
    for (const std::string& p : {dtbPath("config/campaign.dta"), std::string("config/gen/campaign.dtb")}) {
        try {
            if (!data.exists(p)) continue;
            root = parseDtb(data.read(p));
            ok = true;
            break;
        } catch (...) {
        }
    }
    if (!ok) return;
    const DataNode* order = root.find("order");
    if (!order)
        if (const DataNode* c = root.find("campaign")) order = c->find("order");
    if (!order) return;
    auto lower = [](std::string s) {
        for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    int tiers = 0;
    for (size_t k = 1; k < order->children.size(); ++k) {
        const DataNode& t = order->children[k];
        if (!t.isList() || t.children.empty() || !t.children[0].isText()) continue;
        ++tiers;
        for (size_t n = 1; n < t.children.size(); ++n)
            if (t.children[n].isText())
                for (SongMeta& m : meta)
                    if (m.careerTier == 0 && lower(m.id) == lower(t.children[n].s)) m.careerTier = tiers;
    }
    for (SongMeta& m : meta) m.careerTiers = tiers;
}

}  // namespace

struct Disc::Impl {
    std::unique_ptr<GameData> data;
    std::vector<SongInfo> infos;   // the kept songs (same order as meta)
    std::vector<SongMeta> meta;
};

Disc::Disc(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Disc::~Disc() = default;

std::unique_ptr<Disc> Disc::open(const std::string& discPath) {
    auto impl = std::make_unique<Impl>();
    try {
        impl->data = std::make_unique<GameData>(discPath);
        for (SongInfo& s : loadSongs(*impl->data)) {
            if (!isRealSong(s)) continue;
            SongMeta m;
            m.id = s.id;
            m.name = s.name;
            m.artist = s.artist;
            m.venue = s.venue;
            m.animTempo = s.animTempo;
            m.pans = s.audio.pans;
            m.vols = s.audio.vols;    // dB, as Rocks the 80s stores them
            m.cores = s.audio.cores;
            m.tracks = s.audio.tracks;
            m.previewStartMs = s.previewStartMs;
            m.previewEndMs = s.previewEndMs;
            impl->meta.push_back(std::move(m));
            impl->infos.push_back(std::move(s));
        }
    } catch (...) {
        return nullptr;
    }
    if (impl->infos.empty()) return nullptr;
    try {
        readCareerTiers(*impl->data, impl->meta);
    } catch (...) {
    }
    return std::unique_ptr<Disc>(new Disc(std::move(impl)));
}

const std::vector<SongMeta>& Disc::songs() const { return impl_->meta; }

std::vector<uint8_t> Disc::rawMidi(int index) const {
    if (index < 0 || index >= int(impl_->infos.size())) return {};
    try {
        return impl_->data->read(impl_->infos[size_t(index)].audio.midiPath);
    } catch (...) {
        return {};
    }
}

NeutralChart Disc::loadChart(int index) const {
    NeutralChart out;
    if (index < 0 || index >= int(impl_->infos.size())) return out;
    try {
        const SongAudio& a = impl_->infos[size_t(index)].audio;
        const int hopo = a.hopoThresholdTicks >= 0 ? a.hopoThresholdTicks : 170;
        const Song song = buildSong(parseMidi(impl_->data->read(a.midiPath)), hopo);
        const size_t gp = size_t(Part::Guitar);
        out.difficulties.resize(song.charts[gp].size());
        for (size_t d = 0; d < song.charts[gp].size(); ++d) {
            const Chart& c = song.charts[gp][d];
            NeutralDifficulty& nd = out.difficulties[d];
            nd.gems.reserve(c.gems.size());
            for (const Gem& g : c.gems)
                nd.gems.push_back({g.ms, g.tick, g.durationMs, g.durationTicks, g.frets, g.hopo, g.noSustain, g.players, g.phrase});
            for (const StarPhrase& p : c.phrases) nd.phrases.push_back({p.startTick, p.endTick, p.firstGem, p.lastGem});
        }
        out.beats.reserve(song.beats.size());
        for (const BeatLine& b : song.beats) out.beats.push_back({b.ms, b.measure});
        out.endMs = song.endMs;
        out.ok = true;
    } catch (...) {
        out = {};
    }
    return out;
}

std::unique_ptr<AudioStream> Disc::openAudio(int index) const {
    if (index < 0 || index >= int(impl_->infos.size())) return nullptr;
    try {
        return std::make_unique<VgsAudioStream>(impl_->data->read(impl_->infos[size_t(index)].audio.audioPath));
    } catch (...) {
        return nullptr;
    }
}

}  // namespace gd::core::gh1enc
