// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// The port's Enhanced Options: the universal Enhanced menu
// (universal_mechanisms.md 1.2.2) as gd02 0.1.8 has it (gd-game-02/engine/
// src/ui/enhanced_panel.cpp, itself gd01's EnhancedPanel): its sections,
// rows, check boxes, dropdowns, scrollbar, Back / Export / Import,
// explanation box and mouse, in the game's menu font and colours (PortDraw)
// over a still shot of a venue (docs/guidelines/universal_launcher.md).
#include "ui/enhanced_panel.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "render/canvas.h"
#include "ui/port_draw.h"
#include "ui/ui_host.h"
#include "ui/ui_manager.h"
#include "ui/ui_objects.h"

namespace ui {

const std::vector<EnhancedSetting>& enhancedSettings() {
    // The doc's ranges (universal_mechanisms.md 1.2.2). The first value is
    // the default, the original game's look (GD03-019): windowed, the PS2's
    // 60 frames a second, no counter, the window's own resolution, the PS2's
    // 4:3 picture (GD03-016), every effect off (Bokeh Medium and Particles
    // Original are the game's own), HDR None. The mouse is a control, not a
    // look: it starts on, as in every gd-game. The Steam Deck's and
    // Android's differ (App's deckDefault).
    static const std::vector<EnhancedSetting> k = {
        {"mouse", {"on", "off"}},
        {"shake_whammy", {"on", "off"}},
        {"touch", {"off", "on"}},
        {"screen_mode", {"windowed", "fullscreen", "borderless"}},
        {"screen_fit", {"fit", "stretch"}},  // W12F-20 (#150): fit (letterboxed, as before) or stretch
        {"max_fps", {"60", "120", "144", "240", "unlimited"}},
        {"fps_counter", {"off", "on"}},
        {"hdr", {"none", "emulated", "true"}},
        // Enhanced > Performance > Graphics / Audio backend (GDCORE-009,
        // engine-backend-guidelines.md 4): read once at start-up
        // (startupGraphicsBackend / startupAudioBackend in app.h); no mode
        // changes them. Only what this build offers (no OpenGL on macOS, rule 7).
        // The first value is the default. Wave 20261118 §4 (owner): the shared
        // core backend everywhere — Vulkan on Windows, Linux, Steam Deck and
        // Android; sdl3 on macOS. "local" stays selectable for now (removed in
        // the later per-game step). (Supersedes GDALL-050's macOS/Android=local.)
#if defined(__APPLE__)
        {"graphics_backend", {"sdl3", "vulkan", "local"}},
#elif defined(__ANDROID__)
        {"graphics_backend", {"vulkan", "sdl3", "local", "opengl3"}},
#else
        {"graphics_backend", {"vulkan", "local", "sdl3", "opengl3"}},
#endif
        // Audio: miniaudio everywhere (wave 20261118 §4). "local" kept for now.
        {"audio_backend", {"miniaudio", "local", "openal", "faudio"}},
        {"internal_res", {"0", "448", "480", "720", "800", "900", "1080", "1440", "2160"}},
        {"widescreen", {"off", "on"}},
        {"sharp_ui", {"off", "on"}},
        {"antialiasing", {"none", "fxaa", "ssaa", "taa"}},
        // FSR 3.1 and DLSS run through gd01's Vulkan upscaler, not in gd03 (GL): a saved one loads as none.
        {"ai_upscaling", {"none", "fsr1"}},
        {"ai_upscaling_mode", {"quality", "balanced", "performance"}},
        {"bokeh", {"medium", "none", "light", "strong", "stronger"}},
        {"particles", {"original", "none", "2x"}},
        {"bloom", {"none", "original", "2x", "3x"}},
        {"cinematic_color", {"off", "on"}},
        {"color_grade", {"off", "warm", "cold", "vintage", "noir", "neon", "sepia"}},
        {"film_grain", {"none", "light", "medium", "strong", "stronger"}},
        {"chromatic", {"none", "light", "medium", "strong"}},
        {"ssao", {"none", "light", "medium", "strong", "stronger"}},
        {"sharpening", {"off", "low", "high"}},
        {"star_blur", {"none", "light", "medium", "strong", "stronger"}},
        {"no_effects", {"off", "on"}},
        {"shadows_all", {"off", "on"}},
        {"more_lights", {"none", "1.5x", "2x", "2.5x"}},
        {"light_dust", {"none", "1.5x", "2x", "2.5x"}},
        {"no_shaky_cam", {"off", "on"}},
        {"skip_intro", {"off", "on"}},  // W12F-15 (#169): off, as the original
        {"no_fail", {"off", "on"}},
        {"autoplay", {"off", "on"}},
        {"hopo_mode", {"original", "forgiving"}},
        {"easy_chords", {"off", "on"}},  // Accessibility (GDALL-039): off, as the original
        // Cheats & Enhancers > Song Speed / Track Speed (GDALL-053 / 054): the
        // keys and values of every game (gd-engine-core speed_options.h).
        {"song_speed", {"100", "50", "60", "70", "80", "90", "110", "120", "130", "140", "150", "160", "170", "180", "190", "200"}},
        {"track_speed", {"1", "0.5", "0.75", "1.25", "1.5", "1.75", "2", "2.25", "2.5", "2.75", "3", "3.25", "3.5"}},
        {"dev_key_cheats", {"off", "on"}},
        {"audio_offset", {}, -300, 500},
        {"video_offset", {}, -300, 500},
        // Enhanced > HDR White / Black Level (#80): True HDR's paper white (nits,
        // a whole number; default 203 via platformDefault) and the black floor
        // (nits, 0.05 steps as a value list so fractions validate; default 0.00).
        {"hdr_white", {}, 80, 480},
        {"hdr_black", {"0.00", "0.05", "0.10", "0.15", "0.20", "0.25", "0.30", "0.35", "0.40", "0.45", "0.50", "0.55",
                       "0.60", "0.65", "0.70", "0.75", "0.80", "0.85", "0.90", "0.95", "1.00"}},
    };
    return k;
}

const EnhancedSetting* enhancedSetting(const std::string& key) {
    for (const EnhancedSetting& e : enhancedSettings())
        if (key == e.key) return &e;
    return nullptr;
}

const char* platformDefault(const std::string& key, bool deck, bool android) {
    // Wave 20261118 §4 (owner): the per-OS start-up defaults. These win over
    // each setting's list front; keys not here fall to the list front (the
    // original look). Fleet defaults for every platform, plus the handheld
    // (Steam Deck / Android) rows.
    const bool handheld = deck || android;
    if (key == "touch" || key == "shake_whammy") return handheld ? "on" : "off";
    if (key == "max_fps") {
        if (handheld) return "60";
#if defined(_WIN32) || defined(__APPLE__)
        return "120";  // Windows and macOS
#else
        return "60";   // Linux
#endif
    }
    if (key == "fps_counter") return "on";
    if (key == "screen_mode") return "borderless";  // Full Screen (No Border)
    if (key == "internal_res") return "1080";
    if (key == "sharp_ui") return "on";
    if (key == "widescreen") return "on";
    if (key == "bloom") return "none";
    if (key == "hdr_white") return "203";  // True HDR reference paper white (#80)
    return nullptr;
}

bool enhancedValid(const EnhancedSetting& s, const std::string& value) {
    if (s.values.empty()) {
        char* end = nullptr;
        const long ms = std::strtol(value.c_str(), &end, 10);
        return !value.empty() && end && *end == 0 && ms >= s.lo && ms <= s.hi;
    }
    for (const char* v : s.values)
        if (value == v) return true;
    return false;
}

namespace {
using Values = std::map<std::string, std::string>;
// Every effect at its lowest, at the original's look and at its highest
// (gd01's enhancedPreset); Remove All Effects off in each.
const Values& lowest() {
    static const Values v = {
        {"bokeh", "none"},        {"particles", "none"},   {"bloom", "none"},          {"cinematic_color", "off"},
        {"film_grain", "none"},   {"chromatic", "none"},   {"ssao", "none"},
        {"star_blur", "none"},    {"shadows_all", "off"},  {"more_lights", "none"},    {"light_dust", "none"},
        {"color_grade", "off"},  {"sharpening", "off"},      {"antialiasing", "none"},
        {"ai_upscaling", "none"}, {"sharp_ui", "off"},     {"no_effects", "off"},       {"hdr", "none"}};
    return v;
}
Values originalLook() {
    Values v = lowest();
    v["bokeh"] = "medium";  // the game's own depth of field (its camera shots')
    v["particles"] = "original";
    return v;
}
const Values& highest() {
    static const Values v = {
        {"bokeh", "stronger"},     {"particles", "2x"},      {"bloom", "3x"},            {"cinematic_color", "on"},
        {"film_grain", "stronger"}, {"chromatic", "strong"}, {"ssao", "stronger"},
        {"star_blur", "stronger"}, {"shadows_all", "on"},    {"more_lights", "2.5x"},    {"light_dust", "2.5x"},
        {"color_grade", "off"},   {"sharpening", "low"},      {"antialiasing", "taa"},
        {"ai_upscaling", "none"},  {"sharp_ui", "on"},       {"no_effects", "off"},      {"hdr", "emulated"}};
    return v;
}
std::vector<std::pair<std::string, std::string>> with(Values base, std::initializer_list<std::pair<const char*, const char*>> over) {
    for (const auto& [k, v] : over) base[k] = v;
    return {base.begin(), base.end()};
}
}  // namespace

std::vector<std::pair<std::string, std::string>> enhancedPreset(const std::string& mode) {
    if (mode == "steam_deck")  // light effects that hold 60 FPS on a handheld (gd01's)
        return with(originalLook(), {{"screen_mode", "fullscreen"}, {"max_fps", "60"}, {"internal_res", "800"}, {"bloom", "original"},
                                     {"cinematic_color", "on"}, {"star_blur", "light"}, {"antialiasing", "fxaa"}, {"sharp_ui", "on"},
                                     {"fps_counter", "off"}});
    // The original's look at 60 FPS; the window and the resolution stay.
    if (mode == "original") return with(originalLook(), {{"max_fps", "60"}});
    if (mode == "clean")  // no effects, a sharp full HD picture
        return with(lowest(), {{"internal_res", "1080"}, {"max_fps", "120"}, {"particles", "original"}, {"antialiasing", "fxaa"}, {"sharp_ui", "on"}});
    if (mode == "max_hd") return with(highest(), {{"internal_res", "1080"}, {"max_fps", "240"}});
    if (mode == "max_4k") return with(highest(), {{"internal_res", "2160"}, {"max_fps", "240"}});
    if (mode == "budget") return with(lowest(), {{"max_fps", "60"}, {"internal_res", "720"}});
    if (mode == "good_old_days")  // every effect, in sepia, at the PS2's resolution (gd01's)
        return with(highest(), {{"color_grade", "sepia"}, {"internal_res", "448"}, {"max_fps", "60"}, {"antialiasing", "none"}, {"hdr", "none"}});
    return {};
}

void migrateEnhanced(Json& e) {
    // gd02 0.1.7's values (a settings file brought over from it), as gd02 maps them.
    if (e.type != Json::Type::Object) return;
    auto map = [&](const char* key, std::initializer_list<std::pair<const char*, const char*>> m) {
        if (!e.has(key)) return;
        const std::string from = e[key].str();
        for (const auto& [a, b] : m)
            if (from == a) {
                e.set(key, Json::string(b));
                return;
            }
    };
    map("bokeh", {{"regular", "medium"}});
    map("particles", {{"on", "original"}, {"off", "none"}});
    map("bloom", {{"off", "none"}, {"low", "original"}, {"medium", "2x"}, {"high", "3x"}});
    map("film_grain", {{"off", "none"}});
    map("chromatic", {{"on", "medium"}, {"off", "none"}});
    map("ssao", {{"on", "medium"}, {"off", "none"}});
    map("star_blur", {{"high", "strong"}});
    map("more_lights", {{"off", "none"}, {"subtle", "1.5x"}, {"strong", "2x"}});
    map("light_dust", {{"on", "1.5x"}, {"off", "none"}});
    // XInput and Rock Band guitars are always on; Ground Fog and Light
    // Streaks were removed from every game (0.0.2): their values are dropped.
    // Graphics / Audio backend: a value this build cannot offer (an unknown
    // id, OpenGL3 on macOS) is dropped (GDCORE-009).
    auto backendKept = [](const std::string& k, const Json& v) {
        if (k != "graphics_backend" && k != "audio_backend") return true;
        const EnhancedSetting* s = enhancedSetting(k);
        return v.type == Json::Type::String && s && enhancedValid(*s, v.str());
    };
    // Wave 20261118 §4 (supersedes GDALL-050): an older file's old-default
    // "local" backends take the new core defaults once — graphics to Vulkan /
    // sdl3, audio to miniaudio; a non-local choice the player made stays. The
    // new fleet defaults themselves (FPS counter on, full-screen no border,
    // 1080p, sharp UI, bloom off, widescreen on, per-OS max-fps/touch/shake)
    // apply to a fresh enhanced.json (App::enhancedValue / platformDefault); an
    // existing file keeps its other values.
    const bool older = !e.has("settings_version") || e["settings_version"].num() < kEnhancedVersion;
    if (older) {
        if (e.has("graphics_backend") && e["graphics_backend"].str() == "local")
            e.set("graphics_backend", Json::string(defaultGraphicsBackend()));
        if (e.has("audio_backend") && e["audio_backend"].str() == "local")
            e.set("audio_backend", Json::string("miniaudio"));
    }
    Json kept = Json::object();
    for (const auto& [k, v] : e.o)
        if (k != "xinput" && k != "rockband" && k != "ground_fog" && k != "light_streaks" && backendKept(k, v)) kept.set(k, v);
    kept.set("settings_version", Json::number(kEnhancedVersion));
    e = std::move(kept);
}

std::string defaultGraphicsBackend() {
    const EnhancedSetting* s = enhancedSetting("graphics_backend");
    return s && !s->values.empty() ? s->values.front() : std::string("local");
}

namespace {

// Offset (W12F-37): a number of ms set by hand, Left / Right in 1 or 10 ms steps.
enum class Kind { Section, Separator, Check, Choice, Button, Cheat, Slider, Offset };
struct Option {
    const char* value;
    const char* label;
    bool ok = true;  // false: not in gd03 (shown, cannot be chosen)
};
struct Item {
    Kind kind;
    const char* key;   // the setting (enhanced.json), the button's action, or the cheat (its locale token)
    const char* name;  // "" for a cheat: the game's own name (its locale token)
    bool ready;        // false: not in gd03 yet (greyed, cannot be chosen)
    const char* help;
    std::vector<Option> options = {};
    const char* needs = nullptr;  // shown only while this setting is on (a check) or not none / off (a choice)
    const char* needsValue = nullptr;  // with `needs`: shown only while that setting equals this exact value
    // A Slider's range (enhanced.json stores the number as a string): smin to
    // smax in steps of sstep, with `unit` drawn after the value (#80).
    float smin = 0, smax = 0, sstep = 1;
    const char* unit = "";
};

// gd02's list (gd01's), in the doc's sections and order, with its
// explanations (the console's names changed; the cheats' codes are this
// disc's, config/long_cheats.dta); gd03's own Widescreen (16:9)
// after Resolution, and gd02's rows otherwise. Ground Fog
// and Light Streaks are not here (removed from every game, 10-30).
const std::vector<Item>& items() {
    static const std::vector<Item> k = {
        // universal_mechanisms.md 1.2.2: MODES, CONTROLS, PERFORMANCE &
        // GRAPHICS, CHEATS & ENHANCERS, in the doc's order (gd01's list).
        // Modes are presets (enhancedPreset): one click sets every value they name.
        {Kind::Section, "modes", "MODES", true, "Presets: one click sets many options below at once."},
        {Kind::Button, "mode_steam_deck", "Steam Deck", true,
         "Sets the options to run best on a handheld PC such as the Steam Deck: full screen at 60 FPS, an 800p internal "
         "resolution and light effects (original bloom, cinematic colour, a light Star Power blur, FXAA). You can still "
         "change any option afterwards."},
        {Kind::Button, "mode_original", "Original Feel", true,
         "Looks like the original PS2 game: every enhanced effect off, the original depth of field and particles, 60 "
         "FPS. The window, the resolution and the picture's shape stay as they are. This is how the game starts."},
        {Kind::Button, "mode_clean", "Clean Image", true,
         "Removes every enhanced effect for a clean, sharp picture: full HD (1080p) internal resolution, FXAA, sharper "
         "text and sprites, 120 FPS."},
        {Kind::Button, "mode_max_hd", "Max Out (Full HD)", true,
         "Every effect at its strongest at a full HD (1080p) internal resolution, up to 240 FPS. Needs a strong GPU."},
        {Kind::Button, "mode_max_4k", "Max Out (4K)", true,
         "Every effect at its strongest at a 4K (2160p) internal resolution, up to 240 FPS. Needs a very strong GPU."},
        {Kind::Button, "mode_budget", "Rocking on a Budget", true,
         "Every effect at its lowest (even the original particles and depth of field are off) at 720p and 60 FPS, for "
         "slow computers."},
        {Kind::Button, "mode_good_old_days", "Good Old Days", true,
         "Every effect at its strongest, in sepia, at the PlayStation 2's resolution (448p), 60 FPS."},
        {Kind::Separator, "", "", true, ""},
        {Kind::Section, "controls", "CONTROLS", true, "Gamepads, mouse, touch and your setup's delay."},
        {Kind::Button, "gamepads", "Gamepads", true,
         "The Gamepad menu: each player's instrument and device, and every device's buttons (two per control), lit as "
         "you press them. Also on the main menu's yellow fret."},
        {Kind::Check, "mouse", "Enable Mouse Selection", true,
         "Point at a menu entry to highlight it and click to choose it; a right click goes back and the mouse wheel "
         "scrolls lists. The help bar's buttons (SELECT, BACK, START, UP / DOWN) are clickable too. Hovering works only "
         "while the game window has focus; the pointer hides after a few seconds, when a key or a button is pressed, and "
         "during a song. Mouse buttons are never used as game buttons."},
#ifdef __ANDROID__
        {Kind::Check, "shake_whammy", "Shake for Whammy", true,
         "Shake the phone during a song to use the whammy bar: keep shaking to hold it, stop to let go. Whammy bends the "
         "note and fills Star Power faster on a Star Power note. A real whammy bar keeps working. Android only."},
#endif
        {Kind::Check, "touch", "Enable Touch Controls", true,
         "Play on a touch screen; also shows the on-screen buttons. In the menus a tap is a click. In a song, touch a "
         "lane at the bottom of the highway when its note arrives: it plays the fret and the strum at once (hold the "
         "finger for long notes, several fingers for chords). Two fingers above the highway deploy Star Power; the top "
         "corner pauses. On by default on the Steam Deck and Android (always on in the Android app). Its settings are in "
         "Gamepads > Player 1 > Customize inputs."},
        {Kind::Button, "calibrate", "Audio / Video Calibration", true,
         "Measures your setup's delay so notes are judged and drawn in time. First strum (or press green) on each tick "
         "you HEAR, then on each flash you SEE, 8 times each. Back cancels."},
        {Kind::Button, "calibrate_reset", "Reset Calibration", true,
         "Removes the calibration: the audio and video delays go back to 0 ms, as before calibrating."},
        // W12F-37: the calibration's two results, set by hand (enhanced.json, -300 .. 500 ms).
        {Kind::Offset, "audio_offset", "Audio Offset", true,
         "Your setup's sound and input delay, in milliseconds: notes are judged this much later. The calibration measures it; "
         "here you set it by hand. Raise it if your hits count as late, lower it if they count as early. Left / Right change "
         "it by 1 ms; Select switches to 10 ms steps (double arrows) and back. With the mouse or touch, click an arrow; the "
         "middle switches the step. From -300 to 500 ms."},
        {Kind::Offset, "video_offset", "Video Offset", true,
         "Your screen's delay, in milliseconds: the notes are drawn this much ahead, so they reach the strike line in time with "
         "the music. The calibration measures it; here you set it by hand. Raise it if the notes reach the line after you hear "
         "them, lower it if before. Left / Right change it by 1 ms; Select switches to 10 ms steps (double arrows) and back. "
         "With the mouse or touch, click an arrow; the middle switches the step. From -300 to 500 ms."},
        {Kind::Separator, "", "", true, ""},
        {Kind::Section, "graphics", "PERFORMANCE & GRAPHICS", true, "Window, frame rate, image quality and the venue's effects."},
        // engine-backend-guidelines.md 4 (GDCORE-009): the gd-engine-core
        // backends, first in the section (universal-menus.md "Backends").
        {Kind::Choice, "graphics_backend", "Graphics Backend", true,
         "The library the game draws with. local: the game's own OpenGL renderer, as always. SDL3: SDL's GPU API "
         "(Vulkan, Metal or Direct3D 12 underneath). Vulkan: Vulkan directly. "
#ifndef __APPLE__
         "OpenGL3: the shared OpenGL 3.3 / GLES 3 renderer. "
#endif
         "If the one chosen cannot start, the game uses local. Takes effect when the game starts again: Restart Now does it at once.",
         {{"local", "local"}, {"sdl3", "SDL3"}, {"vulkan", "Vulkan"},
#ifndef __APPLE__
          {"opengl3", "OpenGL3"},  // no OpenGL on macOS (engine-backend-guidelines.md rule 7)
#endif
         }},
        {Kind::Choice, "audio_backend", "Audio Backend", true,
         "The library the game plays its sound through. local: the game's own audio output, as always. "
         "miniaudio: the shared mixer for every system. OpenAL: OpenAL Soft, 3D sound. FAudio: the XAudio2 "
         "re-implementation. If the one chosen cannot start, the game uses local. Takes effect when the game "
         "starts again: Restart Now does it at once.",
         {{"local", "local"}, {"miniaudio", "miniaudio"}, {"openal", "OpenAL"}, {"faudio", "FAudio"}}},
        {Kind::Choice, "screen_mode", "Screen Mode", true,
         "Windowed; full screen at the desktop's resolution; or full screen without a border (a window covering the "
         "screen, the quickest to switch away from).",
         {{"windowed", "Windowed"}, {"fullscreen", "Full Screen"}, {"borderless", "Full Screen (No Border)"}}},
        // W12F-20 (#150): wide phones' side bars.
        {Kind::Choice, "screen_fit", "Screen Fit", true,
         "Fit: the picture keeps its 16:9 shape, with black bars where the screen is wider or taller. Stretch: the "
         "picture fills the whole screen (no side bars on a wide phone), widened to fit; the touch lanes and the mouse "
         "follow it. Takes effect at once.",
         {{"fit", "Fit (16:9)"}, {"stretch", "Stretch"}}},
        {Kind::Choice, "internal_res", "Resolution", true,
         "The resolution the game draws at before it is scaled to the window. Higher is sharper and costs more; above "
         "the window's own size it also smooths the edges. The PS2 drew 640 x 448 (ps2). "
         "With AI Upscaling on, the window's resolution is used instead (or this one, when higher).",
         {{"0", "Window"}, {"448", "448p (ps2)"}, {"480", "480p"}, {"720", "720p"}, {"800", "800p (Steam Deck)"},
          {"900", "900p"}, {"1080", "1080p"}, {"1440", "1440p"}, {"2160", "4K (2160p)"}}},
        {Kind::Check, "widescreen", "Widescreen (16:9)", true,
         "Off (as on the PS2): the game's picture is 4:3, with black bars at the sides of a wide screen. On: the menus, "
         "the highway and the venues fill a 16:9 screen and show more of the scene at the sides; nothing is stretched. "
         "The port's own screens, such as this one, always use the whole screen. The effects work in both."},
        {Kind::Check, "sharp_ui", "Sharper Text & Sprites", true,
         "Upscales the menu art and the game's fonts with a sharper filter, so text and sprites stay crisp on large "
         "screens. Screens opened after the change use it."},
        {Kind::Choice, "antialiasing", "Anti-Aliasing", true,
         "Smooths jagged edges. FXAA: a fast filter over the image. SSAA: draws the game at twice the resolution and "
         "scales it down, the sharpest and the most costly. TAA: blends each frame with the last ones for very smooth "
         "edges, with a little softness in motion.",
         {{"none", "None"}, {"fxaa", "FXAA"}, {"ssaa", "SSAA"}, {"taa", "TAA"}}},
        {Kind::Choice, "ai_upscaling", "AI Upscaling", true,
         "Draws the 3D scene below your screen's resolution and upscales it to the screen (menus and the highway stay "
         "sharp), for higher frame rates. FSR 1: spatial, any GPU. FSR 3.1 and DLSS need the Vulkan upscaler, not in "
         "this version.",
         {{"none", "None"}, {"fsr1", "FSR 1 (Spatial)"}, {"fsr31", "FSR 3.1", false}, {"dlss4", "DLSS 4", false},
          {"dlss5", "DLSS 5", false}}},
        {Kind::Choice, "ai_upscaling_mode", "Upscaling Quality", true,
         "How far below the screen's resolution the scene is drawn: Quality (1.5x upscale, the sharpest), Balanced (1.7x) "
         "or Performance (2x, the fastest). On a 1440p screen: 960p, 847p, 720p.",
         {{"performance", "Performance"}, {"balanced", "Balanced"}, {"quality", "Quality"}}, "ai_upscaling"},
        {Kind::Choice, "max_fps", "Max FPS", true,
         "The highest frame rate the game draws at; the original ran at 60. Unlimited draws as fast as the computer can "
         "(no vertical sync).",
         {{"60", "60"}, {"120", "120"}, {"144", "144"}, {"240", "240"}, {"unlimited", "Unlimited"}}},
        {Kind::Check, "fps_counter", "Show FPS Counter", true,
         "Shows the frames drawn per second in the bottom-left corner of the screen."},
        {Kind::Choice, "hdr", "HDR", true,
         "High dynamic range for the venue and the band. None: the original image. Emulated: lights and glows keep "
         "their full brightness, an automatic exposure follows the stage and a filmic curve brings it to any screen. "
         "True HDR: the same, shown on an HDR display (Windows, or a Linux Wayland desktop, with HDR on), brighter "
         "highlights, menus at the screen's paper white; it starts with the game, and where it cannot run Emulated is "
         "used. Menus and the HUD keep their colours.",
         {{"none", "None"}, {"emulated", "Emulated"}, {"true", "True HDR"}}},
        // True HDR's output levels (#80), shown only while HDR is True HDR.
        {Kind::Slider, "hdr_white", "HDR White Level", true,
         "True HDR only. How bright a full-white pixel and the menus are, in nits (cd/m2). The HDR standard's "
         "reference paper white is 203 nits; raise it for a brighter image, lower it for a softer one. Highlights "
         "still go above it, up to your screen's peak.",
         {}, "hdr", "true", 80, 480, 1, " nits"},
        {Kind::Slider, "hdr_black", "HDR Black Level", true,
         "True HDR only. Lifts the darkest part of the image to this brightness, in nits (cd/m2). 0 keeps true "
         "black (best on OLED); raise it only if your screen crushes dark detail.",
         {}, "hdr", "true", 0, 1, 0.05f, " nits"},
        {Kind::Choice, "bokeh", "Bokeh Effect", true,
         "The depth-of-field blur of the close shots. None: always sharp. Medium: as the original game. Light is softer; "
         "Strong and Stronger start the focus nearer the band and blur wider.",
         {{"none", "None"}, {"light", "Light"}, {"medium", "Medium (original)"}, {"strong", "Strong"}, {"stronger", "Stronger"}}},
        {Kind::Choice, "particles", "Enable Particles FX", true,
         "Sparks, smoke, fire, confetti and the highway's hit effects. None turns them off to save power (the gameplay is "
         "the same); 2x emits twice as many.",
         {{"none", "None"}, {"original", "Original"}, {"2x", "2x"}}},
        {Kind::Choice, "bloom", "Bloom", true,
         "A soft glow around the brightest lights of the venue, like a camera lens (the PS2 game has no glow of its "
         "own). Original is a gentle glow; 2x and 3x are stronger.",
         {{"none", "None"}, {"original", "Original"}, {"2x", "2x"}, {"3x", "3x"}}},
        {Kind::Check, "cinematic_color", "Cinematic Color", true,
         "A filmic colour curve with a gentle grade and vignette on the venue, for a richer, more cinematic image."},
        {Kind::Choice, "color_grade", "Color Grading", true,
         "A colour look for the venue, like a film's grade (with or without Cinematic Color). Warm: golden stage light. "
         "Cold: steel blue. Vintage: faded 70s film. Noir: high-contrast black and white. Neon: punchy purples and cyans. "
         "Sepia: an old photograph.",
         {{"off", "Off"}, {"warm", "Warm"}, {"cold", "Cold"}, {"vintage", "Vintage"}, {"noir", "Noir"}, {"neon", "Neon"}, {"sepia", "Sepia"}}},
        {Kind::Choice, "film_grain", "Film Grain", true,
         "Fine animated grain over the venue, like a concert shot on film. Light is barely there; Stronger is clearly visible.",
         {{"none", "None"}, {"light", "Light"}, {"medium", "Medium"}, {"strong", "Strong"}, {"stronger", "Stronger"}}},
        {Kind::Choice, "chromatic", "Chromatic Aberration", true,
         "A camera lens's colour fringes: red and blue edges pull apart towards the corners of the venue.",
         {{"none", "None"}, {"light", "Light"}, {"medium", "Medium"}, {"strong", "Strong"}}},
        {Kind::Choice, "ssao", "Ambient Occlusion", true,
         "Soft contact shadows where surfaces meet: under the band's feet, in the folds of clothes, in the corners of the "
         "stage, for more depth. Costs some performance.",
         {{"none", "None"}, {"light", "Light"}, {"medium", "Medium"}, {"strong", "Strong"}, {"stronger", "Stronger"}}},
        {Kind::Choice, "sharpening", "Sharpening", true,
         "Contrast-adaptive sharpening of the venue (AMD CAS): crisper detail without halos, good with TAA or an upscaler.",
         {{"off", "Off"}, {"low", "Low"}, {"high", "High"}}},
        {Kind::Choice, "star_blur", "Blur on Star Power", true,
         "While Star Power is on, the venue and the band blur with the camera's motion and leave light trails; it fades "
         "out when Star Power ends. The highway always stays sharp.",
         {{"none", "None"}, {"light", "Light"}, {"medium", "Medium"}, {"strong", "Strong"}, {"stronger", "Stronger"}}},
        {Kind::Check, "shadows_all", "All Band Mates Cast Shadows", true,
         "Every band mate gets a spotlight from above and casts a shadow on the stage floor."},
        {Kind::Choice, "more_lights", "More Lights on Venues", true,
         "Richer stage lighting: brighter light cones and floor pools, a soft beam and a fill light on the band, "
         "following the venue's own light cues.",
         {{"none", "None"}, {"1.5x", "1.5x"}, {"2x", "2x"}, {"2.5x", "2.5x"}}},
        {Kind::Choice, "light_dust", "Dust in Light Beams", true,
         "Fine dust drifting and twinkling in the light beams over the band (with or without More Lights).",
         {{"none", "None"}, {"1.5x", "1.5x"}, {"2x", "2x"}, {"2.5x", "2.5x"}}},
        {Kind::Check, "no_shaky_cam", "Disable Shaky Camera", true,
         "The original game shakes the camera on some of its shots of the band, like a handheld camera. Turn this on for "
         "steady shots."},
        {Kind::Check, "no_effects", "Remove All Effects", true,
         "Turns every effect off at once, the original game's own too: its depth of field, every effect above and the "
         "camera's shake. The options above keep their values for when you turn "
         "this off."},
        {Kind::Separator, "", "", true, ""},
        {Kind::Section, "accessibility", "ACCESSIBILITY", true, "Ways to make the game easier to play on any controller."},
        {Kind::Check, "easy_chords", "Easy Chords", true,
         "A chord counts when you press any of its frets (one or more of them, none outside the chord). Off, "
         "as the original: every fret of the chord."},
        {Kind::Separator, "", "", true, ""},
        {Kind::Section, "cheats", "CHEATS & ENHANCERS", true, "Your user files, the original game's cheats and more ways to bend the rules."},
        {Kind::Button, "export", "Export User Files", true,
         "Choose a folder to save two files in: GD03-user-settings.json with every Enhanced Option, and "
         "GD03-user-progress.json with all your bands and their progress. Use them as a backup or to move to another "
         "computer."},
        {Kind::Button, "load_settings", "Load User Settings", true,
         "Choose a GD03-user-settings.json file to load (files from older versions too). The settings take effect at "
         "once; any setting in the file that is missing or not valid keeps its default."},
        {Kind::Button, "load_progress", "Load User Progress", true,
         "Choose a GD03-user-progress.json file to load. It replaces your bands and their progress and is saved at once; "
         "a file that is not a gd03 save is refused."},
        {Kind::Check, "cut_content", "Enable Cut Content", false,
         "Loads content left unused on the original disc into the game. Not available: this disc has nothing unused to "
         "restore (every song and every venue on it is used by the game)."},
        {Kind::Check, "skip_intro", "Skip Intro", true,
         "Starts the game at the title screen: the company logos and the intro movie are skipped. Off, as the "
         "original. Takes effect the next time the game starts."},
        {Kind::Check, "no_fail", "No Fail Mode", true, "The rock meter cannot fail you: every song plays to the end."},
        {Kind::Check, "autoplay", "Autoplay", true, "The game plays every note of a song by itself, without a miss."},
        {Kind::Choice, "song_speed", "Song Speed", true,
         "Plays the songs slower or faster, from 50 % to 200 %, with the music at its own pitch. The notes keep their "
         "speed on the highway; above 100 % the timing window grows with the speed. A song not at 100 % saves no "
         "score, stars or record, like practice.",
         {{"50", "50 %"}, {"60", "60 %"}, {"70", "70 %"}, {"80", "80 %"}, {"90", "90 %"}, {"100", "100 % (original)"},
          {"110", "110 %"}, {"120", "120 %"}, {"130", "130 %"}, {"140", "140 %"}, {"150", "150 %"}, {"160", "160 %"},
          {"170", "170 %"}, {"180", "180 %"}, {"190", "190 %"}, {"200", "200 %"}}},
        {Kind::Choice, "track_speed", "Track Speed", true,
         "How fast the notes come down the highway, times the difficulty's own speed (1x, as the original). Higher "
         "spreads the notes out and shows them for less time. The same choice in every game.",
         {{"0.5", "0.5x"}, {"0.75", "0.75x"}, {"1", "1x (original)"}, {"1.25", "1.25x"}, {"1.5", "1.5x"}, {"1.75", "1.75x"},
          {"2", "2x"}, {"2.25", "2.25x"}, {"2.5", "2.5x"}, {"2.75", "2.75x"}, {"3", "3x"}, {"3.25", "3.25x"}, {"3.5", "3.5x"}}},
        {Kind::Choice, "hopo_mode", "Forgiving Hammer-ons and Pull-offs", true,
         "Notes with a coloured top can be played without strumming. Off (as on the PS2): the original game's rules, "
         "where a wrong hammer-on locks the note out. On "
         "(forgiving): a wrong fret can be corrected, and a note whose fret is already held when it arrives plays by "
         "itself.",
         {{"original", "Original"}, {"forgiving", "Forgiving"}}},
        {Kind::Check, "dev_key_cheats", "Developer Keyboard Cheats", true,
         "Developer cheats: Encore's own debug keys from its development kit, never on in the retail game. With this "
         "on, a keyboard key that is not bound to a control runs its cheat, e.g. p Autoplay, l Automatically Lose, w "
         "Win, e / E lower / raise the crowd, c next camera, V hold the camera, h hide the HUD and fretboard, H the HUD "
         "only, P cycle the track speed, + force the encore, S fill Star Power. Keys bound to frets (1-5, F1-F5) keep "
         "playing. Some only show the developers' debug overlays, which the port does not draw."},
        {Kind::Cheat, "cheat_unlock_all", "", true,
         "The original cheat: every song, venue, character and guitar is open. Saving and the career are off while it "
         "is on. Code at the main menu: Blue, Orange, Yellow, Red, Orange, Yellow, Blue, Yellow, Red, Yellow, Blue, "
         "Yellow, Red, Yellow, Blue, Yellow."},
        {Kind::Cheat, "cheat_air_guitar", "", true,
         "The original cheat: the guitarists play without a guitar. Code at the main menu: Yellow, Blue, Yellow, "
         "Orange, Blue, Blue."},
        {Kind::Cheat, "cheat_performance_mode", "", true,
         "The original cheat: no highway and no meters, only the band and the venue. Code at the main menu: Blue, "
         "Blue, Orange, Yellow, Yellow, Blue, Orange, Blue."},
        {Kind::Cheat, "cheat_hyper_speed_mode", "", true,
         "The original cheat: the notes come down the highway one and a half times as fast. Code at the main menu: "
         "Yellow, Blue, Orange, Orange, Blue, Yellow, Yellow, Orange."},
        {Kind::Cheat, "cheat_flaming_head", "", true,
         "The original cheat: the guitarist's head is on fire. Code at the main menu: Yellow, Orange, Yellow, Orange, "
         "Yellow, Orange, Blue, Orange."},
        {Kind::Cheat, "cheat_horse_head_mode", "", true,
         "The original cheat (new in Encore): the band wear horse heads. Code at the main menu: Blue, Orange, Orange, "
         "Blue, Yellow, Blue, Orange, Orange, Blue, Yellow."},
        {Kind::Cheat, "cheat_eyeball_head_crowd", "", true,
         "The original cheat: everyone in the crowd has a giant eyeball for a head. Code at the main menu: Yellow, "
         "Blue, Orange, Orange, Orange, Blue, Yellow."},
        {Kind::Cheat, "cheat_monkey_head_crowd", "", true,
         "The original cheat: everyone in the crowd wears a monkey head. Code at the main menu: Blue, Blue, "
         "Orange, Yellow, Blue, Blue, Orange, Yellow."},
    };
    return k;
}

class EnhancedPanelObj : public PanelObj {
public:
    EnhancedPanelObj(UiManager& ui, const std::string& name) : PanelObj(ui, name, "EnhancedPanel"), d_(ui) {}

