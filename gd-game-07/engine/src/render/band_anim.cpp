// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/band_anim.h"
#include <SDL3/SDL_log.h>
#include <cstdlib>

#include <algorithm>
#include <map>
#include <set>
#include <unordered_map>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cctype>
#include <string_view>

#include "data/qbkey.h"
#include "script/globals.h"

namespace bandanim {
namespace {

// The way a two-bone chain's middle joint opens about its hinge axis (card 14):
// +1 = a positive turn about the axis opens the elbow / knee. The spec leaves
// the sign open; measured from the rigs (GD07_ELBOWLOG): every bind pose arm with
// a bend has it on the + side about (0,0,-1) (Lars / Eddie / Clive at +176.7 deg;
// Casey's is dead straight, 180), and the songs' clips leave the arms at bind, so
// the IK alone bends them. Checked against the original's song captures.
constexpr float kBendSign = 1.0f;


constexpr uint32_t K(const char* s) { return qbkey::key(s); }
constexpr double kFrameMs = 1000.0 / 60.0;  // a game frame [I: 60 Hz]
// Band_PlayClip's startframe / endframe unit: 1/30 s [C 0x8219F088: DAT_8200B6F0 = 0.0333].
constexpr float kClipFrameSec = 1.0f / 30.0f;

uint32_t keyOf(const qb::Value* v) {
    return v && (v->type == qb::Type::Key || v->type == qb::Type::KeyPtr) ? v->key : 0;
}

// gh4 Drumkit_anim_iterator's note switch [C scripts\guitar\guitar_hand_events.qb]:
// a <song>_drums_notes value -> the drumkit_anims[] index whose difference clip
// the DrumKit plays. Normal play fires 73..85 (90..99 are the faceoff/battle
// twins of the same cases; 60..69 is the audio track). 74 (Tom_3) is never
// charted, 83 unused; snare (4) only if the kit has one. (Shared gh4 engine.)
int drumKitIndex(int note) {
    switch (note) {
        case 73: return 0;   // GH_Drum_Kick
        case 75: return 2;   // GH_Drum_Tom_2
        case 76: return 3;   // GH_Drum_Tom_1
        case 77: return 4;   // GH_Drum_Snare
        case 78: return 5;   // GH_Drum_Cymbal_HH_Closed
        case 79: return 6;   // GH_Drum_Cymbal_HH_Open
        case 80: return 7;   // GH_Drum_Cymbal_3
        case 81: return 8;   // GH_Drum_Cymbal_1
        case 82: return 9;   // GH_Drum_Cymbal_2
        case 84: return 12;  // GH_Drum_Cymbal_HH_Open
        case 85: return 13;  // GH_Drum_Cymbal_4
        default: return -1;
    }
}

bool hasFlag(const qb::Struct& st, uint32_t flag) {
    for (const qb::Item& it : st.items)
        if (it.name == 0 && (it.value.type == qb::Type::Key || it.value.type == qb::Type::KeyPtr) && it.value.key == flag) return true;
    return false;
}

const qb::Struct* structOf(const qb::Value* v) { return v && v->type == qb::Type::Struct && v->st ? v->st.get() : nullptr; }

// ExtendCRC: the QB key of name + suffix, continued from the name's key
// (QB keys have no final XOR) [C: ExtendCRC <name> '_Info'].
uint32_t extendKey(uint32_t key, std::string_view suffix) {
    uint32_t c = key;
    for (char ch : suffix) c = qbkey::detail::kTable[(c ^ uint8_t(qbkey::detail::lower(ch))) & 0xFF] ^ (c >> 8);
    return c;
}

float numOf(const Globals& g, const char* name, float fallback) { return qbNumber(g, K(name), fallback); }

Quat quatOf(const anim::Quat& q) { return {q[0], q[1], q[2], q[3]}; }

Quat qnorm(Quat q) {
    const float n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (n <= 0) return {};
    return {q.x / n, q.y / n, q.z / n, q.w / n};
}

Quat qpow(const Quat& q, float s) { return nlerp(Quat{}, q, s); }

Vec vadd(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec vsub(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec vmul(Vec a, float k) { return {a.x * k, a.y * k, a.z * k}; }
float vdot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec vcross(Vec a, Vec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float vlen(Vec a) { return std::sqrt(vdot(a, a)); }
Vec vnorm(Vec a) {
    const float l = vlen(a);
    return l > 1e-12f ? vmul(a, 1.0f / l) : Vec{};
}

// The rotation taking direction a to direction b (shortest arc).
Quat between(Vec a, Vec b) {
    a = vnorm(a), b = vnorm(b);
    const float d = vdot(a, b);
    if (d < -0.99999f) {
        Vec axis = vcross({1, 0, 0}, a);
        if (vlen(axis) < 1e-4f) axis = vcross({0, 1, 0}, a);
        axis = vnorm(axis);
        return {axis.x, axis.y, axis.z, 0};
    }
    const Vec c = vcross(a, b);
    return qnorm({c.x, c.y, c.z, 1 + d});
}

Quat rotOf(const Mat34& m) {
    const float* a = m.m;
    // Columns may carry a uniform scale: normalise.
    const float sx = std::sqrt(a[0] * a[0] + a[4] * a[4] + a[8] * a[8]);
    const float s = sx > 1e-12f ? 1.0f / sx : 1.0f;
    const float r00 = a[0] * s, r01 = a[1] * s, r02 = a[2] * s, r10 = a[4] * s, r11 = a[5] * s, r12 = a[6] * s, r20 = a[8] * s,
                r21 = a[9] * s, r22 = a[10] * s;
    Quat q;
    const float tr = r00 + r11 + r22;
    if (tr > 0) {
        const float k = 0.5f / std::sqrt(tr + 1.0f);
        q = {(r21 - r12) * k, (r02 - r20) * k, (r10 - r01) * k, 0.25f / k};
    } else if (r00 > r11 && r00 > r22) {
        const float k = 2.0f * std::sqrt(1.0f + r00 - r11 - r22);
        q = {0.25f * k, (r01 + r10) / k, (r02 + r20) / k, (r21 - r12) / k};
    } else if (r11 > r22) {
        const float k = 2.0f * std::sqrt(1.0f + r11 - r00 - r22);
        q = {(r01 + r10) / k, 0.25f * k, (r12 + r21) / k, (r02 - r20) / k};
    } else {
        const float k = 2.0f * std::sqrt(1.0f + r22 - r00 - r11);
        q = {(r02 + r20) / k, (r12 + r21) / k, 0.25f * k, (r10 - r01) / k};
    }
    return qnorm(q);
}

Vec posOf(const Mat34& m) { return {m.m[3], m.m[7], m.m[11]}; }

// The clip's pose of bone b in this rig's local terms. Rotations are
// absolute (file convention, conjugated here); translations are absolute in
// single-pose clips (the rig defaults hold the bind values) and offsets from
// the bind translation in key-compressed ones [C data: bone lengths are 0 in
// every compressed track, e.g. bone_neck 0.0 vs bind 0.311]. Difference
// clips (flags 0x200, the hands' "_D" anims) hold a rotation and a
// translation to compose onto the pose below [C data: finger bones' deltas
// with zero translation; I: the composition order].
bool isDifference(const anim::Clip& c) { return (c.flags & 0x200) != 0; }

void sampleClip(const Rig& rig, const anim::Clip& c, float sec, std::vector<anim::BonePose>& tmp) {
    anim::sample(c, sec, tmp);
    if (!c.mask.empty())
        for (size_t b = 0; b < tmp.size() && b < c.mask.size(); ++b)
            if (!c.mask[b]) tmp[b].hasRot = tmp[b].hasPos = false;
    (void)rig;
}

void overrideInto(const Rig& rig, const anim::Clip& c, float sec, Pose& pose, std::vector<anim::BonePose>& tmp) {
    sampleClip(rig, c, sec, tmp);
    const size_t n = std::min(tmp.size(), rig.size());
    for (size_t b = 0; b < n; ++b) {
        if (tmp[b].hasRot) pose[b].q = qconj(quatOf(tmp[b].rot));
        if (tmp[b].hasPos) {
            const anim::Vec3& v = tmp[b].pos;
            pose[b].t = c.singlePose ? Vec{v[0], v[1], v[2]} : Vec{rig.bind[b].t.x + v[0], rig.bind[b].t.y + v[1], rig.bind[b].t.z + v[2]};
        }
    }
}

void deltaInto(const Rig& rig, const anim::Clip& c, float sec, Pose& delta, std::vector<anim::BonePose>& tmp) {
    sampleClip(rig, c, sec, tmp);
    const size_t n = std::min(tmp.size(), rig.size());
    for (size_t b = 0; b < n; ++b) {
        if (tmp[b].hasRot) delta[b].q = qconj(quatOf(tmp[b].rot));
        if (tmp[b].hasPos) delta[b].t = {tmp[b].pos[0], tmp[b].pos[1], tmp[b].pos[2]};
    }
}

Xf lerpXf(const Xf& a, const Xf& b, float w) {
    return {nlerp(a.q, b.q, w), {a.t.x + (b.t.x - a.t.x) * w, a.t.y + (b.t.y - a.t.y) * w, a.t.z + (b.t.z - a.t.z) * w}};
}

float weightAt(const Play& p, double t) {
    if (p.blend <= 0) return 1.0f;
    return float(std::clamp((t - p.start) / (double(p.blend) * 1000.0), 0.0, 1.0));
}

float clipTime(const Play& p, double t) {
    if (p.knots && !p.knots->empty()) {
        const auto& k = *p.knots;
        if (t <= k.front().first) return k.front().second;
        if (t >= k.back().first) return k.back().second;
        const auto it = std::upper_bound(k.begin(), k.end(), t, [](double v, const std::pair<double, float>& e) { return v < e.first; });
        const auto& b = *it;
        const auto& a = *(it - 1);
        const double f = b.first > a.first ? (t - a.first) / (b.first - a.first) : 1.0;
        return float(double(a.second) + f * double(b.second - a.second));
    }
    return float(std::clamp((t - p.start) / 1000.0 * double(p.speed) + double(p.offset), 0.0, double(p.clip ? p.clip->duration : 0.0f)));
}

// The newest play fully blended in at t (what lies before it is hidden).
size_t firstShown(const Node& n, double t) {
    for (size_t i = n.plays.size(); i-- > 0;) {
        const Play& p = n.plays[i];
        if (p.clip && p.start <= t && p.start + double(p.blend) * 1000.0 <= t) return i;
    }
    return 0;
}

// A degenerateblend node over `pose`: each clip's pose (over the bind pose for
// the body, over what lies below for a partial node) cross-faded in from the
// previous one [I: linear weights].
void evalNode(const Rig& rig, const Node& n, double t, Pose& pose, bool fromBind, std::vector<anim::BonePose>& tmp) {
    if (n.plays.empty()) return;
    const Pose below = fromBind ? rig.bind : pose;
    Pose cur = below, target;
    bool first = true;
    for (size_t i = firstShown(n, t); i < n.plays.size(); ++i) {
        const Play& p = n.plays[i];
        if (!p.clip || p.start > t) continue;  // not started at t (a pose evaluated behind the newest events)
        target = below;
        overrideInto(rig, *p.clip, clipTime(p, t), target, tmp);
        const float w = first && !fromBind ? weightAt(p, t) : (first ? 1.0f : weightAt(p, t));
        for (size_t b = 0; b < cur.size(); ++b) cur[b] = lerpXf(cur[b], target[b], w);
        first = false;
    }
    pose = std::move(cur);
}

// A node of difference clips: the cross-faded delta, composed onto `pose`
// with the strength of its modulate node.
void evalDelta(const Rig& rig, const Node& n, double t, float strength, Pose& pose, std::vector<anim::BonePose>& tmp) {
    if (n.plays.empty() || strength <= 0) return;
    Pose cur(rig.size()), target;
    for (size_t i = firstShown(n, t); i < n.plays.size(); ++i) {
        const Play& p = n.plays[i];
        if (!p.clip || p.start > t) continue;
        target.assign(rig.size(), Xf{});
        if (isDifference(*p.clip)) {
            deltaInto(rig, *p.clip, clipTime(p, t), target, tmp);
        } else {
            // A plain clip in a difference branch: its pose relative to the bind pose [I].
            Pose abs = rig.bind;
            overrideInto(rig, *p.clip, clipTime(p, t), abs, tmp);
            for (size_t b = 0; b < abs.size(); ++b)
                target[b] = {qmul(qconj(rig.bind[b].q), abs[b].q), vsub(abs[b].t, rig.bind[b].t)};
        }
        const float w = weightAt(p, t);
        for (size_t b = 0; b < cur.size(); ++b) cur[b] = lerpXf(cur[b], target[b], w);
    }
    for (size_t b = 0; b < pose.size(); ++b) {
        const Xf& d = cur[b];
        // The delta goes before the pose below (in the file's row-vector terms
        // the pose below, then the delta): the other order turned the IK
        // target, and the fret hand with it, about the wrong axes (owner
        // 11-04 doc 1.1; checked against the fret hand's grip in renders).
        pose[b].q = qmul(qpow(d.q, strength), pose[b].q);
        pose[b].t = vadd(pose[b].t, vmul(d.t, strength));
    }
}

void worldOf(const Rig& rig, const Pose& pose, std::vector<Mat34>& world) {
    world.resize(rig.size());
    for (size_t b = 0; b < rig.size(); ++b) {
        const Mat34 local = matOf(pose[b]);
        world[b] = rig.parent[b] >= 0 ? mmul(world[size_t(rig.parent[b])], local) : local;
    }
}

}  // namespace

void evalBody(const Rig& rig, const Node& n, double t, Pose& pose) {
    std::vector<anim::BonePose> tmp;
    evalNode(rig, n, t, pose, true, tmp);
}

void worldMatrices(const Rig& rig, const Pose& pose, std::vector<Mat34>& world) { worldOf(rig, pose, world); }

Quat qmul(const Quat& a, const Quat& b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}

Quat qconj(const Quat& q) { return {-q.x, -q.y, -q.z, q.w}; }

Vec qrot(const Quat& q, const Vec& v) {
    const Quat p = qmul(qmul(q, {v.x, v.y, v.z, 0}), qconj(q));
    return {p.x, p.y, p.z};
}

Quat nlerp(const Quat& a, const Quat& b, float t) {
    const float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    const float s = d < 0 ? -1.0f : 1.0f;
    return qnorm({a.x + (s * b.x - a.x) * t, a.y + (s * b.y - a.y) * t, a.z + (s * b.z - a.z) * t, a.w + (s * b.w - a.w) * t});
}

Mat34 matOf(const Xf& x) {
    const Quat& q = x.q;
    const float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z, xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z, wx = q.w * q.x,
                wy = q.w * q.y, wz = q.w * q.z;
    Mat34 m;
    m.m[0] = 1 - 2 * (yy + zz), m.m[1] = 2 * (xy - wz), m.m[2] = 2 * (xz + wy), m.m[3] = x.t.x;
    m.m[4] = 2 * (xy + wz), m.m[5] = 1 - 2 * (xx + zz), m.m[6] = 2 * (yz - wx), m.m[7] = x.t.y;
    m.m[8] = 2 * (xz - wy), m.m[9] = 2 * (yz + wx), m.m[10] = 1 - 2 * (xx + yy), m.m[11] = x.t.z;
    return m;
}

Mat34 mmul(const Mat34& a, const Mat34& b) {
    Mat34 r;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 4; ++j) {
            float s = a.m[i * 4 + 0] * b.m[0 + j] + a.m[i * 4 + 1] * b.m[4 + j] + a.m[i * 4 + 2] * b.m[8 + j];
            if (j == 3) s += a.m[i * 4 + 3];
            r.m[i * 4 + j] = s;
        }
    }
    return r;
}

Vec xform(const Mat34& m, const Vec& p) {
    return {m.m[0] * p.x + m.m[1] * p.y + m.m[2] * p.z + m.m[3], m.m[4] * p.x + m.m[5] * p.y + m.m[6] * p.z + m.m[7],
            m.m[8] * p.x + m.m[9] * p.y + m.m[10] * p.z + m.m[11]};
}

Vec xformDir(const Mat34& m, const Vec& d) {
    return {m.m[0] * d.x + m.m[1] * d.y + m.m[2] * d.z, m.m[4] * d.x + m.m[5] * d.y + m.m[6] * d.z,
            m.m[8] * d.x + m.m[9] * d.y + m.m[10] * d.z};
}

void Rig::init(const anim::Skeleton& s) {
    const size_t n = s.bones.size();
    parent.resize(n);
    bind.resize(n);
    invBind.resize(n);
    index.clear();
    for (size_t i = 0; i < n; ++i) {
        const anim::Bone& b = s.bones[i];
        parent[i] = b.parent;
        bind[i] = {qconj(quatOf(b.rot)), {b.pos[0], b.pos[1], b.pos[2]}};
        // The file's row-vector inverse bind B (v' = v B), transposed.
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 3; ++c) invBind[i].m[r * 4 + c] = b.invBind[size_t(c * 4 + r)];
            invBind[i].m[r * 4 + 3] = b.invBind[size_t(12 + r)];
        }
        index.emplace(b.name, int(i));
    }
}

