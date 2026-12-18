// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// The Jam! application: window, graphics backend (Vulkan by default, then
// SDL3 GPU, then OpenGL3: never a black screen), the loop, input, the screen
// stack and the FPS counter.
//
// Dev aids: --shot <file.png> [--shot-delay <s>] saves the frame and quits;
// --walk <name> drives the menus by script (app/walks.cpp); --selftest runs
// the headless checks and exits 0 on success; --windowed forces a window.
#include <SDL3/SDL.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "app/input.h"
#include "app/screen.h"
#include "render/frame.h"
#include "render/gfx.h"

namespace gd00 {

struct LaunchOptions {
    std::string shotPath;
    float shotDelay = 2.5f;
    std::string walk;
    bool selftest = false;
    bool windowed = false;
    std::string backend;  // overrides the setting ("vulkan", "sdl3", "opengl3")
    // Disc images to read songs from: --disc <path> and the launcher's
    // extra discs (module mode). The song library adds the launcher's saved discs.
    std::vector<std::string> discs;
    // Run by the Universal Launcher (module): its window and window mode are
    // the launcher's; res/ sits next to the module (resDir).
    bool hosted = false;
    std::string resDir;
};

class App {
public:
    int run(const LaunchOptions& opt);

    Gfx& gfx() { return gfx_; }
    const Pointer& pointer() const { return pointer_; }
    float time() const { return time_; }
    const std::string& resDir() const { return resDir_; }
    const std::string& saveDir() const { return saveDir_; }
    const std::string& backendName() const { return backendName_; }

    // Screen stack.
    void push(std::unique_ptr<Screen> s);
    void pop();
    // Pops every screen above the main menu ("MAIN MENU" from deep inside).
    void popToRoot() { pendingPops_ = int(screens_.size()); }
    Screen* top() const { return screens_.empty() ? nullptr : screens_.back().get(); }
    size_t depth() const { return screens_.size(); }

    // Sends an action as if a button was pressed (legend clicks, walks).
    void send(Action a);
    const LaunchOptions& options() const { return opt_; }
    // Walks / tests: a mouse click at a canvas point (as SDL's events would make it).
    // GD00_SDL_MOUSE=1: pushed as real SDL motion / button events in window
    // coordinates, to test the whole pointer path (scaling included).
    void injectClick(float x, float y);
    void quit() { running_ = false; }
    // The player closed the window (the OS close button): the whole game
    // closes, and in the launcher the launcher too (main.cpp, module_entry.cpp).
    bool windowClosed() const { return windowClosed_; }
    // A widget under the pointer uses this frame's wheel (the jukebox's
    // volume): it is not turned into Up / Down for the top screen.
    void claimWheel() { wheelClaimed_ = true; }
    // Back pressed on the main menu's root: three presses within 1.6 s quit.
    void rootBack();
    // Runs `fn` on the main thread before the next frame (from worker threads).
    void post(std::function<void()> fn);

    // Shared per-frame hooks the main menu registers (background, widgets).
    std::function<void(Gfx&)> drawBackground;
    // A text field with keyboard focus (ui/text_entry.cpp): SDL key-down and
    // text-input events go here first; true = consumed (no menu Action).
    std::function<bool(const SDL_Event&)> textInput;
    SDL_Window* window() const { return window_; }

    // The legend (help bar) drawn bottom-left from the top screen's items;
    // returns the hit boxes for clicks.
    void drawLegend(Gfx& g, const std::vector<LegendItem>& items, float x, float y);

    static Color fretColor(Action a);

private:
    bool initWindowAndDevice(std::string& error);
    void applyWindowMode();
    void applyRenderSettings();
    void handleEvent(const SDL_Event& e);
    void toCanvas(float wx, float wy);  // window point -> pointer_.x / y
    void frame(float dt);
    void drawOverlay(Gfx& g);
    PostParams postParams() const;
    void captureShot();

    LaunchOptions opt_;
    SDL_Window* window_ = nullptr;
    std::unique_ptr<rd::Device> device_;
    std::string backendName_;
    Gfx gfx_;
    Frame frame_;
    std::vector<std::unique_ptr<Screen>> screens_;
    // push / pop from inside a screen (a click handled in update, an action)
    // wait here until no loop runs over screens_ (applyScreenChanges).
    std::vector<std::unique_ptr<Screen>> pendingPush_;
    int pendingPops_ = 0;
    void applyScreenChanges();
    Pointer pointer_;
    float pointerIdle_ = 0;
    float wheelAccum_ = 0;  // trackpad scrolling, to whole notches
    float time_ = 0;
    bool running_ = true;
    std::string resDir_, saveDir_;
    // held-direction repeat
    Action held_ = Action::None;
    float heldTime_ = 0, repeatTime_ = 0;
    // FPS counter
    float fpsAccum_ = 0;
    int fpsFrames_ = 0;
    float fps_ = 0;
    // legend click boxes (canvas units) from the last frame
    struct LegendHit {
        float x, y, w, h;
        Action a;
    };
    std::vector<LegendHit> legendHits_;
    // Touch controls (Enhanced > Controls): a virtual d-pad, bottom centre.
    bool touchPadVisible() const;
    void touchPadRects(LegendHit out[4]) const;
    float lastTouch_ = -100;
    std::vector<std::function<void()>> posted_;
    SDL_Mutex* postMutex_ = nullptr;
    int escCount_ = 0;
    float escTimer_ = 0;
    bool settingsDirty_ = false;
    bool shotDone_ = false;
    bool windowClosed_ = false;
    bool wheelClaimed_ = false;
};

}  // namespace gd00
