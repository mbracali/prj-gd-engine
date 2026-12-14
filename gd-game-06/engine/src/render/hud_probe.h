// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <algorithm>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>

// Gate 6's HUD probe (tests/walk.h WalkHost::walkHudElements): what the HUDs
// drew since the song started. Hud2D (one player) draws its sprites by
// texture, so it reports textures (the most drawn in one frame, to tell the
// six tubes or five lights apart); Hud2P reports its element instances. Both
// report the texts of hud_screen_elements they drew. App maps it to the
// disc's element list. Only the render thread writes it.
struct HudProbe {
    bool active = false;
    bool twoPlayer = false;                                  // Hud2P drew this song
    std::map<std::pair<int, uint32_t>, int> textureMax;      // (player 0/1, texture) -> most draws in one frame
    std::map<std::pair<int, uint32_t>, int> frame;           // this frame's counts
    std::set<std::pair<int, uint32_t>> instances;            // (player, element_id) drawn (Hud2P)
    std::set<std::pair<int, uint32_t>> placed;               // (player, element_id) laid out on screen (Hud2P containers)
    std::set<std::pair<int, std::string>> texts;             // (player, text) drawn
    void reset() { *this = HudProbe{}, active = true; }
    void texture(int player, uint32_t tex) { ++frame[{player, tex}]; }
    void endFrame() {
        for (const auto& [k, n] : frame) textureMax[k] = std::max(textureMax[k], n);
        frame.clear();
    }
    static HudProbe& get() {
        static HudProbe p;
        return p;
    }
};
