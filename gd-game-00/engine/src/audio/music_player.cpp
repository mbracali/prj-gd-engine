// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "audio/music_player.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <vector>

#include "app/registry.h"
#include "audio/master_volume.h"
#include "gd/core/audio/output.h"
#include "settings/settings.h"
#include "songs/library.h"
#include "songs/shuffle_bag.h"

namespace gd00 {

namespace {
constexpr int kChunk = 2048;            // source frames per decode step
constexpr uint64_t kRingFrames = 32768; // ~0.7 s at 48 kHz
constexpr float kFadeSeconds = 0.4f;

float softClip(float x) {
    const float a = std::fabs(x);
    if (a <= 0.85f) return x;
    const float y = 0.85f + 0.15f * std::tanh((a - 0.85f) / 0.15f);
    return x < 0 ? -y : y;
}
}  // namespace

struct MusicPlayer::Impl {
    enum class Req { None, Play, Next, Prev };

    // ---- control (UI thread -> decode thread) ----
    std::mutex m;
    std::condition_variable cv;
    Req req = Req::None;
    std::string reqKey;
    std::string curKey;   // under m
    std::string backendId;
    bool started = false;
    std::atomic<bool> quit{false};
    std::thread thread;

    // ---- state for the UI ----
    std::atomic<bool> paused{false}, loading{false};
    std::atomic<double> dur{0};
    std::atomic<uint64_t> songStart{0};  // the ring read position where the song began
    std::atomic<float> level{0};
    std::atomic<float> volume{0.8f};

    // ---- the ring (decode thread writes, callback reads) ----
    std::vector<float> ring = std::vector<float>(kRingFrames * 2);
    std::atomic<uint64_t> rpos{0}, wpos{0};
    std::atomic<bool> dropReq{false};

    // ---- callback ----
    std::unique_ptr<gd::core::audio::Output> out;
    std::atomic<bool> running{false};
    int devRate = 48000;
    float gain = 0;                    // callback only
    MasterFader master;                // callback only: the MASTER volume, gliding
    std::atomic<float> target{0};
    std::atomic<bool> silent{true};    // the callback's gain is 0
    // the first second of device output of each song, for the log
    std::atomic<bool> measure{false};
    std::atomic<float> measuredRms{-1};
    double mSum = 0;
    uint64_t mFrames = 0;

    // ---- decode thread only ----
    std::unique_ptr<SongAudio> song;
    bool eof = false;
    double step = 1, phase = 1;
    float prevL = 0, prevR = 0;
    ShuffleBag<std::string> bag;
    int bagRev = -1;
    std::set<std::string> excluded;          // unplayable songs
    std::map<std::string, int> badByGame;    // unplayable songs per game
    std::vector<std::string> history;
    uint64_t statFrames = 0;
    double statSum = 0;
    float statPeak = 0;
    bool rmsLogged = false, outLogged = false;
    int srcRate = 0;
    int failures = 0;

    uint64_t buffered() const { return wpos.load() - rpos.load(); }

    void pull(float* o, int frames) {
        if (dropReq.load()) {
            rpos.store(wpos.load());
            dropReq = false;
        }
        const float tgt = target.load();
        if (gain <= 0 && tgt <= 0) {
            std::fill(o, o + size_t(frames) * 2, 0.f);
            silent = true;
            level = level * 0.9f;
            return;
        }
        silent = false;
        const uint64_t r = rpos.load(), avail = wpos.load() - r;
        const int n = int(std::min<uint64_t>(avail, uint64_t(frames)));
        for (int i = 0; i < n; ++i) {
            const size_t k = size_t((r + uint64_t(i)) % kRingFrames) * 2;
            o[2 * i] = ring[k], o[2 * i + 1] = ring[k + 1];
        }
        std::fill(o + size_t(n) * 2, o + size_t(frames) * 2, 0.f);
        rpos.store(r + uint64_t(n));
        const float stepG = 1.f / (kFadeSeconds * float(devRate));
        const float vol = volume.load();
        double sum = 0;
        for (int i = 0; i < frames; ++i) {
            if (gain < tgt) gain = std::min(tgt, gain + stepG);
            else if (gain > tgt) gain = std::max(tgt, gain - stepG);
            const float g = gain * gain * vol * master.next();  // a squared ramp sounds smoother
            o[2 * i] = softClip(o[2 * i] * g);
            o[2 * i + 1] = softClip(o[2 * i + 1] * g);
            sum += double(o[2 * i]) * o[2 * i] + double(o[2 * i + 1]) * o[2 * i + 1];
        }
        const float rms = float(std::sqrt(sum / std::max(1, frames * 2)));
        level = std::max(rms, level * 0.85f);
        if (measure.load() && n > 0) {
            mSum += sum;
            mFrames += uint64_t(frames);
            if (mFrames >= uint64_t(devRate)) {
                measuredRms = float(std::sqrt(mSum / double(mFrames * 2)));
                measure = false;
            }
        }
    }

