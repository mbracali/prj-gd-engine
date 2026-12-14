// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "app.h"
#include "data/band.h"
#include "data/pak.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <future>
#include <cmath>
#include <filesystem>
#include <exception>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "app_ids.h"
#include "gd/core/render/screen_fit.h"
#include "audio/audio_device.h"
#include "audio/mixer.h"
#include "data/disc.h"
#include "data/qbkey.h"
#include "devaids/perf.h"
#include "game/song_db.h"
#include "script/globals.h"
#include "render/hud_probe.h"
#include "script/vm.h"
#include "tests/walk.h"
#include "ui/front_end.h"
#include "ui/glitches.h"
#include "ui/port_screens.h"
#include "ui/port_settings.h"
#include "data/json.h"
#include "game/save.h"
#include "ui/song_hooks.h"
#include "ui/song_preview.h"
#include "ui/song_screen.h"
#include "video/movie_player.h"
#include "devaids/menu_keys.h"
#include "devaids/screenshot.h"
#include "input/input.h"
#include "platform/app_icon.h"
#include "platform/disc_picker.h"
#include "platform/paths.h"
#include "render/canvas.h"
#include "render/core_backend.h"
#include "render/venue_stage.h"
#include "ui/port_draw.h"
#include "game/chart.h"
#include <array>
#include <initializer_list>
#include "render/texture_cache.h"
#include "script/vm.h"

// The program's window and main loop. M0 (kickoff): the platform shell
// only: the window, the disc (picked, remembered, opened), input, audio
// device, screenshots and scripted keys. GH3's own front end comes from its
// scripts (M3, script/ and ui/); until then the window shows the disc's
// status. Nothing here is GH3 behaviour yet.
namespace {

constexpr uint64_t kMinFrameNs = 4'000'000;  // ~250 fps cap without vsync (offscreen tests)

bool envOn(const char* name) {
    const char* v = SDL_getenv(name);
    return v && *v && std::string(v) != "0";
}

// Enhanced > Graphics / Audio Backend as this start of the game uses them
// (startupGraphicsBackend / startupAudioBackend in app.h): read from
// enhanced.json once, at the start of App::run (each restart reads it again).
struct StartupBackends {
    bool latched = false;
    std::string graphics = enhancedDefault("graphics_backend"), audio = "local";  // GDALL-050: Vulkan on Windows / Linux
};
StartupBackends& startupBackends() {
    static StartupBackends b;
    return b;
}
// The settings folder's enhanced.json (`dir`; "" : none, both local), as
// EnhancedStore loads it: a value this build cannot offer is dropped.
void latchStartupBackends(const std::string& dir) {
    StartupBackends& b = startupBackends();
    b = StartupBackends{};
    b.latched = true;
    if (dir.empty()) return;
    EnhancedStore st;
    st.load(dir);
    b.graphics = st.get("graphics_backend"), b.audio = st.get("audio_backend");
    if (b.graphics.empty()) b.graphics = enhancedDefault("graphics_backend");
    if (b.audio.empty()) b.audio = "local";
}
// GD06_AUDIO_BACKEND=<id> (development aid; the walks on each backend) over the latched one.
std::string audioBackendAsked() {
    if (const char* v = SDL_getenv("GD06_AUDIO_BACKEND"); v && *v) return v;
    return startupBackends().audio;
}

class App : public WalkHost {
public:
    explicit App(const Options& o) : options_(o) {}
    int run();
    bool restartAsked() const { return restart_; }

    // WalkHost (the port's walks).
    void walkMouse(float x, float y, int button) override { menuMouse(x, y, button); }
    void walkKey(int keycode) override;
    PortScreens* walkPorts() override { return ports_.get(); }
    Input& walkInput() override { return input_; }
    std::string walkSaveDir() override { return saveDir_; }
    std::string walkEnhanced(const std::string& key) override { return enhanced_.get(key); }
    void walkSetEnhanced(const std::string& key, const std::string& value) override { enhanced_.set(key, value), applyEnhanced(key); }
    void walkWindowSize(int w, int h) override;
    std::string walkScreenFit(const std::string& mode) override;
    int walkSongError() override { return songError_.stage; }
    std::vector<HudElement> walkHudElements(bool& probed) override;

private:
    bool loadData(const std::string& path);
    void handleEvent(const SDL_Event& e);
    void frame();
    void songEvent(const InputEvent& ev);
    // The song's numbers for GH3's end-of-song scripts (playerN_status).
    FrontEnd::SongResult songResult() const;
    // -- the port's own screens and the mouse (ui/port_screens.h)
    // An action for the menus: the port's open screen, its entry keys on
    // GH3's main menu (yellow: GAMEPADS) and options (blue: ENHANCED), else
    // GH3's front end.
    void menuAction(const InputEvent& ev);
    // The mouse in menu units: button 0 a move, 1 a left click, 3 a right click.
    void menuMouse(float x, float y, int button);
    bool menuMouseAllowed() const;
    void updatePointer();
    void menuRepeat();
    // An Enhanced setting changed ("" : all of them, at start): applied at once.
    void applyEnhanced(const std::string& key);
    // Enhanced > Export / Load User Files (gd02's App::enhancedAction): the
    // system dialog, answered on its own thread; pollUserFiles acts on it.
    void userFileAction(const std::string& action);
    void pollUserFiles();
    std::string exportUserFiles(const std::string& dir);
    bool importSettings(const std::string& file);
    bool importProgress(const std::string& file);
    std::mutex dialogMutex_;
    std::vector<std::pair<std::string, std::string>> dialogResults_;
    void addVenueScriptCalls();
    // Drawn over every frame: the FPS counter (Enhanced > Show FPS Counter).
    void overlay();
    void dispatchInput(const std::vector<InputEvent>& events);
    void drawMenuBackdrop(double dtMs);
    void prepareMenuBackdrop();
    static constexpr double kBackdropMs = 30000;  // the song's instant the band is caught at
    static constexpr float kBackdropFlank = -1.3f;  // metres to one side of the singer (the other side from the box)
    static constexpr float kBackdropDist = 3.6f;   // metres in front of the singer
    static constexpr float kBackdropTurn = -1.4f;  // the aim moved across the stage (the singer right of centre)
    std::unique_ptr<VenueStage> backdrop_;
    std::unique_ptr<VenueStage> backdropPending_;          // loading on a worker (prepareMenuBackdrop)
    std::shared_ptr<const Globals> backdropGlobals_;       // its snapshot of the globals (kept with it)
    std::shared_ptr<std::unique_ptr<Chart>> backdropChartSlot_;
    std::future<std::string> backdropWork_;
    std::future<void> warmup_;  // the shared library's first load (loadData)
    uint64_t backdropT0_ = 0;
    void finishMenuBackdrop(bool wait);
    std::unique_ptr<Chart> backdropChart_;
    bool backdropTried_ = false;
    bool backdropAttaching_ = false;  // its parts uploading, one a frame (VenueStage::attachStep)
    int backdropPose_ = 0;            // then its unseen draws, one a frame
    void drawTouchButtons();
    bool windowToMenu(float wx, float wy, float& mx, float& my) const;
    // The screen_fit walk (W12F-20): the last menu frame's whole drawable
    // read back, the share of drawn pixels in its outer 3% each side.
    void sampleScreenFit();
    struct {
        int w = 0, h = 0;
        float left = -1, right = -1;
    } fitSample_;

    Options options_;
    SDL_Window* window_ = nullptr;
    Canvas canvas_;
    Mixer mixer_;
    Input input_;
    DiscPicker picker_;
    std::unique_ptr<Disc> disc_;
    std::unique_ptr<Globals> globals_;
    SongDb songs_;
    std::unique_ptr<SongScreen> song_;
    std::unique_ptr<TextureCache> textures_;
    std::unique_ptr<FrontEnd> front_;
    bool devDebugMenu_ = false;  // Enhanced > Developer Debug Menu last frame (GD06-041)
    bool hadDevice_[2] = {}, unplugReported_[2] = {};  // controller loss mid-song (GD06-042)
    std::unique_ptr<SongScreen> outroSong_;  // the ended song's venue, drawn during GH3's end transition
    double outroFrom_ = 0, outroWall_ = 0;
    long long outroFrames_ = 0;  // frames drawn with the ended song's venue (logged when it ends)
    // GH3's song scripts over the native core (D10; GD06_NO_HOOKS=1: off, the earlier path).
    std::unique_ptr<SongHooks> hooks_;
    std::unique_ptr<Walk> walk_;
    // The keyboard walk's player (#70, GD06-115): the keys it holds now.
    struct KeyBot {
        size_t next = 0;      // player 1's next note
        uint8_t frets = 0;    // fret keys held
        double from = 0, until = 0;
        bool sustain = false, whammy = false;
        bool battleWhammy = false, star = false;  // a battle: the Whammy key worked, Star Power (fire) held
        double firedAt = -1e9;
    } keyBot_;
    void walkKeyBot();
    // This displayed frame's measured time in ms (-1: the first frame), the
    // frame clock of boot.md 4.6: the time since the last frame's start; a
    // headless run (no display to pace it) counts its pace's period, so its
    // game time does not depend on the machine's speed. GD06_FRAMETIME=<ms>
    // fixes it (development aid).
    double frameWallMs_ = -1, headlessFrameMs_ = -1;
    uint64_t prevFrameStartNs_ = 0;
    void frameProbe();  // GD06_TICKLOG=1: one line per frame
    // The parts this frame ran, in the order they ran (frameProbe).
    std::vector<std::string> tickOrder_;
    void tickMark(const std::string& what) { tickOrder_.push_back(what); }
    static std::string fmtMs(double ms) {
        char b[32];
        std::snprintf(b, sizeof b, "%.3f s", ms / 1000.0);
        return b;
    }
    bool pauseSeen_ = false;  // GH3's PauseGame came after Start
    uint64_t pausedAtNs_ = 0;
    uint64_t outroAtNs_ = 0;  // when a won song's end (songOutro) began
    std::string message_;
    // A song that cannot start (its audio cannot be decoded, a chart
    // missing): a clear error over the menus instead of GH3's FAIL SONG
    // screen (audit F1). stage 1: shown, waiting for a button; 2: the flow
    // is sent to the mode's fail state (fail_song); 3: on to its setlist
    // (select_new_song). The panel stays until the flow left the song.
    struct SongError {
        int stage = 0, frames = 0;
        std::string title, reason;
    } songError_;
    void songErrorStep();
    void drawSongError();
    bool songErrorInput(const InputEvent& ev);
    bool running_ = true;
    bool restart_ = false;  // Enhanced's Restart Now: runApp starts the game again
    int exitCode_ = 0;
    // A restart (Options::startScreen): GH3's boot screens passed unseen to
    // Enhanced Options (restartToEnhanced).
    bool restartNav_ = false;
    uint64_t restartNavNs_ = 0, restartNavUntilNs_ = 0;
    void restartToEnhanced();
    // Enhanced Options only: "Graphics: X   Audio: Y", the backends this run uses.
    void drawBackendLabel();
    // The graphics backend that draws now (after any fallback): "local" until
    // gd06's gd-engine-core renderer lands (the graphics work returns the
    // device's real id here).
    std::string graphicsBackendNow() const { return gfx::backendId(gfx::rendererBackend()); }  // what draws (after a fallback)
    // The audio backend that plays now (after any fallback).
    static std::string audioBackendNow() {
        const std::string b = audiodev::backend();
        return b.empty() ? std::string("local") : b;
    }
    std::shared_ptr<VenuePreload> songPreload_;                 // the next song's venue, loading (VenuePreload)
    std::vector<std::shared_ptr<VenuePreload>> preloadDiscard_;  // replaced ones still finishing on their thread
    int preloadSerial_ = 0;
    int escapes_ = 0;  // Esc three times on the first screen quits (guidelines)
    // A held menu direction repeats (GH3's SetMenuAutoRepeatTimes 0.3 0.05:
    // first after 0.3 s, then every 0.05 s) [C script data; owner GD06-114].
    struct HeldDir {
        bool on = false;
        InputEvent ev{Action::Up, true, 0, ControllerMode::Guitar, 0};
        uint64_t nextNs = 0;
    } held_;
    uint64_t startNs_ = 0;
    std::unique_ptr<MenuKeys> keys_;
    EnhancedStore enhanced_;
    std::unique_ptr<PortScreens> ports_;
    std::string saveDir_;               // enhanced.json and controllers.json ("" : the pref dir)
    int frameCap_ = 60;                 // the device's frame cap (Enhanced > Max FPS in a song)
    double mouseMovedMs_ = -1e9;        // the pointer shows for 3 s after the mouse moves
    // After a wheel step, hover waits until the pointer really moves (more
    // than 24 menu units), or a slight nudge would focus the row under it
    // again and undo the scroll (#51).
    float mouseX_ = -1e9f, mouseY_ = -1e9f, wheelX_ = 0, wheelY_ = 0;
    bool wheelHold_ = false;
    bool pointerShown_ = true;
    uint64_t fpsStart_ = 0;
    int fpsFrames_ = 0;
    double fps_ = 0;
};

// The keyboard walk (#70, GD06-115): player 1's notes on the keyboard's
// fret keys alone (Require Strum off, no strum key), each pressed on its
// note and let go 50 ms later or at its hold's end; the Whammy key (Shift)
// held over each sustain's last two thirds. The walk plugs in a virtual
// Xbox pad first: its resting sticks (an analog whammy at 0) are what used
// to cancel the key every frame.
void App::walkKeyBot() {
    if (!song_ || !walk_ || !walk_->playsKeys()) return;
    const Match& m = song_->match();
    const NoteTrack& tr = m.track(0);
    const double now = song_->songMs();
    auto key = [&](SDL_Keycode k, bool down) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.timestamp = SDL_GetTicksNS();
        e.key.key = k;
        e.key.down = down;
        e.key.windowID = SDL_GetWindowID(window_);
        handleEvent(e);
    };
    static constexpr SDL_Keycode kFret[5] = {SDLK_1, SDLK_2, SDLK_3, SDLK_4, SDLK_5};
    KeyBot& b = keyBot_;
    auto release = [&] {
        for (int f = 0; f < 5; ++f)
            if (b.frets & (1u << f)) key(kFret[f], false);
        if (b.whammy) key(SDLK_LSHIFT, false);
        b.frets = 0, b.whammy = b.sustain = false;
    };
    // Read before this frame's keys reach it: what the last frame (its pad
    // poll included) left on the held sustain. Only while the song is played:
    // after the walk's forced win the song takes no input (its outro) and the
    // held sustain is never closed (judging has stopped).
    const bool played = !(song_->walkEndMs_ > 0 && now >= song_->walkEndMs_);
    if (played && m.player(0).sustaining() >= 0) {
        ++walk_->keyHoldFrames;
        if (b.whammy) ++walk_->keyWhammyFrames, walk_->keyWhammy = std::min(walk_->keyWhammy, song_->whammy(0));
        else walk_->keyRest = std::max(walk_->keyRest, song_->whammy(0));
    }
    while (b.next < tr.notes.size() && now >= double(tr.notes[b.next].time)) {
        const TrackNote& n = tr.notes[b.next++];
        release();
        for (int f = 0; f < 5; ++f)
            if (n.frets & (1u << f)) key(kFret[f], true);
        b.frets = n.frets, b.sustain = n.sustain, b.from = n.time;
        b.until = n.sustain ? double(n.time) + n.holdMs - 30 : double(n.time) + 50;
    }
    // The notes pressed long enough ago to be judged, before the walk's forced end.
    const double judgedTo = std::min(now, song_->walkEndMs_ > 0 ? song_->walkEndMs_ : now) - 200;
    int judged = 0;
    for (size_t i = 0; i < b.next; ++i) judged += double(tr.notes[i].time) < judgedTo;
    walk_->keyNotes = judged;
    if (b.frets && now >= b.until) release();
    if (b.sustain && !b.whammy && now >= b.from + (b.until - b.from) / 3) key(SDLK_LSHIFT, true), b.whammy = true;
    if (m.battleMode()) {
        // A battle as a player plays it (boss_keys, GD06-120): fire a card a
        // second after the last (Tab); under a Whammy attack work the Whammy key
        // (down one frame, up the next); a broken fret is pressed by the notes.
        const Match::BattleSide& bs = m.battle(0);
        // Star Power (the keyboard's Select: Tab) fires; held two frames so a 60 Hz step sees it.
        if (b.star && now - b.firedAt >= 40) key(SDLK_TAB, false), b.star = false;
        else if (!b.star && !bs.cards.empty() && now - b.firedAt >= 1000) key(SDLK_TAB, true), b.star = true, b.firedAt = now, ++walk_->keyFired;
        if (bs.whammyLeft > 0) {
            b.battleWhammy = !b.battleWhammy;
            if (!b.whammy) key(SDLK_LSHIFT, b.battleWhammy);
        } else if (b.battleWhammy) {
            b.battleWhammy = false;
            if (!b.whammy) key(SDLK_LSHIFT, false);
        }
        walk_->keyCards = m.counters().cards[0], walk_->keyReceived = m.counters().received[0];
        const bool dead = bs.whammyLeft > 0 || bs.brokenMask != 0;
        if (dead) ++walk_->keyDeadFrames;
        if (bs.whammyLeft > 0) ++walk_->keyWhammyAttackFrames;
        walk_->keyWhammyBars = song_->hud2pCounters().whammyBars;
        if (walk_->keyDeadNow && !dead) {
            ++walk_->keyRecoveries;
            walk_->keyNotesAtRecover = walk_->keyNotes, walk_->keyHitsAtRecover = m.player(0).stats().notesHit;
        }
        walk_->keyDeadNow = dead;
    }
    walk_->keyHits = m.player(0).stats().notesHit;
}

void App::walkKey(int keycode) {
    // A real key through the input layer (bindings, capture), as SDL would send it.
    for (bool down : {true, false}) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.timestamp = SDL_GetTicksNS();
        e.key.key = SDL_Keycode(keycode);
        e.key.down = down;
        e.key.windowID = SDL_GetWindowID(window_);
        handleEvent(e);
    }
}

void App::walkWindowSize(int w, int h) {
    if (!window_) return;
    SDL_SetWindowFullscreen(window_, false);
    SDL_SetWindowSize(window_, w, h);
    SDL_SyncWindow(window_);
}

