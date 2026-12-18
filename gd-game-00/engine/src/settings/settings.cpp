// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "settings/settings.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "gd/core/audio/output.h"

namespace gd00 {

Settings& settings() {
    static Settings s;
    return s;
}

namespace {

const std::vector<Choice> kLevels5 = {{"none", "None"}, {"light", "Light"}, {"medium", "Medium"},
                                      {"strong", "Strong"}, {"stronger", "Stronger"}};
const std::vector<Choice> kLevels4 = {{"none", "None"}, {"light", "Light"}, {"medium", "Medium"}, {"strong", "Strong"}};
const std::vector<Choice> kStreaks = {{"none", "None"}, {"very_light", "Very light"}, {"light", "Light"},
                                      {"medium", "Medium"}};
const std::vector<Choice> kMult = {{"none", "None"}, {"1.5x", "1.5x"}, {"2x", "2x"}, {"2.5x", "2.5x"}};
const std::vector<Choice> kOnOff = {{"off", "Off"}, {"on", "On"}};

bool isApple() {
#if defined(SDL_PLATFORM_APPLE)
    return true;
#else
    return false;
#endif
}

}  // namespace

bool Settings::handheldOrMobile() {
#if defined(SDL_PLATFORM_ANDROID)
    return true;
#else
    const char* deck = SDL_getenv("SteamDeck");
    return deck && std::string(deck) == "1";
#endif
}

Settings::Settings() { buildTable(); }

void Settings::buildTable() {
    auto section = [&](const char* label) { options_.push_back({"", label, OptKind::Section, {}, "", true}); };
    auto button = [&](const char* key, const char* label, const char* help, bool built = true) {
        options_.push_back({key, label, OptKind::Button, {}, help, built});
    };
    auto check = [&](const char* key, const char* label, bool def, const char* help) {
        options_.push_back({key, label, OptKind::Check, kOnOff, help, true});
        defaults_[key] = def ? "on" : "off";
    };
    auto choice = [&](const char* key, const char* label, std::vector<Choice> ch, const char* def, const char* help) {
        options_.push_back({key, label, OptKind::Choice, std::move(ch), help, true});
        defaults_[key] = def;
    };

    section("MODES");
    button("mode_potato", "Potato mode", "Everything at the lowest quality: for weak machines. Applies at once.");
    button("mode_steam_deck", "Steam Deck", "Tuned for Steam Deck: 1280 x 800, 60 FPS, lighter effects.");
    button("mode_comfort", "Confort rocking!", "The game's default look at 60 FPS.");
    button("mode_comfort_plus", "Confort rocking+!", "One step above the default look, at 120 FPS.");
    button("mode_max_hd", "Max out (Full HD)", "Every effect at its maximum, 1080p, 240 FPS.");
    button("mode_max_4k", "Max out (4K)", "Every effect at its maximum, 4K, 240 FPS.");
    button("mode_good_old_days", "Good old days", "Every effect at its maximum, sepia colour grade, PS2 resolution.");

    section("CONTROLS");
    check("mouse", "Enable Mouse Selection", true, "Hover to focus, left click selects, right click goes back.");
    check("touch", "Enable Touch Controls", handheldOrMobile(), "Touch the screen to select; shows virtual buttons.");
    button("calibrate", "Audio / Video Calibration", "Opens the lag calibration tool.");

    section("GAMEPLAY");
    choice("highway_size", "Highway Size",
           {{"80", "80%"}, {"85", "85%"}, {"90", "90%"}, {"95", "95%"}, {"100", "100%"}, {"105", "105%"},
            {"110", "110%"}, {"115", "115%"}, {"120", "120%"}},
           "90", "How big the note highway is on screen. Applies at once, also from the pause menu.");

    section("PERFORMANCE & GRAPHICS");
    {
        std::vector<Choice> gfx = {{"vulkan", "Vulkan", !isApple()}, {"sdl3", "SDL3"}, {"opengl3", "OpenGL3"}};
        choice("graphics_backend", "Graphics backend", gfx, isApple() ? "sdl3" : "vulkan",
               "The graphics API. Takes effect after a restart.");
    }
    {
        std::vector<Choice> au;
        for (const auto& b : gd::core::audio::backends()) au.push_back({b.id, b.displayName});
        if (au.empty()) au.push_back({"miniaudio", "miniaudio"});
        choice("audio_backend", "Audio backend", au, "miniaudio", "The audio API. Takes effect after a restart.");
    }
    choice("screen_mode", "Screen mode",
           {{"windowed", "Windowed"}, {"fullscreen", "Full screen"}, {"borderless", "Full screen (borderless)"}},
           "fullscreen", "Window, exclusive full screen, or a borderless full-screen window.");
    choice("resolution", "Resolution",
           {{"448", "PS2 (640 x 448)"}, {"720", "720p"}, {"800", "800p (Steam Deck)"}, {"900", "900p"},
            {"1080", "1080p"}, {"1440", "1440p"}, {"2160", "4K"}},
           "1080", "The internal rendering resolution; the image is scaled to the window.");
    choice("antialiasing", "Anti-Aliasing", {{"none", "None"}, {"fxaa", "FXAA"}, {"ssaa", "SSAA 2x"}}, "fxaa",
           "Smooths jagged edges. SSAA renders at twice the resolution.");
    choice("ai_upscaling", "AI Upscaling",
           {{"none", "None"}, {"fsr1", "FSR 1.0", false}, {"fsr31", "FSR 3.1", false}, {"dlss", "DLSS", false}}, "none",
           "Upscales a lower internal resolution with AMD FSR or NVIDIA DLSS (coming in a later wave).");
    choice("ai_upscaling_mode", "Upscaling Quality",
           {{"quality", "Quality"}, {"balanced", "Balanced"}, {"performance", "Performance"}}, "quality",
           "How much the upscaler lowers the internal resolution.");
    choice("max_fps", "Max FPS", {{"60", "60"}, {"120", "120"}, {"240", "240"}, {"unlimited", "Unlimited"}}, "60",
           "The frame-rate cap.");
    check("fps_counter", "Show FPS Counter", true, "Frames per second in the bottom-left corner.");
    choice("bokeh", "Bokeh Effect", kLevels5, "medium", "Depth-of-field blur behind the menus and on stage.");
    choice("particles", "Enable Particles FX", kLevels5, "medium", "Sparks, dust and embers.");
    choice("bloom", "Bloom", kLevels5, "medium", "Bright lights bleed into a soft glow.");
    check("cinematic_color", "Cinematic Color", false, "A filmic tone curve: cool shadows, warm highlights.");
    choice("film_grain", "Film Grain", kLevels5, "medium", "Animated film grain over the image.");
    choice("chromatic", "Chromatic Aberration", kLevels4, "medium", "A lens-like colour split toward the edges.");
    choice("light_streaks", "Anamorphic Light Streaks", kStreaks, "medium", "Horizontal streaks from bright lights.");
    choice("ssao", "Ambient Occlusion", kLevels5, "medium", "Soft contact shadows in the venues.");
    choice("star_blur", "Blur on Star Power", kLevels5, "medium", "Motion blur while Star Power is active.");
    check("shadows_all", "All Band Mates Cast Shadows", true, "Every band member casts a real-time shadow.");
    choice("more_lights", "More Lights on Venues", kMult, "none", "Extra stage lights.");
    choice("light_dust", "Dust in Light Beams", kMult, "2x", "Dust particles inside the light beams.");
    // Not a row: set by the Good old days mode.
    defaults_["color_grade"] = "off";
    values_ = defaults_;
}

const Option* Settings::option(const std::string& key) const {
    for (const auto& o : options_)
        if (o.key == key) return &o;
    return nullptr;
}

const std::string& Settings::defaultOf(const std::string& key) const {
    static const std::string empty;
    auto it = defaults_.find(key);
    return it == defaults_.end() ? empty : it->second;
}

const std::string& Settings::get(const std::string& key) const {
    static const std::string empty;
    auto it = values_.find(key);
    return it == values_.end() ? empty : it->second;
}

int Settings::level(const std::string& key) const {
    const Option* o = option(key);
    if (!o) return 0;
    const std::string& v = get(key);
    for (size_t i = 0; i < o->choices.size(); ++i)
        if (o->choices[i].id == v) return int(i);
    return 0;
}

float Settings::strength(const std::string& key) const {
    const Option* o = option(key);
    if (!o || o->choices.size() < 2) return 0;
    return float(level(key)) / float(o->choices.size() - 1);
}

int Settings::intValue(const std::string& key, int fallback) const {
    const std::string& v = get(key);
    char* end = nullptr;
    long n = std::strtol(v.c_str(), &end, 10);
    return (end && end != v.c_str()) ? int(n) : fallback;
}

bool Settings::valid(const std::string& key, const std::string& value) const {
    if (key == "color_grade") return value == "off" || value == "sepia";
    const Option* o = option(key);
    if (!o || (o->kind != OptKind::Check && o->kind != OptKind::Choice)) return false;
    for (const auto& c : o->choices)
        if (c.id == value) return c.built;
    return false;
}

void Settings::notify(const std::string& key) {
    if (batching_) return;
    for (auto& l : listeners_) l(key);
}

bool Settings::set(const std::string& key, const std::string& value) {
    if (!valid(key, value)) return false;
    if (values_[key] == value) return true;
    values_[key] = value;
    if (!batching_) save();
    notify(key);
    return true;
}

void Settings::step(const std::string& key, int dir) {
    const Option* o = option(key);
    if (!o) return;
    if (o->kind == OptKind::Check) {
        set(key, on(key) ? "off" : "on");
        return;
    }
    int n = int(o->choices.size());
    int i = level(key);
    for (int k = 0; k < n; ++k) {
        i += dir;
        if (i < 0 || i >= n) return;  // clamp at the ends
        if (o->choices[size_t(i)].built) {
            set(key, o->choices[size_t(i)].id);
            return;
        }
    }
}

bool Settings::applyMode(const std::string& id) {
    // Effect keys moved together by the presets.
    const char* fx5[] = {"bokeh", "particles", "bloom", "film_grain", "ssao", "star_blur"};
    std::map<std::string, std::string> v;
    auto allFx = [&](const char* lvl5, const char* lvl4, const char* streaks, const char* mult) {
        for (const char* k : fx5) v[k] = lvl5;
        v["chromatic"] = lvl4;
        v["light_streaks"] = streaks;
        v["more_lights"] = mult;
        v["light_dust"] = mult;
    };
    if (id == "mode_potato") {
        allFx("none", "none", "none", "none");
        v["resolution"] = "720", v["antialiasing"] = "none", v["max_fps"] = "60";
        v["cinematic_color"] = "off", v["shadows_all"] = "off", v["color_grade"] = "off";
    } else if (id == "mode_steam_deck") {
        allFx("light", "light", "very_light", "none");
        v["resolution"] = "800", v["antialiasing"] = "fxaa", v["max_fps"] = "60";
        v["shadows_all"] = "off", v["color_grade"] = "off";
    } else if (id == "mode_comfort") {
        for (const auto& [k, d] : defaults_) v[k] = d;
        // keep the player's backends, window and controls
        for (const char* k : {"graphics_backend", "audio_backend", "screen_mode", "mouse", "touch", "fps_counter", "highway_size"})
            v.erase(k);
        v["max_fps"] = "60";
    } else if (id == "mode_comfort_plus") {
        allFx("strong", "strong", "medium", "1.5x");
        v["light_dust"] = "2.5x";
        v["resolution"] = "1440", v["antialiasing"] = "ssaa", v["max_fps"] = "120";
        v["shadows_all"] = "on", v["color_grade"] = "off";
    } else if (id == "mode_max_hd" || id == "mode_max_4k" || id == "mode_good_old_days") {
        allFx("stronger", "strong", "medium", "2.5x");
        v["antialiasing"] = "ssaa", v["max_fps"] = "240", v["cinematic_color"] = "on", v["shadows_all"] = "on";
        v["resolution"] = id == "mode_max_4k" ? "2160" : id == "mode_good_old_days" ? "448" : "1080";
        v["color_grade"] = id == "mode_good_old_days" ? "sepia" : "off";
    } else {
        return false;
    }
    batching_ = true;
    for (const auto& [k, val] : v) set(k, val);
    batching_ = false;
    save();
    for (auto& l : listeners_) l("*");
    return true;
}

// ---- file ---------------------------------------------------------------------
// A small reader for the flat {"version": n, "settings": {"k": "v", ...}} file.

namespace {

bool readString(const std::string& s, size_t& i, std::string& out) {
    while (i < s.size() && s[i] != '"') ++i;
    if (i >= s.size()) return false;
    ++i;
    out.clear();
    while (i < s.size() && s[i] != '"') {
        if (s[i] == '\\' && i + 1 < s.size()) ++i;
        out += s[i++];
    }
    if (i >= s.size()) return false;
    ++i;
    return true;
}

std::string escape(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        o += c;
    }
    return o;
}

}  // namespace