void Node::play(const anim::Clip* c, double t, float blend, float offset, float speed,
                std::shared_ptr<const std::vector<std::pair<double, float>>> knots) {
    plays.push_back({c, t, blend, offset, speed > 0 ? speed : 1.0f, std::move(knots)});
    // Drop what a clip fully blended in for a second hides (a pose may be
    // evaluated up to a frame or so behind the newest play: the ragdoll).
    for (size_t i = plays.size() - 1; i > 0; --i)
        if (plays[i].start + double(plays[i].blend) * 1000.0 + 1000.0 <= t) {
            plays.erase(plays.begin(), plays.begin() + long(i));
            break;
        }
    if (plays.size() > 32) plays.erase(plays.begin(), plays.end() - 32);
}

float Ramp::at(double t) const {
    if (segs.empty()) return 1.0f;
    const Seg* s = &segs.front();
    for (auto it = segs.rbegin(); it != segs.rend(); ++it)
        if (it->start <= t) {
            s = &*it;
            break;
        }
    if (s->length <= 0 || t >= s->start + s->length) return t < s->start ? s->from : s->to;
    if (t <= s->start) return s->from;
    return s->from + (s->to - s->from) * float((t - s->start) / s->length);
}

void Ramp::set(float target, double t, double seconds) {
    Seg s;
    s.from = at(t);
    s.to = target;
    s.start = t;
    s.length = seconds * 1000.0;
    segs.push_back(s);
    if (segs.size() > 16) segs.erase(segs.begin());
}

void Animator::schedule(double t, Ev kind, int a, int b, uint32_t gen, const qb::Struct* params) {
    Event e;
    e.t = t, e.seq = ++seq_, e.kind = kind, e.a = a, e.b = b, e.gen = gen, e.params = params;
    queue_.push(e);
}

uint32_t Animator::random(uint32_t n) {
    // splitmix64 [I: GH3's GetRandomValue generator is not reproduced]
    rng_ += 0x9E3779B97F4A7C15ull;
    uint64_t z = rng_;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    z ^= z >> 31;
    return n ? uint32_t(z % n) : 0;
}

const anim::Clip* Animator::clip(uint32_t key) {
    if (!key) return nullptr;
    const anim::Clip* c = model_->clip(key);
    if (!c) {
        ++stats_.missingClips;
        if (std::find(missing_.begin(), missing_.end(), key) == missing_.end()) missing_.push_back(key);
    }
    return c;
}

const qb::Struct* Animator::animProfile() const { return model_->member.gh4 ? model_->member.animPart : model_->member.profile; }

const qb::Value* Animator::animSet() const {
    const qb::Struct* prof = animProfile();
    const qb::Value* v = prof ? prof->find(K("anim_set")) : nullptr;
    const uint32_t k = keyOf(v);
    return k ? g_->find(k) : nullptr;
}

