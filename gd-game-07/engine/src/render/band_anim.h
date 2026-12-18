// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <cstdint>
#include <queue>
#include <string>
#include <unordered_map>
#include <vector>

#include "data/anim.h"
#include "data/band.h"
#include "data/qbkey.h"
#include "game/chart.h"
#include "render/band_notes.h"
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
    float offset = 0;  // s into the clip at `start` (gh4 Band_PlayClip's startframe)
    float speed = 1;   // clip seconds per second (the drummer's tempo factor)
    // Card 257: tempo matching, (song ms, clip s) knots, linear between them
    // (overrides offset / speed; empty: none).
    std::shared_ptr<const std::vector<std::pair<double, float>>> knots;
    double end() const {
        if (knots && !knots->empty()) return knots->back().first;
        return start + (clip ? (double(clip->duration) - offset) * 1000.0 / double(speed) : 0.0);
    }
};

// A degenerateblend node: the clips it played, the newest last.
struct Node {
    std::vector<Play> plays;
    void play(const anim::Clip* c, double t, float blend, float offset = 0, float speed = 1,
              std::shared_ptr<const std::vector<std::pair<double, float>>> knots = nullptr);
    bool empty() const { return plays.empty(); }
};

// A modulate node's strength over time (modulate_startblend / modulate_setstrength).
// Kept as its last segments, so a pose evaluated a little before the newest
// change (the ragdoll's steps, behind the frame) sees the strength it had
// then whatever the frame rate.
struct Ramp {
    struct Seg {
        float from = 1, to = 1;
        double start = 0, length = 0;
    };
    std::vector<Seg> segs;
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
        // The song pak's QB (the Band_PlayClip clip structs; the globals get
        // them only at load_songqpak) (may be null).
        const std::vector<qb::File>* songFiles = nullptr;
        uint32_t seed = 1;
        double startMs = 0;  // when the member is created (the song's lead-in)
        bool guitarPart = true;  // the bassist plays the guitar part (song bassist Morello / Slash) [C script]
        // The menus' members (ui/menu_objects.h): the stance of the member's
        // info struct at its creation (0: the profile's) [C script create_guitarist].
        uint32_t stance = 0;
    };
    bool init(const Setup& s, std::string& error);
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
    // Band_PlayFacialAnim {anim} at `ms` (the singer's lip sync, a song's
    // face clips): play_special_facial_anim [C script].
    void playFacial(uint32_t anim, double ms);
    // play_outro: Strum / FretPos / FretFingers / Drum / Drum_cymbal /
    // event_iterator killed: no song event from `ms` on [C script].
    void endSongEvents(double ms);
    band::Role role() const { return role_; }
    // The pose at `ms` (>= the last advance): local transforms, then the
    // model-space bone matrices (`world`) and the skinning matrices
    // (world x inverse bind).
    void evaluate(double ms, std::vector<Mat34>& world, std::vector<Mat34>& skin) const;
    const Rig& rig() const { return rig_; }
    // The farthest a hand chain's end (palm) is from its IK target in the
    // model-space pose `world` at `ms`, over the chains fully on (-1: none).
    float ikMiss(double ms, const std::vector<Mat34>& world) const;
    // ragdoll_markforreset's song times so far (gh4 handle_moment_anim_blending
    // / end_moment_anim: a mocap clip's start and end) [C scripts].
    const std::vector<double>& ragdollResets() const { return ragdollResets_; }
    // The node the member stands on at song time t (after advancing to t):
    // a Band_PlayClip clip's startnodes.<member> ('drummer_start': the
    // zone's TRG_Waypoint_drummer_start) while it plays, "" for its own
    // start node (band_movetostartnode a game frame after the clip ends)
    // [C scripts Band_PlayClip, end_moment_anim, return_characters_to_idle_at_song_time;
    // data: the clip structs' startnodes; I: Band_PlayClip_Finish_CFunc teleports].
    const std::string& startNodeAt(double t) const {
        static const std::string own;
        for (auto it = nodeHist_.rbegin(); it != nodeHist_.rend(); ++it)
            if (it->first <= t) return it->second;
        return own;
    }

    struct Stats {
        int bodyAnims = 0, strums = 0, frets = 0, chords = 0, drumHits = 0, cymbals = 0, facials = 0, perfEvents = 0;
        int missingClips = 0;
    };
    const Stats& stats() const { return stats_; }
    // The clip names a member asked for and did not have (chartest).
    const std::vector<uint32_t>& missing() const { return missing_; }
    uint32_t stance() const { return stance_; }
    uint32_t bodyClip() const { return body_.plays.empty() || !body_.plays.back().clip ? 0 : bodyKey_; }
    // The body clip playing at song time t (its key, start ms and offset s), as
    // played so far (call after advancing to t); false before the first.
    bool bodyAt(double t, uint32_t& key, double& start, float& offset) const {
        for (auto it = bodyHist_.rbegin(); it != bodyHist_.rend(); ++it)
            if (it->start <= t) {
                key = it->key, start = it->start, offset = it->offset;
                return true;
            }
        return false;
    }
    // ped_animevents.<clip>: {time scr params} entries of the body clips
    // played, due by the last advance (the caller runs `scr` on the game's
    // VM and clears the list) [C data animevents / ped_animevents].
    struct ClipEvent {
        uint32_t scr = 0;
        const qb::Struct* params = nullptr;
    };
    std::vector<ClipEvent>& clipEvents() { return clipEvents_; }

