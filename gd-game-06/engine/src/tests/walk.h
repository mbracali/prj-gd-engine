// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "input/input.h"

class FrontEnd;
class PortScreens;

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
    // The song error screen's stage (App::SongError: 0 none, 1 shown, 2-3 leaving); -1: no probe.
    virtual int walkSongError() { return -1; }
    // Gate 6's HUD check (check:hud): the HUD's element instances of the
    // song playing or last played (Hud2D for one player, Hud2P for two): each
    // element_id of g_hud_2d_struct_used's elements and each id of
    // hud_screen_elements, extended with its player's text ('p1' / 'p2', as
    // ExtendCRC) - one per instance - whether it was drawn at least once
    // since that song started, and whether its own state kept it invisible
    // the whole time (alpha 0 / hidden by the scripts or the element data:
    // the event texts, "Star Power Ready", start at alpha 0). `probed`
    // false: no HUD probe in this build.
    struct HudElement {
        uint32_t id = 0;
        bool drawn = false, invisible = false;
    };
    virtual std::vector<HudElement> walkHudElements(bool& probed) {
        probed = false;
        return {};
    }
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
    // The keyboard walk (#70, GD06-115): the app plays the song on the
    // keyboard's keys (App::walkKeyBot), not autoplay, and counts here: the
    // notes pressed (200 ms ago or more) and hit, the frames a sustain was held (with the Whammy
    // key down), the lowest whammy value with the key down on one and the
    // highest without it.
    bool playsKeys() const { return name_ == "keyboard" || name_ == "boss_keys"; }
    int keyNotes = 0, keyHits = 0, keyHoldFrames = 0, keyWhammyFrames = 0;
    // A battle on the keys (boss_keys, GD06-120): power-ups the player got,
    // fired, attacks received; frames with frets dead (Whammy / Broken
    // String) and whether they are at the end; the notes judged and hit
    // since the last attack's dead frets came back.
    int keyCards = 0, keyFired = 0, keyReceived = 0, keyDeadFrames = 0, keyRecoveries = 0, keyWhammyAttackFrames = 0;
    unsigned long long keyWhammyBars = 0;  // frames the Whammy attack's bar was drawn
    bool keyDeadNow = false;
    int keyNotesAtRecover = 0, keyHitsAtRecover = 0;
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
    bool failed_ = false;
    double songSeenAt_ = -1;      // when the song (still playing) started, walk time
    bool loadingChecked_ = false;
    // A loading screen (its tip) seen since the last song; songs started
    // without one (every song after the first had none: is_changing_levels).
    bool loadingSeen_ = false;
    int songsWithoutLoading_ = 0;
    std::string failure_;
    std::vector<std::string> log_;
    std::map<SDL_FingerID, std::pair<float, float>> fingers_;  // the walk's fingers (finger:), where they landed
    // uitest: every flow state with a Create script, started in turn.
    bool uitest_ = false;
    std::vector<uint32_t> states_;
    size_t stateIdx_ = 0;
    double stateAt_ = -1;
    // --uitest's last part: the song won's exploding "You Rock!" (PhysicsElements).
    // mouseall's last part: every flow state --uitest starts, each focused
    // menu item and help-bar pill hit by the mouse (mouseStateCheck).
    bool mouseEnum_ = false;
    std::vector<std::pair<std::string, std::string>> capStates_;  // capshots: flow state, capture name
    bool capShot_ = false;
    double capDownAt_ = -1;
    std::vector<uint32_t> traceIds_;  // trace:
    double traceUntil_ = -1, traceAt_ = -1;
    // battle_sd: what the song end's sudden death showed (watch:sudden_death
    // on, every frame: the longest "Sudden Death!" read off you_rock_physics'
    // drawn letters, the two helper texts drawn, its sound playing), and the
    // song clock's first value of each song (the restart's -3.0 s).
    bool sdWatch_ = false, sdHelper_[2] = {false, false}, sdSound_ = false;
    std::string sdText_;
    bool prevPlaying_ = false;
    double songFirstClock_ = 0;
    int mouseStates_ = 0, mouseStatesWith_ = 0, mouseItems_ = 0, mouseItemsOk_ = 0, mouseItemsOff_ = 0, mousePills_ = 0, mousePillsOk_ = 0;
    std::vector<std::string> mouseFails_;
    void mouseStateCheck(FrontEnd& fe, const std::string& state);
    int physPhase_ = 0;
    double physAt_ = -1;
    std::string physResult_;
    size_t created0_ = 0;
    int empty_ = 0;
    std::vector<std::string> emptyStates_;
    void uiStep(FrontEnd& fe, double now);
    // fuzz (--walktest fuzz [--seed N]): random buttons over the menus for
    // kFuzzMs, then Back (Confirm on a screen Back leaves as it is) home to
    // the main menu. Fails on a softlock: the flow state unchanged, no song
    // and no port screen for kFuzzStuckMs of presses; or the main menu not
    // reached within kFuzzHomeMs of menu time (a song's time not counted).
    bool fuzz_ = false;
    uint32_t seed_ = 1;
    std::mt19937 rng_;
    double fuzzStart_ = -1, fuzzNext_ = 0, fuzzStateAt_ = 0, fuzzHomeMs_ = 0, fuzzLast_ = 0;
    std::string fuzzState_;
    int fuzzPresses_ = 0, fuzzSongs_ = 0, fuzzSame_ = 0;
    bool fuzzHome_ = false, fuzzWasSong_ = false, fuzzNoQuit_ = false;
    std::map<std::string, int> fuzzVisited_;
    std::vector<Press> fuzzStep(FrontEnd& fe, bool songPlaying, double now, const std::string& port);
    // An act; false fails the walk (failure_ says why).
    bool act(const std::string& what, FrontEnd& fe, WalkHost& host);
    // --nativetest: calls each native of boot.md 4.7 as a script line would
    // and prints its answer; false when one differs from the spec.
    bool nativeTest(FrontEnd& fe);
    std::array<int, size_t(Action::Start) + 1> presses_{};
    int sideBase_ = 0, rightBase_ = 0;
    int greenBase_ = 0, orangeBase_ = 0;  // lefty: Fret0 / Fret4 presses before the pad's A
    int seek_ = 0;  // setlist:<song> presses so far
    unsigned adapter_ = 0;  // stickyaxis: the virtual adapter (SDL_JoystickID)
    bool expectQuit_ = false, quitSeen_ = false;
};