void Settings::load(const std::string& dir) {
    path_ = dir + "enhanced.json";
    size_t size = 0;
    void* data = SDL_LoadFile(path_.c_str(), &size);
    if (!data) return;  // first run: defaults
    std::string s((const char*)data, size);
    SDL_free(data);
    size_t at = s.find("\"settings\"");
    if (at == std::string::npos) return;
    size_t i = s.find('{', at);
    if (i == std::string::npos) return;
    ++i;
    while (i < s.size()) {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r' || s[i] == '\t' || s[i] == ',')) ++i;
        if (i >= s.size() || s[i] == '}') break;
        std::string k, v;
        if (!readString(s, i, k)) break;
        i = s.find(':', i);
        if (i == std::string::npos) break;
        ++i;
        if (!readString(s, i, v)) break;
        if (valid(k, v)) values_[k] = v;
        else SDL_Log("gd00: enhanced.json: dropped %s=%s", k.c_str(), v.c_str());
    }
}

void Settings::adopt(const Settings& draft) {
    for (const auto& [k, v] : draft.values_)
        if (valid(k, v)) values_[k] = v;
    save();
    notify("*");
}

bool Settings::save() const {
    if (path_.empty()) return false;
    std::string out = "{\n  \"version\": 1,\n  \"settings\": {\n";
    size_t n = 0;
    for (const auto& [k, v] : values_) {
        out += "    \"" + escape(k) + "\": \"" + escape(v) + "\"";
        out += (++n < values_.size()) ? ",\n" : "\n";
    }
    out += "  }\n}\n";
    std::string tmp = path_ + ".tmp";
    if (!SDL_SaveFile(tmp.c_str(), out.data(), out.size())) return false;
    return SDL_RenamePath(tmp.c_str(), path_.c_str());
}

}  // namespace gd00
