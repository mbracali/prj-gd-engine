// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "ui/preview.h"

#include <algorithm>

#include "audio/music_player.h"

namespace gd00 {

namespace {
// Songs asked for that never played (no decoder for them): skipped by every
// screen from then on.
std::vector<std::string> bad_;
}  // namespace

void PreviewLoop::update(float dt, const std::vector<std::string>& keys, bool active) {
    cool_ = std::max(0.f, cool_ - dt);
    if (!active || keys.empty()) return;
    auto& mp = MusicPlayer::get();
    auto good = [&](const std::string& k) { return std::find(bad_.begin(), bad_.end(), k) == bad_.end(); };
    auto request = [&](const std::string& k) {
        want_ = k;
        mp.play(k);
        cool_ = 2.5f;
    };
    // The next song of keys after `at_` that can play (at_ itself last); false when none.
    auto advance = [&]() {
        for (size_t n = 1; n <= keys.size(); ++n) {
            const size_t i = (at_ + n) % keys.size();
            if (good(keys[i])) {
                at_ = i;
                return true;
            }
        }
        return false;
    };
    if (want_.empty() || std::find(keys.begin(), keys.end(), want_) == keys.end()) {
        at_ = keys.size() - 1;
        if (!advance()) return;
        want_ = keys[at_];
        if (mp.currentSong() != want_ || mp.paused()) request(want_);
        else cool_ = 0.5f;
        return;
    }
    if (mp.loading() || cool_ > 2.0f) return;  // a request on its way
    const std::string cur = mp.currentSong();
    if (cur != want_) {
        auto it = std::find(keys.begin(), keys.end(), cur);
        if (it != keys.end() && good(cur)) {  // another of the songs (fine)
            at_ = size_t(it - keys.begin()), want_ = cur;
            return;
        }
        // The jukebox moved on to a random song: the chosen one ended, or
        // could not play (no decoder for it): that one is left out.
        if (cool_ > 0) bad_.push_back(want_);
        if (!advance()) {
            if (!mp.paused()) mp.setPaused(true);  // silence rather than a random song
            return;
        }
        return request(keys[at_]);
    }
    // Nearly over: the next chosen song (or this one again) before the jukebox picks one.
    const double dur = mp.duration(), el = mp.elapsed();
    if (cool_ <= 0 && dur > 4 && el > dur - 1.5) {
        if (advance()) request(keys[at_]);
    }
}

}  // namespace gd00
