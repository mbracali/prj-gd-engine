// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Scripted menu drives for screenshots and tests: --walk <name> [--shot x.png].
#include <SDL3/SDL.h>

#include <map>
#include <vector>

#include "app/app.h"
#include "app/registry.h"

namespace gd00 {

namespace {
struct Step {
    float delay;
    Action action;
    float x = -1, y = -1;  // action None: a mouse click at this canvas point
    SDL_Keycode key = 0;   // a raw key (as a keyboard would send it, through Pads)
    bool keyUp = false;
};
using A = Action;
const std::map<std::string, std::vector<Step>>& walks() {
    static const std::map<std::string, std::vector<Step>> w = {
        // Career > Select a band (the submenu reveal)
        {"career", {{1.0f, A::Confirm}}},
        {"career_band", {{1.0f, A::Confirm}, {0.9f, A::Confirm}}},
        {"quickplay", {{1.0f, A::Down}, {0.3f, A::Confirm}}},
        {"options", {{1.0f, A::Down}, {0.2f, A::Down}, {0.2f, A::Down}, {0.2f, A::Down}, {0.3f, A::Confirm}}},
        {"graphics", {{1.0f, A::Down}, {0.2f, A::Down}, {0.2f, A::Down}, {0.2f, A::Down}, {0.3f, A::Confirm},
                      {0.8f, A::Down}, {0.2f, A::Confirm}}},
        {"back", {{1.0f, A::Confirm}, {0.9f, A::Back}}},
        // mouse: Career, then Select a band, then Jam session (a panel opened from a click)
        {"click_career", {{1.5f, A::None, 300, 375}, {1.0f, A::None, 700, 370}, {1.0f, A::None, 700, 380}}},
        // Options > Graphics, then AI Upscaling's dropdown / the first mode applied
        {"graphics_dropdown", {{1.0f, A::Down}, {0.2f, A::Down}, {0.2f, A::Down}, {0.2f, A::Down}, {0.3f, A::Confirm},
                               {0.8f, A::Down}, {0.2f, A::Confirm}, {0.9f, A::Down}, {0.1f, A::Down}, {0.1f, A::Down},
                               {0.1f, A::Down}, {0.1f, A::Down}, {0.1f, A::Down}, {0.1f, A::Down}, {0.1f, A::Down},
                               {0.1f, A::Down}, {0.1f, A::Down}, {0.1f, A::Down}, {0.1f, A::Down}, {0.5f, A::Confirm}}},
        // Enhanced: change Resolution (APPLY appears) / change it and APPLY it
        {"graphics_change", {{1.0f, A::Down}, {0.2f, A::Down}, {0.2f, A::Down}, {0.2f, A::Down}, {0.3f, A::Confirm},
                             {0.8f, A::Down}, {0.2f, A::Confirm}, {0.9f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.3f, A::Right}}},
        {"graphics_apply", {{1.0f, A::Down}, {0.2f, A::Down}, {0.2f, A::Down}, {0.2f, A::Down}, {0.3f, A::Confirm},
                            {0.8f, A::Down}, {0.2f, A::Confirm}, {0.9f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.3f, A::Right}, {0.6f, A::Orange}}},
        // Gamepads (yellow) > Configure / Test. The pads_* walks never save
        // controllers.json: captures stay in the edit copy.
        {"pads", {{1.0f, A::Gamepads}, {0.6f, A::Confirm}}},
        {"pads_bindto", {{1.0f, A::Gamepads}, {0.6f, A::Confirm}, {0.8f, A::Down}}},
        {"pads_customize", {{1.0f, A::Gamepads}, {0.6f, A::Confirm}, {0.8f, A::Down}, {0.2f, A::Down}, {0.2f, A::Down},
                            {0.3f, A::Confirm}, {0.8f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down},
                            {0.15f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}}},
        {"pads_capture", {{1.0f, A::Gamepads}, {0.6f, A::Confirm}, {0.8f, A::Down}, {0.2f, A::Down}, {0.2f, A::Down},
                          {0.3f, A::Confirm}, {0.8f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down},
                          {0.15f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.15f, A::Down}, {0.4f, A::Right},
                          {0.3f, A::Confirm}, {0.6f, A::None, -1, -1, SDLK_G}, {0.1f, A::None, -1, -1, SDLK_G, true},
                          {0.4f, A::Down}, {0.3f, A::Confirm}}},
        {"pads_test", {{1.0f, A::Gamepads}, {0.6f, A::Down}, {0.3f, A::Confirm}, {0.8f, A::None, -1, -1, SDLK_1},
                       {0.05f, A::None, -1, -1, SDLK_3}, {0.05f, A::None, -1, -1, SDLK_DOWN}}},
        // Quickplay > Single player: the song list / scrolled down and a group jump (Right)
        {"songs", {{1.0f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}}},
        {"songs_scroll", {{1.0f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {0.9f, A::Down}, {0.15f, A::Down},
                          {0.15f, A::Down}, {0.15f, A::Down}, {0.3f, A::Right}, {0.5f, A::Down}, {0.2f, A::Down}}},
        // four group jumps (Right): the last game's songs (Rock Band's album art)
        {"songs_groups", {{1.0f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {0.9f, A::Right}, {0.3f, A::Right},
                          {0.3f, A::Right}, {0.3f, A::Right}, {0.4f, A::Down}}},
        // a song picked (CONFIRM): the play setup opens over the list
        {"songs_pick", {{1.0f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {1.6f, A::Confirm}}},
        // a Rock Band song on drums: the play setup's PART to DRUMS, then PLAY (GD00_AUTOPLAY=1 for a bot)
        {"play_drums", {{1.0f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {0.9f, A::Right}, {0.3f, A::Right},
                        {0.3f, A::Right}, {0.3f, A::Right}, {0.6f, A::Down}, {0.4f, A::Confirm}, {2.0f, A::Up},
                        {0.3f, A::Up}, {0.3f, A::Left}, {0.4f, A::Down}, {0.3f, A::Down}, {0.3f, A::Confirm}}},
        // the list sorted by artist (BLUE)
        {"songs_sort", {{1.0f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {0.9f, A::Blue}, {0.4f, A::Blue},
                        {0.6f, A::Down}, {0.2f, A::Down}}},
        {"graphics_mode", {{1.0f, A::Down}, {0.2f, A::Down}, {0.2f, A::Down}, {0.2f, A::Down}, {0.3f, A::Confirm},
                           {0.8f, A::Down}, {0.2f, A::Confirm}, {0.9f, A::Down}, {0.3f, A::Confirm}}},
    };
    return w;
}
std::vector<Step> g_steps;
size_t g_next = 0;
float g_timer = 0;
}  // namespace

void startWalk(App&, const std::string& name) {
    auto it = walks().find(name);
    if (it == walks().end()) {
        SDL_Log("gd00: unknown walk '%s'", name.c_str());
        return;
    }
    g_steps = it->second;
    g_next = 0, g_timer = 0;
}

void updateWalk(App& app, float dt) {
    if (g_next >= g_steps.size()) return;
    g_timer += dt;
    if (g_timer >= g_steps[g_next].delay) {
        g_timer = 0;
        const Step& s = g_steps[g_next++];
        if (s.key != 0) {
            SDL_Event e{};
            e.type = s.keyUp ? SDL_EVENT_KEY_UP : SDL_EVENT_KEY_DOWN;
            e.key.key = s.key, e.key.down = !s.keyUp, e.key.timestamp = SDL_GetTicksNS();
            SDL_PushEvent(&e);
        } else if (s.action == A::None) app.injectClick(s.x, s.y);
        else app.send(s.action);
    }
}

}  // namespace gd00
