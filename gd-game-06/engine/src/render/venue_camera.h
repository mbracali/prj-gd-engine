// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "data/venue.h"
#include "game/chart.h"
#include "script/random.h"

class Globals;

// GH3's camera cuts during a song (scripts\guitar\guitar_cameras.qb,
// docs/venues.md "Camera cuts"), reimplemented as a function of the song
// clock: the shot sequence depends only on the chart, the venue's camera
// arrays and the performance at each cut, never on the frame rate. A cut
// happens at its exact song time (CameraCuts_WaitScript's change time or a
// camera note), however many frames the caller skips.
namespace venue {

enum class Performance : uint8_t { Poor, Medium, Good };

// The crowd's performance over song time, as the 60 Hz steps set it: a
// value holds from its step's time on, so decisions taken at any song time
// read the same value whatever the frame rate.
struct PerfTimeline {
    std::vector<std::pair<double, Performance>> changes;  // ascending times
    void record(double ms, Performance p) {
        if (changes.empty() || changes.back().second != p) changes.push_back({ms, p});
    }
    Performance at(double ms) const {
        Performance p = changes.empty() ? Performance::Medium : changes.front().second;
        for (const auto& [t, v] : changes) {
            if (t > ms) break;
            p = v;
        }
        return p;
    }
};

// A camera: position, rotation (looks down its local +z, y up) and the
// horizontal field of view in degrees [I: horizontal].
struct CamPose {
    Vec3 pos{};
    Quat rot{0, 0, 0, 1};
    float fov = 72;
};

class CameraDirector {
public:
    // Enhanced > Disable Shaky Camera: the hand-held cameras' sway off (set by the app).
    static inline bool noShake = false;
    // `leadInMs`: the time before song time 0 the transition starts (the
    // intro transition's length: fastintro 3000 ms).
    // startMs: the song's first ms (a mid-song start: practice, Lou's finish); the intro runs from startMs - leadInMs.
    void init(const Venue& v, const Globals& g, const Chart& chart, uint32_t seed, double leadInMs, double startMs = 0);
    // The intro transition's camera prefix (cameras_intro, cameras_encore,
    // cameras_boss...); empty: chosen by the lead-in (fast or full intro).
    void setIntroCameras(const std::string& prefix) { introPrefix_ = prefix; }
    std::string introPrefix_;
    // Advances to song time `ms` (monotonic), processing every camera note
    // and every cut up to it in time order (a cut picks its camera array by
    // the performance at its own time).
    void update(double ms, const PerfTimeline& perf);
    // The camera at song time `ms` (>= the last update's time).
    CamPose pose(double ms) const;
    // A venue's camera script (controlscript not one of the CameraCuts_*
    // the director plays itself: CameraCuts_NewIntro, <zone>_camera_encore,
    // the boss cameras): run by the zone's VM (render/particles), which
    // calls scriptMorph for its ccam_domorph and asks scriptMorphDone for
    // ccam_waitmorph [C scripts]. startScript returns the run (0: none).
    std::function<uint32_t(uint32_t script, double ms)> startScript;
    std::function<void(uint32_t run)> stopScript;
    void scriptMorph(const qb::Struct& params, double ms);
    bool scriptMorphDone(double ms) const { return ms >= morphStart_ + morphDur_; }
    // The current shot's control script again, once startScript can run it
    // (the first shot starts in init, before the zone VM exists).
    void retryScript();
    // Star Power switched on / off at song time `ms` (>= the last update's
    // time) in a one-player song: StarPowerOn spawns do_starpower_camera
    // (current_num_players = 1), its end Kill_StarPower_Camera [C:
    // Function_8211DA70, guitar_starpower.qb].
    void starPower(double ms, bool on);
    // Transition_CameraCut {prefix changenow} after play_outro's
    // kill_cameracuts_iterator (the SongWon / SongLost transitions) [C data].
    void outro(double ms, const std::string& prefix);