void App::sampleScreenFit() {
    canvas_.flush();
    auto& device = canvas_.renderer().device();
    int ww = 0, wh = 0;
    device.drawableSize(ww, wh);
    SDL_Surface* raw = device.readPixels(0, 0, ww, wh);
    if (!raw) return;
    SDL_Surface* px = SDL_ConvertSurface(raw, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(raw);
    if (!px) return;
    const int band = std::max(1, px->w * 3 / 100);
    auto drawn = [&](int x0) {
        int n = 0, all = 0;
        for (int y = 0; y < px->h; y += 2)
            for (int x = x0; x < x0 + band; x += 2) {
                const Uint8* c = static_cast<const Uint8*>(px->pixels) + size_t(y) * size_t(px->pitch) + size_t(x) * 4;
                ++all, n += std::max({c[0], c[1], c[2]}) > 12;
            }
        return all ? float(n) / float(all) : 0.0f;
    };
    fitSample_.w = px->w, fitSample_.h = px->h, fitSample_.left = drawn(0), fitSample_.right = drawn(px->w - band);
    SDL_DestroySurface(px);
}

std::string App::walkScreenFit(const std::string& mode) {
    namespace cr = gd::core::render;
    const bool stretch = mode == "stretch";
    std::string bad;
    if (enhanced_.get("screen_fit") != mode || cr::screenFit() != cr::screenFitFromString(mode)) bad += " the setting is not applied;";
    int winW = 0, winH = 0;
    SDL_GetWindowSize(window_, &winW, &winH);
    if (winW * 9 <= winH * 16) bad += " the window " + std::to_string(winW) + "x" + std::to_string(winH) + " is not wider than 16:9;";
    int ww = 0, wh = 0, x = 0, y = 0, w = 0, h = 0;
    canvas_.renderer().device().drawableSize(ww, wh);
    canvas_.renderer().pictureRect(x, y, w, h);
    const cr::FitRect want = cr::fitRect(ww, wh, kScreenW, kScreenH, stretch ? cr::ScreenFit::Stretch : cr::ScreenFit::Fit);
    if (x != want.x || y != want.y || w != want.w || h != want.h) bad += " the picture is not where it should be;";
    if (stretch && (x != 0 || y != 0 || w != ww || h != wh)) bad += " the picture is not the whole window;";
    if (!stretch && (w * 9 != h * 16 && std::abs(w * 9 - h * 16) > 16)) bad += " the picture is not 16:9;";
    // The pointer (mouse; touch goes through the same windowToMenu): stretch,
    // the window's corners at the menu's; fit, the bar's inner edge at x 0.
    float ax = 0, ay = 0, bx = 0, by = 0;
    const float edge = stretch ? 0.0f : (float(winW) - float(winH) * kScreenW / kScreenH) * 0.5f;
    windowToMenu(edge, 0, ax, ay);
    windowToMenu(float(winW) - edge, float(winH), bx, by);
    if (std::fabs(ax) > 1 || std::fabs(ay) > 1 || std::fabs(bx - kScreenW) > 1 || std::fabs(by - kScreenH) > 1) bad += " the pointer does not follow the picture;";
    // The frame read back: black bars (fit) or drawn sides (stretch).
    const bool sides = fitSample_.left > 0.05f && fitSample_.right > 0.05f, bars = fitSample_.left == 0 && fitSample_.right == 0;
    if (fitSample_.w != ww || fitSample_.h != wh) bad += " no frame of this window read back;";
    else if (stretch ? !sides : !bars) bad += stretch ? " the frame's sides are black;" : " the frame has no black side bars;";
    std::printf("  screen fit %s: window %dx%d, drawable %dx%d, picture %d,%d %dx%d, pointer (%.1f,%.1f)..(%.1f,%.1f) from x %.0f, "
                "frame %dx%d sides drawn %.2f / %.2f%s\n",
                mode.c_str(), winW, winH, ww, wh, x, y, w, h, double(ax), double(ay), double(bx), double(by), double(edge), fitSample_.w,
                fitSample_.h, double(fitSample_.left), double(fitSample_.right), bad.empty() ? "" : (" -" + bad).c_str());
    return bad;
}

bool App::windowToMenu(float wx, float wy, float& mx, float& my) const {
    int x, y, w, h;
    const_cast<Canvas&>(canvas_).renderer().pictureRect(x, y, w, h);
    const float density = SDL_GetWindowPixelDensity(window_);
    mx = (wx * density - float(x)) / float(w) * kScreenW;
    my = (wy * density - float(y)) / float(h) * kScreenH;
    return mx >= 0 && my >= 0 && mx <= kScreenW && my <= kScreenH;
}

bool App::menuMouseAllowed() const {
    // Enhanced > Enable Mouse Selection; the menus, and the pause menu over a
    // song (it takes the mouse again: docs/guidelines/universal-behaviors.md), not a
    // song being played.
    if (!front_ || enhanced_.get("mouse") == "off") return false;
    return song_ ? front_->songPaused : !front_->songPlaying;
}

void App::menuMouse(float x, float y, int button) {
    if (!menuMouseAllowed()) return;
    if (songError_.stage) {  // a click is a button on the song error screen
        if (button == 1) songErrorInput(InputEvent{Action::Confirm, true, SDL_GetTicksNS(), ControllerMode::Guitar, 0});
        return;
    }
    if (ports_ && ports_->isOpen()) return ports_->mouse(x, y, button);
    const std::string state = front_->flowState();
    if (button == 3) return menuAction(InputEvent{Action::Back, true, SDL_GetTicksNS(), ControllerMode::Guitar, 0});
    if (ports_) {
        const std::string item = ports_->itemAt(x, y, state);
        if (!item.empty()) {
            if (button == 1) ports_->open(item == "gamepads" ? PortScreens::Id::Gamepads : PortScreens::Id::Enhanced), front_->soundEvent("ui_sfx_select");
            return;
        }
    }
    // GH3's help bar: every pill is clickable and does what its button does
    // (gd01-gd03's help bars, docs/guidelines/universal_launcher.md): green
    // (SELECT) selects, red (BACK, DELETE) goes back, Start (ACCEPT, FINISH
    // ENTERING CHEAT) is Start, the strum bar (UP/DOWN) moves up above its
    // middle and down below it, yellow / blue / orange are those frets.
    std::string pill;
    float pillMid = 0;
    const std::string help = front_->ui().helperAt(x, y, &pill, &pillMid);
    if (!help.empty()) {
        if (button != 1) return;
        Action a = Action::Confirm;
        if (pill == "red" || (pill.empty() && help == "BACK")) a = Action::Back;  // a pill without a glyph: its text
        else if (pill == "start") a = Action::Start;
        else if (pill == "strumbar") a = y < pillMid ? Action::Up : Action::Down;
        else if (pill == "yellow") a = Action::Fret2;
        else if (pill == "blue") a = Action::Fret3;
        else if (pill == "orange") a = Action::Fret4;
        SDL_Log("mouse: help bar %s (%s)", help.c_str(), pill.empty() ? "no button" : pill.c_str());
        menuAction(InputEvent{a, true, SDL_GetTicksNS(), ControllerMode::Guitar, 0});
        return;
    }
    // GH3's menus: a hover focuses (not on a list, which takes clicks only),
    // a click focuses and selects.
    bool list = false;
    if (!front_->ui().menuAt(x, y, false, &list)) return;
    if (button == 1 || !list) front_->ui().menuAt(x, y, true);
    if (button == 1) front_->handle(InputEvent{Action::Confirm, true, SDL_GetTicksNS(), ControllerMode::Guitar, 0});
}

void App::menuAction(const InputEvent& ev) {
    if (songErrorInput(ev)) return;  // the song error screen takes every button
    if (ports_ && ports_->isOpen()) return ports_->handle(ev);
    // Esc / Back three times in a row on the main menu quits (back to the
    // launcher), as every game (docs/guidelines/universal-behaviors.md; gd03's rule).
    if (ev.down) {
        escapes_ = ev.action == Action::Back && front_->flowState() == "main_menu_fs" ? escapes_ + 1 : 0;
        if (escapes_ >= 3) {
            SDL_Log("main menu: Back three times, quitting");
            if (walk_) walk_->sawQuit(), exitCode_ = walk_->finish(*front_);
            running_ = false;
            return;
        }
    }
    if (ports_ && ev.down) {
        const std::string state = front_->flowState();
        // The port's screens from GH3's (docs/guidelines/universal_launcher.md;
        // agents/DECISIONS.md): yellow on the main menu, blue on the options.
        if (state == "main_menu_fs" && ev.action == Action::Fret2) {
            front_->soundEvent("ui_sfx_select");
            return ports_->open(PortScreens::Id::Gamepads);
        }
        if (state == "options_select_option_fs" && ev.action == Action::Fret3) {
            front_->soundEvent("ui_sfx_select");
            return ports_->open(PortScreens::Id::Enhanced);
        }
    }
    front_->handle(ev);
}

void App::menuRepeat() {
    if (!held_.on) return;
    // Only where the menus take the buttons: the front end, or the pause
    // menu over a song.
    const bool menus = front_ && (!song_ || front_->songPaused);
    const uint64_t now = SDL_GetTicksNS();
    if (!menus) {
        held_.on = false;
        return;
    }
    if (now < held_.nextNs) return;
    held_.nextNs = std::max<uint64_t>(held_.nextNs + 50'000'000ull, now);
    InputEvent ev = held_.ev;
    ev.timestampNs = now;
    menuAction(ev);
}

void App::updatePointer() {
    // The pointer shows when the mouse moves, hides after 3 s without
    // movement, on a key or a button, and in a song.
    const bool show = menuMouseAllowed() && double(SDL_GetTicksNS()) / 1e6 - mouseMovedMs_ < 3000;
    if (show != pointerShown_) {
        if (show) SDL_ShowCursor();
        else SDL_HideCursor();
        pointerShown_ = show;
    }
}

// The band and camera calls GH3's song-end scripts make on the venue
// (devil_finish_anim, devil_lose_anim, play_win_anims...): `Bassist :
// Obj_SwitchScript Transition_PlayAnim_Spawned params = {Anim [stance]
// [Cycle]}` plays the clip on that member, CameraCuts_SetArrayPrefix
// switches the cameras (cameras_boss_finish, cameras_boss_dead) [C
// scripts]. They reach the song being played, or the ended one still drawn
// under the end transition.
void App::addVenueScriptCalls() {
    using qs::ScriptRun;
    using qs::Vm;
    auto venueSong = [this](double& ms) -> SongScreen* {
        if (song_) return ms = song_->songMs(), song_.get();
        if (outroSong_) return ms = outroFrom_ + double(SDL_GetTicksNS()) / 1e6 - outroWall_, outroSong_.get();
        return nullptr;
    };
    Vm& vm = front_->vm();
    // Battle: the band members exist in a song (CompositeObjectExists), and
    // play_battle_anim reaches the member's handle_play_anim: the attacker's
    // ATTACK at once (no_wait), the receiver's react_right after its
    // current anim [C scripts Band_PlayAttackAnim, Band_PlayResponseAnim,
    // battle_trigger_on; owner 11-04 doc 2: the band never reacted].
    if (auto prevExists = vm.native(qbkey::key("CompositeObjectExists")))
        vm.addNative("CompositeObjectExists", [venueSong, prevExists](Vm& v, ScriptRun& r, qb::Struct& p) {
            const qb::Value* n = Vm::param(p, qbkey::key("name"));
            // `CompositeObjectExists {$Guitarist}`: the name as a bare key (Hide_Band) [C scripts].
            for (const qb::Item& it : p.items)
                if (!n && !it.name && it.value.type == qb::Type::Key) n = &it.value;
            double ms = 0;
            if (n && (n->type == qb::Type::Key || n->type == qb::Type::KeyPtr))
                if (SongScreen* s = venueSong(ms); s && s->hasMember(n->key)) return true;
            return prevExists(v, r, p);
        });
    if (auto prevLaunch = vm.native(qbkey::key("LaunchEvent")))
        vm.addNative("LaunchEvent", [venueSong, prevLaunch](Vm& v, ScriptRun& r, qb::Struct& p) {
            const qb::Value* type = Vm::param(p, qbkey::key("type"));
            const qb::Value* target = Vm::param(p, qbkey::key("target"));
            if (type && target && type->key == qbkey::key("play_battle_anim")) {
                double ms = 0;
                qb::Struct data;
                if (const qb::Value* d = Vm::param(p, qbkey::key("data")); d && d->st) data = *d->st;
                if (SongScreen* s = venueSong(ms); s && s->memberPlayAnim(target->key, data, ms)) return true;
            }
            return prevLaunch(v, r, p);
        });
    auto next = vm.objectCall;
    vm.objectCall = [venueSong, next](Vm& v, ScriptRun& run, uint32_t obj, uint32_t method, qb::Struct& p, bool& handled) -> bool {
        const bool member = obj == qbkey::key("Guitarist") || obj == qbkey::key("Bassist");
        if (member && method == qbkey::key("Obj_SwitchScript")) {
            const qb::Value* scr = nullptr;
            for (const qb::Item& it : p.items)
                if (!it.name && it.value.key) scr = &it.value;
            const qb::Value* params = Vm::param(p, qbkey::key("params"));
            // play_win_anims / play_lose_anims' play_special_anim {stance Anim = idle}:
            // VenueStage::outro has already put the same stances on at the song's end.
            if (scr && scr->key == qbkey::key("play_special_anim")) return handled = true, true;
            if (scr && scr->key == qbkey::key("Transition_PlayAnim_Spawned") && params && params->st) {
                handled = true;
                double ms = 0;
                if (SongScreen* s = venueSong(ms)) {
                    const qb::Value* anim = params->st->find(qbkey::key("Anim"));
                    const qb::Value* stance = params->st->find(qbkey::key("stance"));
                    const qb::Value* cycle = params->st->find(qbkey::key("Cycle"));
                    s->playClip(obj == qbkey::key("Bassist") ? 1 : 0, anim ? anim->key : 0, stance ? stance->key : 0,
                                cycle && cycle->number() != 0, ms);
                }
                return true;
            }
        }
        // <member> : obj_getboneposition bone = b -> x y z (Do_StarPower_*FX) [C scripts].
        const bool band = member || obj == qbkey::key("Drummer") || obj == qbkey::key("vocalist");
        // <member> : hide / Unhide (Hide_Band: practicemode_init) [C scripts].
        if (band && (method == qbkey::key("hide") || method == qbkey::key("Unhide"))) {
            double ms = 0;
            SongScreen* s = venueSong(ms);
            if (s && s->venue() && s->venue()->band() && s->venue()->band()->setHidden(obj, method == qbkey::key("hide"))) return handled = true, true;
        }
        // <member> : hide_extra_instrument / unhide_instrument / ... run on
        // the member, their switchoffatomic / switchonatomic {$<part>} turn
        // that part off / on (Sweet Emotion's super_airbag_hide at 61 s:
        // Joe Perry's talkbox tube) [C scripts guitar_character.qb, song scripts].
        if (band && (method == qbkey::key("switchoffatomic") || method == qbkey::key("switchonatomic"))) {
            band::Atomic part{};
            bool found = false;
            // The part's name: an unnamed key, bare or in the call's struct ({$musician_extra_instrument}).
            auto scan = [&](const qb::Struct& st, auto& self) -> void {
                for (const qb::Item& it : st.items) {
                    if (it.name) continue;
                    if ((it.value.type == qb::Type::Key || it.value.type == qb::Type::KeyPtr) && band::atomicOf(it.value.key, part)) found = true;
                    else if (it.value.type == qb::Type::Struct && it.value.st) self(*it.value.st, self);
                }
            };
            scan(p, scan);
            double ms = 0;
            SongScreen* s = venueSong(ms);
            if (found && s && s->venue() && s->venue()->band() &&
                s->venue()->band()->setAtomicHidden(obj, part, method == qbkey::key("switchoffatomic")))
                return handled = true, true;
        }
        if (band) {
            static const uint32_t kPartScripts[6] = {qbkey::key("hide_instrument"),         qbkey::key("unhide_instrument"),
                                                     qbkey::key("hide_extra_instrument"),   qbkey::key("unhide_extra_instrument"),
                                                     qbkey::key("hide_extra_instrument2"), qbkey::key("unhide_extra_instrument2")};
            if (std::find(std::begin(kPartScripts), std::end(kPartScripts), method) != std::end(kPartScripts)) {
                bool result = true;
                v.run(method, p, &result, obj);  // a script called on the member runs as the member
                return handled = true, result;
            }
        }
        if (band && method == qbkey::key("obj_getboneposition")) {
            handled = true;
            double ms = 0;
            venue::Vec3 pos{};
            SongScreen* s = venueSong(ms);
            const qb::Value* bone = Vm::param(p, qbkey::key("bone"));
            if (!s || !s->venue() || !bone || !s->venue()->bonePos(obj, bone->key, pos)) return false;
            if (!run.frames.empty() && run.frames.back().locals)
                for (int k = 0; k < 3; ++k) Vm::set(*run.frames.back().locals, qbkey::key(k == 0 ? "x" : k == 1 ? "y" : "z"), Vm::makeFloat(pos[size_t(k)]));
            return true;
        }
        // A scripted particle system by its (mangled) name: <id> : emitrate rate = 0,
        // <id> : destroy ifempty (Kill_StarPower_StageFX, kill_4x_fx) [C scripts].
        if (method == qbkey::key("emitrate") || method == qbkey::key("destroy")) {
            double ms = 0;
            SongScreen* s = venueSong(ms);
            Particles* ps = s && s->venue() ? s->venue()->particles() : nullptr;
            if (ps && ps->hasNamed(obj)) {
                handled = true;
                if (method == qbkey::key("emitrate")) {
                    if (Vm::number(Vm::param(p, qbkey::key("rate")), 0) <= 0) ps->stopEmitting(obj, ms);
                } else if (Vm::number(Vm::param(p, qbkey::key("ifempty")), 0) == 0) {
                    ps->destroyNamed(obj);
                } else {
                    ps->stopEmitting(obj, ms);  // gone when its particles are
                }
                return true;
            }
        }
        return next ? next(v, run, obj, method, p, handled) : false;
    };
    // The song scripts' particle systems (the Star Power stage FX, the 4x
    // finger flames) on the venue's particles; ObjID + bone follow that band
    // member's bone; named systems are kept under MangleChecksums(name, ObjID)
    // as the kill scripts look them up (script/natives_misc.cpp's mangle) [C scripts].
    auto particles = [venueSong](double& ms) -> Particles* {
        SongScreen* s = venueSong(ms);
        return s && s->venue() ? s->venue()->particles() : nullptr;
    };
    auto create = [particles](Vm&, ScriptRun&, qb::Struct& p) {
        double ms = 0;
        Particles* ps = particles(ms);
        if (!ps) return true;
        auto key = [&](const char* n) {
            const qb::Value* v = Vm::param(p, qbkey::key(n));
            return v ? v->key : 0u;
        };
        const uint32_t name = key("name"), obj = key("ObjID");
        const uint32_t id = obj ? name ^ (obj * 0x9E3779B1u + 0x7F4A7C15u) : name;
        venue::Vec3 pos{};
        if (const qb::Value* pv = Vm::param(p, qbkey::key("pos")); pv && pv->type == qb::Type::Vector)
            for (size_t k = 0; k < 3; ++k) pos[k] = pv->f[k];
        ps->createScripted(id, key("groupid"), Vm::param(p, qbkey::key("params_script")), pos, obj, obj ? key("bone") : 0, ms);
        return true;
    };
    vm.addNative("CreateParticleSystem", create);
    vm.addNative("CreateParticleSystem_fast", create);
    vm.addNative("DestroyParticlesByGroupID", [particles](Vm&, ScriptRun&, qb::Struct& p) {
        double ms = 0;
        const qb::Value* g = Vm::param(p, qbkey::key("groupid"));
        if (Particles* ps = particles(ms); ps && g) ps->destroyGroup(g->key);
        return true;
    });
    // GetPakManCurrent / Name map = zones in a song: the zone the venue loaded
    // (the port loads it natively, so the pak manager's may be unset); the
    // Star Power stage FX switch on it [C scripts Do_StarPower_TeslaFX, GH_SFX_Intro_WarmUp].
    for (const char* nm : {"GetPakManCurrent", "GetPakManCurrentName"}) {
        qs::Native prev = vm.native(nm);
        vm.addNative(nm, [venueSong, prev](Vm& v, ScriptRun& run, qb::Struct& p) {
            double ms = 0;
            const qb::Value* map = Vm::param(p, qbkey::key("map"));
            SongScreen* s = venueSong(ms);
            if (map && map->key == qbkey::key("zones") && s && s->venue()) {
                const std::string& zone = s->venue()->venue().zone;
                if (!run.frames.empty() && run.frames.back().locals) {
                    Vm::set(*run.frames.back().locals, qbkey::key("pak"), Vm::makeKey(qbkey::key(zone)));
                    Vm::set(*run.frames.back().locals, qbkey::key("pakname"), Vm::makeString(zone));
                }
                return true;
            }
            return prev ? prev(v, run, p) : false;
        });
    }
    // GetNode <id> -> node (the venue node's struct: pos, name); the Tesla
    // Star Power aims at the zone's TeslaNodes [C script Create_StarPower_TeslaFX].
    vm.addNative("GetNode", [venueSong](Vm&, ScriptRun& run, qb::Struct& p) {
        double ms = 0;
        SongScreen* s = venueSong(ms);
        // GetNode <teslaNodeID>: the id is a key (FormatText's checksumName),
        // which Vm::positional skips as a flag: the first unnamed item (as
        // IsCreated); without it no node was found and the Tesla bolts and
        // their sparks went to the world's origin [C script Create_StarPower_TeslaFX].
        const qb::Value* id = nullptr;
        for (const qb::Item& it : p.items)
            if (it.name == 0 && !id) id = &it.value;
        if (!s || !s->venue() || !id) return false;
        const venue::Node* n = s->venue()->venue().node(id->key);
        if (!n) return false;
        qb::Struct node;
        qb::Value pos;
        pos.type = qb::Type::Vector;
        pos.f[0] = n->pos[0], pos.f[1] = n->pos[1], pos.f[2] = n->pos[2];
        Vm::set(node, qbkey::key("pos"), pos);
        Vm::set(node, qbkey::key("name"), Vm::makeKey(n->name));
        if (!run.frames.empty() && run.frames.back().locals) {
            qb::Value nv;
            nv.type = qb::Type::Struct;
            nv.st = std::make_shared<qb::Struct>(std::move(node));
            Vm::set(*run.frames.back().locals, qbkey::key("node"), nv);
        }
        return true;
    });
    // CreateTeslaEffectObject / SetTeslaEffectObject name start end width; DeleteTeslaEffectObject name.
    auto tesla = [particles](Vm&, ScriptRun&, qb::Struct& p) {
        double ms = 0;
        Particles* ps = particles(ms);
        const qb::Value* nm = Vm::param(p, qbkey::key("name"));
        if (!ps || !nm) return true;
        Particles::Tesla& t = ps->teslas[nm->key];
        if (const qb::Value* a = Vm::param(p, qbkey::key("start")); a && a->type == qb::Type::Vector) t.start = {a->f[0], a->f[1], a->f[2]};
        if (const qb::Value* b = Vm::param(p, qbkey::key("end")); b && b->type == qb::Type::Vector) t.end = {b->f[0], b->f[1], b->f[2]};
        t.width = Vm::number(Vm::param(p, qbkey::key("width")), t.width);
        if (const qb::Value* c = Vm::param(p, qbkey::key("color")); c && c->type == qb::Type::Vector) t.color = {c->f[0], c->f[1], c->f[2]};
        return true;
    };
    vm.addNative("CreateTeslaEffectObject", tesla);
    vm.addNative("SetTeslaEffectObject", tesla);
    vm.addNative("DeleteTeslaEffectObject", [particles](Vm&, ScriptRun&, qb::Struct& p) {
        double ms = 0;
        Particles* ps = particles(ms);
        const qb::Value* nm = Vm::param(p, qbkey::key("name"));
        if (!nm) nm = Vm::positional(p);
        if (ps && nm) ps->teslas.erase(nm->key);
        return true;
    });
    // EngineWind Create = {...} / modify = {name pos} / remove = {name} (the Star Power FX swirl) [C scripts].
    vm.addNative("EngineWind", [particles](Vm&, ScriptRun&, qb::Struct& p) {
        double ms = 0;
        Particles* ps = particles(ms);
        if (!ps) return true;
        auto vec = [](const qb::Value* v, venue::Vec3 d) {
            if (v && v->type == qb::Type::Vector) d = {v->f[0], v->f[1], v->f[2]};
            return d;
        };
        for (const char* op : {"Create", "modify", "remove"}) {
            const qb::Value* a = Vm::param(p, qbkey::key(op));
            if (!a || !a->st) continue;
            const qb::Value* nm = a->st->find(qbkey::key("name"));
            if (!nm) continue;
            if (std::string(op) == "remove") {
                ps->removeWind(nm->key);
            } else if (std::string(op) == "Create") {
                Particles::Wind w;
                w.pos = vec(a->st->find(qbkey::key("pos")), {});
                w.velocity = vec(a->st->find(qbkey::key("velocity")), {});
                w.speed = Vm::number(a->st->find(qbkey::key("Speed")), 0);
                w.tangentWeight = Vm::number(a->st->find(qbkey::key("tangentweight")), 0);
                w.range = Vm::number(a->st->find(qbkey::key("range")), 0);
                ps->setWind(nm->key, w);
            } else if (Particles::Wind* w = ps->wind(nm->key)) {
                w->pos = vec(a->st->find(qbkey::key("pos")), w->pos);
            }
        }
        return true;
    });
    vm.addNative("IsCreated", [particles](Vm&, ScriptRun&, qb::Struct& p) {
        double ms = 0;
        // IsCreated <id>: the id is a key (MangleChecksums' mangled_id), which
        // Vm::positional skips as a flag: the first unnamed item [C scripts kill_4x_fx, Kill_StarPower_StageFX].
        const qb::Value* n = nullptr;
        for (const qb::Item& it : p.items)
            if (it.name == 0 && !n) n = &it.value;
        Particles* ps = particles(ms);
        return ps && n && ps->hasNamed(n->key);
    });
    vm.addNative("CameraCuts_SetArrayPrefix", [venueSong](Vm&, ScriptRun&, qb::Struct& p) {
        const qb::Value* pre = Vm::param(p, qbkey::key("prefix"));
        double ms = 0;
        // Only the boss endings' prefixes and the end transitions' that follow a
        // tier unlock (Transition_CameraCut in Common_PreAerosmith_Transition,
        // Common_PreEncore_Transition, Common_PreBoss_Transition, over the won
        // song still held: cameras_preaerosmith's TwoCam pull-back on the
        // guitarist) [C data; S: research cutscenes_r11 Q1.2 A]: the star
        // power, walk and intro cameras are the camera director's own (venue_camera.cpp).
        static const char* const kOutro[] = {"cameras_boss_finish", "cameras_boss_dead", "cameras_preaerosmith", "cameras_preencore", "cameras_preboss"};
        if (!pre || std::none_of(std::begin(kOutro), std::end(kOutro), [&](const char* k) { return pre->str == k; })) return true;
        if (SongScreen* s = venueSong(ms)) s->outroCameras(ms, pre->str);
        return true;
    });
}

namespace {
constexpr const char* kSettingsFile = "GD06-user-settings.json";
constexpr const char* kProgressFile = "GD06-user-progress.json";
constexpr const char* kControllersFile = "GD06-controllers.json";  // the Gamepad menu's Export / Import
struct DialogRequest {
    std::mutex* mutex;
    std::vector<std::pair<std::string, std::string>>* results;
    std::string action;
};
void SDLCALL dialogDone(void* user, const char* const* files, int) {
    std::unique_ptr<DialogRequest> req(static_cast<DialogRequest*>(user));
    std::lock_guard<std::mutex> lock(*req->mutex);
    req->results->push_back({req->action, files && files[0] ? std::string(files[0]) : std::string()});
}
}  // namespace

void App::userFileAction(const std::string& action) {
    // Development aid: GD06_DIALOG=<path> answers the dialog at once (walk
    // tests); a folder answers the load dialogs with its exported file.
    if (const char* forced = SDL_getenv("GD06_DIALOG")) {
        std::string path = forced;
        std::error_code ec;
        if (action != "export" && action != "export_controllers" && std::filesystem::is_directory(path, ec))
            path = (std::filesystem::path(path) / (action == "load_settings"        ? kSettingsFile
                                                   : action == "import_controllers" ? kControllersFile
                                                                                    : kProgressFile))
                       .string();
        std::lock_guard<std::mutex> lock(dialogMutex_);
        dialogResults_.push_back({action, path});
        return;
    }
    auto* req = new DialogRequest{&dialogMutex_, &dialogResults_, action};
    if (action == "export" || action == "export_controllers") {
        SDL_ShowOpenFolderDialog(dialogDone, req, window_, nullptr, false);
    } else {
        static const SDL_DialogFileFilter kJson[] = {{"GD06 user files", "json"}};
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
        std::string status;
        if (action == "export") status = exportUserFiles(path);
        else if (action == "load_settings") status = importSettings(path) ? "Settings loaded" : "Could not load that settings file";
        else if (action == "load_progress") status = importProgress(path) ? "Progress loaded" : "Could not load that progress file";
        else if (action == "export_controllers")  // the Gamepad menu's Export
            status = input_.exportTo((std::filesystem::path(path) / kControllersFile).string()) ? std::string("Exported to ") + kControllersFile
                                                                                               : "Could not write the controllers file";
        else if (action == "import_controllers")  // the Gamepad menu's Import
            status = input_.importFrom(path) ? "Controllers loaded" : "Could not load that controllers file";
        SDL_Log("enhanced options: %s: %s", action.c_str(), status.c_str());
        if (ports_) ports_->context().status = status;
    }
}

// GD06-user-settings.json: every Enhanced Option; GD06-user-progress.json:
// GH3's save (save.json: the global tags, as SaveToMemoryCard writes them).
std::string App::exportUserFiles(const std::string& dir) {
    const std::filesystem::path base(dir);
    Json all = Json::object();
    all.set("format", Json::string("gd06-enhanced"));
    for (const EnhancedSetting& e : enhancedSettings()) all.set(e.key, Json::string(enhanced_.get(e.key)));
    bool ok;
    {
        std::ofstream out(base / kSettingsFile, std::ios::binary | std::ios::trunc);
        out << all.dump(1) << "\n";
        ok = bool(out);
    }
    std::error_code ec;
    if (ok && !save::path().empty() && std::filesystem::exists(save::path(), ec))
        ok = std::filesystem::copy_file(save::path(), base / kProgressFile, std::filesystem::copy_options::overwrite_existing, ec);
    return ok ? "Exported to " + dir : "Could not write to " + dir;
}

// Each known setting with a value it takes is kept; anything odd keeps the
// current value. Applied at once.
bool App::importSettings(const std::string& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return false;
    Json j;
    try {
        j = Json::parse(std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()));
    } catch (const std::exception& ex) {
        SDL_Log("load user settings %s: %s", file.c_str(), ex.what());
        return false;
    }
    if (j.type != Json::Type::Object) return false;
    for (const EnhancedSetting& e : enhancedSettings()) {
        if (!j.has(e.key)) continue;
        const Json& v = j[e.key];
        if (v.type == Json::Type::String && enhancedValid(e, v.str())) enhanced_.set(e.key, v.str());
        else SDL_Log("load user settings: %s is not valid, kept", e.key);
    }
    applyEnhanced("");
    return true;
}

