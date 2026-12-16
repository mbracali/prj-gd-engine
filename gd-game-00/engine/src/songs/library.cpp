// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// The song library: a worker thread opens the player's discs with
// gd-engine-core's readers and lists their songs; openAudio() mixes a song's
// channels (every stem) down to stereo with the song's own pans and volumes.
#include "songs/library.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <thread>

#include "app/registry.h"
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
            size_t added = 0;
            {
                std::lock_guard<std::mutex> lk(m);
                discs.push_back(d);
                std::set<std::string> have;
                for (const auto& s : songs) have.insert(s.key);
                for (auto& s : found)
                    if (have.insert(s.key).second) songs.push_back(std::move(s)), ++added;
            }
            ++rev;
            SDL_Log("gd00: songs: %s (%s): %zu songs in %llu ms", gameDisplayName(d->gameId).c_str(), path.c_str(), added,
                    (unsigned long long)(SDL_GetTicks() - t0));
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

namespace {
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
