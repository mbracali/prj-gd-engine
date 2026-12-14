// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include "script/random.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "data/qb.h"
#include "data/qbkey.h"
#include "script/bytecode.h"
#include "script/globals.h"

// The QScript virtual machine: runs GH3's own compiled scripts (lesson L1),
// with the engine's C functions as natives. docs/qscript.md has the
// semantics and their sources.
//
// A script runs line by line. A line is a call (`Name params...`), an
// assignment to a local (`<arg> x = expr` or `x = expr`), or control flow
// (if / else / elseif / endif with the compiler's forward offsets, begin /
// repeat [n] / break, switch / case / default with short jumps, return).
// Calls take a struct of parameters built from the rest of the line:
// `name = value`, bare names (flags), `<...>` (all the caller's
// parameters), inline structs (merged). A script's parameters are its
// locals; `return x = v` merges into the caller's. Natives get the
// parameters and the calling script and return true / false (what an `if`
// tests). Spawned scripts run each frame until they end; Wait suspends.
namespace qs {

class Vm;
struct Exec;
struct ScriptRun;

// A native (C function): returns the call's truth value.
using Native = std::function<bool(Vm& vm, ScriptRun& run, qb::Struct& params)>;

struct CodeCache {
    std::vector<Token> tokens;
    uint32_t name = 0;
};

// One script running: its call stack of frames.
struct Frame {
    std::shared_ptr<const CodeCache> code;
    size_t pc = 0;  // token index
    std::shared_ptr<qb::Struct> locals;
    struct Loop {
        size_t start;      // token after `begin`
        int64_t remaining; // -1: forever
    };
    std::vector<Loop> loops;
    bool arrivedByJump = false;  // the current token was reached by a jump (elseif)
};

struct ScriptRun {
    uint32_t id = 0;
    uint32_t name = 0;
    std::vector<Frame> frames;
    double waitUntilMs = -1;  // the port's loading-screen hold (the VM clock)
    // Wait in seconds (boot.md 4.7): its length (ms truncated, x 0.001) and
    // the frame deltas summed as 32-bit floats, its start frame included.
    float waitLenS = -1, waitSumS = 0;
    bool waitTrue = false;    // ... on the unscaled clock (Wait ... ignoreslomo) [boot.md 4.4]
    int waitFrames = 0;       // Wait n frames
    std::function<bool()> waitFor;  // a native's own wait condition (true: go on)
    bool finished = false;
    bool paused = false;
    uint32_t spawnedBy = 0;
    qb::Struct lastReturn;      // the parameters of the last `return` (a condition's value)
    bool returned = false;
    uint32_t type = 0;        // SpawnScriptNow ... id / type (for KillSpawnedScript)
    uint32_t object = 0;      // the object (screen element id) the script runs on, 0: none
    bool handler = false;     // an event handler's run: it outlives its element (a pad_choose that destroys its menu)
    bool busy = false;        // executing now (a pump inside a condition skips it)
    const ScriptRun* caller = nullptr;  // a condition's run: the run whose `if` called it
    // Whether a script of that name is on this run's stack, or its caller's.
    bool calledFrom(uint32_t script) const {
        for (const ScriptRun* r = this; r; r = r->caller)
            for (const Frame& f : r->frames)
                if (f.code && f.code->name == script) return true;
        return false;
    }
};

struct VmStats {
    uint64_t lines = 0, calls = 0, nativeCalls = 0, scriptCalls = 0;
    size_t unhandled = 0;  // distinct unknown names called
};

class Vm {
public:
    // Enhanced > Enable Cut Content (StructureContains ... debug_only reads false; set by the app).
    static inline bool cutContent = false;
    // Enhanced > CHEATS > Unlock Everything (issue #94; set by the app): run
    // GH3's own unlock-everything cheat once the main menu is reached.
    static inline bool unlockAllCheat = false;
    explicit Vm(Globals& globals);
    Vm(const Vm&) = delete;  // genAPtr_ may point at its own genA_
    Vm& operator=(const Vm&) = delete;

    Globals& globals() { return g_; }
    void addNative(const std::string& name, Native fn);
    void addNative(uint32_t key, Native fn) { natives_[key] = std::move(fn); }
    // The native registered for `key` (empty: none), to wrap it.
    Native native(uint32_t key) const {
        auto it = natives_.find(key);
        return it == natives_.end() ? Native{} : it->second;
    }
    // The native registered under `name` (empty if none): a wrapper keeps it.
    Native native(const std::string& name) const;
    bool hasNative(uint32_t key) const { return natives_.count(key) != 0; }
    // Runs a native for an object's member call; false if there is none.
    bool callNative(uint32_t key, ScriptRun& run, qb::Struct& params) {
        auto it = natives_.find(key);
        return it != natives_.end() && it->second(*this, run, params);
    }