// The progress replaces save.json, read back as LoadFromMemoryCard does
// (the old save is put back if the file is not a GH3 save) and put in effect.
bool App::importProgress(const std::string& file) {
    const std::string savePath = save::path();
    if (savePath.empty() || !front_) return false;
    std::error_code ec;
    const std::string backup = savePath + ".bak";
    const bool had = std::filesystem::exists(savePath, ec);
    if (had) std::filesystem::copy_file(savePath, backup, std::filesystem::copy_options::overwrite_existing, ec);
    if (!std::filesystem::copy_file(file, savePath, std::filesystem::copy_options::overwrite_existing, ec)) return false;
    save::Tags tags;
    save::Sections sections;
    std::string err;
    if (!save::read(tags, sections, err)) {
        SDL_Log("load user progress %s: %s", file.c_str(), err.c_str());
        if (had) std::filesystem::copy_file(backup, savePath, std::filesystem::copy_options::overwrite_existing, ec);
        else std::filesystem::remove(savePath, ec);
        return false;
    }
    qs::Vm& vm = front_->vm();
    for (auto& [k, t] : tags) vm.globalTags[k] = std::move(t);
    for (auto& [k, t] : sections) vm.globalTagSections[k] = std::move(t);
    return true;
}

void App::applyEnhanced(const std::string& key) {
    auto is = [&](const char* k) { return key.empty() || key == k; };
    if (is("screen_mode") && window_) {
        std::string m = enhanced_.get("screen_mode");
        // RecompLauncher's Big Picture mode (GD06_FULLSCREEN=1, module_entry.cpp):
        // Windowed counts as Full Screen (No Border) for this run; the saved
        // setting stays.
        if (const char* fs = SDL_getenv("GD06_FULLSCREEN"); fs && std::string(fs) == "1" && m == "windowed") {
            static bool logged = false;
            if (!logged) SDL_Log("gd06: full screen (RecompLauncher Big Picture): Windowed is not used this run");
            logged = true;
            m = "borderless";
        }
        if (m == "windowed") {
            SDL_SetWindowFullscreen(window_, false);
        } else {
            // Full Screen: the desktop's mode, exclusive; No Border: a window covering the screen.
            const SDL_DisplayMode* dm = m == "fullscreen" ? SDL_GetDesktopDisplayMode(SDL_GetDisplayForWindow(window_)) : nullptr;
            SDL_SetWindowFullscreenMode(window_, dm);
            SDL_SetWindowFullscreen(window_, true);
        }
        int ww = 0, wh = 0;
        SDL_GetWindowSizeInPixels(window_, &ww, &wh);
        SDL_Log("screen mode: %s (the window %dx%d until the system applies it)", m.c_str(), ww, wh);
    }
    applyEnhancedGlobals(enhanced_);
    if (is("shake_whammy")) input_.setShakeWhammy(enhanced_.on("shake_whammy"));
    // Rock Band guitars and XInput pads always play (universal_mechanisms.md 1.2.2: everything on by default).
    input_.setRockBand(true), input_.setGamepadPlay(true);
    if (is("touch")) input_.setTouch(enhanced_.on("touch"));
    // Enhanced > Screen Fit (W12F-20, #150): the picture letterboxed or the
    // whole window; Renderer::pictureRect and windowToMenu (mouse, touch) follow it.
    if (is("screen_fit")) gd::core::render::screenFit() = gd::core::render::screenFitFromString(enhanced_.get("screen_fit"));
    if (is("mouse")) mouseMovedMs_ = -1e9;
    // Enhanced > CHEATS > Unlock Everything (issue #94): a live toggle to on
    // runs the unlock at once (the save is already loaded by now); at boot the
    // save is not ready yet, so front_end runs it when the main menu is reached.
    if (is("cheat_unlock_all") && !key.empty() && enhanced_.on("cheat_unlock_all") && front_) unlockEverything(front_->vm());
}

// The on-screen touch buttons (Input::touchButtons, menu units): a
// translucent disc with an arrow, or START / II (gd02's look).
void App::drawTouchButtons() {
    const std::vector<Input::TouchButton> buttons = input_.touchButtons();
    if (buttons.empty()) return;
    canvas_.flush();
    std::vector<Vertex> v;
    auto tri = [&](float ax, float ay, float bx, float by, float cx, float cy, SDL_Color c) {
        for (auto [x, y] : {std::pair{ax, ay}, std::pair{bx, by}, std::pair{cx, cy}}) v.push_back({x, y, 0, 0, 0, c.r, c.g, c.b, c.a});
    };
    for (const Input::TouchButton& b : buttons) {
        constexpr int kSeg = 32;
        for (int i = 0; i < kSeg; ++i) {
            const float a0 = float(i) / kSeg * 6.2831853f, a1 = float(i + 1) / kSeg * 6.2831853f;
            tri(b.x, b.y, b.x + b.r * std::cos(a0), b.y + b.r * std::sin(a0), b.x + b.r * std::cos(a1), b.y + b.r * std::sin(a1), {0, 0, 0, 110});
        }
        const SDL_Color w{255, 255, 255, 200};
        const float k = b.r * 0.45f;
        if (b.action == Action::Up) tri(b.x - k, b.y + k * 0.5f, b.x + k, b.y + k * 0.5f, b.x, b.y - k * 0.7f, w);
        else if (b.action == Action::Down) tri(b.x - k, b.y - k * 0.5f, b.x + k, b.y - k * 0.5f, b.x, b.y + k * 0.7f, w);
    }
    if (!v.empty()) canvas_.draw(v.data(), v.size(), 0, Blend::Alpha);
    for (const Input::TouchButton& b : buttons)
        if (b.action == Action::Start) canvas_.textCentered(b.x, b.y - 4, 1, {255, 255, 255, 220}, b.y < 100 ? "II" : "START");
}

