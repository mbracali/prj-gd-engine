// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// The Rock Band 1 song reader façade (gd/core/rb1/reader.h), the Rock Band
// sibling of gd/core/gh2/reader.h. loadSongs reads songs/gen/songs.dtb, which
// only a Rock Band disc has, so open() returns nullptr for any other game's
// image (it throws reading the path and is caught here).
#include "gd/core/rb1/reader.h"

#include <algorithm>
#include <cctype>
#include <string>

#include "audio/vorbis_stream.h"
#include "data/game_data.h"
#include "data/midi.h"
#include "data/xbox_bitmap.h"
#include "game/chart.h"
#include "game/song_db.h"

namespace gd::core::rb1 {

namespace {
// A real, playable song (skip the tutorials / drum trainers / test tracks).
bool isRealSong(const SongInfo& s) {
    if (s.tutorial) return false;
    static const char* kSkip[] = {"tutorial", "credits", "practice", "test", "placeholder"};
    for (const char* k : kSkip)
        if (s.id.find(k) != std::string::npos) return false;
    return true;
}

// Wraps a promoted VorbisStream as the reader's public AudioStream. The stream
// decodes a Rock Band .mogg (AES-128-CTR decrypted in memory) to float; past
// the end it is padded with silence so decode() always fills `frames`.
struct VorbisAudioStream : AudioStream {
    VorbisStream v;
    explicit VorbisAudioStream(Bytes mogg) : v(std::move(mogg)) {}
    int channels() const override { return v.channels(); }
    int sampleRate() const override { return v.sampleRate(); }
    uint64_t lengthFrames() const override { return v.lengthFrames(); }
    void decode(float* const* out, int frames) override {
        const int n = v.decode(out, frames);  // Ogg gives fewer than asked at the end
        for (int c = 0; c < v.channels(); ++c)
            for (int i = std::max(0, n); i < frames; ++i) out[c][i] = 0.f;
    }
    void seek(uint64_t frame) override { v.seek(frame); }
};
}  // namespace

struct Disc::Impl {
    std::unique_ptr<GameData> data;
    std::vector<SongInfo> infos;
    std::vector<SongMeta> meta;
    std::vector<std::string> art;  // per song: its album art's archive path, "" for none
};

namespace {

// Each song's album art, found once at open: a texture in the song's folder
// (songs/<x>/gen/<x>_keep.png_xbox), a "_keep" one first. Rock Band 1's own
// disc has none (album art came with Rock Band 2 and the downloadable songs):
// then every entry stays empty.
std::vector<std::string> findAlbumArt(const GameData& data, const std::vector<SongInfo>& infos) {
    std::vector<std::string> dirs(infos.size()), art(infos.size());
    for (size_t i = 0; i < infos.size(); ++i) {
        std::string d = infos[i].audio.midiPath;
        d = d.substr(0, d.rfind('/') == std::string::npos ? 0 : d.rfind('/') + 1);
        for (char& c : d) c = char(std::tolower((unsigned char)c));
        dirs[i] = d;  // "songs/<x>/", "" when unknown
    }
    for (const std::string& p : data.paths()) {
        if (p.size() < 10 || (p.compare(p.size() - 9, 9, ".png_xbox") != 0 && p.compare(p.size() - 9, 9, ".bmp_xbox") != 0))
            continue;
        for (size_t i = 0; i < dirs.size(); ++i)
            if (!dirs[i].empty() && p.compare(0, dirs[i].size(), dirs[i]) == 0 &&
                (art[i].empty() || p.find("_keep") != std::string::npos))
                art[i] = p;
    }
    return art;
}

}  // namespace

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
            m.album = s.album;
            m.year = s.year;
            m.venue = s.venue;
            m.animTempo = s.animTempo;
            m.pans = s.audio.pans;
            m.vols = s.audio.vols;
            m.cores = s.audio.cores;
            m.tracks = s.audio.tracks;
            m.previewStartMs = s.previewStartMs;
            m.previewEndMs = s.previewEndMs;
            m.rank = s.rank;
            m.unlockable = s.unlockable;
            impl->meta.push_back(std::move(m));
            impl->infos.push_back(std::move(s));
        }
    } catch (...) {
        return nullptr;  // not a readable Rock Band 1 disc
    }
    if (impl->infos.empty()) return nullptr;
    try {
        impl->art = findAlbumArt(*impl->data, impl->infos);
    } catch (...) {
        impl->art.assign(impl->infos.size(), std::string());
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
        return std::make_unique<VorbisAudioStream>(impl_->data->read(impl_->infos[size_t(index)].audio.moggPath));
    } catch (...) {
        return nullptr;
    }
}

bool Disc::hasAlbumArt(int index) const {
    return index >= 0 && index < int(impl_->art.size()) && !impl_->art[size_t(index)].empty();
}

bool Disc::albumArt(int index, int& width, int& height, std::vector<uint8_t>& rgba) const {
    if (!hasAlbumArt(index)) return false;
    try {
        return decodeXboxBitmap(impl_->data->read(impl_->art[size_t(index)]), width, height, rgba);
    } catch (...) {
        return false;
    }
}

}  // namespace gd::core::rb1