    std::string fileName() override { return ""; }
    bool drawsSomething() const override { return true; }
    // Back answers the open pop-up (Restart Now / Later, a dropdown, the
    // calibration), not the screen.
    bool claimsBack() const override { return ask_ >= 0 || dropdown_ >= 0 || cal_.phase != 0; }

    void enter() override {
        rebuild();
        // The first setting gd03 has (MODES > Steam Deck), as the screen opens.
        if (!entered_) {
            for (size_t r = 0; r < rows_.size(); ++r)
                if (item(int(r)).ready && item(int(r)).kind != Kind::Section && item(int(r)).kind != Kind::Separator) {
                    focus_ = int(r);
                    break;
                }
            entered_ = true;
        }
        dropdown_ = -1;
        ask_ = -1;
        cal_ = Calib{};
        scroll_ = scrollTarget_ = 0;
        keepVisible();
        scroll_ = scrollTarget_;
        backdropMissed_ = false, backdropFromMs_ = -1;
        ui.host().menuBackdrop(true);
        PanelObj::enter();
    }
    void exit() override {
        ui.host().menuBackdrop(false);
        PanelObj::exit();
    }

    bool buttonDown(int button, int player) override {
        (void)player;
        if (rows_.empty()) return false;
        if (cal_.phase != 0) return calibButton(button), true;
        if (ask_ >= 0) return askButton(button), true;
        const Item& it = item(focus_);
        if (dropdown_ >= 0) {  // the open dropdown takes the input
            const int n = int(it.options.size());
            if (button == kPad_DUp || button == kPad_DDown) {
                ddFocus_ = (ddFocus_ + (button == kPad_DDown ? 1 : n - 1)) % n;
                ui.playSfx("button_toggle");
            } else if (button == kPad_X) {
                if (!it.options[size_t(ddFocus_)].ok) return ui.playSfx("button_error"), true;
                dropdown_ = -1;
                setValue(it, it.options[size_t(ddFocus_)].value);
            } else if (button == kPad_Tri) {
                dropdown_ = -1;
                ui.playSfx("button_toggle");
            }
            return true;
        }
        if (button == kPad_DUp || button == kPad_DDown) {
            moveFocus(button == kPad_DDown ? 1 : -1);
            return true;
        }
        if (button == kPad_DLeft || button == kPad_DRight) {
            const int dir = button == kPad_DRight ? 1 : -1;
            if (it.kind == Kind::Offset) return stepOffset(it, dir), true;
            if (it.kind == Kind::Choice) {
                if (!editable(it)) return ui.playSfx("button_error"), true;
                const int n = int(it.options.size());
                int i = optionIndex(it);
                for (int k = 0; k < n; ++k) {  // the next option gd03 has
                    i = (i + dir + n) % n;
                    if (it.options[size_t(i)].ok) break;
                }
                setValue(it, it.options[size_t(i)].value);
            } else if (it.kind == Kind::Check || it.kind == Kind::Cheat) {
                if (isOn(it) != (dir > 0)) activate();
            } else if (it.kind == Kind::Slider) {
                if (!editable(it)) return ui.playSfx("button_error"), true;
                setSlider(it, sliderValue(it) + float(dir) * it.sstep);
            }
            return true;
        }
        if (button == kPad_X) return activate(), true;
        return false;  // back: the screen's auto back
    }