bool Animator::init(const Setup& s, std::string& error) {
    bodyHist_.clear();
    model_ = s.model;
    g_ = s.g;
    perf_ = s.perf;
    if (!model_ || !model_->skeleton || !g_ || !s.chart) {
        error = "band animator: incomplete setup";
        return false;
    }
    role_ = model_->member.role;
    vocalPlays_ = model_->member.gh4 && role_ == band::Role::Vocalist &&
                  (model_->member.part == K("guitar") || model_->member.part == K("rhythm") || model_->member.part == K("bass"));
    ikSwitch_.clear();
    ragdollResets_.clear();
    nodeHist_.clear();
    mocapPlaying_ = false;
    strumMod_ = fretMod_ = chordMod_ = Ramp{};
    momentW_ = Ramp{};
    momentW_.set(0, -1e9, 0);
    drumBody_ = Node{};
    drumPlan_.clear();
    drumGen_ = 0, drumLoopClip_ = 0, drumLooping_ = false, drumCurClip_ = 0, drumCurKind_ = 0;
    // Card 30: the note-driven hands and drummer (GD07_NOTE_ANIMS_LEGACY=1: before).
    static const bool noteLegacy = std::getenv("GD07_NOTE_ANIMS_LEGACY") != nullptr;
    const bool noteAnims = model_->member.gh4 && !noteLegacy;
    drumNotes_ = noteAnims && role_ == band::Role::Drummer;
    rig_.init(*model_->skeleton);
    shapes_.clear(), shapePass_.clear(), shapeScale_.clear();
    for (const band::Model::BoneShape& sh : model_->boneShapes)
        if (const int b = rig_.find(sh.bone); b >= 0) {
            if (shapePass_.empty()) shapePass_.assign(rig_.size(), Vec{1, 1, 1}), shapeScale_.assign(rig_.size(), Vec{1, 1, 1});
            shapes_.emplace_back(b, &sh);
            shapePass_[size_t(b)] = {sh.pass[0], sh.pass[1], sh.pass[2]};
            shapeScale_[size_t(b)] = {sh.scale[0], sh.scale[1], sh.scale[2]};
        }
    rigTweaks_.clear();
    for (const band::Model::RigTweak& t : model_->rigTweaks)
        if (const int b = rig_.find(t.bone); b >= 0) rigTweaks_.emplace_back(b, &t);
    static const bool keepBind = std::getenv("GD07_FACE_RIG_KEEPBIND") != nullptr;  // development aid: the file's inverse binds
    static const bool noBake = std::getenv("GD07_FACE_RIG_NOBAKE") != nullptr;  // development aid: the rig scales the vertices
    if (!rigTweaks_.empty() && noBake) {
        for (const auto& [b, t] : rigTweaks_)
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 4; ++c) rig_.invBind[size_t(b)].m[r * 4 + c] *= t->acc[r];
    } else if (!rigTweaks_.empty() && !keepBind) {
        // invBind' = invBind x W(bind) x W(tweaked bind)^-1: identity skin at the tweaked bind.
        Pose tb = rig_.bind;
        applyRigTweaks(tb);
        std::vector<Mat34> w0, w1;
        worldOf(rig_, rig_.bind, w0);
        worldOf(rig_, tb, w1);
        for (size_t b = 0; b < rig_.size(); ++b) {
            const float* a = w1[b].m;
            const float c00 = a[5] * a[10] - a[6] * a[9], c01 = a[2] * a[9] - a[1] * a[10], c02 = a[1] * a[6] - a[2] * a[5];
            const float det = a[0] * c00 + a[4] * c01 + a[8] * c02;
            if (std::fabs(det) < 1e-12f) continue;
            const float k = 1.0f / det;
            Mat34 inv;
            float* r = inv.m;
            r[0] = c00 * k, r[1] = c01 * k, r[2] = c02 * k;
            r[4] = (a[6] * a[8] - a[4] * a[10]) * k, r[5] = (a[0] * a[10] - a[2] * a[8]) * k, r[6] = (a[2] * a[4] - a[0] * a[6]) * k;
            r[8] = (a[4] * a[9] - a[5] * a[8]) * k, r[9] = (a[1] * a[8] - a[0] * a[9]) * k, r[10] = (a[0] * a[5] - a[1] * a[4]) * k;
            for (int i = 0; i < 3; ++i) r[i * 4 + 3] = -(r[i * 4] * a[3] + r[i * 4 + 1] * a[7] + r[i * 4 + 2] * a[11]);
            rig_.invBind[b] = mmul(rig_.invBind[b], mmul(w0[b], inv));
        }
    }
    if (std::getenv("GD07_FACE_SYNC_LOG")) faceSyncCheck();
    rng_ = 0x6A09E667F3BCC908ull ^ (uint64_t(s.seed) << 17) ^ s.seed;
    fretbars_ = s.chart->fretbars;
    const Globals& g = *g_;
    slowTempo_ = numOf(g, "slow_tempo", 75), medTempo_ = numOf(g, "med_tempo", 115), fastTempo_ = numOf(g, "fast_tempo", 145);
    shortStrum_ = qbInt(g, K("short_strum_max_gem_length"), 150), medStrum_ = qbInt(g, K("med_strum_max_gem_length"), 600);
    fingerPress_ = numOf(g, "finger_press_blend_time", 0.07f), fingerRelease_ = numOf(g, "finger_release_blend_time", 0.2f);
    fretBlend_ = numOf(g, "fret_blend_time", 0.1f), drumBlend_ = numOf(g, "drum_blend_time", 0.1f);
    drumKitBlend_ = numOf(g, "drum_kit_blend_time", 0.05f);
    armBlendOutDelay_ = numOf(g, "drummer_arm_blend_out_delay", 0.25f), twistRate_ = numOf(g, "drummer_twist_rate", 0.05f);
    const double strumLead = qbInt(g, K("strum_anim_lead_time"), 250), drumLead = qbInt(g, K("drum_anim_lead_time"), 150);
    // Card 30: the script blend times (the spec leaves script vs executable
    // open): press 0.07 s, release 0.2 s, strum 0.1 s; fret_blend_time 0.2 s [I].
    if (noteAnims) fingerPress_ = 0.07f, fingerRelease_ = 0.2f, fretBlend_ = numOf(g, "fret_blend_time", 0.2f);

    const qb::Struct* prof = animProfile();
    stance_ = nextStance_ = prof ? keyOf(prof->find(K("stance"))) : K("stance_a");
    if (!stance_) stance_ = nextStance_ = K("stance_a");
    if (s.stance) stance_ = nextStance_ = s.stance;
    currentAnim_ = K("idle");
    cycle_ = true;
    strumStyle_ = prof ? keyOf(prof->find(K("strum_anims"))) : 0;
    fingerAnims_ = prof ? structOf(g.find(keyOf(prof->find(K("finger_anims"))))) : nullptr;
    fretAnims_ = prof ? structOf(g.find(keyOf(prof->find(K("fret_anims"))))) : nullptr;

    // IK chains: the tree's ik node's two_bone_chains: the guitarist's
    // `$ik_params` (the profile's, else Hero_Ik_params: the arms onto the
    // guitar's hand bones, the legs onto the foot slaves), the drummer's
    // Drummer_IK_Params and the singer's Singer_IK_Params (the hands onto
    // Bone_IK_Hand_Slave_L/R, the feet onto the foot slaves) [C data
    // guitarist / drummer / vocalist_static_tree]. Owner 11-04 doc 1.2 / 2:
    // the drummer and the singer had none.
    chains_.clear();
    {
        uint32_t ikKey = 0;
        if (guitarLike()) {
            ikKey = prof ? keyOf(prof->find(K("ik_params"))) : 0;
            if (!ikKey) ikKey = K("hero_ik_params");
        } else if (role_ == band::Role::Drummer) {
            ikKey = K("drummer_ik_params");
        } else if (role_ == band::Role::Vocalist) {
            ikKey = K("singer_ik_params");
        }
        // gh4's vocalist_static_tree: Singer_IK_Params_Arms, then
        // Singer_IK_Params_Legs (no Singer_IK_Params) [C data].
        std::vector<uint32_t> ikKeys{ikKey};
        if (model_->member.gh4 && ikKey == K("singer_ik_params")) ikKeys = {K("singer_ik_params_arms"), K("singer_ik_params_legs")};
        for (const uint32_t ikk : ikKeys)
        if (const qb::Value* ik = ikk ? g.find(ikk) : nullptr; ik && ik->type == qb::Type::Array && ik->arr)
            for (const qb::Value& e : ik->arr->values) {
                const qb::Struct* st = structOf(&e);
                if (!st) continue;
                const uint32_t tgt = keyOf(st->find(K("bonetarget")));
                const bool leg = tgt == K("bone_ik_foot_slave_l") || tgt == K("bone_ik_foot_slave_r");
                Chain c;
                c.leg = leg;
                c.b0 = rig_.find(keyOf(st->find(K("bone0"))));
                c.b1 = rig_.find(keyOf(st->find(K("bone1"))));
                c.b2 = rig_.find(keyOf(st->find(K("bone2"))));
                c.target = rig_.find(tgt);
                c.right = tgt == K("bone_ik_hand_guitar_r") || tgt == K("bone_ik_hand_slave_r");
                if (tgt == K("bone_ik_hand_guitar_l") || tgt == K("bone_ik_hand_slave_l") || c.right) {
                    c.hand = c.right ? 1 : 0;
                    c.guitarBone = rig_.find(c.right ? K("bone_ik_hand_guitar_r") : K("bone_ik_hand_guitar_l"));
                    c.slaveBone = rig_.find(c.right ? K("bone_ik_hand_slave_r") : K("bone_ik_hand_slave_l"));
                }
                if (const qb::Value* h = st->find(K("hingeaxis")); h && h->type == qb::Type::Vector) c.hinge = {h->f[0], h->f[1], h->f[2]};
                if (const qb::Value* v = st->find(K("cosmaxhingeangle"))) c.cosMax = float(v->number());
                if (const qb::Value* v = st->find(K("cosminhingeangle"))) c.cosMin = float(v->number());
                if (const qb::Value* v = st->find(K("strength"))) c.gain1 = c.gain2 = float(v->number());
                if (c.b0 >= 0 && c.b1 >= 0 && c.b2 >= 0 && c.target >= 0) chains_.push_back(c);
            }
    }
    // The twist and split helper bones (hero_ConstraintBones, the root of the
    // guitarist's, singer's and drummer's trees) [C data].
    constraints_.clear();
    if (const qb::Value* cb = g.find(K("hero_constraintbones")); cb && cb->type == qb::Type::Array && cb->arr)
        for (const qb::Value& e : cb->arr->values) {
            const qb::Struct* st = structOf(&e);
            if (!st) continue;
            Constraint c;
            const uint32_t ty = keyOf(st->find(K("type")));
            if (ty == K("twist")) c.type = Constraint::Twist;
            else if (ty == K("twistchild")) c.type = Constraint::TwistChild;
            else if (ty == K("split")) c.type = Constraint::Split;
            else if (ty == K("splitr")) c.type = Constraint::SplitR;
            else continue;
            c.bone = rig_.find(keyOf(st->find(K("bone"))));
            c.target = rig_.find(keyOf(st->find(K("target"))));
            const qb::Value* am = st->find(K("amount"));
            c.amount = am ? float(am->number()) : 0.5f;
            if (c.bone >= 0 && c.target >= 0) constraints_.push_back(c);
        }
    // The song's events [C scripts Strum_iterator, FretPos_iterator,
    // FretFingers_iterator, Drum_iterator, Drum_cymbal_iterator, event_iterator].
    fixed_.clear();
    auto add = [&](double t, Ev k, int a, int b, const qb::Struct* p = nullptr) {
        if (t < s.startMs) return;
        Event e;
        e.t = t, e.kind = k, e.a = a, e.b = b, e.params = p;
        fixed_.push_back(e);
    };
    if (guitarLike()) {
        // James (the vocalist on rhythm) strums the guitar part [I].
        const bool guitar = !bassLike() || s.guitarPart;
        const std::vector<ChartNote>& notes = s.chart->notes(guitar ? Part::Guitar : Part::Rhythm, 3);
        // Card 30: one strum per gem of the expert chart (by its length:
        // < short_strum_max_gem_length short, < med_ med, else long); the
        // fret arm from <song>_anim_notes 109-126 (guitar) / 85-102 (bass)
        // [spec]. strum_anim_lead_time (66 ms) kept [I: the spec leaves it open].
        for (const ChartNote& n : notes) {
            if (n.length > 0 || noteAnims) add(n.time - strumLead, Ev::Strum, n.length, 0);
            add(n.time - strumLead, Ev::Chord, n.frets & 0x1F, n.length);
        }
        const int fretLo = noteAnims ? (guitar ? 109 : 85) : (guitar ? 118 : 101), fretHi = noteAnims ? (guitar ? 126 : 102) : (guitar ? 127 : 110);
        for (const ChartEvent& e : s.chart->anim)
            if (e.note >= fretLo && e.note <= fretHi) add(e.time - strumLead, Ev::Fret, e.note, 0);
    }
    // gh4's drummer_static_tree has no arm nodes and the XEX no
    // Drum_iterator: the drummer's arms are his body / mocap clips [C data
    // guitar_anim_tree.qb; C: no Drum_iterator script or string].
    if (role_ == band::Role::Drummer && !model_->member.gh4) {
        for (const ChartEvent& e : s.chart->drums) {
            if ((e.note >= 37 && e.note <= 45) || (e.note >= 49 && e.note <= 57)) {
                add(e.time - drumLead, Ev::DrumArm, e.note, 0);
                add(e.time, Ev::Cymbal, e.note, 0);
            }
        }
    }
    // gh4: the drummer's arms are mocap, but the DrumKit's pieces (cymbals,
    // toms, snare, kick) still wobble per hit. Drumkit_anim_iterator walks
    // <song>_drums_notes and sends applydrumkitdifference_playanim of
    // drumkit_anims[i] to the DrumKit; here that is a difference clip composed
    // onto the pose by drumKit_[i] [C scripts\guitar\guitar_hand_events.qb].
    if (role_ == band::Role::Drummer && model_->member.gh4) {
        // note 85 (drumkit_anims[13], Cymbal_4) is gated on is_current_band_metallica
        // in the iterator; World Tour is never Metallica, so note 85 is skipped --
        // the shared gh4 iterator's gate [C guitar_hand_events.qb; I: no Metallica
        // band on World Tour, same proxy gd10 uses].
        const bool metallica = model_->member.profileName.rfind("LarsUlrich", 0) == 0;
        for (const ChartEvent& e : s.chart->drums) {
            const int idx = drumKitIndex(e.note);
            if (idx >= 0 && (idx != 13 || metallica)) add(e.time, Ev::DrumKit, idx, 0);
        }
    }
    noteLogHits_.clear();
    if (std::getenv("GD07_NOTELOG")) {
        if (role_ == band::Role::Drummer)
            for (const ChartEvent& e : s.chart->drums)
                if (bandnotes::drumCountIndex(e.note) >= 0) noteLogHits_.push_back(e.time);
        if (guitarLike())
            for (const ChartNote& n : s.chart->notes(!bassLike() || s.guitarPart ? Part::Guitar : Part::Rhythm, 3)) noteLogHits_.push_back(n.time);
    }
    // Card 30: the drummer's arm clips from his chart (render/band_notes.cpp).
    if (drumNotes_) {
        drumPlan_ = bandnotes::planDrummer(g, *s.chart, s.startMs, [this](uint32_t n) { return random(n); });
        for (size_t i = 0; i < drumPlan_.size(); ++i) add(std::max(drumPlan_[i].t, s.startMs), Ev::DrumStep, int(i), 0);
        sync_ = DrumSync{};
        sync_.on = std::getenv("GD07_DRUM_SYNCLOG") != nullptr;
        if (sync_.on) {
            for (const ChartEvent& e : s.chart->drums)
                if (e.note >= 74 && e.note <= 82 && e.time < 30000) sync_.notes.push_back({e.time, e.note});
            sync_.palm[0] = rig_.find(K("Bone_Palm_L")), sync_.palm[1] = rig_.find(K("Bone_Palm_R"));
            {
                std::string cands;
                for (const auto& [key, idx] : rig_.index) {
                    std::string nm = qbkey::name(key), lo = nm;
                    for (char& ch : lo) ch = char(std::tolower(uint8_t(ch)));
                    if (lo.find("stick") != std::string::npos || lo.find("hand") != std::string::npos || lo.find("palm") != std::string::npos ||
                        lo.find("index") != std::string::npos || lo.find("wrist") != std::string::npos)
                        cands += nm + " ";
                }
                SDL_Log("drumsync: hand bones: %s", cands.c_str());
            }
            // GD07_DRUM_SYNCLOG=<left bone>,<right bone>: the contact bones (default the palms).
            if (const char* v = std::getenv("GD07_DRUM_SYNCLOG"); v && std::strchr(v, ',')) {
                const std::string str(v);
                const size_t c = str.find(',');
                const int l = rig_.find(qbkey::key(str.substr(0, c))), r = rig_.find(qbkey::key(str.substr(c + 1)));
                if (l >= 0 && r >= 0) sync_.palm[0] = l, sync_.palm[1] = r;
            }
            // Up: the bind pose's axis from the root to the head.
            std::vector<Mat34> w;
            worldMatrices(rig_, rig_.bind, w);
            if (const int hd = rig_.find(K("Bone_Head")); hd >= 0) {
                const Vec h = posOf(w[size_t(hd)]);
                const float ax[3] = {std::fabs(h.x), std::fabs(h.y), std::fabs(h.z)};
                sync_.up = ax[0] > ax[1] && ax[0] > ax[2] ? 0 : ax[1] > ax[2] ? 1 : 2;
            }
            SDL_Log("drumsync: %s, %zu hits (74-82) in the first 30 s, palms %d %d, up axis %d, %s timing", s.chart->song.c_str(), sync_.notes.size(),
                    sync_.palm[0], sync_.palm[1], sync_.up, bandnotes::drumSyncLegacy() ? "legacy" : "card 257");
        }
        if (std::getenv("GD07_ANIMLOG")) {
            int n[4] = {0, 0, 0, 0};
            for (const auto& st : drumPlan_) ++n[st.kind];
            SDL_Log("anim: drummer plan for %s: %zu steps (stance %d special %d trans %d stick %d)", s.chart->song.c_str(), drumPlan_.size(), n[0], n[1], n[2],
                    n[3]);
        }
    }
    // gh4: Band_PlayClip {clip startframe}: the clip struct's anims.<member>
    // from that frame, its arms.<member> (the song's mocap: <song>_S_01 for
    // the singer and the bassist, _D_ the drummer, _G_ the guitarist) [C data
    // <song>_performance, <song>_song_scripts.qb; I: the playback rules].
    mocaps_.clear();
    if (model_->member.gh4)
        for (const qb::Struct* p : s.performance) {
            const qb::Value* tv = p->find(K("time"));
            const qb::Struct* params = structOf(p->find(K("params")));
            if (!tv || !params || keyOf(p->find(K("scr"))) != K("band_playclip")) continue;
            const uint32_t clipKey = keyOf(params->find(K("clip")));
            const qb::Struct* cs = structOf(g.find(clipKey));
            if (!cs && s.songFiles)
                for (const qb::File& f : *s.songFiles)
                    if ((cs = structOf(f.find(clipKey)))) break;
            const qb::Struct* anims = cs ? structOf(cs->find(K("anims"))) : nullptr;
            // A clip whose anims has no entry for this member sends it to idle
            // (0x82196A90: BandManager_ChangeIk + the band manager's idle,
            // 0x8211D6B8 -> the member's vtable +0x14): the guitarist's,
            // bassist's and singer's 0x82122FB0 ends a running clip there
            // (end_moment_anim) and picks an idle with blend 0; the drummer's
            // (0x82404908) does nothing; $none leaves the member alone [C]
            // (GD10-069 / D120). GD07_CLIP_IDLE_LEGACY=1: no entry = $none.
            static const bool clipIdleLegacy = std::getenv("GD07_CLIP_IDLE_LEGACY") != nullptr;
            if (anims && !anims->find(model_->member.object) && role_ != band::Role::Drummer && !clipIdleLegacy) {
                add(tv->number(), Ev::ClipIdle, 0, 0, p);
                continue;
            }
            const uint32_t key = anims ? keyOf(anims->find(model_->member.object)) : 0;
            if (std::getenv("GD07_ANIMLOG"))  // development aid: each clip's entry for this member
                SDL_Log("anim: role %d playclip %s at %.0f ms: %s%s", int(role_), qbkey::name(clipKey).c_str(), tv->number(),
                        key ? qbkey::name(key).c_str() : "(no entry)", key && key != K("none") && !model_->clip(key) ? " (clip not loaded)" : "");
            if (!key || key == K("none")) continue;
            Mocap mc;
            mc.key = key;
            mc.clip = clip(key);
            if (!mc.clip) continue;
            const qb::Value* sf = params->find(K("startframe"));
            mc.startFrame = sf ? float(sf->number()) : 0.0f;
            if (const qb::Value* ef = params->find(K("endframe"))) mc.endFrame = float(ef->number());
            if (const qb::Struct* arms = structOf(cs->find(K("arms")))) mc.arms = structOf(arms->find(model_->member.object));
            if (const qb::Struct* sn = structOf(cs->find(K("startnodes"))))
                if (const qb::Value* nv = sn->find(model_->member.object); nv && (nv->type == qb::Type::String || nv->type == qb::Type::WString))
                    mc.startNode = nv->str;
            mocaps_.push_back(mc);
            add(tv->number(), Ev::Mocap, int(mocaps_.size() - 1), 0, p);
        }
    for (const qb::Struct* p : s.performance) {
        const qb::Value* tv = p->find(K("time"));
        const qb::Struct* params = structOf(p->find(K("params")));
        if (!tv || !params || keyOf(params->find(K("name"))) != model_->member.object) continue;
        add(tv->number(), Ev::Perf, 0, 0, p);
    }
    std::stable_sort(fixed_.begin(), fixed_.end(), [](const Event& a, const Event& b) { return a.t < b.t; });
    for (size_t i = 0; i < fixed_.size(); ++i) fixed_[i].seq = i;
    seq_ = fixed_.size() + 1;
    fixedAt_ = 0;

    // create_guitarist / create_bassist / create_drummer / create_vocalist
    // at the member's creation [C scripts].
    const double t0 = s.startMs;
    now_ = t0;
    ragdollResets_.push_back(t0);  // the ragdoll starts on the member's first pose
    if (guitarLike()) {
        const uint32_t strumSet = extendKey(role_ == band::Role::Bassist && !model_->member.gh4 ? K("normal") : strumStyle_, "_Strums");
        if (const qb::Struct* ss = structOf(g.find(strumSet))) rightArm_.play(clip(keyOf(ss->find(K("no_strum_anim")))), t0, 0.2f);
        if (fretAnims_) leftArm_.play(clip(keyOf(fretAnims_->find(K(bassLike() ? "track_106" : "track_123")))), t0, fretBlend_);
        if (fingerAnims_) leftHand_.play(clip(keyOf(fingerAnims_->find(K("track_none")))), t0, 0.2f);
    }
    if (role_ == band::Role::Drummer && !model_->member.gh4) {
        twistClip_ = clip(K("test_drum_bodytwist_d"));
        schedule(t0 + kFrameMs, Ev::Twist);
    }
    // create_guitarist (the menus' members): a front-end stance starts with
    // both arms off at once (hero_toggle_arms num_arms = 0 blend_time = 0) [C script].
    if (s.stance && guitarLike() && (stance_ == K("stance_frontend") || stance_ == K("stance_frontend_guitar"))) {
        disableArms_ = armsDisabled_ = 2;
        leftStrength_.set(0, t0, 0), rightStrength_.set(0, t0, 0);
    }
    // setup_character_anims: the anim struct member's facial_anims, also
    // the default Band_ChangeFacialAnims' fa_type extends [C script].
    if (model_->member.gh4) {
        const qb::Struct* part = animProfile();
        facialAnims_ = part ? keyOf(part->find(K("facial_anims"))) : 0;
    } else if (const qb::Struct* set = structOf(animSet())) {
        facialAnims_ = keyOf(set->find(K("facial_anims")));
    }
    if (facialAnims_ == K("none")) facialAnims_ = 0;
    facialAnimsDefault_ = facialAnims_;
    facialAnim_ = K("idle");
    // drummer_start_anims with use_drummer_events = 0 (gh4): no stance loop
    // (Band_ChangeStance ignores the drummer) but initial_drummer_anim:
    // Drum_Lars_StandardLP_NoTempo for a Metallica band, else
    // Drum_Andy_StandardLP_NoTempo (also when the Lars clip is absent),
    // cycling [C script; I: is_current_band_metallica as "the drummer is Lars"].
    const anim::Clip* drumLoop = nullptr;
    uint32_t drumKey = 0;
    if (role_ == band::Role::Drummer && model_->member.gh4 && [&] { const qb::Value* v = g_->find(K("use_drummer_events")); return v && v->number() == 0; }()) {
        drumKey = model_->member.profileName.rfind("LarsUlrich", 0) == 0 ? K("Drum_Lars_StandardLP_NoTempo") : K("Drum_Andy_StandardLP_NoTempo");
        if (!model_->clip(drumKey)) drumKey = K("Drum_Andy_StandardLP_NoTempo");
        drumLoop = model_->clip(drumKey);
    }
    if (std::getenv("GD07_ANIMLOG"))
        SDL_Log("anim: role %d: %zu mocap clips, facial_anims %s, anim_set %s", int(role_), mocaps_.size(), qbkey::name(facialAnims_).c_str(),
                qbkey::name(keyOf(animProfile() ? animProfile()->find(K("anim_set")) : nullptr)).c_str());
    // Card 23 (owner: the drummer's arms do not move in Dammit): a song that
    // gives the drummer no mocap clip (Dammit: none of its 12 Band_PlayClip
    // clips has a drummer entry) left him on the NoTempo loop for the whole
    // song (14-19 cm/s of hand motion against 60-155 cm/s on his tempo
    // loops). Such a drummer now plays his anim_set's tempo idle loops
    // (l_drum_loops_standard_anims_set: Drum_Andy_StandardLP_<stance>_<075|100|120>_01,
    // picked by the song tempo like the other members' idles), the NoTempo
    // loop only when the set has no clip for him [I: a guess, the start
    // script's handover to the idle loops was not read].
    // GD07_DRUM_ARMS_LEGACY=1: the NoTempo loop all song, as before.
    static const bool drumArmsLegacy = std::getenv("GD07_DRUM_ARMS_LEGACY") != nullptr;
    bool started = false;
    if (drumNotes_) {
        started = true;  // the plan's first step (stance_g, the NoTempo loop) at t0
    } else if (drumLoop && !drumArmsLegacy && mocaps_.empty()) {
        const int played = stats_.bodyAnims;
        bodyIteration(t0);
        started = stats_.bodyAnims != played;
        if (!started) ++bodyGen_;  // drop the iteration's one-frame retry: the NoTempo loop instead
    }
    if (started) {
    } else if (drumLoop) {
        playClip(drumKey, 0, true, t0);
    } else {
        bodyIteration(t0);
    }
    facial(t0);
    return true;
}

// hero_play_tempo_anim_cfunc (0x821090B0 -> 0x82108E58): anim_set.<stance>.
// <anim>.<skill>.<speed>, a random entry other than the last one played;
// skill from player 1's health (< 0.66 bad, > 1.33 good, 0x82108C90),
// speed from the song tempo (0x82108B60: below the mean of slow_tempo and
// med_tempo slow, below the mean of med_tempo and fast_tempo med, else
// fast; the tempo is 60000 / current_song_beat_time) [C].
const anim::Clip* Animator::tempoAnim(uint32_t animKey, double t, uint32_t& key) {
    key = 0;
    const qb::Value* set = animSet();
    const qb::Struct* st = structOf(set);
    if (!st) return nullptr;
    const qb::Struct* stance = structOf(g_->field(*st, stance_));
    const qb::Struct* anims = stance ? structOf(stance->find(animKey)) : nullptr;
    if (!anims) return nullptr;
    const venue::Performance p = perf_ ? perf_->at(t) : venue::Performance::Medium;
    const qb::Struct* bySkill = structOf(anims->find(p == venue::Performance::Poor ? K("bad") : p == venue::Performance::Good ? K("good")
                                                                                                                             : K("normal")));
    if (!bySkill) return nullptr;
    // The beat at t (the fretbars around it) [I: current_song_beat_time is the fretbar spacing].
    double beat = 500;
    if (fretbars_.size() >= 2) {
        size_t i = size_t(std::upper_bound(fretbars_.begin(), fretbars_.end(), int32_t(t)) - fretbars_.begin());
        i = std::clamp<size_t>(i, 1, fretbars_.size() - 1);
        beat = std::max(1, fretbars_[i] - fretbars_[i - 1]);
    }
    const double bpm = 60000.0 / beat;
    const uint32_t speed = bpm < (slowTempo_ + medTempo_) * 0.5 ? K("slow") : bpm < (medTempo_ + fastTempo_) * 0.5 ? K("med") : K("fast");
    const qb::Value* arr = bySkill->find(speed);
    if (!arr || arr->type != qb::Type::Array || !arr->arr || arr->arr->values.empty()) return nullptr;
    const auto& v = arr->arr->values;
    size_t pick = 0;
    if (v.size() > 1) {
        pick = random(uint32_t(v.size()));
        if (keyOf(&v[pick]) == lastAnim_) {
            size_t other = random(uint32_t(v.size() - 1));
            if (other == pick) ++other;
            pick = other;
        }
    }
    key = keyOf(&v[pick]);
    lastAnim_ = key;
    return clip(key);
}

