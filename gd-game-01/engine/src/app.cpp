// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "app.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <cstring>
#include <random>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
#include <memory>
#include <mutex>
#include <optional>

#include "audio/mixer.h"
#include "audio/preview_loader.h"
#include "data/dta.h"
#include "data/game_data.h"
#include "data/json.h"
#include "data/midi.h"
#include "game/autoplay.h"
#include "game/chart.h"
#include "game/player.h"
#include "game/rules.h"
#include "game/foreign_songs.h"
#include "game/song_db.h"
#include "input/input.h"
#include "gd/core/render/device.h"
#include "gd/core/render/screen_fit.h"
#include "render/hdr_output.h"
#include "render/highway.h"
#include "render/scene_renderer.h"
#include "render/track_renderer.h"
#include "render/venue_renderer.h"
#include "render/vk_upscaler.h"
#include "script/script.h"
#include "ui/panel.h"
#include "audio/crowd_audio.h"
#include "audio/synth.h"
#include "game/campaign.h"
#include "video/mpeg2.h"
#include "video/pss.h"
#include "ui/ui_system.h"
#include "scene/scene.h"
#include "scene/particles.h"
#include "platform/gpu_select.h"
#include "platform/paths.h"
#include "platform/app_icon.h"
#include "gd/core/audio/speed_options.h"
#include "gd/core/audio/time_stretch.h"
#include <cctype>
#include <filesystem>
#ifdef __ANDROID__
#include "platform/android_data.h"
#endif