    // Runs a script to its end or its first wait, synchronously (a call from
    // the engine); returns false if `name` is not a script. Its run keeps
    // going on update() when it waits.
    // `object`: the screen element it runs on (an event handler's element).
    bool run(uint32_t name, const qb::Struct& params, bool* result = nullptr, uint32_t object = 0);
    // A script (or native) called as a condition from a native, its return
    // value as true / false (`fastif should_play_boss_intro`).
    bool condition(ScriptRun& run, uint32_t name, qb::Struct& params) { return callForValue(run, name, params); }
    // Starts a script as a spawned one (runs from the next update).
    uint32_t spawn(uint32_t name, const qb::Struct& params, uint32_t spawnedBy = 0);
    // Runs a just-spawned script now, up to its first wait.
    void runNow(uint32_t id);
    // One game frame (boot.md 4.5: one pass per displayed frame): every
    // spawned script runs once. `dtMs` is the frame's delta time (4.6:
    // already clamped and scaled by the slow-motion factor), `trueDtMs` the
    // same before the slow-motion factor (-1: the same as dtMs).
    void update(double dtMs, double trueDtMs = -1);
    // The game clock: the sum of the frames' delta times (Wait n seconds).
    double clockMs() const { return clockMs_; }
    // The sum of the unscaled delta times (Wait ... ignoreslomo).
    double trueClockMs() const { return trueClockMs_; }
    // Game frames run so far (update calls).
    uint64_t frame() const { return frame_; }
    // The real time in ms, not slowed (GetTrueStartTime / GetTrueElapsedTime:
    // the legal screen's wait runs without yielding, boot.md 2.12).
    static double realMs();
    // SetSlomo's factor (boot.md 4.6: delta time = frame time x it; 1.0 unless a script sets it).
    float slomo() const { return slomo_; }
    void setSlomo(float f) { slomo_ = f; }
    // SetSpawnInstanceLimits max = n management = ignore_spawn_request on a
    // script: a start of it while n copies run does nothing (boot.md 4.4).
    void setSpawnLimit(uint32_t script, int max) { spawnLimit_[script] = max; }
    // Called after every native call (the app keeps the legal screen on the
    // screen while guitar_startup's loads run, boot.md 2.1-2.12).
    std::function<void()> onNative;
    void kill(uint32_t id);
    void killByName(uint32_t name);
    bool running(uint32_t name) const;
    std::vector<std::unique_ptr<ScriptRun>>& runs() { return runs_; }

    // Value helpers for natives.
    static const qb::Value* param(const qb::Struct& p, uint32_t name);
    static bool flag(const qb::Struct& p, uint32_t name);  // an unnamed key item
    // The first unnamed item (natives taking one positional value).
    static const qb::Value* positional(const qb::Struct& p, size_t index = 0);
    static void set(qb::Struct& s, uint32_t name, qb::Value v);
    static qb::Value makeInt(int32_t i);
    static qb::Value makeFloat(float f);
    static qb::Value makeKey(uint32_t k);
    static qb::Value makeString(std::string s);
    // A value as a number (int, float), or `fallback`.
    static float number(const qb::Value* v, float fallback = 0);
    // Truth as QScript tests it [I: non-zero numbers, any other value].
    static bool truth(const qb::Value& v);

    // Logging: GD06_UILOG=1 logs every unhandled name and stub once (L1).
    void logOnce(const std::string& what);
    const VmStats& stats() const { return stats_; }
    const std::unordered_set<uint32_t>& unhandled() const { return unhandledNames_; }
    std::mt19937& rng() { return rng_; }
    // The script generators A and B (stage.md 2.2): A for GetRandomValue,
    // random_range and the camera filter, B for random_range2.
    ScriptRandom& genA() { return *genAPtr_; }
    // The engine has one generator A (stage.md 2.2): a VM constructed while
    // this is set on its thread draws generator A from it (the venue's zone
    // VM from the cameras' generator, so its scripts' GetRandomValue, e.g.
    // z_Fenway's crowd_play_adjusting_random_anims, move the camera picks
    // as on the 360); null: its own.
    static inline thread_local ScriptRandom* shareGenA = nullptr;
    ScriptRandom& genB() { return genB_; }

    // Object member calls (`<id>:DoMorph ...`, or `DoMorph ...` in a script
    // running on an object): (vm, run, object id, method, params, handled)
    // -> result. Set by the screen-element system.
    std::function<bool(Vm&, ScriptRun&, uint32_t, uint32_t, qb::Struct&, bool&)> objectCall;
    // A spawned script's object (RunScriptOnScreenElement).
    uint32_t spawnOn(uint32_t name, const qb::Struct& params, uint32_t object);