    bool mouse(float x, float y, bool click) override {
        if (rows_.empty()) return false;
        if (cal_.phase != 0) {  // a click is a press
            if (click) calibButton(kPad_X);
            return true;
        }
        x -= d_.offset();
        if (ask_ >= 0) return askMouse(x, y, click), true;
        if (dropdown_ < 0) {
            // Back / Export / Import under the list (the mockup).
            for (int b = 0; b < 3; ++b) {
                float x0, x1;
                bottomButton(b, x0, x1);
                if (x < x0 || x > x1 || y < kBtnY0 || y > kBtnY1) continue;
                if (hoverButton_ != b) hoverButton_ = b, ui.playSfx("button_toggle");
                if (click && b == 0) ui.buttonDown(kPad_Tri, 0), ui.buttonUp(kPad_Tri, 0);  // as the back button
                else if (click) ui.playSfx("button_select"), ui.host().enhancedAction(b == 1 ? "export" : "load_settings");
                return true;
            }
            hoverButton_ = -1;
            // The scrollbar: a click on its track scrolls there.
            if (x >= kBarX - 10 && x <= kBarX + 10 && y >= kListTop && y <= kListBottom) {
                if (click) scrollTarget_ = std::clamp((y - kListTop) / (kListBottom - kListTop) * maxScroll(), 0.0f, maxScroll()), ui.playSfx("button_toggle");
                return true;
            }
        }
        // The open dropdown: its options, or a click anywhere else closes it.
        if (dropdown_ >= 0) {
            const Item& it = item(focus_);
            for (size_t k = 0; k < it.options.size(); ++k) {
                const float oy = ddTop_ + float(k) * kDdRow;
                if (x < kDdPopX0 || x > kCtrlX1 || y < oy || y > oy + kDdRow) continue;
                if (int(k) != ddFocus_) ddFocus_ = int(k), ui.playSfx("button_toggle");
                if (click && !it.options[k].ok) ui.playSfx("button_error");
                else if (click) dropdown_ = -1, setValue(it, it.options[k].value);
                return true;
            }
            if (click) dropdown_ = -1, ui.playSfx("button_toggle");
            return true;
        }
        for (size_t r = 0; r < rows_.size(); ++r) {
            const float top = rowY(int(r)), h = rowHeight(item(int(r)));
            if (item(int(r)).kind == Kind::Separator || top < kListTop - 1 || top + h > kListBottom + 1) continue;
            if (x < kListX0 - 6 || x > kCtrlX1 + 12 || y < top || y > top + h) continue;
            // Hovering focuses (without scrolling the list) and shows the explanation.
            if (int(r) != focus_) focus_ = int(r), ui.playSfx("button_toggle");
            if (click) {
                const Item& it = item(int(r));
                if (it.kind == Kind::Offset && editable(it)) offsetClick(it, x);
                else if (it.kind == Kind::Slider && editable(it)) sliderClick(it, x);
                else activate();
            }
            return true;
        }
        return false;
    }