// The Enhanced / Gamepads backdrop (docs/guidelines/universal_launcher.md "The
// Enhanced menu"): a venue with the band caught mid-song, posed and still
// (advanced to 30 s into a song once, then drawn at that instant), under a
// static close-up of the singer on the right with the whole band in view
// (gd01's Enhanced pose); made once (at the first menu frame) and kept, so
// the page opens at once [I: the shot's distances].
void App::drawMenuBackdrop(double) {
    if (!backdrop_ && !backdropTried_) prepareMenuBackdrop();  // the boot screen was skipped
    finishMenuBackdrop(true);  // the page is open: wait for it
    PortDraw::backdropDrawn = backdrop_ != nullptr;
    if (!backdrop_) return;
    canvas_.flush();
    backdrop_->draw(kBackdropMs);
}

void App::prepareMenuBackdrop() {
    if (backdrop_ || backdropTried_ || !disc_ || !globals_) return;
    backdropTried_ = true;
    backdropT0_ = SDL_GetTicksNS();
    // Loaded on a worker thread from a snapshot of the globals (the press-start
    // screen dropped to a few frames a second while it loaded: owner 1.7);
    // attached and posed on this thread once it is in (finishMenuBackdrop).
    backdropGlobals_ = std::make_shared<Globals>(*globals_);
    backdropPending_ = std::make_unique<VenueStage>();
    VenueStage* st = backdropPending_.get();
    const Disc* d = disc_.get();
    std::shared_ptr<const Globals> g = backdropGlobals_;
    auto chart = std::make_shared<std::unique_ptr<Chart>>();
    backdropChartSlot_ = chart;
    // Aerosmith's menu backdrop song is beyondbeautiful (create_main_menu sets
    // current_song = $beyondbeautiful); the default current_level is load_z_Fenway
    // (The Orpheum), which chooseZone returns. gd04 hardcoded GH3's slowride, which
    // is not on Aerosmith's disc, so the 3D backdrop never loaded (logged + skipped,
    // the 2D menu art rendered alone). GD06_MENU_SONG overrides the song;
    // GD06_MENU_BACKDROP_LEGACY=1 restores slowride (no backdrop, the M2/M3 state).
    const char* menuSongEnv = SDL_getenv("GD06_MENU_SONG");
    const std::string menuSong = SDL_getenv("GD06_MENU_BACKDROP_LEGACY") ? std::string("slowride")
                                 : menuSongEnv                           ? std::string(menuSongEnv)
                                                                         : std::string("beyondbeautiful");
    backdropWork_ = std::async(std::launch::async, [st, d, g, chart, menuSong]() -> std::string {
        try {
            *chart = std::make_unique<Chart>(loadChart(*d, menuSong));
            // Started 1.5 s before the instant (a negative lead-in: the band, crowd
            // and particles begin there), so one step reaches it posed.
            std::string err;
            if (!st->start(*d, *g, VenueStage::chooseZone(*g), **chart, qbkey::key(menuSong), -(kBackdropMs - 1500), nullptr, err))
                return err.empty() ? std::string("no venue") : err;
            // The band posed mid-song: the venue stepped to the instant (then still).
            for (double t = kBackdropMs - 1500; t <= kBackdropMs; t += 100) st->advance(t);
            return {};
        } catch (const std::exception& ex) {
            return ex.what();
        }
    });
}

// The backdrop's load done: attached, posed and its camera set (on this thread).
// Unless `wait` (the page is open: all of it now), one part a frame: the
// venue's uploads (VenueStage::attachStep), then the posing draw, then the
// shot and its first draw. Done at once it held a frame of the press-start
// screen for ~400 ms.
void App::finishMenuBackdrop(bool wait) {
    if (backdropWork_.valid()) {
        if (!wait && backdropWork_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        std::string err = backdropWork_.get();
        if (backdropChartSlot_) backdropChart_ = std::move(*backdropChartSlot_), backdropChartSlot_.reset();
        if (!err.empty()) {
            SDL_Log("menu backdrop: %s", err.c_str());
            backdropPending_.reset();
            return;
        }
        backdropAttaching_ = true;
        if (!wait) return;  // the uploads from the next frame
    }
    if (backdropAttaching_) {
        std::string err;
        if (wait) backdropPending_->attach(canvas_.renderer().device(), *disc_, err);
        else if (!backdropPending_->attachStep(canvas_.renderer().device(), *disc_, err)) return;  // more parts next frame
        backdropAttaching_ = false;
        if (!backdropPending_->attached()) {
            SDL_Log("menu backdrop: %s", err.empty() ? "attach" : err.c_str());
            backdropPending_.reset();
            return;
        }
        backdrop_ = std::move(backdropPending_);
        backdropPose_ = 1;
        if (!wait) return;
    }
    if (backdropPose_ == 0 || !backdrop_) return;
    const uint64_t t0 = backdropT0_;
    if (backdropPose_ == 1) {
        // (stepped to the instant on the worker)
        canvas_.flush();
        backdrop_->draw(kBackdropMs);  // the band posed (their bones are known after a draw), unseen
        backdropPose_ = 2;
        if (!wait) return;
    }
    backdropPose_ = 0;
    // The shot: from the stage's front (the drummer behind the singer), a
    // little to one flank, the singer's head on the right of the picture.
    venue::Vec3 head{}, drums{};
    const bool haveHead = backdrop_->bonePos(qbkey::key("vocalist"), qbkey::key("Bone_Head"), head);
    const bool haveDrums = backdrop_->bonePos(qbkey::key("Drummer"), qbkey::key("Bone_Head"), drums);
    if (haveHead) {
        venue::Vec3 front{head[0] - (haveDrums ? drums[0] : head[0]), 0, head[2] - (haveDrums ? drums[2] : head[2] - 1)};
        float fl = std::sqrt(front[0] * front[0] + front[2] * front[2]);
        if (fl < 1e-3f) front = {0, 0, 1}, fl = 1;
        front[0] /= fl, front[2] /= fl;
        const venue::Vec3 side{front[2], 0, -front[0]};  // across the stage
        venue::CamPose cam;
        cam.fov = 58;
        // The band's middle (the members' feet, chest high).
        venue::Vec3 mid{0, 0, 0};
        int nm = 0;
        for (uint32_t m : {qbkey::key("Guitarist"), qbkey::key("Bassist"), qbkey::key("Drummer"), qbkey::key("vocalist")}) {
            venue::Vec3 p;
            if (backdrop_->bonePos(m, qbkey::key("Bone_Head"), p)) mid[0] += p[0], mid[1] += p[1], mid[2] += p[2], ++nm;
        }
        if (nm) mid = {mid[0] / float(nm), mid[1] / float(nm) - 0.4f, mid[2] / float(nm)};
        else mid = head;
        cam.pos = {head[0] + front[0] * kBackdropDist + side[0] * kBackdropFlank, head[1] + 0.1f,
                   head[2] + front[2] * kBackdropDist + side[2] * kBackdropFlank};
        // Aimed between the band's middle and the singer, past the singer: the
        // singer right of centre, the band beside and behind.
        venue::Vec3 look{mid[0] * 0.65f + head[0] * 0.35f, mid[1] * 0.65f + (head[1] - 0.2f) * 0.35f, mid[2] * 0.65f + head[2] * 0.35f};
        for (size_t k : {size_t(0), size_t(2)}) look[k] += side[k] * kBackdropTurn;  // the singer to the picture's right
        venue::Vec3 f{look[0] - cam.pos[0], look[1] - cam.pos[1], look[2] - cam.pos[2]};
        const float l = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
        for (float& c : f) c /= l;
        // The camera's basis: +z forward, +y up, -x right (venue::rotate's convention).
        venue::Vec3 r{f[2], 0, -f[0]};  // right = up x forward with up (0,1,0)... as -x
        const float rl = std::sqrt(r[0] * r[0] + r[2] * r[2]);
        r[0] /= rl, r[2] /= rl;
        const venue::Vec3 u{f[1] * r[2] - f[2] * r[1], f[2] * r[0] - f[0] * r[2], f[0] * r[1] - f[1] * r[0]};
        // Columns: local x = r, y = u, z = f (a right-handed frame); to a quaternion.
        const float m00 = r[0], m11 = u[1], m22 = f[2];
        float q[4];
        const float tr = m00 + m11 + m22;
        if (tr > 0) {
            const float sq = std::sqrt(tr + 1.0f) * 2;
            q[3] = 0.25f * sq, q[0] = (u[2] - f[1]) / sq, q[1] = (f[0] - r[2]) / sq, q[2] = (r[1] - u[0]) / sq;
        } else if (m00 > m11 && m00 > m22) {
            const float sq = std::sqrt(1.0f + m00 - m11 - m22) * 2;
            q[3] = (u[2] - f[1]) / sq, q[0] = 0.25f * sq, q[1] = (u[0] + r[1]) / sq, q[2] = (f[0] + r[2]) / sq;
        } else if (m11 > m22) {
            const float sq = std::sqrt(1.0f + m11 - m00 - m22) * 2;
            q[3] = (f[0] - r[2]) / sq, q[0] = (u[0] + r[1]) / sq, q[1] = 0.25f * sq, q[2] = (f[1] + u[2]) / sq;
        } else {
            const float sq = std::sqrt(1.0f + m22 - m00 - m11) * 2;
            q[3] = (r[1] - u[0]) / sq, q[0] = (f[0] + r[2]) / sq, q[1] = (f[1] + u[2]) / sq, q[2] = 0.25f * sq;
        }
        cam.rot = {q[0], q[1], q[2], q[3]};
        SDL_Log("menu backdrop: singer head (%.2f %.2f %.2f), drummer (%.2f %.2f %.2f), band (%.2f %.2f %.2f), camera (%.2f %.2f %.2f)", head[0], head[1],
                head[2], drums[0], drums[1], drums[2], mid[0], mid[1], mid[2], cam.pos[0], cam.pos[1], cam.pos[2]);
        backdrop_->setFixedCamera(&cam);
        // The view framed on the guitarist (owner, GD06-110): the camera stays,
        // a lens shift moves the picture so the guitarist's head is at x 1120
        // (NDC 0.75), above the description panel in the right part the
        // Enhanced page leaves open, the singer still in view. Art Deco's
        // shot had him just off the right edge (NDC 1.58): a shift of -0.83
        // (owner: "a little"; -1.08 to x 960 lost the singer behind the page).
        if (venue::Vec3 g{}; backdrop_->bonePos(qbkey::key("Guitarist"), qbkey::key("Bone_Head"), g)) {
            const venue::Vec3 fw = venue::rotate(cam.rot, {0, 0, 1}), rt = venue::rotate(cam.rot, {-1, 0, 0});
            const venue::Vec3 v{g[0] - cam.pos[0], g[1] - cam.pos[1], g[2] - cam.pos[2]};
            const float z = fw[0] * v[0] + fw[1] * v[1] + fw[2] * v[2];
            if (z > 0.1f) {
                const float x = (rt[0] * v[0] + rt[1] * v[1] + rt[2] * v[2]) / z / std::tan(cam.fov * 3.14159265f / 360.0f);
                const float shift = std::clamp(0.75f - x, -1.25f, 1.25f);
                backdrop_->setLensShift(shift);
                SDL_Log("menu backdrop: guitarist at x %.2f (NDC), lens shift %.2f", x, shift);
            }
        }
    }
    // Drawn once now, unseen, so its shaders are ready when the page opens.
    canvas_.flush();
    backdrop_->draw(kBackdropMs);
    SDL_Log("menu backdrop: %s, ready in %.0f ms", backdrop_->venue().zone.c_str(), double(SDL_GetTicksNS() - t0) / 1e6);
}

bool App::songErrorInput(const InputEvent& ev) {
    if (!songError_.stage) return false;
    // Any button (a press, not a release or the whammy) closes the message;
    // until the flow is back at the setlist the menus get nothing.
    if (songError_.stage == 1 && ev.down && !ev.analog && ev.action != Action::Whammy) {
        songError_.stage = 2, songError_.frames = 0;
        front_->soundEvent("ui_sfx_select");
        qb::Struct p;
        p.items.push_back({qbkey::key("action"), qs::Vm::makeKey(qbkey::key("fail_song"))});
        p.items.push_back({qbkey::key("play_sound"), qs::Vm::makeInt(0)});
        front_->vm().spawn(qbkey::key("ui_flow_manager_respond_to_action"), p);
    }
    return true;
}

void App::songErrorStep() {
    if (songError_.stage < 2) return;
    const std::string st = front_->flowState();
    auto ends = [&](const char* tail) {
        const size_t n = std::strlen(tail);
        return st.size() >= n && st.compare(st.size() - n, n, tail) == 0;
    };
    ++songError_.frames;
    if (songError_.stage == 2 && ends("fail_song_fs")) {
        // Every mode's fail state but online's has NEW SONG: to its setlist.
        songError_.stage = 3, songError_.frames = 0;
        qb::Struct p;
        p.items.push_back({qbkey::key("action"), qs::Vm::makeKey(qbkey::key("select_new_song"))});
        p.items.push_back({qbkey::key("play_sound"), qs::Vm::makeInt(0)});
        front_->vm().spawn(qbkey::key("ui_flow_manager_respond_to_action"), p);
        return;
    }
    // Done when the flow left the song's states (or did not move in 3 s of
    // frames: the panel never stays up for good).
    if ((songError_.stage == 3 && !ends("fail_song_fs") && !ends("play_song_fs")) || songError_.frames > 180) {
        SDL_Log("song: error closed, flow at %s", st.c_str());
        songError_ = {};
    }
}

void App::drawSongError() {
    if (!songError_.stage) return;
    canvas_.flush();
    canvas_.fillRect(0, 0, kScreenW, kScreenH, SDL_Color{0, 0, 0, 235});
    const uint32_t font = qbkey::key("text_a5");  // the options' font
    const std::array<uint8_t, 4> title{255, 210, 60, 255}, text{235, 235, 235, 255}, dim{170, 170, 170, 255};
    ui::UiSystem& ui = front_->ui();
    ui.drawText(canvas_, font, "THIS SONG CANNOT PLAY", 640, 250, 40, title, 0x22);
    ui.drawText(canvas_, font, songError_.title, 640, 320, 30, text, 0x22);
    ui.drawText(canvas_, font, songError_.reason, 640, 380, 20, dim, 0x22);
    if (songError_.stage == 1) ui.drawText(canvas_, font, "Press any button to choose another song", 640, 470, 24, text, 0x22);
}

void App::overlay() {
    // Touch: the lanes of this frame's highways for the fingers, menu taps as clicks, the buttons.
    if (input_.touch()) {
        for (int p = 0; p < 2; ++p) {
            Input::TouchLanes l;
            if (song_ && (p == 0 || song_->twoPlayers())) {
                song_->highwayOf(p).touchLanes(l.nearX, l.nearY, l.farX, l.farY);
                l.active = true;
            }
            input_.setTouchLanes(p, l);
        }
        // Enter Cheat (options_enter_new_cheat_fs) reads held frets: the
        // training guitar's five buttons take fingers, at the pressed notes'
        // places (green 506, 543, 67 apart) [C script
        // cheats_create_pressed_notes]. GD06-117 (#85).
        Input::TouchFrets tf;
        if (!song_ && front_ && front_->flowState() == "options_enter_new_cheat_fs") {
            tf.active = true, tf.y = 543, tf.halfW = 33.5f, tf.halfH = 48;
            for (int k = 0; k < 5; ++k) tf.x[size_t(k)] = 506.0f + 67.0f * float(k);
        }
        input_.setTouchFrets(tf);
        for (auto [tx, ty] : input_.takeMenuTaps()) menuMouse(tx, ty, 1);
        drawTouchButtons();
    }
    const uint64_t now = SDL_GetTicksNS();
    ++fpsFrames_;
    if (!fpsStart_) fpsStart_ = now;
    if (now - fpsStart_ >= 500'000'000ull) fps_ = fpsFrames_ * 1e9 / double(now - fpsStart_), fpsStart_ = now, fpsFrames_ = 0;
    if (enhanced_.on("fps_counter") && fps_ > 0) {
        // As gd02's: the game's own font, green with a dark shadow, bottom left
        // (docs/guidelines/universal_launcher.md: "Frames a second, bottom left").
        const std::string t = std::to_string(int(std::lround(fps_))) + " FPS";
        if (front_) {
            canvas_.flush();
            const uint32_t font = qbkey::key("text_a5");  // the options' font (gd02: its game's helveticablack)
            front_->ui().drawText(canvas_, font, t, 25, 686, 22, {0, 0, 0, 153}, 0x21);
            front_->ui().drawText(canvas_, font, t, 23, 684, 22, {51, 255, 77, 255}, 0x21);
        }
    }
    drawBackendLabel();
}

// Enhanced Options only: the graphics and audio backends this run uses (after
// any fallback to local), in small white text on the line above the FPS
// counter (universal-menus.md "Backends"; the port's help bar takes the
// counter's line beside it, so the label stays above even with the counter
// off). A chosen one that could not start shows as "local (<name> could not start)".
void App::drawBackendLabel() {
    if (!front_ || !ports_ || song_ || ports_->current() != "port_enhanced") return;
    auto label = [](const std::string& id) -> std::string {
        static const std::pair<const char*, const char*> k[] = {{"sdl3", "SDL3"},          {"vulkan", "Vulkan"}, {"opengl3", "OpenGL3"},
                                                                {"miniaudio", "miniaudio"}, {"openal", "OpenAL"}, {"faudio", "FAudio"}};
        for (const auto& [id0, name] : k)
            if (id == id0) return name;
        return "local";
    };
    auto shown = [&](const std::string& running, const std::string& chosen) {
        return label(running) + (chosen != running && label(chosen) != "local" ? " (" + label(chosen) + " could not start)" : "");
    };
    const std::string t = "Graphics: " + shown(graphicsBackendNow(), startupBackends().graphics) + "   Audio: " + shown(audioBackendNow(), audioBackendAsked());
    canvas_.flush();
    const uint32_t font = qbkey::key("text_a5");
    front_->ui().drawText(canvas_, font, t, 25, 660, 18, {0, 0, 0, 153}, 0x21);
    front_->ui().drawText(canvas_, font, t, 23, 658, 18, {255, 255, 255, 230}, 0x21);
}

// Restart Now's way back (universal-menus.md "Backends": no boot screens,
// straight back to Enhanced Settings, the same profile): GH3's own boot flow
// runs (its save loads as always) under a black screen, its movies skipped:
// any button on the boot screens, OPTIONS on the main menu, then Enhanced
// Options opens over GH3's options, where Back leads as always.
void App::restartToEnhanced() {
    const uint64_t now = SDL_GetTicksNS();
    if (!restartNavUntilNs_) restartNavUntilNs_ = now + 60'000'000'000ull;
    if (!front_ || !ports_ || ports_->isOpen() || now > restartNavUntilNs_) {
        if (now > restartNavUntilNs_) SDL_Log("restart: Enhanced Options not reached; staying on GH3's %s", front_ ? front_->flowState().c_str() : "-");
        restartNav_ = false;
        return;
    }
    if (now < restartNavNs_) return;
    restartNavNs_ = now + 300'000'000ull;
    const std::string st = front_->flowState();
    auto press = [&](Action a) {
        for (bool down : {true, false}) menuAction(InputEvent{a, down, SDL_GetTicksNS(), ControllerMode::Guitar, 0});
    };
    if (st == "bootup_press_any_button_fs" || st == "bootup_using_guitar_controller_fs") {
        press(Action::Confirm);
    } else if (st == "main_menu_fs") {
        float x0, y0, x1, y1;
        if (menuMouseAllowed() && front_->ui().drawnBounds(qbkey::key("main_menu_options_text"), x0, y0, x1, y1)) {
            menuMouse((x0 + x1) * 0.5f, (y0 + y1) * 0.5f, 0);
            menuMouse((x0 + x1) * 0.5f, (y0 + y1) * 0.5f, 1);
        } else {
            press(Action::Up), press(Action::Confirm);  // CAREER wraps up to OPTIONS
        }
    } else if (st == "options_select_option_fs") {
        ports_->open(PortScreens::Id::Enhanced);
        restartNav_ = false;
        SDL_Log("restart: back on Enhanced Options");
    }
}

bool App::loadData(const std::string& path) {
    std::string error;
    disc_ = Disc::open(path, error);
    if (!disc_) {
        message_ = error;
        SDL_Log("%s", error.c_str());
        return false;
    }
    disc_->loadNames();
    try {
        globals_ = std::make_unique<Globals>();
        globals_->load(*disc_);
        songs_.load(*globals_);
        // The characters' animation library and ZONES/global.pak load on a
        // worker while the logos play (the menus' first characters and the
        // first song waited 0.6 s and more for them: owner 1.7).
        const Disc* d = disc_.get();
        warmup_ = std::async(std::launch::async, [d] {
            try {
                Pak::shared(*d, "DATA/COMPRESSED/ZONES/global.pak.xen");
                band::Library::shared(*d);
            } catch (const std::exception& ex) {
                SDL_Log("warm-up: %s", ex.what());
            }
        });
    } catch (const std::exception& e) {
        message_ = std::string("cannot read the scripts: ") + e.what();
        disc_.reset();
        return false;
    }
    rememberPath(path);
    message_ = "Guitar Hero: Aerosmith disc: " + std::to_string(songs_.songs().size()) + " songs";
    SDL_Log("disc: %s (%s)", path.c_str(), message_.c_str());
    return true;
}

void App::handleEvent(const SDL_Event& e) {
    if (e.type == SDL_EVENT_QUIT) running_ = false;
    // Another display (or its mode changed): apply the frame cap again, the
    // display's refresh decides vsync and how many refreshes a frame shows (#198).
    if (e.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED || e.type == SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED) frameCap_ = -1;
    // ENTER BAND NAME takes typed letters and space (W12F-04, #170; gd02's
    // GD02-085): FrontEnd::typeBandName. Digits stay the fret keys, Enter
    // ACCEPT, Backspace / Esc BACK (the previous letter), the arrows the picker.
    if (front_ && !song_ && e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && !(ports_ && ports_->isOpen()) && !input_.capturing() &&
        !input_.detecting() && !(e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI))) {
        const SDL_Keycode k = e.key.key;
        const char c = k >= SDLK_A && k <= SDLK_Z ? char('A' + (k - SDLK_A)) : k == SDLK_SPACE ? ' ' : 0;
        if (c && front_->typeBandName(c)) return;
    }
    // The mouse in the menus (gd01's): hovering focuses (only while the window
    // has focus), a left click selects, a right click is Back, the wheel moves.
    if (front_ && (e.type == SDL_EVENT_MOUSE_MOTION || e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) &&
        (e.type == SDL_EVENT_MOUSE_MOTION ? e.motion.which : e.button.which) != SDL_TOUCH_MOUSEID) {
        const bool click = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        float mx, my;
        const bool inside = windowToMenu(click ? e.button.x : e.motion.x, click ? e.button.y : e.motion.y, mx, my);
        if (menuMouseAllowed()) mouseMovedMs_ = double(SDL_GetTicksNS()) / 1e6;
        const bool focused = (SDL_GetWindowFlags(window_) & SDL_WINDOW_INPUT_FOCUS) != 0;
        bool held = false;
        if (inside) {
            mouseX_ = mx, mouseY_ = my;
            held = wheelHold_ && !click && std::hypot(mx - wheelX_, my - wheelY_) <= 24.0f;
            if (!held) wheelHold_ = false;
        }
        if (inside && !held && (click || focused) && (!click || e.button.button == SDL_BUTTON_LEFT || e.button.button == SDL_BUTTON_RIGHT))
            menuMouse(mx, my, !click ? 0 : e.button.button == SDL_BUTTON_LEFT ? 1 : 3);
    } else if (front_ && e.type == SDL_EVENT_MOUSE_WHEEL && e.wheel.which != SDL_TOUCH_MOUSEID && e.wheel.y != 0 && menuMouseAllowed()) {
        mouseMovedMs_ = double(SDL_GetTicksNS()) / 1e6;
        wheelHold_ = true, wheelX_ = mouseX_, wheelY_ = mouseY_;
        menuAction(InputEvent{e.wheel.y > 0 ? Action::Up : Action::Down, true, SDL_GetTicksNS(), ControllerMode::Guitar, 0});
    } else if (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        mouseMovedMs_ = -1e9;  // a key or a button hides the pointer
    }
    // A joypad's Y (its yellow face button) opens GAMEPADS on the main menu.
    if (front_ && ports_ && !song_ && !ports_->isOpen() && e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN &&
        e.gbutton.button == SDL_GAMEPAD_BUTTON_NORTH && input_.joypadDevice(e.gbutton.which) && front_->flowState() == "main_menu_fs" &&
        !input_.capturing()) {
        front_->soundEvent("ui_sfx_select");
        ports_->open(PortScreens::Id::Gamepads);
        std::vector<InputEvent> drop;
        input_.handle(e, drop);  // the input layer still sees it (its state), the menus do not
        return;
    }
    std::vector<InputEvent> events;
    input_.handle(e, events);
    dispatchInput(events);
}

