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
    // The gem scroller's gem_offset (ms): the camera-note iterator's offset (stage.md 2.1, R2-1).
    void setGemOffset(double ms) { gemOffsetMs_ = ms; }
    // One game frame at song time `ms`, before update(ms): the camera-note
    // iterator handles the notes due (song time + gem_offset >= note time);
    // a handled note's cut is drawn 2 frames later (stage.md R2-1), so its
    // script runs on the second game frame after this one.
    void step(double ms);
    // The camera at song time `ms` (>= the last update's time); `shake`
    // false: before the hand-held shake (stage.md R2-5).
    CamPose pose(double ms, bool shake = true) const;
    // A venue's camera script (controlscript not one of the CameraCuts_*
    // the director plays itself: CameraCuts_NewIntro, <zone>_camera_encore,
    // the boss cameras): run by the zone's VM (render/particles), which
    // calls scriptMorph for its ccam_domorph and asks scriptMorphDone for
    // ccam_waitmorph [C scripts]. startScript returns the run (0: none).
    std::function<uint32_t(uint32_t script, double ms)> startScript;
    std::function<void(uint32_t run)> stopScript;
    void scriptMorph(const qb::Struct& params, double ms);
    bool scriptMorphDone(double ms) const { return ms >= morphStart_ + morphDur_; }
    // The script shot's ccam_enablehandcam / ccam_sethandcamparams (zone VM).
    void scriptHandCam(bool shake, bool drift, double ms);
    void scriptHandCamParams(float position, float rotation) { handPos_ = position, handRot_ = rotation; }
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
    // The same for an earlier frame (the drift's 60 Hz frames), with no
    // effect on the band's evaluated state; unset: the lookup above.
    void setPastBoneLookup(BoneLookup f) { pastLookup_ = std::move(f); }
    // Where an animated stage object's bone is at a song time, as a camera
    // pose (its position and its axes in our camera convention): the
    // venue's camera objects (<zone>_TRG_Geo_Camera_*, skeleton GH3_Camera)
    // that <song>_performance's SpecialCamera_PlayAnim animates, for the
    // MOCAP and intro shots' LockTo + locktobone (issue #196): a rig not
    // animated at `ms` gives its placed frame (bind pose). False: no such
    // rig (`out` untouched).
    using ObjectLookup = std::function<bool(uint32_t object, uint32_t bone, double ms, CamPose& out)>;
    void setObjectLookup(ObjectLookup f) { objectLookup_ = std::move(f); }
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
        uint32_t lockTo = 0, lockToBone = 0;  // LockTo / locktobone (0: world / none)
        uint32_t lookat = 0, lookatBone = 0;  // lookat / lookatbone (0: none)
        float screenOffset[2] = {0, 0};       // screenoffset: where the bone sits on screen
        bool valid = false;
    };
    CamPose aim(const CamPose& p, const Keyed& k0, const Keyed& k1, float mix, double ms, bool* lookedAt = nullptr) const;
    // The shot's camera before the drift and the shake (`lookedAt`: a look-at aimed it).
    CamPose poseRaw(double ms, bool* lookedAt) const;
    Quat driftTurn(const Quat& from, const Quat& to, float fov, double ms) const;
    float shakeValue(int signal, double ms) const;
    Keyed readCam(const qb::Struct* st) const;
    CamPose world(double ms, const Keyed& k) const;
    CamPose world(const Keyed& k) const { return world(now_, k); }
    // Whether a camera's LockTo / lookat object exists (a band member the
    // band created, else a venue node).
    bool objectExists(uint32_t object) const;
    uint32_t findArray(const std::string& prefix, const char* perf) const;
    void setDefaultCuts();
    void applyNote(const ChartEvent& e);
    void setArrayPrefix(const qb::Struct* params, int length);
    void startShot(double t);
    double calcTime(double t);
public:
    // The script VM's generator A for every director (App sets it; null: each director's own).
    static inline ScriptRandom* sharedGen = nullptr;
    // The generator A this director draws from (the zone VM shares it).
    ScriptRandom& generator() { return sharedGen ? *sharedGen : own_; }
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
    double gemOffsetMs_ = 0;
    // Camera notes handled by step(): frames left before their script runs
    // (2 -> 0) and the song time they run at (until then: handled + 2 x 1000 / 60).
    struct NoteDue {
        size_t note;
        int frames;
        double at;
    };
    std::vector<NoteDue> noteDue_;
    bool stepped_ = false;  // step() runs (else the notes run at note - gem_offset + 2 frames)
    double nextNoteEstimate() const;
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
    // A shot with a LockTo or lookat object that does not exist: the
    // original skips the whole camera update each frame, so the camera
    // holds the previous frame's (scriptHold_, the pose at the cut) for the
    // shot (stage research r3 2.1).
    bool hold_ = false;
    double calcAt_ = 0, camTime_ = 0;  // when CalcTime ran and the camera_time it returned (s)
    float zoomFov_ = 0;           // HandCam's random zoom target (0: none)
    float orbitRad_ = 0;          // total orbit angle
    bool orbit1_ = true, orbit2_ = true, handCam_ = false;
    // The hand-held shake (stage.md R2-5): the script amplitudes (position /
    // rotation) and five signals (motionx, motiony, position amplitude,
    // rotation amplitude, drift allowed amplitude), each a phase.
    float handPos_ = 0.24f, handRot_ = -0.384f;
    bool driftOnly_ = false;  // Orbit: CameraCuts_SetHandCamDriftOnly
    struct Shake {
        double phase[5] = {0, 0, 0, 0, 0};
        double at = 0;  // the song time the phases are at
    };
    mutable Shake shake_;
    void resetShake(double ms);
    // The look-at drift (stage.md R2-6): the previous frame's orientation of this shot.
    mutable bool driftHave_ = false;
    mutable Quat driftRot_{0, 0, 0, 1};
    mutable double driftAt_ = -1e18;
    BoneLookup lookup_, pastLookup_;
    ObjectLookup objectLookup_;
    mutable bool past_ = false;  // poseRaw for a drift frame: pastLookup_
};

}  // namespace venue
