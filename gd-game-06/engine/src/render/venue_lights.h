// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "data/venue.h"
#include "game/chart.h"
#include "render/venue_camera.h"

class Globals;

// GH3's light show (scripts\fx\lightshow.qb + the zone's <zone>_snapshots
// and <zone>_lightshow_mapping, docs/venues.md "Light show"): the song's
// lightshow notes pick a mood (intro, verse, chorus, solo, blackout, flare,
// strobe) and step through the venue's light snapshots for the mood and the
// band's performance; each snapshot sets the colour, intensity and range of
// the venue's lights, blended over the note-set time. Like the cameras, a
// function of the song clock only.
namespace venue {

struct LightState {
    Vec3 color{1, 1, 1};  // 0..1
    float intensity = 0, attenStart = 0, attenEnd = 1;
    float specular = 1;   // specularintensity
    float shadow = 1;     // shadowintensity
};

// A light housing (a _gfx game object with lightvolumetype): where it
// points and its volume, as the node sets them and snapshots move them.
struct HousingState {
    Vec3 pos{};
    Quat rot{0, 0, 0, 1};
    Vec3 volumeColor{1, 1, 1};  // volumecolor / 255
    Vec3 projectorColor{0, 0, 0};
    float startRadius = 0, endRadius = 0, innerRadius = 0, range = 0, density = 0;
};

class LightShow {
public:
    // `counter`: the "next snapshot" counter k at song start (stage.md 3.2: set
    // to 0 only at boot, it carries over from song to song).
    void init(const Venue& v, const Globals& g, const Chart& chart, size_t counter = 0);
    size_t counter() const { return counter_; }
    // One game frame at song time `ms`: the performance's changes up to it
    // (the rock meter's code runs before the light-show iterator), then the
    // notes due by it, all handled at `ms` (stage.md 2.1, R2-4).
    void update(double ms, const PerfTimeline& perf);
    // The gem scroller's gem_offset (ms): part of the iterator's offset (stage.md 2.1).
    void setGemOffset(double ms) { gemOffsetMs_ = ms; }
    // Every venue light's values at song time `ms` (indexed as Venue::lights).
    void evaluate(double ms, std::vector<LightState>& out) const;
    // A node flag (createdonprogress / createdfromvariable): LS_ALWAYS, the
    // LS_*_PRE progression flags and the performance / mood state flags.
    bool flag(uint32_t f) const { return flags_.count(f) != 0; }
    // DisableLightGroup / EnableLightGroup {name = group}: a disabled group's
    // lights light nothing (a light without a lightgroup is in `defaultgroup`).
    void disableGroup(uint32_t group) { groupsOff_.insert(group); }
    void enableGroup(uint32_t group) { groupsOff_.erase(group); }
    // Whether a venue light is lighting: created (createdatstart or its
    // created-on flag, or an EnableLight), not DisableLight'd and its group
    // not disabled.
    bool lightOn(const Light& l) const;
    // The zones' transition / encore FX scripts' light natives [C scripts
    // z_MaxsKC_FX_Encore_LightningFlashes, the Aerosmith entrance FX,
    // misc_fx.qb SetLightIntensityOverTime; research cutscenes_r11 Q2]:
    // EnableLight / DisableLight {name}, SetLightIntensity {name intensity},
    // SetLightColor {name r g b} (0..255), GetLightIntensity {name}. A set
    // value holds until a later snapshot entry of that light (song time `t`)
    // replaces it [I: the snapshot sets the same light fields]. False: no
    // venue light of that name.
    bool setLightEnabled(uint32_t name, bool on);
    bool setLightIntensity(uint32_t name, float intensity, double t);
    bool setLightColor(uint32_t name, const Vec3& color, double t);
    bool lightIntensity(uint32_t name, double t, float& out) const;
    // PushWorldLights / PopWorldLights: the scripts' light state (the
    // enables and set values above) saved and restored, a stack [C scripts
    // z_MaxsKC encore: pushworldlights at 0.5 s, popworldlights at 12.5 s;
    // I: what the state holds]. A pop of an empty stack does nothing.
    void pushWorldLights();
    void popWorldLights();
    // ChangeNodeFlag {flag value} / NodeFlagExists (a flag the zone uses).
    void setFlag(uint32_t f, bool on) {
        if (on) flags_.insert(f);
        else flags_.erase(f);
    }
    bool groupDisabled(uint32_t group) const { return groupsOff_.count(group) != 0; }
    // A light housing node's state at song time `ms` (false: not a housing).
    bool housing(uint32_t node, double ms, HousingState& out) const;
    // A followtarget housing (the hotspots on Guitarist / Bassist / vocalist):
    // the target's bone_pelvis world position this frame (its origin when it
    // has no pelvis); the housings following it chase it in update().
    void setFollowPos(uint32_t target, const Vec3& pos) { follow_[target] = pos; }
    uint32_t mood() const { return mood_; }
    int snapshotChanges() const { return changes_; }
    uint32_t snapshot() const { return snapshot_; }
    // The show's state (stage tape `light`, stage.md 4.1; --stagetest).
    struct Debug {
        uint32_t mood = 0, snapshot = 0, remembered = 0;
        Performance perf = Performance::Medium;
        size_t counter = 0;
        double blendS = 0;
        bool override = false;
        Vec3 overrideColor{};
    };
    Debug debug() const { return {mood_, snapshot_, savedSnapshot_, perf_, counter_, blend_, override_, overrideColor_}; }
    // The venue light indices of a snapshot's first `n` light entries, disc
    // order (the stage tape's sample lights: poor01's first 4).
    std::vector<size_t> snapshotLights(uint32_t snapshot, size_t n) const;

private:
    struct Target {
        LightState from, to;
        double start = 0, blend = 0;
        uint32_t motion = 0;  // the blend's curve (0: smooth, stage.md R2-2)
        double playedAt = -1e18;  // a snapshot entry's song time (none: the data's values)
    };
    void applyNote(const ChartEvent& e, double t);
    // LightShow_SetParams: the mood and performance; acts only on a change,
    // re-enters the processor only when its name changes (stage.md R2-4).
    void setParams(uint32_t mood, Performance perf, double t);
    void enterProcessor(double t);
    // The blend's progress f(t) at song time `ms` of a blend that started at
    // `start` over `blend` s on `motion` (stage.md R2-2).
    static float progress(double start, double blend, uint32_t motion, double ms);
    // Cycle(list, pos) (stage.md 3.2, research r6 3.3): the remembered
    // snapshot is set only with positions.
    void cycle(double t, bool positions);
    // The processor's event script, once a frame before the iterator: it
    // starts the frame after its enter, its first wait consuming the
    // processor's pending event; a waiting script consumes an event stored
    // the frame before (research r6 3.3).
    void runScript(double t);
    bool cyclesOnEvents() const;
    // `positions`: played with usesnapshotpositions (the housings' pos / Quat, research r9 1.4).
    void play(uint32_t snapshot, double t, bool positions);
    // The override tint (stage.md R2-3, research r9 1.3) of a target colour.
    Vec3 tint(const Vec3& c) const;
    // The follow housings' chase, one game frame of `dtMs` (research r9 Q2).
    void stepFollow(double dtMs);
    const qb::Value* modeEntry() const;
    void setStateFlags();
    LightState at(size_t i, double t) const;

