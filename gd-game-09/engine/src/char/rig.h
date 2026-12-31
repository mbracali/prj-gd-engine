// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "char/char_objects.h"
#include "char/skeleton.h"

// A character's rig at run time (docs/band.md "Pose"): the CharPollables of
// its directory other than the drivers and the servo, ported from the Xbox
// 360 code [C addresses in rig.cpp]: CharWeightSetter, CharIKHand,
// CharIKMidi, CharUpperTwist, CharForeTwist, CharHair, CharLookAt,
// CharEyes, CharPosConstraint, CharIKRod, and the weights of every
// CharWeightable (drivers, IK, look-ats, setters; weight_owner followed).
// Character::Poll runs the dir's pollables in GH2's dependency order
// (0x82156B78 / 0x821563C8): the drivers and the servo are the
// character's, called through the hooks at their place in that order.
namespace chr {

// The world clock the hair steps on (Hz): RB's world runs at the PostProc's
// emulate_fps (24 under ProFilm, D55) and its hair is tuned for it (RB2 DX
// resets the hair harder when it raises the venue rate: study_rb2dx);
// GH2's 60 by default (GD09-102).
void setHairStepHz(double hz);
// gd09 r5 spec 5.1 (C7): the Wind sampler the rev 10/11 hair reads once per
// step (name empty: world.wind; pos the first strand root; seconds the task
// clock); false when there is no such Wind.
void setHairWind(std::function<bool(const std::string& wind, const float* pos, double seconds, float* out)> fn);
// r67 B2: the hair steps at a fixed 60 Hz, whatever the world's paced rate,
// unless GD09_HAIRRATE_LEGACY=1 (the paced rate, as before).
bool hairFixedRate();
// r68 H5-H7 (the default): the hair steps once per world frame, at most one
// step a poll: the caller (app.cpp, the song) opens a window around the
// band's update with the world's paced rate (emulate_fps, 0 when the world
// draws every frame) and whether this frame draws a new world picture; with
// no window (the menus) or unpaced, one step per 60 Hz tick of the poll's
// seconds. Gravity scales by the rate (emulate_fps, else 60). A poll whose
// seconds are 0 (paused) does not step, it only re-places the bones.
// GD09_HAIR60_B9=1: f9's fixed 60 Hz substepped clock (setHairStepHz);
// GD09_HAIRRATE_LEGACY=1: the paced-rate accumulator before f9.
void setHairWorldFrame(int fps, bool due);
void clearHairWorldFrame();
// True when the hair runs on the setHairStepHz clock (either switch above).
bool hairClockLegacy();
// The song time the hair-angle dev log (GD09_HAIRANGLELOG) prints.
void setHairLogClock(double songSeconds);
double hairLogClock();

// The hair's collision, measured after each step (bandcheck "hair",
// GD09-113), accumulated until read. Penetration in Rock Band's terms:
// (point radius + the collide's world radius) - the point's distance to the
// collide's centre (sphere) or clamped x segment (capsule), counted when > 0.
struct RigHairStats {
    int collides = 0;      // CharCollide in the character
    int points = 0;        // simulated hair points
    int rbPairs = 0;       // (point, collide) pairs Rock Band's hookup makes (RB 0x823392A0)
    int usedPairs = 0;     // pairs the port's step tests (0 with GD09_HAIRCOLLIDE_LEGACY)
    int steps = 0;         // hair steps measured
    long pairSamples = 0;  // pair-steps measured
    std::vector<float> pen;     // the hooked pairs' penetration > 0.0001
    std::vector<float> penBetween;  // the same, the point on another hooked collide's hard radius (pushed from it)
    long pointSamples = 0;      // point-steps measured
    std::vector<float> penAll;  // info: each point against every collide, the deepest > 0
    std::vector<float> penMid;  // info: each segment's midpoint, the same
    double motion = 0;          // the points' moves against their strand root (units, summed)
    double motionSeconds = 0;   // point-steps x the step's seconds
};

// C56 (bandcheck): each CharIKHand's reach at its last poll: its weight,
// the shoulder (upper arm) to the weighted goal and the arm's a + b (the
// solver's lengths). goal > arm: the target is out of reach by the data,
// the stretch hand leaves the forearm as in the original (char IK spec 2.2).
struct RigHandReach {
    std::string name;
    int hand = -1, upper = -1;  // skeleton bones
    float weight = 0, goal = -1, arm = 0;  // goal < 0: not polled this frame
    float swing = 0;  // the elbow swing applied (radians, spec 2.3 step 4; 0: none)
};

struct RigContext {
    double beat = 0;          // song beat (TaskMgr)
    float dBeats = 0;         // this poll
    float dSeconds = 0;
    double seconds = 0;
    // Not used by GH2's eyes (CharEyes picks points ahead of the head,
    // 0x82170130); kept for callers.
    bool hasCamera = false;
    std::array<float, 3> camera{};
    // The eased weight of `driver`'s clips with any of `flags`
    // (ClipDriver::flagWeight; CharWeightSetter).
    std::function<float(const std::string& driver, uint32_t flags)> driverFlagWeight;
    // Hooks run at their place in the poll order.
    // One driver by name at its own place in the order (main.drv before the
    // weight setters, the hand drivers after them); without it pollDrivers
    // runs every driver at the first driver's place.
    std::function<void(const std::string& driver)> pollDriver;
    std::function<void()> pollDrivers;  // main.drv and the hand drivers, into the servo's bones
    std::function<void()> pollServo;    // CharServoBone: the bones posed, root motion
    std::function<void(const std::string& blender)> pollBlender;  // CharBonesBlender: into its dest, cleared
    std::function<void(const std::string& servo)> pollFace;  // FaceFxLipSyncServo
    std::function<void(const std::string& walk)> pollWalk;   // CharWalk (queues the walk's clips)
    // The face's clocks (FaceFxLipSyncServo Poll): TaskMgr kTaskSeconds
    // (song seconds) and kTaskUISeconds.
    float faceSongSeconds = 0, faceUiSeconds = 0;
};

class Rig {
public:
    Rig(const scene::Directory& dir, Skeleton& skeleton);
    ~Rig();