// hero_toggle_arms through hero_play_adjusting_random_anims: disable_arms 2
// both arms off, 1 the strumming arm off, 0 both on; each over 0.25 s [C scripts].
void Animator::setArms(int disable, double t, float blend) {
    if (!guitarLike()) return;
    auto toggle = [&](int num, int prev) {
        bool disL = false, enL = false, disR = false, enR = false;
        if (num == 0) {
            if (prev == 1) disR = true;
            else if (prev == 2) disL = disR = true;
        } else if (num == 1) {
            if (prev == 2) disR = enL = true;
        } else if (num == 2) {
            if (prev == 0) enL = enR = true;
            else if (prev == 1) enR = true;
        }
        if (disL) leftStrength_.set(0, t, blend);
        if (enL) leftStrength_.set(1, t, blend);
        if (disR) rightStrength_.set(0, t, blend);
        if (enR) rightStrength_.set(1, t, blend);
    };
    if (disable == 2 && armsDisabled_ != 2) {
        toggle(0, 2 - armsDisabled_);
        armsDisabled_ = 2;
    } else if (disable == 1 && armsDisabled_ != 1) {
        toggle(1, 2 - armsDisabled_);
        armsDisabled_ = 1;
    } else if (disable == 0 && armsDisabled_ != 0) {
        toggle(2, 2 - armsDisabled_);
        armsDisabled_ = 0;
    }
}

// One pass of hero_play_adjusting_random_anims' loop up to its wait.
void Animator::bodyIteration(double t) {
    setArms(disableArms_, t, 0.25f);
    uint32_t key = 0;
    const anim::Clip* c = tempoAnim(currentAnim_, t, key);
    // GD07_ANIMLOG=1: each body clip a member starts (development aid).
    static const bool animLog = std::getenv("GD07_ANIMLOG") != nullptr;
    if (animLog)
        SDL_Log("anim: %.0f ms role %d stance %s anim %s -> %s (%.2f s)", t, int(role_), qbkey::name(stance_).c_str(), qbkey::name(currentAnim_).c_str(),
                c ? qbkey::name(key).c_str() : "(none)", c ? double(c->duration) : 0.0);
    ++bodyGen_;
    if (c) {
        body_.play(c, t, bodyBlend_);
        bodyBlend_ = 0.2f;
        bodyKey_ = key; bodyHist_.push_back({key, body_.plays.back().start, body_.plays.back().offset});
        scheduleClipEvents(key, t);
        ++stats_.bodyAnims;
        schedule(t + std::max(kFrameMs, double(c->duration) * 1000.0), Ev::BodyDone, 0, 0, bodyGen_);
    } else {
        schedule(t + kFrameMs, Ev::BodyDone, 0, 0, bodyGen_);  // Wait 1 gameframe [C script]
    }
}

// ped_animevents.<clip> = [{time scr params}]: each entry's script at `time`
// s into the clip while it plays (a later body clip cancels the rest) --
// Casey's / Judy's Star Power anims fire StarPower_ShootShotgun (spCaseyShoot:
// Do_StarPower_ShotgunFX's shots), Johnny's StarPower_FlameThrowerFlames
// (spJohnnyFlamesOn: Do_StarPower_FlameThrowerFX's flames) [C data
// ped_animevents, scripts guitar_starpower.qb; I: times at the clip's own rate].
void Animator::scheduleClipEvents(uint32_t clipKey, double t) {
    const qb::Value* all = g_ ? g_->find(K("ped_animevents")) : nullptr;
    if (!all || !all->st) return;
    const qb::Value* list = all->st->find(clipKey);
    if (!list || list->type != qb::Type::Array || !list->arr) return;
    for (const qb::Value& e : list->arr->values)
        if (e.type == qb::Type::Struct && e.st) {
            const qb::Value* at = e.st->find(K("time"));
            schedule(t + (at ? double(at->number()) : 0.0) * 1000.0, Ev::ClipEvent, 0, 0, bodyGen_, e.st.get());
        }
}

void Animator::bodyFinished(double t) {
    if (scriptedClip_) {  // a scripted clip: looped (Cycle = 1) or held
        if (scriptedCycle_) {
            const uint32_t k = scriptedClip_;
            playClip(k, 0, true, t);
        }
        return;
    }
    if (specialOnce_) {
        specialOnce_ = false;
        stance_ = nextStance_ = K("Stance_A");
        currentAnim_ = K("idle"), nextAnim_ = 0, cycle_ = true, repeat_ = 1;
        disableArms_ = nextDisableArms_ = 0;
        bodyIteration(t);
        return;
    }
    if (nextStance_ != stance_) {
        // play_stance_transition_cfunc: anim_set.<old>.transitions.<new> [I: the C function's lookup].
        const anim::Clip* tr = nullptr;
        if (const qb::Struct* st = structOf(animSet()))
            if (const qb::Struct* old = structOf(g_->field(*st, stance_)))
                if (const qb::Struct* trs = structOf(old->find(K("transitions")))) tr = clip(keyOf(trs->find(nextStance_)));
        if (tr) {
            body_.play(tr, t, 0.2f);
            ++bodyGen_;
            schedule(t + std::max(kFrameMs, double(tr->duration) * 1000.0), Ev::TransitionDone, 0, 0, bodyGen_);
            return;
        }
        stance_ = nextStance_;
        afterStance(t, true);
        return;
    }
    afterStance(t, false);
}

void Animator::afterStance(double t, bool stanceChanged) {
    if (stanceChanged && queuedStance_) {  // the queued change waits for this stance's first anim
        const uint32_t q = queuedStance_;
        queuedStance_ = 0;
        const bool qIntro = q == K("intro") || q == K("intro_smstg") || q == K("stance_frontend") || q == K("stance_frontend_guitar");
        afterStanceBody(t, stanceChanged);
        nextStance_ = q;
        if (guitarLike()) nextDisableArms_ = qIntro ? 2 : 0;
        return;
    }
    afterStanceBody(t, stanceChanged);
}

void Animator::afterStanceBody(double t, bool stanceChanged) {
    const bool introish = nextStance_ == K("intro") || nextStance_ == K("intro_smstg") || nextStance_ == K("stance_frontend") ||
                          nextStance_ == K("stance_frontend_guitar");
    if (nextAnim_ == 0 && !stanceChanged) {
        if (!cycle_) {
            repeat_ -= 1;
            if (repeat_ < 1) repeat_ = 0;
        }
        if (!cycle_ && repeat_ <= 0) {
            currentAnim_ = K("idle");
            cycle_ = true;
            if (!introish) disableArms_ = 0;
        }
    } else {
        repeat_ = nextRepeat_;
        uint32_t next = nextAnim_;
        bool cycleNext = cycleNext_;
        if (next == 0) next = K("idle"), cycleNext = true;
        stance_ = nextStance_;
        currentAnim_ = next;
        cycle_ = cycleNext;
        disableArms_ = introish ? 2 : nextDisableArms_;
        nextAnim_ = 0;
        cycleNext_ = true;
        nextDisableArms_ = 0;
    }
    bodyIteration(t);
}

// handle_play_anim [C script].
void Animator::playAnimEvent(const qb::Struct& p, double t) {
    const uint32_t a = keyOf(p.find(K("anim")));
    const qb::Value* rc = p.find(K("repeat_count"));
    const int repeat = rc ? int(rc->number()) : 1;
    const bool cycle = hasFlag(p, K("cycle"));
    int arms = 0;
    if (hasFlag(p, K("disable_auto_arms"))) arms = 2;
    else if (hasFlag(p, K("disable_auto_strum"))) arms = 1;
    if (hasFlag(p, K("no_wait"))) {
        currentAnim_ = a ? a : K("idle");
        nextAnim_ = 0;
        repeat_ = repeat;
        cycle_ = cycle;
        if (guitarLike()) disableArms_ = arms;
        bodyIteration(t);  // obj_killspawnedscript + obj_spawnscriptnow
    } else {
        nextAnim_ = a ? a : K("idle");
        nextRepeat_ = repeat;
        cycleNext_ = cycle;
        if (guitarLike()) nextDisableArms_ = arms;
    }
}

// play_special_anim (guitar_character.qb): disable_arms 2 (hero_disable_arms
// for the guitarist / bassist), the random loop killed, `stance` set, the
// tempo anim `anim` now (hero_play_tempo_anim_cfunc) and again when it ends
// [C script; I: the loop is the body loop with cycle].
void Animator::playSpecial(uint32_t stance, uint32_t anim, double t, float blend, int disableArms) {
    scriptedClip_ = 0;
    stance_ = nextStance_ = stance;
    currentAnim_ = anim ? anim : K("idle");
    nextAnim_ = 0;
    cycle_ = true, repeat_ = 1;
    if (guitarLike()) disableArms_ = nextDisableArms_ = disableArms;  // play_special_anim disable_arms (default 2)
    // The clip once, blended in over blendduration; when it ends (hero_wait_
    // until_anim_finished) stance Stance_A and guitarist_idle / bandmember_idle
    // [C script play_special_anim; I: the arms back over 0.25 s from the end,
    // GH3 starts that 0.25 s before it].
    specialOnce_ = true;
    bodyBlend_ = std::max(0.0f, blend);
    bodyIteration(t);
}

// Transition_PlayAnim_Spawned {Anim [stance] [Cycle]}: the named clip on its
// own (devil_finish_anim, devil_lose_anim); Cycle = 1 loops it, otherwise
// the last frame holds; the random anims stop [C scripts].
void Animator::playClip(uint32_t clipKey, uint32_t stance, bool cycle, double t) {
    const anim::Clip* c = clip(clipKey);
    if (!c) return;
    specialOnce_ = false;  // Obj_SwitchScript ends play_special_anim
    if (stance) stance_ = nextStance_ = stance;
    nextAnim_ = 0;
    if (guitarLike()) disableArms_ = nextDisableArms_ = 2;
    setArms(disableArms_, t, 0.25f);
    ++bodyGen_;
    ++stats_.bodyAnims;
    body_.play(c, t, 0.2f);
    bodyKey_ = clipKey; bodyHist_.push_back({clipKey, body_.plays.back().start, body_.plays.back().offset});
    scheduleClipEvents(clipKey, t);
    scriptedClip_ = clipKey, scriptedCycle_ = cycle;
    schedule(t + std::max(kFrameMs, double(c->duration) * 1000.0), Ev::BodyDone, 0, 0, bodyGen_);
}

// handle_change_stance [C script].
void Animator::changeStanceEvent(uint32_t stance, bool noWait, double t) {
    const bool introish = stance == K("intro") || stance == K("intro_smstg") || stance == K("stance_frontend") ||
                          stance == K("stance_frontend_guitar");
    if (noWait) {
        nextStance_ = stance;
        if (guitarLike()) disableArms_ = nextDisableArms_ = introish ? 2 : 0;
        bodyFinished(t);  // the transition now, then the idle loop
    } else if (nextStance_ != stance_ && nextStance_ != stance) {
        // A change already pending (play_intro_anims: intro no_wait, then
        // Stance_A): this one follows it, as GH3's script queue runs them in
        // order [I: the queue's depth].
        queuedStance_ = stance;
    } else {
        nextStance_ = stance;
        if (guitarLike()) nextDisableArms_ = introish ? 2 : 0;
    }
}

// hero_strum_guitar [C script].
void Animator::strum(int length, double t) {
    lastStrumLength_ = length < shortStrum_ ? 0 : length < medStrum_ ? 1 : 2;
    const uint32_t len = lastStrumLength_ == 0 ? K("short") : lastStrumLength_ == 1 ? K("med") : K("long");
    const qb::Struct* set = structOf(g_->find(extendKey(strumStyle_, "_Strums")));
    if (!set) return;
    const qb::Value* arr = set->find(len);
    ++strumGen_;
    if (!missed_ && arr && arr->type == qb::Type::Array && arr->arr && !arr->arr->values.empty()) {
        const auto& v = arr->arr->values;
        const anim::Clip* c = clip(keyOf(&v[random(uint32_t(v.size()))]));
        if (c) {
            rightArm_.play(c, t, 0.1f);
            ++stats_.strums;
        }
    }
    // hero_wait_until_anim_finished StrumTimer, then the no-strum pose [C script].
    const double end = rightArm_.plays.empty() ? t : std::max(t, rightArm_.plays.back().end());
    schedule(end, Ev::StrumDone, 0, 0, strumGen_);
}

// facial_anim_loop: <member>_Info.facial_anims.<facial_anim> (idle when the
// struct has no such entry) at random, one after another; none, a struct
// that does not exist (an fa_type with no struct, e.g. the vocalist's
// _eyesclosed on facial_anims_male_rocker) or one without idle: the loop
// ends and the face keeps its last clip [C script].
void Animator::facial(double t, float blend) {
    ++faceGen_;
    const qb::Struct* fa = facialAnims_ ? structOf(g_->find(facialAnims_)) : nullptr;
    if (!fa || !fa->find(K("idle"))) return;
    const qb::Value* arr = fa->find(facialAnim_);
    if (!arr) arr = fa->find(K("idle"));
    facialAnim_ = K("idle");
    if (!arr || arr->type != qb::Type::Array || !arr->arr || arr->arr->values.empty()) return;
    const auto& v = arr->arr->values;
    const anim::Clip* c = clip(keyOf(&v[random(uint32_t(v.size()))]));
    face_.play(c, t, blend);
    ++stats_.facials;
    // hero_wait_until_anim_finished, then Wait 1 gameframe [C script].
    schedule(t + (c ? double(c->duration) * 1000.0 : 0.0) + kFrameMs, Ev::FaceDone, 0, 0, faceGen_);
}

// play_special_facial_anim: the anim (no blend), then facial_anim_loop again [C script].
void Animator::playFacial(uint32_t anim, double t) {
    const anim::Clip* c = clip(anim);
    ++faceGen_;
    face_.play(c, t, 0);
    ++stats_.facials;
    schedule(t + (c ? double(c->duration) * 1000.0 : 0.0), Ev::FaceDone, 1, 0, faceGen_);
}