    void poll(double dtMs) override {
        PanelObj::poll(dtMs);
        // The list eases toward its scroll target.
        const float k = 1 - std::exp(-std::max(float(dtMs), 0.0f) / 70.0f);
        scroll_ += (scrollTarget_ - scroll_) * k;
        if (std::fabs(scrollTarget_ - scroll_) < 0.3f) scroll_ = scrollTarget_;
        // The user files' (or a mode's) result shows for a few seconds.
        const std::string st = ui.host().enhancedStatus();
        if (st != status_) status_ = st, statusMs_ = st.empty() ? 0 : 5000;
        statusMs_ = std::max(0.0f, statusMs_ - float(dtMs));
        calibPoll();
    }

    void draw() override {
        if (ui.headless()) return;
        d_.updateTransition();
        // The still venue behind (App::menuBackdrop), else a black page.
        // It is the game's picture, 4:3 or 16:9 as the Widescreen row says,
        // so the change shows at once; the page itself is on the whole frame.
        const bool still = ui.host().drawMenuBackdrop();
        const PortDraw::FullFrame frame(ui);
        for (int pass : {0, 1}) {
            d_.begin(pass);
            if (pass == 0) {
                // The venue a little darker, as gd01's blurred one reads; one
                // that arrives after the screen opened fades in over 0.3 s.
                const double now = double(SDL_GetTicksNS()) / 1e6;
                if (!still) backdropMissed_ = true;
                else if (backdropMissed_ && backdropFromMs_ < 0) backdropFromMs_ = now;
                const float in = backdropFromMs_ < 0 ? 1.0f : float(std::clamp((now - backdropFromMs_) / 300.0, 0.0, 1.0));
                d_.quad(0, 0, kScreenW, kScreenH, {0, 0, 0, still ? 1.0f - 0.75f * in : 1.0f});
            }
            drawAll();
        }
        // The open dropdown over everything (its own quads, then its texts).
        if (dropdown_ >= 0)
            for (int pass : {0, 1}) d_.begin(pass), drawDropdown();
        if (cal_.phase != 0)
            for (int pass : {0, 1}) d_.begin(pass), drawCalib();
        if (ask_ >= 0)
            for (int pass : {0, 1}) d_.begin(pass), drawAsk();
    }

private:
    // gd01's layout (menu units): the options box on the left, the
    // explanation bottom right (bottom-aligned with the box).
    static constexpr float kListTop = 168, kListBottom = 572, kListX0 = 80, kNameX = 118, kCtrlX1 = 612;
    // The mockup's scrollbar (left of the list) and its Back / Export / Import buttons (the box's bottom).
    static constexpr float kBarX = 66, kBtnY0 = 590, kBtnY1 = 626, kBtnW = 150;
    static constexpr float kBoxX0 = 56, kBoxY0 = 22, kBoxX1 = 640, kBoxY1 = 640;
    static constexpr float kDdX0 = 360, kDdPopX0 = 300, kDdRow = 30, kPopX0 = 700, kPopX1 = 1224;
    using Color = PortDraw::Color;
    static constexpr Color kTitle = PortDraw::kTitle, kFocused = PortDraw::kFocused, kNormal = PortDraw::kNormal,
                           kDim = PortDraw::kDim, kAccent = PortDraw::kAccent, kGold = PortDraw::kGold, kWarn = PortDraw::kWarn;

