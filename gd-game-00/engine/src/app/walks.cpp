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
        // the jukebox's volume bar clicked at 25 % (saves it; the pointer stays over it)
        {"jukebox_volume", {{2.5f, A::None, 1728, 804}}},
        // Options > Graphics, MASTER volume selected (GD00_ENHANCED_DEMO=volume), stepped down twice (saves
        // it), then down to the greyed mix rows (Right refused)
        {"options_volume", {{1.0f, A::Down}, {0.2f, A::Down}, {0.2f, A::Down}, {0.2f, A::Down}, {0.3f, A::Confirm},
                            {0.8f, A::Down}, {0.2f, A::Confirm}, {1.0f, A::Left}, {0.3f, A::Left}, {0.4f, A::Down},
                            {0.2f, A::Down}, {0.3f, A::Right}}},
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
        {"songs_pick", {{2.5f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {1.6f, A::Confirm}}},
        // a Rock Band song on drums: the play setup's step 1 down to DRUMS (picked), the difficulty
        // picked (READY), then PLAY! (GD00_AUTOPLAY=1 for a bot)
        {"play_drums", {{2.5f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {0.9f, A::Right}, {0.3f, A::Right},
                        {0.3f, A::Right}, {0.3f, A::Right}, {0.6f, A::Down}, {0.4f, A::Confirm}, {2.0f, A::Down},
                        {0.3f, A::Down}, {0.3f, A::Confirm}, {0.4f, A::Confirm}, {0.4f, A::Confirm}}},
        // the list sorted by artist (BLUE)
        {"songs_sort", {{1.0f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {0.9f, A::Blue}, {0.4f, A::Blue},
                        {0.6f, A::Down}, {0.2f, A::Down}}},
        // mouse (GD00_SDL_MOUSE=1 sends them as real SDL events): Options > Graphics, then a row click
        {"mouse_options", {{1.5f, A::None, 220, 708}, {1.0f, A::None, 240, 458}, {1.2f, A::None, 600, 420}}},
        // mouse: Gamepads > Configure, then PLAYER 2's card
        {"mouse_pads", {{1.5f, A::None, 240, 625}, {1.0f, A::None, 300, 375}, {1.2f, A::None, 300, 560}}},
        // mouse: Gamepads > Configure, the TEST pill, then a click on the test view (must not reach the cards)
        {"mouse_pads_test", {{1.5f, A::None, 240, 625}, {1.0f, A::None, 300, 375}, {1.2f, A::None, 420, 1010},
                             {1.0f, A::None, 300, 560}}},
        // mouse: pointer moves over empty space (the wall's parallax push and lean), corner to corner
        {"mouse_parallax", {{1.2f, A::None, 900, 1000}, {0.05f, A::None, 900, 880}, {0.05f, A::None, 900, 760},
                            {0.05f, A::None, 900, 640}, {0.05f, A::None, 900, 520}, {0.05f, A::None, 900, 400},
                            {0.05f, A::None, 900, 280}, {0.05f, A::None, 900, 160}, {0.05f, A::None, 900, 40}}},
        // Career > Select a band (the saved bands + CREATE NEW BAND). Set
        // GD00_BANDS_DIR to a scratch folder: the career_new_band* walks save a band.
        {"career_bands", {{1.0f, A::Confirm}, {0.9f, A::Confirm}}},
        // CREATE NEW BAND: the NAME YOUR BAND dialog / "Jam2" typed on the letter wheel
        {"career_name", {{1.0f, A::Confirm}, {0.9f, A::Confirm}, {0.9f, A::Up}, {0.4f, A::Confirm}}},
        {"career_name_typed", {{1.0f, A::Confirm}, {0.9f, A::Confirm}, {0.9f, A::Up}, {0.4f, A::Confirm}, {0.9f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.2f, A::Confirm}, {0.2f, A::Up}, {0.06f, A::Up}, {0.06f, A::Up}, {0.06f, A::Up}, {0.06f, A::Up}, {0.06f, A::Up}, {0.06f, A::Up}, {0.06f, A::Up}, {0.06f, A::Up}, {0.2f, A::Confirm}, {0.2f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.2f, A::Confirm}, {0.2f, A::Gamepads}, {0.2f, A::Gamepads}, {0.2f, A::Down}, {0.2f, A::Down}, {0.2f, A::Confirm}}},
        // ... CREATE (orange): the band's menu, its card in News & Updates' place / then BACK (the news returns)
        {"career_new_band", {{1.0f, A::Confirm}, {0.9f, A::Confirm}, {0.9f, A::Up}, {0.4f, A::Confirm}, {0.9f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.2f, A::Confirm}, {0.2f, A::Up}, {0.06f, A::Up}, {0.06f, A::Up}, {0.06f, A::Up}, {0.06f, A::Up}, {0.06f, A::Up}, {0.06f, A::Up}, {0.06f, A::Up}, {0.06f, A::Up}, {0.2f, A::Confirm}, {0.2f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.2f, A::Confirm}, {0.2f, A::Gamepads}, {0.2f, A::Gamepads}, {0.2f, A::Down}, {0.2f, A::Down}, {0.2f, A::Confirm}, {0.4f, A::Orange}}},
        {"career_new_band_back", {{1.0f, A::Confirm}, {0.9f, A::Confirm}, {0.9f, A::Up}, {0.4f, A::Confirm}, {0.9f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.2f, A::Confirm}, {0.2f, A::Up}, {0.06f, A::Up}, {0.06f, A::Up}, {0.06f, A::Up}, {0.06f, A::Up}, {0.06f, A::Up}, {0.06f, A::Up}, {0.06f, A::Up}, {0.06f, A::Up}, {0.2f, A::Confirm}, {0.2f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.06f, A::Down}, {0.2f, A::Confirm}, {0.2f, A::Gamepads}, {0.2f, A::Gamepads}, {0.2f, A::Down}, {0.2f, A::Down}, {0.2f, A::Confirm}, {0.4f, A::Orange}, {1.5f, A::Back}}},
        // mouse (canvas 1920 wide): OK clicked with an empty name (refused, the box shakes) / CANCEL clicked
        {"career_name_mouse", {{1.0f, A::Confirm}, {0.9f, A::Confirm}, {0.9f, A::Up}, {0.4f, A::Confirm}, {0.8f, A::None, 1300, 680}}},
        {"career_name_cancel", {{1.0f, A::Confirm}, {0.9f, A::Confirm}, {0.9f, A::Up}, {0.4f, A::Confirm}, {0.8f, A::None, 1060, 676}}},
        // the song list's search: the SEARCH chip clicked (the box opens; GD00_SONG_SEARCH=<text> starts
        // the list with a search) / BLUE tapped twice (two sorts) then the search chip's clear (X) clicked
        {"songs_search", {{1.6f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {1.2f, A::None, 420, 205}}},
        {"songs_search_clear", {{1.6f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {1.2f, A::Blue}, {0.4f, A::Blue},
                                {0.6f, A::None, 520, 205}}},
        // the right panel: a Rock Band song (four group jumps), then its game pill clicked
        {"songs_rb", {{1.6f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {0.9f, A::Right}, {0.3f, A::Right},
                      {0.3f, A::Right}, {0.3f, A::Right}, {0.4f, A::Down}}},
        {"songs_gh3", {{1.6f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {0.9f, A::Right}, {0.3f, A::Right},
                       {0.3f, A::Right}, {0.4f, A::Down}, {0.2f, A::Down}}},
        // Quickplay's first song played (GD00_PLAY_AUTOSTART=1; GD00_PLAY_PART / _DIFF / _SEEK, GD00_AUTOPLAY=1),
        // then paused (Back) / the pause menu's OPTIONS / GAMEPADS opened over the song
        {"play", {{2.5f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {1.6f, A::Confirm}}},
        // a Rock Band song played (four group jumps; GD00_PLAY_PART=drums for the drums)
        {"play_rb", {{2.5f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {0.9f, A::Right}, {0.3f, A::Right},
                     {0.3f, A::Right}, {0.3f, A::Right}, {0.4f, A::Down}, {0.6f, A::Confirm}}},
        {"play_pause", {{2.5f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {1.6f, A::Confirm}, {7.0f, A::Back}}},
        {"play_pause_options", {{2.5f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {1.6f, A::Confirm}, {7.0f, A::Back},
                                {0.5f, A::Down}, {0.2f, A::Down}, {0.3f, A::Confirm}}},
        {"play_pause_gamepads", {{2.5f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {1.6f, A::Confirm}, {7.0f, A::Back},
                                 {0.5f, A::Up}, {0.2f, A::Up}, {0.3f, A::Confirm}}},
        // the pause menu's VOLUME opened over the song
        {"play_pause_volume", {{2.5f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {1.6f, A::Confirm}, {7.0f, A::Back},
                               {0.5f, A::Down}, {0.2f, A::Down}, {0.2f, A::Down}, {0.3f, A::Confirm}}},
        // the song-complete screen's MAIN MENU clicked (GD00_PLAY_AUTOSTART=1 GD00_AUTOPLAY=1 GD00_PLAY_SEEK=178)
        {"play_end_click", {{2.5f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {1.6f, A::Confirm}, {24.0f, A::None, 1380, 718}}},
        // the pause menu's OPTIONS clicked with the mouse
        {"play_pause_click", {{2.5f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {1.6f, A::Confirm}, {7.0f, A::Back},
                              {0.6f, A::None, 960, 560}}},
        // the setlist: GREEN (the keyboard's 1) held on three songs (a GH3 song, then two Rock Band
        // songs), the tray top right / then picked (GREEN tapped): the play setup with the setlist
        {"setlist_add", {{2.5f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {0.9f, A::Right}, {0.3f, A::Right},
                         {0.3f, A::Right}, {0.4f, A::Down}, {0.4f, A::None, -1, -1, SDLK_1}, {0.7f, A::None, -1, -1, SDLK_1, true},
                         {0.3f, A::Right}, {0.4f, A::Down}, {0.4f, A::None, -1, -1, SDLK_1}, {0.7f, A::None, -1, -1, SDLK_1, true},
                         {0.3f, A::Down}, {0.4f, A::None, -1, -1, SDLK_1}, {0.7f, A::None, -1, -1, SDLK_1, true}}},
        {"setlist_play", {{2.5f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {0.9f, A::Right}, {0.3f, A::Right},
                          {0.3f, A::Right}, {0.4f, A::Down}, {0.4f, A::None, -1, -1, SDLK_1}, {0.7f, A::None, -1, -1, SDLK_1, true},
                          {0.3f, A::Right}, {0.4f, A::Down}, {0.4f, A::None, -1, -1, SDLK_1}, {0.7f, A::None, -1, -1, SDLK_1, true},
                          {0.3f, A::Down}, {0.4f, A::None, -1, -1, SDLK_1}, {0.7f, A::None, -1, -1, SDLK_1, true},
                          {0.6f, A::Confirm}}},
        // a Rock Band song picked: the play setup (the cover flies in; GD00_SETUP_PLAYERS=2 for two players)
        {"setup_players", {{2.5f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {0.9f, A::Right}, {0.3f, A::Right},
                           {0.3f, A::Right}, {0.3f, A::Right}, {0.6f, A::Down}, {0.4f, A::Confirm}}},
        // the play setup's steps (GD00_SETUP_PLAYERS=2): player 1 picks GUITAR (DIFFICULTY), ORANGE to
        // player 2, BASS picked, its cursor down to HARD / player 1 READY, player 2 on DIFFICULTY /
        // both READY (PLAY! lit) / then BACK on player 2 (back to its DIFFICULTY)
        {"setup_diff", {{2.5f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {0.9f, A::Right}, {0.3f, A::Right},
                        {0.3f, A::Right}, {0.3f, A::Right}, {0.6f, A::Down}, {0.4f, A::Confirm}, {2.0f, A::Confirm},
                        {0.4f, A::Orange}, {0.3f, A::Confirm}, {0.3f, A::Down}}},
        {"setup_ready", {{2.5f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {0.9f, A::Right}, {0.3f, A::Right},
                         {0.3f, A::Right}, {0.3f, A::Right}, {0.6f, A::Down}, {0.4f, A::Confirm}, {2.0f, A::Confirm},
                         {0.3f, A::Confirm}, {0.4f, A::Orange}, {0.3f, A::Confirm}}},
        {"setup_all_ready", {{2.5f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {0.9f, A::Right}, {0.3f, A::Right},
                             {0.3f, A::Right}, {0.3f, A::Right}, {0.6f, A::Down}, {0.4f, A::Confirm}, {2.0f, A::Confirm},
                             {0.3f, A::Confirm}, {0.4f, A::Orange}, {0.3f, A::Confirm}, {0.3f, A::Confirm}}},
        {"setup_back", {{2.5f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {0.9f, A::Right}, {0.3f, A::Right},
                        {0.3f, A::Right}, {0.3f, A::Right}, {0.6f, A::Down}, {0.4f, A::Confirm}, {2.0f, A::Confirm},
                        {0.3f, A::Confirm}, {0.4f, A::Orange}, {0.3f, A::Confirm}, {0.3f, A::Confirm}, {0.4f, A::Back}}},
        // mouse: player 3's JOIN clicked, player 1's GUITAR clicked (DIFFICULTY), EXPERT clicked (READY),
        // then player 3's DRUMS clicked (its DIFFICULTY step)
        {"setup_mouse", {{2.5f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {0.9f, A::Right}, {0.3f, A::Right},
                         {0.3f, A::Right}, {0.3f, A::Right}, {0.6f, A::Down}, {0.4f, A::Confirm}, {2.0f, A::None, 1410, 600},
                         {0.6f, A::None, 818, 457}, {0.6f, A::None, 818, 778}, {0.6f, A::None, 1410, 630}}},
        // a two-song setlist played through (GD00_PLAY_AUTOSTART=1 GD00_AUTOPLAY=1 GD00_PLAY_SEEK=205):
        // GREEN tapped every 2 s from the first song's end on (CONTINUE, then UP NEXT starts at once)
        {"setlist_next", {{2.5f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {0.9f, A::Right}, {0.3f, A::Right},
                          {0.3f, A::Right}, {0.3f, A::Right}, {0.6f, A::Down}, {0.4f, A::None, -1, -1, SDLK_1},
                          {0.7f, A::None, -1, -1, SDLK_1, true}, {0.3f, A::Down}, {0.4f, A::None, -1, -1, SDLK_1},
                          {0.7f, A::None, -1, -1, SDLK_1, true}, {0.6f, A::Confirm}, {16.0f, A::Confirm}, {2.0f, A::Confirm},
                          {2.0f, A::Confirm}, {2.0f, A::Confirm}, {2.0f, A::Confirm}, {2.0f, A::Confirm}, {2.0f, A::Confirm}}},
        // mouse: a row clicked (selected; its + shows), then its + clicked: the song joins the setlist
        {"setlist_mouse", {{2.5f, A::Down}, {0.3f, A::Confirm}, {0.6f, A::Confirm}, {1.2f, A::None, 600, 481},
                           {0.5f, A::None, 925, 481}, {0.6f, A::None, 600, 633}, {0.5f, A::None, 925, 633}}},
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