    struct Shot {
        double start = 0, end = 0;  // song ms; end: when CameraCuts_WaitScript lets it go
        uint32_t array = 0;         // the camera array's key
        int index = 0;
        uint32_t name = 0, type = 0, script = 0;
        uint32_t dof = 0;  // its dof (a DOF_*_tod_manager global; 0: DOF_Off_TOD_Manager)
    };
    const Shot& shot() const { return shot_; }
    // Every entry of the playing shot's camera array with its authored
    // cameras in world space (cam1 / cam2 ... or the single pose): which
    // entry a recorded camera belongs to (--stagetest).
    struct Candidate {
        int index = 0;
        uint32_t name = 0;
        std::vector<CamPose> cams;
    };
    std::vector<Candidate> candidates() const;
    int cuts() const { return cuts_; }
    const std::vector<Shot>& history() const { return history_; }
    // Where a band member's bone is at a song time (render/band.h): the
    // cameras' lookat / lookatbone aim at it. Unset: the authored Quat.
    using BoneLookup = std::function<bool(uint32_t member, uint32_t bone, double ms, Vec3& out)>;
    void setBoneLookup(BoneLookup f) { lookup_ = std::move(f); }
    // The composite objects on stage (the band members' names: guitarist,
    // vocalist, ...), for the shots' includeobjects / excludeobjects; set
    // before init (stage.md 2.4).
    void setObjects(std::vector<uint32_t> objects) { objects_ = std::move(objects); }
    // The member and bone the shot playing frames (lookat / lookatbone of its first camera; 0: none).
    uint32_t lookatMember() const { return keys_.empty() ? 0 : keys_.front().lookat; }
    uint32_t lookatBone() const { return keys_.empty() ? 0 : keys_.front().lookatBone; }
    // The shot's LockTo object (its first camera; 0: none) (--stagetest).
    uint32_t lockTo() const { return keys_.empty() ? 0 : keys_.front().lockTo; }

private:
    struct Keyed {  // a camera position: pos / Quat / FOV in the frame of LockTo
        Vec3 pos{};
        Quat rot{0, 0, 0, 1};
        float fov = 72;
        uint32_t lockTo = 0;
        uint32_t lookat = 0, lookatBone = 0;  // lookat / lookatbone (0: none)
        float screenOffset[2] = {0, 0};       // screenoffset: where the bone sits on screen
        bool valid = false;
    };
    CamPose aim(const CamPose& p, const Keyed& k0, const Keyed& k1, float mix, double ms) const;
    Keyed readCam(const qb::Struct* st) const;
    CamPose world(const Keyed& k) const;
    uint32_t findArray(const std::string& prefix, const char* perf) const;
    void setDefaultCuts();
    void applyNote(const ChartEvent& e);
    void setArrayPrefix(const qb::Struct* params, int length);
    void startShot(double t);
    double calcTime(double t);
public:
    // The script VM's generator A for every director (App sets it; null: each director's own).
    static inline ScriptRandom* sharedGen = nullptr;
    // The render aspect the screenoffset pitch divides by (stage.md 2.5: 16:9).
    static inline float aspect = 16.0f / 9.0f;
    // A look-at camera's rotation turned by screenoffset (x, y) at FOV `fov`
    // (horizontal degrees) (stage.md 2.5).
    static Quat applyScreenOffset(const Quat& rot, float fov, float x, float y);

private:
    uint32_t random(uint32_t n);
    const qb::Value* global(uint32_t name) const;

    const Venue* v_ = nullptr;
    const Globals* g_ = nullptr;
    std::vector<ChartEvent> notes_;
    std::vector<int32_t> downbeats_;  // lightshow note 58 [C script CameraCuts_GetNextDownbeat]
    size_t noteAt_ = 0, downbeatAt_ = 0;
    // Generator A (stage.md 2.2): the script VM's (sharedGen, set by the
    // app), else this director's own, seeded like the engine's at start-up
    // (the stand-alone tests).
    ScriptRandom own_;
    bool firstShot_ = false;  // the intro's first shot, started on the first update (the main thread)
    std::vector<uint32_t> objects_;  // setObjects
    bool twoPlayers_ = false;        // current_num_players = 2: the _2p tables first
    bool noSpCamera_ = false;        // a one-player song of a band other than default_band: no star power camera
    double now_ = -1e18;
    const PerfTimeline* perf_ = nullptr;
    uint32_t targetNode_ = 0;

    // The scripts' globals (CameraCuts_*).
    std::string prefix_ = "cameras";
    uint32_t goodArray_ = 0, normalArray_ = 0, poorArray_ = 0;
    uint32_t forceType_ = 0, nextName_ = 0, lastType_ = 0;
    bool changeNow_ = false, enabled_ = true;
    bool allowNotes_ = true;      // CameraCuts_AllowNoteScripts
    double forceChange_ = 0;      // CameraCuts_ForceChangeTime (ms; 0: none)
    bool spCamera_ = false;       // using_starpower_camera
    struct Pending {              // do_starpower_camera's steps
        double t;
        int what;                 // 0: cameras_starpower, 1: back to cameras
    };
    std::vector<Pending> pending_;
    double nextTimeMs_ = 0;       // CameraCuts_NextTime
    double changeTime_ = 1e18;    // CameraCuts_ChangeTime
    double transitionEnd_ = 0;    // EndWithDefaultCamera / SyncWithNoteCameras at song time 0
    bool transitionDone_ = false;

    // The shot playing.
    Shot shot_;
    int cuts_ = 0;
    std::vector<Shot> history_;
    enum class Ctl : uint8_t { Static, TwoCam, HandCam, HandCamZoom2, QuickZoom, Pan, Orbit, OrbitMorph, Spline, Script };
    Ctl ctl_ = Ctl::Static;
    std::vector<Keyed> keys_;     // cam1 / cam2 / ... (or the single params pose)
    uint32_t scriptRun_ = 0;      // Ctl::Script: the zone VM's run
    bool scriptPending_ = false;  // a control script with no VM to run it yet
    bool haveMorph_ = false;
    CamPose morphFrom_;
    Keyed morphTo_;
    double morphStart_ = 0, morphDur_ = 0;
    uint32_t morphMotion_ = 0;  // the morph's `motion` (0: smooth)
    mutable CamPose lastPose_;
    // GA-003: the pose held by a Ctl::Script shot before (or without) a
    // resolvable ccam_domorph target, captured at the exact cut time so the
    // hold is a pure function of song time (frame-rate independent). Replaces
    // the old lastPose_ fallback, which was whatever the previous shot drew on
    // its last rendered frame -- a different song time at 60 vs 240 fps.
    CamPose scriptHold_;
    double calcAt_ = 0, camTime_ = 0;  // when CalcTime ran and the camera_time it returned (s)
    float zoomFov_ = 0;           // HandCam's random zoom target (0: none)
    float orbitRad_ = 0;          // total orbit angle
    bool orbit1_ = true, orbit2_ = true, handCam_ = false;
    float handScale_ = 1;  // the shake's size: 1 HandCam, 0.05 / 0.24 HandCamSmooth (stage.md 2.5)
    BoneLookup lookup_;
};

}  // namespace venue