namespace {

constexpr double kLeadInMs = 2000;
// GamePanel start (FUN_00105b80): the clock starts at -(intro shot duration),
// 10000 ms in every venue's camera.dta, and the game panel gets intro_start.
constexpr double kIntroMs = 10000;
// game.dta (track_extend_ms -2000): arena extend_track -> track_panel do_extend_sequence.
constexpr float kTrackExtendMs = -2000;
constexpr float kOutroMs = 2500;
constexpr float kOutroMaxMs = 30000;
// Window and message box title.
constexpr const char* kAppTitle = "Guitar Dream Engine: Game 01";
const SDL_Color kText{230, 230, 235, 255}, kDim{140, 140, 150, 255}, kAccent{255, 210, 80, 255}, kBad{240, 90, 80, 255};

std::string configPath() {
    return prefDir().empty() ? std::string() : prefDir() + "config.txt";
}

// The career save (one file for the 8 profiles and the high scores, like the
// PS2 memory card's BASLUS-21224/data).
std::string careerPath() {
    return prefDir().empty() ? std::string("career.json") : prefDir() + "career.json";
}

// The port's Enhanced Settings (options > Enhanced Settings), apart from the career.
std::string enhancedPath() {
    return prefDir().empty() ? std::string("enhanced.json") : prefDir() + "enhanced.json";
}

// Enhanced Settings (enhanced.json), laid out as universal_mechanisms.md
// 1.2.2 at the repository root. Every visual effect defaults to the original
// look (the "Original feel" mode); only the window, the frame rate, the
// internal resolution, the FPS counter and touch follow the build
// (gd-game-01/README.md, "Default settings"): desktop Linux, Windows and
// macOS; the Steam Deck build (Linux built with -DGD01_STEAM_DECK=ON); Android.

// The Modes buttons (Enhanced > MODES): each sets every value it names at
// once; anything it leaves out keeps its value. "original" is also the
// defaults' look.
std::map<std::string, Json> enhancedPreset(const std::string& mode) {
    auto b = [](bool v) { return Json::boolean(v); };
    auto t = [](const char* v) { return Json::string(v); };
    // Every effect at its lowest, its original and its highest.
    const std::map<std::string, Json> none = {
        {"bokeh", t("none")},        {"particles", t("none")},   {"bloom", t("none")},       {"cinematic_color", b(false)},
        {"film_grain", t("none")},   {"chromatic", t("none")},   {"ssao", t("none")},
        {"star_blur", t("none")},    {"shadows_all", b(false)},  {"more_lights", t("none")}, {"light_dust", t("none")},
        {"color_grade", t("off")},  {"sharpening", t("off")},   {"antialiasing", t("none")},
        {"ai_upscaling", t("none")}, {"sharp_ui", b(false)},    {"hdr", t("none")}};
    std::map<std::string, Json> original = none;
    original["bokeh"] = t("medium");  // the original's own depth of field
    original["particles"] = t("original");
    std::map<std::string, Json> max = {
        {"bokeh", t("stronger")},  {"particles", t("2x")},      {"bloom", t("3x")},          {"cinematic_color", b(true)},
        {"film_grain", t("stronger")}, {"chromatic", t("strong")}, {"ssao", t("stronger")},
        {"star_blur", t("stronger")}, {"shadows_all", b(true)}, {"more_lights", t("2.5x")},  {"light_dust", t("2.5x")},
        {"color_grade", t("off")},   {"sharpening", t("low")},    {"antialiasing", t("taa")},
        {"ai_upscaling", t("none")}, {"sharp_ui", b(true)},      {"hdr", t("emulated")}};
    auto with = [](std::map<std::string, Json> m, std::map<std::string, Json> over) {
        for (auto& [k, v] : over) m[k] = v;
        return m;
    };
    if (mode == "steam_deck")  // light effects that hold 60 FPS on a handheld
        return with(original, {{"screen_mode", t("fullscreen")}, {"max_fps", t("60")}, {"internal_res", t("800")},
                               {"bloom", t("original")}, {"cinematic_color", b(true)}, {"star_blur", t("light")},
                               {"antialiasing", t("fxaa")}, {"sharp_ui", b(true)}, {"fps_counter", b(false)}});
    if (mode == "original") return with(original, {{"max_fps", t("60")}});
    if (mode == "clean")  // no effects, a sharp full HD picture
        return with(none, {{"internal_res", t("1080")}, {"max_fps", t("120")}, {"particles", t("original")},
                           {"antialiasing", t("fxaa")}, {"sharp_ui", b(true)}});
    if (mode == "max_hd") return with(max, {{"internal_res", t("1080")}, {"max_fps", t("240")}});
    if (mode == "max_4k") return with(max, {{"internal_res", t("2160")}, {"max_fps", t("240")}});
    if (mode == "budget") return with(none, {{"max_fps", t("60")}, {"internal_res", t("720")}});
    if (mode == "good_old_days")  // every effect, in sepia, at the PS2's resolution
        return with(max, {{"color_grade", t("sepia")}, {"internal_res", t("448")}, {"max_fps", t("60")}, {"antialiasing", t("none")},
                          {"hdr", t("none")}});
    return {};
}

// The window, frame rate, resolution and touch of each build; Steam Deck is
// also what the Steam Deck mode sets.
std::map<std::string, Json> profileValues(bool deck) {
    auto b = [](bool v) { return Json::boolean(v); };
    auto t = [](const char* v) { return Json::string(v); };
    std::map<std::string, Json> d = enhancedPreset("original");
    // Fleet defaults (wave 20261118 §4, owner), every OS: FPS counter on,
    // full-screen no border, 1080p, sharp UI on, bloom off; touch and
    // shake=whammy off on desktop (on for handhelds below).
    for (auto& [k, v] : std::map<std::string, Json>{{"screen_mode", t("borderless")}, {"fps_counter", b(true)},
                                                    {"internal_res", t("1080")}, {"sharp_ui", b(true)}, {"bloom", t("none")},
                                                    {"touch", b(false)}, {"shake_whammy", b(false)}})
        d[k] = v;
    // Max FPS: 120 on Windows and macOS, 60 on Linux.
#if defined(_WIN32) || defined(__APPLE__)
    d["max_fps"] = t("120");
#else
    d["max_fps"] = t("60");
#endif
    // Handhelds (Android always, or a Steam Deck build): touch and shake=whammy
    // on, 60 FPS.
    auto handheld = [&] {
        for (auto& [k, v] : std::map<std::string, Json>{{"max_fps", t("60")}, {"touch", b(true)}, {"shake_whammy", b(true)}})
            d[k] = v;
    };
#if defined(__ANDROID__)
    (void)deck;
    handheld();
#else
#if defined(GD01_STEAM_DECK)
    deck = true;
#endif
    if (deck) handheld();
#endif
    return d;
}

// The graphics backend a fresh start uses. Wave 20261118 §4 (owner): the
// shared core backend everywhere — Vulkan on Windows / Linux / Steam Deck /
// Android, sdl3 on macOS. (Supersedes GDALL-050's macOS/Android = local.)
// NOTE: gd01's Android rendering used GLES ("local"); Vulkan on Android falls
// back to local if the core Vulkan path can't start (local is kept for now).
#if defined(__APPLE__)
constexpr const char* kDefaultGraphicsBackend = "sdl3";
#else
constexpr const char* kDefaultGraphicsBackend = "vulkan";
#endif
// enhanced.json's settings_version: 2 = Vulkan the default on Windows / Linux
// (GDALL-050); 3 = wave 20261118 §4 fleet defaults (core backends everywhere,
// FPS counter on, full-screen no border, 1080p, sharp UI, bloom off, per-OS
// max-fps/touch/shake). An older file takes the new defaults of the policy
// keys once.
constexpr int kEnhancedVersion = 3;

// Enhanced Settings defaults (keys of enhanced.json): the build's profile
// over the rest. XInput controllers and Rock Band guitars are always on (no
// setting since 1.1.7).
const std::map<std::string, Json>& enhancedDefaults() {
    static const std::map<std::string, Json> d = [] {
        std::map<std::string, Json> m = {
        {"mouse", Json::boolean(true)},           {"touch", Json::boolean(false)},
        {"shake_whammy", Json::boolean(true)},
        {"screen_mode", Json::string("windowed")},
        {"screen_fit", Json::string("fit")},  // Enhanced > Screen Fit (W12F-20, #150): letterboxed, as before
        {"max_fps", Json::string("120")},         {"fps_counter", Json::boolean(false)},
        {"internal_res", Json::string("1080")},   {"ai_upscaling_mode", Json::string("quality")},
        {"hopo_mode", Json::string("original")},  {"no_shaky_cam", Json::boolean(false)},
        {"no_menu_transitions", Json::boolean(false)},
        {"skip_intro", Json::boolean(false)},  // Enhanced > Skip Intro (W12F-15, #169): off, as the original
        {"cut_content", Json::boolean(false)},    {"no_fail", Json::boolean(false)},
        {"autoplay", Json::boolean(false)},
        {"easy_chords", Json::boolean(false)},  // Enhanced > Accessibility (GDALL-039): off, as the original
        // Cheats & Enhancers > Song Speed / Track Speed (GDALL-053 / 054): the
        // keys and values of every game (gd-engine-core speed_options.h).
        {"song_speed", Json::string(gd::core::speed::kSongSpeedDefault)},
        {"track_speed", Json::string(gd::core::speed::kTrackSpeedDefault)},
        {"cheat_air_guitar", Json::boolean(false)}, {"cheat_gh_guitar", Json::boolean(false)},
        {"cheat_unlock_all", Json::boolean(false)}, {"cheat_full_meter", Json::boolean(false)},
        {"cheat_no_venue", Json::boolean(false)},   {"cheat_monkey_crowd", Json::boolean(false)},
        {"cheat_skull_crowd", Json::boolean(false)}, {"audio_offset", Json::string("0")},
        {"video_offset", Json::string("0")},
        // Enhanced > HDR > True HDR output levels (#80): paper white and the
        // black floor in nits. Free numbers (like the offsets), clamped where
        // they reach the renderer. 203 = the HDR reference paper white.
        {"hdr_white", Json::string("203")}, {"hdr_black", Json::string("0")},
        // Enhanced > Performance > Graphics / Audio backend (GDCORE-006): read
        // once at start-up (startupGraphicsBackend / startupAudioBackend); no
        // Mode button sets them. Graphics: Vulkan on Windows / Linux (GDALL-050),
        // local elsewhere.
        {"graphics_backend", Json::string(kDefaultGraphicsBackend)}, {"audio_backend", Json::string("miniaudio")},
        };
        for (auto& [k, v] : profileValues(false)) m[k] = v;
        return m;
    }();
    return d;
}
// The values a choice setting may take (Load User Settings drops anything else).
const std::map<std::string, std::set<std::string>>& enhancedChoices() {
    static const std::map<std::string, std::set<std::string>> c = {
        {"screen_mode", {"windowed", "fullscreen", "borderless"}},
        {"screen_fit", {"fit", "stretch"}},
        {"max_fps", {"60", "120", "144", "240", "unlimited"}},
        {"internal_res", {"448", "480", "720", "800", "900", "1080", "1440", "2160"}},
        {"antialiasing", {"none", "fxaa", "ssaa", "taa"}},
        {"ai_upscaling", {"none", "fsr1", "fsr31", "dlss4", "dlss5"}},  // a saved "fsr4" (removed) loads as none
        {"ai_upscaling_mode", {"performance", "balanced", "quality", "native"}},
        {"bokeh", {"none", "light", "medium", "strong", "stronger"}},
        {"particles", {"none", "original", "2x"}},
        {"bloom", {"none", "original", "2x", "3x"}},
        {"film_grain", {"none", "light", "medium", "strong", "stronger"}},
        {"chromatic", {"none", "light", "medium", "strong"}},
        {"ssao", {"none", "light", "medium", "strong", "stronger"}},
        {"star_blur", {"none", "light", "medium", "strong", "stronger"}},
        {"more_lights", {"none", "1.5x", "2x", "2.5x"}},
        {"light_dust", {"none", "1.5x", "2x", "2.5x"}},
        {"color_grade", {"off", "warm", "cold", "vintage", "noir", "neon", "sepia"}},
        {"sharpening", {"off", "low", "high"}},
        {"hdr", {"none", "emulated", "true"}},
        // engine-backend-guidelines.md 1 / rule 7: only what the platform can run (no OpenGL on macOS).
#ifdef __APPLE__
        {"graphics_backend", {"local", "sdl3", "vulkan"}},
#else
        {"graphics_backend", {"local", "sdl3", "vulkan", "opengl3"}},
#endif
        {"audio_backend", {"local", "miniaudio", "openal", "faudio"}},
        {"hopo_mode", {"original", "forgiving"}},
        {"song_speed", std::set<std::string>(std::begin(gd::core::speed::kSongSpeeds), std::end(gd::core::speed::kSongSpeeds))},
        {"track_speed", std::set<std::string>(std::begin(gd::core::speed::kTrackSpeeds), std::end(gd::core::speed::kTrackSpeeds))}};
    return c;
}
// The ranged choices in order, weakest first (enhancedLevel).
const std::map<std::string, std::vector<std::string>>& enhancedLevels() {
    static const std::map<std::string, std::vector<std::string>> l = {
        {"bloom", {"none", "original", "2x", "3x"}},
        {"film_grain", {"none", "light", "medium", "strong", "stronger"}},
        {"chromatic", {"none", "light", "medium", "strong"}},
        {"ssao", {"none", "light", "medium", "strong", "stronger"}},
        {"star_blur", {"none", "light", "medium", "strong", "stronger"}},
        {"more_lights", {"none", "1.5x", "2x", "2.5x"}},
        {"light_dust", {"none", "1.5x", "2x", "2.5x"}},
        {"bokeh", {"none", "light", "medium", "strong", "stronger"}}};
    return l;
}
// Settings saved by 1.1.6 and older take the new values (universal menus,
// 1.1.7): check boxes that became ranges, renamed levels. Unknown values are
// left for the validation (they fall back to the default).
void migrateEnhanced(Json& e) {
    if (e.type != Json::Type::Object) return;
    auto map = [&](const char* key, std::initializer_list<std::pair<const char*, const char*>> m) {
        if (!e.has(key)) return;
        const Json& v = e[key];
        std::string from = v.type == Json::Type::Bool ? (v.truthy() ? "true" : "false") : v.type == Json::Type::String ? v.s : "";
        for (const auto& [a, b] : m)
            if (from == a) {
                e.set(key, Json::string(b));
                return;
            }
    };
    map("bokeh", {{"regular", "medium"}});
    map("particles", {{"true", "original"}, {"false", "none"}});
    map("bloom", {{"off", "none"}, {"low", "original"}, {"medium", "2x"}, {"high", "3x"}});
    map("film_grain", {{"off", "none"}});
    map("chromatic", {{"true", "medium"}, {"false", "none"}});
    map("ssao", {{"true", "medium"}, {"false", "none"}});
    map("star_blur", {{"high", "strong"}});
    map("more_lights", {{"off", "none"}, {"subtle", "1.5x"}, {"strong", "2x"}});
    map("light_dust", {{"true", "1.5x"}, {"false", "none"}});
    // Wave 20261118 §4 (supersedes GDALL-050): a file older than the current
    // settings_version takes the new fleet defaults of the policy keys once
    // (its stored values for them are dropped so enhancedDefaults wins — core
    // backends, FPS counter on, full-screen no border, 1080p, sharp UI, bloom
    // off, per-OS max-fps/touch/shake); a value the player sets afterwards
    // stays (the file is at the current version then).
    // Wave 20261118 §4 (supersedes GDALL-050): an older file's old-default
    // "local" backends take the new core defaults once — graphics to Vulkan /
    // sdl3, audio to miniaudio; a non-local choice the player made stays. The
    // new fleet defaults themselves (FPS counter on, full-screen no border,
    // 1080p, sharp UI, bloom off, per-OS max-fps/touch/shake) apply to a fresh
    // enhanced.json (enhancedDefaults); an existing file keeps its other values.
    const bool older = !e.has("settings_version") || e["settings_version"].num() < kEnhancedVersion;
    if (older) {
        if (e.has("graphics_backend") && e["graphics_backend"].type == Json::Type::String && e["graphics_backend"].s == "local")
            e.set("graphics_backend", Json::string(kDefaultGraphicsBackend));
        if (e.has("audio_backend") && e["audio_backend"].type == Json::Type::String && e["audio_backend"].s == "local")
            e.set("audio_backend", Json::string("miniaudio"));
    }
    // XInput and Rock Band guitars are always on now; Ground Fog and Light
    // Streaks were removed (1.1.7): their saved values are dropped.
    // A backend this build does not offer (OpenGL3 copied from another OS to
    // macOS, a typo) is dropped: the game starts on the default (GDCORE-006).
    auto offered = [&](const std::string& k, const Json& v) {
        if (k != "graphics_backend" && k != "audio_backend") return true;
        const auto& c = enhancedChoices().at(k);
        return v.type == Json::Type::String && c.count(v.s) > 0;
    };
    Json kept = Json::object();
    for (const auto& [k, v] : e.o)
        if (k != "xinput" && k != "rockband" && k != "ground_fog" && k != "light_streaks" && offered(k, v)) kept.set(k, v);
    kept.set("settings_version", Json::number(kEnhancedVersion));
    e = std::move(kept);
}
// Enhanced > Performance > Graphics / Audio backend as the game started with
// them (GDCORE-006): latched by App::run right after enhanced.json is read, so
// a change in the menu applies on the next start (engine-backend-guidelines.md
// rule 4). Read through startupGraphicsBackend / startupAudioBackend (app.h).
struct StartupBackends {
    bool latched = false;
    std::string graphics = "local", audio = "local";
};
StartupBackends& startupBackends() {
    static StartupBackends b;
    return b;
}
// `e` is enhanced.json after migrateEnhanced (anything not offered is gone).
void latchStartupBackends(const Json& e) {
    StartupBackends& b = startupBackends();
    b.latched = true;
    b.graphics = e.has("graphics_backend") ? e["graphics_backend"].str() : kDefaultGraphicsBackend;
    b.audio = e.has("audio_backend") ? e["audio_backend"].str() : "local";
}
// Number settings (as strings, ms) and their range.
const std::map<std::string, std::pair<int, int>>& enhancedRanges() {
    static const std::map<std::string, std::pair<int, int>> r = {{"audio_offset", {-300, 500}}, {"video_offset", {-300, 500}}};
    return r;
}
// Cheats that cannot be on together (one script variable each): turning one
// on turns its partner off.
const std::map<std::string, std::string>& enhancedExclusive() {
    static const std::map<std::string, std::string> x = {
        {"cheat_air_guitar", "cheat_gh_guitar"}, {"cheat_gh_guitar", "cheat_air_guitar"},
        {"cheat_monkey_crowd", "cheat_skull_crowd"}, {"cheat_skull_crowd", "cheat_monkey_crowd"}};
    return x;
}

// The disc image the game starts with: the one picked last time, else an
// .iso lying next to the program (the Steam Deck instructions put it there;
// Game Mode may show no file picker).
std::string loadRememberedPath() {
    std::ifstream in(configPath());
    std::string line;
    while (std::getline(in, line))
        if (line.rfind("data=", 0) == 0) return line.substr(5);
#ifndef __ANDROID__
    if (const char* base = SDL_GetBasePath()) {
        std::error_code ec;
        for (const auto& e : std::filesystem::directory_iterator(std::filesystem::path(base), ec)) {
            std::string ext = e.path().extension().string();
            for (char& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
            if ((ext == ".iso" || ext == ".chd") && e.is_regular_file(ec)) return e.path().string();
        }
    }
#endif
    return {};
}

void rememberPath(const std::string& path) {
    std::ofstream out(configPath());
    out << "data=" << path << "\n";
}

// Require Strum (#98, GD01-326): the device that plays decides, not the one
// last used in the menus. The player was made with the menus' last mode, so
// a guitar's d-pad Left / Right (sent as a joypad's), the mouse or another
// pad there left a guitar with Require Strum on playing as a joypad (a fret
// alone hit) for the whole song or tutorial lesson.
void followPlayMode(Player& pl, const InputEvent& e) {
    if (e.down && (isFret(e.action) || e.action == Action::Strum)) pl.setMode(e.mode);
}

class App {
public:
    explicit App(const Options& o) : opt_(o), difficulty_(std::clamp(o.difficulty, 0, 3)) {}
    // track2_ is declared before renderer_, so it would be destroyed after
    // it: its SceneRenderer frees GPU objects through renderer_ (#100).
    ~App() {
        previewLoader_.cancel();
        track2_.reset();
    }
    int run(int* restartSlot = nullptr);  // restartSlot: set (the profile slot) when Restart Now ends the run

private:
    enum class Screen { NeedData, Menu, Playing, Paused, Results, SceneView, PanelView };

    void tryLoadData(const std::string& path);
    void startSong(size_t index, ControllerMode mode);
    // Tutorials (docs/tutorials_plan.md §2.4, §7.1): basement with no band, the
    // TUTORIAL camera, the tutorial bank; songs load and start on the script's word.
    void tutorialLoad(size_t index);
    void tutorialStart(bool skipIntro, bool startPaused);
    bool tutorial_ = false;
    // Development aid (GD01_TUTLOG, walk tutorial_wrapup_vo): logs when the
    // voice-over stream stops.
    bool voiceWasPlaying_ = false;
    void logVoiceEnd() {
        static const bool log = SDL_getenv("GD01_TUTLOG") != nullptr;
        const bool now = mixer_.streamPlaying(Mixer::kVoice);
        if (log && voiceWasPlaying_ && !now) SDL_Log("tutorial %.1f s: voice-over ended", SDL_GetTicks() / 1000.0);
        voiceWasPlaying_ = now;
    }
    int escapes_ = 0;  // Back presses in a row on the main menu
    bool attractAutoplay_ = false;  // set_auto_play before the song starts
    bool skipIntro_ = false;        // Enhanced > Skip Intro, read once at boot
    // UnmuteBeatMatchAudio (docs/guitar_audio.md): each player's SlipTo calls
    // seen (resyncs of that player's guitar copy), the common-section flag
    // (+0xe0: active players 0 or 3) and its gain, latched with set_volume.
    std::array<int, 2> slipTosSeen_{};
    bool guitarCommon_ = false;
    float commonAtten_ = 1;
    void setupGuitarCopies();
    // Face-off (docs/multiplayer_plan.md): player 2, its highway and autoplay.
    bool multi_ = false;
    std::unique_ptr<Player> player2_;
    std::unique_ptr<TrackRenderer> track2_;
    std::unique_ptr<Autoplay> autoplay2_;
    std::vector<float> flashes2_ = std::vector<float>(5, 0.0f);
    bool hitting2_ = false;
    size_t activeCursor_ = 0;
    int activeMask_ = -1;
    ControllerMode mode2_ = ControllerMode::Guitar;
    Player* playerAt(int p) const { return p == 0 ? player_.get() : p == 1 && multi_ ? player2_.get() : nullptr; }
    void pollPlayer(int p, float t);
    std::unique_ptr<VgsStream> tutorialVgs_;
    std::vector<Mixer::Track> tutorialTracks_;
    uint32_t heldFrets_ = 0;  // player 0's frets and strum bar as levels (the tutorial trainers)
    bool strumHeld_ = false;
    void endSong();
    void captureDebugScreenshot();
    void onAction(const InputEvent& e);
    void frame();
    void drawNeedData();
    void drawLogo();
    void drawTouchButtons();
    void drawVersion();
    int logoTexture_ = -1;  // the badge on the first screen (0: could not load)
    void drawMenu();
    void drawResults();

    Options opt_;
    SDL_Window* window_ = nullptr;
    Renderer renderer_;
    Input input_;
    Mixer mixer_;
    std::unique_ptr<Synth> synth_;        // sound effects (banks, sequences)
    std::unique_ptr<CrowdAudio> crowd_;   // the venue's crowd streams
    std::unique_ptr<Campaign> campaign_;  // career profiles, unlocks, high scores
    std::string careerVenue_, careerCharacter_, careerGuitar_;  // career overrides of the song's quickplay setup
    int baseScore(int player = -1) const;  // over the gems `player` owns (-1: all)
    Highway highway_;
    std::unique_ptr<TrackRenderer> track_;  // the original highway, when its scene loads
    std::unique_ptr<VenueRenderer> venue_;  // the song's venue, when it loads
    // [I] Enhanced Settings' backdrop: a medium venue (big_club) posed once and
    // frozen, filmed close on the singer's microphone. Loaded at startup and
    // kept, so the menu opens on the next frame (universal_mechanisms.md).
    std::unique_ptr<VenueRenderer> backdrop_;
    bool backdropShown_ = false, backdropTried_ = false;
    void loadBackdrop();
#ifdef __ANDROID__
    AndroidIsoImport isoImport_;
#endif
    std::array<float, 3> backdropMic_{};
    bool drawMenuBackdrop(float& focusX, float& focusY);
    ControllerMode uiMode_ = ControllerMode::Joypad;  // the controller last used in the menus
    size_t venueEvent_ = 0;                 // next song event for the venue
    size_t venueTrigger_ = 0;               // next TRIGGERS message
    float venueMs_ = -1e9f;                 // song time of the last venue update
    void updateVenue(float t);
    bool running_ = true;
    bool restart_ = false;  // Enhanced > Graphics / Audio backend > Restart Now
    // The mouse cursor (#98, GD01-322): shown in the menus (and the pause
    // menu) while the mouse is used, hidden while a song plays, 3 s after the
    // mouse stops, and at once when a key, a guitar or a gamepad drives them.
    bool cursorShown_ = true;
    double mouseUsedMs_ = -1e9;
    void cursorEvent(const SDL_Event& e);
    void updateCursor();
    // A tutorial's pause menu is up (the game stays Playing under it, #98).
    bool tutorialMenuUp() const { return tutorial_ && ui_ && ui_->currentScreen().rfind("tut_pause", 0) == 0; }
    Screen screen_ = Screen::NeedData;
    std::string message_;

    std::unique_ptr<GameData> data_;
    Rules rules_;
    // Enhanced > Song Speed / Track Speed (GDALL-053 / 054), read when a song
    // loads: the song's speed, the factor on the difficulty's track speed, and
    // the rules the players use (the hit window x the song speed above 100 %).
    double songSpeed_ = 1;
    float trackFactor_ = 1;
    Rules playRules_;
    float trackSpeedNow() const {
        return gd::core::speed::scrollSpeed(rules_.trackSpeed[size_t(difficulty_)], trackFactor_, songSpeed_);
    }
    std::vector<SongInfo> songs_;
    ForeignLibrary foreignLib_;  // additive songs: discs the launcher shared (GDALL-042)
    size_t selected_ = 0;
    int difficulty_;

    std::unique_ptr<Song> song_;
    std::unique_ptr<Player> player_;
    std::unique_ptr<Autoplay> autoplay_;
    size_t playingIndex_ = 0;
    std::vector<float> flashes_ = std::vector<float>(5, 0.0f);
    uint64_t lastFrameNs_ = 0;
    uint64_t fpsWindowNs_ = 0;
    int fpsFrames_ = 0;
    uint64_t fpsPasses_ = 0, fpsUploads_ = 0;  // GD01_FRAMELOG: the counters at the window's start
    float fps_ = 0, fpsWorst_ = 0;

    // Scene viewer (development).
    void openSceneView();
    void drawSceneView();
    std::unique_ptr<Scene> viewScene_;
    std::unique_ptr<UiSystem> ui_;  // the original menus (ghui scripts)
    Json enhanced_ = Json::object();  // Enhanced Settings (enhanced.json)
    // Enhanced > HDR > True HDR: the window's surface (chosen at start) and why it is SDR when it is.
    hdr::Surface hdrSurface_ = hdr::Surface::Sdr;
    std::string hdrReason_;
    std::string hdrStatus() const;
    std::string hdrApplied_;  // the mode last applied (logged on change)
    float hdrWhiteApplied_ = -1, hdrBlackApplied_ = -1;  // the White / Black levels last applied, in nits (#80)
    // A setting's value in effect: saved, else its default.
    Json enhanced(const std::string& key) const {
#ifdef __ANDROID__
        if (key == "touch") return Json::boolean(true);  // a phone may have no other control
#endif
        auto def = enhancedDefaults().find(key);
        if (enhanced_.has(key)) return enhanced_[key];
        return def != enhancedDefaults().end() ? def->second : Json();
    }
    bool enhancedOn(const std::string& key) const { return enhanced(key).truthy(); }
    // --av-offset plus the calibrated audio delay (Enhanced Settings).
    double avOffsetMs() const { return opt_.avOffsetMs + enhancedInt("audio_offset"); }
    int enhancedInt(const std::string& key) const { return std::atoi(enhanced(key).str().c_str()); }
    // A ranged choice's level: its place in enhancedLevels (0 none .. the strongest).
    int enhancedLevel(const std::string& key) const;
    void setEnhanced(const std::string& key, Json value);
    void saveEnhanced();
    void applyEnhanced();
    void postFrameExtras(PostFrame& pf, bool song);
    float starBlurFade_ = 0, starBlurTime_ = -1;
    void applyVenueLights(VenueRenderer& venue);
    void applyCheats(const std::string& only = "");
    // Enhanced Settings > Export User Files / Load User Settings / Load User
    // Progress: a system dialog picks the folder or file; its answer (from the
    // dialog's thread) is handled in the main loop.
    void userFiles(const std::string& action);
    void pollUserFiles();
    void exportUserFiles(const std::string& dir);
    bool importSettings(const std::string& file);
    bool importProgress(const std::string& file);
    std::mutex dialogMutex_;
    std::vector<std::pair<std::string, std::string>> dialogResults_;  // (action, path; "" = cancelled)
    std::string userFilesStatus_;
    std::string screenModeApplied_ = "windowed";
    // arena::<object> for the scripts: set_showing / showing on the venue's scenes.
    class VenueObjectProxy : public ScriptObject {
    public:
        VenueObjectProxy(const std::string& name, std::function<SceneObject*(const std::string&)> find)
            : ScriptObject(name), find_(std::move(find)) {}
        bool handleNative(Interp&, const std::string& msg, std::vector<Value>& a, Value& r) override {
            SceneObject* o = find_(name());
            Drawable* d = o ? o->drawable() : nullptr;
            r = Value::integer(0);
            if (msg == "set_showing") return d && (d->showing = !a.empty() && a[0].truthy()), true;
            if (msg == "showing") return r = Value::integer(d && d->showing), true;
            return true;
        }

    private:
        std::function<SceneObject*(const std::string&)> find_;
    };
    std::map<std::string, std::unique_ptr<VenueObjectProxy>> venueProxies_;
    void drawFpsCounter();
    void drawBackendLabel();
    uint64_t uiTicks_ = 0;
    void backToMenu();
    void uiButton(const InputEvent& e);
    void injectDebugKeys(std::vector<InputEvent>& out);
    // NAME YOUR BAND (#76): a key typed into the focused text entry is the
    // name's, not a game key (its release too). True when it was taken.
    bool typedKey(const SDL_Event& e);
    std::set<SDL_Keycode> typedKeys_;
    // Touch: the highways' lanes on screen while a song plays (Input::setTouchLanes).
    void updateTouchLanes();
    void songPreview(const std::string& id);
    int playerStat(const std::string& stat, int player = 0) const;
    float endMs_ = -1;  // song time the song was failed or finished, with the UI
    float songMs_ = 0;  // current song time
    bool hitting_ = false;  // GuitarCharacter "hitting" (hit_gem, cleared by miss / pass)
    // The beat-match controllers (PlayerMatcher ctor FUN_00107e90 creates them
    // disabled): FUN_001085d8 enables them on the first poll after GamePanel_v10
    // @0x105808 has left the intro clock, once the song clock passes -25 ms
    // (FUN_00105640 starts the audio). Until then input never reaches the
    // watcher; at enabling the frets held are synced (FUN_0025c070).
    bool controllerLive_[2] = {false, false};
    uint32_t heldBeforeLive_[2] = {0, 0};
    bool controllerLive(int p, float t);
    float lastSongMs_ = -1e30f;  // song time of the previous frame (intro timeline)
    int arenaExcitement_ = 2;    // the last excitement sent to the arena script
    bool musicStarted_ = false;  // arena music_start sent (measure 2)
    uint64_t endWallNs_ = 0;     // wall clock at game over (the game clock goes realtime)
    void arenaEvents(float t, float lastT);
    void playerEvent(const PlayerEvent& ev, int player = 0);
    void pollMenuMusic();
    bool menuMusicOn_ = false, previewing_ = false;
    // Additive songs: the foreign previews transcoded lately (re-hovering one is
    // instant), newest last, and the worker that transcodes them off the UI
    // thread (W12F-11). Declared after foreignLib_, so it stops before that goes.
    struct PreviewVgs {
        Bytes vgs;
        float lengthMs = 0;
    };
    std::vector<std::pair<std::string, PreviewVgs>> previewCache_;
    std::string previewWant_;  // the foreign song whose preview is being prepared ("" none)
    PreviewLoader<PreviewVgs> previewLoader_;
    // GD01_PREVIEWLOG (walk custom_preview): from the ask to the preview
    // playing, the longest UI frame (the transcode no longer runs in one).
    uint64_t previewAskNs_ = 0, previewPollNs_ = 0;
    double previewLongestFrameMs_ = 0;
    void playForeignPreview(const SongInfo& info, const PreviewVgs& p);
    void pollPreview();
    std::string menuLoop_;  // the metamusic loop picked when the meta panel loaded
    // meta play_movie (FUN_0024edf8): one picture per NTSC frame, 48 kHz PCM on its
    // own stream, everything else frozen and silent; Green / X / Start skip.
    struct Movie {
        std::unique_ptr<PssMovie> pss;
        std::string path;
        uint64_t pos = 0, startNs = 0, next = 0;
        int texture = 0;
        SDL_AudioStream* audio = nullptr;
        std::unique_ptr<AudioRoute> route;  // the song's audio backend when not local (owns `audio`)
        Image frame;
    };
    std::unique_ptr<Movie> movie_;
    SDL_Joystick* virtualPad_ = nullptr;  // GD01_VIRTUAL_PAD (development aid)
    void startMovie(const std::string& file);
    void movieFrame();
    void endMovie();
    uint64_t nextPeopleNs_ = 0;
    std::mt19937 musicRng_{std::random_device{}()};
    std::unique_ptr<ScriptLoader> scripts_;
    std::unique_ptr<UiResources> uiRes_;
    std::unique_ptr<Panel> panel_;
    std::unique_ptr<SceneRenderer> viewRenderer_;
    std::vector<std::string> viewRoots_;
    std::string viewCam_;
};

void App::openSceneView() {
    try {
        viewScene_ = std::make_unique<Scene>(data_->read(opt_.viewScene));
        if (size_t slash = opt_.viewScene.rfind('/'); slash != std::string::npos)
            viewScene_->loadExternalTextures(*data_, opt_.viewScene.substr(0, slash));
        viewRenderer_ = std::make_unique<SceneRenderer>(renderer_, *viewScene_);
        viewCam_ = opt_.viewCam.empty() ? viewRenderer_->firstCamera() : opt_.viewCam;
        if (!opt_.viewRoot.empty()) {
            viewRoots_ = {opt_.viewRoot};
        } else {
            std::set<std::string> contained;
            for (const SceneObject& o : viewScene_->objects())
                if (o.view) contained.insert(o.view->draw.draws.begin(), o.view->draw.draws.end());
            for (const SceneObject& o : viewScene_->objects())
                if (o.view && !contained.count(o.name)) viewRoots_.push_back(o.name);
        }
        SDL_Log("Scene %s: %u objects, camera '%s', roots:", opt_.viewScene.c_str(), unsigned(viewScene_->objects().size()), viewCam_.c_str());
        for (const auto& r : viewRoots_) SDL_Log("  %s", r.c_str());
        screen_ = Screen::SceneView;
    } catch (const std::exception& ex) {
        message_ = ex.what();
    }
}

void App::drawSceneView() {
    Mat4 vp;
    if (viewCam_ == "auto") {
        vp = viewRenderer_->overviewCamera(kScreenW / kScreenH);
    } else if (!viewRenderer_->camera(viewCam_, kScreenW / kScreenH, vp)) {
        renderer_.text(20, 20, 2, kBad, "no camera '" + viewCam_ + "'");
        return;
    }
    renderer_.clearDepth();
    for (const auto& r : viewRoots_) viewRenderer_->draw(r, vp);
    renderer_.text(10, 700, 1.5f, kDim, opt_.viewScene + "  cam " + viewCam_);
}

void App::tryLoadData(const std::string& path) {
    try {
        auto data = std::make_unique<GameData>(path);
        Rules rules = loadRules(*data);
        auto songs = loadSongs(*data);
        // Tutorial songs go last: no menu lists them, the tutorials load them by id.
        auto firstTutorial = std::stable_partition(songs.begin(), songs.end(), [](const SongInfo& s) { return s.id.rfind("tutorial", 0) != 0; });
        if (firstTutorial == songs.begin()) throw std::runtime_error("No playable songs found in " + path);
        data_ = std::move(data);
        rules_ = rules;
        songs_ = std::move(songs);
        // Additive songs (GDALL-042): append the songs of the discs the launcher
        // shared (other games the player exposed in the Additive Music tool).
        previewLoader_.cancel();  // it reads the discs being replaced
        previewCache_.clear();
        foreignLib_ = {};
        const size_t nativeCount = songs_.size();
        for (SongInfo& fs : openForeignSongs(opt_.extraDiscs, foreignLib_)) songs_.push_back(std::move(fs));
        if (!foreignLib_.discs.empty()) {
            // A native song plays in a campaign venue with a guitarist archetype
            // and a backing band; a foreign song is in no campaign, so without a
            // stage its venue would be empty (the highway on black). Give each one
            // a real native setup (venue + character + band + anim tempo), rotating
            // them so foreign songs land in a lit venue with the band performing.
            std::vector<size_t> stages;
            for (size_t i = 0; i < nativeCount; ++i)
                if (!songs_[i].venue.empty() && !songs_[i].character.empty()) stages.push_back(i);
            for (size_t k = nativeCount, s = 0; k < songs_.size() && !stages.empty(); ++k, ++s) {
                const SongInfo& src = songs_[stages[s % stages.size()]];
                songs_[k].venue = src.venue;
                songs_[k].character = src.character;
                songs_[k].band = src.band;
                songs_[k].animTempo = src.animTempo;
            }
            SDL_Log("additive songs: %zu shared disc(s), %zu songs total", foreignLib_.discs.size(), songs_.size());
        }
        selected_ = 0;
        screen_ = Screen::Menu;
        message_.clear();
        rememberPath(path);
        try {
            synth_ = std::make_unique<Synth>(mixer_, *data_);
            crowd_ = std::make_unique<CrowdAudio>(mixer_, *data_);
            crowd_->fxVolume = [this] { return campaign_ ? campaign_->profile().options.fx : 1.0f; };
            synth_->loadMenuBanks();
            UiSystem::Hooks hooks;
            hooks.songs = [this]() -> const std::vector<SongInfo>& { return songs_; };
            hooks.startGame = [this](int index, int difficulty, const std::string& venue, const std::string& character,
                                     const std::string& guitar) {
                difficulty_ = difficulty;
                careerVenue_ = venue, careerCharacter_ = character, careerGuitar_ = guitar;
                if (index >= 0 && size_t(index) < songs_.size()) startSong(size_t(index), uiMode_);
            };
            try {
                campaign_ = std::make_unique<Campaign>(*data_);
            } catch (const std::exception& ex) {
                SDL_Log("career unavailable: %s", ex.what());
                campaign_.reset();
            }
            // The memory card is career.json: the boot screens load it (bootup_load) and the
            // autosave / data settings screens save it.
            hooks.loadCampaign = [this] { return campaign_ && campaign_->load(careerPath()); };
            hooks.saveCampaignFile = [this] { return campaign_ && campaign_->save(careerPath()); };
            hooks.saveExists = [this] { return std::ifstream(careerPath()).good(); };
            hooks.campaign = campaign_.get();
            hooks.saveCampaign = [this] {
                if (campaign_ && !campaign_->save(careerPath())) SDL_Log("career: could not save %s", careerPath().c_str());
            };
            // A song not at 100 % Song Speed saves no record (GDALL-053).
            hooks.noSave = [this] { return !gd::core::speed::savesRecords(songSpeed_); };
            hooks.starsOf = [this](int score) {
                int base = baseScore();
                return base <= 0 ? 3 : score >= 3 * base ? 5 : score >= 2 * base ? 4 : 3;
            };
            hooks.songPreview = [this](const std::string& id) { songPreview(id); };
            hooks.menuMusic = [this](bool on) {
                menuMusicOn_ = on;
                if (!on && !previewing_) mixer_.stopMusic(1000);
            };
            hooks.playMovie = [this](const std::string& file) { startMovie(file); };
            hooks.menuMusicLoad = [this] {
                menuLoop_.clear();
                menuMusicOn_ = true;
            };
            hooks.setPaused = [this](bool paused) {
                if (screen_ != Screen::Playing && screen_ != Screen::Paused) return;
                mixer_.setPaused(paused);
                synth_->pauseAll(paused);   // GamePanel SetPaused -> pause_all_sfx
                crowd_->setPaused(paused);  // ArenaPanel_v7
                screen_ = paused ? Screen::Paused : Screen::Playing;
            };
            hooks.leaveGame = [this] {
                if (tutorial_) {
                    tutorial_ = false;
                    tutorialVgs_.reset();
                    // The voice-over is the TutorialPanel's: its Unload ends it (#123).
                    crowd_->setEnabled(true);
                }
                mixer_.setPaused(false);
                mixer_.stop();
                mixer_.setSongSpeed(1);
                synth_->pauseAll(false);
                crowd_->turnOff();
                synth_->loadMenuBanks();  // MetaPanel: sfx/metagame
                venue_.reset();
                screen_ = Screen::Menu;
            };
            hooks.synth = synth_.get();
            hooks.crowd = crowd_.get();
            hooks.msPerTick = [this] {
                if (!song_) return 1.0f;
                double tick = song_->tempo.msToTick(songMs_);
                return float(song_->tempo.tickToMs(tick + 1) - song_->tempo.tickToMs(tick));
            };
            hooks.musicSpeed = [this](float speed) { mixer_.setSongSpeed(speed); };
            hooks.masterVolume = [this](float v) { mixer_.spu().setMaster(v); };
            hooks.depthOfField = [this](bool on) {
                if (venue_) venue_->setDepthOfField(on);
            };
            hooks.guitaristStarPower = [this] {
                if (venue_) venue_->startStarPower();
            };
            hooks.musicPaused = [this](bool paused) { mixer_.setSongSpeed(paused ? 0.0f : 1.0f); };
            hooks.tutorialLoad = [this](int index) { tutorialLoad(size_t(index)); };
            hooks.padConnected = [this](int slot) { return input_.padConnected(slot); };
            hooks.input = &input_;
            // CreditsPanel FUN_00141e18: credits.vgs, pans -1 / +1, looping, 1 s fade in to 0.8; 1.25 s fade out.
            hooks.creditsMusic = [this](bool on) {
                if (!on) return mixer_.stopStream(Mixer::kMusic, 1250);
                const std::string path = "sfx/streams/credits.vgs";
                if (!data_ || !data_->exists(path)) return;
                try {
                    auto vgs = std::make_unique<VgsStream>(data_->read(path));
                    std::vector<Mixer::Track> tracks(size_t(vgs->channels()));
                    for (size_t c = 0; c < tracks.size(); ++c) tracks[c].pan = c % 2 == 0 ? -1.0f : 1.0f;
                    mixer_.playStream(Mixer::kMusic, std::move(vgs), std::move(tracks), 0, 0, true, 1000, 0.8f);
                } catch (const std::exception& ex) {
                    SDL_Log("credits music: %s", ex.what());
                }
            };
            hooks.venueObject = [this](const std::string& name) -> ScriptObject* {
                if (!venue_ || !venue_->findObject(name)) return nullptr;
                auto& p = venueProxies_[name];
                if (!p) p = std::make_unique<VenueObjectProxy>(name, [this](const std::string& n) { return venue_ ? venue_->findObject(n) : nullptr; });
                return p.get();
            };
            hooks.playerCommand = [this](const std::string& msg, const std::vector<Value>& a) {
                if (!player_) return false;
                auto num = [&](size_t k) { return k < a.size() ? a[k].number() : 0.0f; };
                if (msg == "set_crowd_rating_active") return player_->setCrowdRatingActive(num(0) != 0), true;
                if (msg == "set_crowd_rating") return player_->setCrowdRating(num(0)), true;
                if (msg == "fill_star_power") return player_->setStarPower(1), true;
                if (msg == "empty_star_power") return player_->setStarPower(0), true;
                if (msg == "set_star_power") return player_->setStarPower(num(0)), true;
                if (msg == "set_star_power_deploy_rate") return player_->setDeployRate(num(0)), true;
                if (msg == "set_star_power_phrase_boost") return player_->setPhraseBoost(num(0)), true;
                if (msg == "set_whammystarpowerenabled") return player_->setWhammySpEnabled(num(0) != 0), true;
                if (msg == "set_mercuryswitchenabled") return player_->setMercuryEnabled(num(0) != 0), true;
                return false;
            };
            // player_matcher set_volume -> UnmuteBeatMatchAudio_v40 / FUN_002660c0: the
            // channel volume is recomputed now, with the common attenuation if the
            // active players were 0 or 3 when the volume was set.
            hooks.guitarVolume = [this](float v) {
                for (int k = 0; k < (multi_ ? 2 : 1); ++k) mixer_.setGuitarVolume(v * (guitarCommon_ ? commonAtten_ : 1.0f), k);
            };
            hooks.tutorialStart = [this](bool skipIntro, bool startPaused) { tutorialStart(skipIntro, startPaused); };
            hooks.setTimePaused = [this](bool paused) {
                if (screen_ == Screen::Playing || screen_ == Screen::Paused) mixer_.setPaused(paused);
            };
            hooks.padState = [this](uint32_t& frets, bool& strum) { frets = heldFrets_, strum = strumHeld_; };
            hooks.voicePlay = [this](const std::string& path, float volume) {
                if (!data_ || !data_->exists(path)) {
                    SDL_Log("tutorial: no voice-over %s", path.c_str());
                    return;
                }
                try {
                    auto vgs = std::make_unique<VgsStream>(data_->read(path));
                    std::vector<Mixer::Track> tracks(size_t(vgs->channels()));
                    for (size_t c = 0; c < tracks.size(); ++c) tracks[c].pan = tracks.size() == 2 ? (c == 0 ? -1.0f : 1.0f) : 0.0f;
                    mixer_.playStream(Mixer::kVoice, std::move(vgs), std::move(tracks), 0, 0, false, 0, volume);
                } catch (const std::exception& ex) {
                    SDL_Log("tutorial: voice-over %s: %s", path.c_str(), ex.what());
                }
            };
            hooks.voicePlaying = [this] { return mixer_.streamPlaying(Mixer::kVoice); };
            hooks.voiceStop = [this] { mixer_.stopStream(Mixer::kVoice, 0); };
            hooks.voicePause = [this](bool paused) { mixer_.setStreamPaused(Mixer::kVoice, paused); };
            // The attract mode's player_matcher set_auto_play: the game plays itself.
            hooks.autoPlay = [this](bool on) {
                attractAutoplay_ = on;
                if (player_ && song_) autoplay_ = on ? std::make_unique<Autoplay>(player_->chart()) : nullptr;
            };
            hooks.enhancedSetting = [this](const std::string& key) { return enhancedOn(key); };
            hooks.setEnhancedSetting = [this](const std::string& key, bool on) { setEnhanced(key, Json::boolean(on)); };
            hooks.enhancedValue = [this](const std::string& key) {
                if (key == "upscaler_status") return renderer_.upscalerStatus();  // read-only, for the AI Upscaling help
                if (key == "hdr_status") return hdrStatus();                      // read-only, for the HDR help
                if (key == "graphics_backend_now") return renderer_.backend();    // read-only: what draws (after a fallback)
                if (key == "audio_backend_now")                                   // read-only: what plays
                    return mixer_.outputBackend().empty() ? std::string("local") : mixer_.outputBackend();
                return enhanced(key).str();
            };
            hooks.setEnhancedValue = [this](const std::string& key, const std::string& v) {
                if (key == "restart_now") {  // not a setting: Enhanced's Restart Now
                    restart_ = true, running_ = false;
                    return;
                }
                setEnhanced(key, Json::string(v));
            };
            hooks.userFiles = [this](const std::string& action) { userFiles(action); };
            hooks.userFilesStatus = [this] { return userFilesStatus_; };
            hooks.menuBackdrop = [this](bool on) {
                backdropShown_ = on;
                if (on) loadBackdrop();  // normally done at startup
            };
            hooks.drawMenuBackdrop = [this](float& x, float& y) { return drawMenuBackdrop(x, y); };
            hooks.playerStat = [this](const std::string& stat, int p) { return playerStat(stat, p); };
            hooks.playerState = [this](int p, SelectHost::PlayerState& out) {
                Player* pl = playerAt(p);
                if (!pl || (screen_ != Screen::Playing && screen_ != Screen::Paused)) return false;
                out.score = pl->displayScore();
                out.multiplier = pl->multiplier();
                out.streak = pl->streak();
                out.starPowerActive = pl->starPowerActive();
                out.rating = pl->rockMeter();
                out.energy = pl->starMeter();
                return true;
            };
            hooks.starMeterShown = [this](int p, float level) {
                if (Player* pl = playerAt(p)) pl->setHudStarLevel(level);
            };
            hooks.trackFrame = [this](float frame) {
                if (track_) track_->setExtendFrame(frame);
                if (track2_ && multi_) track2_->setExtendFrame(frame);
            };
            hooks.trackMessage = [this](const std::string& msg, const std::vector<Value>& a) {
                // track_panel messages go to every track (both highways in a face-off).
                for (TrackRenderer* tr : {track_.get(), multi_ ? track2_.get() : nullptr}) {
                    if (!tr) continue;
                    auto num = [&](size_t k) { return k < a.size() ? int(a[k].number()) : -1; };
                    if (msg == "pop_smasher") tr->popSmasher(num(0));
                    else if (msg == "set_smasher_glowing") tr->setSmasherGlowing(num(0), a.size() > 1 && a[1].truthy());
                    else if (msg == "reset") tr->reset();
                    else if (msg == "explode") {
                        if (SDL_getenv("GD01_UILOG")) SDL_Log("ui: track_panel explode");
                        tr->explode();
                    }
                }
            };
            ui_ = std::make_unique<UiSystem>(renderer_, *data_, hooks);
            ui_->setNoTransitions(enhancedOn("no_menu_transitions"));
            applyCheats();
            loadBackdrop();  // Enhanced Settings' backdrop, ready before the menu opens
            bool skipBoot = opt_.skipBoot || SDL_getenv("GD01_SKIP_BOOT");
            if (skipBoot && campaign_) {
                // Development path: straight to the main menu with the saved profiles
                // (a first profile "Rocker" when there are none) and autosave on.
                campaign_->load(careerPath());
                if (campaign_->numProfiles() == 0) campaign_->profile().empty = false, campaign_->profile().name = "Rocker";
                for (int s = 0; s < 8; ++s)
                    if (!campaign_->profile(s).empty) {
                        campaign_->setSlot(s);
                        break;
                    }
                if (const char* slot = SDL_getenv("GD01_SLOT")) campaign_->setSlot(std::atoi(slot));  // e.g. 8: The Glitches
                if (opt_.startSlot >= 0) campaign_->setSlot(opt_.startSlot);  // Restart Now: the profile played
                ui_->interp().var("autosave") = Value::integer(1);
                const char* screen = SDL_getenv("GD01_SCREEN");  // dev aid: open this screen, e.g. credits
                if (!screen && !opt_.startScreen.empty()) screen = opt_.startScreen.c_str();
                ui_->gotoScreen(screen ? screen : "main");
            } else {
                // Enhanced > Skip Intro (W12F-15, #169): no logos; the
                // memory-card boot (bootup_load) still runs, and cut_scene's
                // ghintro.pss is not started (startMovie), so the title
                // (splash) follows at once.
                skipIntro_ = enhancedOn("skip_intro");
                if (skipIntro_) SDL_Log("skip intro: the boot logos skipped");
                ui_->boot(skipIntro_);
            }
        } catch (const std::exception& ex) {
            SDL_Log("Original menus unavailable (%s); using the simple menu", ex.what());
            ui_.reset();
        }
        try {
            track_ = std::make_unique<TrackRenderer>(renderer_, *data_);
        } catch (const std::exception& ex) {
            SDL_Log("Original highway unavailable (%s); using the simple one", ex.what());
            track_.reset();
        }
        SDL_Log("Loaded %u songs from %s", unsigned(songs_.size()), data_->description().c_str());
    } catch (const std::exception& ex) {
        message_ = ex.what();
        screen_ = Screen::NeedData;
    }
}

void App::startSong(size_t index, ControllerMode mode) {
    // Career: the selected venue and the player's character / guitar replace the song's quickplay setup.
    SongInfo info = songs_[index];
    if (!opt_.character.empty()) info.character = opt_.character;
    if (!opt_.venueName.empty()) info.venue = opt_.venueName;
    if (!opt_.guitar.empty()) info.guitar = opt_.guitar;
    if (ui_ && ui_->inGame()) {  // the game config (docs/career.md 2.3)
        if (!careerVenue_.empty()) info.venue = careerVenue_;
        if (!careerCharacter_.empty()) info.character = careerCharacter_;
        if (!careerGuitar_.empty()) info.guitar = careerGuitar_;
    }
    try {
        // Additive songs (GDALL-042): a foreign song's chart and audio come from
        // its own game's reader, transcoded to GH1's formats. A hover preview
        // still being prepared is not wanted any more (and reads those discs).
        previewLoader_.cancel();
        previewWant_.clear();
        auto song = info.foreign() ? std::make_unique<Song>(loadForeignChart(foreignLib_, info))
                                   : std::make_unique<Song>(buildSong(parseMidi(data_->read(info.midiPath))));
        // Additive songs: stream+resample the foreign reader's audio on the audio
        // thread (fast load, stable FPS even for long multi-stem songs) instead of
        // transcoding the whole song to VGS up front; a song with no decodable
        // audio plays silently to the end of its chart rather than failing.
        auto vgs = info.foreign() ? std::make_unique<VgsStream>(openForeignAudioSource(foreignLib_, info, song->endMs))
                                  : std::make_unique<VgsStream>(data_->read(info.audioPath));
        std::vector<Mixer::Track> tracks(vgs->channels());
        for (size_t c = 0; c < tracks.size(); ++c) {
            if (c < info.vols.size()) tracks[c].volume = info.vols[c];
            if (c < info.pans.size()) tracks[c].pan = info.pans[c];
            if (c < info.cores.size()) tracks[c].guitar = info.cores[c] == 1;
        }
        song_ = std::move(song);
        venue_.reset();
        // W12F-10 (#172): what the GPU holds between songs (the last venue freed);
        // the walk gpu_free checks it does not grow from one song to the next.
        if (SDL_getenv("GD01_UILOG"))
            SDL_Log("gpu objects before the venue: %d textures, %d meshes, %.1f MB", renderer_.liveTextures(), renderer_.liveMeshes(),
                    double(renderer_.liveBytes()) / 1048576.0);
        venueEvent_ = 0;
        venueTrigger_ = 0;
        venueMs_ = -1e9f;
        multi_ = ui_ && ui_->inGame() && ui_->multiplayer();
        std::string character2, guitar2;
        if (multi_) ui_->playerSetup(1, character2, guitar2);
        // $cheat_guitar (long_cheats.dta; MyCharSys_v10 passes it as every guitarist's
        // outfit): kGuitarAir (21) plays without a guitar, kGuitarRedOctane (22)
        // the guitar_red_octane controller.
        std::string guitar1 = info.guitar;
        if (int cheat = ui_ ? ui_->interp().var("cheat_guitar").integerValue() : 0; cheat == 21 || cheat == 22) {
            guitar1 = cheat == 21 ? "" : "guitar_red_octane";
            if (!guitar2.empty()) guitar2 = guitar1;
        }
        // $cheat_crowd (crowd.dta finish_loading): monkey (1) or skull (2) heads.
        CrowdRenderer::setCheatCrowd(ui_ ? ui_->interp().var("cheat_crowd").integerValue() : 0);
        if (opt_.venue && !info.venue.empty()) {
            try {
                // FUN_00282870 (final_win): the career's final song (above Easy, as the game over below).
                bool finalSong = ui_ && ui_->interp().send("meta", "get", {Value::symbol("mode")}).str() == "career" &&
                                 difficulty_ > 0 && campaign_ && campaign_->finalSong(difficulty_, info.id);
                venue_ = std::make_unique<VenueRenderer>(
                    renderer_, *data_, info.venue,
                    VenueRenderer::Band{info.character, guitar1, info.animTempo, character2, guitar2, info.band, finalSong});
                venue_->setSong(*song_, song_->charts[size_t(difficulty_)]);
                venue_->setStrongerBokeh(enhancedLevel("bokeh") >= 3);
                venue_->setShakyCamera(!enhancedOn("no_shaky_cam"));
                applyVenueLights(*venue_);
            } catch (const std::exception& ex) {
                SDL_Log("Venue %s unavailable: %s", info.venue.c_str(), ex.what());
            }
        }
        if (SDL_getenv("GD01_UILOG"))
            SDL_Log("gpu objects with the venue: %d textures, %d meshes, %.1f MB", renderer_.liveTextures(), renderer_.liveMeshes(),
                    double(renderer_.liveBytes()) / 1048576.0);
        // Enhanced Settings cheats: no fail, autoplay (as --no-fail / --autoplay).
        const bool noFail = opt_.noFail || enhancedOn("no_fail"), autoplay = opt_.autoplay || enhancedOn("autoplay") || attractAutoplay_;
        if (ui_ && !attractAutoplay_) ui_->setTrackShowing(true);  // only the attract mode hides it
        attractAutoplay_ = false;
        songSpeed_ = gd::core::speed::songSpeed(enhanced("song_speed").str());
        trackFactor_ = float(gd::core::speed::trackSpeedFactor(enhanced("track_speed").str()));
        playRules_ = rules_;
        playRules_.slopMs = gd::core::speed::slopMs(rules_.slopMs, songSpeed_);
        if (!gd::core::speed::isNormalSpeed(songSpeed_) || trackFactor_ != 1.0f)
            SDL_Log("song speed %.0f %%, track speed x%.2f, hit window %.0f ms", songSpeed_ * 100, double(trackFactor_), double(playRules_.slopMs));
        player_ = std::make_unique<Player>(*song_, static_cast<Difficulty>(difficulty_), playRules_, mode, noFail);
        autoplay_ = autoplay ? std::make_unique<Autoplay>(player_->chart()) : nullptr;
        // Face-off: P1 and P2 own their sections' gems; P2's score is scaled by B0 / B1.
        player2_.reset();
        autoplay2_.reset();
        if (track_) track_->setFaceOff(multi_ ? 0 : -1);
        if (track_ && !info.character.empty()) track_->setSurface(*data_, info.character);  // the guitarist's own highway
        if (multi_) {
            int b0 = baseScore(0), b1 = baseScore(1);
            player_->setFaceOff(0, 1);
            player2_ = std::make_unique<Player>(*song_, static_cast<Difficulty>(difficulty_), playRules_, mode2_, true);
            player2_->setFaceOff(1, b1 > 0 ? float(b0) / float(b1) : 1.0f);
            if (autoplay) {
                autoplay_ = std::make_unique<Autoplay>(player_->chart(), 0);
                autoplay2_ = std::make_unique<Autoplay>(player2_->chart(), 1);
            }
            activeCursor_ = 0, activeMask_ = -1;
            if (!track2_) track2_ = std::make_unique<TrackRenderer>(renderer_, *data_);
            track2_->setFaceOff(1);
            if (!character2.empty()) track2_->setSurface(*data_, character2);
            track2_->setExtendFrame(0);
            hitting2_ = false;
        }
        for (Player* p : {player_.get(), player2_.get()})
            if (p) p->setForgivingHopos(enhanced("hopo_mode").str() == "forgiving"), p->setEasyChords(enhancedOn("easy_chords"));
        mixer_.stopMusic(0);
        previewing_ = false;
        endMs_ = -1;
        endWallNs_ = 0;
        hitting_ = false;
        controllerLive_[0] = controllerLive_[1] = false;
        heldBeforeLive_[0] = heldBeforeLive_[1] = 0;
        bool uiGame = ui_ && ui_->inGame();
        mixer_.play(std::move(vgs), std::move(tracks), uiGame ? kIntroMs : kLeadInMs);
        if (!gd::core::speed::isNormalSpeed(songSpeed_)) mixer_.setTempo(songSpeed_);  // Song Speed, pitch kept (GDALL-053)
        setupGuitarCopies();
        playingIndex_ = index;
        screen_ = Screen::Playing;
        message_.clear();
        lastSongMs_ = -1e30f;
        if (uiGame) {
            if (track_) track_->setExtendFrame(0);
            // ArenaPanel: the venue's bank, the song's bank, sfx/ingame (slots 0..2).
            crowd_->setVenue(info.venue);
            synth_->loadGameBanks(crowd_->bankPath(), "sfx/song_default");
            mixer_.setSongSpeed(1);
            ui_->resetGameTasks();
            Interp& in = ui_->interp();
            in.var("arena.game_over") = Value::integer(0);
            in.var("arena.game_won") = Value::integer(0);
            in.var("arena.excitement") = Value::integer(VenueScript::Okay);
            arenaExcitement_ = VenueScript::Okay;
            musicStarted_ = false;
            ui_->gameEvent("arena", "init");
            ui_->sendPanel("game", "intro_start");  // game.dta forwards arena intro_start
        }
    } catch (const std::exception& ex) {
        message_ = std::string("Could not load ") + info.name + ": " + ex.what();
        screen_ = Screen::Menu;
    }
}

void App::tutorialLoad(size_t index) {
    if (index >= songs_.size()) return;
    const SongInfo& info = songs_[index];
    try {
        auto song = std::make_unique<Song>(buildSong(parseMidi(data_->read(info.midiPath))));
        tutorialVgs_ = std::make_unique<VgsStream>(data_->read(info.audioPath));
        tutorialTracks_.assign(size_t(tutorialVgs_->channels()), {});
        for (size_t c = 0; c < tutorialTracks_.size(); ++c) {
            if (c < info.vols.size()) tutorialTracks_[c].volume = info.vols[c];
            if (c < info.pans.size()) tutorialTracks_[c].pan = info.pans[c];
            if (c < info.cores.size()) tutorialTracks_[c].guitar = info.cores[c] == 1;
        }
        mixer_.stop();
        song_ = std::move(song);
        difficulty_ = 0;  // tut_loading: kDifficultyEasy
        if (!tutorial_ || !venue_) {
            tutorial_ = true;
            venue_.reset();
            if (opt_.venue) try {
                    // ArenaPanel in a tutorial loads no guitarist or band; one fixed TUTORIAL shot.
                    venue_ = std::make_unique<VenueRenderer>(renderer_, *data_, "basement", VenueRenderer::Band{"", "", info.animTempo, "", ""});
                    venue_->setTutorial();
                } catch (const std::exception& ex) {
                    SDL_Log("Venue basement unavailable: %s", ex.what());
                }
            synth_->clearSlots();
            synth_->loadSlot(0, "tutorial/tutorial");
            crowd_->turnOff();
            crowd_->setEnabled(false);
        }
        if (venue_) venue_->setSong(*song_, song_->charts[size_t(difficulty_)]);
        venueEvent_ = 0;
        venueTrigger_ = 0;
        venueMs_ = -1e9f;
        songSpeed_ = 1;  // the lessons play at their own speed
        player_ = std::make_unique<Player>(*song_, Difficulty(difficulty_), rules_, uiMode_, opt_.noFail);
        player_->setTutorialMode(true);
        autoplay_ = opt_.autoplay ? std::make_unique<Autoplay>(player_->chart()) : nullptr;
        playingIndex_ = index;
        endMs_ = -1;
        endWallNs_ = 0;
        hitting_ = false;
        controllerLive_[0] = controllerLive_[1] = false;
        heldBeforeLive_[0] = heldBeforeLive_[1] = 0;
        screen_ = Screen::Playing;
        lastSongMs_ = -1e30f;
    } catch (const std::exception& ex) {
        SDL_Log("tutorial: could not load %s: %s", info.id.c_str(), ex.what());
    }
}

// UnmuteBeatMatchAudio per PlayerMatcher (FUN_00257270 -> FUN_00264880):
// one guitar copy per player; in a face-off, beatmatch.dta (audio (unmute
// (multiplayer_scale 0.33) (multiplayer_attenuation 1.5)
// (multiplayer_common_attenuation 1.5))) pans and attenuates them
// (FUN_002662b0 / FUN_002665c0 / FUN_00267d08).
void App::setupGuitarCopies() {
    float scale = 0.33f, atten = 1.5f, common = 1.5f;
    try {
        DataNode bm = parseDtb(data_->read(dtbPath("config/beatmatch.dta")));
        if (const DataNode* audio = bm.find("audio"))
            if (const DataNode* u = audio->find("unmute")) {
                if (const DataNode* n = u->find("multiplayer_scale"); n && n->children.size() > 1) scale = n->floatAt(1);
                if (const DataNode* n = u->find("multiplayer_attenuation"); n && n->children.size() > 1) atten = n->floatAt(1);
                if (const DataNode* n = u->find("multiplayer_common_attenuation"); n && n->children.size() > 1) common = n->floatAt(1);
            }
    } catch (const std::exception& ex) {
        SDL_Log("beatmatch.dta: %s", ex.what());
    }
    auto gain = [](float db) { return std::pow(10.0f, -db / 20.0f); };
    mixer_.setGuitarCopies(multi_ ? 2 : 1, scale, gain(atten));
    commonAtten_ = gain(common);
    guitarCommon_ = false;
    slipTosSeen_ = {};
    if (player_) slipTosSeen_[0] = player_->slipTos();
    if (multi_ && player2_) slipTosSeen_[1] = player2_->slipTos();
}

void App::tutorialStart(bool skipIntro, bool startPaused) {
    if (!tutorialVgs_) return;
    mixer_.stopMusic(0);
    previewing_ = false;
    mixer_.play(std::move(tutorialVgs_), std::move(tutorialTracks_), skipIntro ? 0.0 : kIntroMs);
    setupGuitarCopies();
    if (track_) track_->setExtendFrame(0);
    mixer_.setSongSpeed(1);
    ui_->resetGameTasks();
    Interp& in = ui_->interp();
    in.var("arena.game_over") = Value::integer(0);
    in.var("arena.game_won") = Value::integer(0);
    in.var("arena.excitement") = Value::integer(VenueScript::Okay);
    arenaExcitement_ = VenueScript::Okay;
    musicStarted_ = skipIntro;
    ui_->gameEvent("arena", "init");
    // GamePanel FUN_00105b80: skip_intro sends intro_skip; start_paused pauses the clock.
    ui_->sendPanel("game", skipIntro ? "intro_skip" : "intro_start");
    if (startPaused) mixer_.setPaused(true);
}

// Development aid: GD01_SCREENSHOT=<file.bmp> [GD01_SCREENSHOT_AT=<song ms>]
// saves one frame and quits (works with SDL_VIDEO_DRIVER=offscreen).
// GD01_SCREENSHOT_WALL=<ms>[,<ms>...]: wait that long after start (menus);
// with several times, each shot is saved as <file>_<ms>.bmp and the last one quits.
// Enhanced > HDR's "Now:" line: what the image is doing, and why True HDR
// fell back to Emulated when it did (universal_mechanisms.md 1.2.2).
std::string App::hdrStatus() const {
    const std::string mode = enhanced("hdr").str();
    if (mode == "emulated") return "Emulated: HDR rendering tone mapped to your screen";
    if (mode != "true") return "";
    std::string why;
    if (hdrSurface_ == hdr::Surface::Sdr) {
        if (!hdrReason_.empty()) why = "unavailable: " + hdrReason_;
        else why = "takes effect the next time the game starts";
    } else {
        std::string live = renderer_.hdrStatus();
        if (live.rfind("off:", 0) != 0) return "True HDR: " + live;
        why = live.substr(5);
    }
    return "True HDR " + why + ". Using Emulated.";
}

void App::captureDebugScreenshot() {
    const char* file = SDL_getenv("GD01_SCREENSHOT");
    if (!file) return;
    const char* at = SDL_getenv("GD01_SCREENSHOT_AT");
    if (at && !(screen_ == Screen::Playing && mixer_.songTimeMs() >= std::atof(at))) return;
    static std::vector<double> walls;
    static size_t next = 0;
    static bool parsed = false;
    if (!parsed) {
        parsed = true;
        if (const char* w = SDL_getenv("GD01_SCREENSHOT_WALL"))
            for (const char* p = w; *p;) {
                walls.push_back(std::atof(p));
                const char* comma = std::strchr(p, ',');
                if (!comma) break;
                p = comma + 1;
            }
    }
    if (next < walls.size() && SDL_GetTicks() < uint64_t(walls[next])) return;
    std::string out = file;
    if (walls.size() > 1) {
        out = out.substr(0, out.rfind('.')) + "_" + std::to_string(int(walls[next])) + ".bmp";
    }
    // GD01_SCREENFIT_PROBE=1 (tools/walks.sh screen_fit, W12F-20): where the
    // picture is in the window and where the pointer maps (the mouse and
    // touch both go through Renderer::windowToMenu), for Enhanced > Screen Fit.
    if (SDL_getenv("GD01_SCREENFIT_PROBE")) {
        int winW = 0, winH = 0, pw = 0, ph = 0;
        SDL_GetWindowSize(window_, &winW, &winH);
        SDL_GetWindowSizeInPixels(window_, &pw, &ph);
        const bool stretch = gd::core::render::screenFit() == gd::core::render::ScreenFit::Stretch;
        const float edge = stretch ? 0.0f : (float(winW) - float(winH) * kScreenW / kScreenH) * 0.5f;
        float ax = 0, ay = 0, bx = 0, by = 0;
        renderer_.windowToMenu(edge, 0, ax, ay);
        renderer_.windowToMenu(float(winW) - edge, float(winH), bx, by);
        SDL_Log("screen fit %s: window %dx%d (%dx%d pixels), picture %d,%d %dx%d, pointer (%.1f,%.1f)..(%.1f,%.1f) from x %.0f",
                gd::core::render::screenFitName(gd::core::render::screenFit()), winW, winH, pw, ph, renderer_.viewportX(),
                renderer_.viewportY(), renderer_.viewportWidth(), renderer_.viewportHeight(), double(ax), double(ay), double(bx),
                double(by), double(edge));
    }
    Image img = renderer_.readPixels();
    if (SDL_Surface* shot = SDL_CreateSurfaceFrom(img.width, img.height, SDL_PIXELFORMAT_RGBA32, img.rgba.data(), img.width * 4)) {
        SDL_SaveBMP(shot, out.c_str());
        SDL_DestroySurface(shot);
    }
    if (++next >= walls.size()) running_ = false;
}

void App::updateVenue(float t) {
    VenueFrame f;
    f.ms = t;
    f.ticks = static_cast<float>(song_->tempo.msToTick(t));
    float lastTicks = static_cast<float>(song_->tempo.msToTick(venueMs_));
    while (venueEvent_ < song_->events.size() && song_->events[venueEvent_].ms <= t)
        f.events.push_back(song_->events[venueEvent_++].text);
    while (venueTrigger_ < song_->triggers.size() && song_->triggers[venueTrigger_].ms <= t)
        f.events.push_back(song_->triggers[venueTrigger_++].text);
    // FUN_0010f700: sections are announced one bar (1920 ticks) ahead.
    for (const SongEvent& e : song_->events) {
        float at = static_cast<float>(e.tick - 1920);
        if ((e.text == "verse" || e.text == "chorus" || e.text == "solo") && at > lastTicks && at <= f.ticks)
            f.upcoming.push_back(e.text);
    }
    // FUN_002589b8: upcoming_<event> fires 480 ticks (a beat) early.
    for (const SongEvent& e : song_->events) {
        float at = static_cast<float>(e.tick - 480);
        if (at > lastTicks && at <= f.ticks) f.soon.push_back({e.text, static_cast<float>(e.tick) / 480.0f});
    }
    for (size_t j = 0; j < song_->beats.size(); ++j) {
        const BeatLine& b = song_->beats[j];
        if (!(b.ms > venueMs_ && b.ms <= t)) continue;
        if (b.measure) f.downbeat = true;
        int left = 0;  // beats to the next measure line (0 on one)
        if (!b.measure)
            for (size_t k = j + 1; k < song_->beats.size(); ++k) {
                ++left;
                if (song_->beats[k].measure) break;
            }
        f.beatLines.push_back({left, int(j)});
    }
    venueMs_ = t;
    f.excitement = VenueScript::excitementFor(player_->rockMeter(), player_->warningLevel());
    f.hitting = hitting_;
    f.hitting2 = hitting2_;
    f.measureBeat = song_->tempo.measureBeat(f.ticks);
    f.rating = player_->rockMeter();
    f.score = player_->displayScore();
    if (multi_ && player2_) {
        f.rating2 = player2_->rockMeter();
        f.score2 = player2_->displayScore();
        f.scoreDiff = float(baseScore(0) / 15);  // charbase.dta reset: score_diff = base_max_score 0 / 15
    }
    // FUN_00258b20: when the first gem of a new player section reaches the now
    // line, active_players changes (camera_multiplayer.dta, the hands).
    if (multi_ && player_) {
        const auto& gems = player_->chart().gems;
        while (activeCursor_ < gems.size() && gems[activeCursor_].ms <= t) {
            int mask = gems[activeCursor_++].players;
            if (mask != activeMask_) {
                activeMask_ = mask;
                ui_->interp().var("active_players") = Value::integer(mask);
                venue_->activePlayers(mask);
            }
        }
    }
    f.starMode = player_ && player_->starPowerActive();
    venue_->update(f);
}

void App::updateTouchLanes() {
    for (int p = 0; p < 2; ++p) {
        Input::TouchLanes l;
        TrackRenderer* tr = p == 0 ? track_.get() : multi_ ? track2_.get() : nullptr;
        l.active = tr && screen_ == Screen::Playing && !tutorialMenuUp() && (!ui_ || (ui_->inGame() && ui_->trackShowing()));  // a menu: Enter selects
        // The strike line, and 25 units up the highway (its nearer part, where the gems are readable).
        for (int f = 0; f < 5 && l.active; ++f)
            l.active = tr->laneScreen(f, 0, l.nearX[size_t(f)], l.nearY[size_t(f)]) && tr->laneScreen(f, 25, l.farX[size_t(f)], l.farY[size_t(f)]);
        input_.setTouchLanes(p, l);
    }
}

// Development aid: GD01_KEYS="ms:key,..." presses and releases `key` at `ms`
// after start; "+key" only presses it, "-key" only releases it (held keys);
// "p2key" is player 2's pad; "hoverX_Y" / "clickX_Y" move / click the mouse
// at menu units (1280 x 720); "touchX_Y" taps a finger there, "+touchX_Y" /
// "-touchX_Y" put it down / lift it.
void App::injectDebugKeys(std::vector<InputEvent>& out) {
    struct Key {
        double at;  // ms; song keys may be negative (the intro)
        Action action;
        int edge;  // 0 press + release, 1 press, -1 release
        int player;
        float mx = -1, my = -1;  // "hoverX_Y" / "clickX_Y": the mouse at menu units (edge 2 = hover, 3 = click;
                                 // "touchX_Y": 4 finger down, 5 up, 6 tap)
        char device = 0;         // 'k': "key<Name>" a real key event (SDL key name); 'v': "vpad<n>" the virtual pad's button n
        int code = 0;
    };
    static std::vector<Key> keys, songKeys;  // songKeys: "s<song ms>:<key>", played as a guitar
    static bool parsed = false;
    if (!parsed) {
        parsed = true;
        if (const char* k = SDL_getenv("GD01_KEYS")) {
            std::string all = k;
            size_t start = 0;
            while (start < all.size()) {
                size_t comma = all.find(',', start);
                std::string item = all.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
                size_t colon = item.find(':');
                if (colon != std::string::npos) {
                    std::string name = item.substr(colon + 1);
                    int edge = 0, player = 0;
                    if (!name.empty() && (name[0] == '+' || name[0] == '-')) edge = name[0] == '+' ? 1 : -1, name = name.substr(1);
                    if (name.rfind("p2", 0) == 0) player = 1, name = name.substr(2);  // player 2's pad
                    static const std::map<std::string, Action> kNames = {
                        {"up", Action::Up}, {"down", Action::Down}, {"left", Action::Left}, {"right", Action::Right},
                        {"confirm", Action::Confirm}, {"back", Action::Back}, {"green", Action::Fret0}, {"red", Action::Fret1},
                        {"yellow", Action::Fret2}, {"blue", Action::Fret3}, {"orange", Action::Fret4}, {"strum", Action::Strum},
                        {"start", Action::Start}, {"starpower", Action::StarPower}};
                    if (auto it = kNames.find(name); it != kNames.end() && item[0] == 's')
                        songKeys.push_back({std::atof(item.substr(1, colon - 1).c_str()), it->second, edge, player});
                    else if (it != kNames.end())
                        keys.push_back({std::atof(item.substr(0, colon).c_str()), it->second, edge, player});
                    else if (name == "wheelup" || name == "wheeldown")  // a mouse wheel step
                        keys.push_back({std::atof(item.substr(0, colon).c_str()), Action::Confirm, name == "wheelup" ? 8 : 9, 0});
                    else if (name == "release" || name == "scrollprobe")  // the left button let go; log the list's scroll (W12F-12)
                        keys.push_back({std::atof(item.substr(0, colon).c_str()), Action::Confirm, name[0] == 'r' ? 10 : 11, 0});
                    else if (name.rfind("hover", 0) == 0 || name.rfind("click", 0) == 0) {
                        Key k{std::atof(item.substr(0, colon).c_str()), Action::Confirm, name[0] == 'h' ? 2 : 3, 0};
                        std::sscanf(name.c_str() + 5, "%f_%f", &k.mx, &k.my);
                        keys.push_back(k);
                    } else if (name.rfind("key", 0) == 0 || name.rfind("vpad", 0) == 0) {
                        // "keyReturn", "+keyUp" / "-keyUp": through Input as the keyboard would;
                        // "vpad0": a button of GD01_VIRTUAL_PAD (SDL_GamepadButton numbers).
                        const bool isKey = name[0] == 'k';
                        Key k{std::atof(item.substr(0, colon).c_str()), Action::Confirm, edge, 0};
                        k.device = isKey ? 'k' : 'v';
                        k.code = isKey ? int(SDL_GetKeyFromName(name.substr(3).c_str())) : std::atoi(name.c_str() + 4);
                        keys.push_back(k);
                    } else if (name.rfind("touch", 0) == 0) {  // "touchX_Y" taps, "+touchX_Y" / "-touchX_Y" hold / lift
                        Key k{std::atof(item.substr(0, colon).c_str()), Action::Confirm, edge == 1 ? 4 : edge == -1 ? 5 : 6, 0};
                        std::sscanf(name.c_str() + 5, "%f_%f", &k.mx, &k.my);
                        keys.push_back(k);
                    }
                }
                if (comma == std::string::npos) break;
                start = comma + 1;
            }
        }
    }
    if (screen_ == Screen::Playing && !mixer_.paused()) {
        // Each at its exact song time (the event's timestamp is moved back to it).
        double songNow = mixer_.songTimeMs();
        uint64_t nowNs = SDL_GetTicksNS();
        while (!songKeys.empty() && double(songKeys.front().at) <= songNow) {
            Key key = songKeys.front();
            songKeys.erase(songKeys.begin());
            uint64_t ts = nowNs - uint64_t((songNow - double(key.at)) * 1e6);
            if (key.edge >= 0) out.push_back({key.action, true, ts, ControllerMode::Guitar, key.player});
            if (key.edge <= 0) out.push_back({key.action, false, ts + 1000000, ControllerMode::Guitar, key.player});
        }
    }
    uint64_t now = SDL_GetTicks();
    while (!keys.empty() && keys.front().at <= now) {
        Key key = keys.front();
        keys.erase(keys.begin());
        if (key.edge >= 4 && key.edge <= 6) {  // a synthetic finger at menu units (the inverse of windowToMenu)
            float x0, y0, x1, y1;
            renderer_.windowToMenu(0, 0, x0, y0);
            renderer_.windowToMenu(1, 1, x1, y1);
            int w = 1, h = 1;
            SDL_GetWindowSize(window_, &w, &h);
            SDL_Event ev{};
            ev.type = key.edge == 5 ? SDL_EVENT_FINGER_UP : SDL_EVENT_FINGER_DOWN;
            ev.tfinger.timestamp = SDL_GetTicksNS();
            ev.tfinger.touchID = 1;
            ev.tfinger.fingerID = SDL_FingerID(1 + int(key.mx) * 1000 + int(key.my));
            ev.tfinger.x = (key.mx - x0) / (x1 - x0) / float(w);
            ev.tfinger.y = (key.my - y0) / (y1 - y0) / float(h);
            input_.handle(ev, out);
            if (key.edge == 6) {  // a tap lifts 80 ms later
                Key up = key;
                up.edge = 5, up.at = now + 80;
                keys.insert(std::upper_bound(keys.begin(), keys.end(), up, [](const Key& a, const Key& b) { return a.at < b.at; }), up);
            }
            continue;
        }
        if (key.device) {
            const bool down = key.edge >= 0;
            if (key.device == 'k') {
                SDL_Event ev{};
                ev.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
                ev.key.timestamp = SDL_GetTicksNS();
                ev.key.key = SDL_Keycode(key.code);
                ev.key.down = down;
                if (!typedKey(ev)) input_.handle(ev, out);
            } else if (virtualPad_) {
                SDL_SetJoystickVirtualButton(virtualPad_, key.code, down);
            }
            if (key.edge == 0) {  // a tap: released 60 ms later
                Key up = key;
                up.edge = -1, up.at = now + 60;
                keys.insert(std::upper_bound(keys.begin(), keys.end(), up, [](const Key& a, const Key& b) { return a.at < b.at; }), up);
            }
            continue;
        }
        if (key.edge == 8 || key.edge == 9) {
            if (ui_) ui_->wheel(key.edge == 8 ? -1 : 1);
            continue;
        }
        if (key.edge == 10 || key.edge == 11) {
            float off = 0, most = 0;
            int cur = -1;
            if (key.edge == 10 && ui_) ui_->mouseUp();
            else if (ui_ && ui_->listScroll(off, most, cur)) SDL_Log("list scroll: offset %.1f of %.1f, cursor %d", off, most, cur);
            else SDL_Log("list scroll: none");
            continue;
        }
        if (key.edge >= 2) {
            mouseUsedMs_ = double(SDL_GetTicksNS()) / 1e6;  // as a real mouse motion (cursorEvent)
            if (ui_) ui_->mouse(key.mx, key.my, key.edge == 3);
            continue;
        }
        if (key.edge >= 0) out.push_back({key.action, true, SDL_GetTicksNS(), ControllerMode::Joypad, key.player});
        if (key.edge <= 0) out.push_back({key.action, false, SDL_GetTicksNS(), ControllerMode::Joypad, key.player});
    }
}

bool App::typedKey(const SDL_Event& e) {
    if (e.type == SDL_EVENT_KEY_UP) return typedKeys_.erase(e.key.key) > 0;
    if (e.type != SDL_EVENT_KEY_DOWN || !ui_ || movie_ || screen_ != Screen::Menu) return false;
    if (e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI)) return false;
    // A key bound to a control (the keyboard's frets 1-5, Start ...) keeps it:
    // the green fret always takes the letter (universal_mechanisms.md 1.1.2).
    for (const auto& slots : input_.bindings("keyboard"))
        for (const Input::Source& b : slots)
            if (b.kind == Input::Source::Kind::Key && b.index == int(e.key.key)) return false;
    if (!ui_->typeKey(int(e.key.key))) return false;
    typedKeys_.insert(e.key.key);
    return true;
}

// How far the movie's sound is queued ahead of its clock (the 0.5 s it starts with).
constexpr double kMovieLead = 0.5;

void App::startMovie(const std::string& file) {
    std::string path = "videos/" + file;
    // Enhanced > Skip Intro: the boot's intro movie (cut_scene, the screen
    // before the title) is not played; Bonus Videos and the rest still are.
    if (skipIntro_ && ui_ && ui_->currentScreen() == "cut_scene") {
        SDL_Log("skip intro: movie %s skipped", path.c_str());
        return;
    }
    if (!data_ || !data_->exists(path)) {
        SDL_Log("movie %s: not on the disc", path.c_str());
        return;
    }
    auto m = std::make_unique<Movie>();
    m->path = path;
    Movie* mp = m.get();
    try {
        m->pss = std::make_unique<PssMovie>([this, mp](uint8_t* dst, size_t n) {
            size_t got = data_->readRange(mp->path, mp->pos, dst, n);
            mp->pos += got;
            return got;
        });
        m->pss->prefetchAudio(24000);  // ~0.5 s queued before playing (0x18000 bytes on the PS2)
    } catch (const std::exception& ex) {
        SDL_Log("movie %s: %s", path.c_str(), ex.what());
        return;
    }
    SDL_AudioSpec spec{SDL_AUDIO_S16, PssMovie::kAudioChannels, PssMovie::kAudioRate};
    if (!mixer_.outputBackend().empty()) {
        // The movie's sound through the same backend as the game's (its own
        // output: the picture follows the wall clock, as on local).
        std::string why;
        m->route = AudioRoute::open(mixer_.outputBackend(), spec, nullptr, nullptr, why);
        if (m->route && m->route->start(why)) {
            m->audio = m->route->stream();
            SDL_Log("movie %s: audio through %s", path.c_str(), mixer_.outputBackend().c_str());
        } else {
            m->route.reset();
            SDL_Log("movie %s: audio backend %s failed (%s); using local", path.c_str(), mixer_.outputBackend().c_str(), why.c_str());
        }
    }
    if (!m->audio) {
        m->audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
        if (m->audio) SDL_ResumeAudioStreamDevice(m->audio);
    }
    mixer_.stopMusic(0);  // the movie plays alone
    m->startNs = SDL_GetTicksNS();
    if (SDL_getenv("GD01_UILOG")) SDL_Log("movie %s: starts", path.c_str());
    movie_ = std::move(m);
}

void App::movieFrame() {
    Movie& m = *movie_;
    std::vector<int16_t> pcm;
    double elapsed = double(SDL_GetTicksNS() - m.startNs) / 1e9;
    // The sound kept kMovieLead ahead of the clock: demuxed ahead of the
    // pictures, which the file puts before their sound (PssMovie::demuxAudioUntil). GD01-323 (#79).
    m.pss->demuxAudioUntil(uint64_t((elapsed + kMovieLead) * PssMovie::kAudioRate));
    if (m.pss->takeAudio(pcm) && m.audio) SDL_PutAudioStreamData(m.audio, pcm.data(), int(pcm.size() * sizeof(int16_t)));
    uint64_t target = uint64_t(elapsed * PssMovie::kFrameRate);
    bool changed = false;
    try {
        while (m.next <= target) {
            const Mpeg2Frame* f = m.pss->nextFrame();
            if (!f) {
                endMovie();
                return;
            }
            ++m.next;
            if (m.next <= target) continue;  // late: skip the conversion
            m.frame.width = f->width, m.frame.height = f->height;
            m.frame.rgba.resize(size_t(f->width) * size_t(f->height) * 4);
            mpeg2ToRgba(*f, m.frame.rgba.data(), size_t(f->width) * 4, !f->progressive);
            changed = true;
        }
    } catch (const std::exception& ex) {
        SDL_Log("movie %s: %s", m.path.c_str(), ex.what());
        endMovie();
        return;
    }
    if (m.frame.width == 0) return;
    if (!m.texture) m.texture = renderer_.createTexture(m.frame);
    else if (changed) renderer_.updateTexture(m.texture, m.frame);
    // The PS2 picture is 4:3: pillarboxed in the window.
    float h = kScreenH, w = h * 4.0f / 3.0f;
    renderer_.image(m.texture, (kScreenW - w) * 0.5f, 0, w, h, {255, 255, 255, 255}, Blend::Opaque);
}

// Enhanced Settings "FPS Counter": the frame rate in green, bottom left.
void App::drawFpsCounter() {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%d FPS", int(std::lround(fps_)));
    if (ui_) {
        ui_->drawText("impactor.font", buf, 25, 697, 24, {0, 0, 0, 0.6f}, 0x41);  // shadow
        ui_->drawText("impactor.font", buf, 23, 695, 24, {0.2f, 1, 0.3f, 1}, 0x41);
    } else {
        renderer_.text(23, 672, 1.5f, {50, 255, 80, 255}, buf);
    }
}

// Enhanced Settings only: the graphics and audio backends this run uses (after
// any fallback to local), bottom right, one per line, right of the help bar
// (universal-menus.md, Graphics / Audio backend). [I] Port (#76): above the
// FPS counter it ran over the help bar's SELECT pill; there it read as part
// of the help bar.
void App::drawBackendLabel() {
    if (!ui_ || movie_ || screen_ != Screen::Menu || ui_->currentScreen() != "enhanced_settings") return;
    auto label = [](const std::string& id) -> std::string {
        static const std::map<std::string, std::string> k = {{"sdl3", "SDL3"},          {"vulkan", "Vulkan"}, {"opengl3", "OpenGL3"},
                                                             {"miniaudio", "miniaudio"}, {"openal", "OpenAL"}, {"faudio", "FAudio"}};
        auto it = k.find(id);
        return it == k.end() ? std::string("local") : it->second;
    };
    // The chosen one that could not start is named after it (rule 2's fallback, shown).
    auto shown = [&](const std::string& running, const std::string& chosen) {
        return label(running) + (chosen != running && label(chosen) != "local" ? " (" + label(chosen) + " could not start)" : "");
    };
    const std::string audio = mixer_.outputBackend().empty() ? "local" : mixer_.outputBackend();
    const std::array<std::string, 2> lines = {"Graphics: " + shown(renderer_.backend(), startupGraphicsBackend()),
                                              "Audio: " + shown(audio, startupAudioBackend())};
    // Right-aligned at the FPS counter's margin; smaller when a long line
    // (a backend that could not start) would reach the help bar.
    const float right = kScreenW - 23, room = right - std::max(ui_->helpBarRight() + 32, kScreenW * 0.5f);
    float size = 20;
    for (const std::string& l : lines)
        if (const float w = ui_->textWidth("impactor.font", l, size); w > room) size = std::max(12.0f, size * room / w);
    for (size_t k = 0; k < lines.size(); ++k) {
        const float y = 697 - float(lines.size() - 1 - k) * (size + 4);  // bottoms; the last on the FPS counter's line
        ui_->drawText("impactor.font", lines[k], right + 2, y + 2, size, {0, 0, 0, 0.6f}, 0x44);  // shadow
        ui_->drawText("impactor.font", lines[k], right, y, size, {1, 1, 1, 0.9f}, 0x44);
    }
}

// The version on the main title screen, top right: the FPS counter's font and
// size, in white.
void App::drawVersion() {
    if (!ui_ || movie_ || screen_ != Screen::Menu || ui_->currentScreen() != "main") return;
    const std::string v = std::string("v") + GD01_VERSION;
    ui_->drawText("impactor.font", v, kScreenW - 23 + 2, 17 + 2, 24, {0, 0, 0, 0.6f}, 0x14);  // shadow
    ui_->drawText("impactor.font", v, kScreenW - 23, 17, 24, {1, 1, 1, 1}, 0x14);
}

void App::endMovie() {
    if (!movie_) return;
    if (SDL_getenv("GD01_UILOG")) SDL_Log("movie %s: ends", movie_->path.c_str());
    if (movie_->route) movie_->route.reset();  // stops its output, destroys `audio`
    else if (movie_->audio) SDL_DestroyAudioStream(movie_->audio);
    movie_.reset();
    uiTicks_ = SDL_GetTicksNS();  // the UI clock was frozen
}

// song_preview: loop the song's (preview start end) window with the
// song's mix, fading over 1 s (config/synth.dta song_select fade_rate 1.0).
void App::songPreview(const std::string& id) {
    auto it = std::find_if(songs_.begin(), songs_.end(), [&](const SongInfo& s) { return s.id == id; });
    previewWant_.clear();
    if (id.empty() || it == songs_.end()) {
        previewLoader_.drop();
        previewing_ = false;
        mixer_.stopMusic(1000);
        return;
    }
    try {
        if (it->foreign()) {
            // GH1's mixer only plays VGS, so the foreign song's preview window
            // is transcoded to VGS: on a worker thread (W12F-11, #173 / #189;
            // it stalled the list at every row), at most kMaxPreviewMs of it.
            // The last few are cached; the window becomes the whole stream, so
            // it loops from 0.
            for (const auto& [cid, p] : previewCache_)
                if (cid == id) {
                    previewLoader_.drop();
                    playForeignPreview(*it, p);
                    return;
                }
            constexpr float kMaxPreviewMs = 30000;
            previewWant_ = id;
            previewing_ = true;  // the menu music stays off while it is prepared
            mixer_.stopMusic(1000);
            const SongInfo info = *it;
            const ForeignLibrary* lib = &foreignLib_;
            previewLoader_.request(id, [lib, info](const std::atomic<bool>& cancel) {
                PreviewVgs p;
                p.vgs = loadForeignVgsWindow(*lib, info, info.previewStartMs, info.previewEndMs, kMaxPreviewMs, &p.lengthMs, &cancel);
                return p;
            });
            previewAskNs_ = SDL_GetTicksNS(), previewLongestFrameMs_ = 0;
            if (SDL_getenv("GD01_PREVIEWLOG")) SDL_Log("preview %s: asked for (worker)", id.c_str());
            return;
        }
        previewLoader_.drop();
        auto vgs = std::make_unique<VgsStream>(data_->read(it->audioPath));
        std::vector<Mixer::Track> tracks(vgs->channels());
        for (size_t c = 0; c < tracks.size(); ++c) {
            if (c < it->vols.size()) tracks[c].volume = it->vols[c];
            if (c < it->pans.size()) tracks[c].pan = it->pans[c];
        }
        mixer_.playMusic(std::move(vgs), std::move(tracks), it->previewStartMs, it->previewEndMs, true, 1000, 1.0f);
        previewing_ = true;
    } catch (const std::exception& ex) {
        SDL_Log("preview %s: %s", id.c_str(), ex.what());
    }
}

void App::playForeignPreview(const SongInfo& info, const PreviewVgs& p) {
    if (p.vgs.empty()) return;
    try {
        auto vgs = std::make_unique<VgsStream>(p.vgs);
        std::vector<Mixer::Track> tracks(vgs->channels());
        for (size_t c = 0; c < tracks.size(); ++c) {
            if (c < info.vols.size()) tracks[c].volume = info.vols[c];
            if (c < info.pans.size()) tracks[c].pan = info.pans[c];
        }
        mixer_.playMusic(std::move(vgs), std::move(tracks), 0, p.lengthMs, true, 1000, 1.0f);
        previewing_ = true;
        if (SDL_getenv("GD01_PREVIEWLOG"))
            SDL_Log("preview %s: plays (%.0f ms loop), %.0f ms after the ask, longest UI frame meanwhile %.0f ms", info.id.c_str(),
                    double(p.lengthMs), previewAskNs_ ? double(SDL_GetTicksNS() - previewAskNs_) / 1e6 : 0.0, previewLongestFrameMs_);
        previewAskNs_ = 0;
    } catch (const std::exception& ex) {
        SDL_Log("preview %s: %s", info.id.c_str(), ex.what());
    }
}

// Once a frame: a foreign preview the worker finished goes into the cache and
// plays if it is still the one wanted (the cursor may have moved on).
void App::pollPreview() {
    const uint64_t now = SDL_GetTicksNS();
    if (previewAskNs_ && previewPollNs_ > previewAskNs_)
        previewLongestFrameMs_ = std::max(previewLongestFrameMs_, double(now - previewPollNs_) / 1e6);
    previewPollNs_ = now;
    std::string id;
    PreviewVgs p;
    if (!previewLoader_.poll(id, p)) return;
    if (p.vgs.empty()) {
        if (id == previewWant_) previewWant_.clear();
        return;
    }
    constexpr size_t kCached = 4;
    std::erase_if(previewCache_, [&](const auto& c) { return c.first == id; });
    previewCache_.emplace_back(id, std::move(p));
    if (previewCache_.size() > kCached) previewCache_.erase(previewCache_.begin());
    if (id != previewWant_ || !previewing_ || screen_ != Screen::Menu) return;
    previewWant_.clear();
    auto it = std::find_if(songs_.begin(), songs_.end(), [&](const SongInfo& s) { return s.id == id; });
    if (it != songs_.end()) playForeignPreview(*it, previewCache_.back().second);
}

// Metamusic (FUN_0020dcd8 / FUN_0020e588): when the meta panel loads it
// picks one of config/synth.dta (metamusic (volume 0.6) (music meta_loop1a
// ... meta_loop1g)) at random and plays it looping; meta_music_stop /
// meta_music_start (and the meta panel's Exit) stop and restart that loop.
void App::pollMenuMusic() {
    // play_movie is blocking on the PS2 (FUN_0024edf8): nothing of the meta
    // panel runs until the movie ends, so its loop starts only after it. The
    // movie is asked for from the UI update of the same frame (startMovie
    // stopped the music), so without this the loop came back at once and
    // played over the intro movie (W12F-14, #182).
    if (movie_) return;
    // MetaPanel_v10 / FUN_0014ca70: while the menu music plays, the meta_people
    // sequence every U(10, 20) s.
    if (menuMusicOn_ && screen_ == Screen::Menu && synth_) {
        uint64_t now = SDL_GetTicksNS();
        if (nextPeopleNs_ == 0) nextPeopleNs_ = now + uint64_t(std::uniform_real_distribution<float>(10, 20)(musicRng_) * 1e9f);
        if (now >= nextPeopleNs_) {
            synth_->playSequence("meta_people");
            nextPeopleNs_ = now + uint64_t(std::uniform_real_distribution<float>(10, 20)(musicRng_) * 1e9f);
        }
    }
    if (!menuMusicOn_ || previewing_ || screen_ != Screen::Menu || mixer_.musicPlaying()) return;
    static const char* const kLoops[] = {"meta_loop1a", "meta_loop1b", "meta_loop1c", "meta_loop1d", "meta_loop1e", "meta_loop1g"};
    if (menuLoop_.empty()) menuLoop_ = kLoops[std::uniform_int_distribution<int>(0, 5)(musicRng_)];
    std::string path = "sfx/streams/" + menuLoop_ + ".vgs";
    try {
        auto vgs = std::make_unique<VgsStream>(data_->read(path));
        std::vector<Mixer::Track> tracks(vgs->channels());
        for (size_t c = 0; c < tracks.size(); ++c) tracks[c].pan = tracks.size() == 2 ? (c == 0 ? -1.0f : 1.0f) : 0.0f;
        mixer_.playMusic(std::move(vgs), std::move(tracks), 0, 0, true, 1000, 0.6f);
        if (SDL_getenv("GD01_UILOG")) SDL_Log("menu music: %s starts", menuLoop_.c_str());  // the walk intro_music's check
    } catch (const std::exception& ex) {
        SDL_Log("menu music %s: %s", path.c_str(), ex.what());
        menuMusicOn_ = false;
    }
}

// Leaving a song: back to the song list of the original menus.
// The song's timeline as arena script events (arena_game.dta): extend_track
// at -2000 ms (game.dta track_extend_ms), beat / downbeat, music_start when
// the beat tracker reaches measure 2 (BeatMatch_v1), and the excitement
// level with its transition messages.
void App::arenaEvents(float t, float lastT) {
    if (lastT < kTrackExtendMs && kTrackExtendMs <= t) ui_->gameEvent("arena", "extend_track");
    for (const BeatLine& b : song_->beats) {
        if (b.ms <= lastT) continue;
        if (b.ms > t) break;
        ui_->gameEvent("arena", "beat");
        if (b.measure) ui_->gameEvent("arena", "downbeat");
    }
    if (!musicStarted_ && t > 0 && song_->tempo.tickToMeasure(song_->tempo.msToTick(t)) >= 2) {
        musicStarted_ = true;
        ui_->gameEvent("arena", "music_start");
    }
    if (t < 0 || endMs_ >= 0) return;
    int level = VenueScript::excitementFor(player_->rockMeter(), player_->warningLevel());
    if (level == arenaExcitement_) return;
    int old = arenaExcitement_;
    arenaExcitement_ = level;
    ui_->interp().var("arena.excitement") = Value::integer(level);
    ui_->gameEvent("arena", "excitement");
    const char* transition = nullptr;
    switch (level) {
    case VenueScript::Boot: transition = "excitement_boot"; break;
    case VenueScript::Bad: transition = level > old ? "excitement_bad_rising" : "excitement_bad_falling"; break;
    // venue.dta: Okay is "rising" only from Bad (Boot -> Okay plays the falling reaction).
    case VenueScript::Okay: transition = old == VenueScript::Bad ? "excitement_okay_rising" : "excitement_okay_falling"; break;
    case VenueScript::Great: transition = level > old ? "excitement_great" : nullptr; break;
    default: break;
    }
    if (transition) ui_->gameEvent("arena", transition);
}

// The player's beat-match and star power events as the scripts' handlers
// (config/beatmatch.dta player_matcher_handlers, config/player.dta star_power_handlers).
void App::playerEvent(const PlayerEvent& ev, int player) {
    using K = PlayerEvent::Kind;
    const Value p0 = Value::integer(player);
    switch (ev.kind) {
    case K::Hit: {
        const Gem& g = playerAt(player)->chart().gems[size_t(ev.gem)];
        ui_->gameEvent("player_matcher_handlers", "hit",
                       {Value::integer(std::countr_zero(unsigned(g.frets))), Value::integer(g.phrase >= 0), Value::integer(g.hopo),
                        Value::integer(0), p0});
        break;
    }
    case K::Miss: ui_->gameEvent("player_matcher_handlers", "miss", {p0}); break;
    case K::Pass: ui_->gameEvent("player_matcher_handlers", "pass", {}); break;
    case K::Hopo: ui_->gameEvent("player_matcher_handlers", "hopo", {}); break;
    case K::SwingAtHopo: ui_->gameEvent("player_matcher_handlers", "swingAtHopo", {}); break;
    case K::HeldNoteReleased: ui_->gameEvent("player_handlers", "held_note_released", {Value::real(ev.value)}); break;
    case K::WhammyStart: ui_->gameEvent("player_handlers", "whammy_start", {}); break;
    case K::WhammyEnd: ui_->gameEvent("player_handlers", "whammy_end", {}); break;
    case K::StarGemHit: ui_->gameEvent("star_power_handlers", "star_gem_hit", {}); break;
    case K::PhraseCaptured: ui_->gameEvent("star_power_handlers", "phrase_captured", {p0}); break;
    case K::PhraseMissed: ui_->gameEvent("star_power_handlers", "phrase_miss", {Value::integer(ev.gem)}); break;
    case K::StarPowerStart:
        if (SDL_getenv("GD01_UILOG")) SDL_Log("star power start at %.0f ms", songMs_);
        ui_->gameEvent("star_power_handlers", "start_using", {p0});
        break;
    case K::StarPowerEnd: ui_->gameEvent("star_power_handlers", "stop_using", {p0}); break;
    default: break;
    }
}

// The song's base max score B (MultiplayerAnalyzer @0x131bd0): per gem
// (50 + tail 25 * ticks / 480, truncated, only for sustains >= 161 ticks) * frets.
int App::baseScore(int player) const {
    if (!player_) return 0;
    int base = 0;
    for (const Gem& g : player_->chart().gems) {
        if (player >= 0 && !g.ownedBy(player)) continue;
        int tail = !g.noSustain && g.durationTicks >= 161 ? 25 * g.durationTicks / 480 : 0;
        base += (50 + tail) * g.fretCount();
    }
    return base;
}

// player0::player stats for the result screens (Player_v1).
int App::playerStat(const std::string& stat, int p) const {
    Player* pl = playerAt(p);
    if (!pl) return 0;
    const Player* player = pl;  // P2 in a face-off: owned gems, handicapped score
    int total = player->ownedCount();
    if (stat == "score") return player->displayScore();
    if (stat == "longest_streak") return player->longestStreak();
    // Player_v1: (int)(min(1, now / end) * 100), end = the EVENTS "end" time.
    if (stat == "percent_complete")
        return song_ && song_->endMs > 0 ? int(std::min(1.0f, std::max(0.0f, songMs_) / song_->endMs) * 100) : 0;
    if (stat == "percent_hit") return total ? int(float(player->notesHit()) / float(total) * 100) : 0;
    if (stat == "star_power_ready") return player->starPowerReady();
    if (stat == "in_star_mode") return player->starPowerActive();
    if (stat == "num_stars") {
        // FUN_0010b5e0: 5 stars at score >= 3.0 B, 4 at >= 2.0 B, else 3
        // (config/scoring.dta star_ratings). B = the song's base max score
        // (MultiplayerAnalyzer @0x131bd0): per gem (50 + tail 25 * ticks / 480,
        // truncated, only for sustains of >= 161 ticks) * frets.
        int base = baseScore(multi_ ? p : -1);
        if (base <= 0) return 3;
        int s = player->displayScore();
        return s >= 3 * base ? 5 : s >= 2 * base ? 4 : 3;
    }
    return 0;
}

void App::backToMenu() {
    screen_ = Screen::Menu;
    if (ui_) ui_->gotoScreen("qp_selsong");
}

// Menu input as PS2 pad buttons (docs/ui_system.md 4): a guitar selects with
// the green fret (R2) and backs with the red fret (Circle); a joypad uses
// Cross and Triangle.
void App::uiButton(const InputEvent& e) {
    bool guitar = e.mode == ControllerMode::Guitar;
    // The main menu's GAMEPADS help item: the yellow fret opens the Gamepads screen (as in every game).
    if (e.action == Action::Fret2 && e.down && ui_->currentScreen() == "main") return ui_->gotoScreen("gamepads");
    // The yellow fret on the Quick Play song screen opens the "Custom songs"
    // overlay (additive songs, §7).
    if (e.action == Action::Fret2 && e.down && ui_->currentScreen() == "qp_selsong") return ui_->gotoScreen("custom_songs");
    if (e.player == 1) mode2_ = e.mode;
    else uiMode_ = e.mode;
    int b = -1;
    switch (e.action) {
    case Action::Up: b = UiSystem::Up; break;
    case Action::Down: b = UiSystem::Down; break;
    case Action::Left: b = UiSystem::Left; break;
    case Action::Right: b = UiSystem::Right; break;
    case Action::Confirm: b = guitar ? UiSystem::R2 : UiSystem::Cross; break;
    case Action::Fret0: b = UiSystem::R2; guitar = true; break;
    case Action::Back: b = guitar ? UiSystem::Circle : UiSystem::Triangle; break;
    case Action::Fret1: b = UiSystem::Circle; guitar = true; break;
    case Action::Start: b = UiSystem::Start; break;
    default: break;
    }
    if (b < 0) return;
    ui_->setStartKey(e.startKey);
    if (e.down) ui_->buttonDown(b, guitar, e.player);
    else ui_->buttonUp(b, e.player);
    ui_->setStartKey(false);
}

void App::setEnhanced(const std::string& key, Json value) {
    if (auto x = enhancedExclusive().find(key); x != enhancedExclusive().end() && value.truthy()) enhanced_.set(x->second, Json::boolean(false));
    enhanced_.set(key, std::move(value));
    saveEnhanced();
    applyEnhanced();  // every setting takes effect at once
    if (key.rfind("cheat_", 0) == 0) applyCheats(key);
}

// The original cheats (config/long_cheats.dta) from Enhanced Settings: the
// same script variables the button codes on the main menu set. Applied for
// the cheat changed (`only`), or all of them at start and on Load User
// Settings, so a cheat entered with its button code stays as it is.
void App::applyCheats(const std::string& only) {
    auto is = [&](const char* k) { return only.empty() || only == k; };
    if (ui_) {
        Interp& in = ui_->interp();
        // $cheat_guitar: every guitarist's guitar becomes outfit kGuitarAir (21: none) or kGuitarRedOctane (22).
        if (is("cheat_air_guitar") || is("cheat_gh_guitar"))
            in.var("cheat_guitar") = Value::integer(enhancedOn("cheat_air_guitar") ? 21 : enhancedOn("cheat_gh_guitar") ? 22 : 0);
        if (is("cheat_full_meter")) in.var("cheat_meter") = Value::integer(enhancedOn("cheat_full_meter") ? 1 : 0);
        if (is("cheat_monkey_crowd") || is("cheat_skull_crowd"))
            in.var("cheat_crowd") = Value::integer(enhancedOn("cheat_monkey_crowd") ? 1 : enhancedOn("cheat_skull_crowd") ? 2 : 0);
        if (is("cheat_no_venue")) ui_->setArenaShowing(!enhancedOn("cheat_no_venue"));
    }
    // campaign set_all_access; never saved (the career save has no such field).
    if (campaign_ && is("cheat_unlock_all")) campaign_->allAccess = enhancedOn("cheat_unlock_all");
}

// The band shot (universal_mechanisms.md 1.2.2): from the audience's side
// (the stage faces -Y) in big_club, a medium venue, the lead vocalist in
// focus in the frame's upper right, clear of the settings boxes, with the
// guitarist and the drummer behind him in view.
int App::enhancedLevel(const std::string& key) const {
    auto l = enhancedLevels().find(key);
    if (l == enhancedLevels().end()) return 0;
    auto it = std::find(l->second.begin(), l->second.end(), enhanced(key).str());
    return it == l->second.end() ? 0 : int(it - l->second.begin());
}

namespace {
// Bokeh Effect none / light / medium (the original's) / strong / stronger: the depth-of-field taps' size.
constexpr float kBokehBlur[5] = {0, 2.0f, 3.0f, 4.0f, 4.8f};
}  // namespace

// Enhanced Settings' backdrop, once (startup): a VenueRenderer needs the GL
// context, so it cannot load on another thread; loading it before the menus
// lets the screen open on the next frame instead of ~0.2 s later.
void App::loadBackdrop() {
    if (backdropTried_ || !data_) return;
    backdropTried_ = true;
    const uint64_t t0 = SDL_GetTicksNS();
    try {
        backdrop_ = std::make_unique<VenueRenderer>(renderer_, *data_, "big_club",  // a medium venue (1.2.2)
                                                    VenueRenderer::Band{"metal", "gibson_sg", 1, "", ""});
        // About a second at 120 BPM poses everyone, then nothing moves again.
        VenueFrame f;
        applyVenueLights(*backdrop_);
        for (int i = 0; i <= 30; ++i) f.ms = float(i) * 33, f.ticks = f.ms * 480 / 500, backdrop_->update(f);
        // The stand rises from bone_pos_mic; the microphone itself is at the singer's mouth.
        std::array<float, 3> head;
        if (!backdrop_->singerMicPos(backdropMic_) || !backdrop_->singerBonePos("bone_head.mesh", head)) backdrop_.reset();
        else  // the stand leans toward the singer: its microphone is a third of the way to him, at mouth height
            backdropMic_ = {backdropMic_[0] + (head[0] - backdropMic_[0]) * 0.35f,
                            backdropMic_[1] + (head[1] - backdropMic_[1]) * 0.35f, head[2] + 3};
    } catch (const std::exception& ex) {
        SDL_Log("enhanced settings backdrop: %s", ex.what());
        backdrop_.reset();
    }
    if (SDL_getenv("GD01_UILOG")) SDL_Log("ui: menu backdrop loaded in %.1f ms", double(SDL_GetTicksNS() - t0) / 1e6);
}

bool App::drawMenuBackdrop(float& focusX, float& focusY) {
    if (!backdrop_ || !backdropShown_) return false;
    const auto& m = backdropMic_;
    // Wide enough to show the band's lights and shadows around the singer.
    // GD01_BACKDROP_CAM="dx dy dz tx ty tz" (development aid): the eye and target offsets from the microphone.
    std::array<float, 6> k{22, -215, 32, -38, 32, -6};
    if (const char* c = SDL_getenv("GD01_BACKDROP_CAM")) std::sscanf(c, "%f %f %f %f %f %f", &k[0], &k[1], &k[2], &k[3], &k[4], &k[5]);
    const std::array<float, 3> eye{m[0] + k[0], m[1] + k[1], m[2] + k[2]}, target{m[0] + k[3], m[1] + k[4], m[2] + k[5]};
    std::array<float, 3> f{target[0] - eye[0], target[1] - eye[1], target[2] - eye[2]};
    float fl = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    for (float& v : f) v /= fl;
    std::array<float, 3> r{f[1], -f[0], 0};
    float rl = std::hypot(r[0], r[1]);
    r[0] /= rl, r[1] /= rl;
    std::array<float, 3> u{r[1] * f[2], -r[0] * f[2], r[0] * f[1] - r[1] * f[0]};
    Xfm cam;
    cam.rot = {r[0], r[1], r[2], f[0], f[1], f[2], u[0], u[1], u[2]};
    cam.pos = eye;
    constexpr float kFocusX = 0.75f, kFocusY = 0.3f;  // of the 16:9 frame, from the top left
    float aspect = renderer_.beginWide(16.0f / 9.0f);
    Mat4 vp = Mat4::perspective(0.7f, aspect, 5.0f, 5000.0f) * Mat4::lookAt(eye, target);
    // Shift in clip space so the target lands at the focus point.
    Mat4 shift;
    shift.at(0, 3) = (kFocusX * 2 - 1), shift.at(1, 3) = (1 - kFocusY * 2);
    vp = shift * vp;
    backdrop_->setAspect(aspect);
    backdrop_->setStillView(vp, cam);
    // The same Enhanced Settings effects as in a song, so every change shows here.
    const bool post = renderer_.beginScene();
    renderer_.clearDepth();
    backdrop_->draw();
    if (enhancedLevel("bokeh") > 0) {
        // As the shots' focus (VenueCamera::setFocusScale): 2x the subject distance, 1.3x when strong or stronger.
        bool stronger = enhancedLevel("bokeh") >= 3;
        const float k = stronger ? 1.3f : 2.0f;
        const std::array<float, 3> p{eye[0] + (m[0] - eye[0]) * k, eye[1] + (m[1] - eye[1]) * k, eye[2] + (m[2] - eye[2]) * k};
        const auto& c = vp.m;
        float cz = c[2] * p[0] + c[6] * p[1] + c[10] * p[2] + c[14], cw = c[3] * p[0] + c[7] * p[1] + c[11] * p[2] + c[15];
        float depth = cw > 1e-4f ? std::clamp(cz / cw * 0.5f + 0.5f, 0.0f, 1.0f) : 0;
        renderer_.depthBlur(depth, kBokehBlur[enhancedLevel("bokeh")] * renderer_.viewportHeight() / 448.0f);
    }
    if (post) {
        PostFrame pf;
        pf.viewProj = vp.m;
        pf.hasCamera = true;
        pf.timeSec = float(SDL_GetTicksNS() / 1000000) / 1000.0f;
        postFrameExtras(pf, false);
        renderer_.endScene(pf);
    }
    renderer_.endWide();
    renderer_.clearDepth();
    focusX = kFocusX * kScreenW, focusY = kFocusY * kScreenH;
    return true;
}

// The venue's part of the post-processing frame: Blur on Star Power's fade
// (in over 0.25 s while any player's Star Power is on, out over 0.5 s after it ends; GD01_STARBLUR=1 forces it, a development aid).
void App::postFrameExtras(PostFrame& pf, bool song) {
    const float now = pf.timeSec, dt = starBlurTime_ >= 0 ? std::clamp(now - starBlurTime_, 0.0f, 0.1f) : 0.0f;
    starBlurTime_ = now;
    bool on = false;
    if (song && renderer_.post().starBlur)
        for (int p = 0; p < 2; ++p)
            if (Player* pl = playerAt(p); pl && pl->starPowerActive()) on = true;
    if (const char* force = SDL_getenv("GD01_STARBLUR"); force && *force == '1') on = true, starBlurFade_ = 1;
    starBlurFade_ = on ? std::min(1.0f, starBlurFade_ + dt / 0.25f) : std::max(0.0f, starBlurFade_ - dt / 0.5f);
    pf.starBlur = starBlurFade_;
}

void App::saveEnhanced() {
    enhanced_.set("settings_version", Json::number(kEnhancedVersion));  // GDALL-050: no second migration
    std::ofstream out(enhancedPath());
    out << enhanced_.dump(2) << "\n";
    if (!out) SDL_Log("enhanced settings: could not save %s", enhancedPath().c_str());
}

namespace {
constexpr const char* kSettingsFile = "GD01-user-settings.json";
constexpr const char* kProgressFile = "GD01-user-progress.json";

struct DialogRequest {
    std::mutex* mutex;
    std::vector<std::pair<std::string, std::string>>* results;
    std::string action;
};

// SDL_DialogFileCallback: may run on another thread; queues the answer.
void SDLCALL dialogDone(void* user, const char* const* files, int) {
    std::unique_ptr<DialogRequest> req(static_cast<DialogRequest*>(user));
    std::lock_guard<std::mutex> lock(*req->mutex);
    req->results->push_back({req->action, files && files[0] ? files[0] : ""});
}
}  // namespace

void App::userFiles(const std::string& action) {
    userFilesStatus_.clear();
    if (action.rfind("mode_", 0) == 0) {  // Enhanced > MODES: a preset, once; every option stays editable
        auto preset = enhancedPreset(action.substr(5));
        for (auto& [key, value] : preset) enhanced_.set(key, value);
        saveEnhanced();
        applyEnhanced();
        userFilesStatus_ = preset.empty() ? "" : "Mode applied";
        return;
    }
    // Development aid: GD01_DIALOG=<path> answers the dialog at once (headless tests).
    if (const char* forced = SDL_getenv("GD01_DIALOG")) {
        std::lock_guard<std::mutex> lock(dialogMutex_);
        dialogResults_.push_back({action, forced});
        return;
    }
    auto* req = new DialogRequest{&dialogMutex_, &dialogResults_, action};
    if (action == "export" || action == "export_controllers") {
        SDL_ShowOpenFolderDialog(dialogDone, req, window_, nullptr, false);
    } else if (action == "locate_iso") {
        // The first screen: pick the disc image instead of dropping it on the window.
        // .chd too (GDUL-030); "All files" as well: Android has no MIME type for .chd,
        // so its file dialog would hide them behind the .iso filter alone.
        static const SDL_DialogFileFilter kIso[] = {{"Guitar Hero (PS2) disc image (.iso, .chd)", "iso;ISO;chd;CHD"}, {"All files", "*"}};
        SDL_ShowOpenFileDialog(dialogDone, req, window_, kIso, 2, nullptr, false);
    } else {
        static const SDL_DialogFileFilter kJson[] = {{"GD01 settings", "json"}};
        SDL_ShowOpenFileDialog(dialogDone, req, window_, kJson, 1, nullptr, false);
    }
}

void App::pollUserFiles() {
    std::vector<std::pair<std::string, std::string>> done;
    {
        std::lock_guard<std::mutex> lock(dialogMutex_);
        done.swap(dialogResults_);
    }
    for (const auto& [action, path] : done) {
        if (path.empty()) continue;  // cancelled
        if (action == "locate_iso") tryLoadData(path);
        else if (action == "export") exportUserFiles(path);
        else if (action == "export_controllers") {  // the Gamepad menu's Export
            std::string f = path;
            if (!f.empty() && f.back() != '/' && f.back() != '\\') f += '/';
            f += "GD01-controllers.json";
            userFilesStatus_ = input_.exportTo(f) ? "Exported to " + f : "Could not write " + f;
        } else if (action == "import_controllers") {  // the Gamepad menu's Import
            userFilesStatus_ = input_.importFrom(path) ? "Controllers loaded" : "Could not load that controllers file";
        }
        else if (action == "load_settings") userFilesStatus_ = importSettings(path) ? "Settings loaded" : "Could not load that settings file";
        else if (action == "load_progress") userFilesStatus_ = importProgress(path) ? "Progress loaded" : "Could not load that progress file";
    }
}

// GD01-user-settings.json: every Enhanced Setting; GD01-user-progress.json:
// the career save (bands, progress, high scores).
void App::exportUserFiles(const std::string& dir) {
    std::string base = dir;
    if (!base.empty() && base.back() != '/' && base.back() != '\\') base += '/';
    Json all = Json::object();
    for (const auto& [key, def] : enhancedDefaults()) all.set(key, enhanced_.has(key) ? enhanced_[key] : def);
    all.set("settings_version", Json::number(kEnhancedVersion));
    std::ofstream out(base + kSettingsFile);
    out << all.dump(2) << "\n";
    bool ok = bool(out);
    out.close();
    ok = campaign_ && campaign_->save(base + kProgressFile) && ok;
    userFilesStatus_ = ok ? "Exported to " + dir : "Could not write to " + dir;
    SDL_Log("enhanced settings: %s", userFilesStatus_.c_str());
}

// Each known setting of the right type and value is taken; anything odd or
// missing gets its default. Applied at once.
bool App::importSettings(const std::string& file) {
    std::ifstream in(file);
    if (!in) return false;
    Json j;
    try {
        j = Json::parse(std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()));
    } catch (const std::exception& ex) {
        SDL_Log("load user settings %s: %s", file.c_str(), ex.what());
        return false;
    }
    if (j.type != Json::Type::Object) return false;
    migrateEnhanced(j);  // a file exported by 1.1.6 or older
    Json next = Json::object();
    for (const auto& [key, def] : enhancedDefaults()) {
        if (!j.has(key)) continue;
        const Json& v = j[key];
        bool ok = v.type == def.type;
        if (ok && def.type == Json::Type::String) {
            auto c = enhancedChoices().find(key);
            auto n = enhancedRanges().find(key);
            if (n != enhancedRanges().end()) {
                char* end = nullptr;
                long ms = std::strtol(v.s.c_str(), &end, 10);
                ok = !v.s.empty() && end && *end == 0 && ms >= n->second.first && ms <= n->second.second;
            } else {
                ok = c != enhancedChoices().end() && c->second.count(v.s);
            }
        }
        if (ok) next.set(key, v);
        else SDL_Log("load user settings: %s is not valid, keeping the default", key.c_str());
    }
    for (const auto& [a, b] : enhancedExclusive())  // both of a pair on: neither
        if (next.has(a) && next.has(b) && next[a].truthy() && next[b].truthy()) next.set(a, Json::boolean(false)), next.set(b, Json::boolean(false));
    enhanced_ = std::move(next);
    saveEnhanced();
    applyEnhanced();
    applyCheats();
    return true;
}

