// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Gameplay audio and the song clock (see song_player.h).
#include "audio/song_player.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <thread>
#include <vector>

#include "app/registry.h"
#include "audio/master_volume.h"
#include "audio/pitch_bend.h"
#include "gd/core/audio/output.h"
#include "settings/settings.h"

namespace gd00 {

namespace {
uint64_t nowNs() { return SDL_GetTicksNS(); }
}  // namespace

struct SongPlayer::Impl {
    std::unique_ptr<SongStems> stems;
    std::unique_ptr<gd::core::audio::Output> out;
    int devRate = 48000;
    double latency = 0;  // seconds
    double leadIn = 0;
    double offset = 0;  // the song second the audio starts at
    double dur = 0;

    // The ring: stereo frames; the decode thread writes, the callback reads.
    std::vector<float> ring;
    size_t cap = 0;  // frames
    std::atomic<uint64_t> wpos{0}, rpos{0};
    std::atomic<bool> srcEnded{false}, running{false}, paused{false};
    // Where the song's last frame is in the ring's count (after it: silence,
    // so the clock keeps running past the audio's end).
    std::atomic<uint64_t> endPos{UINT64_MAX};
    // How far ahead the decoder fills (frames). Short, so a part's gain change
    // (SongStems::setPartGain, applied as the stems are decoded) is heard
    // within a few tens of ms rather than a whole ring later; it grows a step
    // each time the callback runs dry (a slow disc / machine).
    std::atomic<uint64_t> ahead{0}, underruns{0};
    std::atomic<float> volume{1.f};
    MasterFader master;  // the MASTER volume, glided (the callback's own)
    std::thread decoder;

    // The clock: the frames handed out at the last callback and when.
    std::atomic<uint64_t> cbFrames{0}, cbTime{0}, cbLen{1024};
    // Without an output: the wall clock.
    uint64_t wallStart = 0, wallPausedAt = 0, wallPausedTotal = 0;

    void pull(float* p, int frames) {
        if (paused.load()) {
            std::fill_n(p, size_t(frames) * 2, 0.f);
            cbTime = nowNs();
            cbLen = 0;
            return;
        }
        const uint64_t r = rpos.load(), w = wpos.load();
        const int n = int(std::min<uint64_t>(uint64_t(frames), w - r));
        const float vol = volume.load();
        for (int i = 0; i < n; ++i) {
            const size_t k = size_t((r + uint64_t(i)) % cap) * 2;
            const float g = vol * master.next();
            p[2 * i] = ring[k] * g, p[2 * i + 1] = ring[k + 1] * g;
        }
        std::fill(p + size_t(n) * 2, p + size_t(frames) * 2, 0.f);
        if (n < frames && !srcEnded.load()) underruns.fetch_add(1);
        rpos = r + uint64_t(n);
        cbFrames = r + uint64_t(n);
        cbTime = nowNs();
        cbLen = uint64_t(n);
    }

