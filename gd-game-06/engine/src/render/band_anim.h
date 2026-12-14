// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <queue>
#include <string>
#include <unordered_map>
#include <vector>

#include "data/anim.h"
#include "data/band.h"
#include "game/chart.h"
#include "render/venue_camera.h"

class Globals;

// A band member's animation (docs/band.md "Animation"): GH3's anim tree for
// the member (guitarist_static_tree, drummer_static_tree,
// vocalist_static_tree in guitar_anim_tree.qb) and the scripts that drive it
// (hero_play_adjusting_random_anims, Strum_iterator, FretPos_iterator,
// FretFingers_iterator, Drum_iterator, Drum_cymbal_iterator,
// facial_anim_loop, the song's <song>_performance events), reimplemented as
// a function of the song clock: every event is processed at its own song
// time, the random choices come from a per-member seed, so the pose at a
// song time does not depend on the frame rate.
namespace bandanim {

struct Quat {
    float x = 0, y = 0, z = 0, w = 1;
};
struct Vec {
    float x = 0, y = 0, z = 0;
};
struct Xf {  // a local transform: rotation then translation (column vectors)
    Quat q;
    Vec t;
};
struct Mat34 {  // rows of a 3x4 affine matrix, p' = M [p 1]
    float m[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
};

Quat qmul(const Quat& a, const Quat& b);
Quat qconj(const Quat& q);
Vec qrot(const Quat& q, const Vec& v);
Quat nlerp(const Quat& a, const Quat& b, float t);
Mat34 matOf(const Xf& x);
Mat34 mmul(const Mat34& a, const Mat34& b);
Vec xform(const Mat34& m, const Vec& p);
Vec xformDir(const Mat34& m, const Vec& d);

// A skeleton in column-vector form. The .ske stores rotations for row
// vectors (docs/formats.md "Animation"): a file quaternion q is the
// rotation conj(q) here; the inverse bind matrices are transposed.
struct Rig {
    std::vector<int> parent;
    std::vector<Xf> bind;
    std::vector<Mat34> invBind;
    std::unordered_map<uint32_t, int> index;
    void init(const anim::Skeleton& s);
    int find(uint32_t name) const {
        auto it = index.find(name);
        return it == index.end() ? -1 : it->second;
    }
    size_t size() const { return bind.size(); }
};

using Pose = std::vector<Xf>;

// One clip playing in a tree node: GH3's "play" timers hold the last frame [I].
struct Play {
    const anim::Clip* clip = nullptr;
    double start = 0;  // song ms
    float blend = 0;   // s: the degenerateblend's cross-fade from what played before [I: linear]
    bool cycle = false;  // played with `Cycle`: the clip loops
    double end() const { return start + (clip ? double(clip->duration) * 1000.0 : 0.0); }
};

// A degenerateblend node: the clips it played, the newest last.
struct Node {
    std::vector<Play> plays;
    void play(const anim::Clip* c, double t, float blend, bool cycle = false);
    bool empty() const { return plays.empty(); }
};

// A modulate node's strength over time (modulate_startblend / modulate_setstrength).
struct Ramp {
    float from = 1, to = 1;
    double start = 0, length = 0;
    float at(double t) const;
    void set(float target, double t, double seconds);
};

// A degenerateblend node's pose over the bind pose (crowd peds, render/crowd.cpp).
void evalBody(const Rig& rig, const Node& n, double t, Pose& pose);
// Model-space bone matrices of a local pose.
void worldMatrices(const Rig& rig, const Pose& pose, std::vector<Mat34>& world);

class Animator {
public:
    struct Setup {
        const band::Model* model = nullptr;
        const Globals* g = nullptr;
        const Chart* chart = nullptr;
        const venue::PerfTimeline* perf = nullptr;  // null: normal
        std::vector<const qb::Struct*> performance;  // the song's <song>_performance entries
        uint32_t seed = 1;
        double startMs = 0;  // when the member is created (the song's lead-in)
        bool guitarPart = true;  // the bassist plays the guitar part (song bassist Morello / Slash) [C script]
        // A member reading another part (stage.md 3.3: the Rhythm member reads
        // aux_, or the bassist when the song has rhythm_track = 1): its expert
        // notes, and the first of its ten fret-position anim notes (84 rhythm).
        const std::vector<ChartNote>* partNotes = nullptr;
        int fretLo = 0;
        // The menus' members (ui/menu_objects.h): the stance of the member's
        // info struct at its creation (0: the profile's) [C script create_guitarist].
        uint32_t stance = 0;
        // The info struct's last_anim_name (the menus' members): the tempo
        // anim picked last, kept across the objects of that name (null: the
        // member's own, from none) [disc qb guitarist_info; scripts never reset it].
        uint32_t* lastAnimName = nullptr;
    };
    bool init(const Setup& s, std::string& error);
    // gem_scroller's gem_offset (ms; notes Round 23): the strum, fret, drum,
    // cymbal and stick-tap iterators fire at their lead + gem_offset before
    // the note, so a negative offset fires them later. Re-times the song's
    // events not yet played (set before the song plays; 0 at init).
    void setGemOffset(double ms);
    // Processes every event up to song time `ms` (monotonic).
    void advance(double ms);
    // The player's judge at song time `ms` (after advance(ms)): a missed
    // note plays Bad_Strums once until the next hit (handle_missed_note,
    // handle_hit_note_CFunc) [C script; I: the hit clears the flag].
    void playerNote(double ms, bool hit);
    // handle_change_stance / handle_play_anim run on the member at `ms` (the
    // menus' calls; a song's come from its performance array) [C scripts].
    void changeStance(uint32_t stance, bool noWait, double ms) { changeStanceEvent(stance, noWait, ms); }
    void playAnim(const qb::Struct& params, double ms) { playAnimEvent(params, ms); }
    // play_special_anim {stance anim}: the stance at once (no transition),
    // its `anim` looping, the arms off (guitarist, bassist) [C script].
    // `blend`: blendduration (play_win_anims / play_lose_anims: 0) [C scripts].
    void playSpecial(uint32_t stance, uint32_t anim, double ms, float blend = 0.2f, int disableArms = 2);
    void playClip(uint32_t clip, uint32_t stance, bool cycle, double ms);
    // play_simple_anim {Anim [Cycle] blendduration} (Band_PlaySimpleAnim from
    // a transition table: the Aerosmith entrance's intro clips): the clip
    // full-body over `blend`; the hand events cleared, so a change_stance
    // launched while it plays is dropped (play_intro_anims at 1 ms); at its
    // end Stance_A at once and the idle loop; with Cycle it loops [C script
    // play_simple_anim, ClearEventHandlerGroup hand_events]. False: no such clip.
    bool playSimple(uint32_t clip, bool cycle, float blend, double ms);
    // play_outro: Strum / FretPos / FretFingers / Drum / Drum_cymbal /
    // event_iterator killed: no song event from `ms` on [C script].
    void endSongEvents(double ms);
    band::Role role() const { return role_; }
    // The pose at `ms` (>= the last advance): local transforms, then the
    // model-space bone matrices (`world`) and the skinning matrices
    // (world x inverse bind).
    void evaluate(double ms, std::vector<Mat34>& world, std::vector<Mat34>& skin) const;
    const Rig& rig() const { return rig_; }