// The progress replaces the career save (checked property by property, see
// Campaign::load) and is saved at once; the band in play stays if it exists.
bool App::importProgress(const std::string& file) {
    if (!campaign_) return false;
    int slot = campaign_->slot();
    if (!campaign_->load(file)) return false;
    if (campaign_->profile(slot).empty)
        for (int s = 0; s < 8; ++s)
            if (!campaign_->profile(s).empty) {
                slot = s;
                break;
            }
    campaign_->setSlot(slot);
    if (!campaign_->save(careerPath())) SDL_Log("career: could not save %s", careerPath().c_str());
    return true;
}

// Puts the Enhanced Settings in effect (at start and on every change).
// Enhanced Settings for a venue's lighting (at its creation and on every change).
void App::applyVenueLights(VenueRenderer& venue) {
    venue.setBandShadows(enhancedOn("shadows_all"));
    venue.setMoreLights(enhancedLevel("more_lights"));
    venue.setLightDust(enhancedLevel("light_dust"));
}

void App::applyEnhanced() {
    setParticlesEnabled(enhanced("particles").str() != "none");
    setParticleRate(enhanced("particles").str() == "2x" ? 2.0f : 1.0f);
    renderer_.setUiEnhance(enhancedOn("sharp_ui"));
    renderer_.setInternalHeight(std::clamp(enhancedInt("internal_res"), 0, 4320));
    renderer_.setFrameCap(enhanced("max_fps").str() == "unlimited" ? 0 : std::clamp(enhancedInt("max_fps"), 30, 1000));
    // Post-processing of the 3D game frame (render/post_fx.h). FSR 3.1 and
    // DLSS 4 run in Vulkan next to the GL renderer (render/vk_upscaler.h) and
    // fall back to FSR 1; DLSS 5 is not available. Upscalers output at the
    // screen's resolution (Renderer::frameSize) from the vendors' scales.
    {
        PostSettings post;
        const std::string aa = enhanced("antialiasing").str(), up = enhanced("ai_upscaling").str(), mode = enhanced("ai_upscaling_mode").str();
        post.aa = aa == "fxaa" ? PostSettings::AA::Fxaa : aa == "ssaa" ? PostSettings::AA::Ssaa : aa == "taa" ? PostSettings::AA::Taa : PostSettings::AA::None;
        post.upscaler = up == "fsr1"    ? PostSettings::Upscaler::Fsr1
                        : up == "fsr31" ? PostSettings::Upscaler::Fsr31
                        : up == "dlss4" ? PostSettings::Upscaler::Dlss4
                                        : PostSettings::Upscaler::None;
        post.quality = mode == "performance" ? 0 : mode == "balanced" ? 1 : mode == "native" ? 3 : 2;
        post.fsrScale = mode == "performance" ? 1 / 2.0f : mode == "balanced" ? 1 / 1.7f : mode == "native" ? 1.0f : 1 / 1.5f;
        post.bloom = enhancedLevel("bloom");
        post.cinematic = enhancedOn("cinematic_color");
        const std::string grade = enhanced("color_grade").str();
        post.grade = grade == "warm" ? 1 : grade == "cold" ? 2 : grade == "vintage" ? 3 : grade == "noir" ? 4 : grade == "neon" ? 5
                     : grade == "sepia" ? 6 : 0;
        post.grain = enhancedLevel("film_grain");
        post.chromatic = enhancedLevel("chromatic");
        post.ssao = enhancedLevel("ssao");
        post.sharpen = enhanced("sharpening").str() == "high" ? 2 : enhanced("sharpening").str() == "low" ? 1 : 0;
        post.starBlur = enhancedLevel("star_blur");
        // HDR: True HDR needs the window's HDR surface (made at start); without it, Emulated.
        const std::string hdrMode = enhanced("hdr").str();
        post.hdr = hdrMode == "true" ? 2 : hdrMode == "emulated" ? 1 : 0;
        renderer_.setPost(post);
        // True HDR output levels (#80): paper white and the black floor, in
        // nits, clamped to the menu's range. They reach the scRGB / PQ pass.
        const float hdrWhiteNits = float(std::clamp(enhancedInt("hdr_white"), 80, 480));
        const float hdrBlackNits = std::clamp(float(std::atof(enhanced("hdr_black").str().c_str())), 0.0f, 1.0f);
        renderer_.setHdrUserLevels(hdrWhiteNits, hdrBlackNits);
        if (hdrWhiteNits != hdrWhiteApplied_ || hdrBlackNits != hdrBlackApplied_) {
            hdrWhiteApplied_ = hdrWhiteNits, hdrBlackApplied_ = hdrBlackNits;
            SDL_Log("hdr: levels white %.0f nits, black %.2f nits", double(hdrWhiteNits), double(hdrBlackNits));
        }
        if (hdrMode != hdrApplied_) {
            hdrApplied_ = hdrMode;
            const std::string st = hdrStatus();
            SDL_Log("hdr: mode %s%s", hdrMode.c_str(), st.empty() ? "" : (" - " + st).c_str());
        }
    }
    // Controls: touch (SDL's touch-made mouse events only while it is off), XInput joypads, Rock Band guitars.
    input_.setTouch(enhancedOn("touch"));
    input_.setShakeWhammy(enhancedOn("shake_whammy"));
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, enhancedOn("touch") ? "0" : "1");
    input_.setGamepadPlay(true);  // XInput controllers and Rock Band guitars are always on
    input_.setRockBand(true);
    // Enhanced > Screen Fit (W12F-20, #150): the picture letterboxed or the
    // whole window; the renderer's viewport and windowToMenu (mouse, touch) follow it.
    gd::core::render::screenFit() = gd::core::render::screenFitFromString(enhanced("screen_fit").str());
    if (venue_) {
        venue_->setStrongerBokeh(enhancedLevel("bokeh") >= 3);
        venue_->setShakyCamera(!enhancedOn("no_shaky_cam"));
        applyVenueLights(*venue_);
    }
    if (backdrop_) applyVenueLights(*backdrop_);  // Enhanced Settings shows the change at once
    if (ui_) ui_->setNoTransitions(enhancedOn("no_menu_transitions"));  // #76
    // Screen mode: windowed, fullscreen (the display's mode at the desktop
    // size) or borderless (fullscreen at the desktop's own mode).
    std::string mode = enhanced("screen_mode").str();