private:
    enum class Ev : uint8_t {
        Strum, Fret, Chord, Perf, DrumArm, Cymbal, DrumKit,                              // from the song
        Mocap,                                                                         // gh4 Band_PlayClip
        BodyDone, TransitionDone, StrumDone, FaceDone, ChordRelease, ArmDone, Twist,  // scheduled
        ClipEvent,                                                                    // ped_animevents
        ClipIdle,                                                                     // gh4 Band_PlayClip without this member
        DrumStep, DrumDone                                                            // card 30: the drummer's note-driven arm clips
    };
    struct Event {
        double t = 0;
        uint64_t seq = 0;
        Ev kind = Ev::Strum;
        int a = 0, b = 0;
        uint32_t gen = 0;
        const qb::Struct* params = nullptr;
        bool operator>(const Event& o) const { return t != o.t ? t > o.t : seq > o.seq; }
    };
    void schedule(double t, Ev kind, int a = 0, int b = 0, uint32_t gen = 0, const qb::Struct* params = nullptr);
    void handle(const Event& e);
    uint32_t random(uint32_t n);
    struct BodyRec {
        uint32_t key = 0;
        double start = 0;
        float offset = 0;
    };
    std::vector<BodyRec> bodyHist_;  // every body clip started (bodyAt)
    uint32_t scriptedClip_ = 0;  // playClip's clip (0: the random anims run)
    bool scriptedCycle_ = false;
    bool specialOnce_ = false;  // play_special_anim's clip playing: then Stance_A and the idle loop
    const anim::Clip* clip(uint32_t key);
    const qb::Value* animSet() const;
    const anim::Clip* tempoAnim(uint32_t anim, double t, uint32_t& key);
    void bodyIteration(double t);
    void scheduleClipEvents(uint32_t clipKey, double t);
    std::vector<ClipEvent> clipEvents_;
    void bodyFinished(double t);
    void endMoment(double t);
    void afterStance(double t, bool stanceChanged);
    void setArms(int disable, double t, float blend);
    void playAnimEvent(const qb::Struct& p, double t);
    void changeStanceEvent(uint32_t stance, bool noWait, double t);
    void afterStanceBody(double t, bool stanceChanged);
    uint32_t queuedStance_ = 0;  // a stance change waiting behind the pending one
    void strum(int length, double t);
    void facial(double t, float blend = 0);
    // A member on the guitarist tree: the guitarist, the bassist and a gh4
    // vocalist playing an instrument (James: rhythm, Lemmy: bass):
    // create_band_member picks the tree by the instrument, not the object
    // (vocals: vocalist_static_tree, drum: drummer_static_tree, else
    // guitarist_static_tree) [C script create_band_member].
    bool guitarLike() const { return role_ == band::Role::Guitarist || role_ == band::Role::Bassist || vocalPlays_; }
    bool bassLike() const { return role_ == band::Role::Bassist || (vocalPlays_ && model_->member.part == qbkey::key("bass")); }
    bool vocalPlays_ = false;
    // The struct with anim_set, strum_anims, finger_anims, fret_anims: GH3's
    // profile, gh4's anim struct member (band::Member::animPart).
    const qb::Struct* animProfile() const;
    // gh4 Band_PlayClip clips of this member: the clip, its start frame, the clip struct's arms.<member>.
    struct Mocap {
        const anim::Clip* clip = nullptr;
        uint32_t key = 0;
        float startFrame = 0;
        float endFrame = -1;  // Band_PlayClip's endframe (-1: none)
        const qb::Struct* arms = nullptr;
        std::string startNode;  // the clip struct's startnodes.<member> ("": none)
    };
    std::vector<Mocap> mocaps_;
    std::vector<std::pair<double, std::string>> nodeHist_;  // startNodeAt: (song ms, node), ascending
    void moveToNode(double t, const std::string& node);

    Rig rig_;
    const band::Model* model_ = nullptr;
    const Globals* g_ = nullptr;
    const venue::PerfTimeline* perf_ = nullptr;
    band::Role role_ = band::Role::Guitarist;
    std::vector<int32_t> fretbars_;
    std::vector<Event> fixed_;  // the song's events, sorted
    size_t fixedAt_ = 0;
    std::priority_queue<Event, std::vector<Event>, std::greater<Event>> queue_;
    uint64_t seq_ = 0;
    uint64_t rng_ = 1;
    double now_ = -1e18;
    Stats stats_;
    std::vector<uint32_t> missing_;

    // The info struct (guitarist_info, drummer_info, ...) [C script guitar_character.qb].
    uint32_t stance_ = 0, nextStance_ = 0, currentAnim_ = 0, nextAnim_ = 0, lastAnim_ = 0;
    bool cycle_ = true, cycleNext_ = true;
    int repeat_ = 1, nextRepeat_ = 1, disableArms_ = 0, armsDisabled_ = 0, nextDisableArms_ = 0;
    uint32_t strumStyle_ = 0;  // <style>_Strums
    const qb::Struct* fingerAnims_ = nullptr;
    const qb::Struct* fretAnims_ = nullptr;
    uint32_t bodyKey_ = 0;
    // <member>_Info's facial_anims / facial_anims_default / facial_anim
    // (setup_character_anims, Band_ChangeFacialAnims) [C scripts].
    uint32_t facialAnims_ = 0, facialAnimsDefault_ = 0, facialAnim_ = 0;
    uint32_t bodyGen_ = 0, strumGen_ = 0, faceGen_ = 0, chordGen_ = 0, armGen_[2] = {0, 0};
    float bodyBlend_ = 0.2f;  // the next body clip's blend in (play_special_anim blendduration)
    float slowTempo_ = 75, medTempo_ = 115, fastTempo_ = 145;
    int shortStrum_ = 150, medStrum_ = 600;
    float fingerPress_ = 0.07f, fingerRelease_ = 0.2f, fretBlend_ = 0.1f, drumBlend_ = 0.1f, drumKitBlend_ = 0.05f;
    float armBlendOutDelay_ = 0.25f, twistRate_ = 0.05f;
    int lastArmNote_[2] = {0, 0};
    bool missed_ = false;     // playing_missed_note
    int lastStrumLength_ = 0;  // last_strum_length: 0 short, 1 med, 2 long
    float twist_ = 0;

    // The tree's nodes.
    Node body_, face_, rightArm_, leftArm_, leftHand_, drumArm_[2], cymbal_[4];
    // gh4: the DrumKit's additive "difference" anims (drumkit_anims[0..13]), one
    // node per kit piece, composed onto the drummer's pose so the cymbals, toms
    // and snare wobble per hit while the arms stay on the mocap [C
    // scripts\guitar\guitar_hand_events.qb Drumkit_anim_iterator].
    Node drumKit_[14];
    // GH3: the arms' strengths (deltas and IK). gh4: the IK chains'
    // strengths only (hero_toggle_arms: ik_setchainstrength) [C script].
    Ramp leftStrength_, rightStrength_;
    // gh4 hero_arm_branch's modulators: fret_anim_mod (leftarm),
    // chord_anim_mod (lefthand), strum_anim_mod (rightarm), strength 1, set
    // by Band_PlayClip's arms.<member> strum / fret / chord on / off [C data
    // guitar_anim_tree.qb, C 0x8219ED08].
    Ramp strumMod_, fretMod_, chordMod_;
    // gh4 Band_PlayClip ik_targetl / ik_targetr (ik_setchaintarget) and
    // end_moment_anim's band_setikchain: each hand chain's target from `t`
    // on, true = the slave bone, false = the guitar's [C 0x82192B20, script].
    struct IkSwitch {
        double t = 0;
        bool slaveL = false, slaveR = false;
    };
    std::vector<IkSwitch> ikSwitch_;
    void setIkTargets(double t, int left, int right);  // -1 keep, 0 guitar, 1 slave
    bool mocapPlaying_ = false;  // a Band_PlayClip clip in the body (the moment branch)
    std::vector<double> ragdollResets_;
    const anim::Clip* twistClip_ = nullptr;
    // Two-bone IK chains: bicep, forearm, palm -> target bone [C data Hero_Ik_params].
    struct Chain {
        int b0 = -1, b1 = -1, b2 = -1, target = -1;
        bool right = false, leg = false;
        int hand = -1;                         // 0 left, 1 right: a hand chain (guitar / slave target)
        int guitarBone = -1, slaveBone = -1;   // Bone_IK_Hand_Guitar_<L|R>, Bone_IK_Hand_Slave_<L|R>
        Vec hinge{0, 0, -1};                   // hingeaxis, in bone1's frame
        float cosMax = -1, cosMin = 1;         // cosmaxhingeangle / cosminhingeangle (Function_823F78E0's defaults)
        float gain1 = 1, gain2 = 1;            // strength (first / second joint gains)
    };
    std::vector<Chain> chains_;
    mutable std::vector<Mat34> bindWorld_;  // the rig's rest pose in model space (the IK's bend side)
    // hero_ConstraintBones: helper bones driven from the animated ones after the IK [C data].
    struct Constraint {
        enum Type : uint8_t { Twist, TwistChild, Split, SplitR } type = Twist;
        int bone = -1, target = -1;
        float amount = 0;
    };
    std::vector<Constraint> constraints_;
    void applyConstraints(Pose& pose) const;

    // Card 30 (docs/spec/gd07_band_note_anims.md): the gh4 drummer's arm
    // clips from his drum chart (bandnotes::planDrummer) on their own node;
    // the mocap moments go over it on a full-body switch (0.1 s on / off).
    // GD07_NOTE_ANIMS_LEGACY=1: off (card 23's tempo loops).
    bool drumNotes_ = false;
    std::vector<bandnotes::DrumStep> drumPlan_;
    Node drumBody_;
    Ramp momentW_;
    uint32_t drumGen_ = 0, drumLoopClip_ = 0;
    // Card 257: what plays (its clip key, its step kind) for the re-match rule.
    uint32_t drumCurClip_ = 0;
    uint8_t drumCurKind_ = 0;
    // The clip's tempo-matching knots from (t, clip time c0) (null: no markers).
    std::shared_ptr<const std::vector<std::pair<double, float>>> tempoKnots(uint32_t clipKey, const anim::Clip& c, double t, float c0) const;
    int drumClipCount(uint32_t clipKey) const;  // n: the clip's marker count [spec I]
    float drumLoopSpeed_ = 1;
    bool drumLooping_ = false;
    // `phase`: the fraction of the clip it starts at (card 257's stance loops).
    void drumPlay(uint32_t clip, double t, float blend, float speed, bool loop, int step, float phase = 0);
    // Development aid, GD07_DRUM_SYNCLOG=1 (card 257): the arm clips' contact
    // times (a palm's lowest point) against the chart's drum hits, first 30 s.
    struct DrumSync {
        bool on = false, done = false;
        double last = -1;
        int up = 1, palm[2] = {-1, -1};
        float h[2][3]{}, peak[2]{};
        int have = 0;
        std::vector<std::pair<int32_t, int>> notes;  // (time, note) 74..82
        std::vector<double> contacts;
        std::vector<double> markers;  // song times the newest clip crossed one of its beat markers
        float lastClipT = -1;
        const anim::Clip* lastClip = nullptr;
    } sync_;
    void drumSyncSample(double ms);
    std::vector<double> noteLogHits_;  // GD07_NOTELOG: the chart's hits
    void evaluateImpl(double ms, std::vector<Mat34>& world, std::vector<Mat34>& skin, bool noteNodes) const;
    // Card 45: the CAS bone tweaks (band::Model::rigTweaks) on the posed
    // bones, after the face / body clips; the inverse binds were rebuilt
    // from the tweaked bind pose, so the baked mesh shows as baked at bind.
    std::vector<std::pair<int, const band::Model::RigTweak*>> rigTweaks_;
    void applyRigTweaks(Pose& pose) const;
    // Card 57 (band::Model::boneShapes): per rig bone the shape's added
    // translation / composed rotation, and the scale its children's offsets
    // get when local turns into model space (its own scale: the check only).
    std::vector<std::pair<int, const band::Model::BoneShape*>> shapes_;
    std::vector<Vec> shapePass_, shapeScale_;  // per rig bone (empty: none)
    void applyShapes(Pose& pose) const;        // tweaks + offsets scaled by the parent's pass
    void skinOf(const std::vector<Mat34>& world, std::vector<Mat34>& skin) const;
    void faceSyncCheck() const;                // GD07_FACE_SYNC_LOG=1
};

}  // namespace bandanim