    void openOutput() {
        std::vector<std::string> ids;
        if (!backendId.empty()) ids.push_back(backendId);
        for (const auto& id : gd::core::audio::available())
            if (id != backendId) ids.push_back(id);
        for (const auto& id : ids) {
            std::string err;
            auto o = gd::core::audio::create(id, err);
            if (!o) {
                SDL_Log("gd00: music: audio backend %s unavailable: %s", id.c_str(), err.c_str());
                continue;
            }
            gd::core::audio::Spec want;
            want.sampleRate = 48000;
            want.channels = 2;
            want.framesHint = 1024;
            if (!o->open(want, [this](float* p, int f) { pull(p, f); }, err)) {
                SDL_Log("gd00: music: audio backend %s failed to open: %s", id.c_str(), err.c_str());
                continue;
            }
            const auto spec = o->spec();
            if (spec.channels != 2) {
                SDL_Log("gd00: music: audio backend %s gave %d channels; skipped", id.c_str(), spec.channels);
                o->close();
                continue;
            }
            devRate = spec.sampleRate;
            if (!o->start(err)) {
                SDL_Log("gd00: music: audio backend %s failed to start: %s", id.c_str(), err.c_str());
                continue;
            }
            SDL_Log("gd00: music: output %s, %d Hz stereo, %.1f ms", o->name().c_str(), devRate, o->latencyMs());
            out = std::move(o);
            running = true;
            return;
        }
        SDL_Log("gd00: music: no audio output; the jukebox stays silent");
    }

    void syncBag() {
        auto& lib = SongLibrary::get();
        const int rev = lib.revision();
        if (rev == bagRev) return;
        bagRev = rev;
        for (const auto& s : lib.songs())
            if (!excluded.count(s.key)) bag.add(s.key);
    }

    // Two songs of one disc that cannot play (no decoder in this build, e.g.
    // GH3's XMA without FFmpeg): leave that whole disc out of the jukebox.
    void badSong(const std::string& key) {
        const std::string game = key.substr(0, key.find('/'));
        if (++badByGame[game] != 2) return;
        SDL_Log("gd00: music: %s songs cannot play in this build; leaving them out", gameDisplayName(game).c_str());
        for (const auto& s : SongLibrary::get().songs())
            if (s.gameId == game) exclude(s.key);
    }

    void exclude(const std::string& key) {
        excluded.insert(key);
        bag.remove(key);
    }