#ifdef __ANDROID__
    if (mode == "windowed") mode = "borderless";  // always full screen (immersive) on phones
#endif
    // RecompLauncher's Big Picture mode (GD01_FULLSCREEN=1, module_entry.cpp):
    // Windowed counts as Full Screen (No Border) for this run; the saved
    // setting stays.
    if (const char* fs = SDL_getenv("GD01_FULLSCREEN"); fs && std::string(fs) == "1" && mode == "windowed") {
        if (screenModeApplied_ != "borderless") SDL_Log("gd01: full screen (RecompLauncher Big Picture): Windowed is not used this run");
        mode = "borderless";
    }
    if (window_ && mode != screenModeApplied_) {
        bool ok = true;
        if (mode == "windowed") {
            ok = SDL_SetWindowFullscreen(window_, false);
        } else {
            const SDL_DisplayMode* fullMode = nullptr;
            SDL_DisplayMode closest;
            if (mode == "fullscreen") {
                SDL_DisplayID display = SDL_GetDisplayForWindow(window_);
                if (const SDL_DisplayMode* desk = SDL_GetDesktopDisplayMode(display);
                    desk && SDL_GetClosestFullscreenDisplayMode(display, desk->w, desk->h, desk->refresh_rate, true, &closest))
                    fullMode = &closest;
            }
            ok = SDL_SetWindowFullscreenMode(window_, fullMode) && SDL_SetWindowFullscreen(window_, true);
        }
        if (!ok) SDL_Log("enhanced settings: screen mode %s: %s", mode.c_str(), SDL_GetError());
        screenModeApplied_ = mode;
        renderer_.setFrameCap(enhanced("max_fps").str() == "unlimited" ? 0 : std::clamp(enhancedInt("max_fps"), 30, 1000));  // the new display mode's refresh rate
    }
}

