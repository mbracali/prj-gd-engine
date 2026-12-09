// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "input/input.h"

class FrontEnd;
class PortScreens;
class VenueStage;

// What the port's walks (mouse, gamepads, stickyaxis) reach in the app.
struct WalkHost {
    virtual ~WalkHost() = default;
    // The mouse in menu units: button 0 a move (hover), 1 a left click, 3 a right click.
    virtual void walkMouse(float x, float y, int button) = 0;
    // A real key (an SDL_Keycode), pressed and released through the input layer.
    virtual void walkKey(int keycode) = 0;
    virtual PortScreens* walkPorts() = 0;
    virtual Input& walkInput() = 0;
    virtual std::string walkSaveDir() = 0;
    virtual std::string walkEnhanced(const std::string& key) = 0;
    virtual void walkSetEnhanced(const std::string& key, const std::string& value) = 0;
    // screen_fit (W12F-20): the window made w x h points (windowed), and
    // Enhanced > Screen Fit checked in `mode` ("fit" / "stretch"): the
    // picture's rect, the mouse / touch mapping and the last frame's sides.
    // "" when it holds, else what does not.
    virtual void walkWindowSize(int, int) {}
    virtual std::string walkScreenFit(const std::string&) { return "no screen fit probe in this build"; }
    // The song (its streams on the mixer) still alive (check:song_quiet).
    virtual bool walkSongAudio() { return false; }
    // The playing song's venue (check:band_motion); null: none.
    virtual VenueStage* walkVenue() { return nullptr; }
};