    void decodeLoop() {
        SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_HIGH);
        const int srcRate = stems ? stems->sampleRate() : devRate;
        const double step = double(srcRate) / devRate;
        // Small source reads: the stems' gains are sampled per read.
        constexpr int kSrcChunk = 256;
        std::vector<float> src(kSrcChunk * 2);
        uint64_t seenUnderruns = underruns.load();
        int srcN = 0, srcAt = 0;  // frames in src, the read index
        double frac = 0;
        float prevL = 0, prevR = 0;
        // The lead-in: silence.
        uint64_t silence = uint64_t(leadIn * devRate);
        while (running.load()) {
            if (const uint64_t u = underruns.load(); u != seenUnderruns) {
                seenUnderruns = u;
                ahead = std::min<uint64_t>(ahead.load() + uint64_t(devRate) / 50, cap * 3 / 4);
                SDL_Log("gd00: song: the output ran dry; decoding %.0f ms ahead", double(ahead.load()) * 1000.0 / devRate);
            }
            const uint64_t w = wpos.load(), r = rpos.load();
            const uint64_t buffered = w - r, want = ahead.load();
            if (buffered + 128 > want) {
                SDL_Delay(1);
                continue;
            }
            uint64_t n = std::min<uint64_t>(want - buffered, 512);
            if (silence > 0) {
                n = std::min(n, silence);
                for (uint64_t i = 0; i < n; ++i) {
                    const size_t k = size_t((w + i) % cap) * 2;
                    ring[k] = ring[k + 1] = 0;
                }
                silence -= n;
                wpos = w + n;
                continue;
            }
            if (!stems || srcEnded.load()) {
                // A silent song, or past the song's end: the clock still runs
                // on the output (the results wait for the chart's end).
                for (uint64_t i = 0; i < n; ++i) {
                    const size_t k = size_t((w + i) % cap) * 2;
                    ring[k] = ring[k + 1] = 0;
                }
                wpos = w + n;
                continue;
            }
            // Linear resampling from the stems.
            uint64_t made = 0;
            bool done = false;
            while (made < n) {
                if (srcAt + 1 >= srcN) {
                    // Keep the last frame as the interpolation start.
                    if (srcN > 0) prevL = src[size_t(srcN - 1) * 2], prevR = src[size_t(srcN - 1) * 2 + 1];
                    srcN = stems->read(src.data(), kSrcChunk);
                    srcAt = -1;
                    if (srcN <= 0) {
                        done = true;
                        break;
                    }
                }
                const float l0 = srcAt < 0 ? prevL : src[size_t(srcAt) * 2], r0 = srcAt < 0 ? prevR : src[size_t(srcAt) * 2 + 1];
                const float l1 = src[size_t(srcAt + 1) * 2], r1 = src[size_t(srcAt + 1) * 2 + 1];
                const float f = float(frac);
                const size_t k = size_t((w + made) % cap) * 2;
                ring[k] = l0 + (l1 - l0) * f, ring[k + 1] = r0 + (r1 - r0) * f;
                ++made;
                frac += step;
                while (frac >= 1.0) frac -= 1.0, ++srcAt;
            }
            wpos = w + made;
            if (done) endPos = w + made, srcEnded = true;
        }
    }

    double frames() const {
        if (!out) {
            const uint64_t t = paused.load() ? wallPausedAt : nowNs();
            return double(t - wallStart - wallPausedTotal) * 1e-9 * devRate;
        }
        // Smoothed between callbacks, never past what the callback handed out.
        const double base = double(cbFrames.load());
        if (paused.load()) return base;
        const double since = double(nowNs() - cbTime.load()) * 1e-9 * devRate;
        return base + std::clamp(since, 0.0, double(cbLen.load()));
    }
};

SongPlayer::SongPlayer() : impl_(std::make_shared<Impl>()) {}
SongPlayer::~SongPlayer() { stop(); }

bool SongPlayer::start(std::unique_ptr<SongStems> stems, double leadIn, std::string& error) {
    stop();
    impl_->stems = std::move(stems);
    return restart(leadIn, error);
}

bool SongPlayer::restart(double leadIn, std::string& error) {
    Impl& im = *impl_;
    if (im.out) im.out->close();
    im.out.reset();
    im.running = false;
    if (im.decoder.joinable()) im.decoder.join();
    if (im.stems) im.stems->seek(im.offset);
    im.leadIn = leadIn;
    im.dur = im.stems ? im.stems->duration() : 0;
    im.wpos = 0, im.rpos = 0, im.cbFrames = 0, im.cbLen = 0;
    im.srcEnded = false, im.paused = false;
    im.endPos = UINT64_MAX;

    std::vector<std::string> ids;
    const std::string want = settings().get("audio_backend");
    if (!want.empty()) ids.push_back(want);
    for (const auto& id : gd::core::audio::available())
        if (id != want) ids.push_back(id);
    for (const auto& id : ids) {
        std::string err;
        auto o = gd::core::audio::create(id, err);
        if (!o) continue;
        gd::core::audio::Spec spec;
        spec.sampleRate = 48000, spec.channels = 2, spec.framesHint = 512;
        if (!o->open(spec, [p = impl_.get()](float* b, int f) { p->pull(b, f); }, err)) continue;
        if (o->spec().channels != 2) {
            o->close();
            continue;
        }
        im.devRate = o->spec().sampleRate;
        im.latency = o->latencyMs() / 1000.0;
        im.out = std::move(o);
        break;
    }
    im.cap = size_t(im.devRate);  // one second at most
    im.ring.assign(im.cap * 2, 0.f);
    // ~40 ms ahead of the output (at least four 512-frame periods).
    im.ahead = std::max<uint64_t>(uint64_t(im.devRate) / 25, 2048);
    im.ahead = std::min<uint64_t>(im.ahead.load(), im.cap / 2);
    im.underruns = 0;
    im.running = true;
    im.decoder = std::thread([p = impl_.get()] { p->decodeLoop(); });
    im.cbTime = nowNs();
    im.wallStart = nowNs(), im.wallPausedTotal = 0;
    if (im.out) {
        if (!im.out->start(error)) {
            SDL_Log("gd00: song: the output does not start (%s); the clock runs without sound", error.c_str());
            im.out.reset();
        } else {
            SDL_Log("gd00: song: output %s, %d Hz, latency %.1f ms", im.out->name().c_str(), im.devRate, im.latency * 1000);
        }
    } else {
        SDL_Log("gd00: song: no audio output; the clock runs without sound");
    }
    return true;
}