void App::endSong() {
    mixer_.stop();
    screen_ = Screen::Results;
}

void App::onAction(const InputEvent& e) {
    // Escape three times in a row on the main menu quits.
    if (e.down) {
        if (e.action == Action::Back && ui_ && screen_ == Screen::Menu && ui_->currentScreen() == "main") {
            if (++escapes_ >= 3) running_ = false;
        } else {
            escapes_ = 0;
        }
    }
    if (isFret(e.action)) heldFrets_ = e.down ? heldFrets_ | (1u << fretOf(e.action)) : heldFrets_ & ~(1u << fretOf(e.action));
    if (e.action == Action::Strum) strumHeld_ = e.down;
    switch (screen_) {
    case Screen::NeedData:
        if (e.down && e.action == Action::Back) running_ = false;
#ifdef __ANDROID__
        if (e.down && (e.action == Action::Confirm || e.action == Action::Start || e.action == Action::Fret0)) isoImport_.pick(window_);
#else
        if (e.down && (e.action == Action::Confirm || e.action == Action::Start || e.action == Action::Fret0)) userFiles("locate_iso");
#endif
        break;
    case Screen::Menu:
        if (ui_) {
            uiButton(e);
            break;
        }
        if (!e.down) break;
        if (e.action == Action::Up) selected_ = (selected_ + songs_.size() - 1) % songs_.size();
        else if (e.action == Action::Down) selected_ = (selected_ + 1) % songs_.size();
        else if (e.action == Action::Left) difficulty_ = std::max(0, difficulty_ - 1);
        else if (e.action == Action::Right) difficulty_ = std::min(3, difficulty_ + 1);
        else if (e.action == Action::Confirm) startSong(selected_, e.mode);
        else if (e.action == Action::Back) running_ = false;
        break;
    case Screen::Playing: {
        // The attract mode (game.dta BUTTON_DOWN_MSG): any button leaves it.
        if (ui_ && ui_->inGame() && ui_->interp().var("attract_mode").truthy()) {
            if (e.down) ui_->buttonDown(e.action == Action::Start ? UiSystem::Start : UiSystem::Cross, e.mode == ControllerMode::Guitar);
            break;
        }
        // The tutorial's pause menu (tut_pause): the lesson script pauses with
        // set_time_paused, not set_paused, so the game stays Playing; the menu
        // over it takes every button as the other menus do (#98, GD01-325:
        // before, only Start / Back reached it and the frets, strum and
        // arrows were dropped as the lesson's own input).
        if (tutorialMenuUp()) {
            uiButton(e);
            break;
        }
        if ((e.action == Action::Back || e.action == Action::Start) && ui_ && ui_->inGame()) {
            // game screen: kPad_Start goes to the pause screen.
            if (e.down) ui_->buttonDown(UiSystem::Start, e.mode == ControllerMode::Guitar);
            else ui_->buttonUp(UiSystem::Start);
            break;
        }
        if ((e.action == Action::Back || e.action == Action::Start) && e.down) {
            mixer_.setPaused(true);
            screen_ = Screen::Paused;
            break;
        }
        if (autoplay_ && !(e.action == Action::StarPower && e.down)) break;  // autoplay still deploys on request
        if (tutorial_ && mixer_.paused()) break;  // set_time_paused: BeatMatch is paused too
        // Player i reads pad port i (FUN_00108260).
        Player* pl = playerAt(multi_ ? e.player : 0);
        if (!pl) break;
        float t = static_cast<float>(mixer_.songTimeMs(e.timestampNs) - avOffsetMs());
        if (const int p = multi_ && e.player == 1 ? 1 : 0; !controllerLive(p, t)) {
            if (isFret(e.action)) {  // only remembered, for the sync when the controller comes on
                uint32_t bit = 1u << fretOf(e.action);
                heldBeforeLive_[p] = e.down ? heldBeforeLive_[p] | bit : heldBeforeLive_[p] & ~bit;
            }
            break;
        }
        pl->update(t);
        followPlayMode(*pl, e);
        if (isFret(e.action)) {
            if (e.down) pl->fretDown(fretOf(e.action), t);
            else pl->fretUp(fretOf(e.action), t);
        } else if (e.action == Action::Strum && e.down) {
            pl->strum(t);
        } else if (e.action == Action::StarPower && e.down) {
            pl->starPowerButton(t);
        } else if (e.action == Action::Whammy) {
            pl->setWhammy(e.down);
        }
        break;
    }
    case Screen::Paused:
        if (ui_ && ui_->inGame()) {
            uiButton(e);
            break;
        }
        if (!e.down) break;
        if (e.action == Action::Confirm) {
            mixer_.setPaused(false);
            screen_ = Screen::Playing;
        } else if (e.action == Action::Back) {
            mixer_.setPaused(false);
            mixer_.stop();
            backToMenu();
        }
        break;
    case Screen::Results:
        if (e.down && (e.action == Action::Confirm || e.action == Action::Back)) backToMenu();
        break;
    case Screen::SceneView:
    case Screen::PanelView:
        if (e.down && e.action == Action::Back) running_ = false;
        break;
    }
}

// The touch screen's on-screen buttons (Input::touchButtons): a dark,
// see-through disc with a light rim and its symbol, over everything.
void App::drawTouchButtons() {
    for (const Input::TouchButton& b : input_.touchButtons()) {
        std::vector<Vertex> v;
        auto disc = [&](float r, SDL_Color c) {
            constexpr int kSeg = 32;
            for (int i = 0; i < kSeg; ++i) {
                float a0 = 6.2831853f * float(i) / kSeg, a1 = 6.2831853f * float(i + 1) / kSeg;
                v.push_back({b.x, b.y, 0, 0, 0, c.r, c.g, c.b, c.a});
                v.push_back({b.x + r * std::cos(a0), b.y + r * std::sin(a0), 0, 0, 0, c.r, c.g, c.b, c.a});
                v.push_back({b.x + r * std::cos(a1), b.y + r * std::sin(a1), 0, 0, 0, c.r, c.g, c.b, c.a});
            }
        };
        disc(b.r, {230, 230, 235, 120});      // the rim
        disc(b.r - 3, {10, 10, 14, 120});     // the face
        const SDL_Color ink{240, 240, 245, 220};
        auto tri = [&](float x0, float y0, float x1, float y1, float x2, float y2) {
            v.push_back({x0, y0, 0, 0, 0, ink.r, ink.g, ink.b, ink.a});
            v.push_back({x1, y1, 0, 0, 0, ink.r, ink.g, ink.b, ink.a});
            v.push_back({x2, y2, 0, 0, 0, ink.r, ink.g, ink.b, ink.a});
        };
        const float k = b.r * 0.45f;
        const bool song = screen_ == Screen::Playing && b.action == Action::Start && b.y < 100;
        if (b.action == Action::Up) tri(b.x, b.y - k, b.x - k, b.y + k * 0.7f, b.x + k, b.y + k * 0.7f);
        if (b.action == Action::Down) tri(b.x - k, b.y - k * 0.7f, b.x + k, b.y - k * 0.7f, b.x, b.y + k);
        if (song) {  // pause: two bars
            const float w = k * 0.35f, h = k;
            for (float x : {b.x - k * 0.55f, b.x + k * 0.2f}) tri(x, b.y - h, x + w, b.y - h, x + w, b.y + h), tri(x, b.y - h, x + w, b.y + h, x, b.y + h);
        }
        renderer_.draw(v.data(), v.size(), 0, Blend::Alpha);
        if (b.action == Action::Start && !song) renderer_.textCentered(b.x, b.y - 7, 1.0f, ink, "START");
    }
}

// The Guitar Dream Engine badge above the first screen's text.
void App::drawLogo() {
    if (logoTexture_ < 0) {
        Image icon;
        logoTexture_ = appIconImage(icon) ? renderer_.createTexture(icon) : 0;
    }
    if (logoTexture_ > 0) renderer_.image(logoTexture_, kScreenW / 2 - 100, 70, 200, 200, {255, 255, 255, 255}, Blend::Alpha);
    else renderer_.textCentered(kScreenW / 2, 240, 3, kAccent, "GD-Engine");
}

void App::drawNeedData() {
#ifdef __ANDROID__
    if (std::string iso = isoImport_.takeReady(); !iso.empty()) {
        tryLoadData(iso);
        if (screen_ != Screen::NeedData) return;
    }
    drawLogo();
    renderer_.textCentered(kScreenW / 2, 310, 2, kText, "Tap the screen to choose your Guitar Hero (PS2) disc image (.iso),");
    renderer_.textCentered(kScreenW / 2, 340, 2, kText, "or copy it into " + AndroidIsoImport::folder());
    renderer_.textCentered(kScreenW / 2, 390, 1.5f, kDim, "Game data is read from your own copy; nothing is included with this program.");
    std::string status = isoImport_.status();
    if (!status.empty()) renderer_.textCentered(kScreenW / 2, 430, 1.5f, kText, status);
    if (!message_.empty()) renderer_.textCentered(kScreenW / 2, 460, 1.5f, kBad, message_);
    return;
#endif
    drawLogo();
    renderer_.textCentered(kScreenW / 2, 310, 2, kText, "Click here (or press Enter) to choose your Guitar Hero (PS2) disc image (.iso),");
    renderer_.textCentered(kScreenW / 2, 340, 2, kText, "or drop the .iso or the extracted game folder onto this window.");
    renderer_.textCentered(kScreenW / 2, 390, 1.5f, kDim, "Game data is read from your own copy; nothing is included with this program.");
    if (!message_.empty()) renderer_.textCentered(kScreenW / 2, 460, 1.5f, kBad, message_);
}

void App::drawMenu() {
    renderer_.text(60, 40, 3, kAccent, "SELECT A SONG");
    std::string diff = std::string("<  ") + difficultyName(static_cast<Difficulty>(difficulty_)) + "  >";
    renderer_.text(900, 48, 2, kText, diff);
    const int rows = 14;
    size_t top = selected_ >= rows / 2 ? std::min(selected_ - rows / 2, songs_.size() > rows ? songs_.size() - rows : 0) : 0;
    for (size_t i = top; i < std::min(songs_.size(), top + rows); ++i) {
        float y = 110 + float(i - top) * 38;
        bool sel = i == selected_;
        if (sel) renderer_.fillRect(50, y - 8, 1180, 34, {60, 50, 30, 255});
        renderer_.text(70, y, 2, sel ? kAccent : kText, songs_[i].name);
        renderer_.text(760, y + 2, 1.5f, kDim, songs_[i].artist);
    }
    renderer_.text(60, 670, 1.5f, kDim,
             "Up/Down: song   Left/Right: difficulty   Enter / Start: play   Esc: quit");
    if (!message_.empty()) renderer_.text(60, 640, 1.5f, kBad, message_);
}


bool App::controllerLive(int p, float t) {
    constexpr float kControllerOnMs = -25;  // GamePanel_v10: the intro clock hands over at -25 ms
    if (controllerLive_[p]) return true;
    if (t <= kControllerOnMs) return false;
    controllerLive_[p] = true;
    if (Player* pl = playerAt(p))
        for (int f = 0; f < 5; ++f)
            if (heldBeforeLive_[p] >> f & 1) pl->fretDown(f, t);
    heldBeforeLive_[p] = 0;
    return true;
}

// One player's frame (FUN_00116498 per player): autoplay, whammy, the
// judgment, then its events to the highway, the venue and the scripts.
void App::pollPlayer(int p, float t) {
    Player& pl = *playerAt(p);
    controllerLive(p, t);
    Autoplay* ap = p == 0 ? autoplay_.get() : autoplay2_.get();
    TrackRenderer* tr = p == 0 ? track_.get() : track2_.get();
    bool& hitting = p == 0 ? hitting_ : hitting2_;
    auto& flashes = p == 0 ? flashes_ : flashes2_;
    const bool uiGame = ui_ && ui_->inGame();
    if (ap && !endWallNs_) ap->feed(pl, t);
    if (!endWallNs_) {
        // The bar: the guitar's analog whammy, or the bar held all the way down
        // while a digital whammy (a key or button) is held, as a guitar's lever
        // held down: a steady bend and a steady fat tail, not a wiggle (#56).
        // whammying() counts a held key as a moving bar for Star Power.
        // Development aid: GD01_WHAMMY=1 holds a digital whammy all song.
        static const bool devWhammy = SDL_getenv("GD01_WHAMMY") != nullptr;
        if (devWhammy) pl.setWhammy(true);
        float w = input_.whammyValue(p);
        if (pl.whammyHeld()) w = 1.0f;
        pl.setWhammyValue(w, t);
        pl.update(t);
    }
    // The player's SlipTo 0 calls (a hit, an own gem's time in hit state):
    // its guitar copy jumps back in sync.
    if (pl.slipTos() != slipTosSeen_[size_t(p)]) {
        slipTosSeen_[size_t(p)] = pl.slipTos();
        mixer_.resyncGuitar(p);
    }
    std::vector<PlayerEvent> events = pl.takeEvents();
    for (const PlayerEvent& ev : events) {
        if (ev.kind == PlayerEvent::Kind::Miss || ev.kind == PlayerEvent::Kind::Pass) {
            hitting = false;  // miss / pass
            if (tr) tr->stopHitEffects();
        }
        if (ev.kind == PlayerEvent::Kind::Hit) {
            hitting = true;
            const Gem& g = pl.chart().gems[ev.gem];
            for (int f = 0; f < 5; ++f)
                if (g.frets & (1u << f)) flashes[f] = 1.0f;
            if (tr) {
                // StarPower +0x44: 3 when this hit captured the phrase, 2 inside an intact phrase.
                bool captured = std::any_of(events.begin(), events.end(), [&](const PlayerEvent& e) {
                    return e.kind == PlayerEvent::Kind::PhraseCaptured && e.gem == ev.gem;
                });
                int sp = captured ? 3 : g.phrase >= 0 && pl.phraseIntact(g.phrase) ? 2 : 0;
                tr->hitGem(t, ev.gem, g.frets, pl.starPowerActive(), sp, !g.noSustain);
            }
            // PlayerMatcher_v3: $slot = the gem's lowest fret, {arena hit_gem}.
            if (venue_ && p == 0)
                for (int f = 0; f < 5; ++f)
                    if (g.frets & (1u << f)) {
                        venue_->hitGem(f);
                        break;
                    }
        }
        if (uiGame) playerEvent(ev, p);
        else if (ev.kind == PlayerEvent::Kind::StarPowerStart && venue_) venue_->startStarPower();
    }
}