void Animator::handle(const Event& e) {
    const double t = e.t;
    switch (e.kind) {
    case Ev::Strum: strum(e.a, t); break;
    case Ev::StrumDone:
        if (e.gen == strumGen_)
            if (const qb::Struct* set = structOf(g_->find(extendKey(strumStyle_, "_Strums"))))
                rightArm_.play(clip(keyOf(set->find(K("no_strum_anim")))), t, 0.2f);
        break;
    case Ev::Fret:
        if (fretAnims_) {
            char name[16];
            std::snprintf(name, sizeof name, "track_%d", e.a);
            if (const anim::Clip* c = clip(keyOf(fretAnims_->find(K(name))))) {
                leftArm_.play(c, t, fretBlend_);
                ++stats_.frets;
            }
        }
        break;
    case Ev::Chord: {
        // FretFingers_iterator_CFunc (0x821119F8): the gem's colours joined by
        // '_' (at most four); released finger_note_padding s after the gem's
        // length unless a new gem came [C].
        if (!fingerAnims_) break;
        static const char* kColors[5] = {"green", "red", "yellow", "blue", "orange"};
        std::string chord;
        int n = 0;
        for (int i = 0; i < 5 && n < 4; ++i)
            if (e.a & (1 << i)) chord += (n++ ? "_" : "") + std::string(kColors[i]);
        ++chordGen_;
        if (chord.empty()) break;
        const qb::Value* v = fingerAnims_->find(qbkey::key(chord));
        const anim::Clip* c = clip(keyOf(v ? v : fingerAnims_->find(K("none"))));
        leftHand_.play(c, t, v ? fingerPress_ : fingerRelease_);
        ++stats_.chords;
        schedule(t + double(e.b) + double(numOf(*g_, "finger_note_padding", 0.01f)) * 1000.0, Ev::ChordRelease, 0, 0, chordGen_);
        break;
    }
    case Ev::ChordRelease:
        if (e.gen == chordGen_ && fingerAnims_) leftHand_.play(clip(keyOf(fingerAnims_->find(K("none")))), t, fingerRelease_);
        break;
    case Ev::Perf: {
        ++stats_.perfEvents;
        const uint32_t scr = keyOf(e.params->find(K("scr")));
        const qb::Struct* p = structOf(e.params->find(K("params")));
        if (std::getenv("GD07_ANIMLOG")) SDL_Log("anim: %.0f ms role %d perf %s", t, int(role_), qbkey::name(scr).c_str());  // development aid
        if (!p) break;
        if (scr == K("band_changestance")) {
            uint32_t st = keyOf(p->find(K("stance")));
            changeStanceEvent(st ? st : K("stance_a"), hasFlag(*p, K("no_wait")), t);
        } else if (scr == K("band_playanim")) {
            playAnimEvent(*p, t);
        } else if (scr == K("band_playidle")) {
            qb::Struct idle;
            idle.items.push_back({K("anim"), qb::Value{}});
            idle.items.back().value.type = qb::Type::Key;
            idle.items.back().value.key = K("idle");
            qb::Item flag;
            flag.value.type = qb::Type::Key;
            flag.value.key = K("cycle");
            idle.items.push_back(flag);
            playAnimEvent(idle, t);
        } else if (scr == K("band_playfacialanim")) {
            playFacial(keyOf(p->find(K("anim"))), t);
        } else if (scr == K("band_changefacialanims")) {
            // Band_ChangeFacialAnims: ff_anims / mf_anims by the body's sex,
            // else facial_anims_default extended by fa_type (ExtendCRC) or the
            // default itself; then facial_anim_loop again with blend_duration
            // (0.3 s) [C script].
            const qb::Value* ff = p->find(K("ff_anims"));
            const qb::Value* mf = p->find(K("mf_anims"));
            if (ff || mf) {
                facialAnims_ = keyOf(model_->member.female ? ff : mf);
            } else if (const qb::Value* type = p->find(K("fa_type")); type && type->type == qb::Type::String) {
                facialAnims_ = facialAnimsDefault_ ? extendKey(facialAnimsDefault_, type->str) : 0;
            } else {
                facialAnims_ = facialAnimsDefault_;
            }
            if (facialAnims_ == K("none")) facialAnims_ = 0;
            const qb::Value* bd = p->find(K("blend_duration"));
            facial(t, bd ? float(bd->number()) : 0.3f);
        }
        // Band_WalkToNode: not reproduced (docs/band.md "Gaps").
        break;
    }
    case Ev::Mocap: {
        // Band_PlayClip_CFunc [C 0x8219EF48]: startframe x 1/30 s (0x8219F088,
        // the constant 0.0333); each member's anim plays on the moment branch
        // with blendduration and blendoutduration 0 (0x82196C18..34: the
        // moment_blend switch, no cross-fade); disable_arms 0 for the
        // guitarist and the bassist, the call's (default 2) for the vocalist
        // and the drummer (0x8219F7EC..0x8219F894); then arms.<member>
        // (0x8219ED08): ik_targetl / ik_targetr guitar | slave
        // (ik_setchaintarget, blend 0), strum / fret / chord on | off
        // (strum_anim_mod over enable_strum_blend_time, fret_anim_mod over
        // enable_fret_blend_time, chord_anim_mod at once).
        const Mocap& mc = mocaps_[size_t(e.a)];
        const float offset = std::min(mc.startFrame * kClipFrameSec, mc.clip->duration);
        static const bool mocapLog = std::getenv("GD07_ANIMLOG") != nullptr;
        if (mocapLog)
            SDL_Log("anim: %.0f ms role %d mocap %s from %.2f s (%.2f s long)", t, int(role_), qbkey::name(mc.key).c_str(), double(offset),
                    double(mc.clip->duration));
        const bool gh4 = model_->member.gh4;
        // Card 30: the drummer's moments go on a full-body switch over his
        // arm clips, on over 0.1 s [spec].
        if (drumNotes_) momentW_.set(1, t, 0.1);
        body_.play(mc.clip, t, gh4 ? 0.0f : 0.3f, offset);
        bodyKey_ = mc.key; bodyHist_.push_back({mc.key, body_.plays.back().start, body_.plays.back().offset});
        ++bodyGen_;
        ++stats_.bodyAnims;
        mocapPlaying_ = true;
        if (gh4) {
            // Band_PlayClip_Finish_CFunc: the member on the clip's start
            // node, which the clip's root motion is relative to (97 Metallica
            // clips put the guitarist, the bassist and the singer on
            // drummer_start) [data; I: the teleport] (GD10-065).
            moveToNode(t, mc.startNode);
            ragdollResets_.push_back(t);
            // The mocap clips leave the forearms unanimated (Bone_Forearm_L/R
            // have no keys and are masked off in every _S_ / _B_ / _G_ clip
            // [C data]): the elbows come from the IK onto the clip's
            // Bone_IK_Hand_Slave_L/R, so the hand chains stay on whatever the
            // call's disable_arms says [I: disable_arms reaches the C
            // animation, not the IK strength; with the IK off James' arms hung
            // by his sides, his hands off the guitar].
            if (guitarLike()) setArms(0, t, 0.0f);
            if (mc.arms) {
                auto target = [&](uint32_t k) { return k == K("guitar") ? 0 : k == K("slave") ? 1 : -1; };
                setIkTargets(t, target(keyOf(mc.arms->find(K("ik_targetl")))), target(keyOf(mc.arms->find(K("ik_targetr")))));
                if (role_ != band::Role::Drummer) {
                    auto onOff = [&](uint32_t key, Ramp& r, float blend) {
                        const uint32_t v = keyOf(mc.arms->find(key));
                        if (v == K("on")) r.set(1, t, blend);
                        else if (v) r.set(0, t, blend);
                    };
                    onOff(K("strum"), strumMod_, numOf(*g_, "enable_strum_blend_time", 0.2f));
                    onOff(K("fret"), fretMod_, numOf(*g_, "enable_fret_blend_time", 0.0f));
                    onOff(K("chord"), chordMod_, 0.0f);
                }
            }
        } else {
            int arms = 0;
            if (mc.arms) {
                const bool strumOff = keyOf(mc.arms->find(K("strum"))) == K("off");
                const bool fretOff = keyOf(mc.arms->find(K("fret"))) == K("off") && keyOf(mc.arms->find(K("chord"))) == K("off");
                arms = strumOff && fretOff ? 2 : strumOff ? 1 : 0;
            }
            if (guitarLike()) setArms(arms, t, 0.25f);
        }
        double endMs = t + std::max(kFrameMs, double(mc.clip->duration - offset) * 1000.0);
        // endframe: return_characters_to_idle_at_song_time at event_time +
        // (endframe / 30 - startframe / 30) x 1000 [C 0x8219F920..0x8219F9B8],
        // whose Band_ForceToIdle comes a frame after that time [C script].
        if (gh4 && mc.endFrame >= 0)
            endMs = std::min(endMs, t + std::max(0.0, double(mc.endFrame * kClipFrameSec - offset) * 1000.0) + kFrameMs);
        schedule(endMs, Ev::BodyDone, 0, 0, bodyGen_);
        break;
    }
    case Ev::BodyDone:
        if (e.gen == bodyGen_ && drumNotes_) {  // the moment ends: the switch off over 0.1 s, the arm clips again [spec]
            if (mocapPlaying_) endMoment(t);
            mocapPlaying_ = false;
            momentW_.set(0, t, 0.1);
        } else if (e.gen == bodyGen_) {
            if (mocapPlaying_ && model_->member.gh4) endMoment(t);
            mocapPlaying_ = false;
            bodyFinished(t);
        }
        break;
    case Ev::DrumStep: {
        const bandnotes::DrumStep& st = drumPlan_[size_t(e.a)];
        if (bandnotes::drumSyncLegacy()) {
            // A one-shot whose clip is still playing (the count-in's stick-hits,
            // one step per fretbar) plays on [I].
            if (!st.loop && !drumLooping_ && !drumBody_.empty() && drumBody_.plays.back().clip == model_->clip(st.clip) &&
                t < drumBody_.plays.back().end())
                break;
        } else if (e.b == 1 && e.gen != drumGen_) {
            break;  // an early stance start overtaken by another clip
        } else if (st.clip == drumCurClip_ && drumCurKind_ != bandnotes::DrumStep::Trans && drumCurKind_ != bandnotes::DrumStep::Stick) {
            break;  // card 257: the same clip keeps playing (cycling on its markers) [spec]
        }
        // Card 257: a stance loop from 1 - k / (2 n) of its clip when k > 0;
        // started early after a one-shot (e.b 1): moved back by k' / (2 n),
        // k' = (event time - now) / (the event's note to the next drum note) [spec].
        float phase = 0;
        double kp = 0;
        const int n = st.kind == bandnotes::DrumStep::Stance ? drumClipCount(st.clip) : 0;
        if (!bandnotes::drumSyncLegacy() && n > 0) {
            double ph = st.hitSlots > 0 ? 1.0 - double(st.hitSlots) / (2.0 * n) : 0.0;
            if (e.b == 1 && st.noteGapMs > 0) kp = std::max(0.0, st.t - t) / st.noteGapMs, ph -= kp / (2.0 * n);
            ph -= std::floor(ph);  // a loop: wraps [I]
            phase = std::clamp(float(ph), 0.0f, 0.999f);
        }
        if (sync_.on && st.kind == bandnotes::DrumStep::Stance)
            SDL_Log("drumstep: %.0f ms (event %.0f) stance %s k %d n %d k' %.2f phase %.3f%s", t, st.t, qbkey::name(st.clip).c_str(), st.hitSlots, n, kp,
                    double(phase), e.b == 1 ? " early" : "");
        drumPlay(st.clip, t, st.blend, st.speed, st.loop, e.a, phase);
        drumCurKind_ = st.kind;
        break;
    }
    case Ev::DrumDone:
        if (e.gen != drumGen_) break;
        if (drumLooping_) {
            drumPlay(drumLoopClip_, t, 0, drumLoopSpeed_, true, e.a);  // the loop again
        } else {
            const size_t i = size_t(e.a);
            size_t ni = drumPlan_.size();
            for (size_t k = i + 1; k < drumPlan_.size(); ++k)
                if (drumPlan_[k].t > t) {
                    ni = k;
                    break;
                }
            const double next = ni < drumPlan_.size() ? drumPlan_[ni].t : 1e18;
            const float blendIn = numOf(*g_, "drum_blend_time", 0.3f);
            if (bandnotes::drumSyncLegacy()) {
                const bandnotes::DrumStep& st = drumPlan_[i];
                if (next - t >= 600.0) drumPlay(drumPlan_[0].clip, t, blendIn, 1.0f, true, e.a);
                else drumPlay(st.loopClip, t, blendIn, st.loopSpeed, true, e.a);
            } else if (next - t >= 600.0 || drumPlan_[ni].kind != bandnotes::DrumStep::Stance) {
                // A one-shot ended: the NoTempo stance_g loop when the next
                // event is 600 ms or more away, or not a stance [spec].
                drumPlay(drumPlan_[0].clip, t, blendIn, 1.0f, true, e.a);
            } else {
                // A stance under 600 ms away starts on the next frame, re-phased [spec].
                schedule(t + kFrameMs, Ev::DrumStep, int(ni), 1, drumGen_);
                break;
            }
            drumCurKind_ = bandnotes::DrumStep::Stance;
        }
        break;
    case Ev::ClipIdle:
        // 0x82122FB0 (PlayIdle, restart false): only for a member in a clip
        // (+0x39); kills handle_moment_anim_blending, runs end_moment_anim,
        // then the idle pick (0x82122EA0 with blend 0) [C]. The port keeps
        // the clip flag only while the clip plays (the original's lasts to
        // the next idle pick, where a late call only restarts the idle) [I].
        if (mocapPlaying_ && model_->member.gh4) {
            endMoment(t);
            mocapPlaying_ = false;
            specialOnce_ = false;
            scriptedClip_ = 0;
            nextAnim_ = 0;
            currentAnim_ = K("idle"), cycle_ = true, repeat_ = 1;
            bodyIteration(t);
        }
        break;
    case Ev::ClipEvent:
        if (e.gen == bodyGen_ && e.params)
            if (const uint32_t scr = keyOf(e.params->find(K("scr")))) clipEvents_.push_back({scr, structOf(e.params->find(K("params")))});
        break;
    case Ev::TransitionDone:
        if (e.gen == bodyGen_) {
            stance_ = nextStance_;
            afterStance(t, true);
        }
        break;
    case Ev::FaceDone:
        if (e.gen == faceGen_) facial(t);
        break;
    case Ev::DrumArm: {
        // Drum_iterator_CFunc (0x821121D8): notes 37..45 the left arm, 49..57
        // the right; Drummer_anims.track_<note>; last_<arm>_arm_note for the
        // twist [C]. play_drummer_<arm>_arm_anim: the hit, then after
        // drummer_arm_blend_out_delay the sticks down over 0.6 s [C script].
        const int arm = e.a <= 45 ? 0 : 1;
        char name[16];
        std::snprintf(name, sizeof name, "track_%d", e.a);
        const qb::Struct* da = structOf(g_->find(K("drummer_anims")));
        const qb::Value* arr = da ? da->find(K(name)) : nullptr;
        if (!arr || arr->type != qb::Type::Array || !arr->arr || arr->arr->values.empty()) break;
        const anim::Clip* c = clip(keyOf(&arr->arr->values[random(uint32_t(arr->arr->values.size()))]));
        if (!c) break;
        drumArm_[arm].play(c, t, drumBlend_);
        ++stats_.drumHits;
        lastArmNote_[arm] = e.a;
        schedule(t + double(c->duration) * 1000.0 + double(armBlendOutDelay_) * 1000.0, Ev::ArmDone, arm, 0, ++armGen_[arm]);
        break;
    }
    case Ev::ArmDone:
        if (e.gen == armGen_[e.a]) {
            const qb::Struct* da = structOf(g_->find(K("drummer_anims")));
            drumArm_[e.a].play(clip(da ? keyOf(da->find(K(e.a ? "stickdown_r" : "stickdown_l"))) : 0), t, 0.6f);
            lastArmNote_[e.a] = 0;  // drummer_clear_arm_twist_value_delay 0
        }
        break;
    case Ev::Cymbal: {
        // Drum_cymbal_iterator: 44/56 cymbal1, 45/57 cymbal2, 43/55 cymbal3,
        // 41/53 and 42/54 cymbal4, cymbal_anims[0..3] [C script].
        const int n = e.a >= 49 ? e.a - 12 : e.a;
        const int which = n == 44 ? 0 : n == 45 ? 1 : n == 43 ? 2 : (n == 41 || n == 42) ? 3 : -1;
        if (which < 0) break;
        const qb::Value* ca = g_->find(K("cymbal_anims"));
        if (!ca || ca->type != qb::Type::Array || !ca->arr || size_t(which) >= ca->arr->values.size()) break;
        if (const anim::Clip* c = clip(keyOf(&ca->arr->values[size_t(which)]))) {
            cymbal_[which].play(c, t, drumBlend_);
            ++stats_.cymbals;
        }
        break;
    }
    case Ev::DrumKit: {
        // gh4: play drumkit_anims[e.a] (a difference clip) on its kit node;
        // drumKit_blend_time is the applydrumkitdifference_playanim blend_period.
        const qb::Value* da = g_->find(K("drumkit_anims"));
        if (!da || da->type != qb::Type::Array || !da->arr || size_t(e.a) >= da->arr->values.size()) break;
        if (const anim::Clip* c = clip(keyOf(&da->arr->values[size_t(e.a)]))) {
            drumKit_[e.a].play(c, t, drumKitBlend_);
            ++stats_.cymbals;
        }
        break;
    }
    case Ev::Twist: {
        // drummer_autotwist, once a game frame: the twist moves
        // drummer_twist_rate toward compute_desired_drummer_twist (0x82107F48:
        // the mean of the two arms' twist factors of their last notes) [C].
        auto factor = [&](int arm) -> float {
            const int n = lastArmNote_[arm];
            if (arm == 0 ? !(n > 36 && n < 46) : !(n > 48 && n < 58)) return 0;
            const qb::Struct* f = structOf(g_->find(K(arm == 0 ? "drummer_left_arm_twist_factors" : "drummer_right_arm_twist_factors")));
            char name[16];
            std::snprintf(name, sizeof name, "track_%d", n);
            const qb::Value* v = f ? f->find(K(name)) : nullptr;
            return v ? v->number() : 0;
        };
        const float desired = (factor(0) + factor(1)) * 0.5f;
        const float diff = desired - twist_;
        if (std::fabs(diff) < twistRate_) twist_ = desired;
        else twist_ += diff > 0 ? twistRate_ : -twistRate_;
        schedule(t + kFrameMs, Ev::Twist);
        break;
    }
    }
}

void Animator::playerNote(double ms, bool hit) {
    if (!guitarLike()) return;
    advance(ms);
    if (hit) {
        missed_ = false;
        return;
    }
    if (missed_) return;
    missed_ = true;
    if (const qb::Struct* bad = structOf(g_->find(K("bad_strums")))) {
        const qb::Value* arr = bad->find(lastStrumLength_ == 0 ? K("short") : lastStrumLength_ == 1 ? K("med") : K("long"));
        if (arr && arr->type == qb::Type::Array && arr->arr && !arr->arr->values.empty())
            if (const anim::Clip* c = clip(keyOf(&arr->arr->values[0]))) rightArm_.play(c, ms, 0.1f);
    }
}