void SongPlayer::stop() {
    Impl& im = *impl_;
    if (im.out) im.out->close();
    im.out.reset();
    im.running = false;
    if (im.decoder.joinable()) im.decoder.join();
    im.stems.reset();
}

void SongPlayer::setPaused(bool p) {
    Impl& im = *impl_;
    if (im.paused.load() == p) return;
    if (!im.out) {
        if (p) im.wallPausedAt = nowNs();
        else im.wallPausedTotal += nowNs() - im.wallPausedAt;
    }
    im.paused = p;
}

bool SongPlayer::paused() const { return impl_->paused.load(); }

double SongPlayer::time() const {
    const Impl& im = *impl_;
    return im.frames() / im.devRate - im.leadIn - (im.out ? im.latency : 0.0) + im.offset;
}

double SongPlayer::duration() const { return impl_->dur; }

bool SongPlayer::ended() const {
    const Impl& im = *impl_;
    if (!im.stems) return false;
    return im.srcEnded.load() && im.rpos.load() >= im.endPos.load();
}

void SongPlayer::setStartOffset(double s) { impl_->offset = std::max(0.0, s); }

void SongPlayer::setPartGain(Part p, float gain) {
    if (impl_->stems) impl_->stems->setPartGain(p, gain);
}

void SongPlayer::setPartBend(Part p, float semitones) {
    if (impl_->stems) impl_->stems->setPartBend(p, semitones);
}

void SongPlayer::setVolume(float v) { impl_->volume = std::clamp(v, 0.f, 1.f); }

namespace {
// The whammy's bend: a 440 Hz tone bent a semitone down plays at ~415 Hz,
// without clicks, and back at 0 it is the dry signal again, sample for sample.
SelfTest tPitchBend("audio: whammy pitch bend (delay-line shifter)", [] {
    constexpr int kRate = 48000;
    PitchBend b;
    b.setRate(kRate);
    std::vector<float> buf(2 * 256);
    long long t = 0;
    auto block = [&](float semis, std::vector<float>& out) {
        for (int i = 0; i < 256; ++i) {
            const float x = std::sin(2 * 3.14159265f * 440.f * float(t + i) / kRate);
            buf[size_t(2 * i)] = buf[size_t(2 * i + 1)] = x;
        }
        b.process(buf.data(), 256, semis);
        for (int i = 0; i < 256; ++i) out.push_back(buf[size_t(2 * i)]);
        t += 256;
    };
    std::vector<float> out;
    for (int k = 0; k < 40; ++k) block(0, out);
    bool ok = !b.busy();
    out.clear();
    for (int k = 0; k < 200; ++k) block(-1.f, out);  // ~1 s bent
    ok = ok && b.busy();
    // The pitch: upward zero crossings over the last 0.5 s.
    int cross = 0;
    for (size_t i = out.size() - kRate / 2; i < out.size(); ++i) cross += out[i - 1] < 0 && out[i] >= 0;
    const float hz = float(cross) * 2;
    ok = ok && hz > 405 && hz < 425;
    float jump = 0;
    for (size_t i = 1; i < out.size(); ++i) jump = std::max(jump, std::fabs(out[i] - out[i - 1]));
    out.clear();
    for (int k = 0; k < 40; ++k) block(0, out);  // back
    for (size_t i = 1; i < out.size(); ++i) jump = std::max(jump, std::fabs(out[i] - out[i - 1]));
    ok = ok && jump < 0.15f && !b.busy();
    const float x = std::sin(2 * 3.14159265f * 440.f * float(t - 1) / kRate);
    return ok && std::fabs(out.back() - x) < 1e-4f;
});
}  // namespace

}  // namespace gd00