// The input layer's actions to the song or the menus (SDL events, and the
// per-frame poll: touch chords, shake-to-whammy, MIDI).
void App::dispatchInput(const std::vector<InputEvent>& events) {
    for (const InputEvent& ev : events) {
        if (ev.action == Action::Up || ev.action == Action::Down || ev.action == Action::Left || ev.action == Action::Right) {
            if (ev.down) held_ = {true, ev, ev.timestampNs + 300'000'000ull};
            else if (held_.on && held_.ev.action == ev.action) held_.on = false;
        }
        if (walk_ && ev.down) walk_->countPress(ev.action);
        if (song_) {
            if (!front_ && ev.action == Action::Back && ev.down) running_ = false;  // --song alone: Back quits
            songEvent(ev);
            continue;
        }
        if (front_) {
            menuAction(ev);
            continue;
        }
        if (!ev.down) continue;
        if (ev.action == Action::Back) {
            if (++escapes_ >= 3) running_ = false;
        } else {
            escapes_ = 0;
        }
        if (ev.action == Action::Confirm && !disc_ && !picker_.busy()) picker_.open(window_);
    }
}

FrontEnd::SongResult App::songResult() const {
    FrontEnd::SongResult r;
    const PlayerStats& st = song_->stats();
    r.won = !song_->failed(), r.score = st.score, r.notesHit = st.notesHit, r.totalNotes = st.totalNotes;
    r.bestRun = st.bestRun, r.phrasesHit = st.phrasesCaptured, r.phrasesTotal = song_->phraseCount();
    r.baseScore = song_->baseScore(), r.health = st.health, r.starPower = st.starPower;
    const Match& m = song_->match();
    r.maxNotes = m.maxNotes(0);
    // A career walk forces a ~20 s win (walkEndMs_), which on a long song
    // scores far below the full chart's base_score and so earns too few stars
    // to count toward progression (Progression_CheckSongComplete /
    // CheckIntroSongsComplete need > 2 stars). GD06_WALK_FULLSTARS=1 reports a
    // five-star score on a walk's won single-player song (base_score x 2.8 + 1,
    // exactly what GH3's own setlist_debug_completesong writes), so a career
    // tier progresses deterministically without playing every song in full.
    // Test affordance only (walk + env gated); ordinary play is unchanged.
    if (walk_ && r.won && m.players() == 1 && SDL_getenv("GD06_WALK_FULLSTARS"))
        r.score = std::max<int64_t>(r.score, int64_t(r.baseScore * 2.8 + 1));
    if (m.players() == 2) {
        const PlayerStats& s2 = m.player(1).stats();
        r.twoPlayers = true;
        r.p2.score = s2.score, r.p2.notesHit = s2.notesHit, r.p2.totalNotes = s2.totalNotes, r.p2.bestRun = s2.bestRun;
        r.p2.phrasesHit = s2.phrasesCaptured, r.p2.phrasesTotal = m.phraseCount(1), r.p2.baseScore = m.baseScore(1);
        r.p2.health = s2.health, r.p2.starPower = s2.starPower, r.p2.maxNotes = m.maxNotes(1);
        r.battleKo = m.mode() == GameMode::Battle && (m.outcome() == Match::Outcome::P1Wins || m.outcome() == Match::Outcome::P2Wins);
        for (int p = 0; p < 2; ++p) r.finalBlow[size_t(p)] = m.battle(p).finalBlow, r.cards[size_t(p)] = m.battle(p).cards;
        // Face-off and battle never fail (battle's KO goes through song_failed: battleKo) [C 0x8210FD18].
        if (m.mode() == GameMode::FaceOff || m.mode() == GameMode::ProFaceOff || m.mode() == GameMode::Battle) r.won = true;
    }
    return r;
}

// A button in a song: Start opens GH3's pause menu (gh3_start_pressed),
// which then has the buttons until it resumes.
void App::songEvent(const InputEvent& ev) {
    // A won song's end: the buttons are the scripts' (kill_start_key_binding:
    // no pause) [C script GuitarEvent_SongWon_Spawned].
    if (front_ && front_->songOutro) {
        menuAction(ev);
        return;
    }
    // The attract mode: any button goes to GH3's check_for_attract_mode_input.
    if (front_ && front_->attractMode()) {
        menuAction(ev);
        return;
    }
    if (front_ && front_->songPaused) {
        menuAction(ev);
        return;
    }
    if (front_ && ev.action == Action::Start && ev.down) {
        mixer_.setPaused(true);
        front_->songPaused = true, pauseSeen_ = false, pausedAtNs_ = SDL_GetTicksNS();
        // The pressing player's controller (playerN_status.controller): the
        // pause menu is that controller's [C script gh3_start_pressed device_num].
        int device = -1;
        if (const qb::Value* ps = front_->vm().global(qbkey::key(ev.player == 1 ? "player2_status" : "player1_status")); ps && ps->st)
            if (const qb::Value* c = qs::Vm::param(*ps->st, qbkey::key("controller"))) device = int(c->number());
        front_->startPressed(device);
        return;
    }
    song_->handle(ev);
}

// GD06_TICKLOG=1 (test aid): one line per displayed frame ("tick:"): its
// times (boot.md 4.6) and the parts it ran, in the order they ran (tickMark
// at each call: input, song timer + input logic + judge steps, song hooks,
// scripts, physics steps, render).
void App::frameProbe() {
    static const bool on = [] {
        const char* v = SDL_getenv("GD06_TICKLOG");
        return v && *v && *v != '0';
    }();
    if (!on || !front_) return;
    const FrontEnd::FrameProbe& f = front_->lastFrame;
    std::string order;
    for (const std::string& o : tickOrder_) order += (order.empty() ? "" : " > ") + o;
    SDL_Log("tick: frame %llu, wall dt %.3f ms, delta %.3f ms (unscaled %.3f, slomo %.3f), game %.3f s%s; order: %s; flow %s",
            (unsigned long long)front_->vm().frame(), f.wallMs, f.deltaMs, f.trueDeltaMs, double(f.slomo), front_->vm().clockMs() / 1000.0,
            front_->songPaused ? " (song paused)" : "", order.c_str(), front_->flowState().c_str());
}