void App::drawResults() {
    const SongInfo& info = songs_[playingIndex_];
    int total = static_cast<int>(player_->chart().gems.size());
    int pct = total ? player_->notesHit() * 100 / total : 0;
    char buf[96];
    renderer_.textCentered(kScreenW / 2, 140, 3, player_->failed() ? kBad : kAccent,
                     player_->failed() ? "SONG FAILED" : "SONG COMPLETE");
    renderer_.textCentered(kScreenW / 2, 210, 2, kText, info.name + " - " + info.artist);
    std::snprintf(buf, sizeof buf, "Score %d", player_->score());
    renderer_.textCentered(kScreenW / 2, 290, 3, kText, buf);
    std::snprintf(buf, sizeof buf, "Notes hit %d / %d (%d%%)", player_->notesHit(), total, pct);
    renderer_.textCentered(kScreenW / 2, 350, 2, kText, buf);
    std::snprintf(buf, sizeof buf, "Longest streak %d", player_->longestStreak());
    renderer_.textCentered(kScreenW / 2, 390, 2, kText, buf);
    renderer_.textCentered(kScreenW / 2, 470, 1.5f, kDim, "Press Enter to continue");
}

void App::cursorEvent(const SDL_Event& e) {
    const bool mouse = (e.type == SDL_EVENT_MOUSE_MOTION && e.motion.which != SDL_TOUCH_MOUSEID) ||
                       (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.which != SDL_TOUCH_MOUSEID) || e.type == SDL_EVENT_MOUSE_WHEEL;
    if (mouse) mouseUsedMs_ = double(SDL_GetTicksNS()) / 1e6;
    else if (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_JOYSTICK_BUTTON_DOWN ||
             e.type == SDL_EVENT_JOYSTICK_HAT_MOTION)
        mouseUsedMs_ = -1e9;
}

void App::updateCursor() {
    const double now = double(SDL_GetTicksNS()) / 1e6;
    const bool show = (screen_ != Screen::Playing || tutorialMenuUp()) && (!ui_ || enhancedOn("mouse")) && now - mouseUsedMs_ < 3000;  // the ISO picker screen too
    if (show == cursorShown_) return;
    cursorShown_ = show;
    if (SDL_getenv("GD01_UILOG")) SDL_Log("cursor: %s", show ? "shown" : "hidden");  // the walks' check (#98)
    if (show) SDL_ShowCursor();
    else SDL_HideCursor();
}

void App::frame() {
    updateCursor();
    // Lefty Flip (Options > Game Settings), per player: the mirrored highway,
    // the lefty gamepad layout, and a guitar's swapped menu strum.
    if (campaign_) {
        const auto& o = campaign_->profile().options;
        if (track_) track_->setLefty(o.lefty[0]);
        if (track2_) track2_->setLefty(o.lefty[1]);
        input_.setLefty(o.lefty[0], o.lefty[1]);
    }
    static const bool fixedClock = [this] {
        const char* step = SDL_getenv("GD01_FIXED_CLOCK");
        if (step) mixer_.setFixedClock(std::atof(step) > 0 ? std::atof(step) : 1000.0 / 60.0);
        return step != nullptr;
    }();
    (void)fixedClock;
    uint64_t nowNs = SDL_GetTicksNS();
    float dt = lastFrameNs_ ? (nowNs - lastFrameNs_) / 1e9f : 0;
    lastFrameNs_ = nowNs;
    if (dt > 0.1f && SDL_getenv("GD01_UILOG")) SDL_Log("frame: %.0f ms stall", dt * 1000.0f);
    // FPS: frames counted over half-second windows (the FPS counter, GD01_FRAMELOG).
    fpsFrames_ += 1;
    fpsWorst_ = std::max(fpsWorst_, dt);
    if (nowNs - fpsWindowNs_ >= 500000000ull) {
        if (fpsWindowNs_) {
            fps_ = float(fpsFrames_) * 1e9f / float(nowNs - fpsWindowNs_);
            static const bool log = SDL_getenv("GD01_FRAMELOG") != nullptr;
            if (log) {
                // On a core backend also the passes and mesh / texture updates a frame (W12F-10).
                uint64_t passes = 0, uploads = 0;
                renderer_.gpuCounters(passes, uploads);
                const double frames = std::max(1, fpsFrames_);
                SDL_Log("fps %.1f worst %.1f ms, %.1f passes and %.1f uploads a frame", fps_, fpsWorst_ * 1000.0f,
                        double(passes - fpsPasses_) / frames, double(uploads - fpsUploads_) / frames);
                fpsPasses_ = passes, fpsUploads_ = uploads;
            }
        }
        fpsWindowNs_ = nowNs, fpsFrames_ = 0, fpsWorst_ = 0;
    }
    if (synth_) synth_->poll(std::min(dt * 1000.0f, 100.0f));

    if (screen_ == Screen::Playing || screen_ == Screen::Paused) {
        float t = static_cast<float>(mixer_.frameTimeMs() - avOffsetMs());
        const float drawT = t + float(enhancedInt("video_offset"));  // Audio / Video Calibration
        // game_won / game_lost set the game clock to realtime (the music slows and stops).
        if (endWallNs_ && screen_ == Screen::Playing) t = endMs_ + float(nowNs - endWallNs_) / 1e6f;
        const bool uiGame = ui_ && ui_->inGame();
        if (screen_ == Screen::Playing) {
            pollPlayer(0, t);
            if (multi_ && player2_) pollPlayer(1, t);
            // Each player's UnmuteBeatMatchAudio drives that player's guitar copy:
            // _v31 its whammy bend (back to speed 1 once it lags 0.9 x max_slip,
            // 270 ms), StopSlip / SlipTo whether it is heard.
            for (int k = 0; k < (multi_ && player2_ ? 2 : 1); ++k) {
                Player* pl = playerAt(k);
                float speed = pl->bendSpeed();
                if (mixer_.guitarSlipMs(k) > 270) speed = 1;
                mixer_.setGuitarSlipSpeed(speed, k);
                mixer_.setGuitarAudible(pl->guitarAudible(), k);
            }
            // FUN_00258b20's active players (0 = no section, 3 = both) as the
            // audio's +0xe0 flag; it only takes effect at the next set_volume.
            if (!multi_ && !guitarCommon_ && !player_->chart().gems.empty() && player_->chart().gems.front().ms <= t) guitarCommon_ = true;
            if (multi_ && activeMask_ >= 0) guitarCommon_ = activeMask_ == 0 || activeMask_ == 3;
            songMs_ = t;
            if (uiGame) {
                arenaEvents(t, lastSongMs_);
                // Player poll FUN_00116498 wins once the "end" event passes; a
                // failed rock meter loses (FUN_0016a640 -> arena game_over, and
                // venue.dta game_won / game_lost). game_outro follows when the
                // guitarist's win / lose clip ends (without a venue, kOutroMs).
                // Tutorials never end the game: the lesson scripts stop at 97 %.
                if (!tutorial_ && endMs_ < 0 && (player_->failed() || t > song_->endMs)) {
                    endMs_ = t;
                    endWallNs_ = nowNs;
                    bool won = !player_->failed();
                    SDL_Log("song end: %s, %s at %.0f ms", songs_[playingIndex_].id.c_str(), won ? "won" : "lost", t);
                    if (venue_) {
                        // final_win_sequence (FUN_00282870): won the career's final song.
                        bool career = ui_->interp().send("meta", "get", {Value::symbol("mode")}).str() == "career";
                        // Only above Easy (Easy plays the plain win; docs/career_e2e_plan.md G6).
                        bool finalWin = won && career && difficulty_ > 0 && campaign_ &&
                                        campaign_->finalSong(difficulty_, songs_[playingIndex_].id);
                        if (multi_ && player2_) {
                            // guitarist.dta: each guitarist wins when its score >= both (a draw: both win).
                            int s0 = player_->displayScore(), s1 = player2_->displayScore(), top = std::max(s0, s1);
                            venue_->gameOverMulti(s0 >= top, s1 >= top);
                        } else {
                            venue_->gameOver(won, finalWin);
                        }
                        // The WIN_FINAL clip's enter_event (config/macros.dta:84-88): the wingame crowd stream.
                        if (finalWin && crowd_) crowd_->playStream(1.0f, "wingame");
                    }
                    Interp& in = ui_->interp();
                    in.var("arena.game_over") = Value::integer(1);
                    in.var("arena.game_won") = Value::integer(won);
                    ui_->gameEvent("arena", "game_over");
                    ui_->gameEvent("arena", won ? "game_won" : "game_lost");
                }
                // Issue #43: never left waiting on a clip that does not end (no win clip lasts kOutroMaxMs).
                bool outro = endMs_ >= 0 && endMs_ < 1e29f &&
                             (venue_ ? venue_->outroDone() || t >= endMs_ + kOutroMaxMs : t >= endMs_ + kOutroMs);
                if (outro) {
                    SDL_Log("song outro: %s", t >= endMs_ + kOutroMaxMs ? "gave up waiting for the clip" : "clip done");
                    endMs_ = 1e30f;
                    ui_->gameEvent("arena", "game_outro");  // stop_all_sfx, hud off, goto post_show / lose_screen
                }
            } else if (player_->failed() || t > song_->endMs + kOutroMs) {
                endSong();
            }
            lastSongMs_ = t;
        }
        for (float& f : flashes_) f = std::max(0.0f, f - dt * 5);
        for (float& f : flashes2_) f = std::max(0.0f, f - dt * 5);
        if (screen_ != Screen::Results) {
            const SongInfo& info = songs_[playingIndex_];
            std::string title = info.name + " - " + info.artist + (autoplay_ ? "  [autoplay]" : "");
            if (venue_ && screen_ == Screen::Playing) updateVenue(t);
            if (venue_ && (!ui_ || ui_->arenaShowing())) {  // arena set_showing 0: the No Venue cheat
                // Menus and the HUD stay 16:9; the venue may fill an ultrawide window up to 21:9.
                venue_->setAspect(renderer_.beginWide(21.0f / 9.0f));
                const bool post = renderer_.beginScene();  // Enhanced Settings post-processing, when on
                renderer_.clearDepth();
                venue_->draw();
                // The 3 px taps were sized for the PS2's 448 lines.
                // Enhanced Settings > Bokeh Effect: None skips the depth-of-field blur.
                if (enhancedLevel("bokeh") > 0)
                    renderer_.depthBlur(venue_->dofDepth(), kBokehBlur[enhancedLevel("bokeh")] * renderer_.viewportHeight() / 448.0f);
                if (post) {
                    PostFrame pf;
                    pf.viewProj = venue_->viewProj().m;
                    pf.hasCamera = true;
                    pf.timeSec = float(SDL_GetTicksNS() / 1000000) / 1000.0f;
                    postFrameExtras(pf, true);
                    renderer_.endScene(pf);
                }
                renderer_.endWide();
            }
            // arena_game.dta game_lost / game_outro: the track and the HUD go away.
            if (track_ && track_->exploding()) {
                renderer_.clearDepth();  // track_panel explode (arena game_won)
                track_->draw(*player_, drawT, trackSpeedNow(), playRules_.slopMs, *song_, flashes_.data());
                if (multi_ && track2_ && player2_) track2_->draw(*player2_, drawT, trackSpeedNow(), playRules_.slopMs, *song_, flashes2_.data());
            } else if ((ui_ && endMs_ >= 0) || SDL_getenv("GD01_GUITARIST_CAM") || SDL_getenv("GD01_NOTRACK")) {
                // the game is over (or the guitarist close-up dev view)
            } else if (track_ && ui_ && ui_->inGame() && !ui_->trackShowing()) {
                // track_panel set_showing FALSE (the attract mode)
            } else if (track_) {
                renderer_.clearDepth();
                track_->draw(*player_, drawT, trackSpeedNow(), playRules_.slopMs, *song_, flashes_.data());
                if (multi_ && track2_ && player2_) {
                    renderer_.clearDepth();
                    track2_->draw(*player2_, drawT, trackSpeedNow(), playRules_.slopMs, *song_, flashes2_.data());
                }
                if (!(ui_ && ui_->inGame())) highway_.drawHud(renderer_, *player_, title);  // the UI's hud panel otherwise
            } else {
                highway_.draw(renderer_, *song_, *player_, t, trackSpeedNow(), title, flashes_);
            }
            if (t < 0 && !(ui_ && ui_->inGame()))
                renderer_.textCentered(kScreenW / 2, 330, 4, kAccent, std::to_string(int(-t / 1000) + 1));
            if (ui_ && ui_->inGame()) {
                uint64_t now = SDL_GetTicksNS();
                float udt = uiTicks_ ? float(now - uiTicks_) / 1e6f : 16.0f;
                uiTicks_ = now;
                ui_->update(std::min(udt, 100.0f));
                logVoiceEnd();
                if (ui_->inGame()) ui_->draw();
            } else if (screen_ == Screen::Paused) {
                renderer_.fillRect(0, 0, kScreenW, kScreenH, {0, 0, 0, 160});
                renderer_.textCentered(kScreenW / 2, 300, 4, kText, "PAUSED");
                renderer_.textCentered(kScreenW / 2, 370, 2, kDim, "Enter: resume    Esc: quit song");
            }
        }
    }
    if (screen_ == Screen::SceneView) drawSceneView();
    if (screen_ == Screen::PanelView && panel_) panel_->draw();
    if (screen_ == Screen::NeedData) {
        pollUserFiles();
        if (screen_ == Screen::NeedData) drawNeedData();
    } else if (screen_ == Screen::Menu && ui_) {
        uint64_t now = SDL_GetTicksNS();
        float dt = uiTicks_ ? float(now - uiTicks_) / 1e6f : 16.0f;
        uiTicks_ = now;
        ui_->update(std::min(dt, 100.0f));
        logVoiceEnd();
        pollPreview();
        pollMenuMusic();
        pollUserFiles();
        if (screen_ == Screen::Menu) ui_->draw();
    } else if (screen_ == Screen::Menu) drawMenu();
    else if (screen_ == Screen::Results) drawResults();
}

// The GL context the game asks for: OpenGL 3.3 core (forward compatible, as
// macOS requires), or OpenGL ES 3.0 on Android and with GD01_GLES.
bool setGlAttributes() {
#ifdef __ANDROID__
    const bool gles = true;
#else
    const bool gles = SDL_getenv("GD01_GLES") != nullptr;  // development aid: the Android (OpenGL ES 3) renderer
#endif
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, gles ? 0 : 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, gles ? SDL_GL_CONTEXT_PROFILE_ES : SDL_GL_CONTEXT_PROFILE_CORE);
    if (!gles) SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);  // required on macOS
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    return gles;
}

int App::run(int* restartSlot) {
    // The Enhanced Settings first (before SDL starts).
    if (std::ifstream in(enhancedPath()); in) {
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        try {
            enhanced_ = Json::parse(text);
            migrateEnhanced(enhanced_);  // 1.1.6 and older values
        } catch (const std::exception& ex) {
            SDL_Log("enhanced settings: %s: %s", enhancedPath().c_str(), ex.what());
        }
        if (enhanced_.type != Json::Type::Object) enhanced_ = Json::object();
    }
    latchStartupBackends(enhanced_);  // this start's backends (startupGraphicsBackend / startupAudioBackend)
    SDL_Log("backends: graphics %s, audio %s", startupBackends().graphics.c_str(), startupBackends().audio.c_str());
    gpu::preferDedicated();  // hybrid machines: the dedicated GPU, before SDL picks one
#ifdef __ANDROID__
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");  // the back button is the game's Back, not "leave the app"
#endif
    // Started by Steam (Game Mode, or any game Steam starts), Steam hides the
    // real controllers from the game (SDL_GAMECONTROLLER_IGNORE_DEVICES) and
    // offers its virtual gamepads instead, which SDL skips unless allowed: take
    // them, or the Steam Deck's controls would be missing.
    if (SDL_getenv("SDL_GAMECONTROLLER_IGNORE_DEVICES") || SDL_getenv("SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT"))
        SDL_setenv_unsafe("SDL_GAMECONTROLLER_ALLOW_STEAM_VIRTUAL_GAMEPAD", "1", 0);  // read from the environment (SDL_gamepad.c)
    // The app id ties the window to its launcher entry (the taskbar icon on
    // Wayland; Linux downloads write io.github.mbracali.gd01.desktop, installDesktopEntry).
    SDL_SetAppMetadata("GD Engine 01", GD01_VERSION, "io.github.mbracali.gd01");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, kAppTitle, SDL_GetError(), nullptr);
        return 1;
    }
    // Development aid: GD01_VIRTUAL_PAD=<vendor>:<product> (hex, e.g. 054c:0268)
    // plugs in a virtual gamepad, to test the Gamepads screen without hardware.
    if (const char* vp = SDL_getenv("GD01_VIRTUAL_PAD")) {
        unsigned vendor = 0, product = 0;
        std::sscanf(vp, "%x:%x", &vendor, &product);
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.vendor_id = Uint16(vendor), desc.product_id = Uint16(product);
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT, desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        desc.name = "PLAYSTATION(R)3 Controller (virtual)";
        if (SDL_JoystickID vid = SDL_AttachVirtualJoystick(&desc); !vid) SDL_Log("virtual pad: %s", SDL_GetError());
        else virtualPad_ = SDL_OpenJoystick(vid);  // GD01_KEYS "vpad<n>" presses its buttons
    }
    input_.setSplitKeyboard(opt_.splitKeyboard || SDL_getenv("GD01_KB2P"));
    input_.setTouchToMenu([this](float nx, float ny, float& mx, float& my) {
        int w = 0, h = 0;
        SDL_GetWindowSize(window_, &w, &h);
        renderer_.windowToMenu(nx * float(w), ny * float(h), mx, my);
    });
    const bool gles = setGlAttributes();
    // Enhanced > Graphics backend (GDCORE-005): local, or a gd-engine-core
    // backend; GD01_GRAPHICS_BACKEND=<id> overrides it (development aid, tests).
    // Decided before the window: SDL3 GPU and Vulkan need a window made for
    // their API (in the launcher, prepareWindow asks it for one;
    // gd-engine-core/docs/render.md section 5). Local and opengl3 keep the
    // OpenGL window.
    const char* backendOverride = SDL_getenv("GD01_GRAPHICS_BACKEND");
    const std::string backendId = backendOverride ? backendOverride : startupGraphicsBackend();
    namespace gr = gd::core::render;
    gr::Backend coreBackend = gr::Backend::OpenGL3;
    const bool gpuWindow = gr::parseBackend(backendId.c_str(), coreBackend) && coreBackend != gr::Backend::OpenGL3 && gr::backendCompiled(coreBackend);
    if (gpuWindow) gr::prepareWindow(coreBackend, gles);
    // Development aid: GD01_WINDOW=<w>x<h> sets the starting window size (e.g. ultrawide tests).
    int winW = int(kScreenW), winH = int(kScreenH);
    if (const char* ws = SDL_getenv("GD01_WINDOW")) std::sscanf(ws, "%dx%d", &winW, &winH);
    const SDL_WindowFlags winFlagsGl = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY
#ifdef __ANDROID__
                                       | SDL_WINDOW_FULLSCREEN
#endif
        ;
    const SDL_WindowFlags winFlags = gpuWindow ? (winFlagsGl & ~SDL_WINDOW_OPENGL) | SDL_WindowFlags(gr::windowFlags(coreBackend)) : winFlagsGl;
    // Enhanced > HDR > True HDR: the window's surface is chosen now (render/hdr_output.h).
    // A window or surface that cannot be made with it is made again without (Emulated).
    // The surface probe is OpenGL's; the Vulkan backend asks its swapchain instead (#80: the
    // only True HDR path in Steam Deck Gaming Mode, through gamescope's WSI layer). On SDL3 GPU
    // True HDR runs as Emulated.
    const bool trueHdr = enhanced("hdr").str() == "true";
#if defined(__linux__) && !defined(__ANDROID__)
    const bool vulkanHdr = gpuWindow && coreBackend == gr::Backend::Vulkan;  // Linux only: elsewhere unchanged
#else
    const bool vulkanHdr = false;
#endif
    hdrSurface_ = hdr::Surface::Sdr;
    hdrReason_ = vulkanHdr ? "" : gpuWindow ? std::string("True HDR is not on the ") + backendId + " graphics backend yet" : hdr::unsupportedReason();
    if (!gpuWindow && !hdrReason_.empty() && SDL_getenv("GAMESCOPE_WAYLAND_DISPLAY"))
        hdrReason_ = "in Steam Deck Gaming Mode (gamescope) OpenGL has no HDR; set Graphics Backend to Vulkan";
    renderer_.requestDeviceHdr(vulkanHdr && trueHdr);
    const bool wantHdr = !gpuWindow && trueHdr && hdr::request();
    window_ = SDL_CreateWindow(kAppTitle, winW, winH, winFlags);
    if (wantHdr) {
        if (window_) {
            if (SDL_GLContext probe = SDL_GL_CreateContext(window_)) {
                hdrSurface_ = hdr::obtained(hdrReason_);
                SDL_GL_DestroyContext(probe);
            } else {
                hdrReason_ = hdr::failure("no OpenGL context on an HDR surface", SDL_GetError());
            }
        } else {
            hdrReason_ = hdr::failure("no window with an HDR surface", SDL_GetError());
        }
        if (hdrSurface_ == hdr::Surface::Sdr) {
            if (window_) SDL_DestroyWindow(window_);
            hdr::cancel();
            window_ = SDL_CreateWindow(kAppTitle, winW, winH, winFlags);
        }
    }
    setAppWindowIcon(window_);
    installDesktopEntry();
    if (vulkanHdr && trueHdr && window_ && !SDL_getenv("GAMESCOPE_WAYLAND_DISPLAY") &&
        !SDL_GetBooleanProperty(SDL_GetDisplayProperties(SDL_GetDisplayForWindow(window_)), SDL_PROP_DISPLAY_HDR_ENABLED_BOOLEAN, false)) {
        // A desktop whose display shows SDR: an SDR swapchain, as before (some drivers offer HDR10
        // anyway). Under gamescope SDL cannot tell; its WSI layer offers HDR only while HDR is on.
        hdrReason_ = SDL_strcmp(SDL_GetCurrentVideoDriver(), "wayland") == 0
                         ? "HDR is off for this display (turn it on in the system's display settings)"
                         : "needs a Wayland desktop session with HDR on, or Steam Deck Gaming Mode";
        renderer_.requestDeviceHdr(false);
    }
    std::string glError;
    renderer_.setBackend(backendId);
    bool glOk = window_ && renderer_.init(window_, glError);
    if (gpuWindow && !glOk) {
        // The backend did not start (Renderer::init logged why): the window is
        // made again for OpenGL and local runs on it (rule 2: never a black
        // screen). In the launcher the shim gets its OpenGL window back.
        SDL_Log("graphics backend: %s: making the window again for OpenGL (local)", backendId.c_str());
        if (window_) SDL_DestroyWindow(window_);
        gr::prepareWindow(gr::Backend::OpenGL3, gles);
        window_ = SDL_CreateWindow(kAppTitle, winW, winH, winFlagsGl);
        if (window_) setAppWindowIcon(window_);
        renderer_.setBackend("local");
        glOk = window_ && renderer_.init(window_, glError);
    }
    if (vulkanHdr && trueHdr && glOk) {
        int s = 0;
        if (!hdrReason_.empty()) s = 0;  // not asked (the display shows SDR)
        else if (renderer_.backend() == "vulkan") s = renderer_.deviceHdrSurface(hdrReason_);
        else hdrReason_ = "the Vulkan graphics backend did not start";
        hdrSurface_ = s == 2 ? hdr::Surface::Pq : s == 1 ? hdr::Surface::ScRgb : hdr::Surface::Sdr;
    }
    if (trueHdr)
        SDL_Log("hdr: %s", hdrSurface_ == hdr::Surface::ScRgb ? "scRGB surface (linear, RGBA16F)"
                           : hdrSurface_ == hdr::Surface::Pq  ? (vulkanHdr ? "HDR10 (BT.2020 PQ) Vulkan swapchain" : "BT.2020 PQ surface")
                                                              : ("unavailable (" + hdrReason_ + "), using Emulated").c_str());
    if (glOk) renderer_.setHdrSurface(int(hdrSurface_));
    gpu::started(glOk, renderer_.gpuName());
    if (!glOk) {
        std::string msg = "Cannot start graphics: " + (window_ ? glError : std::string(SDL_GetError()));
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, kAppTitle, msg.c_str(), window_);
        return 1;
    }
    applyEnhanced();

    std::string audioError;
    // Enhanced > Audio backend, as latched at start-up (applies on the next
    // start); a gd-engine-core backend that does not start leaves local.
    // Development aid: GD01_AUDIO_BACKEND=<id> overrides it (the walks on
    // each backend).
    std::string audioBackend = startupAudioBackend();
    if (const char* b = SDL_getenv("GD01_AUDIO_BACKEND"); b && *b) audioBackend = b;
    if (!mixer_.open(audioError, audioBackend)) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, kAppTitle, ("Cannot open audio: " + audioError).c_str(), window_);
        return 1;
    }

    std::string path = !opt_.dataPath.empty() ? opt_.dataPath : loadRememberedPath();
#ifdef __ANDROID__
    if (path.empty() || !std::filesystem::exists(path)) path = AndroidIsoImport::findIso();
#endif
    if (!path.empty()) tryLoadData(path);
    if (screen_ == Screen::Menu && !opt_.viewScene.empty()) openSceneView();
    if (screen_ == Screen::Menu && !opt_.panel.empty()) {
        try {
            scripts_ = std::make_unique<ScriptLoader>(*data_);
            uiRes_ = std::make_unique<UiResources>(renderer_, *data_, *scripts_);
            panel_ = std::make_unique<Panel>(renderer_, *data_, *uiRes_, opt_.panel);
            screen_ = Screen::PanelView;
        } catch (const std::exception& ex) {
            SDL_Log("panel %s: %s", opt_.panel.c_str(), ex.what());
        }
    }
    if (screen_ == Screen::Menu && !opt_.song.empty()) {
        auto it = std::find_if(songs_.begin(), songs_.end(), [&](const SongInfo& s) { return s.id == opt_.song; });
        if (it != songs_.end()) startSong(size_t(it - songs_.begin()), ControllerMode::Guitar);
        else message_ = "Unknown song id: " + opt_.song;
    }

    std::vector<InputEvent> actions;
    while (running_) {
        updateTouchLanes();
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            cursorEvent(e);
            if (e.type == SDL_EVENT_QUIT) running_ = false;
            else if (e.type == SDL_EVENT_WINDOW_HDR_STATE_CHANGED) renderer_.hdrStateChanged();  // HDR on / off, paper white, headroom
            else if (e.type == SDL_EVENT_DROP_FILE && e.drop.data && screen_ != Screen::Playing) tryLoadData(e.drop.data);
#ifdef __ANDROID__
            else if (e.type == SDL_EVENT_FINGER_UP && screen_ == Screen::NeedData) isoImport_.pick(window_);
#else
            else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT && screen_ == Screen::NeedData)
                userFiles("locate_iso");
#endif
            // A left click skips a movie (1.1.1), like a button.
            else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT && movie_ && enhancedOn("mouse"))
                endMovie();
            // The left button let go: a dragged scrollbar lets go (W12F-12).
            else if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_LEFT && ui_)
                ui_->mouseUp();
            // Mouse support: hover focuses menu entries (only while the window has
            // focus), a left click selects, the wheel scrolls.
            else if ((e.type == SDL_EVENT_MOUSE_MOTION || e.type == SDL_EVENT_MOUSE_WHEEL ||
                      (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT)) &&
                     ui_ && !movie_ && (screen_ == Screen::Menu || ui_->inGame()) && enhancedOn("mouse")) {
                if (e.type == SDL_EVENT_MOUSE_WHEEL) {
                    if (e.wheel.y != 0) ui_->wheel(e.wheel.y > 0 ? -1 : 1);
                    continue;
                }
                bool click = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                if (!click && !(SDL_GetWindowFlags(window_) & SDL_WINDOW_INPUT_FOCUS)) continue;
                float mx, my;
                renderer_.windowToMenu(click ? e.button.x : e.motion.x, click ? e.button.y : e.motion.y, mx, my);
                ui_->mouse(mx, my, click);
            }
            if (!typedKey(e)) input_.handle(e, actions);
        }
        input_.poll(SDL_GetTicksNS(), actions);
        for (auto [mx, my] : input_.takeMenuTaps())  // a tap in the menus is a click
            if (ui_ && !movie_) ui_->mouse(mx, my, true);
            else if (movie_) endMovie();  // a tap skips a movie, like a button
        injectDebugKeys(actions);
        if (movie_) {
            for (const InputEvent& a : actions)
                // Skippable with green, red, Enter, Start, Esc (universal_mechanisms.md 1.1.1).
                if (a.down && (a.action == Action::Confirm || a.action == Action::Back || a.action == Action::Start || a.action == Action::Fret0 ||
                               a.action == Action::Fret1)) endMovie();
        } else {
            for (const InputEvent& a : actions) onAction(a);
        }
        actions.clear();

        renderer_.beginFrame({movie_ ? uint8_t(0) : uint8_t(12), movie_ ? uint8_t(0) : uint8_t(10), movie_ ? uint8_t(0) : uint8_t(16), 255});
        if (movie_) movieFrame();
        else frame();
        drawVersion();
        if (!movie_) drawTouchButtons();
        if (enhancedOn("fps_counter")) drawFpsCounter();
        drawBackendLabel();
        captureDebugScreenshot();
        renderer_.endFrame();
    }

    mixer_.close();
    input_.close();
    renderer_.shutdown();
    SDL_DestroyWindow(window_);
    SDL_Quit();
    if (restart_ && restartSlot) *restartSlot = campaign_ ? campaign_->slot() : 0;
    return 0;
}

}  // namespace