// --walktest <walk>: plays through GH3's own menus with scripted buttons
// (kickoff rule 1: the real user path), headless with
// SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy. Each step waits for a
// flow state (ui_flow_manager_state[0]) or for a song to be playing / over,
// then presses its buttons. The walk passes when every step was reached.
// The port's own screens' walks (docs/guidelines/universal_launcher.md "Tests
// every game keeps"): mouse (the mouse alone: main menu -> OPTIONS ->
// ENHANCED -> In-Game Max FPS's dropdown set to 60 -> right click -> the
// help bar's BACK -> main), gamepads (the yellow fret -> GAMEPADS -> the
// keyboard's Whammy rebound to E and saved -> back -> the help bar's
// GAMEPADS) and stickyaxis (an adapter's D-pad on an axis resting off
// centre presses nothing). Walks keep their settings in the save folder's
// walktest/, fresh each run.
class Walk {
public:
    explicit Walk(const std::string& name);
    bool known() const { return !steps_.empty(); }
    // A two-player walk (player 2 on the keyboard's other half).
    bool twoPlayers() const { return twoPlayers_; }
    // A button and the player (controller) pressing it.
    struct Press {
        Action a;
        int player = 0;
    };
    // Called every frame: the buttons to press now. `port`: the port's open
    // screen ("port_gamepads", "port_enhanced"), which stands for the flow
    // state while open.
    std::vector<Press> update(FrontEnd& fe, bool songPlaying, double nowMs, WalkHost* host = nullptr, const std::string& port = "");
    // Every action the menus got (the app counts them; stickyaxis checks them).
    void countPress(Action a) { ++presses_[size_t(a)]; }
    bool done() const { return step_ >= steps_.size(); }
    // Restart Now as the walk's last act (Enhanced's backends): the walk is
    // over once its last step's acts are done (the restarted game's walk,
    // "<walk>_restarted", goes on).
    void endAtRestart() {
        if (!steps_.empty() && step_ + 1 == steps_.size() && key_ >= steps_.back().keys.size()) step_ = steps_.size();
    }
    void sawQuit() { quitSeen_ = true; }  // the main menu's three-Back quit
    bool failed() const { return failed_; }
    // The exit code and a summary line.
    int finish(FrontEnd& fe) const;
    // Song counters the walk checks (set by the app).
    int songsStarted = 0, songsEnded = 0;
    // The keyboard walk (#70, GD10-115): the app plays the song on the
    // keyboard's keys (App::walkKeyBot), not autoplay, and counts here: the
    // notes pressed (200 ms ago or more) and hit, the frames a sustain was held (with the Whammy
    // key down), the lowest whammy value with the key down on one and the
    // highest without it.
    bool playsKeys() const { return name_ == "keyboard"; }
    int keyNotes = 0, keyHits = 0, keyHoldFrames = 0, keyWhammyFrames = 0;
    float keyWhammy = 1, keyRest = 0;

private:
    // A button, or an act of the port's walks ("click:menu:<element>",
    // "check:...", see walk.cpp), after `delayMs`.
    struct Op {
        Action a = Action::Confirm;
        std::string act;
        double delayMs = 300;
        int player = 0;  // the controller pressing it (1: player 2's)
        Op(Action x, double d = 300) : a(x), delayMs(d) {}
        Op(const char* s, double d = 300) : act(s), delayMs(d) {}
        Op(std::string s, double d = 300) : act(std::move(s)), delayMs(d) {}
        static Op p2(Action x, double d = 300) {
            Op o(x, d);
            o.player = 1;
            return o;
        }
    };
    struct Step {
        std::string state;          // flow state to wait for ("song" / "song_over": the song)
        std::vector<Op> keys;       // pressed one per 300 ms once reached
        double timeoutMs = 60000;
        bool optional = false;      // skipped when the next step's state comes first
    };
    std::string name_;
    bool twoPlayers_ = false;
    std::vector<Step> steps_;
    size_t step_ = 0;
    size_t key_ = 0;
    double reachedAt_ = -1, stepStart_ = 0, lastKey_ = 0;
    bool autoShot_ = false;  // GD07_WALK_SHOTS: this step's screenshot taken
    bool failed_ = false;
    double songSeenAt_ = -1;      // when the song (still playing) started, walk time
    bool loadingChecked_ = false;
    // A loading screen (its tip) seen since the last song; songs started
    // without one (every song after the first had none: is_changing_levels).
    bool loadingSeen_ = false;
    int songsWithoutLoading_ = 0;
    std::string failure_;
    // The help bar's glyphs on their pills (GD10-062); fails the walk if not.
    void checkHelpBar(FrontEnd& fe, const std::string& where);
    std::vector<std::string> log_;
    std::vector<std::string> menuShots_;  // shot:<name> ops taken (the menus walk)
    // uitest: every flow state with a Create script, started in turn.
    bool uitest_ = false;
    std::vector<uint32_t> states_;
    size_t stateIdx_ = 0;
    double stateAt_ = -1;
    size_t created0_ = 0;
    int empty_ = 0;
    std::vector<std::string> emptyStates_;
    // uitest mouse-coverage audit: focusable menu items summed over every state
    // that had a focused menu, and how many the mouse can hit (menuHitCoverage).
    int uiMenuStates_ = 0, uiMouseFocusable_ = 0, uiMouseHittable_ = 0;
    std::vector<std::string> uiMouseGapStates_;   // a state missing some items (partial gap)
    std::vector<std::string> uiMouseDeadStates_;  // a menu with items but none hittable (a dead screen)
    // 7.8 online disabled: greyed online-entry items seen across the walk, and
    // any that stayed selectable (must be 0).
    int uiOnlineSeen_ = 0, uiOnlineFocusable_ = 0;
    void uiStep(FrontEnd& fe, double now);
    // An act; false fails the walk (failure_ says why).
    bool act(const std::string& what, FrontEnd& fe, WalkHost& host);
    std::array<int, size_t(Action::Start) + 1> presses_{};
    int sideBase_ = 0, rightBase_ = 0;
    uint64_t crowdMark_ = 0, crowdMarkAt_ = 0;  // mark:crowd (check:crowd_rate)
    int seek_ = 0;  // setlist:<song> presses so far
    // fuzz:<n> (the fuzz walk): presses left, the random state, when a menu
    // was last seen focused and the presses made.
    int fuzzLeft_ = -1;
    uint32_t fuzzRng_ = 1;
    double fuzzOkAt_ = -1;
    int fuzzPresses_ = 0;
    unsigned adapter_ = 0;  // stickyaxis: the virtual adapter (SDL_JoystickID)
    bool expectQuit_ = false, quitSeen_ = false;
};
