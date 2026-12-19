// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// The whammy's pitch bend (Guitar Hero 1 like): one stem, bent down while
// the bar is pushed, without ever drifting from the song's timeline.
//
// A delay-line pitch shifter: two read heads sweep a short delay (kWindowSec)
// in opposite halves, each faded in and out (sin^2, the two sum to 1); a
// delay growing at (1 - ratio) per sample plays the stem at `ratio` speed.
// The delay stays within one window, so the stem is at most kWindowSec behind
// while bent and exactly in time when not (the dry signal, crossfaded).
// Changes glide (kGlideSec, kFadeSec): no clicks.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace gd00 {

class PitchBend {
public:
    static constexpr double kWindowSec = 0.030;
    static constexpr double kGlideSec = 0.012;  // the bend follows the bar this fast
    static constexpr double kFadeSec = 0.020;   // dry <-> bent crossfade

    void setRate(int rate) {
        rate_ = std::max(1000, rate);
        win_ = float(kWindowSec * rate_);
        size_t n = 1;
        while (n < size_t(win_) + 8) n <<= 1;
        l_.assign(n, 0.f), r_.assign(n, 0.f);
        mask_ = n - 1;
        glide_ = float(1.0 - std::exp(-1.0 / (kGlideSec * rate_)));
        fadeStep_ = float(1.0 / (kFadeSec * rate_));
    }

    // True while it changes the sound (bent, or gliding back).
    bool busy() const { return wet_ > 0; }

    // In place, interleaved stereo; `semitones` <= 0 is the bend wanted now.
    void process(float* lr, int n, float semitones) {
        if (l_.empty()) setRate(48000);
        for (int i = 0; i < n; ++i) {
            const float xl = lr[2 * i], xr = lr[2 * i + 1];
            l_[w_ & mask_] = xl, r_[w_ & mask_] = xr;
            cur_ += (semitones - cur_) * glide_;
            const bool want = std::fabs(semitones) > 1e-3f || std::fabs(cur_) > 0.02f;
            wet_ = want ? std::min(1.f, wet_ + fadeStep_) : std::max(0.f, wet_ - fadeStep_);
            if (wet_ > 0) {
                const float ratio = std::exp2(cur_ / 12.f);
                phase_ += (1.f - ratio) / win_;
                phase_ -= std::floor(phase_);
                const float p2 = phase_ + 0.5f - (phase_ >= 0.5f ? 1.f : 0.f);
                const float s = std::sin(3.14159265f * phase_), g1 = s * s, g2 = 1.f - g1;
                float yl, yr, zl, zr;
                tap(phase_ * win_, yl, yr);
                tap(p2 * win_, zl, zr);
                const float bl = g1 * yl + g2 * zl, br = g1 * yr + g2 * zr;
                lr[2 * i] = xl + (bl - xl) * wet_, lr[2 * i + 1] = xr + (br - xr) * wet_;
            } else {
                cur_ = 0, phase_ = 0.5f;  // next bend starts with one head at half a window
            }
            ++w_;
        }
    }

private:
    void tap(float d, float& ol, float& orr) const {
        // Between w - di (newer) and w - di - 1 (older); integer indices (the
        // write count outgrows a float's precision in minutes).
        const float fd = std::floor(d), f = d - fd;
        const size_t a = size_t(w_ - uint64_t(fd)) & mask_, b = (a + mask_) & mask_;
        ol = l_[a] + (l_[b] - l_[a]) * f;
        orr = r_[a] + (r_[b] - r_[a]) * f;
    }

    int rate_ = 48000;
    float win_ = 1440;
    std::vector<float> l_, r_;
    size_t mask_ = 0;
    uint64_t w_ = 0;
    float cur_ = 0, wet_ = 0, phase_ = 0.5f, glide_ = 0.01f, fadeStep_ = 0.001f;
};

}  // namespace gd00