// Enhanced > Graphics / Audio backend > Restart Now (universal-menus.md):
// the App ends and starts again in the same process (in the launcher too: the
// module keeps running, so the launcher's window is handed over again), back
// on Enhanced Settings with the same profile.
int runApp(const Options& options) {
    Options o = options;
    for (;;) {
        int restartSlot = -1;
        const int r = App(o).run(&restartSlot);
        if (restartSlot < 0) return r;
        SDL_Log("restart: Enhanced Settings asked for a restart (the new backends)");
        // In the launcher the launcher starts the game again, as a new Play
        // (its controllers and window handed over again: in the module they
        // were lost, GDUL-028); on its own the game starts again from its start.
        if (const char* h = SDL_getenv("GD_LAUNCHER_HOSTED"); h && h[0] == '1') return 75;  // GD_GAME_EXIT_RESTART
        o = options;
        o.song.clear(), o.panel.clear(), o.viewScene.clear();
        o.startSlot = restartSlot;
    }
}

std::string startupGraphicsBackend() {
    if (!startupBackends().latched) {  // asked before App::run read the settings: read them now
        Json e = Json::object();
        if (std::ifstream in(enhancedPath()); in) {
            try {
                e = Json::parse(std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()));
            } catch (const std::exception&) {
                e = Json::object();
            }
        }
        migrateEnhanced(e);
        latchStartupBackends(e.type == Json::Type::Object ? e : Json::object());
    }
    return startupBackends().graphics;
}

std::string startupAudioBackend() {
    startupGraphicsBackend();  // latches both
    return startupBackends().audio;
}

namespace {
// The script's {mod a b} as Harmonix's Mod (#100, GD01-319): wrapped into
// [0, b); the store's {mod {+ itemIdx -1} n} on the first item gives n - 1.
int scriptModSelfTest() {
    Interp in;
    int failures = 0;
    const struct { const char* code; float want; bool real; } cases[] = {
        {"{mod -1 5}", 4, false}, {"{mod {+ 0 -1} 7}", 6, false}, {"{mod 7 5}", 2, false}, {"{mod -6 5}", 4, false},
        {"{mod -5 5}", 0, false}, {"{mod 0 5}", 0, false}, {"{mod 5.5 2}", 1.5f, true}, {"{mod -0.5 2}", 1.5f, true},
    };
    for (const auto& c : cases) {
        const DataNode tree = parseDtaText(c.code);
        const Value v = tree.children.empty() ? Value() : in.eval(tree.children[0]);
        const bool ok = std::fabs(v.number() - c.want) < 1e-4f && (v.type == Value::Type::Float) == c.real;
        if (!ok) std::printf("  FAIL script mod: %s = %g, want %g\n", c.code, double(v.number()), double(c.want)), ++failures;
    }
    std::printf("script mod: %d of %zu cases\n", int(std::size(cases)) - failures, std::size(cases));
    // The menus' held direction (#100, GD01-320): a release ends the
    // releasing player's, else the other's (Bind to moved the device).
    const int U = UiSystem::Up, D = UiSystem::Down;
    const struct { int h0, h1, button, player, want; } rel[] = {
        {U, -1, U, 0, 0}, {-1, U, U, 1, 1}, {U, -1, U, 1, 0}, {-1, D, D, 0, 1}, {U, D, D, 1, 1}, {U, U, U, 1, 1}, {U, -1, D, 0, -1}, {-1, -1, U, 0, -1},
    };
    int relFails = 0;
    for (const auto& r : rel)
        if (UiSystem::releasedHeldSlot(r.h0, r.h1, r.button, r.player) != r.want) ++relFails;
    std::printf("menu held release: %d of %zu cases\n", int(std::size(rel)) - relFails, std::size(rel));
    return failures + relFails;
}

// The universal controls' rules (universal_mechanisms.md 1.1.4 / 1.2.1),
// on the keyboard's default bindings: no double inputs where two controls
// share a key, none missed, the keyboard's Start selects in the menus, and
// 1.1.6 Enhanced Settings take the new values. Returns the failures.
int inputSelfTest() {
    int failures = 0, checks = 0;
    auto check = [&](bool ok, const char* what) {
        ++checks;
        if (!ok) ++failures, std::printf("input self-test FAILED: %s\n", what);
    };
    Input in;
    in.testMode();
    std::vector<InputEvent> out;
    auto key = [&](SDL_Keycode k, bool down) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.key = k, e.key.down = down, e.key.timestamp = SDL_GetTicksNS() + 200000000ull * uint64_t(checks + 1);
        in.handle(e, out);
    };
    auto count = [&](Action a, bool down) { return std::count_if(out.begin(), out.end(), [&](const InputEvent& e) { return e.action == a && e.down == down; }); };
    // Up: menu Up and Strum Up on one key: one Up and one strum, then one release each.
    key(SDLK_UP, true);
    check(count(Action::Up, true) == 1 && count(Action::Strum, true) == 1 && out.size() == 2, "Up arrow: Up and Strum once");
    out.clear();
    key(SDLK_UP, false);
    check(count(Action::Up, false) == 1 && count(Action::Strum, false) == 1 && out.size() == 2, "Up arrow released once");
    out.clear();
    // Enter: both Starts; in the menus one select from the Start key.
    key(SDLK_RETURN, true);
    check(out.size() == 1 && out[0].action == Action::Confirm && out[0].startKey, "Enter: one select (Start key)");
    out.clear();
    key(SDLK_RETURN, false);
    out.clear();
    // Green on 1 and F1: pressed once, released only when both are up.
    key(SDLK_1, true), key(SDLK_F1, true);
    check(count(Action::Fret0, true) == 1 && out.size() == 1, "1 + F1: green pressed once");
    out.clear();
    key(SDLK_1, false);
    check(out.empty(), "1 released, F1 held: green stays");
    key(SDLK_F1, false);
    check(count(Action::Fret0, false) == 1, "F1 released: green released");
    out.clear();
    // Multiple keyboards (wave 12): two physical keyboards; the second one,
    // bound to player 2, plays its own "1" as player 2's green while the
    // first keyboard's "1" stays player 1's.
    {
        in.testAddKeyboard(0x40000001u, "Test Keyboard A");
        in.testAddKeyboard(0x40000002u, "Test Keyboard B");
        bool listed = false;
        for (const Input::Device& d : in.devices()) listed = listed || d.id == "kbd:" + std::to_string(0x40000002u);
        check(listed, "two keyboards: each listed in Bind to");
        in.setPlayer("kbd:" + std::to_string(0x40000002u), 1);
        auto keyOn = [&](SDL_KeyboardID which, SDL_Keycode k, bool down) {
            SDL_Event e{};
            e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
            e.key.which = which, e.key.key = k, e.key.down = down;
            e.key.timestamp = SDL_GetTicksNS() + 200000000ull * uint64_t(checks + 1);
            in.handle(e, out);
        };
        out.clear();
        keyOn(0x40000002u, SDLK_1, true);
        check(out.size() == 1 && out[0].action == Action::Fret0 && out[0].player == 1, "keyboard B's 1: player 2's green");
        out.clear();
        keyOn(0x40000002u, SDLK_1, false);
        out.clear();
        keyOn(0x40000001u, SDLK_1, true);
        check(out.size() == 1 && out[0].action == Action::Fret0 && out[0].player == 0, "keyboard A's 1: player 1's green");
        keyOn(0x40000001u, SDLK_1, false);
        in.setPlayer("kbd:" + std::to_string(0x40000002u), -1);
        out.clear();
    }
    // Tab: Select, Select and the gyro trigger: Star Power once.
    key(SDLK_TAB, true);
    check(count(Action::StarPower, true) == 1 && out.size() == 1, "Tab: Star Power once");
    key(SDLK_TAB, false);
    out.clear();
    // Up held, then Down: each strum control strums (none missed).
    key(SDLK_UP, true), key(SDLK_DOWN, true);
    check(count(Action::Strum, true) == 2 && count(Action::Down, true) == 1, "Up then Down: two strums");
    key(SDLK_UP, false), key(SDLK_DOWN, false);
    check(count(Action::Strum, false) == 2 && count(Action::Up, false) == 1 && count(Action::Down, false) == 1, "both released");
    out.clear();
    // Esc and Backspace stay back; mouse buttons are no source kind at all.
    key(SDLK_BACKSPACE, true);
    check(count(Action::Back, true) == 1, "Backspace: back");
    key(SDLK_BACKSPACE, false);
    out.clear();
    // ---- Controls improvement Phase A (2026-11-24 audit): the calibrated
    // SDL->action layer, data-derived expected-vs-measured on the named
    // constants. The gameplay judgment layer is asserted unchanged at the end.
    {
        const int full = int(Input::kAxisFull);
        using K = Input::Source::Kind;
        // A1 axis-as-button: a half-deflected axis (~0.49, the OLD press point)
        // must NOT fire a fret; a full pull (~0.8) does; it releases at ~0.6.
        check(!Input::axisButtonActive(K::AxisPos, int(0.49f * full), false), "A1: half-pulled axis (0.49) does not press a fret");
        check(Input::axisButtonActive(K::AxisPos, int(0.80f * full), false), "A1: full-pulled axis (0.80) presses a fret");
        check(Input::axisButtonActive(K::AxisPos, int(0.70f * full), true), "A1: 0.70 while held stays pressed (hysteresis band)");
        check(!Input::axisButtonActive(K::AxisPos, int(0.60f * full), true), "A1: releases at 0.60 (below kAxisRelease)");
        check(!Input::axisButtonActive(K::AxisNeg, int(0.80f * full), false), "A1: a positive push does not press an AxisNeg binding");
        check(Input::kAxisPress == 0.75f && Input::kAxisRelease == 0.65f, "A1: press 0.75 / release 0.65 named constants");
    }
    {
        const int full = int(Input::kAxisFull);
        using K = Input::Source::Kind;
        // A2 tilt direction + the 3-frame hold on an axis-bound Gyro.
        check(Input::tiltPast(K::AxisPos, int(0.95f * full)), "A2: a near-full tilt one way is past the tilt threshold");
        check(!Input::tiltPast(K::AxisPos, -int(0.95f * full)), "A2: the same tilt the OTHER way is not (one direction)");
        check(!Input::tiltPast(K::AxisPos, int(0.70f * full)), "A2: a partial tilt (0.70) is not past the tilt threshold");
        int f = 0;
        check(!Input::tiltDeploy(true, f), "A2: a one-frame tilt does not deploy");
        check(!Input::tiltDeploy(false, f), "A2: a one-frame flick never deploys");
        f = 0;
        bool deployed = false;
        for (int i = 0; i < Input::kTiltHoldFrames; ++i) deployed = Input::tiltDeploy(true, f);
        check(deployed, "A2: a tilt held kTiltHoldFrames frames deploys Star Power");
        check(Input::tiltDeploy(true, f), "A2: it stays deployed while the tilt is held");
        check(!Input::tiltDeploy(false, f), "A2: releasing the tilt ends it");
        f = 0;
        bool any = false;
        for (int i = 0; i < 10; ++i) any = any || Input::tiltDeploy(false, f);
        check(!any, "A2: a wrong-direction tilt never deploys, however long");
        check(Input::kTiltHoldFrames == 3, "A2: the tilt hold default is 3 frames (GH3)");
    }
    {
        // A2: Select is instant (also shown by 'Tab: Star Power once' above), and
        // an empty Star Power meter never deploys - the SP-ready gate in the
        // judgment layer (player.cpp starPowerButton, untouched).
        Song jsong;
        Rules jrules;
        Player jp(jsong, Difficulty::Expert, jrules, ControllerMode::Guitar, false);
        jp.takeEvents();
        jp.starPowerButton(0.0f);
        check(jp.takeEvents().empty() && !jp.starPowerActive() && !jp.starPowerReady(), "A2: an empty Star Power meter never deploys");
        jp.setStarPower(1.0f);
        check(jp.starPowerReady() && !jp.starPowerActive(), "A2: a full meter is SP-ready (the gate opens)");
    }
    {
        // A5 whammy input-layer deadzone / action constants.
        check(Input::whammyDeadzone(0.05f) == 0.0f, "A5: below the 0.08 deadzone reads 0");
        check(Input::whammyDeadzone(Input::kWhammyDeadzone) == 0.0f, "A5: exactly at the deadzone reads 0");
        check(std::fabs(Input::whammyDeadzone(Input::kWhammyDeadzone + (1.0f - Input::kWhammyDeadzone) * 0.5f) - 0.5f) < 1e-4f, "A5: half past the deadzone reads 0.5");
        check(Input::kWhammyDeadzone == 0.08f && Input::kWhammyAction == 0.15f, "A5: deadzone 0.08 / action 0.15 named constants");
    }
    {
        // A4 menu strum debounce: two Up edges from one device within 52 ms
        // advance the menu once; past 52 ms, twice. (The Up arrow is MenuUp +
        // StrumUp, so a noisy strum bounces it.)
        auto keyAt = [&](SDL_Keycode kc, bool down, uint64_t ns) {
            SDL_Event e{};
            e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
            e.key.key = kc, e.key.down = down, e.key.timestamp = ns;
            in.handle(e, out);
        };
        const uint64_t base = SDL_GetTicksNS() + 60ull * 1000000000ull;  // safely after the earlier synthetic events
        out.clear();
        keyAt(SDLK_UP, true, base);
        keyAt(SDLK_UP, false, base + 5000000ull);
        keyAt(SDLK_UP, true, base + 40000000ull);  // bounce within 52 ms
        keyAt(SDLK_UP, false, base + 45000000ull);
        check(count(Action::Up, true) == 1, "A4: two strum edges within 52 ms advance the menu once");
        out.clear();
        const uint64_t base2 = base + 1000000000ull;
        keyAt(SDLK_UP, true, base2);
        keyAt(SDLK_UP, false, base2 + 5000000ull);
        keyAt(SDLK_UP, true, base2 + 65000000ull);  // past 52 ms
        keyAt(SDLK_UP, false, base2 + 70000000ull);
        check(count(Action::Up, true) == 2, "A4: two strum edges 65 ms apart advance the menu twice");
        out.clear();
    }
    {
        // Regression: the gameplay JUDGMENT layer (rules.h / player.cpp) is
        // untouched by this controls pass - its numbers must be unchanged.
        Rules r;
        check(r.slopMs == 100 && r.strumGraceMs == 60 && r.perfectMs == 30 && r.goodMs == 70, "judge: hit-window numbers unchanged (slop 100, grace 60, perfect 30, good 70)");
        check(r.spReadyLevel == 0.5f && r.spWhammyRate == 0.034f && r.spPhrase == 0.25f && r.spMultiplier == 2, "judge: Star Power numbers unchanged (ready 0.5, whammy 0.034, phrase 0.25, x2)");
        check(r.headPoints == 50 && r.tailPoints == 25, "judge: scoring numbers unchanged (head 50, tail 25)");
    }
    // 1.1.6 Enhanced Settings take the new values.
    Json old = Json::parse(R"({"bloom":"high","chromatic":true,"particles":false,"ssao":true,"more_lights":"subtle",)"
                           R"("light_dust":true,"ground_fog":"super","light_streaks":true,"bokeh":"regular","star_blur":"high","xinput":false,"rockband":true})");
    migrateEnhanced(old);
    check(old["bloom"].str() == "3x" && old["chromatic"].str() == "medium" && old["particles"].str() == "none" &&
              old["ssao"].str() == "medium" && old["more_lights"].str() == "1.5x" && old["light_dust"].str() == "1.5x" &&
              !old.has("ground_fog") && !old.has("light_streaks") && old["bokeh"].str() == "medium" && old["star_blur"].str() == "strong" &&
              !old.has("xinput") && !old.has("rockband"),
          "1.1.6 enhanced.json migrated");
    for (const auto& [k, v] : old.o)
        if (auto c = enhancedChoices().find(k); c != enhancedChoices().end()) check(v.type == Json::Type::String && c->second.count(v.s), "migrated value valid");
    // Wave 20261118 §4 (supersedes GDCORE-006 / GDALL-050): core graphics
    // everywhere — Vulkan on Win/Linux/Deck/Android, sdl3 on macOS; audio
    // miniaudio. No Mode button sets them; a value this build does not offer is
    // dropped at load.
#if defined(__APPLE__)
    const std::string wantGraphics = "sdl3";
#else
    const std::string wantGraphics = "vulkan";
#endif
    check(enhancedDefaults().at("graphics_backend").str() == wantGraphics && enhancedDefaults().at("audio_backend").str() == "miniaudio",
          ("backends default: graphics " + wantGraphics + ", audio miniaudio").c_str());
    {
        StartupBackends saved = startupBackends();
        latchStartupBackends(Json::object());
        check(startupBackends().graphics == wantGraphics, ("no saved backend: graphics " + wantGraphics).c_str());
        startupBackends() = saved;
    }
    // Wave 20261118 §4: an old file's local backends take the new core defaults
    // once (graphics -> wantGraphics, audio -> miniaudio); local picked in a
    // current file stays.
    Json mig = Json::parse(R"({"graphics_backend":"local","audio_backend":"local"})");
    migrateEnhanced(mig);
    check(mig["graphics_backend"].str() == wantGraphics && mig["audio_backend"].str() == "miniaudio" && mig["settings_version"].num() == kEnhancedVersion,
          ("old enhanced.json: local backends -> " + wantGraphics + " / miniaudio").c_str());
    migrateEnhanced(mig);
    check(mig["graphics_backend"].str() == wantGraphics, "migrated twice: same");
    mig = Json::parse(R"({"settings_version":3,"graphics_backend":"local"})");
    migrateEnhanced(mig);
    check(mig["graphics_backend"].str() == "local", "local picked in a current enhanced.json stays");
    for (const char* m : {"steam_deck", "original", "clean", "max_hd", "max_4k", "budget", "good_old_days"}) {
        auto p = enhancedPreset(m);
        check(!p.empty() && !p.count("graphics_backend") && !p.count("audio_backend"), "a mode keeps the backends");
    }
    check(!profileValues(true).count("graphics_backend") && !profileValues(false).count("audio_backend"), "the build profiles keep the backends");
    Json be = Json::parse(R"({"graphics_backend":"vulkan","audio_backend":"openal"})");
    migrateEnhanced(be);
    check(be["graphics_backend"].str() == "vulkan" && be["audio_backend"].str() == "openal", "offered backends kept");
    be = Json::parse(R"({"graphics_backend":"metal","audio_backend":true,"bloom":"2x"})");
    migrateEnhanced(be);
    check(!be.has("graphics_backend") && !be.has("audio_backend") && be["bloom"].str() == "2x", "unknown backends dropped");
#ifdef __APPLE__
    be = Json::parse(R"({"graphics_backend":"opengl3"})");
    migrateEnhanced(be);
    check(!be.has("graphics_backend"), "no OpenGL3 on macOS");
#endif
    std::printf(failures ? "input self-test: %d of %d checks failed\n" : "input self-test: all %d checks passed\n", failures ? failures : checks, checks);
    return failures;
}

// #77 (GD01-315): the guitar copy around a sustain followed at once by a
// different single note (the sustain running up to the next gem, as in about
// half of GH1's Expert sustains). The original's rule (FUN_00264018 ->
// UnmuteBeatMatchAudio_v18 0x265df0): letting the sustain go while time is
// left (`0.0 < remaining`) silences the guitar until the next hit; nothing
// else does. So: moving late (after the sustain's end) or strumming the next
// note while still holding never mutes; moving early mutes until the strum,
// as the original does. Returns the failures (0 when no such pair exists).
int sustainAudioSelfTest(const std::vector<SongInfo>& songs, GameData& data, const Rules& rules) {
    int failures = 0, checks = 0;
    auto check = [&](bool ok, const char* what) {
        ++checks;
        if (!ok) ++failures, std::printf("sustain audio self-test FAILED: %s\n", what);
    };
    for (const SongInfo& info : songs) {
        Song song = buildSong(parseMidi(data.read(info.midiPath)));
        const auto& gems = song.charts[3].gems;
        for (size_t i = 1; i + 1 < gems.size(); ++i) {
            const Gem &a = gems[i], &b = gems[i + 1];
            const float end = a.ms + a.durationMs;
            if (a.noSustain || a.fretCount() != 1 || b.fretCount() != 1 || b.hopo || a.frets == b.frets ||
                b.ms - end > 1 || b.ms - end < 0 || a.ms - gems[i - 1].ms < 200 || a.durationMs < 200)
                continue;
            const int fa = std::countr_zero(unsigned(a.frets)), fb = std::countr_zero(unsigned(b.frets));
            // move: when the hand goes from a's fret to b's; strum: b's strum.
            // `heldStrum`: strum b while a's fret is still down, then move.
            auto run = [&](float move, float strum, bool heldStrum, float& mutedMs) {
                Player p(song, Difficulty(3), rules, ControllerMode::Guitar, true);
                mutedMs = 0;
                bool moved = false, strummed = false;
                for (float t = a.ms - 100; t < b.ms + 150; t += 1) {
                    if (t == a.ms - 100) p.update(t);
                    if (t == a.ms - 2) p.fretDown(fa, t);
                    if (t == a.ms) p.strum(t);
                    if (heldStrum && !strummed && t >= strum) p.strum(t), strummed = true;
                    if (!moved && t >= move) {
                        if (fb > fa) p.fretDown(fb, t), p.fretUp(fa, t);
                        else p.fretUp(fa, t), p.fretDown(fb, t);
                        moved = true;
                    }
                    if (!heldStrum && !strummed && t >= strum) p.strum(t), strummed = true;
                    p.update(t);
                    if (t >= a.ms && !p.guitarAudible()) mutedMs += 1;
                }
                return p.gemHit(int(i)) && p.gemHit(int(i + 1));
            };
            float muted = 0;
            check(run(end + 3, b.ms + 8, false, muted) && muted == 0, "moved just after the sustain's end: never muted");
            check(run(end + 3, end + 3, false, muted) && muted == 0, "moved and strummed together just after the end: never muted");
            check(run(b.ms - 20, b.ms - 30, true, muted) && muted == 0, "strummed early while holding: never muted");
            check(run(b.ms - 30, b.ms - 30, false, muted) && muted == 0, "moved and strummed early together: never muted");
            check(run(end - 30, b.ms - 2, false, muted) && muted > 20 && muted < 40,
                  "let go 30 ms early: muted until the strum, as the original (_v18)");
            std::printf(failures ? "sustain audio self-test (%s gem %d): %d of %d checks failed\n"
                                 : "sustain audio self-test (%s gem %d): all %d checks passed\n",
                        info.id.c_str(), int(i), failures ? failures : checks, checks);
            return failures;
        }
    }
    std::printf("sustain audio self-test: no sustain running into a different note found\n");
    return 0;
}

// Enhanced > Accessibility > Easy Chords (GDALL-039): off (the default, as the
// original) a chord strummed with one of its frets misses; on, any part of it
// hits and scores as the whole chord, a fret outside it misses, and a held
// chord's sustain lasts while any of its frets is held.
// Require Strum (#98, GD01-326): a player made in the joypad mode (the menus'
// last device was a guitar's d-pad, the mouse or a gamepad) and played by a
// guitar with Require Strum on: a fret alone must not hit, a strum must;
// played by a device with it off, the fret alone hits.
int requireStrumSelfTest(const std::vector<SongInfo>& songs, GameData& data, const Rules& rules) {
    if (songs.empty()) return 0;
    Song song = buildSong(parseMidi(data.read(songs[0].midiPath)));
    const auto& gems = song.charts[3].gems;
    size_t i = 1;
    while (i + 1 < gems.size() && (gems[i].fretCount() != 1 || gems[i].hopo || gems[i].ms - gems[i - 1].ms < 300 || gems[i + 1].ms - gems[i].ms < 300)) ++i;
    if (i + 1 >= gems.size()) return std::printf("require strum self-test: no lone gem\n"), 1;
    const Gem& g = gems[i];
    const Action fret = Action(int(Action::Fret0) + std::countr_zero(unsigned(g.frets)));
    auto run = [&](ControllerMode device, bool strum) {
        Player p(song, Difficulty(3), rules, ControllerMode::Joypad, true);
        for (float t = g.ms - 200; t < g.ms + 250; t += 1) {
            if (t == g.ms - 20) {
                const InputEvent e{fret, true, 0, device, 0};
                followPlayMode(p, e);
                p.fretDown(fretOf(fret), t);
            }
            if (strum && t == g.ms) {
                const InputEvent e{Action::Strum, true, 0, device, 0};
                followPlayMode(p, e);
                p.strum(t);
            }
            p.update(t);
        }
        return p.gemHit(int(i));
    };
    const bool fretOnly = run(ControllerMode::Guitar, false), strummed = run(ControllerMode::Guitar, true), pad = run(ControllerMode::Joypad, false);
    const int failures = fretOnly + !strummed + !pad;
    std::printf("require strum: guitar fret alone %s, strummed %s, joypad fret alone %s: %s\n", fretOnly ? "hit" : "missed",
                strummed ? "hit" : "missed", pad ? "hit" : "missed", failures ? "FAILED" : "ok");
    return failures;
}

// #98 (GD01-322): lesson 3's second part, 8 pull-offs on tutorial206 (Easy):
// a guitar player holds each strummed note with the lower frets of the
// pull-offs after it, strums, and lifts one fret per pull-off; every HOPO gem
// must be hit without a strum (the Hopo event that counts in hopo_callback).
int pullOffSelfTest(const std::vector<SongInfo>& songs, GameData& data, const Rules& rules) {
    const SongInfo* info = nullptr;
    for (const SongInfo& s : songs)
        if (s.id == "tutorial206") info = &s;
    if (!info) return std::printf("pull-off self-test: no tutorial206\n"), 1;
    Song song = buildSong(parseMidi(data.read(info->midiPath)));
    const auto& gems = song.charts[0].gems;
    struct Ev { float t; int kind, fret; };  // kind 0 up, 1 down, 2 strum
    std::vector<Ev> evs;
    int pullOffs = 0;
    for (size_t i = 0; i < gems.size(); ++i) {
        const Gem& g = gems[i];
        if (g.fretCount() != 1) continue;
        const int f = std::countr_zero(unsigned(g.frets));
        const bool pull = g.hopo && i > 0 && gems[i - 1].fretCount() == 1 && gems[i - 1].frets > g.frets;
        if (pull) {
            ++pullOffs;
            evs.push_back({g.ms, 0, std::countr_zero(unsigned(gems[i - 1].frets))});
        } else if (g.hopo && i > 0) {
            evs.push_back({g.ms, 1, f});  // a hammer-on
        } else {
            uint32_t hold = g.frets;
            for (size_t j = i + 1; j < gems.size() && gems[j].hopo && gems[j].fretCount() == 1 && gems[j].frets < gems[j - 1].frets; ++j)
                hold |= gems[j].frets;
            for (int k = 0; k < 5; ++k) evs.push_back({g.ms - 40, (hold >> k & 1u) ? 1 : 0, k});
            evs.push_back({g.ms, 2, f});
        }
    }
    // Require Strum off (joypad mode, what 1.1.15's d-pad bug switched to, GD01-326): a lift never pulls off.
    auto play = [&](ControllerMode mode, int& hopos, int& hit) {
        Player p(song, Difficulty::Easy, rules, mode, true);
        p.setTutorialMode(true);
        hopos = 0, hit = 0;
        size_t e = 0;
        uint32_t held = 0;
        for (float t = gems.empty() ? 0 : gems.front().ms - 200; !gems.empty() && t < gems.back().ms + 500; t += 1) {
            for (; e < evs.size() && evs[e].t <= t; ++e) {
                const Ev& v = evs[e];
                if (v.kind == 2) p.strum(t);
                else if (v.kind == 1 && !(held >> v.fret & 1u)) p.fretDown(v.fret, t), held |= 1u << v.fret;
                else if (v.kind == 0 && (held >> v.fret & 1u)) p.fretUp(v.fret, t), held &= ~(1u << v.fret);
            }
            p.update(t);
            for (const PlayerEvent& ev : p.takeEvents()) hopos += ev.kind == PlayerEvent::Kind::Hopo;
        }
        for (size_t i = 0; i < gems.size(); ++i) hit += p.gemHit(int(i));
    };
    int hopos, hit, padHopos, padHit;
    play(ControllerMode::Guitar, hopos, hit);
    play(ControllerMode::Joypad, padHopos, padHit);
    const bool ok = pullOffs >= 8 && hopos >= pullOffs && hit == int(gems.size());
    std::printf("pull-off self-test: tutorial206 Easy %d gems, %d pull-offs; Require Strum on: %d hit without a strum, %d hit; "
                "off: %d, %d: %s\n", int(gems.size()), pullOffs, hopos, hit, padHopos, padHit, ok ? "ok" : "FAILED");
    return ok ? 0 : 1;
}