    // -- the rows shown (sections collapse; separators stay)
    void rebuild() {
        const int keep = rows_.empty() ? -1 : rows_[size_t(std::clamp(focus_, 0, int(rows_.size()) - 1))];
        rows_.clear();
        bool hidden = false;
        for (size_t i = 0; i < items().size(); ++i) {
            const Item& it = items()[i];
            if (it.kind == Kind::Section) hidden = collapsed(it.key);
            if (it.kind == Kind::Separator) hidden = false;
            if (it.kind != Kind::Section && it.kind != Kind::Separator && hidden) continue;
            if (it.needs && (it.needsValue ? ui.host().enhancedValue(it.needs) != it.needsValue : !settingOn(it.needs))) continue;
            rows_.push_back(int(i));
        }
        focus_ = 0;
        for (size_t r = 0; r < rows_.size(); ++r)
            if (rows_[r] == keep) focus_ = int(r);
        scrollTarget_ = std::clamp(scrollTarget_, 0.0f, maxScroll());
    }
    const Item& item(int row) const { return items()[size_t(rows_[size_t(row)])]; }
    bool collapsed(const std::string& section) const {
        auto it = collapsed_.find(section);
        return it == collapsed_.end() ? false : it->second;  // every section starts open (gd01)
    }
    static float rowHeight(const Item& it) { return it.kind == Kind::Section ? 44 : it.kind == Kind::Separator ? 18 : 34; }
    float rowY(int row) const {
        float y = kListTop - scroll_;
        for (int r = 0; r < row; ++r) y += rowHeight(item(r));
        return y;
    }
    float contentHeight() const {
        float h = 0;
        for (size_t r = 0; r < rows_.size(); ++r) h += rowHeight(item(int(r)));
        return h;
    }
    float maxScroll() const { return std::max(0.0f, contentHeight() - (kListBottom - kListTop)); }
    // Keep the focus in view, with the section title above a first row.
    void keepVisible() {
        const float top = rowY(focus_) + scroll_ - kListTop, h = rowHeight(item(focus_));
        if (top < scrollTarget_ + 4) scrollTarget_ = top - (focus_ > 0 ? 8 : 0);
        if (top + h > scrollTarget_ + (kListBottom - kListTop) - 4) scrollTarget_ = top + h - (kListBottom - kListTop) + 8;
        scrollTarget_ = std::clamp(scrollTarget_, 0.0f, maxScroll());
    }
    void moveFocus(int dir) {
        const int n = int(rows_.size());
        for (int k = 0; k < n; ++k) {
            focus_ = (focus_ + dir + n) % n;
            if (item(focus_).kind != Kind::Separator) break;
        }
        keepVisible();
        ui.playSfx("button_toggle");
    }

