// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// Keeps the menu jukebox (audio/music_player.h) on the songs a screen is
// about: one song's preview loops, a setlist's previews take turns. The
// jukebox on its own goes to a random song when one ends; a screen that
// previews (the song list, the play setup) calls update() every frame while
// it is on top, and the chosen songs come back before the random one is heard
// (a song nearly over fades to the next chosen one).
#include <string>
#include <vector>

namespace gd00 {

class PreviewLoop {
public:
    // keys: the songs to preview, in turn (one: it loops). active: the
    // screen is on top and wants music; nothing happens otherwise.
    void update(float dt, const std::vector<std::string>& keys, bool active);
    // Starts over from the first key at the next update.
    void reset() { want_.clear(), at_ = 0; }
    const std::string& current() const { return want_; }

private:
    std::string want_;
    size_t at_ = 0;
    float cool_ = 0;  // seconds before the next request (the player answers asynchronously)
};

}  // namespace gd00