void Animator::advance(double ms) {
    for (;;) {
        const bool haveFixed = fixedAt_ < fixed_.size();
        const bool haveQueued = !queue_.empty();
        if (!haveFixed && !haveQueued) break;
        bool takeFixed = haveFixed;
        // The earlier of the two (the fixed one on a tie): this was inverted, so the
        // later one ran first and held the earlier back (a frozen band, still hands).
        if (haveFixed && haveQueued) takeFixed = !(fixed_[fixedAt_] > queue_.top());
        const Event e = takeFixed ? fixed_[fixedAt_] : queue_.top();
        if (e.t > ms) break;
        if (takeFixed) ++fixedAt_;
        else queue_.pop();
        handle(e);
    }
    now_ = std::max(now_, ms);
    if (sync_.on && !sync_.done) drumSyncSample(ms);
}

void Animator::drumSyncSample(double ms) {
    if (sync_.palm[0] < 0 || sync_.palm[1] < 0) return (void)(sync_.done = true);
    constexpr double kStep = 2.0;  // ms
    constexpr float kDepth = 0.015f;  // m: a lowest point at least this far below the stroke's top
    if (sync_.last < 0) sync_.last = ms;
    std::vector<anim::BonePose> tmp;
    std::vector<Mat34> w;
    for (double t = sync_.last + kStep; t <= ms && t <= 30200.0; t += kStep) {
        sync_.last = t;
        if (drumBody_.empty()) continue;
        // The newest started clip's marker crossings.
        for (size_t pi = drumBody_.plays.size(); pi-- > 0;) {
            const Play& p = drumBody_.plays[pi];
            if (!p.clip || p.start > t) continue;
            const float ct = clipTime(p, t);
            // A newly started clip: its crossings from its start offset on
            // (a marker at that offset included).
            const float prev = p.clip == sync_.lastClip && sync_.lastClipT >= 0 ? sync_.lastClipT : clipTime(p, p.start) - 1e-5f;
            if (model_->tempoMarkers) {
                for (const auto& [key, ms2] : *model_->tempoMarkers) {
                    if (model_->clip(key) != p.clip) continue;
                    for (float m : ms2)
                        if ((ct >= prev && m > prev && m <= ct) || (ct < prev && (m > prev || m <= ct))) sync_.markers.push_back(t);
                    break;
                }
            }
            sync_.lastClip = p.clip, sync_.lastClipT = ct;
            break;
        }
        Pose pose = rig_.bind;
        evalNode(rig_, drumBody_, t, pose, true, tmp);
        worldMatrices(rig_, pose, w);
        for (int i = 0; i < 2; ++i) {
            const Vec p = posOf(w[size_t(sync_.palm[i])]);
            const float y = sync_.up == 0 ? p.x : sync_.up == 1 ? p.y : p.z;
            float* h = sync_.h[i];
            h[0] = h[1], h[1] = h[2], h[2] = y;
            if (sync_.have < 3) {
                sync_.peak[i] = std::max(sync_.peak[i], y);
                continue;
            }
            if (h[1] < h[0] && h[1] <= h[2] && sync_.peak[i] - h[1] >= kDepth) {
                sync_.contacts.push_back(t - kStep);
                sync_.peak[i] = h[1];
            }
            sync_.peak[i] = std::max(sync_.peak[i], y);
        }
        sync_.have = std::min(sync_.have + 1, 3);
    }
    if (ms < 30200.0) return;
    sync_.done = true;
    std::sort(sync_.contacts.begin(), sync_.contacts.end());
    double sum = 0, sumAbs = 0, maxAbs = 0, hhSum = 0;
    int matched = 0, miss = 0, hh = 0;
    for (const auto& [nt, note] : sync_.notes) {
        double best = 1e18;
        for (double c : sync_.contacts)
            if (std::fabs(c - nt) < std::fabs(best)) best = c - nt;
        if (std::fabs(best) > 150.0) {
            ++miss;
            SDL_Log("drumsync: note %d at %d ms: no contact within 150 ms", note, nt);
            continue;
        }
        SDL_Log("drumsync: note %d at %d ms: contact %.0f ms (%+.0f)", note, nt, nt + best, best);
        sum += best, sumAbs += std::fabs(best), maxAbs = std::max(maxAbs, std::fabs(best)), ++matched;
        if (note == 78 || note == 79) hhSum += best, ++hh;  // closed, open
    }
    // Beat markers against the fretbars from the first hit to 30 s (the
    // spec's sync rule: marker i on fretbar i).
    {
        double mSum = 0, mAbs = 0, mMax = 0;
        int mN = 0;
        const double from = sync_.notes.empty() ? 0.0 : double(sync_.notes.front().first);
        for (int32_t fb : fretbars_) {
            if (fb < from || fb >= 30000) continue;
            double best = 1e18;
            for (double m : sync_.markers)
                if (std::fabs(m - fb) < std::fabs(best)) best = m - fb;
            if (std::fabs(best) > 1e17) continue;
            SDL_Log("drumsync: fretbar %d ms: marker %+.0f", fb, best);
            mSum += best, mAbs += std::fabs(best), mMax = std::max(mMax, std::fabs(best)), ++mN;
        }
        SDL_Log("drumsync: MARKERS %d fretbars: marker offset mean %+.1f ms, mean |off| %.1f ms, max |off| %.0f ms (%zu crossings)", mN, mN ? mSum / mN : 0.0,
                mN ? mAbs / mN : 0.0, mMax, sync_.markers.size());
    }
    SDL_Log("drumsync: SUMMARY %zu hits, %d matched, %d without a contact; offset mean %+.1f ms, mean |off| %.1f ms, max |off| %.0f ms; hi-hats (78-79) mean %+.1f "
            "ms over %d; %zu contacts",
            sync_.notes.size(), matched, miss, matched ? sum / matched : 0.0, matched ? sumAbs / matched : 0.0, maxAbs, hh ? hhSum / hh : 0.0, hh,
            sync_.contacts.size());
}

namespace {
// Development aid, GD07_ELBOWLOG=1 (card 14): per arm chain, the elbow's signed
// angle about its hinge, before and after the IK. Counts the animation's sides,
// the IK's side flips (frame to frame) and angles outside the spec's
// 14.07-165.93 degrees; prints the totals at exit.
struct ElbowStats {
    long animPos = 0, animNeg = 0, kneePos = 0, kneeNeg = 0, bindPos = 0, bindNeg = 0;
    long frames = 0, inverted = 0, flips = 0, outOfRange = 0, handMiss = 0;
    float worstMiss = 0;
    std::unordered_map<const void*, std::pair<double, float>> last;
    std::unordered_map<const void*, long> invByChain;  // (animator, chain) -> (ms, signed angle)
    ~ElbowStats() {
        if (frames || animPos || animNeg)
            std::fprintf(stderr,
                         "elbowlog total: arm-frames %ld inverted %ld flips %ld out-of-range %ld | anim side +%ld -%ld | knee anim +%ld -%ld | "
                         "bind arms +%ld -%ld | hand over 5 cm off target %ld (worst %.3f m)\n",
                         frames, inverted, flips, outOfRange, animPos, animNeg, kneePos, kneeNeg, bindPos, bindNeg, handMiss, double(worstMiss));
    }
};
// The signed angle at B from BA to BC about the (unit) axis, both projected onto
// the hinge plane: positive = counter-clockwise about the axis.
float hingeSigned(const Vec& BA, const Vec& BC, const Vec& axis) {
    const Vec ba = vsub(BA, Vec{axis.x * vdot(BA, axis), axis.y * vdot(BA, axis), axis.z * vdot(BA, axis)});
    const Vec bp = vsub(BC, Vec{axis.x * vdot(BC, axis), axis.y * vdot(BC, axis), axis.z * vdot(BC, axis)});
    const Vec cr{ba.y * bp.z - ba.z * bp.y, ba.z * bp.x - ba.x * bp.z, ba.x * bp.y - ba.y * bp.x};
    return std::atan2(vdot(axis, cr), vdot(ba, bp));
}
ElbowStats& elbowStats() {
    static ElbowStats s;
    return s;
}
}  // namespace

void Animator::evaluate(double ms, std::vector<Mat34>& world, std::vector<Mat34>& skin) const {
    evaluateImpl(ms, world, skin, true);
    // Development aid, GD07_MOUTHLOG=1 (card 45): the mouth's opening, mm:
    // the upper lip's lowest vertex (most weight on Bone_Lip_Upper_Mid) over
    // the lower lip's highest (Bone_Lip_Lower_Mid), skinned, in the head's
    // frame (+z up); and the same at the bind (the mesh as built).
    static const bool mouthLog = std::getenv("GD07_MOUTHLOG") != nullptr;
    if (mouthLog && model_ && model_->member.gh4) {
        struct ML {
            int head = -1, up = -1, lo = -1;
            Vec pu, pl;
            double last = -1e18;
            bool init = false;
        };
        static std::map<std::pair<const Animator*, const band::Model*>, ML> mls;
        ML& L = mls[{this, model_}];
        if (!L.init) {
            L.init = true;
            L.head = rig_.find(K("Bone_Head"));
            const int bu = rig_.find(K("Bone_Lip_Upper_Mid")), bl = rig_.find(K("Bone_Lip_Lower_Mid"));
            float zu = 1e9f, zl = -1e9f;
            if (L.head >= 0 && bu >= 0 && bl >= 0 && !model_->parts.empty()) {
                std::vector<Mat34> bw;
                worldOf(rig_, rig_.bind, bw);
                const Mat34& H = bw[size_t(L.head)];
                for (const scene::Mesh& m : model_->parts.front().scene.meshes)
                    for (size_t k = 0; k < m.positions.size() && k < m.blendIndices.size() && k < m.blendWeights.size(); ++k) {
                        const int b = m.blendIndices[k][0];
                        if (m.blendWeights[k][0] < 0.6f || (b != bu && b != bl)) continue;
                        const Vec p{m.positions[k][0], m.positions[k][1], m.positions[k][2]};
                        // In the head's frame (the bind world is rigid).
                        const Vec d = vsub(p, posOf(H));
                        const float hz = H.m[2] * d.x + H.m[6] * d.y + H.m[10] * d.z, hx = H.m[0] * d.x + H.m[4] * d.y + H.m[8] * d.z;
                        if (std::fabs(hx) > 0.006f) continue;
                        if (b == bu && hz < zu) zu = hz, L.pu = p, L.up = b;
                        if (b == bl && hz > zl) zl = hz, L.pl = p, L.lo = b;
                    }
                if (L.up >= 0 && L.lo >= 0)
                    SDL_Log("mouthlog %p: bind gap %.2f mm", static_cast<const void*>(model_), double(zu - zl) * 1000.0);
            }
        }
        if (L.up >= 0 && L.lo >= 0 && size_t(L.head) < world.size() && std::fabs(ms - L.last) >= 100) {
            L.last = ms;
            const Mat34& H = world[size_t(L.head)];
            auto hz = [&](const Vec& p) {
                const Vec d = vsub(p, posOf(H));
                return H.m[2] * d.x + H.m[6] * d.y + H.m[10] * d.z;
            };
            const float g = hz(xform(skin[size_t(L.up)], L.pu)) - hz(xform(skin[size_t(L.lo)], L.pl));
            SDL_Log("mouthlog %p: t %.0f gap %.2f mm", static_cast<const void*>(model_), ms, double(g) * 1000.0);
        }
    }
    // Development aid, GD07_NOTELOG=1 (card 30): per member and song second,
    // the note anims' share of the palms' motion (the final palms with vs
    // without the strum / fret / finger nodes: mean offset and its path, cm),
    // the palms' path (cm/s, model space) and the chart's hits that second.
    static const bool noteLog = std::getenv("GD07_NOTELOG") != nullptr;
    if (!noteLog || !model_) return;
    struct NL {
        double sec = -1e9;
        Vec lastOff[2], lastPalm[2];
        bool have = false;
        double off[2] = {0, 0}, offPath[2] = {0, 0}, palmPath[2] = {0, 0};
        int frames = 0;
        Stats st;
    };
    static std::unordered_map<const Animator*, NL> logs;
    NL& L = logs[this];
    const int pl = rig_.find(K("Bone_Palm_L")), pr = rig_.find(K("Bone_Palm_R"));
    if (pl < 0 || pr < 0 || world.size() <= size_t(std::max(pl, pr))) return;
    Vec off[2]{}, palm[2]{posOf(world[size_t(pl)]), posOf(world[size_t(pr)])};
    if (guitarLike()) {
        std::vector<Mat34> w2, s2;
        evaluateImpl(ms, w2, s2, false);
        off[0] = vsub(palm[0], posOf(w2[size_t(pl)])), off[1] = vsub(palm[1], posOf(w2[size_t(pr)]));
    }
    const double sec = std::floor(ms / 1000.0);
    if (sec != L.sec) {
        if (L.frames > 0) {
            int hits = 0;
            for (const double h : noteLogHits_)
                if (h >= L.sec * 1000.0 && h < (L.sec + 1) * 1000.0) ++hits;
            SDL_Log("notelog: %s role %d s %.0f hits %d strums %d frets %d chords %d drumclips %d | note-offset L %.1f R %.1f cm, path L %.1f R %.1f cm/s | palm path L %.1f R %.1f cm/s",
                    model_->member.profileName.c_str(), int(role_), L.sec, hits, stats_.strums - L.st.strums, stats_.frets - L.st.frets, stats_.chords - L.st.chords,
                    stats_.bodyAnims - L.st.bodyAnims, 100 * L.off[0] / L.frames, 100 * L.off[1] / L.frames, 100 * L.offPath[0], 100 * L.offPath[1],
                    100 * L.palmPath[0], 100 * L.palmPath[1]);
        }
        L.sec = sec, L.frames = 0, L.st = stats_;
        for (int i = 0; i < 2; ++i) L.off[i] = L.offPath[i] = L.palmPath[i] = 0;
    }
    for (int i = 0; i < 2; ++i) {
        L.off[i] += vlen(off[i]);
        if (L.have) L.offPath[i] += vlen(vsub(off[i], L.lastOff[i])), L.palmPath[i] += vlen(vsub(palm[i], L.lastPalm[i]));
        L.lastOff[i] = off[i], L.lastPalm[i] = palm[i];
    }
    L.have = true;
    ++L.frames;
}