    struct Stats {
        int bodyAnims = 0, strums = 0, frets = 0, chords = 0, drumHits = 0, cymbals = 0, facials = 0, perfEvents = 0;
        int missingClips = 0;
    };
    const Stats& stats() const { return stats_; }
    // The times of ragdoll_markforreset (play_simple_anim, play_special_anim,
    // handle_change_stance, handle_play_anim [research r14 3]), the newest last.
    const std::vector<double>& ragdollResets() const { return ragdollResets_; }
    // The clip names a member asked for and did not have (chartest).
    const std::vector<uint32_t>& missing() const { return missing_; }
    uint32_t stance() const { return stance_; }
    // The newest body clip at `ms`: seconds into it (looped) and its blend-in
    // weight 0..1 (stage tape `anim_t`, `blend`; --stagetest). False: none.
    bool bodyState(double ms, double& tS, float& blend) const {
        if (body_.plays.empty() || !body_.plays.back().clip) return false;
        const Play& p = body_.plays.back();
        const double d = double(p.clip->duration);
        tS = (ms - p.start) / 1000.0;
        if (d > 0 && tS > d) tS = std::fmod(tS, d);
        blend = p.blend > 0 ? float(std::min(1.0, (ms - p.start) / (double(p.blend) * 1000.0))) : 1.0f;
        return true;
    }
    uint32_t bodyClip() const { return body_.plays.empty() || !body_.plays.back().clip ? 0 : bodyKey_; }
    // ped_animevents.<clip>: {time scr params} entries of the body clips
    // played, due by the last advance (the caller runs `scr` on the game's
    // VM and clears the list) [C data animevents / ped_animevents].
    struct ClipEvent {
        uint32_t scr = 0;
        const qb::Struct* params = nullptr;
    };
    std::vector<ClipEvent>& clipEvents() { return clipEvents_; }

private:
    std::vector<double> ragdollResets_;
    void markRagdollReset(double t) {
        ragdollResets_.push_back(t);
        if (ragdollResets_.size() > 64) ragdollResets_.erase(ragdollResets_.begin());
    }
    enum class Ev : uint8_t {
        Strum, Fret, Chord, Perf, DrumArm, Cymbal,                                       // from the song
        BodyDone, TransitionDone, StrumDone, FaceDone, ChordRelease, ArmDone, Twist,  // scheduled
        ClipEvent,                                                                    // ped_animevents
        CountOff, CountOffTap, ArmsBack                                               // the drummer's count-off stick taps
        , HiHat                                                                       // drums note 70, hi-hat count-off (stage.md R3-2)
        , Kick, ArmPlay, ArmClear                                                     // the kick; a delayed arm hit; last_<arm>_arm_note = 0
    };
    struct Event {
        double t = 0;
        uint64_t seq = 0;
        Ev kind = Ev::Strum;
        int a = 0, b = 0;
        uint32_t gen = 0;
        const qb::Struct* params = nullptr;
        bool lead = false;  // timed by a lead before a note (setGemOffset moves it)
        uint32_t key = 0;   // ArmPlay: the clip
        float f = 0;        // ArmPlay: the blend (s)
        bool operator>(const Event& o) const { return t != o.t ? t > o.t : seq > o.seq; }
    };
    void schedule(double t, Ev kind, int a = 0, int b = 0, uint32_t gen = 0, const qb::Struct* params = nullptr);
    void handle(const Event& e);
    uint32_t random(uint32_t n);
    uint32_t scriptedClip_ = 0;  // playClip's clip (0: the random anims run)
    bool scriptedCycle_ = false;
    bool specialOnce_ = false;  // play_special_anim's clip playing: then Stance_A and the idle loop
    uint32_t simpleGen_ = ~0u;  // playSimple's body generation: change_stance dropped while it is bodyGen_
    const anim::Clip* clip(uint32_t key);
    const qb::Value* animSet() const;
    const anim::Clip* tempoAnim(uint32_t anim, double t, uint32_t& key);
    void bodyIteration(double t);
    void scheduleClipEvents(uint32_t clipKey, double t);
    std::vector<ClipEvent> clipEvents_;
    void bodyFinished(double t);
    const qb::Value* skillSpeed(const qb::Struct* node, double t);
    void afterStance(double t, bool stanceChanged);
    void setArms(int disable, double t, float blend);
    void playAnimEvent(const qb::Struct& p, double t);
    void changeStanceEvent(uint32_t stance, bool noWait, double t);
    void afterStanceBody(double t, bool stanceChanged);
    uint32_t queuedStance_ = 0;  // a stance change waiting behind the pending one
    void strum(int length, double t);
    void facial(double t);
    bool guitarLike() const { return role_ == band::Role::Guitarist || role_ == band::Role::Bassist; }