void App::frame() {
    pollUserFiles();
    // Lefty Flip (Options > Game Settings, user_options lefty_flip_p1 / _p2),
    // per player, while a song plays (W12F-34): the highway and HUD already
    // mirror from setup.lefty (song_screen.cpp), but the INPUT must flip too,
    // or a gamepad's frets stay in hand order under mirrored lanes. Input maps
    // a joypad to lefty_joypad_guitar; a guitar's and the keyboard's frets
    // stay put [C]. Set before this frame's events are mapped; off in the
    // menus, the pause menu and the attract mode, as gd07's app.cpp (the flip
    // is a song-time mapping only).
    if (front_ && song_ && !front_->songPaused && !front_->attractMode())
        input_.setLefty(front_->songRequest.lefty[0], front_->songRequest.lefty[1]);
    else
        input_.setLefty(false, false);
    {
        std::vector<InputEvent> polled;  // touch chords, shake-to-whammy, MIDI notes
        input_.poll(SDL_GetTicksNS(), polled);
        if (!polled.empty()) dispatchInput(polled);
    }
    // A controller lost mid-song (GD06-042): the 360's engine calls GH3's
    // controller_unplugged {device_num} while check_for_unplugged_controllers
    // is 1 (controller_pulling.qb; in a song: controller_disconnect_fs, "YOU
    // ARE ROCKING OUT A BIT TOO HARD", RESUME / QUIT) [C script; I: the call
    // site]. As gd-game-01..03, a player is missing when their slot had a
    // device at the song's start and has none now (the keyboard plays any
    // free slot unless the Gamepads screen gave it a player).
    if (song_ && front_) {
        for (int s = 0; s < (song_->twoPlayers() ? 2 : 1); ++s) {
            const bool lost = hadDevice_[s] && !input_.padConnected(s);
            const qb::Value* check = front_->vm().global(qbkey::key("check_for_unplugged_controllers"));
            if (lost && !unplugReported_[s] && check && check->number() != 0) {
                qb::Struct p;
                p.items.push_back({qbkey::key("device_num"), qs::Vm::makeInt(s)});
                front_->vm().spawn(qbkey::key("controller_unplugged"), p);
                unplugReported_[s] = true;
            }
            if (!lost) unplugReported_[s] = false;
        }
    }
    // Enhanced > Developer Debug Menu (GD06-041): GH3's development switch
    // enable_button_cheats (retail 0, set by the boot when NotCD is false):
    // the pause menu's DEBUG MENU and the button cheats.
    if (front_) {
        const bool dev = enhanced_.on("dev_debug_menu");
        if (dev || devDebugMenu_) front_->vm().setGlobal(qbkey::key("enable_button_cheats"), qs::Vm::makeInt(dev ? 1 : 0));
        devDebugMenu_ = dev;
    }
    if (song_) {
        canvas_.begin(SDL_Color{0, 0, 0, 255});
        // An analog bar's real position, not just past its threshold.
        if (song_->twoPlayers()) {
            for (int p = 0; p < 2; ++p)
                if (input_.analogWhammy(p)) song_->setWhammy(p, input_.whammyValue(p));
        } else if (input_.analogWhammy() || input_.shakeWhammyActive()) {
            song_->setWhammy(0, std::max(input_.whammyValue(), input_.whammyValue(0)));
        }
        // The tilt sensor's raw axis (gameplay-guitar.md 11; the judge decides).
        for (int p = 0; p < (song_->twoPlayers() ? 2 : 1); ++p) {
            int ry = 0;
            const bool has = input_.tiltAxis(song_->twoPlayers() ? p : -1, ry);
            song_->setTilt(p, has, ry);
        }
        // One frame in boot.md 4.5's order: the song timer, the input logic
        // and the judge (step 3), the scripts (step 3's spawned scripts),
        // then the physics (step 4: the venue's update, the band), then the
        // drawing (step 5).
        // The frame's delta (boot.md 4.6: a 32-bit float, then x the slow
        // motion); 0 while the song is paused (its timer stops).
        {
            const float slomo = front_ ? front_->vm().slomo() : 1.0f;
            // A won song's end: the scripts' PauseGame after the song-won
            // transition stops the song timer (delta 0) while the scripts
            // keep running (gameplay-guitar.md 8).
            const bool outroPaused = front_ && front_->songOutro && front_->flow.paused;
            const float deltaS = front_ && (front_->songPaused || outroPaused) ? 0.0f : float(FrontEnd::deltaMs(frameWallMs_) / 1000.0) * slomo;
            song_->advance(canvas_, mixer_, deltaS);
        }
        tickMark("song timer " + fmtMs(song_->songMs()) + ", input logic + judge x" + std::to_string(song_->lastTickSteps()));
        if (front_) front_->songClockMs = song_->songMs();
        if (front_ && song_->syncCheck().measured) {
            const SongScreen::SyncCheck& sc = song_->syncCheck();
            front_->songSync = {true, sc.speed, sc.noteMs, sc.lateMs, sc.clockErrMs, sc.audioErrMs};
        }
        if (hooks_) hooks_->setPaused(front_->songPaused), hooks_->frame(*song_, song_->songMs()), tickMark("song hooks");
        if (front_) {
            perf::Scope ps(perf::Scripts);
            front_->update(frameWallMs_);
            tickMark("scripts");
        }
        song_->physics();
        tickMark("physics x" + std::to_string(song_->lastPhysicsSteps()));
        const bool more = song_->finish(canvas_, mixer_, textures_.get());
        if (front_) {
            // GH3's elements over the song (the pause menu over the frozen song).
            front_->draw(canvas_);
            if (hooks_) hooks_->draw(canvas_, song_->songMs());
            if (front_->songPaused) pauseSeen_ = pauseSeen_ || front_->flow.paused;
        }
        tickMark("render");
        overlay();
        captureMenuScreenshot(canvas_, double(SDL_GetTicksNS() - startNs_) / 1e6, song_->songMs());
        {
            perf::Scope ps(perf::Present);
            canvas_.end();
        }
        if (front_ && front_->songOutro && !front_->songKill) {
            // A request for a song (or a won song's end the scripts never
            // tear down) ends it too [I: GH3's kill_gem_scroller always comes].
            // A failed song waits under its fail menu for the player.
            if (front_->songRequest.pending) front_->songKill = true;
            else if (song_->won() && SDL_GetTicksNS() - outroAtNs_ > 60000000000ull) {
                SDL_Log("song: no kill_gem_scroller 60 s after song_won; the song ends");
                front_->songKill = true;
            }
        }
        if (front_ && front_->songKill) {
            // Quit or restart from the pause menu: the song is abandoned; a
            // restart's start_gem_scroller follows as a new request. A won
            // song's end (songOutro): the flow's kill_gem_scroller.
            const bool outro = front_->songOutro;
            front_->songKill = false, front_->songPaused = false, front_->songPlaying = false, front_->songOutro = false;
            if (hooks_) hooks_->end(!outro);
            song_.reset();
            mixer_.stop();
            input_.setInGame(false);
            if (walk_ && !outro) ++walk_->songsEnded;
            return;
        }
        // The end's pausegame (GuitarEvent_SongFailed_Spawned's after its
        // transition, under the fail menu; SongWon's before win_song) freezes
        // the song: its clock, the band, the venue [C scripts].
        if (front_ && front_->songOutro) mixer_.setPaused(front_->flow.paused);
        if (front_ && (song_->won() || song_->decided()) && !front_->songOutro) {
            // song_won: GH3's GuitarEvent_SongWon (You Rock, the songwon
            // transition) runs over the song, which goes on until the flow's
            // win_song action kills the gem scroller [C scripts win_song,
            // GuitarEvent_SongWon_Spawned, kill_gem_scroller]. Decided at
            // once (song_failed, a battle KO, a boss beaten): the C code's
            // event comes as the health runs out; GuitarEvent_SongFailed_Spawned
            // hides the highway (disable_bg_viewport), pitches the music down
            // (the songlost transition's play_outro -> end_song ->
            // Failed_Song_Pitch_Down) and opens the fail menu after the
            // transition, over the paused song [C scripts GuitarEvent_SongFailed,
            // GuitarEvent_SongFailed_Spawned, Common_SongLost_Transition].
            front_->songOutro = true;
            outroAtNs_ = SDL_GetTicksNS();
            input_.setInGame(false);
            front_->songEnded(songResult());
            if (walk_) ++walk_->songsEnded;
            return;
        }
        input_.setMenuOverSong(front_ && (front_->songPaused || front_->attractMode()));
        if (front_ && front_->songPaused &&
            ((pauseSeen_ && !front_->flow.paused) || (!pauseSeen_ && SDL_GetTicksNS() - pausedAtNs_ > 3000000000ull))) {
            // Resumed (UnPauseGame), or the scripts never paused.
            SDL_Log("song: resumed (%s)", pauseSeen_ ? "UnPauseGame" : "the scripts never paused");
            front_->songPaused = false;
            mixer_.setPaused(false);
        }
        if (!more && front_) {
            // Back to GH3's own flow (results, setlist).
            const FrontEnd::SongResult r = songResult();
            if (hooks_) hooks_->end(false);
            // GH3's SongWon / SongLost transition runs on over the venue
            // (the band's win / lose stance, cameras_win / _lose) [C data].
            outroSong_ = std::move(song_);
            outroFrom_ = outroSong_->lastMs(), outroWall_ = double(SDL_GetTicksNS()) / 1e6;
            mixer_.stop();
            input_.setInGame(false);
            front_->songEnded(r);
            if (walk_) ++walk_->songsEnded;
            return;
        }
        if (!more) {
            const PlayerStats& s = song_->stats();
            std::printf("song: %s, score %lld, %d / %d notes hit, best streak %d\n", s.failed ? "failed" : "complete",
                        static_cast<long long>(s.score), s.notesHit, s.totalNotes, s.bestRun);
            exitCode_ = s.failed ? 1 : 0;
            running_ = false;
        }
        return;
    }
    // The song's venue loads on a worker under the loading screen (owner 1.7):
    // start_gem_scroller asks (FrontEnd::preloadRequest), the song starts once it is in.
    if (front_ && disc_ && globals_ && front_->preloadRequest.serial != preloadSerial_) {
        preloadSerial_ = front_->preloadRequest.serial;
        if (songPreload_ && !songPreload_->ready()) preloadDiscard_.push_back(std::move(songPreload_));
        songPreload_.reset();
        const FrontEnd::PreloadRequest& pr = front_->preloadRequest;
        uint32_t tr = pr.transition;
        if (const char* t = SDL_getenv("GD06_TRANSITION")) tr = qbkey::key(t);
        if (!SDL_getenv("GD06_NO_VENUE") && !SDL_getenv("GD06_NO_PRELOAD"))  // GD06_NO_PRELOAD: the venue loads in the song's first frame (development aid)
            for (const SongInfo& s : songs_.songs())
                if (s.checksum == pr.song) songPreload_ = VenuePreload::launch(*disc_, *globals_, s.name, tr, pr.endMs, pr.startMs);
    }
    preloadDiscard_.erase(std::remove_if(preloadDiscard_.begin(), preloadDiscard_.end(), [](const auto& p) { return p->ready(); }),
                          preloadDiscard_.end());
    if (textures_) textures_->poll();  // the zone textures read on a worker (TextureCache::loadPakAsync)
    // The preloaded venue's uploads, a part a frame under the loading screen
    // (VenueStage::attachStep); on the song's first frame they held it ~300 ms.
    if (front_ && front_->songRequest.pending && songPreload_ && songPreload_->ready() && songPreload_->stage && !songPreload_->stage->attachDone()) {
        std::string aerr;
        songPreload_->stage->attachStep(canvas_.renderer().device(), *disc_, aerr);
        if (!aerr.empty()) SDL_Log("venue preload: %s", aerr.c_str());
    }
    if (front_ && front_->songRequest.pending && (!songPreload_ || (songPreload_->ready() && (!songPreload_->stage || songPreload_->stage->attachDone()))) &&
        !(textures_ && textures_->pending())) {
        front_->songRequest.pending = false;
        // The loading screen goes with the song's start (GH3: after its async loads) [C script start_gem_scroller].
        front_->vm().spawn(qbkey::key("destroy_loading_screen"), qb::Struct{});
        // Then the slow motion back to the practice speed (current_speedfactor;
        // 1.0 outside practice), before the song proper (gameplay-guitar.md 1, 6).
        front_->vm().setSlomo(qs::Vm::number(front_->vm().global(qbkey::key("current_speedfactor")), 1.0f));
        const SongInfo* info = nullptr;
        for (const SongInfo& s : songs_.songs())
            if (s.checksum == front_->songRequest.song) info = &s;
        std::string err;
        outroSong_.reset();
        song_ = std::make_unique<SongScreen>();
        if (songPreload_) song_->usePreload(std::move(songPreload_));
        for (int s = 0; s < 2; ++s) hadDevice_[s] = input_.padConnected(s), unplugReported_[s] = false;
        // Enhanced > CHEATS: Autoplay and No Fail Mode (as --autoplay / --no-fail).
        // The attract mode plays itself (player1_status.bot_play) [C script create_attract_mode].
        const bool autoplay = options_.autoplay || (walk_ && !walk_->playsKeys()) || SDL_getenv("GD06_AUTOPLAY") || enhanced_.on("autoplay") || front_->attractMode();
        const bool noFail = options_.noFail || enhanced_.on("no_fail") || (walk_ && walk_->playsKeys());
        // The mode and the two players (start_gem_scroller's globals).
        const FrontEnd::SongRequest& rq = front_->songRequest;
        SongSetup setup;
        setup.mode = rq.players == 2 || rq.boss ? gameModeFromKey(rq.gameMode, rq.boss != 0) : GameMode::Solo;
        setup.coopNetworkDeploy = rq.gameMode == qbkey::key("p2_coop");
        setup.coopCareer = rq.gameMode == qbkey::key("p2_career");
        // No start invincible time (MatchSetup::training) unless game_mode is
        // one Round 21 gives time: p1_quickplay, p1_career, p2_coop,
        // p2_quickplay (training, practice, tutorial, improv, p2_career,
        // battle, face-off: none; a boss battle is GameMode::Boss: none).
        {
            const uint32_t gm = rq.gameMode;
            setup.training = !(gm == qbkey::key("p1_quickplay") || gm == qbkey::key("p1_career") ||
                               gm == qbkey::key("p2_coop") || gm == qbkey::key("p2_quickplay"));
        }
        setup.difficulty = {rq.difficulty, rq.difficulty2};
        setup.rhythm = {rq.part2Rhythm[0], rq.part2Rhythm[1]};
        setup.bossProps = rq.boss;
        setup.suddenDeath = rq.suddenDeath;
        if (rq.suddenDeath) setup.startHealth = {rq.saveHealth[0], rq.saveHealth[1]};
        setup.startMs = rq.startMs, setup.devilFinish = rq.devilFinish;
        setup.endMs = rq.endMs;
        setup.speed = rq.speed, setup.slowPitch = rq.slowPitch;
        setup.random = &front_->vm().genA();  // battle draws: the scripts' generator A (stage.md 2.2)
        setup.lefty = {rq.lefty[0], rq.lefty[1]};
        // The whammy rest per player: get_resting_whammy_position reads
        // user_options resting_whammy_position_device_<n> for
        // playerN_status.controller; absent: the -0.76 default stays.
        {
            qs::Vm& vm = front_->vm();
            auto uo = vm.globalTags.find(qbkey::key("user_options"));
            for (int i = 0; i < 2 && uo != vm.globalTags.end(); ++i) {
                const qb::Value* ps = vm.global(qbkey::key(i ? "player2_status" : "player1_status"));
                const qb::Value* c = ps && ps->st ? qs::Vm::param(*ps->st, qbkey::key("controller")) : nullptr;
                if (!c) continue;
                const int dev = int(c->number());
                if (dev < 0 || dev > 6) continue;
                const std::string tag = "resting_whammy_position_device_" + std::to_string(dev);
                if (const qb::Value* r = uo->second.find(qbkey::key(tag.c_str()))) setup.whammyRest[size_t(i)] = float(r->number());
            }
        }
        // GH3's lag_calibration plus Enhanced > Calibration's audio delay
        // (judged later by it, the highway drawn later with it, #69); the
        // video delay draws the highway ahead.
        setup.audioOffsetMs = std::atof(enhanced_.get("audio_offset").c_str());
        setup.lagMs = rq.lagMs + setup.audioOffsetMs;
        setup.videoOffsetMs = std::atof(enhanced_.get("video_offset").c_str());
        // Enhanced > Timing Offset (D18): 0 by default; -66 the 360's timing.
        setup.timingOffsetMs = std::atof(enhanced_.get("timing_offset").c_str());
        // GD06_TIMING_OFFSET=<ms>: overrides it (development aid: walks start with fresh settings).
        if (const char* to = SDL_getenv("GD06_TIMING_OFFSET")) setup.timingOffsetMs = std::atof(to);
        setup.slowedTraining = (rq.gameMode == qbkey::key("training") || rq.gameMode == qbkey::key("practice") ||
                                rq.gameMode == qbkey::key("p1_training")) &&
                               rq.speed != 1.0f;  // D18: + the practice offset only with a Timing Offset
        setup.endCredits = rq.endCredits;
        setup.transition = rq.transition;
        // GD06_TRANSITION=<name>: every song starts with that transition (encore, boss, intro...; development aid).
        if (const char* tr = SDL_getenv("GD06_TRANSITION")) setup.transition = qbkey::key(tr);
        // GD06_START_AT=<song ms>: start every song there (development aid; GH3's starttime).
        if (const char* at = SDL_getenv("GD06_START_AT")) setup.startMs = std::max(0.0, std::atof(at));
        if (setup.mode == GameMode::Boss) setup.difficulty[1] = rq.difficulty;  // the 1P menu sets both [C selected_difficulty]
        // A walk's sudden death ends: player 2's autoplay keeps its Death Drains.
        if (walk_ && rq.suddenDeath) setup.autoplayFires[1] = false;
        // battle_sd: the bots hold their cards in the first song, so the
        // sudden-death retry carries some in (the walk's card check).
        if (walk_ && options_.walk == "battle_sd" && !rq.suddenDeath) setup.autoplayFires = {false, false};
        // GD06_SONG_ERROR=<text>: every song fails to start with that error
        // (development aid; the song_error walk sets it).
        const char* forcedError = SDL_getenv("GD06_SONG_ERROR");
        if (forcedError && *forcedError) err = forcedError;
        if (info) SongScreen::setGuitaristAssetContext(*globals_, qbkey::key(info->name));
        if (!info || (forcedError && *forcedError) ||
            !song_->start(*disc_, *globals_, *info, setup, autoplay, noFail, mixer_, err, textures_.get())) {
            SDL_Log("song: cannot start %s: %s", qbkey::name(front_->songRequest.song).c_str(), err.c_str());
            song_.reset();
            // Not GH3's FAIL SONG (the player did not fail it): the error,
            // then back to the setlist (songErrorStep).
            songError_ = {};
            songError_.stage = 1;
            songError_.title = info ? info->title : qbkey::name(front_->songRequest.song);
            songError_.reason = !info ? "The song is not on this disc."
                                : err.find("no XMA decoder") != std::string::npos
                                    ? "This build cannot decode the song's audio (built without FFmpeg: no XMA decoder)."
                                    : err;
        } else {
            if (walk_) {
                song_->walkEndMs_ = options_.walk == "lose" ? -1 : 20000.0;
                song_->walkFailMs_ = options_.walk == "lose" ? 10000.0 : -1;
                // Battle and boss walks play long enough for cards and attacks;
                // sudden death (and a boss) plays on to the KO.
                if (setup.mode == GameMode::Battle) song_->walkEndMs_ = setup.suddenDeath ? -1 : 60000.0;
                if (setup.mode == GameMode::Boss) song_->walkEndMs_ = -1;
                // Practice (an endtime): the section ends it (a mid-song start is past 20 s already).
                if (setup.endMs > 0) song_->walkEndMs_ = -1;
                // GD06_WALK_SONG_END_MS=<ms> (development aid): the walk's song is won at that song time instead.
                if (const char* e = SDL_getenv("GD06_WALK_SONG_END_MS")) song_->walkEndMs_ = std::atof(e);
            }
            // The song took the mixer over: a section preview still playing
            // (end_song never stopped it) is gone (walk practice checks it).
            if (front_->songPreview.active) {
                SDL_Log("practice preview: %s still playing as the song started", front_->songPreview.prefix.c_str());
                front_->songPreview.leaked = true, front_->songPreview.active = front_->songPreview.playing = false;
            }
            front_->songPlaying = true;
            song_->setHoldAfterWin(true);  // GH3's scripts end a won song (songOutro)
            // Common_Intro_Transition's GH_SFX_Intro_WarmUp: the zone's crowd
            // before the song (the port runs the transition's other entries natively) [C data].
            // The zone's own sounds (its pak's .wav: <zone>_intro, the encore cheers), indexed once a zone [C data].
            if (song_->venue()) {
                static std::set<std::string> zonesHeard;
                const std::string& z = song_->venue()->venue().zone;
                if (zonesHeard.insert(z).second) front_->sfx.addPak(*disc_, "DATA/COMPRESSED/ZONES/" + z + ".pak.xen");
            }
            // (DMCIntro's common table has it too; its cameras are the zone's cameras_dmcintro.)
            if (song_->introCameras() == "cameras_intro" || song_->transitionName() == "DMCIntro")
                front_->vm().spawn(qbkey::key("GH_SFX_Intro_WarmUp"), qb::Struct{});
            // Transition_Play's Common_<name>_TransitionSetup at the transition's
            // start: the Aerosmith entrance's and the encore's zone sounds
            // (GH_SFX_Play_aerosmith_entrance_Audio_From_Zone_Memory,
            // GH_SFX_Play_Encore_Audio_From_Zone_Memory: the zone pak's intro /
            // encore files on buss Encore_Events, the back speakers' crowd loop),
            // dmcintro's [C scripts guitar_transitions.qb, global_sound_logic.qb;
            // S: research cutscenes_r11 Q1.2 B.2, D]. The zone's own
            // <zone>_<name>_TransitionSetup runs on the zone VM (VenueStage).
            for (const char* t : {"Aerosmith_Entrance", "Encore", "DMCIntro"})
                if (song_->transitionName() == t) front_->vm().spawn(qbkey::key(std::string("Common_") + t + "_TransitionSetup"), qb::Struct{});
            // GD06_SP_CHARACTER=<id> (AXEL, JUDY, ...): player 1's character_id for
            // the Star Power stage FX (development aid: Do_StarPower_StageFX's switch).
            if (const char* ch = SDL_getenv("GD06_SP_CHARACTER"))
                if (const qb::Value* ps = front_->vm().global(qbkey::key("player1_status")); ps && ps->st) {
                    qb::Value copy = *ps;
                    copy.st = std::make_shared<qb::Struct>(*ps->st);
                    qs::Vm::set(*copy.st, qbkey::key("character_id"), qs::Vm::makeKey(qbkey::key(ch)));
                    front_->vm().setGlobal(qbkey::key("player1_status"), copy);
                }
            input_.setInGame(true);
            if (hooks_) {
                SongHooks* h = hooks_.get();
                song_->onStep = [h](SongScreen& s, double ms) { h->step(s, ms); };
                hooks_->begin(*song_);
            }
            // The HUD's texts in GH3's fonts (num_a9, num_a7, text_a6): scale x the font's line height.
            ui::UiSystem* ui = &front_->ui();
            song_->setHudText(
                [ui](Canvas& c, uint32_t font, const std::string& t, float x, float y, float scale, const std::array<uint8_t, 4>& rgba,
                     uint32_t align, const Hud2D::TextStyle& st) {
                    ui->drawText(c, font, t, x, y, scale * ui->fontLineHeight(font), rgba, align, ui::UiSystem::TextStyle{st.rot, st.sx, st.spacing});
                },
                [ui](uint32_t font, const std::string& t, float scale, float spacing) {
                    return ui->textWidth(font, t, scale * ui->fontLineHeight(font), spacing);
                });
            if (walk_) ++walk_->songsStarted;
        }
        return;
    }
    if (front_ && !front_->movieRequest.empty()) {
        const std::string movie = front_->movieRequest;
        front_->movieRequest.clear();
        // Walks skip the movies (GD06_WALK_MOVIES=1 plays them).
        // A quit during the movie (the window closed, the launcher's
        // GDUL_GAME_QUIT_AFTER) quits the game too.
        // GD06_NO_MOVIES=1 skips them outside walks too (development aid).
        // GD06_MOVIES=<name>,...: only those play (development aid: GH3_Intro without the boot's logos).
        const char* only = SDL_getenv("GD06_MOVIES");
        const bool listed = !only || ("," + std::string(only) + ",").find("," + movie + ",") != std::string::npos;
        if (((!walk_ && !restartNav_ && !SDL_getenv("GD06_NO_MOVIES")) || SDL_getenv("GD06_WALK_MOVIES")) && listed)
            if (playMovie(*disc_, movie, canvas_, mixer_, input_) == MoviePlayer::Result::Quit) running_ = false;
        return;
    }
    if (front_ && !front_->songPlaying) {
        const uint64_t nowNs = SDL_GetTicksNS();
        const double dt = std::max(0.0, frameWallMs_);
        canvas_.begin(SDL_Color{0, 0, 0, 255});
        const uint64_t dcBegin = canvas_.renderer().device().drawCalls();
        // The Enhanced backdrop, made once while the menus run (drawn unseen
        // under the first screen, which covers it).
        if (!backdrop_ && !backdropTried_ && front_->flowState() == "bootup_press_any_button_fs") prepareMenuBackdrop();
        finishMenuBackdrop(false);
        if (ports_ && ports_->isOpen()) {
            // The port's screen over a venue with the band (gd02's backdrop:
            // App::menuBackdrop), GH3's scripts waiting meanwhile.
            drawMenuBackdrop(dt);
            ports_->update(dt);
            ports_->draw(canvas_);
            front_->sfx.update();
        } else {
            // The ended song's venue under GH3's transition (its time from
            // the song's end; the results come after it) [C data Default_SongWon_Transition].
            if (outroSong_) {
                const double el = double(nowNs) / 1e6 - outroWall_;
                if (const qb::Value* t = front_ ? front_->vm().global(qbkey::key("current_transition")) : nullptr)
                    if (t->key == qbkey::key("preencore") || t->key == qbkey::key("preboss") || t->key == qbkey::key("PREAEROSMITH"))
                        outroSong_->outroCameras(outroFrom_ + el, t->key == qbkey::key("preencore")      ? "cameras_preencore"
                                                                  : t->key == qbkey::key("PREAEROSMITH") ? "cameras_preaerosmith"
                                                                                                          : "cameras_preboss");
                if (el >= outroSong_->transitionMs() || !outroSong_->drawOutro(canvas_, outroFrom_ + el)) {
                    SDL_Log("song: end transition drawn over the venue for %lld frames", outroFrames_);
                    outroSong_.reset(), outroFrames_ = 0;
                } else {
                    ++outroFrames_;
                }
            }
            front_->update(frameWallMs_);
            tickMark("scripts");
            front_->draw(canvas_);
            tickMark("render");
            if (ports_) ports_->drawItems(canvas_, front_->flowState());
            songErrorStep();
            drawSongError();
            if (restartNav_) canvas_.flush(), canvas_.fillRect(0, 0, kScreenW, kScreenH, SDL_Color{0, 0, 0, 255});  // the boot screens unseen
        }
        // A save (a flow state made by memcard_sequence_begin_*): on this
        // console no popup of its own, the screen behind kept as it was for
        // as long as the save runs (boot.md 4.8): a frame that drew nothing
        // is not presented, the overlay (FPS counter) not drawn over it.
        bool saving = false;
        if (const qb::Value* fs = front_->vm().global(qbkey::key(front_->flowState())); fs && fs->st)
            if (const qb::Value* cr = fs->st->find(qbkey::key("Create")))
                saving = cr->key == qbkey::key("memcard_sequence_begin_autosave") || cr->key == qbkey::key("memcard_sequence_begin_save");
        canvas_.flush();
        if (!saving || canvas_.renderer().device().drawCalls() != dcBegin) overlay();
        captureMenuScreenshot(canvas_, double(nowNs - startNs_) / 1e6, -1e9);  // no song
        if (options_.walk == "screen_fit") sampleScreenFit();
        // A frame that drew nothing (a screen gone, the next not drawn yet:
        // the song's end before the results) keeps the last picture (Canvas::end).
        canvas_.end(true, saving ? -1.0 : Canvas::kMaxHoldMs);
        return;
    }
    canvas_.begin(SDL_Color{0, 0, 0, 255});
    const SDL_Color white{255, 255, 255, 255}, grey{160, 160, 160, 255};
    canvas_.textCentered(640, 300, 3, white, "Guitar Hero: Aerosmith");
    if (!disc_) {
        std::string status = picker_.status();
        canvas_.textCentered(640, 360, 2, grey, status.empty() ? "Press Enter to choose your disc image" : status);
    } else {
        canvas_.textCentered(640, 360, 2, grey, message_);
    }
    canvas_.textCentered(640, 680, 1, grey, std::string(app::kDisplayName) + " " + app::kVersion);
    const double wallMs = double(SDL_GetTicksNS() - startNs_) / 1e6;
    captureMenuScreenshot(canvas_, wallMs, -1e9);  // no song
    canvas_.end();
}