void Animator::evaluateImpl(double ms, std::vector<Mat34>& world, std::vector<Mat34>& skin, bool noteNodes) const {
    std::vector<anim::BonePose> tmp;
    Pose pose = rig_.bind;
    if (drumNotes_) {
        // Card 30: the arm clips, the moment switch over them.
        evalNode(rig_, drumBody_, ms, pose, true, tmp);
        if (const float w = momentW_.at(ms); w > 0 && !body_.empty()) {
            Pose m = rig_.bind;
            evalNode(rig_, body_, ms, m, true, tmp);
            for (size_t b = 0; b < pose.size(); ++b) pose[b] = lerpXf(pose[b], m[b], w);
        }
    } else {
        evalNode(rig_, body_, ms, pose, true, tmp);
    }
    static const bool noFace = std::getenv("GD07_NO_FACE") != nullptr;  // development aid: the bind face
    if (!noFace) evalNode(rig_, face_, ms, pose, false, tmp);
    // tweakbones: the CAS face / physique tweaks on top of the face and body
    // clips (card 40 item 4), before the female difference, IK and constraints.
    applyRigTweaks(pose);
    applyShapes(pose);
    if (guitarLike() && noteNodes) {
        if (model_->member.gh4) {
            evalDelta(rig_, leftArm_, ms, fretMod_.at(ms), pose, tmp);
            evalDelta(rig_, leftHand_, ms, chordMod_.at(ms), pose, tmp);
            evalDelta(rig_, rightArm_, ms, strumMod_.at(ms), pose, tmp);
        } else {
            const float l = leftStrength_.at(ms), r = rightStrength_.at(ms);
            evalDelta(rig_, leftArm_, ms, l, pose, tmp);
            evalDelta(rig_, leftHand_, ms, l, pose, tmp);
            evalDelta(rig_, rightArm_, ms, r, pose, tmp);
        }
    }
    if (role_ == band::Role::Drummer) {
        for (const Node& n : drumArm_) evalNode(rig_, n, ms, pose, false, tmp);
        for (const Node& n : cymbal_) evalNode(rig_, n, ms, pose, false, tmp);
        // gh4: the DrumKit difference anims compose their wobble onto the pose.
        for (const Node& n : drumKit_) evalDelta(rig_, n, ms, 1.0f, pose, tmp);
        if (twistClip_ && twist_ != 0) {
            Node tw;
            tw.plays.push_back({twistClip_, 0, 0, 0, 1, nullptr});
            evalDelta(rig_, tw, ms, twist_, pose, tmp);
        }
    }
    worldOf(rig_, pose, world);

    // Two-bone IK onto the guitar's hand bones and the foot slaves: GH3's ik
    // node runs Havok's two-joints solver per Hero_Ik_params chain
    // (Function_823F78E0 builds each setup: bone0..2, bonetarget, hingeaxis,
    // cosmaxhingeangle (default -1), cosminhingeangle (1), first / second
    // joint gains = `strength` (1), end joint gain 0) [C]. The elbow / knee
    // turns about its hinge axis (in its own frame) to the angle the
    // target's distance asks for, clamped by the cosines; the shoulder / hip
    // then swings the chain onto the target; the end bone keeps its local
    // rotation (gain 0) [C: the setup; I: Havok's solve as documented]. The
    // free elbow bend before rolled the forearm, and with it the fret hand
    // (owner 11-04 doc 1.1).
    if (!chains_.empty()) {
        bool changed = false;
        for (const Chain& c : chains_) {
            // The legs and the drummer's / singer's arms always; the guitarists'
            // arms by hero_toggle_arms' strength [I: the others' toggles].
            float s = c.leg || !guitarLike() ? 1.0f : c.right ? rightStrength_.at(ms) : leftStrength_.at(ms);
            if (static const char* fs = std::getenv("GD07_IK_FORCE"); fs) s = float(std::atof(fs));  // development aid
            if (s <= 0) continue;
            const Vec A = posOf(world[size_t(c.b0)]), B = posOf(world[size_t(c.b1)]), C = posOf(world[size_t(c.b2)]);
            // gh4: the hand chain's target as ik_setchaintarget left it.
            int tgt = c.target;
            if (c.hand >= 0 && model_->member.gh4) {
                bool slave = c.slaveBone >= 0 && c.target == c.slaveBone;
                for (const IkSwitch& sw : ikSwitch_)
                    if (sw.t <= ms) slave = c.hand ? sw.slaveR : sw.slaveL;
                const int b = slave ? c.slaveBone : c.guitarBone;
                if (b >= 0) tgt = b;
            }
            const Vec T = posOf(world[size_t(tgt)]);
            const Vec BA = vsub(A, B), BC = vsub(C, B);
            const float lab = vlen(BA), lbc = vlen(BC);
            if (lab < 1e-5f || lbc < 1e-5f) continue;
            // 1. The hinge: the angle at B between BA and BC to reach |AT|.
            const float lat = vlen(vsub(T, A));
            float cosWant = (lab * lab + lbc * lbc - lat * lat) / (2 * lab * lbc);
            cosWant = std::clamp(cosWant, std::max(-1.0f, c.cosMax), std::min(1.0f, c.cosMin));
            const float cosNow = std::clamp(vdot(BA, BC) / (lab * lbc), -1.0f, 1.0f);
            const Vec axis = vnorm(qrot(rotOf(world[size_t(c.b1)]), c.hinge));  // the hinge axis in model space
            static const bool elbowLog = std::getenv("GD07_ELBOWLOG") != nullptr;
            if (elbowLog && lab > 0 && lbc > 0) {
                ElbowStats& es = elbowStats();
                const float th = hingeSigned(BA, BC, axis);
                if (std::fabs(th) > 0.25f && std::fabs(th) < 2.9f) (c.leg ? (th > 0 ? es.kneePos : es.kneeNeg) : (th > 0 ? es.animPos : es.animNeg))++;
                if (!c.leg && !es.last.count(&c)) {
                    if (bindWorld_.size() != rig_.size()) worldOf(rig_, rig_.bind, bindWorld_);
                    const Vec bB = posOf(bindWorld_[size_t(c.b1)]);
                    const float bt = hingeSigned(vsub(posOf(bindWorld_[size_t(c.b0)]), bB), vsub(posOf(bindWorld_[size_t(c.b2)]), bB),
                                                 vnorm(qrot(rotOf(bindWorld_[size_t(c.b1)]), c.hinge)));
                    (bt > 0 ? es.bindPos : es.bindNeg)++;
                    SDL_Log("elbowlog: %s %s arm bind angle %.1f deg (hinge %.0f %.0f %.0f)", model_->member.profileName.c_str(), c.right ? "right" : "left",
                            double(bt) * 57.29578, double(c.hinge.x), double(c.hinge.y), double(c.hinge.z));
                }
            }
            const float d = std::acos(cosWant) - std::acos(cosNow);
            // The sign: the turn about the axis that opens / closes the angle as wanted.
            auto angleAfter = [&](float a) {
                const Vec bc = qrot(Quat{axis.x * std::sin(a * 0.5f), axis.y * std::sin(a * 0.5f), axis.z * std::sin(a * 0.5f), std::cos(a * 0.5f)}, BC);
                return std::acos(std::clamp(vdot(BA, bc) / (lab * lbc), -1.0f, 1.0f));
            };
            const float want = std::acos(cosWant);
            float turn = std::fabs(angleAfter(d) - want) <= std::fabs(angleAfter(-d) - want) ? d : -d;
            // The bend keeps its side: of the two turns, the one that leaves
            // the elbow's signed angle about the hinge on the side the
            // animation bends it (the two often reach the angle equally well,
            // and the pick flipped frame to frame: the owner's flickering
            // guitarist / drummer forearms, 0.1-0.2 m jumps in 17 ms)
            // [I: a two-joint solver bends one way]. GD07_IK_SIDE_LEGACY=1: as before.
            static const bool sideLegacy = std::getenv("GD07_IK_SIDE_LEGACY") != nullptr;
            // Card 14 (docs/spec/gd07_arm_ik.md): the elbow / knee turns about its
            // one fixed hinge axis, always the same way: opening the joint is a turn
            // of +kBendSign about the axis, for every chain (the arms' (0,0,-1) and
            // the knees' (0,0,1) put every rig's natural bend on that side). No
            // per-frame side pick, so the bend can never jump to the other side.
            // GD07_ARM_LEGACY=1: the scored side pick below (it turned the elbows
            // inside out whenever the animation left the arm nearly straight).
            static const bool armLegacy = std::getenv("GD07_ARM_LEGACY") != nullptr;
            static const float bendSign = [] {
                const char* e = std::getenv("GD07_ARM_BENDSIGN");  // development aid: +1 / -1
                return e ? (std::atof(e) < 0 ? -1.0f : 1.0f) : kBendSign;
            }();
            if (!armLegacy && !sideLegacy) {
                turn = bendSign * d;
            } else if (!sideLegacy) {
                auto signedAngle = [&](const Vec& bc) {
                    const Vec ba = vsub(BA, Vec{axis.x * vdot(BA, axis), axis.y * vdot(BA, axis), axis.z * vdot(BA, axis)});
                    const Vec bp = vsub(bc, Vec{axis.x * vdot(bc, axis), axis.y * vdot(bc, axis), axis.z * vdot(bc, axis)});
                    const Vec cr{ba.y * bp.z - ba.z * bp.y, ba.z * bp.x - ba.x * bp.z, ba.x * bp.y - ba.y * bp.x};
                    return std::atan2(vdot(axis, cr), vdot(ba, bp));
                };
                auto after = [&](float a) {
                    return qrot(Quat{axis.x * std::sin(a * 0.5f), axis.y * std::sin(a * 0.5f), axis.z * std::sin(a * 0.5f), std::cos(a * 0.5f)}, BC);
                };
                float th = signedAngle(BC);
                // A (nearly) straight limb has no side of its own: the rig's
                // rest pose gives it (the right arm's strum animation is
                // straight, cosNow -1, and the side flipped each frame).
                if (std::fabs(th) > 3.0f || std::fabs(th) < 0.14f) {
                    if (bindWorld_.size() != rig_.size()) worldOf(rig_, rig_.bind, bindWorld_);
                    const Vec bA = posOf(bindWorld_[size_t(c.b0)]), bB = posOf(bindWorld_[size_t(c.b1)]), bC = posOf(bindWorld_[size_t(c.b2)]);
                    const Vec bAxis = vnorm(qrot(rotOf(bindWorld_[size_t(c.b1)]), c.hinge));
                    const Vec bBA = vsub(bA, bB), bBC = vsub(bC, bB);
                    const Vec pa = vsub(bBA, Vec{bAxis.x * vdot(bBA, bAxis), bAxis.y * vdot(bBA, bAxis), bAxis.z * vdot(bBA, bAxis)});
                    const Vec pc = vsub(bBC, Vec{bAxis.x * vdot(bBC, bAxis), bAxis.y * vdot(bBC, bAxis), bAxis.z * vdot(bBC, bAxis)});
                    const Vec cr{pa.y * pc.z - pa.z * pc.y, pa.z * pc.x - pa.x * pc.z, pa.x * pc.y - pa.y * pc.x};
                    th = std::atan2(vdot(bAxis, cr), vdot(pa, pc)) >= 0 ? 0.5f : -0.5f;  // only its sign is used
                }
                auto score = [&](float t) {
                    const float th2 = signedAngle(after(t));
                    const bool flip = (th > 0) != (th2 > 0);
                    return std::fabs(angleAfter(t) - want) + (flip ? 1.0f : 0.0f);
                };
                turn = score(d) <= score(-d) ? d : -d;
            }
            if (static const char* it = std::getenv("GD07_IKTRACE"); it && c.right && !c.leg && model_ && model_->member.profileName == it)
                SDL_Log("iktrace %.0f T %.3f %.3f %.3f A %.3f %.3f %.3f C %.3f %.3f %.3f lat %.3f lab %.3f lbc %.3f cosNow %.3f cosWant %.3f turn %.3f tgt %d",
                        ms, T.x, T.y, T.z, A.x, A.y, A.z, C.x, C.y, C.z, lat, lab, lbc, cosNow, cosWant, turn, tgt);
            const float g1 = c.gain1 * s, g2 = c.gain2 * s;
            const float ht = turn * g2;
            const Quat hq{axis.x * std::sin(ht * 0.5f), axis.y * std::sin(ht * 0.5f), axis.z * std::sin(ht * 0.5f), std::cos(ht * 0.5f)};
            const Quat w1 = qmul(hq, rotOf(world[size_t(c.b1)]));
            const Vec C1 = vadd(B, qrot(hq, BC));
            // 2. The first joint: the chain swung so that the end meets the target.
            const Quat full = between(vsub(C1, A), vsub(T, A));
            const Quat r0 = nlerp(Quat{}, full, g1);
            const Quat w0 = qmul(r0, rotOf(world[size_t(c.b0)]));
            const Quat w1b = qmul(r0, w1);
            // Back to local rotations (the end bone keeps its own: gain 0).
            const int p0 = rig_.parent[size_t(c.b0)];
            const Quat parentRot = p0 >= 0 ? rotOf(world[size_t(p0)]) : Quat{};
            pose[size_t(c.b0)].q = qmul(qconj(parentRot), w0);
            pose[size_t(c.b1)].q = qmul(qconj(w0), w1b);
            // 3. The end bone (palm, ankle) takes the target's model rotation,
            // by the chain's gain: the job turns the target's matrix rows
            // (r0, r2, -r1) into a quaternion, times (-0.7071, 0, 0, 0.7071)
            // (the two 90-degree turns cancel), and stores it as the end
            // bone's model rotation [C 0x823F6D1C..0x823F715C].
            {
                const Quat want = rotOf(world[size_t(tgt)]);
                const Quat endModel = qmul(w1b, pose[size_t(c.b2)].q);
                pose[size_t(c.b2)].q = qmul(qconj(w1b), nlerp(endModel, want, s));
            }
            changed = true;
        }
        if (changed) worldOf(rig_, pose, world);
        static const bool elbowLog = std::getenv("GD07_ELBOWLOG") != nullptr;
        if (elbowLog) {
            const float miss = ikMiss(ms, world);
            if (miss > 0.05f) ++elbowStats().handMiss;
            elbowStats().worstMiss = std::max(elbowStats().worstMiss, miss);
        }
        if (elbowLog)
            for (const Chain& c : chains_) {
                if (c.leg) continue;
                const float s = !guitarLike() ? 1.0f : c.right ? rightStrength_.at(ms) : leftStrength_.at(ms);
                ElbowStats& es = elbowStats();
                if (s <= 0) {
                    es.last.erase(&c);
                    continue;
                }
                const Vec B = posOf(world[size_t(c.b1)]);
                const Vec BA = vsub(posOf(world[size_t(c.b0)]), B), BC = vsub(posOf(world[size_t(c.b2)]), B);
                const Vec axis = vnorm(qrot(rotOf(world[size_t(c.b1)]), c.hinge));
                const float th = hingeSigned(BA, BC, axis);
                const float deg = std::acos(std::clamp(vdot(BA, BC) / std::max(1e-9f, vlen(BA) * vlen(BC)), -1.0f, 1.0f)) * 57.29578f;
                auto it = es.last.find(&c);
                if (it != es.last.end() && ms <= it->second.first) continue;  // the same frame again (reflections, shadows)
                ++es.frames;
                const bool inv = th * kBendSign < 0 && std::fabs(th) < 2.9f;
                if (inv && ++es.invByChain[&c] % 600 == 1)
                    SDL_Log("elbowlog: %s %s elbow inverted at %.0f ms (%.1f deg about the hinge)", model_->member.profileName.c_str(), c.right ? "right" : "left",
                            ms, double(th) * 57.29578);
                if (inv) ++es.inverted;
                if (deg < 14.07f - 0.5f || deg > 165.93f + 0.5f) ++es.outOfRange;
                if (it != es.last.end() && (it->second.second > 0) != (th > 0) && std::fabs(it->second.second) < 2.9f && std::fabs(th) < 2.9f) {
                    ++es.flips;
                    SDL_Log("elbowlog: %s %s elbow flipped at %.0f ms: %.1f -> %.1f deg", model_->member.profileName.c_str(), c.right ? "right" : "left", ms,
                            double(it->second.second) * 57.29578, double(th) * 57.29578);
                }
                es.last[&c] = {ms, th};
            }
    }
    static const bool noConstraints = std::getenv("GD07_NO_CONSTRAINTS") != nullptr;  // development aid: compare without them
    if (!constraints_.empty() && !noConstraints) {
        applyConstraints(pose);
        worldOf(rig_, pose, world);
    }
    skinOf(world, skin);
}

void Animator::skinOf(const std::vector<Mat34>& world, std::vector<Mat34>& skin) const {
    // Card 57: the file's inverse binds. Each bone's own scale (Card 55 item 7)
    // is folded into the stored vertices (band::Model::boneShapes), so every
    // path that skins world x invBind (the accessory ragdolls) shows the same.
    skin.resize(world.size());
    for (size_t b = 0; b < world.size(); ++b) skin[b] = mmul(world[b], rig_.invBind[b]);
}

void Animator::applyShapes(Pose& pose) const {
    if (shapes_.empty()) return;
    // Card 55 item 5: translation = clip + tweak, rotation = clip then tweak.
    for (const auto& [b, sh] : shapes_) {
        Xf& x = pose[size_t(b)];
        x.t = vadd(x.t, Vec{sh->trans[0], sh->trans[1], sh->trans[2]});
        x.q = qnorm(qmul(x.q, Quat{sh->rot[0], sh->rot[1], sh->rot[2], sh->rot[3]}));
    }
    // Item 7: local -> model, each offset scaled by the scale its parent passes.
    for (size_t b = 0; b < pose.size(); ++b) {
        const int p = rig_.parent[b];
        if (p < 0) continue;
        const Vec& s = shapePass_[size_t(p)];
        pose[b].t = {pose[b].t.x * s.x, pose[b].t.y * s.y, pose[b].t.z * s.z};
    }
}