    Rig rig_;
    const band::Model* model_ = nullptr;
    const Globals* g_ = nullptr;
    const venue::PerfTimeline* perf_ = nullptr;
    band::Role role_ = band::Role::Guitarist;
    std::vector<int32_t> fretbars_;
    std::vector<Event> fixed_;  // the song's events, sorted
    double gemOffsetMs_ = 0;  // setGemOffset
    size_t fixedAt_ = 0;
    std::priority_queue<Event, std::vector<Event>, std::greater<Event>> queue_;
    uint64_t seq_ = 0;
    uint64_t rng_ = 1;
    double now_ = -1e18;
    Stats stats_;
    std::vector<uint32_t> missing_;

    // The info struct (guitarist_info, drummer_info, ...) [C script guitar_character.qb].
    uint32_t stance_ = 0, nextStance_ = 0, currentAnim_ = 0, nextAnim_ = 0, lastAnim_ = 0;
    uint32_t* lastAnimName_ = nullptr;  // Setup::lastAnimName
    bool cycle_ = true, cycleNext_ = true;
    int repeat_ = 1, nextRepeat_ = 1, disableArms_ = 0, armsDisabled_ = 0, nextDisableArms_ = 0;
    uint32_t strumStyle_ = 0;  // <style>_Strums
    const qb::Struct* fingerAnims_ = nullptr;
    const qb::Struct* fretAnims_ = nullptr;
    uint32_t bodyKey_ = 0;
    uint32_t bodyGen_ = 0, strumGen_ = 0, faceGen_ = 0, chordGen_ = 0, armGen_[2] = {0, 0};
    float bodyBlend_ = 0.2f;  // the next body clip's blend in (play_special_anim blendduration)
    float slowTempo_ = 75, medTempo_ = 115, fastTempo_ = 145;
    int shortStrum_ = 150, medStrum_ = 600;
    float fingerPress_ = 0.07f, fingerRelease_ = 0.2f, fretBlend_ = 0.1f, drumBlend_ = 0.1f;
    float armBlendOutDelay_ = 0.0025f, twistRate_ = 0.04f;
    // guitar_animation_data_drummer.qb: the hit's blend in by what the arm
    // played before, the stickdown blend out, the kick's and the cymbals'
    // blends, the clear delay, and the delayed hits' strengths and delays.
    float drumBlendStickdown_ = 0.2f, drumBlendTransition_ = 0.12f, drumBlendSameNote_ = 0.075f, drumBlendKick_ = 0.2f;
    float drumBlendOut_ = 0.3f, cymbalBlend_ = 0.2f, clearArmDelay_ = 0.005f;
    int medHitMs_ = 367, hardHitMs_ = 567;
    bool delayedHits_ = true;
    float softDelay_ = 0.4f, medDelay_ = 0.2f, hardDelay_ = 0.0f;
    void playDrumArm(int arm, int note, const anim::Clip* c, float blend, double t);
    int lastArmNote_[2] = {0, 0};
    bool missed_ = false;     // playing_missed_note
    int lastStrumLength_ = 0;  // last_strum_length: 0 short, 1 med, 2 long
    float twist_ = 0;