    template <class Pred>
    bool waitFor(Pred p, int ms) {
        for (int i = 0; i < ms / 5 && !quit; ++i) {
            if (p()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return p();
    }

    void fadeOutAndDrop() {
        if (running && song) {
            target = 0;
            waitFor([&] { return silent.load(); }, int(kFadeSeconds * 1000) + 300);
        }
        if (running) {
            dropReq = true;
            if (!waitFor([&] { return !dropReq.load(); }, 300)) rpos.store(wpos.load());
        } else {
            rpos.store(wpos.load());
        }
        song.reset();
    }

    void handle(Req r, std::string key) {
        syncBag();
        bool fromHistory = false;
        if (r == Req::Next) {
            key = bag.next();
        } else if (r == Req::Prev) {
            const double el = running ? double(rpos.load() - songStart.load()) / devRate : 0;
            if (song && el > 3.0) {
                key = history.empty() ? std::string() : history.back();
            } else if (history.size() >= 2) {
                history.pop_back();
                key = history.back();
            } else if (!history.empty()) {
                key = history.back();
            }
            fromHistory = true;
        }
        if (key.empty()) return;

        fadeOutAndDrop();
        loading = true;
        const uint64_t t0 = SDL_GetTicks();
        song = SongLibrary::get().openAudio(key);
        loading = false;
        if (!song || song->sampleRate() <= 0) {
            song.reset();
            SDL_Log("gd00: music: cannot open %s; skipped", key.c_str());
            exclude(key);
            badSong(key);
            if (++failures < 8 && !bag.empty()) post(Req::Next, {});
            return;
        }
        failures = 0;
        srcRate = song->sampleRate();
        step = double(srcRate) / devRate;
        phase = 1;
        prevL = prevR = 0;
        eof = false;
        statFrames = 0, statSum = 0, statPeak = 0, rmsLogged = false, outLogged = false;
        songStart = rpos.load();
        dur = song->duration();
        {
            std::lock_guard<std::mutex> lk(m);
            curKey = key;
        }
        if (!fromHistory && (history.empty() || history.back() != key)) history.push_back(key);
        if (history.size() > 50) history.erase(history.begin());
        bag.played(key);
        std::string what = key;
        for (const auto& s : SongLibrary::get().songs())
            if (s.key == key) what = s.title + " - " + s.artist + " (" + gameDisplayName(s.gameId) + ")";
        SDL_Log("gd00: music: playing %s [%s], %d Hz -> %d Hz, %.0f s, opened in %llu ms", what.c_str(), key.c_str(),
                srcRate, devRate, dur.load(), (unsigned long long)(SDL_GetTicks() - t0));
        // fill a little before the fade-in
        for (int i = 0; i < 4 && decodeStep(); ++i) {
        }
        measuredRms = -1;
        mSum = 0, mFrames = 0;
        measure = true;
        paused = false;
        target = 1;
    }

    void post(Req r, const std::string& key) {
        {
            std::lock_guard<std::mutex> lk(m);
            req = r;
            reqKey = key;
        }
        cv.notify_all();
    }

    // Decodes one chunk into the ring when there is room. False when nothing was done.
    bool decodeStep() {
        if (!song || eof) return false;
        const uint64_t need = uint64_t(double(kChunk) / step) + 8;
        if (kRingFrames - buffered() < need) return false;
        static thread_local std::vector<float> src(size_t(kChunk) * 2);
        const int n = song->read(src.data(), kChunk);
        if (n <= 0) {
            eof = true;
            return false;
        }
        // stats of the mixed source (log + silent-song detection)
        if (statFrames < uint64_t(srcRate) * 3) {
            for (int i = 0; i < n * 2; ++i) statPeak = std::max(statPeak, std::fabs(src[size_t(i)]));
            if (statFrames < uint64_t(srcRate))
                for (int i = 0; i < n * 2; ++i) statSum += double(src[size_t(i)]) * src[size_t(i)];
            statFrames += uint64_t(n);
            if (!rmsLogged && statFrames >= uint64_t(srcRate)) {
                rmsLogged = true;
                const double rms = std::sqrt(statSum / double(statFrames * 2));
                SDL_Log("gd00: music: first second of the mix: RMS %.4f (%.1f dBFS), peak %.3f", rms,
                        20 * std::log10(std::max(rms, 1e-9)), statPeak);
            }
        }
        // linear resample into the ring
        uint64_t w = wpos.load();
        auto at = [&](int i, int c) { return i == 0 ? (c ? prevR : prevL) : src[size_t(i - 1) * 2 + size_t(c)]; };
        while (phase + 1 <= double(n)) {
            const int i = int(phase);
            const float f = float(phase - i);
            const size_t k = size_t(w % kRingFrames) * 2;
            ring[k] = at(i, 0) + (at(i + 1, 0) - at(i, 0)) * f;
            ring[k + 1] = at(i, 1) + (at(i + 1, 1) - at(i, 1)) * f;
            ++w;
            phase += step;
        }
        phase -= n;
        prevL = src[size_t(n - 1) * 2], prevR = src[size_t(n - 1) * 2 + 1];
        wpos.store(w);
        return true;
    }

    void loop() {
        openOutput();
        while (!quit) {
            Req r;
            std::string key;
            {
                std::lock_guard<std::mutex> lk(m);
                r = req, key = reqKey;
                req = Req::None;
            }
            if (r != Req::None) {
                handle(r, key);
                continue;
            }
            if (song && !outLogged && measuredRms.load() >= 0) {
                outLogged = true;
                const float rms = measuredRms;
                SDL_Log("gd00: music: first second at the device: RMS %.4f (%.1f dBFS)", rms,
                        20 * std::log10(std::max(rms, 1e-9f)));
            }
            // a song that is silent for its first 3 s: no decoder for it (GH3 without FFmpeg)
            if (song && statFrames >= uint64_t(srcRate) * 3 && statPeak < 1e-6f) {
                std::string k;
                {
                    std::lock_guard<std::mutex> lk(m);
                    k = curKey;
                }
                SDL_Log("gd00: music: %s is silent (no decoder for its audio?); skipped", k.c_str());
                exclude(k);
                statPeak = 1;  // once
                badSong(k);
                if (!history.empty() && history.back() == k) history.pop_back();
                handle(Req::Next, {});
                continue;
            }
            if (decodeStep()) continue;
            if (song && eof && buffered() == 0 && !paused) {
                handle(Req::Next, {});
                continue;
            }
            std::unique_lock<std::mutex> lk(m);
            cv.wait_for(lk, std::chrono::milliseconds(15), [&] { return req != Req::None || quit; });
        }
        target = 0;
    }
};

MusicPlayer& MusicPlayer::get() {
    static MusicPlayer p;
    return p;
}

MusicPlayer::Impl& MusicPlayer::impl() {
    static std::once_flag once;
    std::call_once(once, [this] { impl_ = std::make_shared<Impl>(); });
    return *impl_;
}

void MusicPlayer::start() {
    Impl& im = impl();
    std::lock_guard<std::mutex> lk(im.m);
    if (im.started) return;
    im.started = true;
    im.backendId = settings().get("audio_backend");
    im.thread = std::thread([&im] { im.loop(); });
    onShutdown([] { MusicPlayer::get().stop(); });
}

void MusicPlayer::stop() {
    Impl& im = impl();
    im.quit = true;
    im.cv.notify_all();
    if (im.thread.joinable()) im.thread.join();
    if (im.out) im.out->close();
    im.out.reset();
    im.running = false;
    im.song.reset();
    // Ready for another start(): the launcher may run The Jam! again in the
    // same process (the module can stay loaded).
    std::lock_guard<std::mutex> lk(im.m);
    im.curKey.clear();
    im.quit = false;
    im.started = false;
}

void MusicPlayer::play(const std::string& key) { impl().post(Impl::Req::Play, key); }
void MusicPlayer::next() { impl().post(Impl::Req::Next, {}); }
void MusicPlayer::previous() { impl().post(Impl::Req::Prev, {}); }
void MusicPlayer::togglePause() {
    if (currentSong().empty()) return next();
    setPaused(!paused());
}
void MusicPlayer::setPaused(bool p) {
    Impl& im = impl();
    im.paused = p;
    im.target = p ? 0.f : 1.f;
}
void MusicPlayer::setVolume(float v) { impl().volume = std::clamp(v, 0.f, 1.f); }
bool MusicPlayer::paused() const { return const_cast<MusicPlayer*>(this)->impl().paused; }
bool MusicPlayer::loading() const { return const_cast<MusicPlayer*>(this)->impl().loading; }
std::string MusicPlayer::currentSong() const {
    Impl& im = const_cast<MusicPlayer*>(this)->impl();
    std::lock_guard<std::mutex> lk(im.m);
    return im.curKey;
}
double MusicPlayer::elapsed() const {
    Impl& im = const_cast<MusicPlayer*>(this)->impl();
    if (!im.running) return 0;
    const double e = double(im.rpos.load() - im.songStart.load()) / im.devRate;
    const double d = im.dur.load();
    return d > 0 ? std::min(e, d) : e;
}
double MusicPlayer::duration() const { return const_cast<MusicPlayer*>(this)->impl().dur; }
float MusicPlayer::level() const { return const_cast<MusicPlayer*>(this)->impl().level; }

namespace {
SelfTest tBag("music: shuffle bag covers every song once per round, never twice in a row", [] {
    ShuffleBag<int> bag;
    bag.seed(7);
    for (int i = 0; i < 9; ++i) bag.add(i);
    int last = -1;
    for (int round = 0; round < 50; ++round) {
        std::set<int> seen;
        for (int i = 0; i < 9; ++i) {
            const int v = bag.next(-1);
            if (v == last || v < 0) return false;
            seen.insert(v);
            last = v;
        }
        if (seen.size() != 9) return false;
    }
    ShuffleBag<int> one;
    if (one.next(-1) != -1) return false;
    one.add(3);
    if (one.next(-1) != 3 || one.next(-1) != 3) return false;  // a single song repeats
    one.add(4);
    one.remove(3);
    return one.next(-1) == 4 && one.size() == 1;
});
}  // namespace

}  // namespace gd00