    // GH3's global tags (GetGlobalTags / SetGlobalTags): the progress and
    // options the save holds, by tag key.
    // The last update's delta time (GetDeltaTime; trueFrameMs: with ignore_slomo).
    double frameMs() const { return frameMs_; }
    double trueFrameMs() const { return trueFrameMs_; }
    std::unordered_map<uint32_t, qb::Struct> globalTags;
    // PushGlobalTags / PopGlobalTags sections (a band's career, by section key).
    std::unordered_map<uint32_t, std::unordered_map<uint32_t, qb::Struct>> globalTagSections;
    // Called after PushGlobalTags (pop = false) / PopGlobalTags (pop = true)
    // of a section (the port's The Glitches hook).
    std::function<void(Vm&, uint32_t section, bool pop)> onTagSection;
    // Called as a script starts (called, run or spawned), with its name and
    // parameters: the port's natively drawn parts follow the scripts that
    // drive GH3's (the song's end: Transition_CameraCut, destroy_hud,
    // disable_highway, kill_gem_scroller).
    std::function<void(uint32_t name, const qb::Struct& params)> onScriptEnter;

    // Code of a script global (tokenized once).
    std::shared_ptr<const CodeCache> code(uint32_t name);

    // A value of a global (resolving key references).
    const qb::Value* global(uint32_t name) const;
    // Writes a global (the native `change`).
    void setGlobal(uint32_t name, qb::Value v);

private:
    friend struct Exec;
    bool step(ScriptRun& run, int budget);  // runs until wait / end; false: ended
    // One frame for the runs spawned since run id `fromId` (a condition's
    // script waiting for what it started, e.g. a load's callback).
    void pump(double dtMs, uint32_t fromId);
    // Whether a waiting run may go on now (its wait over); clears the wait.
    bool ready(ScriptRun& r);
    bool callName(ScriptRun& run, uint32_t name, qb::Struct& params, bool& result);
    // An if / elseif condition: `[not]... <call with params>` or an expression.
    bool evalCondition(Exec& ex);
    // Runs a script called from a condition to its end, nested (its result
    // is true unless it returns a false value) [I].
    bool callForValue(ScriptRun& run, uint32_t name, qb::Struct& params);

    Globals& g_;
    std::unordered_map<uint32_t, Native> natives_;
    std::unordered_map<uint32_t, std::shared_ptr<const CodeCache>> codes_;
    std::vector<std::unique_ptr<ScriptRun>> runs_;
    std::unordered_set<uint32_t> unhandledNames_;
    std::unordered_set<std::string> logged_;
    uint32_t nextId_ = 1;
    double clockMs_ = 0, trueClockMs_ = 0;
    uint64_t frame_ = 0;
    float slomo_ = 1.0f;
    std::unordered_map<uint32_t, int> spawnLimit_;
    bool spawnLimited(uint32_t name) const;
    std::unordered_map<uint32_t, uint64_t> eventSeq_;  // launchEvent counts
    double loadingShownMs_ = -1, heldLoadingMs_ = 0, minLoadingShownMs_ = -1;  // the loading screen's hold (GD06-040)
    static constexpr uint32_t kCreateLoading = qbkey::key("create_loading_screen");
    static constexpr uint32_t kDestroyLoading = qbkey::key("destroy_loading_screen");

public:
    static constexpr double kLoadingHoldMs = 2000;
    // LaunchEvent from the C side (e.g. the drummer's drumkick_left): a
    // script waiting in `Block anytypes = [...]` on that type goes on.
    void launchEvent(uint32_t type) { ++eventSeq_[type]; }
    uint64_t eventSeq(uint32_t type) const {
        auto it = eventSeq_.find(type);
        return it == eventSeq_.end() ? 0 : it->second;
    }
    // How long destroy_loading_screen was held back in all (walk checks).
    double loadingHeldMs() const { return heldLoadingMs_; }
    // When a loading screen put up now has been up 2 s (-1: none is up).
    double loadingHoldUntil() const { return loadingShownMs_ >= 0 ? loadingShownMs_ + kLoadingHoldMs : -1; }
    // The shortest time a loading screen was up (-1: none was).
    double minLoadingShownMs() const { return minLoadingShownMs_; }

private:
    double frameMs_ = 1000.0 / 60.0, trueFrameMs_ = 1000.0 / 60.0;  // current_deltatime starts at 0.0167 (boot.md 4.6)
    VmStats stats_;
    bool uiLog_ = false;
    std::mt19937 rng_{12345};  // non-script draws (sound picks): not generator A
    ScriptRandom genA_, genB_;
    ScriptRandom* genAPtr_ = &genA_;
};

}  // namespace qs