    // -- values
    std::string name(const Item& it) const { return it.kind == Kind::Cheat ? ui.localize(it.key) : it.name; }
    bool settingOn(const char* key) const {
        const std::string v = ui.host().enhancedValue(key);
        return !v.empty() && v != "none" && v != "off";
    }
    bool editable(const Item& it) const {
#ifdef __ANDROID__
        if (std::string(it.key) == "touch") return false;  // always on: a phone may have no other control (gd01)
#endif
        return it.ready;
    }
    bool isOn(const Item& it) const {
        if (it.kind == Kind::Cheat) return ui.cheatOn(it.key);
        return it.ready && ui.host().enhancedValue(it.key) == "on";
    }
    // A choice of exactly two values is shown and used as a check box (gd01).
    static bool isToggle(const Item& it) { return it.kind == Kind::Choice && it.options.size() == 2; }
    // -- Audio / Video Offset (W12F-37): enhanced.json's ms as a string, -300 .. 500.
    static constexpr float kOffW = 190;  // the control's width, right-aligned
    static constexpr int kOffMin = -300, kOffMax = 500;
    int offsetValue(const Item& it) const { return std::clamp(std::atoi(ui.host().enhancedValue(it.key).c_str()), kOffMin, kOffMax); }
    static std::string offsetLabel(int v) { return (v > 0 ? "+" : "") + std::to_string(v) + " ms"; }
    void stepOffset(const Item& it, int dir) {
        if (!editable(it)) return ui.playSfx("button_error");
        const int before = offsetValue(it), v = std::clamp(before + dir * (coarse_ ? 10 : 1), kOffMin, kOffMax);
        if (v == before) return ui.playSfx("button_error");  // at the end of the range
        ui.host().setEnhancedValue(it.key, std::to_string(v));
        ui.playSfx("button_toggle");
    }
    // A click (or a tap; x in menu units): the left arrow lowers, the right one raises, the middle switches the step.
    void offsetClick(const Item& it, float x) {
        const float x1 = kCtrlX1, x0 = x1 - kOffW;
        if (x >= x0 - 4 && x <= x0 + 44) return stepOffset(it, -1);
        if (x >= x1 - 44 && x <= x1 + 12) return stepOffset(it, 1);
        activate();
    }
    int optionIndex(const Item& it) const {
        const std::string v = it.ready ? ui.host().enhancedValue(it.key) : std::string();
        for (size_t k = 0; k < it.options.size(); ++k)
            if (v == it.options[k].value) return int(k);
        return 0;
    }
    // -- sliders (#80): a free numeric setting stored as a string in enhanced.json.
    static constexpr float kSliderValW = 62;  // room on the control's right for the value text
    static std::string formatSlider(const Item& it, float f) {
        if (it.sstep >= 1) return std::to_string(int(std::lround(f)));
        const int h = int(std::lround(f * 100));  // two decimals, e.g. 0.05
        std::string s = std::to_string(h / 100) + ".";
        if (h % 100 < 10) s += "0";
        return s + std::to_string(h % 100);
    }
    float sliderValue(const Item& it) const {
        float f = it.smin;
        try {
            f = std::stof(ui.host().enhancedValue(it.key));
        } catch (...) {
        }
        return std::clamp(f, it.smin, it.smax);
    }
    void setSlider(const Item& it, float f) {
        if (it.sstep > 0) f = it.smin + std::round((f - it.smin) / it.sstep) * it.sstep;
        f = std::clamp(f, it.smin, it.smax);
        const std::string s = formatSlider(it, f);
        if (s == ui.host().enhancedValue(it.key)) return;  // no change: no click
        ui.host().setEnhancedValue(it.key, s);
        ui.playSfx("button_toggle");
    }
    void sliderClick(const Item& it, float x) {  // x in menu units (offset removed)
        const float x0 = kDdX0, x1 = kCtrlX1 - kSliderValW;
        const float frac = std::clamp((x - x0) / std::max(1.0f, x1 - x0), 0.0f, 1.0f);
        setSlider(it, it.smin + frac * (it.smax - it.smin));
    }
    void setValue(const Item& it, const std::string& v) {
        if (!editable(it)) return ui.playSfx("button_error");
        for (const Option& o : it.options)
            if (v == o.value && !o.ok) return ui.playSfx("button_error");
        const std::string before = ui.host().enhancedValue(it.key);
        ui.host().setEnhancedValue(it.key, v);
        rebuild();  // a choice may show or hide its dependent row
        ui.playSfx("button_select");
        // A backend other than the one running: ask to restart now or later
        // (the value is saved already: Later keeps it for the next start).
        const std::string key = it.key;
        if ((key == "graphics_backend" || key == "audio_backend") && v != before && v != ui.host().enhancedValue(key + "_now"))
            ask_ = 0;
    }
    void activate() {
        const Item& it = item(focus_);
        switch (it.kind) {
        case Kind::Section:
            collapsed_[it.key] = !collapsed(it.key);
            rebuild();
            ui.playSfx("button_select");
            return;
        case Kind::Separator: return;
        case Kind::Check:
            if (!editable(it)) return ui.playSfx("button_error");
            ui.host().setEnhancedValue(it.key, isOn(it) ? "off" : "on");
            rebuild();  // a check may show or hide its dependent row
            ui.playSfx("button_select");
            return;
        case Kind::Cheat:
            if (!it.ready) return ui.playSfx("button_error");
            ui.setCheat(it.key, !isOn(it));
            return;
        case Kind::Offset:  // Select switches the step: 1 ms, 10 ms
            if (!editable(it)) return ui.playSfx("button_error");
            coarse_ = !coarse_;
            ui.playSfx("button_toggle");
            return;
        case Kind::Slider:
            return;  // adjusted with D-pad Left / Right or by clicking the track
        case Kind::Choice:
            if (!editable(it)) return ui.playSfx("button_error");
            if (isToggle(it)) return setValue(it, it.options[optionIndex(it) == 1 ? 0 : 1].value);
            dropdown_ = focus_;
            ddFocus_ = optionIndex(it);
            ui.playSfx("button_select");
            return;
        case Kind::Button:
            if (!it.ready) return ui.playSfx("button_error");
            ui.playSfx("button_select");
            if (std::string(it.key) == "gamepads") return ui.gotoScreen("gamepads_screen");
            if (std::string(it.key) == "calibrate") return calibStart();
            if (std::string(it.key) == "calibrate_reset") {  // #47
                ui.host().setEnhancedValue("audio_offset", "0");
                ui.host().setEnhancedValue("video_offset", "0");
                return rebuild();
            }
            ui.host().enhancedAction(it.key);  // a mode, Export / Load User Files
            rebuild();
            return;
        }
    }

    // -- drawing
    void drawAll() {
        const float o = d_.offset();
        d_.quad(kBoxX0 + o, kBoxY0, kBoxX1 + o, kBoxY1, PortDraw::kBox);
        d_.frame(kBoxX0 + o, kBoxY0, kBoxX1 + o, kBoxY1, 1.5f, PortDraw::kEdge);
        d_.quad(kBoxX0 + o, kBoxY0, kBoxX1 + o, kBoxY0 + 4, kTitle);
        d_.text("ENHANCED OPTIONS", 90 + o, 44, 62, kTitle, 0x11);
        d_.text("Features of this PC version, beyond the original game", 92 + o, 112, 20, kDim, 0x11);
        // The user files' (or a mode's) result for a few seconds.
        if (statusMs_ > 0) {
            Color c = PortDraw::kOn;
            c[3] = std::min(1.0f, statusMs_ / 500);
            d_.text(d_.fit(status_, 18, kBoxX1 - kBoxX0 - 60), 92 + o, 138, 18, c, 0x11);
        }
        for (size_t r = 0; r < rows_.size(); ++r) drawRow(int(r));
        // More above / below, and the scrollbar.
        if (scroll_ > 1) d_.arrow(kListX0 + 270 + o, kListTop - 10, true, kDim);
        if (contentHeight() - scroll_ > kListBottom - kListTop + 1) d_.arrow(kListX0 + 270 + o, kListBottom + 8, false, kDim);
        {
            const float h = kListBottom - kListTop, content = std::max(contentHeight(), h), thumb = std::max(24.0f, h * h / content);
            const float t0 = kListTop + (h - thumb) * (maxScroll() > 0 ? std::clamp(scroll_ / maxScroll(), 0.0f, 1.0f) : 0.0f);
            d_.quad(kBarX - 3 + o, kListTop, kBarX + 3 + o, kListBottom, {1, 1, 1, 0.1f});
            d_.quad(kBarX - 4 + o, t0, kBarX + 4 + o, t0 + thumb, {1, 1, 1, 0.45f});
        }
        for (int b = 0; b < 3; ++b) drawBottomButton(b);
        drawHelp();
    }

    // -- Back / Export / Import under the list (the mockup's colours: red, yellow, green)
    static void bottomButton(int b, float& x0, float& x1) {
        const float step = (kBoxX1 - kBoxX0 - 40 - kBtnW) / 2;
        x0 = kBoxX0 + 20 + float(b) * step, x1 = x0 + kBtnW;
    }
    void drawBottomButton(int b) {
        const float o = d_.offset();
        float x0, x1;
        bottomButton(b, x0, x1);
        const Color c = b == 0 ? Color{1, 0.45f, 0.45f, 1} : b == 1 ? Color{1, 0.86f, 0.35f, 1} : Color{0.45f, 0.95f, 0.5f, 1};
        const bool h = hoverButton_ == b;
        d_.quad(x0 + o, kBtnY0, x1 + o, kBtnY1, {c[0], c[1], c[2], h ? 0.4f : 0.2f});
        d_.frame(x0 + o, kBtnY0, x1 + o, kBtnY1, h ? 3.0f : 1.5f, c);
        d_.text(b == 0 ? "< Back" : b == 1 ? "Export" : "Import", (x0 + x1) * 0.5f + o, (kBtnY0 + kBtnY1) * 0.5f + 1, 21, h ? kFocused : kNormal, 0x22);
    }