// Card 57 objective checks (GD07_FACE_SYNC_LOG=1, needs band::Model::faceRefs):
// (1) the neutral pose (bind, no clip) skins the stored vertices onto the
// baked shape: max vertex delta; (2) each face bone keeps its place on the
// features it drives: the centroid of the vertices it drives most (weight
// >= 0.6) relative to the bone, baked vs before the shape (cm).
void Animator::faceSyncCheck() const {
    if (!model_ || model_->faceRefs.empty()) return;
    const std::string who = model_->member.profileName.empty() ? "?" : model_->member.profileName;
    Pose neutral = rig_.bind;
    applyRigTweaks(neutral);
    applyShapes(neutral);
    std::vector<Mat34> w0, w1, sk;
    worldOf(rig_, rig_.bind, w0);
    worldOf(rig_, neutral, w1);
    skinOf(w1, sk);
    double maxD = 0, sumD = 0;
    size_t nD = 0;
    int worstBone = -1;
    struct Acc {
        double c0[3] = {0, 0, 0}, c1[3] = {0, 0, 0};
        int n = 0;
    };
    std::vector<Acc> acc(rig_.size());
    for (const band::Model::FaceRef& r : model_->faceRefs) {
        if (r.part >= model_->parts.size() || r.mesh >= model_->parts[r.part].scene.meshes.size()) continue;
        const scene::Mesh& m = model_->parts[r.part].scene.meshes[r.mesh];
        for (size_t k = 0; k < m.positions.size() && k < r.target.size() && k < r.orig.size(); ++k) {
            const auto bi = k < m.blendIndices.size() ? m.blendIndices[k] : std::array<uint8_t, 4>{0, 0, 0, 0};
            const auto bw = k < m.blendWeights.size() ? m.blendWeights[k] : std::array<float, 4>{1, 0, 0, 0};
            const Vec p{m.positions[k][0], m.positions[k][1], m.positions[k][2]};
            Vec o{0, 0, 0};
            float ws = 0;
            int top = -1;
            float topW = 0;
            for (int j = 0; j < 3; ++j) {
                if (bw[size_t(j)] <= 0 || bi[size_t(j)] >= sk.size()) continue;
                o = vadd(o, vmul(xform(sk[bi[size_t(j)]], p), bw[size_t(j)]));
                ws += bw[size_t(j)];
                if (bw[size_t(j)] > topW) topW = bw[size_t(j)], top = bi[size_t(j)];
            }
            if (ws <= 0) continue;
            o = vmul(o, 1.0f / ws);
            const double d = vlen(vsub(o, Vec{r.target[k][0], r.target[k][1], r.target[k][2]}));
            sumD += d, ++nD;
            if (d > maxD) maxD = d, worstBone = top;
            if (top >= 0 && topW >= 0.6f) {
                Acc& a = acc[size_t(top)];
                for (int c = 0; c < 3; ++c) a.c0[c] += r.orig[k][size_t(c)], a.c1[c] += r.target[k][size_t(c)];
                ++a.n;
            }
        }
    }
    SDL_Log("facesync %s: check1 neutral skin vs baked: max %.3f mm (bone %s), mean %.4f mm over %zu verts", who.c_str(), maxD * 1000.0,
            worstBone >= 0 ? qbkey::names().get(model_->skeleton->bones[size_t(worstBone)].name).c_str() : "-", nD ? sumD / double(nD) * 1000.0 : 0.0, nD);
    double worst = 0;
    std::string worstName;
    for (size_t b = 0; b < rig_.size(); ++b) {
        const Acc& a = acc[b];
        if (a.n < 4) continue;
        const std::string name = qbkey::names().get(model_->skeleton->bones[b].name);
        static const char* kw[] = {"Eye", "Lip", "Jaw", "Brow", "Mouth", "Cheek", "Nose", "Tongue", "Teeth", "Ear", "Chin", "Head"};
        bool face = false;
        for (const char* k : kw) face = face || name.find(k) != std::string::npos;
        if (!face) continue;
        const Vec p0 = posOf(w0[b]), p1 = posOf(w1[b]);
        const Vec c0{float(a.c0[0] / a.n), float(a.c0[1] / a.n), float(a.c0[2] / a.n)}, c1{float(a.c1[0] / a.n), float(a.c1[1] / a.n), float(a.c1[2] / a.n)};
        const float moved = vlen(vsub(c1, c0)), boneMoved = vlen(vsub(p1, p0));
        // Where the bone carries its feature: the feature's bind place in the
        // bone's bind frame, through the bone's neutral frame and own scale.
        const Vec dl = vsub(c0, p0);
        const Mat34& R = w0[b];
        Vec l{R.m[0] * dl.x + R.m[4] * dl.y + R.m[8] * dl.z, R.m[1] * dl.x + R.m[5] * dl.y + R.m[9] * dl.z, R.m[2] * dl.x + R.m[6] * dl.y + R.m[10] * dl.z};
        if (b < shapeScale_.size()) l = {l.x * shapeScale_[b].x, l.y * shapeScale_[b].y, l.z * shapeScale_[b].z};
        const float off = vlen(vsub(xform(w1[b], l), c1));
        SDL_Log("facesync %s: check2 %s: %d verts, feature moved %.3f cm, bone moved %.3f cm, off-feature %.3f cm", who.c_str(), name.c_str(), a.n,
                double(moved) * 100.0, double(boneMoved) * 100.0, double(off) * 100.0);
        if (off > worst) worst = off, worstName = name;
    }
    SDL_Log("facesync %s: check2 worst off-feature %.3f cm (%s)", who.c_str(), worst * 100.0, worstName.c_str());
}

void Animator::applyRigTweaks(Pose& pose) const {
    for (const auto& [b, t] : rigTweaks_) {
        Mat34 g0i, g1;
        std::copy(t->g0inv, t->g0inv + 12, g0i.m);
        std::copy(t->g1, t->g1 + 12, g1.m);
        // The bone in its deform parent's frame, tweaked: the offset scaled
        // by what the parent passes plus the translation, the rotation turned.
        Mat34 L = mmul(g0i, matOf(pose[size_t(b)]));
        Mat34 T = L;
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 3; ++c) T.m[r * 4 + c] = L.m[r * 4] * t->rot[c] + L.m[r * 4 + 1] * t->rot[3 + c] + L.m[r * 4 + 2] * t->rot[6 + c];
            T.m[r * 4 + 3] = t->s[r] * L.m[r * 4 + 3] + t->trans[r];
        }
        const Mat34 X = mmul(g1, T);
        pose[size_t(b)].q = rotOf(X);
        pose[size_t(b)].t = posOf(X);
    }
}

// hero_ConstraintBones [C data: the types, bones, targets and amounts; I: the
// operations, Neversoft's twist / split helpers as the skeleton places them].
// The helpers have flag 7 and sit at their bind (identity under their bone for
// the twists, at the joint for the splits); the clips leave them there, so the
// skin around wrists, elbows, knees and hips pinched as the joints turned.
// A target's deviation from its bind (local): d = bind^-1 q.
// - twist (the bone a child of its target, a bicep / thigh): the bone undoes
//   `amount` of the target's twist about its own axis (x): the top of the
//   bicep (1.0) keeps the shoulder's, the middle (0.5) half of it.
// - twistchild (the wrist, a child of the forearm, the target the palm): the
//   bone takes `amount` of the palm's twist about x.
// - split / splitr (the knee and elbow helpers under the thigh / bicep, the
//   hips' under the pelvis): the bone turns by `amount` of the target's
//   rotation from its bind, in the bone's parent's space.
void Animator::applyConstraints(Pose& pose) const {
    auto twistX = [](Quat q) {  // the swing-twist decomposition's twist about x
        Quat t{q.x, 0, 0, q.w};
        const float n = std::sqrt(t.x * t.x + t.w * t.w);
        if (n < 1e-6f) return Quat{};
        return Quat{t.x / n, 0, 0, t.w / n};
    };
    auto inParentOf = [&](int bone, int target, bool bind) {  // target's rotation in bone's parent's space
        Quat r = bind ? rig_.bind[size_t(target)].q : pose[size_t(target)].q;
        const int stop = rig_.parent[size_t(bone)];
        for (int p = rig_.parent[size_t(target)]; p >= 0 && p != stop; p = rig_.parent[size_t(p)])
            r = qmul(bind ? rig_.bind[size_t(p)].q : pose[size_t(p)].q, r);
        return r;
    };
    for (const Constraint& c : constraints_) {
        const Quat bindB = rig_.bind[size_t(c.bone)].q;
        const Quat dev = qmul(qconj(rig_.bind[size_t(c.target)].q), pose[size_t(c.target)].q);
        switch (c.type) {
        case Constraint::Twist:
            pose[size_t(c.bone)].q = qmul(bindB, qpow(qconj(twistX(dev)), c.amount));
            break;
        case Constraint::TwistChild:
            pose[size_t(c.bone)].q = qmul(bindB, qpow(twistX(dev), c.amount));
            break;
        case Constraint::Split:
        case Constraint::SplitR: {
            const Quat delta = qmul(inParentOf(c.bone, c.target, false), qconj(inParentOf(c.bone, c.target, true)));
            pose[size_t(c.bone)].q = qmul(qpow(delta, c.amount), bindB);
            break;
        }
        }
    }
}

float Animator::ikMiss(double ms, const std::vector<Mat34>& world) const {
    float worst = -1;
    for (const Chain& c : chains_) {
        if (c.hand < 0 || size_t(c.b2) >= world.size()) continue;
        const float s = !guitarLike() ? 1.0f : c.right ? rightStrength_.at(ms) : leftStrength_.at(ms);
        if (s < 0.99f) continue;
        int tgt = c.target;
        if (model_->member.gh4) {
            bool slave = c.slaveBone >= 0 && c.target == c.slaveBone;
            for (const IkSwitch& sw : ikSwitch_)
                if (sw.t <= ms) slave = c.hand ? sw.slaveR : sw.slaveL;
            const int b = slave ? c.slaveBone : c.guitarBone;
            if (b >= 0) tgt = b;
        }
        worst = std::max(worst, vlen(vsub(posOf(world[size_t(c.b2)]), posOf(world[size_t(tgt)]))));
    }
    return worst;
}

// end_moment_anim: the moment_blend switch off and the body timer unpaused
// at once (blendduration 0); band_setikchain guitar for a guitar / bass /
// rhythm part, else slave; a game frame later band_movetostartnode [C scripts].
// Card 30: a drummer arm clip from `t` on his arm-clip node; a loop plays
// again when it ends, a one-shot hands over to a loop (Ev::DrumDone).
void Animator::drumPlay(uint32_t clipKey, double t, float blend, float speed, bool loop, int step, float phase) {
    const anim::Clip* c = clip(clipKey);
    if (!c) return;  // a missing clip: what plays keeps playing
    ++drumGen_;
    const float offset = phase * c->duration;
    // Card 257: the clip from rate 1, its markers' spans stretched to the
    // song's beats [spec]; no markers: rate 1. Legacy: the name-tempo rate.
    std::shared_ptr<const std::vector<std::pair<double, float>>> knots;
    if (!bandnotes::drumSyncLegacy()) {
        knots = tempoKnots(clipKey, *c, t, offset);
        speed = 1.0f;
    }
    drumBody_.play(c, t, blend, offset, speed, knots);
    drumCurClip_ = clipKey;
    drumLooping_ = loop;
    if (loop) drumLoopClip_ = clipKey, drumLoopSpeed_ = speed;
    ++stats_.bodyAnims;
    static const bool animLog = std::getenv("GD07_ANIMLOG") != nullptr;
    if ((animLog || sync_.on) && blend > 0)
        SDL_Log("anim: %.0f ms drummer %s %s x%.2f (%.2f s) phase %.3f n %d", t, qbkey::name(clipKey).c_str(), loop ? "loop" : "once", double(speed),
                double(c->duration), double(phase), drumClipCount(clipKey));
    const double len = knots ? knots->back().first - t : (double(c->duration) - double(offset)) * 1000.0 / double(speed);
    schedule(t + std::max(kFrameMs, len), Ev::DrumDone, step, 0, drumGen_);
}

int Animator::drumClipCount(uint32_t clipKey) const {
    if (!model_->tempoMarkers) return 0;
    const auto it = model_->tempoMarkers->find(clipKey);
    return it == model_->tempoMarkers->end() ? 0 : int(it->second.size());
}

std::shared_ptr<const std::vector<std::pair<double, float>>> Animator::tempoKnots(uint32_t clipKey, const anim::Clip& c, double t, float c0) const {
    if (!model_->tempoMarkers || fretbars_.size() < 2) return nullptr;
    const auto it = model_->tempoMarkers->find(clipKey);
    if (it == model_->tempoMarkers->end() || it->second.empty()) return nullptr;
    // The spans: 0 (when the first marker is later), the markers, the clip's end.
    std::vector<float> b;
    if (it->second.front() > 0) b.push_back(0);
    for (float m : it->second)
        if (m < c.duration && (b.empty() || m > b.back())) b.push_back(m);
    if (b.empty() || c.duration > b.back()) b.push_back(c.duration);
    if (b.size() < 2) return nullptr;
    const double lo = numOf(*g_, "drummer_tempo_min_time_factor", 0.5f), hi = numOf(*g_, "drummer_tempo_max_time_factor", 2.0f);
    auto k = std::make_shared<std::vector<std::pair<double, float>>>();
    double clipT = std::clamp(double(c0), 0.0, double(c.duration));
    k->push_back({t, float(clipT)});
    for (int guard = 0; clipT < double(c.duration) - 1e-6 && guard < 100000; ++guard) {
        size_t j = size_t(std::upper_bound(b.begin(), b.end(), float(clipT)) - b.begin());
        j = std::clamp<size_t>(j, 1, b.size() - 1) - 1;
        const double gap = double(b[j + 1] - b[j]);
        // The beat: this fretbar to the next (current_song_beat_time) [spec].
        size_t f = size_t(std::upper_bound(fretbars_.begin(), fretbars_.end(), int32_t(std::floor(t))) - fretbars_.begin());
        double nextFb = 1e18, beat;
        if (f == 0) beat = double(fretbars_[1] - fretbars_[0]), nextFb = double(fretbars_[0]);
        else if (f >= fretbars_.size()) beat = double(fretbars_.back() - fretbars_[fretbars_.size() - 2]);
        else beat = double(fretbars_[f] - fretbars_[f - 1]), nextFb = double(fretbars_[f]);
        if (nextFb <= t) nextFb = 1e18;
        const double rate = beat > 0 ? std::clamp(gap * 1000.0 / beat, lo, hi) : 1.0;  // clip s per song s
        const double toMarker = (double(b[j + 1]) - clipT) / rate * 1000.0;
        if (nextFb - t < toMarker) {
            clipT += rate * (nextFb - t) / 1000.0, t = nextFb;
        } else {
            t += toMarker, clipT = double(b[j + 1]);
        }
        k->push_back({t, float(clipT)});
    }
    return k;
}

void Animator::endMoment(double t) {
    bodyBlend_ = 0.0f;
    ragdollResets_.push_back(t);
    moveToNode(t + kFrameMs, std::string());
    const bool guitarChain = guitarLike();
    setIkTargets(t, guitarChain ? 0 : 1, guitarChain ? 0 : 1);
    // Card 30: the clip's arms.<member> strum / fret / chord "off" ends with
    // the clip: the hand modulators back on (their tree default, strength 1),
    // over the same enable_*_blend_time as an "on". Before, a clip with the
    // hands off (About a Girl's GSB_NoTempo_Begin_BOTR) froze the guitarist's
    // and bassist's hands for the rest of the song [I: end_moment_anim's
    // reset is not in the spec]. GD07_NOTE_ANIMS_LEGACY=1: as before.
    static const bool noteLegacy = std::getenv("GD07_NOTE_ANIMS_LEGACY") != nullptr;
    if (guitarChain && model_->member.gh4 && !noteLegacy) {
        if (strumMod_.at(t) < 1) strumMod_.set(1, t, numOf(*g_, "enable_strum_blend_time", 0.2f));
        if (fretMod_.at(t) < 1) fretMod_.set(1, t, numOf(*g_, "enable_fret_blend_time", 0.0f));
        if (chordMod_.at(t) < 1) chordMod_.set(1, t, 0.0f);
    }
}

void Animator::setIkTargets(double t, int left, int right) {
    IkSwitch sw;
    if (!ikSwitch_.empty()) sw = ikSwitch_.back();
    else
        for (const Chain& c : chains_)
            if (c.hand >= 0) (c.hand ? sw.slaveR : sw.slaveL) = c.slaveBone >= 0 && c.target == c.slaveBone;
    sw.t = t;
    if (left >= 0) sw.slaveL = left == 1;
    if (right >= 0) sw.slaveR = right == 1;
    ikSwitch_.push_back(sw);
}

void Animator::moveToNode(double t, const std::string& node) {
    // GD07_BAND_STARTNODES_LEGACY=1: every member on its own start node throughout (before GD10-065).
    static const bool legacy = std::getenv("GD07_BAND_STARTNODES_LEGACY") != nullptr;
    if (legacy || model_->member.gh4 == false) return;
    while (!nodeHist_.empty() && nodeHist_.back().first >= t) nodeHist_.pop_back();
    if (nodeHist_.empty() ? node.empty() : nodeHist_.back().second == node) return;
    nodeHist_.emplace_back(t, node);
}

void Animator::endSongEvents(double t) {
    if (fixedAt_ >= fixed_.size()) return;
    fixed_.erase(std::remove_if(fixed_.begin() + std::ptrdiff_t(fixedAt_), fixed_.end(), [t](const Event& e) { return e.t >= t; }),
                 fixed_.end());
}

}  // namespace bandanim