// Gate 6's HUD probe (tests/walk.h): the disc's HUD elements of the song
// playing or last played, mapped to what Hud2D / Hud2P drew (render/hud_probe.h).
// Two players: Hud2P's element instances. One player: Hud2D draws by
// texture, so the n-th element with a texture counts as drawn when that
// texture was drawn at least n times in one frame; a container counts as
// drawn when something in it was. The hud_screen_elements texts by their
// Text; reset_hud_text sets each to alpha 0 at the song's start [C script],
// so a text never drawn was kept invisible by the scripts.
std::vector<WalkHost::HudElement> App::walkHudElements(bool& probed) {
    probed = false;
    const HudProbe& pr = HudProbe::get();
    if (!pr.active || !front_ || !globals_) return {};
    probed = true;
    const qs::Vm& vm = front_->vm();
    auto keyOf = [](const qb::Value* v) { return v && (v->type == qb::Type::Key || v->type == qb::Type::KeyPtr) ? v->key : 0u; };
    const uint32_t mode = keyOf(vm.global(qbkey::key("game_mode")));
    const bool boss = qs::Vm::number(vm.global(qbkey::key("boss_battle")), 0) != 0;
    const char* set = "career_hud_2d_elements";  // setup_hud's choice [C script]
    if (mode == qbkey::key("p2_coop") || mode == qbkey::key("p2_quickplay")) set = "coop_career_hud_2d_elements";
    else if (mode == qbkey::key("p2_faceoff") || mode == qbkey::key("p2_pro_faceoff")) set = "faceoff_hud_2d_elements";
    else if (mode == qbkey::key("p2_battle") || boss) set = "battle_hud_2d_elements";
    const int players = pr.twoPlayer ? 2 : 1;
    auto extend = [](uint32_t c, const std::string& suffix) {  // ExtendCRC
        for (char ch : suffix) c = qbkey::detail::kTable[(c ^ uint8_t(qbkey::detail::lower(ch))) & 0xFF] ^ (c >> 8);
        return c;
    };
    std::vector<HudElement> out;
    const qb::Value* hs = vm.global(qbkey::key(set));
    const qb::Value* els = hs && hs->st ? hs->st->find(qbkey::key("elements")) : nullptr;
    if (els && els->arr) {
        std::vector<const qb::Struct*> list;
        for (const qb::Value& e : els->arr->values)
            if (e.st) list.push_back(e.st.get());
        for (int p = 0; p < players; ++p) {
            std::vector<bool> drawn(list.size(), false);
            std::map<uint32_t, int> seenTex;
            for (size_t i = 0; i < list.size(); ++i) {
                const uint32_t id = keyOf(list[i]->find(qbkey::key("element_id")));
                if (pr.twoPlayer) drawn[i] = pr.instances.count({p, id}) > 0;
                else if (const uint32_t t = keyOf(list[i]->find(qbkey::key("texture")))) {
                    const int n = ++seenTex[t];
                    auto it = pr.textureMax.find({0, t});
                    drawn[i] = it != pr.textureMax.end() && it->second >= n;
                }
            }
            if (!pr.twoPlayer)  // containers: drawn when a child is (children follow their parents in the list)
                for (size_t i = list.size(); i-- > 0;)
                    if (drawn[i])
                        if (const uint32_t par = keyOf(list[i]->find(qbkey::key("element_parent"))))
                            for (size_t j = 0; j < i; ++j)
                                if (keyOf(list[j]->find(qbkey::key("element_id"))) == par) drawn[j] = true;
            for (size_t i = 0; i < list.size(); ++i) {
                const uint32_t id = keyOf(list[i]->find(qbkey::key("element_id")));
                if (!id) continue;
                const qb::Value* a = list[i]->find(qbkey::key("alpha"));
                out.push_back({extend(id, "p" + std::to_string(p + 1)), bool(drawn[i]), a && a->number() <= 0.0f});
            }
        }
    }
    if (const qb::Value* scr = vm.global(qbkey::key("hud_screen_elements")); scr && scr->arr)
        for (int p = 0; p < players; ++p)
            for (const qb::Value& e : scr->arr->values) {
                if (!e.st) continue;
                const uint32_t id = keyOf(e.st->find(qbkey::key("id")));
                const qb::Value* tx = e.st->find(qbkey::key("Text"));
                if (!id) continue;
                const bool d = tx && pr.texts.count({p, tx->str}) > 0;
                out.push_back({extend(id, "p" + std::to_string(p + 1)), d, true});
            }
    return out;
}

int App::run() {
    SDL_SetAppMetadata(app::kDisplayName, app::kVersion, app::kAppId);
    // Enhanced > Graphics / Audio Backend: this start's, read once (a change
    // in the menu applies on the next start). A walk starts on fresh settings
    // (local), its restart (Restart Now) on the walk's own.
    const bool restarted = !options_.startScreen.empty();
    if (options_.walk.empty()) latchStartupBackends(prefDir());
    else latchStartupBackends(restarted && !prefDir().empty() ? prefDir() + "walktest/" : std::string());
    SDL_Log("backends: graphics %s, audio %s", startupBackends().graphics.c_str(), startupBackends().audio.c_str());
    audiodev::setBackend(audioBackendAsked());  // every sound's output (audio/audio_device.h); local is SDL's devices
    Input::prepareSdl();
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
        std::fprintf(stderr, "%s: cannot start SDL: %s\n", app::kProgram, SDL_GetError());
        return 2;
    }
    // Enhanced > Graphics Backend (GDCORE-010, render/core_backend.h): local
    // (gd06's OpenGL device) or a gd-engine-core backend, decided before the
    // window: SDL3 GPU and Vulkan need a window made for their API (in the
    // launcher, prepareWindowFor asks it for one). Local and opengl3 keep the
    // OpenGL window.
    const gfx::Backend graphicsBackend = gfx::chosenBackend(startupBackends().graphics)  /* the latch above: every start, Restart Now too */;
    const bool gpuWindow = graphicsBackend == gfx::Backend::Sdl3 || graphicsBackend == gfx::Backend::Vulkan;
    SDL_WindowFlags baseFlags = SDL_WINDOW_RESIZABLE;
#ifdef __ANDROID__
    baseFlags |= SDL_WINDOW_FULLSCREEN;