    void drawRow(int r) {
        const Item& it = item(r);
        const float h = rowHeight(it), top = rowY(r), cy = top + h * 0.5f, o = d_.offset();
        if (top < kListTop - 1 || top + h > kListBottom + 1) return;
        const bool f = r == focus_;
        if (it.kind == Kind::Separator) {
            d_.quad(kListX0 + o, cy - 1, kCtrlX1 + 8 + o, cy + 1, {0.3f, 0.3f, 0.34f, 1});
            return;
        }
        if (f) {
            d_.quad(kListX0 - 6 + o, top + 2, kCtrlX1 + 12 + o, top + h - 2, PortDraw::kFocusBar);
            d_.quad(kListX0 - 6 + o, top + 2, kListX0 - 2 + o, top + h - 2, it.ready ? kGold : kDim);
        }
        if (it.kind == Kind::Section) {
            const float ax = kListX0 + 8 + o;
            const Color c = f ? kFocused : kAccent;
            if (collapsed(it.key)) d_.triangle(ax - 4, cy - 8, ax - 4, cy + 8, ax + 8, cy, c);
            else d_.triangle(ax - 7, cy - 5, ax + 7, cy - 5, ax, cy + 7, c);
            d_.text(it.name, kListX0 + 26 + o, cy + 1, 27, c, 0x21);
            return;
        }
        const bool locked = it.kind == Kind::Button || it.kind == Kind::Cheat ? !it.ready : !editable(it);
        const Color nameC = f ? kFocused : locked ? kDim : kNormal;
        const std::string n = name(it);
        // A long name next to a dropdown is drawn smaller to fit before it.
        float nameH = 23;
        const float room = ((it.kind == Kind::Choice && !isToggle(it)) || it.kind == Kind::Slider ? kDdX0 : kCtrlX1 - (it.kind == Kind::Button ? 130 : it.kind == Kind::Offset ? kOffW + 10 : 40)) - kNameX - 14;
        if (const float w = d_.width(n, 23); w > room - (locked ? 30 : 0)) nameH = std::max(15.0f, 23 * (room - (locked ? 30 : 0)) / w);
        d_.text(n, kNameX + o, cy + 1, nameH, nameC, 0x21);
        if (!it.ready) d_.warning(kNameX + o + d_.width(n, nameH) + 10, cy);
        const Color ctrl = locked ? kDim : f ? kFocused : kNormal;
        const Kind shown = isToggle(it) ? Kind::Check : it.kind == Kind::Cheat ? Kind::Check : it.kind;
        switch (shown) {
        case Kind::Check:
            d_.checkBox(kCtrlX1 + o, cy, isToggle(it) ? optionIndex(it) == 1 : isOn(it), ctrl, locked ? kDim : kGold);
            break;
        case Kind::Choice: {
            const float x1 = kCtrlX1 + o, x0 = kDdX0 + o;
            d_.frame(x0, cy - 13, x1, cy + 13, 2, locked ? kDim : Color{0.5f, 0.5f, 0.55f, 1});
            const std::string label = it.options.empty() ? "" : it.options[size_t(optionIndex(it))].label;
            d_.text(d_.fit(label, 20, x1 - x0 - 40), x0 + 10, cy + 1, 20, ctrl, 0x21);
            d_.triangle(x1 - 22, cy - 4, x1 - 8, cy - 4, x1 - 15, cy + 5, ctrl);
            break;
        }
        case Kind::Button: {
            const float x1 = kCtrlX1 + o, x0 = x1 - 120;
            d_.frame(x0, cy - 13, x1, cy + 13, 2, ctrl);
            d_.text(buttonLabel(it.key), (x0 + x1) * 0.5f, cy + 1, 20, ctrl, 0x22);
            break;
        }
        case Kind::Offset: {  // < value >, double arrows in 10 ms steps
            const float x1 = kCtrlX1 + o, x0 = x1 - kOffW;
            d_.frame(x0, cy - 13, x1, cy + 13, 2, locked ? kDim : Color{0.5f, 0.5f, 0.55f, 1});
            for (int k = 0; k < (coarse_ ? 2 : 1); ++k) {
                const float dx = float(k) * 9;
                d_.triangle(x0 + 21 + dx, cy + 7, x0 + 21 + dx, cy - 7, x0 + 10 + dx, cy, ctrl);
                d_.triangle(x1 - 21 - dx, cy - 7, x1 - 21 - dx, cy + 7, x1 - 10 - dx, cy, ctrl);
            }
            d_.text(offsetLabel(offsetValue(it)), (x0 + x1) * 0.5f, cy + 1, 20, ctrl, 0x22);
            break;
        }
        case Kind::Slider: {
            const float x1 = kCtrlX1 + o, tx1 = x1 - kSliderValW, x0 = kDdX0 + o;
            const float frac = it.smax > it.smin ? (sliderValue(it) - it.smin) / (it.smax - it.smin) : 0;
            const float kx = x0 + frac * (tx1 - x0);
            d_.quad(x0, cy - 2, tx1, cy + 2, locked ? kDim : Color{0.3f, 0.3f, 0.34f, 1});  // track
            d_.quad(x0, cy - 2, kx, cy + 2, locked ? kDim : kAccent);                        // filled
            d_.quad(kx - 3, cy - 9, kx + 3, cy + 9, ctrl);                                   // knob
            d_.text(formatSlider(it, sliderValue(it)) + it.unit, x1, cy + 1, 19, ctrl, 0x24);
            break;
        }
        default: break;
        }
    }

    // A button's label (gd01's).
    static const char* buttonLabel(const std::string& key) {
        if (key == "gamepads") return "Open...";
        if (key == "calibrate") return "Calibrate...";
        if (key == "calibrate_reset") return "Reset";
        if (key == "export") return "Export...";
        if (key == "load_settings" || key == "load_progress") return "Load...";
        return "Apply";
    }

    void drawDropdown() {
        const Item& it = item(dropdown_);
        const float rowTop = rowY(dropdown_), h = rowHeight(it), n = float(it.options.size());
        ddTop_ = rowTop + h - 2;
        if (ddTop_ + n * kDdRow > kScreenH - 70) ddTop_ = rowTop + 2 - n * kDdRow;  // no room below: open upward
        ddTop_ = std::max(ddTop_, 8.0f);  // a long list (Song Speed) stays on the screen
        const float o = d_.offset(), x0 = kDdPopX0 + o, x1 = kCtrlX1 + o;
        d_.quad(x0, ddTop_, x1, ddTop_ + n * kDdRow, {0.08f, 0.07f, 0.06f, 0.97f});
        d_.frame(x0, ddTop_, x1, ddTop_ + n * kDdRow, 2, kAccent);
        const int cur = optionIndex(it);
        for (size_t k = 0; k < it.options.size(); ++k) {
            const float oy = ddTop_ + float(k) * kDdRow;
            const bool hot = int(k) == ddFocus_;
            if (hot) d_.quad(x0 + 2, oy + 2, x1 - 2, oy + kDdRow - 2, PortDraw::kFocusBar);
            const bool ok = it.options[k].ok;
            d_.text(ok ? std::string(it.options[k].label) : std::string(it.options[k].label) + " (not available yet)", x0 + 12,
                    oy + kDdRow * 0.5f + 1, 20, !ok ? kDim : hot ? kFocused : kNormal, 0x21);
            if (int(k) == cur) d_.line(x1 - 26, oy + 15, x1 - 21, oy + 20, 3, kGold), d_.line(x1 - 21, oy + 20, x1 - 12, oy + 9, 3, kGold);
        }
    }

    // The focused option's explanation, in its box on the right.
    void drawHelp() {
        const Item& it = item(focus_);
        if (it.kind == Kind::Separator) return;
        const float o = d_.offset(), x0 = kPopX0 + o, x1 = kPopX1 + o, pad = 24, bodyH = 22, lineH = 30;
        const std::vector<std::string> lines = d_.wrap(it.help, x1 - x0 - 2 * pad, bodyH);
        const bool notYet = !it.ready && it.kind != Kind::Section;
        const bool locked = it.kind == Kind::Check && it.ready && !editable(it);
        const bool calib = std::string(it.key) == "calibrate" || std::string(it.key) == "calibrate_reset";  // its status line
        // HDR's status ("Now: ..."), which can take two lines.
        std::vector<std::string> status;
        if (std::string(it.key) == "hdr") {
            const std::string st = ui.host().enhancedValue("hdr_status");
            status = d_.wrap("Now: " + (st.empty() ? std::string("off") : st), x1 - x0 - 2 * pad, 19);
        }
        const float height = pad + 46 + float(lines.size()) * lineH + (notYet || locked || calib || !status.empty() ? 42 : 0) +
                             float(status.size() > 1 ? status.size() - 1 : 0) * 26 + pad;
        const float top = kBoxY1 - height;  // bottom-aligned with the options box
        float y = top + pad;
        d_.quad(x0, top, x1, kBoxY1, {0, 0, 0, 0.72f});
        d_.frame(x0, top, x1, kBoxY1, 1.5f, PortDraw::kEdge);
        d_.quad(x0, top, x1, top + 5, kAccent);
        const std::string n = name(it);
        float th = 30;
        if (const float w = d_.width(n, th), room = x1 - x0 - 2 * pad; w > room) th = std::max(18.0f, th * room / w);
        d_.text(n, x0 + pad, y + 2 + (30 - th) * 0.5f, th, kGold, 0x11);
        y += 46;
        for (const std::string& l : lines) d_.text(l, x0 + pad, y, bodyH, kNormal, 0x11), y += lineH;
        if (!status.empty()) {
            y += 6;
            for (const std::string& l : status) d_.text(l, x0 + pad, y + 13, 19, PortDraw::kOn, 0x21), y += 26;
        } else if (calib) {
            y += 6;
            d_.text("Now: audio " + signedMs(ui.host().enhancedValue("audio_offset")) + ", video " +
                        signedMs(ui.host().enhancedValue("video_offset")),
                    x0 + pad, y + 13, 21, PortDraw::kOn, 0x21);
        } else if (notYet) {
            y += 6;
            d_.warning(x0 + pad, y + 12);
            d_.text("Not available yet", x0 + pad + 30, y + 13, 21, kWarn, 0x21);
        } else if (locked) {
            y += 6;
            d_.text("Always on in the Android app", x0 + pad, y + 13, 21, kAccent, 0x21);
        }
    }

