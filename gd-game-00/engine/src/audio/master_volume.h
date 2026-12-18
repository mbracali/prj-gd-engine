// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// The MASTER volume (Options > Volume Mix, the pause menu's VOLUME, the
// jukebox's volume): one gain every output of the game multiplies by (the
// sound effects, the jukebox / previews, the gameplay song). The App sets it
// from the "vol_master" setting; audio callbacks read it lock-free.
//
// In an audio callback, glide to it with a MasterFader (no zipper clicks
// while the player drags the slider):
//
//     MasterFader fader;                       // callback state
//     for (each frame i) { const float m = fader.next(); out[2*i] *= m; ... }
#include <algorithm>
#include <atomic>
#include <cmath>

namespace gd00 {

namespace detail {
inline std::atomic<float>& masterGain() {
    static std::atomic<float> g{0.64f};  // 80 % (the default)
    return g;
}
}  // namespace detail

// The slider's 0..100 % as a gain: a squared taper (equal steps sound even).
inline float volumeGain(int percent) {
    const float p = std::clamp(float(percent), 0.f, 100.f) / 100.f;
    return p * p;
}

// The master gain, 0..1 (safe from any thread).
inline float masterVolume() { return detail::masterGain().load(std::memory_order_relaxed); }
inline void setMasterVolume(float gain) {
    detail::masterGain().store(std::isfinite(gain) ? std::clamp(gain, 0.f, 1.f) : 1.f, std::memory_order_relaxed);
}

// Per-sample glide to masterVolume() (~10 ms), for an audio callback.
struct MasterFader {
    float cur = -1;
    float next() {
        const float t = masterVolume();
        if (cur < 0) cur = t;
        cur += (t - cur) * 0.0025f;
        if (std::fabs(t - cur) < 1e-5f) cur = t;
        return cur;
    }
};

}  // namespace gd00