#endif
    SDL_WindowFlags flags = baseFlags | gfx::prepareWindowFor(graphicsBackend);  // OpenGL (render/device.h) for local
    int winW = int(kScreenW), winH = int(kScreenH);
    // GD06_WINDOW_SIZE=<w>x<h>: another window size (development aid: other aspect ratios).
    if (const char* ws = SDL_getenv("GD06_WINDOW_SIZE")) std::sscanf(ws, "%dx%d", &winW, &winH);
    window_ = SDL_CreateWindow(app::kWindowTitle, winW, winH, flags);
    // Touch: window-normalised positions to menu units (windowToMenu, the 16:9 picture).
    input_.setTouchToMenu([this](float nx, float ny, float& mx, float& my) {
        int ww = 0, wh = 0;
        SDL_GetWindowSize(window_, &ww, &wh);
        windowToMenu(nx * float(ww), ny * float(wh), mx, my);
    });
    setAppWindowIcon(window_);
    installDesktopEntry();
    std::string error;
    gfx::setRendererBackend(graphicsBackend);
    bool rendererOk = window_ && canvas_.init(window_, error);
    if (!rendererOk && graphicsBackend != gfx::Backend::Local) {
        // The core backend did not start: local runs instead (rule 2: never a
        // black screen); an SDL3 GPU / Vulkan window is made again for
        // OpenGL first (in the launcher the shim gets its OpenGL window back).
        SDL_Log("graphics backend: %s did not start (%s); using local", gfx::backendId(graphicsBackend), window_ ? error.c_str() : SDL_GetError());
        if (gpuWindow) {
            SDL_Log("graphics backend: %s: making the window again for OpenGL (local)", gfx::backendId(graphicsBackend));
            if (window_) SDL_DestroyWindow(window_);
            window_ = SDL_CreateWindow(app::kWindowTitle, winW, winH, baseFlags | gfx::prepareWindowFor(gfx::Backend::Local));
            if (window_) setAppWindowIcon(window_);
        }
        gfx::setRendererBackend(gfx::Backend::Local);
        error.clear();
        rendererOk = window_ && canvas_.init(window_, error);
    }
    if (!rendererOk) {
        std::fprintf(stderr, "%s: cannot open the window: %s\n", app::kProgram, window_ ? error.c_str() : SDL_GetError());
        if (window_) SDL_DestroyWindow(window_);
        SDL_Quit();
        return 2;
    }
    perf::setDevice(&canvas_.renderer().device());
    if (!mixer_.open(error)) SDL_Log("audio: %s (continuing without sound)", error.c_str());
    if (const char* k = SDL_getenv("GD06_KEYS")) keys_ = std::make_unique<MenuKeys>(k);
    // Walks keep their own settings (enhanced.json, controllers.json), fresh
    // each run, out of the player's.
    if (!options_.walk.empty() && !prefDir().empty()) {
        saveDir_ = prefDir() + "walktest/";
        std::error_code ec;
        // A restart (Restart Now) keeps the walk's settings and save.
        if (!restarted) std::filesystem::remove(saveDir_ + "enhanced.json", ec);
        if (!restarted) std::filesystem::remove(saveDir_ + "controllers.json", ec);
        // The game's save too (GD06_WALK_KEEP_SAVE=1 keeps it from the last walk).
        if (!restarted && !SDL_getenv("GD06_WALK_KEEP_SAVE")) {
            std::filesystem::remove(saveDir_ + "save.json", ec);
            std::filesystem::remove(saveDir_ + "save.json.bak", ec);
        }
        std::filesystem::create_directories(saveDir_, ec);
        input_.setSaveDir(saveDir_);
        save::setFolder(saveDir_);
    }
    enhanced_.load(saveDir_.empty() ? prefDir() : saveDir_);
    if (options_.walk == "skip_intro") enhanced_.set("skip_intro", "on");  // the walk: Enhanced > Skip Intro on from the start
    applyEnhanced("");

    const std::string path = options_.dataPath.empty() ? loadRememberedPath() : options_.dataPath;
    if (!path.empty()) loadData(path);
    if (disc_) {
        // The global pak's textures (the highway, HUD and menu sprites live there) [C data].
        textures_ = std::make_unique<TextureCache>(canvas_.renderer().device());
        const uint64_t t0 = SDL_GetTicksNS();
        const int n = textures_->loadPak(*disc_, "DATA/COMPRESSED/ZONES/global.pak.xen");
        if (textures_->sharpened) SDL_Log("textures: %d sharpened (Sharper Text & Sprites)", textures_->sharpened);
        const int a = textures_->loadPak(*disc_, "DATA/COMPRESSED/PAK/axel_1.pak.xen");  // the default guitarist [I]
        SDL_Log("textures: %d from global.pak, %d from axel_1.pak (%.0f ms)", n, a, double(SDL_GetTicksNS() - t0) / 1e6);
    }
    if ((!options_.song.empty() || !options_.walk.empty()) && !disc_) {
        std::fprintf(stderr, "%s: %s\n", app::kProgram, message_.empty() ? "no disc image given" : message_.c_str());
        running_ = false, exitCode_ = 2;
    } else if (!options_.walk.empty() && !(walk_ = std::make_unique<Walk>(options_.walk))->known()) {
        std::fprintf(stderr, "%s: unknown walk '%s' (quickplay, lose, back, career, pause, glitches, coop, faceoff, proface, battle, boss, boot, mouse, gamepads, stickyaxis, enhanced_backends)\n", app::kProgram,
                     options_.walk.c_str());
        running_ = false, exitCode_ = 2;
    } else if (!options_.song.empty()) {
        const SongInfo* s = songs_.find(options_.song);
        song_ = std::make_unique<SongScreen>();
        std::string err;
        if (!s) {
            std::fprintf(stderr, "%s: no song '%s'\n", app::kProgram, options_.song.c_str());
            running_ = false, exitCode_ = 2;
            song_.reset();
        } else if (SongSetup one; one.difficulty = {options_.difficulty, options_.difficulty},
                   one.startMs = SDL_getenv("GD06_START_AT") ? std::max(0.0, std::atof(SDL_getenv("GD06_START_AT"))) : 0.0,
                   // The intro quickplay plays (GD06_TRANSITION overrides; fastintro for the 3 s one).
                   one.transition = qbkey::key(SDL_getenv("GD06_TRANSITION") ? SDL_getenv("GD06_TRANSITION") : "intro"),
                   one.timingOffsetMs = std::atof(enhanced_.get("timing_offset").c_str()),  // Enhanced > Timing Offset (D18)
                   !song_->start(*disc_, *globals_, *s, one, options_.autoplay, options_.noFail, mixer_, err, textures_.get())) {
            std::fprintf(stderr, "%s: %s\n", app::kProgram, err.c_str());
            running_ = false, exitCode_ = 2;
            song_.reset();
        } else {
            input_.setInGame(true);
        }
    } else if (disc_ && textures_ && !SDL_getenv("GD06_NO_FRONTEND")) {
        // GH3's own front end, from its boot script.
        front_ = std::make_unique<FrontEnd>(*disc_, *globals_, *textures_, canvas_.renderer().device());
        venue::CameraDirector::sharedGen = &front_->vm().genA();  // the stage's draws: generator A (stage.md 2.2)
        // Enhanced > Skip Intro (W12F-15, #169), read once at the start: the
        // movies of GH3's bootup_sequence (bootup_sequence_fs: atvi, ro_logo, ns_logo, intro)
        // are not played; the legal screen and the rest of the boot stay.
        if (enhanced_.on("skip_intro")) {
            SDL_Log("skip intro: on");
            FrontEnd* front = front_.get();
            front_->ui().skipMovie = [front](const std::string&) {
                return front->flowState() == "bootup_sequence_fs";
            };
        }
        // PlayMovie's movies play in their texture slot, with their sound
        // (ui_movies.cpp); walks keep them off unless GD06_WALK_MOVIES=1,
        // GD06_NO_MOVIES=1 too, GD06_MOVIES=<name>,... plays only those.
        front_->ui().movieMixer = &mixer_;
        {
            const bool walkMovies = envOn("GD06_WALK_MOVIES") || options_.walk == "boot_movies" || options_.walk == "boot_movies_skip";
            const bool off = (walk_ && !walkMovies) || options_.startScreen == "port_enhanced" || envOn("GD06_NO_MOVIES");
            const std::string only = SDL_getenv("GD06_MOVIES") ? "," + std::string(SDL_getenv("GD06_MOVIES")) + "," : std::string();
            front_->ui().moviePlays = [off, only](const std::string& m) {
                return !off && (only.empty() || only.find("," + m + ",") != std::string::npos);
            };
        }
        // guitar_startup runs to its end here, its legal-screen wait without
        // yielding (boot.md 2.12): its loading screen (step 1) is put on the
        // screen after every native call, at most every 16 ms, as the
        // console draws it meanwhile (boot.md 2: shown while steps 3-11 run).
        if (options_.startScreen != "port_enhanced") {
            FrontEnd* fe = front_.get();
            auto lastNs = std::make_shared<uint64_t>(0);
            front_->vm().onNative = [this, fe, lastNs] {
                if (!fe->ui().loadingScreenUp()) return;
                const uint64_t now = SDL_GetTicksNS();
                if (*lastNs && now - *lastNs < 16'000'000ull) return;
                if (*lastNs) fe->ui().advanceLoading(double(now - *lastNs) / 1e6);
                if (!*lastNs) SDL_Log("legal screen: first picture at real %.3f s", double(now) / 1e9);
                *lastNs = now;
                canvas_.begin(SDL_Color{0, 0, 0, 255});
                fe->ui().drawLoadingScreen(canvas_);
                canvas_.end();
            };
        }
        const bool started = front_->start();
        front_->vm().onNative = nullptr;
        SDL_Log("guitar_startup: %s at real %.3f s", started ? "done" : "failed", double(SDL_GetTicksNS()) / 1e9);
        if (!started) {
            SDL_Log("front end: guitar_startup did not start");
            venue::CameraDirector::sharedGen = nullptr;
            front_.reset();
        } else {
            ports_ = std::make_unique<PortScreens>(input_, *front_, enhanced_, [this](const std::string& k) { applyEnhanced(k); });
            ports_->context().action = [this](const std::string& a) { userFileAction(a); };
            // Enhanced > Graphics / Audio Backend: what runs now, and Restart Now.
            ports_->context().backendNow = [this](const std::string& key) {
                return key == "graphics_backend" ? graphicsBackendNow() : key == "audio_backend" ? audioBackendNow() : std::string();
            };
            ports_->context().restart = [this] {
                SDL_Log("restart: Restart Now (the new backends)");
                restart_ = true, running_ = false;
            };
            restartNav_ = options_.startScreen == "port_enhanced";
            if (!envOn("GD06_NO_HOOKS")) hooks_ = std::make_unique<SongHooks>(*front_, mixer_, *disc_, *textures_);
            addSongPreviewNatives(front_->vm(), *front_, mixer_, *disc_);  // practice's section preview (GD06-105)
            addVenueScriptCalls();
            // A won song's teardown by GH3's scripts: play_outro's destroy_hud
            // (the HUD), disable_bg_viewport's disable_highway (the gem
            // containers and HUDs at alpha 0), then the flow's
            // kill_gem_scroller (the song) [C scripts].
            front_->vm().onScriptEnter = [this](uint32_t name, const qb::Struct&) {
                static const uint32_t destroyHud = qbkey::key("destroy_hud"), disableHighway = qbkey::key("disable_highway"),
                                      kill = qbkey::key("kill_gem_scroller");
                if (!front_ || !front_->songOutro || !song_) return;
                if (name == destroyHud) song_->hideHud();
                else if (name == disableHighway) song_->hideHighway();
                else if (name == kill) front_->songKill = true;
            };
        }
    }
    if (walk_ && walk_->twoPlayers()) input_.setSplitKeyboard(true);  // two-player walks: player 2 on the keyboard's other half
    const bool stats = envOn("GD06_STATS");
    uint64_t statsStart = SDL_GetTicksNS();
    int statsFrames = 0;
    // GD06_QUIT_AFTER=<ms>: quits by itself (headless smoke runs).
    const char* quitAfter = SDL_getenv("GD06_QUIT_AFTER");
    startNs_ = SDL_GetTicksNS();
    static const double fixedFrameMs = SDL_getenv("GD06_FRAMETIME") ? std::atof(SDL_getenv("GD06_FRAMETIME")) : -1;
    while (running_) {
        const uint64_t frameStart = SDL_GetTicksNS();
        // GD06_FRAMETIMES=<file> (development aid): every frame's start-to-start
        // interval in ms with "song" or "menu", to measure frame pacing (#198).
        static std::FILE* frameTimes = [] { const char* f = SDL_getenv("GD06_FRAMETIMES"); return f ? std::fopen(f, "w") : nullptr; }();
        static uint64_t lastFrameStart = 0;
        if (frameTimes && lastFrameStart) std::fprintf(frameTimes, "%.3f %s\n", double(frameStart - lastFrameStart) / 1e6, song_ ? "song" : "menu"), std::fflush(frameTimes);
        lastFrameStart = frameStart;
        frameWallMs_ = fixedFrameMs > 0 ? fixedFrameMs
                       : !prevFrameStartNs_ ? -1
                       : headlessFrameMs_ > 0 ? headlessFrameMs_
                                              : double(frameStart - prevFrameStartNs_) / 1e6;
        prevFrameStartNs_ = frameStart;
        tickOrder_.clear();
        SDL_Event e;
        while (SDL_PollEvent(&e)) handleEvent(e);
        tickMark("input");
        if (keys_) {
            for (const MenuKeys::Key& k : keys_->due(double(frameStart - startNs_) / 1e6)) {
                // GD06_KEYS: a scripted button as the input layer would report it.
                if (k.mouse) {  // the mouse, as its events would (menu units)
                    if (k.mouse >= 4) menuAction(InputEvent{k.mouse == 4 ? Action::Up : Action::Down, true, SDL_GetTicksNS(), ControllerMode::Guitar, 0});
                    else menuMouse(k.mx, k.my, k.mouse == 2 ? 1 : k.mouse == 3 ? 3 : 0);
                    continue;
                }
                if (k.keycode) {  // a real key through the input layer
                    walkKey(k.keycode);
                    continue;
                }
                Action a;
                switch (k.button) {
                case 6: a = Action::Confirm; break;
                case 4: a = Action::Back; break;
                case 5: a = Action::Fret2; break;
                case 7: a = Action::Fret3; break;
                case 2: a = Action::Fret4; break;
                case 11: a = Action::Start; break;
                case 8: a = Action::StarPower; break;
                case 12: a = Action::Up; break;
                case 13: a = Action::Right; break;
                case 14: a = Action::Down; break;
                case 15: a = Action::Left; break;
                default: continue;
                }
                for (int edge : {1, -1}) {
                    if ((k.edge == 1 && edge == -1) || (k.edge == -1 && edge == 1)) continue;
                    InputEvent ev{a, edge == 1, SDL_GetTicksNS(), ControllerMode::Guitar, k.player};
                    if (song_) songEvent(ev);  // as a walk's (Start pauses)
                    else if (front_) menuAction(ev);
                }
            }
        }
        if (!disc_)
            if (std::string picked = picker_.takePicked(); !picked.empty()) loadData(picked);
        if (walk_ && front_) {
            for (const Walk::Press& p : walk_->update(*front_, front_->songPlaying, double(frameStart - startNs_) / 1e6, this,
                                                     ports_ ? ports_->current() : std::string()))
                for (bool down : {true, false}) {
                    InputEvent ev{p.a, down, SDL_GetTicksNS(), ControllerMode::Guitar, p.player};
                    if (song_) songEvent(ev);
                    else menuAction(ev);
                }
            if (walk_->done() || walk_->failed()) {
                exitCode_ = walk_->finish(*front_);
                running_ = false;
            }
            walkKeyBot();
        }
        if (!running_) break;
        if (front_) {
            // The controllers the scripts see (GetActiveControllers): the player slots with a device.
            uint32_t m = 1;
            for (int i = 1; i < 4; ++i)
                if (input_.padConnected(i)) m |= 1u << i;
            front_->activeControllers = m;
            // IsGuitarController: the slot's device is a guitar (the training
            // menu's tutorials need one) [C 0x82100D00].
            uint32_t gm = 0;
            for (int i = 0; i < Input::kPlayers; ++i)
                if (input_.guitarDevice(input_.playerDevice(i))) gm |= 1u << i;
            front_->guitarControllers = gm;
        }
        if (restartNav_) restartToEnhanced();
        frame();
        if (quitAfter && double(SDL_GetTicksNS() - startNs_) / 1e6 >= std::atof(quitAfter)) running_ = false;
        updatePointer();
        menuRepeat();
        // Enhanced > Max FPS, in the menus too (owner 11-13: they stayed at
        // 60; the front end steps GH3's scripts at a fixed 60 Hz, FrontEnd's
        // accumulator, so drawing faster does not speed them up).
        // The device keeps to it (vsync where the display's rate is a whole
        // multiple of it, its own clock otherwise: setFrameCap); it was only
        // ever given 60 at start, so 120 / 144 / 240 / Unlimited did nothing
        // on a 60 Hz display and capped at 60 on a faster one, and this
        // loop's own wait on top of the vsync could miss a refresh (GD06-118).
        // Headless runs (no vsync, the device does not pace) wait here.
        const std::string mf = enhanced_.get("max_fps");
        const int cap = mf == "unlimited" ? 0 : std::max(30, std::atoi(mf.c_str()));
        if (cap != frameCap_ && !SDL_getenv("GD06_FPS")) {
            canvas_.renderer().device().setFrameCap(cap);
            frameCap_ = cap;
            SDL_Log("frame cap: %s", cap ? std::to_string(cap).c_str() : "unlimited");
        }
        static const bool headless = [] {
            const char* d = SDL_GetCurrentVideoDriver();
            return d && std::strcmp(d, "offscreen") == 0;
        }();
        // GD06_FPS (development aid) paces a headless run too: the 60 vs 240 FPS comparison (GD06-122).
        static const int devFps = SDL_getenv("GD06_FPS") ? std::max(0, std::atoi(SDL_getenv("GD06_FPS"))) : -1;
        const int pace = devFps >= 0 ? devFps : cap;
        const uint64_t minNs = !headless ? 0 : pace == 0 ? kMinFrameNs : uint64_t(1e9 / pace);
        headlessFrameMs_ = headless && pace > 0 ? 1000.0 / pace : -1;
        frameProbe();
        const uint64_t spent = SDL_GetTicksNS() - frameStart;
        perf::frameDone(spent, song_ ? "song" : front_ ? front_->flowState() : "-");
        // GD06_FRAMELOG: every frame over 25 ms, with the screen (owner 1.7).
        static const bool frameLog = [] { const char* v = SDL_getenv("GD06_FRAMELOG"); return v && *v && *v != '0'; }();
        if (frameLog && spent > 25'000'000ull)
            SDL_Log("frame: %.1f ms at %.0f ms (%s)", double(spent) / 1e6, double(frameStart - startNs_) / 1e6,
                    front_ ? front_->flowState().c_str() : song_ ? "song" : "-");
        if (spent < minNs) SDL_DelayNS(minNs - spent);
        if (stats) {
            ++statsFrames;
            const uint64_t now = SDL_GetTicksNS();
            if (now - statsStart >= 2'000'000'000ull) {
                SDL_Log("stats: %.1f fps", statsFrames * 1e9 / double(now - statsStart));
                statsStart = now, statsFrames = 0;
            }
        }
    }
    // Restart Now as a walk's last act: the walk is over (it goes on in the
    // restarted game's walk, runApp).
    if (restart_ && walk_ && front_) walk_->endAtRestart(), exitCode_ = walk_->finish(*front_);
    song_.reset();
    outroSong_.reset();  // its venue's GPU objects before the device
    if (backdropWork_.valid()) backdropWork_.wait();
    if (warmup_.valid()) warmup_.wait();
    backdrop_.reset(), backdropPending_.reset(), backdropChart_.reset();  // the menu backdrop's too
    ports_.reset();
    hooks_.reset();
    venue::CameraDirector::sharedGen = nullptr;
    front_.reset();
    textures_.reset();
    mixer_.stop();
    input_.close();
    mixer_.close();
    canvas_.shutdown();
    SDL_DestroyWindow(window_);
    SDL_Quit();
    return exitCode_;
}

}  // namespace

// The Enhanced options that set the engine's statics (the picture, the
// rules' switches): every one takes effect at once, from the next frame
// (Sharper Text & Sprites from the next start, as its help says). App and
// --enhancedtest (GD06-118) apply them through here.
void applyEnhancedGlobals(const EnhancedStore& st) {
    VenueStage::particlesOn = st.get("particles") != "none";
    Particles::density = st.get("particles") == "2x" ? 2.0f : 1.0f;  // it did nothing before GD06-118
    // The picture: Enhanced's chain (render/enhanced_fx) and the world's resolution.
    auto idx = [&](const char* k, std::initializer_list<const char*> vals) {
        int i = 0;
        for (const char* v : vals) {
            if (st.get(k) == v) return i;
            ++i;
        }
        return 0;
    };
    gfx::PostSettings& ps = VenueStage::post;
    ps.aa = gfx::PostSettings::AA(idx("antialiasing", {"none", "fxaa", "ssaa", "taa"}));
    ps.fsr1 = st.get("ai_upscaling") == "fsr1";
    ps.fsrScale = 1.0f / std::array<float, 3>{1.5f, 1.7f, 2.0f}[size_t(idx("ai_upscaling_mode", {"quality", "balanced", "performance"}))];
    // Bloom: None turns GH3's own off; Original is GH3's alone; 2x / 3x add the port's glow over it.
    ps.gameBloom = st.get("bloom") != "none";
    ps.bloom = idx("bloom", {"none", "original", "2x", "3x"});
    if (ps.bloom == 1) ps.bloom = 0;
    ps.cinematic = st.on("cinematic_color");
    ps.grade = idx("color_grade", {"off", "warm", "cold", "vintage", "noir", "neon", "sepia"});
    ps.grain = idx("film_grain", {"none", "light", "medium", "strong", "stronger"});
    ps.chromatic = idx("chromatic", {"none", "light", "medium", "strong"});
    Player::forgivingHopos = st.get("hopo_mode") == "forgiving";
    Player::easyChords = st.on("easy_chords");
    // Enhanced > CHEATS (issue #94): the extra cheats, off unless enabled.
    // cheat_unlock_all is run at the main menu (front_end) / on a live toggle
    // (App::applyEnhanced); these flags gate the in-song effects per frame.
    qs::Vm::unlockAllCheat = st.on("cheat_unlock_all");
    Player::maxMultiplier = st.on("cheat_multiplier");
    Player::fullStarPower = st.on("cheat_full_sp");
    Highway2D::hyperspeed = st.on("cheat_hyperspeed");
    VenueStage::extras.shadowsAll = st.on("shadows_all");
    VenueStage::extras.moreLights = idx("more_lights", {"none", "1.5x", "2x", "2.5x"});
    VenueStage::extras.lightDust = idx("light_dust", {"none", "1.5x", "2x", "2.5x"});
    TextureCache::sharp = st.on("sharp_ui");  // from the next start (the textures load at boot)
    venue::CameraDirector::noShake = st.on("no_shaky_cam");
    qs::Vm::cutContent = st.on("cut_content");
    ps.ssao = idx("ssao", {"none", "light", "medium", "strong", "stronger"});
    ps.sharpen = idx("sharpening", {"off", "low", "high"});
    ps.starBlur = idx("star_blur", {"none", "light", "medium", "strong", "stronger"});
    ps.bokeh = idx("bokeh", {"none", "light", "medium", "strong", "stronger"});  // 2: GH3's own
    // HDR: Emulated runs the chain's auto exposure and filmic tone map over
    // the venue (render/enhanced_fx). True HDR needs an HDR window surface
    // gd06 does not make yet (gd03's render/hdr_output): a saved "true" plays
    // as Emulated. It was not read at all before GD06-118.
    ps.hdr = st.get("hdr") == "none" ? 0 : 1;
    ps.hdrPeak = 1;
    VenueStage::internalHeight = std::atoi(st.get("internal_res").c_str());
    // Remove All Effects: every effect off at once, GH3's own too (its
    // bloom, depth of field, colour transforms, flashes) and the camera's
    // shake; the rows keep their values (GDALL-002, gd02's GD02-129).
    ps.original = !st.on("no_effects");
    if (!ps.original) {
        ps.bloom = ps.grade = ps.grain = ps.chromatic = ps.ssao = ps.sharpen = ps.starBlur = ps.bokeh = 0;
        ps.cinematic = false;
        VenueStage::extras.shadowsAll = false;
        VenueStage::extras.moreLights = VenueStage::extras.lightDust = 0;
        venue::CameraDirector::noShake = true;
    }
}

// Enhanced > Graphics / Audio Backend > Restart Now (universal-menus.md
// "Backends"): the App ends and starts again in the same process (in the
// launcher too: the module keeps running and gets the launcher's window
// again), no boot screens, back on Enhanced Options. A walk goes on as
// "<walk>_restarted" (tests/walk.h).
int runApp(const Options& options) {
    Options o = options;
    for (;;) {
        bool restart = false;
        int r;
        {
            App app(o);
            r = app.run();
            restart = app.restartAsked();
        }
        if (!restart || r != 0) return r;
        SDL_Log("restart: Enhanced Options asked for a restart (the new backends)");
        // In the launcher the launcher starts the game again, as a new Play
        // (its controllers and window handed over again: in the module they
        // were lost, GDUL-028); on its own the game starts again from its start.
        if (const char* h = SDL_getenv("GD_LAUNCHER_HOSTED"); h && h[0] == '1') return 75;  // GD_GAME_EXIT_RESTART
        const std::string walk = o.walk;
        o = options;
        o.song.clear();
        o.startScreen.clear();
        if (!walk.empty()) o.walk = walk + "_restarted", o.startScreen = "port_enhanced";  // a walk checks the backends there
    }
}

std::string startupGraphicsBackend() {
    if (!startupBackends().latched) latchStartupBackends(prefDir());  // asked before App::run read it
    return startupBackends().graphics;
}

std::string startupAudioBackend() {
    if (!startupBackends().latched) latchStartupBackends(prefDir());
    return startupBackends().audio;
}