    // Every pollable in GH2's order, with the hooks.
    void poll(const RigContext& ctx);

    // Weights (CharWeightable): `name`'s weight (its owner's when it has one).
    float weightOf(const std::string& name) const;
    void setWeight(const std::string& name, float w);

    // A CharWeightSetter's base_weight / beats_per_weight / offset / scale
    // (scripts: {left_hand.weight set beats_per_weight 0.5}); false when
    // `name` is not a setter or the key is not one of those.
    bool setSetter(const std::string& name, const std::string& key, float v);
    // The driver a CharWeightSetter reads its flag weight from.
    bool setSetterDriver(const std::string& name, const std::string& driver);
    // Rock Band's CharIKMidi new_spot (RB 0x82340CB0): the bone blends to
    // `spot` over `beats` (the parser's appended length).
    bool newSpot(const std::string& ik, const std::string& spot, double beats);
    // The spot a CharIKMidi last moved to ("" when none).
    std::string spotOf(const std::string& ik) const;
    // CharIKMidi (fret.ik): {midi_parser <spot> <start> <end>} / new_spot.
    bool ikMidi(const std::string& ik, const std::string& spot, double start, double end, double now);
    // Rock Band's CharEyes read the face servo's Blink weight (RB 0x82329588):
    // the character passes it each poll (< 0: no Rock Band face).
    void setBlinkValue(float v);
    // gd09 C8 (r5 4.3): the game's interest picker aims every CharEyes at a
    // world point (nullptr: the eyes' own point picking again).
    void setEyeTarget(const std::array<float, 3>* p);
    // New gaze points picked so far, every CharEyes (diagnostics).
    int eyeRetargets() const;
    // Hair back to rest (teleports: reset_hair).
    void resetHair();
    // The hair's collision measured since the last call (bandcheck); the
    // measuring starts with the first call.
    RigHairStats takeHairStats();
    // Every CharIKHand's reach at the last poll (bandcheck).
    std::vector<RigHandReach> handReach() const;
    // A component switched on / off by name (e.g. the guitar IK while walking).
    void setEnabled(const std::string& name, bool on);
    // The body deform (docs/spec/gd09_char_ik.md section 3): before posing,
    // each CharIKScale keeps its dest's local z; after, its scale becomes
    // the ratio and every CharIKHand measures its arm lengths from the
    // deformed forearm and hand.
    void deformBefore();
    void deformAfter();
    // The sorted poll order, by object name (tests, logs).
    std::vector<std::string> order() const;

    struct Impl;
    // GD09_BAND_LEGACY=1: GH2's weight setters (weight = the flag weight).
    static bool legacySetters;
    static bool legacyRev7;  // GD09_SETTER7_LEGACY (C41)
    static bool legacyFaceServo;  // GD09_LIPSYNC_LEGACY (C43): RB2's CharFaceServo not polled (no lip sync)
    static bool legacyWrist;  // GD09_WRIST_LEGACY (C43): the strum hand's rev 8 wrist limit unread
    static bool legacyIkScale;  // GD09_IKSCALE_LEGACY (C51): CharIKScale not polled
    static bool legacyIkHand;  // GD09_IKHAND_LEGACY (C51): the hand IK before docs/spec/gd09_char_ik.md

private:
    std::unique_ptr<Impl> impl_;
};

}  // namespace chr