    const Venue* v_ = nullptr;
    const Globals* g_ = nullptr;
    std::vector<ChartEvent> notes_;
    size_t noteAt_ = 0;
    double now_ = -1e18;
    double offsetMs_ = 100;  // lightshow_offset_ms [C]
    double gemOffsetMs_ = 0;
    double defaultBlend_ = 0.15, blend_ = 0.15;  // lightshow_defaultblendtime, LightShow_SetTime [C]
    bool timeEnabled_ = true;
    float overrideMix_ = 0.4f;  // lightshow_coloroverrideblend [C; I: a mix amount]
    bool override_ = false;
    Vec3 overrideColor_{};
    std::unordered_set<uint32_t> overrideExclude_;
    uint32_t mood_ = 0, processor_ = 0, snapshot_ = 0, savedSnapshot_ = 0;
    uint32_t strobeBase_ = 0;  // the snapshot showing when the strobe started
    size_t counter_ = 0;       // "next snapshot"'s counter k, one for the light show (stage.md 3.2)
    Performance perf_ = Performance::Medium;
    size_t perfAt_ = 0;  // the timeline's next change
    bool strobeOn_ = false;
    bool strobeAway_ = false;  // the strobe shows its next snapshot (else its base)
    int changes_ = 0;
    // The current processor's event script: not running (entered this frame,
    // or blackout / flare / strobe, whose scripts never wait for snapshot
    // events), starting next frame, or waiting.
    enum class Script { None, Starting, Waiting } script_ = Script::None;
    // One pending snapshotchange per processor (its usesnapshotpositions),
    // kept across the processor's exit and replayed when it is entered again.
    struct Pending {
        bool set = false, positions = false;
    };
    std::unordered_map<uint32_t, Pending> pending_;
    std::vector<Target> lights_;
    // A housing's two components (research r9 Q1): the light-volume block
    // (radii, range, density, colours) set by every entry, and the position
    // morph (pos, rot), started only by a play with positions; each blends
    // from its own current value over its own start and time.
    struct HousingTarget {
        HousingState from, to;  // the volume block (pos / rot unused)
        double start = 0, blend = 0;
        uint32_t motion = 0;
        Vec3 posFrom{}, posTo{};
        Quat rotFrom{0, 0, 0, 1}, rotTo{0, 0, 0, 1};
        double posStart = 0, posBlend = 0;
        uint32_t posMotion = 0;
        uint32_t follow = 0;           // followtarget (0: none)
        bool ignorePositions = false;  // $ignoresnapshotpositions
        bool projector = false;        // projectortype not none
        Vec3 followPos{};              // a follow housing's chased x / z (y its own)
        float phase = 0;               // its allowedradius signal's phase (0 at creation)
    };
    std::unordered_map<uint32_t, HousingTarget> housings_;
    std::unordered_map<uint32_t, Vec3> follow_;
    double followMs_ = -1e18;  // the last chase's song time
    // lightvolume_follow (global): allowedradius signal, driftlerpmap.
    float followAmp_ = 0.2f, followCenter_ = 1.0f, followPeriod_ = 0.0065f;
    std::vector<float> followMultiples_{1, 3, 4, 7};
    float driftIn0_ = 0.2f, driftIn1_ = 0.7f, driftOut0_ = 0.0f, driftOut1_ = 0.4f;
    HousingState housingAt(const HousingTarget& h, double t) const;
    std::unordered_set<uint32_t> flags_;
    std::unordered_set<uint32_t> groupsOff_;
    // The scripts' per-light state (setLightEnabled ...), by venue light index.
    struct ScriptLight {
        int enabled = -1;  // -1 as created, 0 DisableLight, 1 EnableLight
        bool hasIntensity = false, hasColor = false;
        float intensity = 0;
        Vec3 color{};
        double intensityAt = 0, colorAt = 0;  // the song time it was set
    };
    std::unordered_map<size_t, ScriptLight> scriptLights_;
    std::vector<std::unordered_map<size_t, ScriptLight>> pushed_;
    std::unordered_map<uint32_t, size_t> lightIndex_;  // name -> venue light index
    const size_t* lightOf(uint32_t name) const {
        auto it = lightIndex_.find(name);
        return it == lightIndex_.end() ? nullptr : &it->second;
    }
    const qb::Struct* mapping_ = nullptr;
    const qb::Struct* snapshots_ = nullptr;
};

}  // namespace venue