    // The tree's nodes.
    Node body_, face_, rightArm_, leftArm_, leftHand_, drumArm_[2], cymbal_[4], kick_;
    Ramp leftStrength_, rightStrength_;
    // The drummer's arm_branch strength and hand IK chains' strength (the
    // count-off taps disable them, gameplay-notes-r2.md S1).
    Ramp armBranch_, handIk_;
    void playTap(const anim::Clip* c, float blend, double t);
    const qb::Struct* drummerArmAnims() const;
    const anim::Clip* twistClip_ = nullptr;
    // Two-bone IK chains: bicep, forearm, palm -> target bone [C data Hero_Ik_params].
    struct Chain {
        int b0 = -1, b1 = -1, b2 = -1, target = -1;
        bool right = false, leg = false;
        Vec hinge{0, 0, -1};                   // hingeaxis, in bone1's frame
        float cosMax = -1, cosMin = 1;         // cosmaxhingeangle / cosminhingeangle (Function_823F78E0's defaults)
        float gain1 = 1, gain2 = 1;            // strength (first / second joint gains)
        float side = 1;                        // the bend's side about the hinge when straight (the rig's bend, else -1)
    };
    std::vector<Chain> chains_;
    // hero_ConstraintBones: helper bones driven from the animated ones after the IK [C data].
    struct Constraint {
        enum Type : uint8_t { Twist, TwistChild, Split, SplitR } type = Twist;
        int bone = -1, target = -1;
        float amount = 0;
    };
    std::vector<Constraint> constraints_;
    void applyConstraints(Pose& pose) const;
};

}  // namespace bandanim
