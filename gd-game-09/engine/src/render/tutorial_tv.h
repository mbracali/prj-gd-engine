// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

// Audit 3 batch 6 (A3-012, docs/spec/gd09_audit3_rules2.md 1.2): the
// tutorials put the track "into the TV" with two property anims of 30
// frames (two linear keys each) [C data]:
// - track/trackpanel.milo tutorials_tv_camera.anim: the HUD camera Cam.cam
//   y_fov 34.52 -> 60.0 degrees, screen_rect.y 0 -> -0.095;
// - track/tracksystem.milo tutorials_game_camera.anim: the game camera
//   game.cam y_fov 21.05 -> 36.59 degrees, screen_rect.y 0 -> -0.095.
// tutorial/globals/tv.dta animates them (range 0 30 / 30 0, period
// TV_PAUSE_DURATION) or sets their frame. The scripts reach them through
// {get_track_panel} find / {get_first_track} find (ui/natives_game.cpp);
// the track and HUD views read the frames here.
// GD09_TUTORIALTV_LEGACY=1: the frames stay 0 (full screen).
namespace tutorial_tv {

struct Anim {
    float from = 0, to = 0, period = 0;
    double startMs = -1;
    float frame(double nowMs) const {
        if (startMs < 0 || period <= 0) return to;
        const double t = std::clamp((nowMs - startMs) / (double(period) * 1000.0), 0.0, 1.0);
        return float(from + (to - from) * t);
    }
};

inline Anim& hud() {
    static Anim a;
    return a;
}
inline Anim& game() {
    static Anim a;
    return a;
}
inline bool legacy() {
    static const bool l = SDL_getenv("GD09_TUTORIALTV_LEGACY") != nullptr;
    return l;
}
inline double nowMs() { return double(SDL_GetTicksNS()) / 1e6; }
// 0 (full screen) .. 1 (in the TV).
inline float hudT() { return legacy() ? 0.0f : std::clamp(hud().frame(nowMs()) / 30.0f, 0.0f, 1.0f); }
inline float gameT() { return legacy() ? 0.0f : std::clamp(game().frame(nowMs()) / 30.0f, 0.0f, 1.0f); }
inline void reset() { hud() = {}, game() = {}; }
// The trackpanel triggers the scripts fire ({coop_track_panel find
// tutorial_setup.trig} trigger, tutorial_base.dta): the HUD view runs them.
inline std::vector<std::string>& pendingTriggers() {
    static std::vector<std::string> v;
    return v;
}
// The triggers fired in this tutorial: the trackpanel is not reloaded
// between lesson songs in the original, so they are run again after the
// HUD view's reset for the next lesson's song (App::loadSong).
inline std::vector<std::string>& firedTriggers() {
    static std::vector<std::string> v;
    return v;
}

// The camera's y_fov at t, from the data's two keys, scaled to the camera's
// own base (radians; the keys' first value is the base the data was made with).
inline float fov(float baseRad, float key0Deg, float key1Deg, float t) {
    if (t <= 0) return baseRad;
    const float k0 = key0Deg * 3.14159265f / 180.0f, k1 = key1Deg * 3.14159265f / 180.0f;
    const float target = baseRad * (k1 / k0);
    return baseRad + (target - baseRad) * t;
}

}  // namespace tutorial_tv