int easyChordsSelfTest(const std::vector<SongInfo>& songs, GameData& data, const Rules& rules) {
    int failures = 0, checks = 0;
    auto check = [&](bool ok, const char* what) {
        ++checks;
        if (!ok) ++failures, std::printf("easy chords self-test FAILED: %s\n", what);
    };
    for (const SongInfo& info : songs) {
        Song song = buildSong(parseMidi(data.read(info.midiPath)));
        const auto& gems = song.charts[3].gems;
        for (size_t i = 1; i + 1 < gems.size(); ++i) {
            const Gem& g = gems[i];
            if (g.fretCount() < 2 || g.fretCount() > 4 || g.hopo || g.ms - gems[i - 1].ms < 300 || gems[i + 1].ms - g.ms < 300)
                continue;
            const uint32_t outside = ~g.frets & 0x1fu;
            const int low = std::countr_zero(unsigned(g.frets)), out = std::countr_zero(unsigned(outside));
            // Holds `frets` from 20 ms before the gem, strums on it; returns hit and the score.
            auto run = [&](bool easy, uint32_t frets, int& score, float releaseMs = 0, uint32_t release = 0) {
                Player p(song, Difficulty(3), rules, ControllerMode::Guitar, true);
                p.setEasyChords(easy);
                for (float t = g.ms - 200; t < g.ms + 250; t += 1) {
                    if (t == g.ms - 20)
                        for (int f = 0; f < 5; ++f)
                            if (frets >> f & 1u) p.fretDown(f, t);
                    if (t == g.ms) p.strum(t);
                    if (release && t == releaseMs)
                        for (int f = 0; f < 5; ++f)
                            if (release >> f & 1u) p.fretUp(f, t);
                    p.update(t);
                }
                score = p.score();
                return p.gemHit(int(i));
            };
            int full = 0, part = 0, sc = 0;
            check(run(false, g.frets, full), "off: the whole chord hits");
            check(!run(false, 1u << low, sc), "off (default): one fret of the chord misses, as the original");
            check(run(true, g.frets, sc) && sc == full, "on: the whole chord hits as before");
            check(run(true, 1u << low, part) && part == full, "on: one fret of the chord hits, scored as the whole chord");
            check(!run(true, (1u << low) | (1u << out), sc), "on: a chord fret with a fret outside the chord misses");
            check(!run(true, 1u << out, sc), "on: a fret outside the chord misses");
            {
                // A joypad: the chord's first fret hits it; its next fret 30 ms later is no overstrum.
                Player p(song, Difficulty(3), rules, ControllerMode::Joypad, true);
                p.setEasyChords(true);
                const int second = std::countr_zero(unsigned(g.frets & ~(1u << low)));
                for (float t = g.ms - 200; t < g.ms + 250; t += 1) {
                    if (t == g.ms) p.fretDown(low, t);
                    if (t == g.ms + 30) p.fretDown(second, t);
                    p.update(t);
                }
                check(p.gemHit(int(i)) && p.missCount() == 0, "on, joypad: one fret hits the chord, its next fret is no overstrum");
            }
            if (g.durationMs >= 200 && !g.noSustain) {
                int both = 0, one = 0, offOne = 0;
                run(true, g.frets, both);
                run(true, g.frets, one, g.ms + 50, g.frets & ~(1u << low));
                run(false, g.frets, offOne, g.ms + 50, g.frets & ~(1u << low));
                check(one == both && offOne < both, "on: the sustain holds on one of its frets (off: it ends)");
            }
            std::printf(failures ? "easy chords self-test (%s gem %d): %d of %d checks failed\n"
                                 : "easy chords self-test (%s gem %d): all %d checks passed\n",
                        info.id.c_str(), int(i), failures ? failures : checks, checks);
            return failures;
        }
    }
    std::printf("easy chords self-test FAILED: no chord found\n");
    return 1;
}
}  // namespace

// GD01-323 (#79): the intro movie's sound, decoded as App::startMovie /
// movieFrame feed it, paced at real time (60 frames a second): the PCM must
// have no jump between samples far above the movie's own, and the queue
// must never run dry (the device eats 48000 frames a second from the first
// push; a lead under one device period, kMinLead, is silence: a pop).
// GD01_MOVIE_WAV=<file> writes the decoded PCM as it was queued.
static int movieSelfTest(const GameData& data) {
    const std::string path = "videos/ghintro.pss";
    if (!data.exists(path)) return std::printf("movie: %s not on the disc, skipped\n", path.c_str()), 0;
    uint64_t pos = 0;
    PssMovie pss([&](uint8_t* dst, size_t n) {
        size_t got = data.readRange(path, pos, dst, n);
        pos += got;
        return got;
    });
    pss.prefetchAudio(24000);
    std::vector<int16_t> pcm;
    constexpr double kTick = 1.0 / 60, kMinLead = 2048;  // SDL's WASAPI / Pulse periods are 480..1024 frames
    double minLead = 1e30, minLeadAt = 0;
    size_t next = 0;
    bool ended = false;
    for (int k = 0; !ended; ++k) {
        const double elapsed = k * kTick;
        pss.demuxAudioUntil(uint64_t((elapsed + kMovieLead) * PssMovie::kAudioRate));  // as movieFrame
        pss.takeAudio(pcm);
        const double lead = double(pcm.size() / 2) - elapsed * PssMovie::kAudioRate;
        if (lead < minLead && !pss.ended()) minLead = lead, minLeadAt = elapsed;
        const uint64_t target = uint64_t(elapsed * PssMovie::kFrameRate);
        while (next <= target)
            if (!pss.nextFrame()) {
                ended = true;
                break;
            } else
                ++next;
    }
    pss.takeAudio(pcm);
    // Sample jumps: the largest per channel, against the movie's typical (99.9th percentile) step.
    int worst = 0;
    size_t worstAt = 0;
    std::vector<int> steps;
    steps.reserve(pcm.size());
    for (size_t i = 2; i < pcm.size(); ++i) {
        const int d = std::abs(int(pcm[i]) - int(pcm[i - 2]));
        steps.push_back(d);
        if (d > worst) worst = d, worstAt = i / 2;
    }
    // Steps across the 0x200-byte L / R blocks' edges (every 256 frames) against the rest: a block
    // edge decoded wrong (dropped, repeated or swapped samples) shows as larger steps there.
    double edge = 0, inner = 0;
    size_t edges = 0, inners = 0;
    for (size_t i = 2; i < pcm.size(); ++i)
        if ((i / 2) % 256 == 0) edge += steps[i - 2], ++edges;
        else inner += steps[i - 2], ++inners;
    edge /= double(std::max<size_t>(edges, 1)), inner /= double(std::max<size_t>(inners, 1));
    std::printf("movie: mean step at block edges %.0f, elsewhere %.0f\n", edge, inner);
    std::vector<int> sorted = steps;
    std::nth_element(sorted.begin(), sorted.begin() + ptrdiff_t(sorted.size() * 999 / 1000), sorted.end());
    const int p999 = sorted.empty() ? 0 : sorted[sorted.size() * 999 / 1000];
    std::printf("movie: %s %zu pictures, %.2f s of sound; min queue lead %.0f frames (%.1f ms) at %.2f s; largest step %d at %.3f s "
                "(99.9%% of steps under %d)\n",
                path.c_str(), next, double(pcm.size() / 2) / PssMovie::kAudioRate, minLead, minLead * 1000 / PssMovie::kAudioRate, minLeadAt,
                worst, double(worstAt) / PssMovie::kAudioRate, p999);
    if (const char* wav = SDL_getenv("GD01_MOVIE_WAV")) {
        if (FILE* f = std::fopen(wav, "wb")) {
            auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
            auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
            const uint32_t bytes = uint32_t(pcm.size() * 2);
            std::fwrite("RIFF", 1, 4, f), u32(36 + bytes), std::fwrite("WAVEfmt ", 1, 8, f), u32(16), u16(1), u16(2), u32(PssMovie::kAudioRate),
                u32(PssMovie::kAudioRate * 4), u16(4), u16(16), std::fwrite("data", 1, 4, f), u32(bytes);
            std::fwrite(pcm.data(), 2, pcm.size(), f);
            std::fclose(f);
        }
    }
    bool bad = false;
    if (minLead < kMinLead) bad = true, std::fprintf(stderr, "movie: the sound queue runs under %.0f frames (%.0f)\n", kMinLead, minLead);
    if (edge > inner * 1.5) bad = true, std::fprintf(stderr, "movie: steps at the block edges %.0f vs %.0f elsewhere\n", edge, inner);
    if (worst > std::max(16384, p999 * 4)) bad = true, std::fprintf(stderr, "movie: a sample jump of %d at %.3f s\n", worst, double(worstAt) / PssMovie::kAudioRate);
    return bad ? 1 : 0;
}

// GD01-322 (#98): the lessons' end dim (tut_script's tut_screen_dim.view)
// was made for the PS2's 4:3 screen: through the panel camera on the 16:9
// screen it spans only the middle; widened as PanelObj::draw does, it must
// reach both edges (menu units 0..1280).
static int tutorialDimSelfTest(const GameData& data) {
    const std::string path = "ghui/tut_script.gh";
    if (!data.exists(path)) return std::printf("tutorial dim: %s not on the disc, skipped\n", path.c_str()), 0;
    Scene sc(data.read(path));
    const SceneObject* cam = nullptr;
    for (const SceneObject& o : sc.objects())
        if (o.cam && !cam) cam = &o;
    if (!cam || !sc.find("tut_screen_dim.view")) return std::fprintf(stderr, "tutorial dim: no camera or tut_screen_dim.view\n"), 1;
    const CamObj& c = *cam->cam;
    const float fovY = 2.0f * std::atan(std::tan(c.fov * 0.5f) / (4.0f / 3.0f));  // as Panel::viewProj
    const Mat4 vp = Mat4::perspective(fovY, kScreenW / kScreenH, c.nearPlane, c.farPlane) * Mat4::cameraView(c.trans.world.rot, c.trans.world.pos);
    float x0 = 1e30f, x1 = -1e30f;
    std::vector<std::string> todo{"tut_screen_dim.view"};
    while (!todo.empty()) {
        const SceneObject* o = sc.find(todo.back());
        todo.pop_back();
        if (!o) continue;
        if (const Drawable* d = o->drawable()) todo.insert(todo.end(), d->draws.begin(), d->draws.end());
        if (!o->mesh) continue;
        const Mat4 m = vp * Mat4::fromRowXfm(o->mesh->trans.world.rot, o->mesh->trans.world.pos);
        for (const MeshVertex& v : o->mesh->verts) {
            const float cx = m.m[0] * v.pos[0] + m.m[4] * v.pos[1] + m.m[8] * v.pos[2] + m.m[12];
            const float cw = m.m[3] * v.pos[0] + m.m[7] * v.pos[1] + m.m[11] * v.pos[2] + m.m[15];
            if (cw <= 1e-6f) continue;
            x0 = std::min(x0, cx / cw), x1 = std::max(x1, cx / cw);
        }
    }
    const float k = (16.0f / 9.0f) / (4.0f / 3.0f);
    auto px = [](float ndc) { return (ndc + 1) * 0.5f * kScreenW; };
    std::printf("tutorial dim: spans x %.0f..%.0f of 1280 as drawn on the PS2's 4:3, %.0f..%.0f widened\n", px(x0), px(x1), px(x0 * k), px(x1 * k));
    return px(x0 * k) <= 1 && px(x1 * k) >= kScreenW - 1 ? 0 : (std::fprintf(stderr, "tutorial dim: does not cover the screen\n"), 1);
}

// GD01-322 (#98): the help bar's rounded boxes (help_box_* in
// resources.rnd_ps2) are drawn blended with smooth edges: a texel left
// transparent with a light colour bleeds into the edge as a light fringe
// once the texture is filtered. Their transparent texels next to drawn ones
// must carry the drawn texels' colour (as uploaded, bleedTransparent).
static int helpBoxEdgeSelfTest(const GameData& data) {
    Scene sc(data.read("ghui/gen/resources.rnd_ps2"));
    int bad = 0;
    std::set<std::string> seen;
    for (const SceneObject& o : sc.objects()) {
        if (!o.mesh || o.name.rfind("help_box_", 0) != 0) continue;
        const SceneObject* m = sc.find(o.mesh->mat);
        if (!m || !m->mat || m->mat->stages.empty() || !seen.insert(m->mat->stages[0].tex).second) continue;
        const SceneObject* t = sc.find(m->mat->stages[0].tex);
        if (!t || !t->tex || t->tex->image.width == 0) continue;
        for (int pass = 0; pass < 2; ++pass) {
            Image img = t->tex->image;
            if (pass) bleedTransparent(img);
            // The largest luminance step a filtered edge texel can show: a transparent
            // texel's colour against its drawn neighbour's, over all such pairs.
            int worst = 0, w = img.width, h = img.height;
            auto px = [&](int x, int y) { return &img.rgba[(size_t(y) * size_t(w) + size_t(x)) * 4]; };
            auto lum = [](const uint8_t* p) { return (p[0] * 3 + p[1] * 6 + p[2]) / 10; };
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    const uint8_t* p = px(x, y);
                    if (p[3] != 0) continue;
                    for (auto [dx, dy] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                        const int nx = x + dx, ny = y + dy;
                        if (nx < 0 || ny < 0 || nx >= w || ny >= h || px(nx, ny)[3] == 0) continue;
                        worst = std::max(worst, lum(p) - lum(px(nx, ny)));
                    }
                }
            std::printf("help box %s (%dx%d): edge fringe %d (%s)\n", m->mat->stages[0].tex.c_str(), w, h, worst, pass ? "as uploaded" : "as on the disc");
            if (pass && worst > 8) ++bad;
        }
    }
    if (bad) std::fprintf(stderr, "help box: %d texture(s) with a light fringe\n", bad);
    return bad ? 1 : 0;
}

// GDALL-053 / 054: Enhanced > Song Speed and Track Speed. The stretcher
// keeps the pitch and length / tempo; a song at 150 % played on a clock at
// 1.5 x real time ends at its length / 1.5 with every gem hit by autoplay
// (the frames 16.7 ms of real time apart); above 100 % the hit window grows
// (125 ms late hits at 150 %, not at 100 %); a song not at 100 % saves no
// record; the panel takes every value of speed_options.h.
int songSpeedSelfTest(const std::vector<SongInfo>& songs, GameData& data, const Rules& rules) {
    namespace sp = gd::core::speed;
    int failures = 0;
    auto check = [&](const char* what, bool ok) {
        std::printf("song speed: %s%s\n", what, ok ? "" : " FAILED");
        failures += !ok;
    };
    // The stretcher on a 10 s, 440 Hz tone: 50 %, 150 % and 200 %.
    for (double tempo : {0.5, 1.5, 2.0}) {
        gd::core::audio::TimeStretch ts;
        ts.reset(2, 44100);
        ts.setTempo(tempo);
        const int64_t n = 441000;
        int64_t src = 0, endOut = -1, out = 0, crossings = 0, from = -1, to = 0;
        double energy = 0;
        std::vector<float> l(512), r(512);
        float* o[2] = {l.data(), r.data()};
        float last = 0;
        while (out < int64_t(double(n) / tempo) + 22050) {
            ts.process(o, 512, [&](float* const* d, int want) {
                const int got = int(std::min<int64_t>(want, n - src));
                for (int i = 0; i < got; ++i) d[0][i] = d[1][i] = 0.5f * float(std::sin(2 * 3.14159265358979 * 440 * double(src + i) / 44100));
                src += got;
                if (got == 0 && endOut < 0) endOut = out;
                return got;
            });
            for (int i = 0; i < 512; ++i) {
                const int64_t k = out + i;
                if (k >= 44100 && k < int64_t(double(n) / tempo) - 44100) {
                    if (from < 0) from = k;
                    crossings += (last < 0) != (l[size_t(i)] < 0), to = k, energy += double(l[size_t(i)]) * l[size_t(i)];
                }
                last = l[size_t(i)];
            }
            out += 512;
        }
        const double hz = double(crossings) / 2 / (double(to - from) / 44100), rms = std::sqrt(energy / double(to - from));
        const double len = double(endOut) / 44100, want = 10.0 / tempo;
        char what[200];
        std::snprintf(what, sizeof what, "%.0f %%: a 10 s tone lasts %.2f s (want %.2f), %.1f Hz (440), level %.3f (0.354)", tempo * 100,
                      len, want, hz, rms);
        check(what, std::abs(len - want) < 0.15 && std::abs(hz - 440) < 2 && std::abs(rms - 0.3536) < 0.01);
    }
    // A chart at 150 % and 200 %: every gem hit on the song clock (1.5 x real time).
    for (const SongInfo& info : songs) {
        Song song = buildSong(parseMidi(data.read(info.midiPath)));
        for (double speed : {1.5, 2.0}) {
            Rules play = rules;
            play.slopMs = sp::slopMs(rules.slopMs, speed);
            Player p(song, Difficulty::Expert, play, ControllerMode::Guitar, true);
            Autoplay bot(p.chart());
            double real = -1000, endReal = -1;
            for (;; real += 1000.0 / 60) {
                const float t = float(real * speed);
                bot.feed(p, t), p.update(t);
                if (endReal < 0 && t >= song.endMs) endReal = real;
                if (t > song.endMs + 2000) break;
            }
            const int total = int(p.chart().gems.size());
            char what[200];
            std::snprintf(what, sizeof what, "%s at %.0f %%: %d/%d hit, ends at %.0f ms real (length %.0f / %.1f = %.0f)", info.id.c_str(),
                          speed * 100, p.notesHit(), total, endReal, double(song.endMs), speed, double(song.endMs) / speed);
            check(what, p.notesHit() == total && std::abs(endReal - double(song.endMs) / speed) <= 1000.0 / 60);
        }
        auto lateHits = [&](const Rules& rr) {
            Player p(song, Difficulty::Easy, rr, ControllerMode::Guitar, true);
            // Every gem strummed 25 ms after the slop, when GH1 passes a gem at 100 % (the pass deadline: gem + slop).
            Chart late = p.chart();
            for (Gem& g : late.gems) g.ms += rules.slopMs + 25;
            Autoplay bot(late, -1, false);
            for (float t = -1000; t < song.endMs + 5000; t += 4) bot.feed(p, t), p.update(t);
            // Only the gems 600 ms or more from their neighbours (a late strum near the next gem goes to it).
            const auto& gs = p.chart().gems;
            int hit = 0, alone = 0;
            for (size_t i = 0; i < gs.size(); ++i)
                if ((i == 0 || gs[i].ms - gs[i - 1].ms >= 600) && (i + 1 == gs.size() || gs[i + 1].ms - gs[i].ms >= 600))
                    ++alone, hit += p.gemHit(int(i));
            return std::make_pair(hit, alone);
        };
        Rules wide = rules;
        wide.slopMs = sp::slopMs(rules.slopMs, 1.5);
        const auto [hitWide, total] = lateHits(wide);
        const int hitNormal = lateHits(rules).first;
        char what[200];
        std::snprintf(what, sizeof what, "hit window %.0f ms at 150 %% (%.0f at 100 %%, %.0f at 50 %%): Easy played %.0f ms late, %d/%d lone gems hit, at 100 %% %d",
                      double(wide.slopMs), double(rules.slopMs), double(sp::slopMs(rules.slopMs, 0.5)), double(rules.slopMs + 25), hitWide, total, hitNormal);
        // The late presses near the next gem go to it (the nearest gem), so not all: at least 85 %, against none.
        check(what, total > 0 && hitWide == total && hitNormal == 0 && sp::slopMs(rules.slopMs, 0.5) == rules.slopMs);
        break;
    }
    check("records saved only at 100 % (50 / 150 / 200 % are practice)",
          sp::savesRecords(sp::songSpeed("100")) && !sp::savesRecords(sp::songSpeed("50")) && !sp::savesRecords(sp::songSpeed("150")) &&
              !sp::savesRecords(sp::songSpeed("200")) && sp::songSpeed("bogus") == 1.0);
    check("track speed: Expert 1.4 x 2 / 1.5 = 1.87; 1 x 1 / 1 = 1",
          std::abs(sp::scrollSpeed(1.4f, sp::trackSpeedFactor("2"), 1.5) - 1.8667f) < 1e-3f && sp::scrollSpeed(1, 1, 1) == 1.0f);
    const auto& ch = enhancedChoices();
    bool panel = enhancedDefaults().at("song_speed").str() == sp::kSongSpeedDefault && enhancedDefaults().at("track_speed").str() == sp::kTrackSpeedDefault;
    for (const char* v : sp::kSongSpeeds) panel = panel && ch.at("song_speed").count(v);
    for (const char* v : sp::kTrackSpeeds) panel = panel && ch.at("track_speed").count(v);
    check("the Enhanced panel takes every Song / Track Speed value, defaults 100 % and 1x", panel);
    return failures;
}

int runSelfTest(const Options& options) {
    std::string path = options.dataPath.empty() ? loadRememberedPath() : options.dataPath;
    if (inputSelfTest()) return 1;
    if (scriptModSelfTest()) return 1;
    try {
        GameData data(path);
        if (SDL_getenv("GD01_MOVIE_ONLY")) return movieSelfTest(data) | tutorialDimSelfTest(data) | helpBoxEdgeSelfTest(data);  // GD01_MOVIE_ONLY=1: these checks alone
        const int movieFailed = movieSelfTest(data) | tutorialDimSelfTest(data) | helpBoxEdgeSelfTest(data);
        Rules rules = loadRules(data);
        auto songs = loadSongs(data);
        std::printf("%u songs in %s; slop %.0f ms, head %d, tail %d\n", unsigned(songs.size()), data.description().c_str(),
                    rules.slopMs, rules.headPoints, rules.tailPoints);
        if (sustainAudioSelfTest(songs, data, rules)) return 1;
        if (easyChordsSelfTest(songs, data, rules)) return 1;
        if (requireStrumSelfTest(songs, data, rules)) return 1;
        if (pullOffSelfTest(songs, data, rules)) return 1;
        if (songSpeedSelfTest(songs, data, rules)) return 1;
        int failures = 0, hopos = 0;
        for (const SongInfo& info : songs) {
            Song song = buildSong(parseMidi(data.read(info.midiPath)));
            std::printf("%-26s", info.id.c_str());
            for (int d = 0; d < kDifficultyCount; ++d) {
                // Every gem strummed, then HOPOs hammered on / pulled off.
                Player s(song, static_cast<Difficulty>(d), rules, ControllerMode::Guitar, false);
                Player p(song, static_cast<Difficulty>(d), rules, ControllerMode::Guitar, false);
                Autoplay strummer(s.chart(), -1, false), bot(p.chart());
                for (float t = -1000; t < song.endMs + 5000; t += 4) {
                    strummer.feed(s, t), bot.feed(p, t);
                    s.update(t), p.update(t);
                    for (const PlayerEvent& e : p.takeEvents()) hopos += e.kind == PlayerEvent::Kind::Hopo;
                    s.takeEvents();
                }
                int total = static_cast<int>(p.chart().gems.size());
                bool ok = p.notesHit() == total && !p.failed() && s.notesHit() == total && !s.failed();
                if (s.notesHit() != total) std::fprintf(stderr, "  strummed only: %d/%d\n", s.notesHit(), total);
                failures += !ok;
                std::printf("  %c%4d/%-4d %7d", difficultyName(static_cast<Difficulty>(d))[0], p.notesHit(), total, p.score());
                if (!ok) {
                    std::printf("!");
                    const auto& gems = p.chart().gems;
                    for (int i = 0; i < total; ++i) {
                        if (p.gemHit(i)) continue;
                        std::fprintf(stderr, "  missed %s %s gem %d at %.1f ms, frets %02x%s, gap %.1f ms\n",
                                     info.id.c_str(), difficultyName(static_cast<Difficulty>(d)), i, gems[i].ms,
                                     gems[i].frets, gems[i].hopo ? " hopo" : "", i ? gems[i].ms - gems[i - 1].ms : 0.0f);
                    }
                }
            }
            std::printf("\n");
        }
        std::printf("%d gems hit as hammer-ons / pull-offs\n", hopos);
        std::printf(failures ? "%d chart(s) not fully hit\n" : "all charts fully hit\n", failures);
        return failures || movieFailed ? 1 : 0;
    } catch (const std::exception& ex) {
        std::fprintf(stderr, "self-test failed: %s\n", ex.what());
        return 2;
    }
}

int runShaderTest() {
    // A hidden window: only the GL context is needed. No game data.
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "shader test: cannot start video: %s\n", SDL_GetError());
        return 2;
    }
    const bool gles = setGlAttributes();
    SDL_Window* window = SDL_CreateWindow(kAppTitle, 320, 180, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    Renderer renderer;
    std::string error;
    if (!window || !renderer.init(window, error)) {
        std::fprintf(stderr, "shader test: no OpenGL%s context: %s\n", gles ? " ES" : "", window ? error.c_str() : SDL_GetError());
        if (window) SDL_DestroyWindow(window);
        SDL_Quit();
        return 2;
    }
    int programs = 0;
    std::vector<std::string> failed = renderer.compileAllShaders(programs);
    std::printf("%s: %s\n", gles ? "OpenGL ES" : "OpenGL", renderer.gpuName().c_str());
    for (const std::string& name : failed) std::printf("  FAILED: %s (the compiler's message is above)\n", name.c_str());
    if (failed.empty()) std::printf("all %d shader programs compiled\n", programs);
    else std::printf("%d of %d shader programs failed\n", int(failed.size()), programs);
    // GPU objects are freed (#100, GD01-321): made, freed (twice: nothing
    // more), drawn freed (skipped), back to the count before. On local and,
    // since W12F-10 (#172), on a core backend (opengl3 on this window; Vulkan
    // kept every venue until it ran out of memory): render targets too.
    auto gpuObjects = [](Renderer& r) {
        const int t0 = r.liveTextures(), m0 = r.liveMeshes();
        const size_t b0 = r.liveBytes();
        Image img;
        img.width = img.height = 4, img.rgba.assign(4 * 4 * 4, 255);
        const std::vector<Vertex> quad{{0, 0, 0, 0, 0, 255, 255, 255, 255}, {1, 0, 0, 1, 0, 255, 255, 255, 255}, {1, 1, 0, 1, 1, 255, 255, 255, 255}};
        const std::vector<uint32_t> idx{0, 1, 2};
        std::vector<int> ts, ms;
        for (int k = 0; k < 8; ++k) ts.push_back(r.createTexture(img)), ms.push_back(r.createMesh(quad, idx));
        for (int k = 0; k < 2; ++k) ts.push_back(r.createRenderTarget(128, 256));
        const bool made = r.liveTextures() == t0 + 10 && r.liveMeshes() == m0 + 8 && std::find(ts.begin(), ts.end(), 0) == ts.end();
        for (int pass = 0; pass < 2; ++pass)
            for (size_t k = 0; k < ts.size(); ++k) {
                r.deleteTexture(ts[k]);
                if (k < ms.size()) r.deleteMesh(ms[k]);
            }
        r.deleteTexture(0), r.deleteMesh(0);
        Renderer::RenderState st;
        Mat4 id;
        r.drawMesh(ms[0], id.m.data(), st);
        r.updateMesh(ms[0], quad, idx);
        r.updateTexture(ts[0], img);
        const bool freed = r.liveTextures() == t0 && r.liveMeshes() == m0 && r.liveBytes() == b0;
        std::printf("gpu objects (%s): %d / %d live before, +10 / +8 made: %s, freed: %s (%d / %d)\n", r.backend().c_str(), t0, m0,
                    made ? "yes" : "NO", freed ? "yes" : "NO", r.liveTextures(), r.liveMeshes());
        return int(!made) + int(!freed);
    };
    int gpuFails = 0;
    if (renderer.backend() == "local") gpuFails += gpuObjects(renderer);
    renderer.shutdown();
    renderer.deleteTexture(1), renderer.deleteMesh(1);  // after shutdown: nothing
    if (!gles) {
        Renderer core;
        core.setBackend("opengl3");
        std::string why;
        if (core.init(window, why) && core.backend() == "opengl3") {
            gpuFails += gpuObjects(core);
            core.shutdown();
            core.deleteTexture(1), core.deleteMesh(1);
        } else {
            std::printf("gpu objects (opengl3): skipped, the backend did not start (%s)\n", why.c_str());
        }
    }
    SDL_DestroyWindow(window);
    SDL_Quit();
    return failed.empty() && !gpuFails ? 0 : 1;
}

int runSceneTest(const Options& options) {
    std::string path = options.dataPath.empty() ? loadRememberedPath() : options.dataPath;
    try {
        GameData data(path);
        int files = 0, objects = 0, failed = 0;
        std::map<std::string, int> decoded;
        for (const std::string& p : data.paths()) {
            bool rnd = p.size() >= 8 && p.compare(p.size() - 8, 8, ".rnd_ps2") == 0;
            bool gh = p.size() >= 3 && p.compare(p.size() - 3, 3, ".gh") == 0;
            if (!rnd && !gh) continue;
            ++files;
            try {
                Scene scene(data.read(p));
                for (const auto& o : scene.objects()) {
                    ++objects;
                    if (o.tex || o.mat || o.mesh || o.view || o.cam || o.environment || o.light || o.multiMesh || o.anim ||
                        o.font || o.text || o.ui)
                        ++decoded[o.type];
                }
                failed += scene.undecoded();
            } catch (const std::exception& ex) {
                std::fprintf(stderr, "%s: %s\n", p.c_str(), ex.what());
                ++failed;
            }
        }
        std::printf("%d scene files, %d objects\n", files, objects);
        for (const auto& [type, n] : decoded) std::printf("  %-10s %6d decoded\n", type.c_str(), n);
        std::printf("  %d objects not decoded (classes without a C++ decoder, or errors above)\n", failed);
        return 0;
    } catch (const std::exception& ex) {
        std::fprintf(stderr, "scene test failed: %s\n", ex.what());
        return 2;
    }
}