    // -- Restart Now / Later: after a Graphics or Audio Backend change
    // (universal-menus.md "Backends"; gd01's), in this page's look: a dark
    // box with the orange top line, GH2's menu font. Left / right (or up /
    // down) moves, select chooses, back is Later; the mouse hovers and
    // clicks. Restart Now ends the game and starts it again on the new
    // backends, back on this screen (runApp).
    static constexpr float kAskX0 = 330, kAskX1 = 950, kAskY0 = 250, kAskY1 = 470, kAskBtnY0 = 400, kAskBtnY1 = 440, kAskBtnW = 220;
    static void askButtonRect(int b, float& x0, float& x1) {
        const float cx = (kAskX0 + kAskX1) * 0.5f;
        x0 = b == 0 ? cx - 20 - kAskBtnW : cx + 20, x1 = x0 + kAskBtnW;
    }
    void askChoose(int b) {
        ask_ = -1;
        if (b == 0) {
            ui.playSfx("button_select");
            ui.host().setEnhancedValue("restart_now", "1");
        } else {
            ui.playSfx("button_toggle");
        }
    }
    void askButton(int button) {
        if (button == kPad_DLeft || button == kPad_DRight || button == kPad_DUp || button == kPad_DDown) ask_ = 1 - ask_, ui.playSfx("button_toggle");
        else if (button == kPad_X) askChoose(ask_);
        else if (button == kPad_Tri) askChoose(1);
    }
    void askMouse(float x, float y, bool click) {
        for (int b = 0; b < 2; ++b) {
            float x0, x1;
            askButtonRect(b, x0, x1);
            if (x < x0 || x > x1 || y < kAskBtnY0 || y > kAskBtnY1) continue;
            if (ask_ != b) ask_ = b, ui.playSfx("button_toggle");
            if (click) askChoose(b);
            return;
        }
    }
    void drawAsk() {
        const float o = d_.offset(), cx = (kAskX0 + kAskX1) * 0.5f + o;
        d_.quad(o, 0, kScreenW + o, kScreenH, {0, 0, 0, 0.6f});
        d_.quad(kAskX0 + o, kAskY0, kAskX1 + o, kAskY1, {0.06f, 0.06f, 0.08f, 0.96f});
        d_.frame(kAskX0 + o, kAskY0, kAskX1 + o, kAskY1, 1.5f, PortDraw::kEdge);
        d_.quad(kAskX0 + o, kAskY0, kAskX1 + o, kAskY0 + 5, kAccent);
        d_.text("RESTART THE GAME?", cx, kAskY0 + 50, 34, kTitle, 0x22);
        d_.text("The new backend runs when the game starts again.", cx, kAskY0 + 100, 22, kNormal, 0x22);
        d_.text("Restart now, or keep playing and use it next time.", cx, kAskY0 + 128, 22, kNormal, 0x22);
        for (int b = 0; b < 2; ++b) {
            float x0, x1;
            askButtonRect(b, x0, x1);
            x0 += o, x1 += o;
            const Color c = b == 0 ? Color{0.45f, 0.95f, 0.5f, 1} : Color{1, 0.86f, 0.35f, 1};  // green, yellow (the page's buttons)
            const bool h = ask_ == b;
            d_.quad(x0, kAskBtnY0, x1, kAskBtnY1, {c[0], c[1], c[2], h ? 0.4f : 0.2f});
            d_.frame(x0, kAskBtnY0, x1, kAskBtnY1, h ? 3.0f : 1.5f, c);
            d_.text(b == 0 ? "Restart Now" : "Later", (x0 + x1) * 0.5f, (kAskBtnY0 + kAskBtnY1) * 0.5f + 1, 22, h ? kFocused : kNormal, 0x22);
        }
    }

    // -- Audio / Video Calibration (gd01's; the original had none). A beat
    // every 750 ms: the audio step plays a tick, the video step flashes a
    // ring silently. After 3 lead-in beats, each press is matched to the
    // nearest beat; the median of 8 is the step's offset. audio_offset
    // (heard + input delay) moves the judging, video_offset (seen + input)
    // draws the highway ahead (app.cpp).
    static constexpr uint64_t kBeatNs = 750000000ull;
    static constexpr int kLeadIn = 3, kSamples = 8;
    struct Calib {
        int phase = 0;  // 0 off, 1 audio, 2 video, 3 done
        uint64_t nextTick = 0, flashNs = 0;
        std::vector<uint64_t> ticks;
        std::vector<float> samples;
        float audio = 0, video = 0;
    };
    static std::string signedMs(const std::string& v) {
        const int ms = std::atoi(v.c_str());
        return (ms > 0 ? "+" : "") + std::to_string(ms) + " ms";
    }
    void calibStart() {
        cal_ = Calib{};
        cal_.phase = 1;
        cal_.nextTick = SDL_GetTicksNS() + 1000000000ull;
    }
    void calibPoll() {
        if (cal_.phase != 1 && cal_.phase != 2) return;
        const uint64_t now = SDL_GetTicksNS();
        if (now < cal_.nextTick) return;
        if (cal_.phase == 1) ui.playSfx("button_toggle");
        else cal_.flashNs = now;
        cal_.ticks.push_back(now);
        cal_.nextTick += kBeatNs;
        if (cal_.nextTick < now) cal_.nextTick = now + kBeatNs;  // a stall: no burst of ticks
    }
    void calibButton(int button) {
        if (button == kPad_Tri) {  // cancel (or close the result)
            cal_.phase = 0;
            ui.playSfx("button_toggle");
            return;
        }
        if (cal_.phase == 3) {
            if (button == kPad_X) cal_.phase = 0, ui.playSfx("button_select");
            return;
        }
        if (button != kPad_X && button != kPad_DUp && button != kPad_DDown) return;  // green, Enter or the strum bar
        if (int(cal_.ticks.size()) < kLeadIn) return;
        const uint64_t now = SDL_GetTicksNS();
        float best = 1e9f;
        for (uint64_t t : cal_.ticks)
            if (std::fabs(float(int64_t(now - t)) / 1e6f) < std::fabs(best)) best = float(int64_t(now - t)) / 1e6f;
        if (const float d = float(int64_t(now - cal_.nextTick)) / 1e6f; std::fabs(d) < std::fabs(best)) best = d;  // early for the next
        if (std::fabs(best) > float(kBeatNs) / 1e6f * 0.45f) return;
        cal_.samples.push_back(best);
        if (int(cal_.samples.size()) < kSamples) return;
        std::vector<float> s = cal_.samples;
        std::nth_element(s.begin(), s.begin() + long(s.size() / 2), s.end());
        const float median = std::clamp(s[s.size() / 2], -300.0f, 500.0f);
        if (cal_.phase == 1) {
            cal_.audio = median;
            cal_.phase = 2;
            cal_.ticks.clear(), cal_.samples.clear();
            cal_.nextTick = now + 1500000000ull;
        } else {
            cal_.video = median;
            cal_.phase = 3;
            ui.host().setEnhancedValue("audio_offset", std::to_string(std::lround(cal_.audio)));
            ui.host().setEnhancedValue("video_offset", std::to_string(std::lround(cal_.video)));
        }
    }
    void drawCalib() {
        const float o = d_.offset(), cx = kScreenW * 0.5f + o, cy = 360;
        d_.quad(o, 0, kScreenW + o, kScreenH, {0, 0, 0, 0.88f});
        d_.text("CALIBRATION", cx, 110, 56, kTitle, 0x22);
        if (cal_.phase == 3) {
            d_.text("Audio " + signedMs(std::to_string(std::lround(cal_.audio))) + "   Video " + signedMs(std::to_string(std::lround(cal_.video))), cx,
                    cy, 34, PortDraw::kOn, 0x22);
            d_.text("Saved. Press green to close.", cx, cy + 60, 22, kNormal, 0x22);
            return;
        }
        const bool audio = cal_.phase == 1;
        d_.text(audio ? "Step 1 of 2: AUDIO" : "Step 2 of 2: VIDEO", cx, 200, 30, kAccent, 0x22);
        d_.text(audio ? "Strum or press green on each tick you HEAR" : "Strum or press green on each flash you SEE", cx, 245, 24, kNormal, 0x22);
        if (!audio) {  // the ring, lit for 120 ms on each beat
            const float lit = cal_.flashNs ? std::max(0.0f, 1 - float(SDL_GetTicksNS() - cal_.flashNs) / 120e6f) : 0;
            for (int i = 0; i < 48; ++i) {
                const float a0 = float(i) / 48 * 6.2831853f, a1 = float(i + 1) / 48 * 6.2831853f;
                d_.line(cx + 70 * std::cos(a0), cy + 70 * std::sin(a0), cx + 70 * std::cos(a1), cy + 70 * std::sin(a1), 6,
                        {0.4f + 0.6f * lit, 0.4f + 0.46f * lit, 0.45f - 0.25f * lit, 1});
                if (lit > 0)
                    d_.triangle(cx, cy, cx + 62 * std::cos(a0), cy + 62 * std::sin(a0), cx + 62 * std::cos(a1), cy + 62 * std::sin(a1),
                                {1, 0.86f, 0.2f, lit});
            }
        }
        // Progress: one dot per press taken.
        for (int k = 0; k < kSamples; ++k) {
            const float x = cx + (float(k) - (kSamples - 1) * 0.5f) * 34;
            d_.quad(x - 9, cy + 130, x + 9, cy + 148, k < int(cal_.samples.size()) ? PortDraw::kOn : Color{0.3f, 0.3f, 0.34f, 1});
        }
        if (int(cal_.ticks.size()) < kLeadIn) d_.text("Get ready...", cx, cy + 190, 22, kDim, 0x22);
        d_.text("Back cancels", cx, cy + 230, 18, kDim, 0x22);
    }

    PortDraw d_;
    Calib cal_;
    std::string status_;
    float statusMs_ = 0;
    std::vector<int> rows_;  // indexes into items() of the rows shown
    std::map<std::string, bool> collapsed_;
    int focus_ = 0, dropdown_ = -1, ddFocus_ = 0, hoverButton_ = -1;
    int ask_ = -1;  // the Restart Now / Later pop-up: -1 closed, else the focused button
    bool entered_ = false;
    bool coarse_ = false;  // the Offset rows' step: 1 ms, or 10 ms (W12F-37)
    bool backdropMissed_ = false;  // drawn without the backdrop since entering (it fades in when it comes)
    double backdropFromMs_ = -1;
    float scroll_ = 0, scrollTarget_ = 0, ddTop_ = 0;
};

}  // namespace

std::unique_ptr<ScriptObject> makeEnhancedPanel(UiManager& ui, const std::string& name) { return std::make_unique<EnhancedPanelObj>(ui, name); }

}  // namespace ui
