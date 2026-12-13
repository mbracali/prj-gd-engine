// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/band_anim.h"
#include <SDL3/SDL_log.h>
#include <cstdlib>

#include <algorithm>
#include <set>
#include <cctype>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <string_view>

#include "data/qbkey.h"
#include "script/globals.h"

namespace bandanim {
namespace {

constexpr uint32_t K(const char* s) { return qbkey::key(s); }
constexpr double kFrameMs = 1000.0 / 60.0;  // a game frame [I: 60 Hz]

uint32_t keyOf(const qb::Value* v) {
    return v && (v->type == qb::Type::Key || v->type == qb::Type::KeyPtr) ? v->key : 0;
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
// every compressed track, e.g. bone_neck 0.0 vs bind 0.311]. The multi-key
// float clips (flags 0x10000000 with 0x4000: the venue cameras, Max's KC's
// Jack, Nipmuc's van) are offsets too [C data: GH3_Ven_MaxsKC_Jack_Intro's
// first key + the bind = GH3_Ven_MaxsKC_Jack_default's pose to 1e-3 on every
// bone; read as absolute, the Jack sank into the floor and the van's bones
// collapsed onto one point; the camera rig's bind translations are 0]. Difference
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
            const bool absolute = c.singlePose && !(c.flags & 0x4000u);
            pose[b].t = absolute ? Vec{v[0], v[1], v[2]} : Vec{rig.bind[b].t.x + v[0], rig.bind[b].t.y + v[1], rig.bind[b].t.z + v[2]};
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
    if (p.cycle && p.clip && p.clip->duration > 0) {
        const double d = double(p.clip->duration), x = std::fmod(std::max(0.0, (t - p.start) / 1000.0), d);
        return float(x);
    }
    return float(std::clamp((t - p.start) / 1000.0, 0.0, double(p.clip ? p.clip->duration : 0.0f)));
}

// A degenerateblend node over `pose`: each clip's pose (over the bind pose for
// the body, over what lies below for a partial node) cross-faded in from the
// previous one [I: linear weights].
void evalNode(const Rig& rig, const Node& n, double t, Pose& pose, bool fromBind, std::vector<anim::BonePose>& tmp) {
    if (n.plays.empty()) return;
    const Pose below = fromBind ? rig.bind : pose;
    Pose cur = below, target;
    bool first = true;
    for (const Play& p : n.plays) {
        if (!p.clip) continue;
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
    for (const Play& p : n.plays) {
        if (!p.clip) continue;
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

void Node::play(const anim::Clip* c, double t, float blend, bool cycle) {
    plays.push_back({c, t, blend, cycle});
    // Drop what a fully blended-in clip hides.
    for (size_t i = plays.size() - 1; i > 0; --i)
        if (plays[i].start + double(plays[i].blend) * 1000.0 <= t) {
            plays.erase(plays.begin(), plays.begin() + long(i));
            break;
        }
    if (plays.size() > 8) plays.erase(plays.begin(), plays.end() - 8);
}

float Ramp::at(double t) const {
    if (length <= 0 || t >= start + length) return to;
    if (t <= start) return from;
    return from + (to - from) * float((t - start) / length);
}

void Ramp::set(float target, double t, double seconds) {
    from = at(t);
    to = target;
    start = t;
    length = seconds * 1000.0;
}

// The drummer's arm_anims: the profile's (JoeyK: drummer_anims_JoeyK), else Drummer_anims (create_drummer) [C script].
const qb::Struct* Animator::drummerArmAnims() const {
    const qb::Value* a = model_->member.profile ? model_->member.profile->find(K("arm_anims")) : nullptr;
    if (a && (a->type == qb::Type::Key || a->type == qb::Type::KeyPtr)) return structOf(g_->find(a->key));
    return structOf(g_->find(K("drummer_anims")));
}

// play_simple_anim on the drummer (gameplay-notes-r2.md S1): arm_branch to 0
// (over 2.0 s at blend 0, else over the blend time; the [0, 1] start-blend's
// direction is UNKNOWN, taken as arms off), the hand IK chains to 0 over the
// blend time, the clip full-body in `body` over the blend time; 0.25 s
// before its end arms and IK back to 1 over 0.25 s; at its end Stance_A and
// the idle loop.
void Animator::setGemOffset(double ms) {
    const double delta = ms - gemOffsetMs_;
    if (delta == 0) return;
    gemOffsetMs_ = ms;
    // fire at note - (lead + gem_offset): a larger offset fires earlier.
    for (size_t i = fixedAt_; i < fixed_.size(); ++i)
        if (fixed_[i].lead) fixed_[i].t -= delta;
    std::stable_sort(fixed_.begin() + std::ptrdiff_t(fixedAt_), fixed_.end(), [](const Event& a, const Event& b) { return a.t < b.t; });
    uint64_t seq = fixedAt_ < fixed_.size() ? fixed_[fixedAt_].seq : 0;
    for (size_t i = fixedAt_; i < fixed_.size(); ++i) fixed_[i].seq = seq++;
}

// play_drummer_<arm>_arm_anim: last_<arm>_arm_note, the clip on the arm's
// partial, at its end + drummer_arm_blend_out_delay the sticks down (ArmDone).
// The arm channel is empty until its first clip, which shows at full weight
// at once (no blend); every later clip blends (stage.md R4-1) [L][I].
void Animator::playDrumArm(int arm, int note, const anim::Clip* c, float blend, double t) {
    if (!c) return;
    lastArmNote_[arm] = note;
    drumArm_[arm].play(c, t, drumArm_[arm].empty() ? 0.0f : blend);
    ++stats_.drumHits;
    schedule(t + double(c->duration) * 1000.0 + double(armBlendOutDelay_) * 1000.0, Ev::ArmDone, arm, 0, ++armGen_[arm]);
}

void Animator::playTap(const anim::Clip* c, float blend, double t) {
    armBranch_.set(0, t, blend > 0 ? blend : 2.0);
    handIk_.set(0, t, blend);
    specialOnce_ = true;
    scriptedClip_ = 0, nextAnim_ = 0;
    ++bodyGen_;
    body_.play(c, t, blend);
    ++stats_.bodyAnims;
    const double end = t + std::max(kFrameMs, double(c->duration) * 1000.0);
    schedule(std::max(t, end - 250.0), Ev::ArmsBack, 0, 0, bodyGen_);
    schedule(end, Ev::BodyDone, 0, 0, bodyGen_);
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

const qb::Value* Animator::animSet() const {
    const qb::Value* v = model_->member.profile ? model_->member.profile->find(K("anim_set")) : nullptr;
    const uint32_t k = keyOf(v);
    return k ? g_->find(k) : nullptr;
}

bool Animator::init(const Setup& s, std::string& error) {
    model_ = s.model;
    g_ = s.g;
    perf_ = s.perf;
    if (!model_ || !model_->skeleton || !g_ || !s.chart) {
        error = "band animator: incomplete setup";
        return false;
    }
    role_ = model_->member.role;
    rig_.init(*model_->skeleton);
    rng_ = 0x6A09E667F3BCC908ull ^ (uint64_t(s.seed) << 17) ^ s.seed;
    lastAnimName_ = s.lastAnimName;
    if (lastAnimName_) lastAnim_ = *lastAnimName_;
    fretbars_ = s.chart->fretbars;
    const Globals& g = *g_;
    slowTempo_ = numOf(g, "slow_tempo", 75), medTempo_ = numOf(g, "med_tempo", 115), fastTempo_ = numOf(g, "fast_tempo", 145);
    shortStrum_ = qbInt(g, K("short_strum_max_gem_length"), 150), medStrum_ = qbInt(g, K("med_strum_max_gem_length"), 600);
    fingerPress_ = numOf(g, "finger_press_blend_time", 0.07f), fingerRelease_ = numOf(g, "finger_release_blend_time", 0.2f);
    fretBlend_ = numOf(g, "fret_blend_time", 0.1f), drumBlend_ = numOf(g, "drum_blend_time", 0.1f);
    armBlendOutDelay_ = numOf(g, "drummer_arm_blend_out_delay", 0.0025f), twistRate_ = numOf(g, "drummer_twist_rate", 0.04f);
    drumBlendStickdown_ = numOf(g, "drum_blend_time_from_stickdown", 0.2f), drumBlendTransition_ = numOf(g, "drum_blend_time_from_transition", 0.12f);
    drumBlendSameNote_ = numOf(g, "drum_blend_time_same_note", 0.075f), drumBlendKick_ = numOf(g, "drum_blend_time_kick", 0.2f);
    drumBlendOut_ = numOf(g, "drum_blend_out_time", 0.3f), cymbalBlend_ = numOf(g, "cymbal_blend_time", 0.2f);
    clearArmDelay_ = numOf(g, "drummer_clear_arm_twist_value_delay", 0.005f);
    medHitMs_ = qbInt(g, K("drum_med_hit_time"), 367), hardHitMs_ = qbInt(g, K("drum_hard_hit_time"), 567);
    if (const qb::Value* v = g.find(K("use_delayed_drum_hits")))
        delayedHits_ = v->type == qb::Type::Key || v->type == qb::Type::KeyPtr ? v->key == K("true") : qbInt(g, K("use_delayed_drum_hits"), 1) != 0;
    softDelay_ = numOf(g, "drum_soft_delay", 0.4f), medDelay_ = numOf(g, "drum_med_delay", 0.2f), hardDelay_ = numOf(g, "drum_hard_delay", 0.0f);
    const double kickLead = qbInt(g, K("kickanim_lead_time"), 200);
    const double strumLead = qbInt(g, K("strum_anim_lead_time"), 250), drumLead = qbInt(g, K("drum_anim_lead_time"), 567);
    // Drum_cymbal_iterator's lead: cymbal_anim_lead_time (100 ms) (stage.md 3.3).
    const double cymbalLead = qbInt(g, K("cymbal_anim_lead_time"), 100);

    const qb::Struct* prof = model_->member.profile;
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
        if (const qb::Value* ik = ikKey ? g.find(ikKey) : nullptr; ik && ik->type == qb::Type::Array && ik->arr)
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
                if (const qb::Value* h = st->find(K("hingeaxis")); h && h->type == qb::Type::Vector) c.hinge = {h->f[0], h->f[1], h->f[2]};
                if (const qb::Value* v = st->find(K("cosmaxhingeangle"))) c.cosMax = float(v->number());
                if (const qb::Value* v = st->find(K("cosminhingeangle"))) c.cosMin = float(v->number());
                if (const qb::Value* v = st->find(K("strength"))) c.gain1 = c.gain2 = float(v->number());
                if (c.b0 >= 0 && c.b1 >= 0 && c.b2 >= 0 && c.target >= 0) {
                    // The rig's own bend about the hinge gives the side a straight limb
                    // bends to; a rig modelled straight takes the side every bent rig
                    // on the disc has (negative about Hero_Ik_params' hinge axes).
                    std::vector<Mat34> bw;
                    worldOf(rig_, rig_.bind, bw);
                    const Vec A = posOf(bw[size_t(c.b0)]), B = posOf(bw[size_t(c.b1)]), C = posOf(bw[size_t(c.b2)]);
                    const Vec axis = vnorm(qrot(rotOf(bw[size_t(c.b1)]), c.hinge));
                    const Vec u = vnorm(vsub(B, A));
                    const float bend = std::atan2(vdot(vcross(u, vsub(C, B)), axis), vdot(u, vsub(C, B)));
                    c.side = bend > 1e-3f ? 1.0f : -1.0f;
                    static const bool ikLog = std::getenv("GD06_IKLOG") != nullptr;  // development aid
                    if (ikLog) SDL_Log("ik: chain target %s bind bend %.3f side %.0f", qbkey::name(tgt).c_str(), double(bend), double(c.side));
                    chains_.push_back(c);
                }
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
    gemOffsetMs_ = 0;
    auto add = [&](double t, Ev k, int a, int b, const qb::Struct* p = nullptr) {
        if (t < s.startMs) return;
        Event e;
        e.t = t, e.kind = k, e.a = a, e.b = b, e.params = p;
        // event_iterator's performance entries too: time_offset = gem_offset + 0
        // (stage.md R3-1), an entry at T handled at T - gem_offset (360: T + 66).
        e.lead = k == Ev::Strum || k == Ev::Chord || k == Ev::Fret || k == Ev::CountOff || k == Ev::DrumArm || k == Ev::Cymbal || k == Ev::Perf ||
                 k == Ev::HiHat || k == Ev::Kick;
        fixed_.push_back(e);
    };
    if (guitarLike()) {
        const bool guitar = role_ == band::Role::Guitarist || s.guitarPart;
        const std::vector<ChartNote>& notes = s.partNotes ? *s.partNotes : s.chart->notes(guitar ? Part::Guitar : Part::Rhythm, 3);
        for (const ChartNote& n : notes) {
            if (n.length > 0) add(n.time - strumLead, Ev::Strum, n.length, 0);
            add(n.time - strumLead, Ev::Chord, n.frets & 0x1F, n.length);
        }
        // Fret positions: 118-127 guitar, 101-110 bass, 84-93 rhythm (stage.md 3.3).
        const int fretLo = s.fretLo ? s.fretLo : guitar ? 118 : 101;
        for (const ChartEvent& e : s.chart->anim)
            if (e.note >= fretLo && e.note <= fretLo + 9) add(e.time - strumLead, Ev::Fret, e.note, 0);
    }
    if (role_ == band::Role::Drummer) {
        // Drum_countoff_iterator (gameplay-notes-r2.md S1): drums note 70,
        // lead stick_tap_lead_time (640); none when the song's countoff is
        // hihat01 / hihat02 (case-insensitive, stage.md R3-2), none with two players (Band_PlaySimpleAnim
        // returns); each note 70 followed by another plays a tap, the one
        // after which comes another note is the last (the iterator returns).
        const qb::Value* np = g.find(K("current_num_players"));
        bool hihat = false;
        if (const qb::Value* props = g.find(K("gh3_songlist_props")); props && props->st)
            if (const qb::Value* ss = g.field(*props->st, qbkey::key(s.chart->song)); ss && ss->st)
                if (const qb::Value* co = ss->st->find(K("countoff")); co && co->type == qb::Type::String)
                {
                    std::string c = co->str;
                    for (char& ch : c) ch = char(std::tolower(static_cast<unsigned char>(ch)));
                    hihat = c == "hihat01" || c == "hihat02";
                }
        if (std::getenv("GD06_TAPLOG"))
            SDL_Log("taps: drummer for %s: %s players, countoff %s, %zu drums notes", s.chart->song.c_str(), np ? std::to_string(int(np->number())).c_str() : "?",
                    hihat ? "hihat" : "not hihat", s.chart->drums.size());
        if (!(np && np->number() == 2) && !hihat) {
            const double tapLead = qbInt(g, K("stick_tap_lead_time"), 640);
            const std::vector<ChartEvent>& d = s.chart->drums;
            bool first = true;
            for (size_t i = 0; i < d.size(); ++i) {
                if (d[i].note != 70 || d[i].time - tapLead < s.startMs) continue;
                add(d[i].time - tapLead, Ev::CountOff, first ? 1 : 0, 0);
                if (std::getenv("GD06_TAPLOG")) SDL_Log("taps: count-off note 70 at %d ms, due %.0f ms (lead %.0f)", d[i].time, d[i].time - tapLead, tapLead);
                first = false;
                if (i + 1 >= d.size() || d[i + 1].note != 70) break;  // last_countoff: the iterator returns
            }
        }
        // Drum_iterator, drums note 70 (stage.md R3-2): with a hi-hat count-off,
        // countoff_hihat_r on the right arm, at the drum lead (note - 501 ms on 360).
        if (hihat)
            for (const ChartEvent& e : s.chart->drums)
                if (e.note == 70) add(e.time - drumLead, Ev::HiHat, e.note, 0);
        // Drum_iterator: notes 37-45 the left arm, 49-57 the right; each
        // carries the gap to the arm's next note (its hit strength, stage.md
        // R4-1): the next entry of the arm among the next 20 entries of the
        // whole drums array (kicks, cymbals and 70 count), equal times count;
        // none (-1) when there is none there or it is over 2000 ms away.
        // 48 the right foot's kick clip, kickanim_lead_time before the note
        // (36 has no foot clip; both kicks' drumkick events are the light
        // pulses', render/particles.cpp).
        const std::vector<ChartEvent>& dn = s.chart->drums;
        auto armOf = [](int n) { return n >= 37 && n <= 45 ? 0 : n >= 49 && n <= 57 ? 1 : -1; };
        for (size_t i = 0; i < dn.size(); ++i) {
            const ChartEvent& e = dn[i];
            const int arm = armOf(e.note);
            if (arm >= 0) {
                int gap = -1;
                for (size_t j = i + 1; j < dn.size() && j <= i + 20; ++j)
                    if (armOf(dn[j].note) == arm) {
                        if (dn[j].time - e.time <= 2000) gap = dn[j].time - e.time;
                        break;
                    }
                add(e.time - drumLead, Ev::DrumArm, e.note, gap);
                add(e.time - cymbalLead, Ev::Cymbal, e.note, 0);
            } else if (e.note == 48) {
                add(e.time - kickLead, Ev::Kick, e.note, 0);
            }
        }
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
    if (guitarLike()) {
        const uint32_t strumSet = extendKey(role_ == band::Role::Bassist ? K("normal") : strumStyle_, "_Strums");
        if (const qb::Struct* ss = structOf(g.find(strumSet))) rightArm_.play(clip(keyOf(ss->find(K("no_strum_anim")))), t0, 0.2f);
        if (fretAnims_) leftArm_.play(clip(keyOf(fretAnims_->find(K(role_ == band::Role::Bassist ? "track_106" : "track_123")))), t0, fretBlend_);
        if (fingerAnims_) leftHand_.play(clip(keyOf(fingerAnims_->find(K("track_none")))), t0, 0.2f);
    }
    if (role_ == band::Role::Drummer) {
        // drummer_autotwist: the anim set's BodyTwist on the twist branch.
        if (const qb::Value* set = animSet(); set && set->st) twistClip_ = clip(keyOf(set->st->find(K("BodyTwist"))));
        schedule(t0 + kFrameMs, Ev::Twist);
    }
    // create_guitarist (the menus' members): a front-end stance starts with
    // both arms off at once (hero_toggle_arms num_arms = 0 blend_time = 0) [C script].
    if (s.stance && guitarLike() && (stance_ == K("stance_frontend") || stance_ == K("stance_frontend_guitar"))) {
        disableArms_ = armsDisabled_ = 2;
        leftStrength_.set(0, t0, 0), rightStrength_.set(0, t0, 0);
    }
    bodyIteration(t0);
    facial(t0);
    return true;
}

// <node>.<skill>.<speed> with the performance and tempo rules of the clip choice.
const qb::Value* Animator::skillSpeed(const qb::Struct* node, double t) {
    if (!node) return nullptr;
    const venue::Performance p = perf_ ? perf_->at(t) : venue::Performance::Medium;
    const qb::Struct* bySkill = structOf(node->find(p == venue::Performance::Poor ? K("bad") : p == venue::Performance::Good ? K("good")
                                                                                                                              : K("normal")));
    if (!bySkill) return nullptr;
    // The beat at t [I: current_song_beat_time is the fretbar spacing].
    double beat = 500;
    if (fretbars_.size() >= 2) {
        size_t i = size_t(std::upper_bound(fretbars_.begin(), fretbars_.end(), int32_t(t)) - fretbars_.begin());
        i = std::clamp<size_t>(i, 1, fretbars_.size() - 1);
        beat = std::max(1, fretbars_[i] - fretbars_[i - 1]);
    }
    const double bpm = 60000.0 / beat;
    const uint32_t speed = bpm < (slowTempo_ + medTempo_) * 0.5 ? K("slow") : bpm < (medTempo_ + fastTempo_) * 0.5 ? K("med") : K("fast");
    return bySkill->find(speed);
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
    const qb::Value* arr = skillSpeed(anims, t);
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
    // GD06_BAND_PICK=<n> (development aid, #215): always the n-th entry.
    if (const char* f = std::getenv("GD06_BAND_PICK")) pick = std::min(v.size() - 1, size_t(std::atoi(f)));
    key = keyOf(&v[pick]);
    lastAnim_ = key;
    if (lastAnimName_) *lastAnimName_ = key;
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
    // GD06_ANIMLOG=1: each body clip a member starts (development aid).
    static const bool animLog = std::getenv("GD06_ANIMLOG") != nullptr;
    if (animLog)
        SDL_Log("anim: %.0f ms role %d stance %s anim %s -> %s (%.2f s)", t, int(role_), qbkey::name(stance_).c_str(), qbkey::name(currentAnim_).c_str(),
                c ? qbkey::name(key).c_str() : "(none)", c ? double(c->duration) : 0.0);
    ++bodyGen_;
    if (c) {
        body_.play(c, t, bodyBlend_);
        bodyBlend_ = 0.2f;
        bodyKey_ = key;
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
        uint32_t trKey = 0;
        if (const qb::Struct* st = structOf(animSet()))
            if (const qb::Struct* old = structOf(g_->field(*st, stance_)))
                if (const qb::Struct* trs = structOf(old->find(K("transitions")))) {
                    const qb::Value* v = trs->find(nextStance_);
                    if (v && structOf(v)) v = skillSpeed(structOf(v), t);  // a tree: <performance>.<tempo>, one clip per leaf (C10-03)
                    if (v && v->type == qb::Type::Array && v->arr && !v->arr->values.empty()) v = &v->arr->values[0];
                    trKey = keyOf(v);
                    tr = clip(trKey);
                }
        if (tr) {
            body_.play(tr, t, 0.2f);
            bodyKey_ = trKey;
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
    markRagdollReset(t);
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
    markRagdollReset(t);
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
    body_.play(c, t, 0.2f);
    bodyKey_ = clipKey;
    scheduleClipEvents(clipKey, t);
    scriptedClip_ = clipKey, scriptedCycle_ = cycle;
    ++stats_.bodyAnims;  // a body clip too (the stats count every clip the body plays)
    schedule(t + std::max(kFrameMs, double(c->duration) * 1000.0), Ev::BodyDone, 0, 0, bodyGen_);
}

bool Animator::playSimple(uint32_t clipKey, bool cycle, float blend, double t) {
    const anim::Clip* c = clip(clipKey);
    if (!c) return false;
    markRagdollReset(t);
    if (cycle) {
        // hero_play_anim ... Cycle, then Obj_SwitchScript nullscript: it loops.
        playClip(clipKey, 0, true, t);
        simpleGen_ = bodyGen_;
        return true;
    }
    queuedStance_ = 0;
    if (role_ == band::Role::Drummer) {
        playTap(c, blend, t);  // the drummer's play_simple_anim (arm branch, IK, then Stance_A)
        bodyKey_ = clipKey;
        simpleGen_ = bodyGen_;
        return true;
    }
    scriptedClip_ = 0, nextAnim_ = 0;
    specialOnce_ = true;  // at its end: handle_change_stance Stance_A no_wait, then the idle
    nextStance_ = stance_;
    if (guitarLike()) disableArms_ = nextDisableArms_ = 2, setArms(2, t, blend);  // hero_disable_arms blend_time = blendduration
    ++bodyGen_;
    body_.play(c, t, std::max(0.0f, blend));
    bodyKey_ = clipKey;
    scheduleClipEvents(clipKey, t);
    ++stats_.bodyAnims;
    simpleGen_ = bodyGen_;
    schedule(t + std::max(kFrameMs, double(c->duration) * 1000.0), Ev::BodyDone, 0, 0, bodyGen_);
    return true;
}

// handle_change_stance [C script]. Without no_wait only next_stance is
// stored: the idle loop takes it when the playing clip ends (stage.md R3-1).
// OPEN (L-R3-1): which A idles the original plays before the Complete Control
// time-0 Stance_B, and the same-frame order of the performance event (T + 66)
// and the loop's end-of-clip check; ours picks its own idles and handles the
// earlier time first.
void Animator::changeStanceEvent(uint32_t stance, bool noWait, double t) {
    // play_simple_anim cleared the hand events: the change_stance event has no handler [C script].
    if (simpleGen_ == bodyGen_ && specialOnce_) return;
    markRagdollReset(t);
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

// facial_anim_loop: anim_set.facial_anims.idle at random, one after another [C script].
void Animator::facial(double t) {
    ++faceGen_;
    const qb::Struct* set = structOf(animSet());
    const qb::Struct* fa = set ? structOf(set->find(K("facial_anims"))) : nullptr;
    const qb::Value* idle = fa ? fa->find(K("idle")) : nullptr;
    if (!idle || idle->type != qb::Type::Array || !idle->arr || idle->arr->values.empty()) return;
    const auto& v = idle->arr->values;
    const anim::Clip* c = clip(keyOf(&v[random(uint32_t(v.size()))]));
    face_.play(c, t, 0);
    ++stats_.facials;
    // hero_wait_until_anim_finished, then Wait 1 gameframe [C script].
    schedule(t + (c ? double(c->duration) * 1000.0 : 0.0) + kFrameMs, Ev::FaceDone, 0, 0, faceGen_);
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
        if (!p) break;
        if (scr == K("band_changestance")) {
            uint32_t st = keyOf(p->find(K("stance")));
            changeStanceEvent(st ? st : K("stance_a"), hasFlag(*p, K("no_wait")), t);
        } else if (scr == K("band_playanim")) {
            playAnimEvent(*p, t);
        } else if (scr == K("band_playsimpleanim")) {
            // play_simple_anim (guitar_character.qb): hero_play_anim plays the
            // named clip directly (not a tempo-anim category), once, or looping
            // with Cycle; the random loop is killed until it ends. For the
            // Aerosmith singer these are the per-song performance mocap clips
            // (GH3_Singer_<artist>_<song>_N) from gh3_songlist_props.<song>.
            // singer_anim_pak -- GH3's band loader never read that pak and the
            // engine ignored this script, so the singer fell back to idles.
            // GD06_SINGER_ANIM_LEGACY keeps the old (ignored) behaviour.
            if (!std::getenv("GD06_SINGER_ANIM_LEGACY"))
                playClip(keyOf(p->find(K("anim"))), 0, hasFlag(*p, K("cycle")), t);
        } else if (scr == K("band_forcetostance")) {
            // Band_ForceToStance: handle_change_stance stance no_wait [C script].
            const uint32_t st = keyOf(p->find(K("stance")));
            changeStanceEvent(st ? st : K("stance_a"), true, t);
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
            // play_special_facial_anim: the anim, then the loop again [C script].
            const anim::Clip* c = clip(keyOf(p->find(K("anim"))));
            ++faceGen_;
            face_.play(c, t, 0);
            ++stats_.facials;
            schedule(t + (c ? double(c->duration) * 1000.0 : 0.0), Ev::FaceDone, 1, 0, faceGen_);
        }
        // Band_WalkToNode: not reproduced (docs/band.md "Gaps").
        break;
    }
    case Ev::BodyDone:
        if (e.gen == bodyGen_) bodyFinished(t);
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
        // Drum_iterator, an arm note (stage.md R4-1): the strength from the
        // gap to the arm's next note (e.b, -1 none): over drum_hard_hit_time
        // hard, over drum_med_hit_time med, else soft (strict); none: the
        // left arm hard, the right med. The clip
        // arm_anims.track_<note>.<strength>.track_<last arm note> (from the
        // sticks down, the same note or 70: the note's own loop). Blend and
        // delay by what the arm played: the sticks down 0.2 s / same note
        // 0.075 s, the delay by strength with use_delayed_drum_hits (soft
        // drum_soft_delay, med drum_med_delay, hard drum_hard_delay); any
        // other note (70 too) 0.12 s and always drum_soft_delay. So the
        // stick lands on the note in every clip.
        if (specialOnce_) break;
        const int arm = e.a <= 45 ? 0 : 1;
        const qb::Struct* da = drummerArmAnims();
        if (!da) break;
        char name[16];
        std::snprintf(name, sizeof name, "track_%d", e.a);
        const qb::Struct* byStrength = structOf(da->find(K(name)));
        if (!byStrength) break;
        const int strength = e.b < 0 ? (arm == 0 ? 2 : 1) : e.b > hardHitMs_ ? 2 : e.b > medHitMs_ ? 1 : 0;
        const qb::Struct* from = structOf(byStrength->find(K(strength == 0 ? "soft" : strength == 1 ? "med" : "hard")));
        if (!from) break;
        const int last = lastArmNote_[arm];
        std::snprintf(name, sizeof name, "track_%d", last == 0 || last == 70 ? e.a : last);
        uint32_t key = keyOf(from->find(K(name)));
        if (!key) {  // [I] a move the tree lacks: the note's own loop
            std::snprintf(name, sizeof name, "track_%d", e.a);
            key = keyOf(from->find(K(name)));
        }
        if (!key || !clip(key)) break;
        const bool own = last == 0 || last == e.a;
        const float blend = last == 0 ? drumBlendStickdown_ : last == e.a ? drumBlendSameNote_ : drumBlendTransition_;
        const float delay = !own ? softDelay_ : !delayedHits_ ? 0.0f : strength == 0 ? softDelay_ : strength == 1 ? medDelay_ : hardDelay_;
        // The arm's running play_drummer_<arm>_arm_anim stops here, not when the
        // delayed hit starts: no sticks down in between, the arm holds the
        // finished clip's last frame (the lab's hands hold still until the
        // delayed hit, Complete Control 34.4-34.8 s).
        ++armGen_[arm];
        if (delay > 0) {
            Event d;
            // delay_play_drummer_<arm>_arm_anim: delayed hits due on the
            // same frame start newest first, so the oldest one's clip is
            // the one that stays (the lab: Nobody's Fault 32.4 s, a 53 and
            // a 56 on one time play the 53, at 40.3 s a 56 and a 53 the 56)
            // [L; I: the script queue's order].
            d.t = t + double(delay) * 1000.0, d.seq = (uint64_t(1) << 62) - ++seq_, d.kind = Ev::ArmPlay, d.a = arm, d.b = e.a, d.key = key, d.f = blend;
            queue_.push(d);
        } else {
            playDrumArm(arm, e.a, clip(key), blend, t);
        }
        break;
    }
    case Ev::ArmPlay:
        if (const anim::Clip* c = clip(e.key)) playDrumArm(e.a, e.b, c, e.f, t);
        break;
    case Ev::ArmClear:
        if (e.gen == armGen_[e.a]) lastArmNote_[e.a] = 0;
        break;
    case Ev::Kick: {
        // Note 48: arm_anims.track_48 (the kick) on the right foot, blend
        // drum_blend_time_kick, kickanim_lead_time before the note
        // (play_delayed_right_foot_anim; no kill or restart).
        if (specialOnce_) break;
        const qb::Struct* da = drummerArmAnims();
        char name[16];
        std::snprintf(name, sizeof name, "track_%d", e.a);
        if (const anim::Clip* c = da ? clip(keyOf(da->find(K(name)))) : nullptr) {
            kick_.play(c, t, drumBlendKick_);
            ++stats_.drumHits;
        }
        break;
    }
    case Ev::CountOff: {
        // play_countoff_anim: the first note sticktap_into_l (blend 0), then
        // when it ends sticktap_l (blend 0); later notes wait 12/30 s, then
        // sticktap_l with blend 0.2 [C script; gameplay-notes-r2.md S1].
        const qb::Struct* aa = drummerArmAnims();
        if (!aa) break;
        if (e.a) {
            const anim::Clip* into = clip(keyOf(aa->find(K("sticktap_into_l"))));
            if (!into) break;
            playTap(into, 0.0f, t);
            if (std::getenv("GD06_TAPLOG")) SDL_Log("taps: %.0f ms sticktap_into_l (%s, %.0f ms), blend 0", t, qbkey::name(keyOf(aa->find(K("sticktap_into_l")))).c_str(), double(into->duration) * 1000.0);
            schedule(t + double(into->duration) * 1000.0, Ev::CountOffTap, 0, 0);
        } else {
            schedule(t + 12.0 / 30.0 * 1000.0, Ev::CountOffTap, 200, 0);
        }
        break;
    }
    case Ev::CountOffTap:
        if (const qb::Struct* aa = drummerArmAnims())
            if (const anim::Clip* tap = clip(keyOf(aa->find(K("sticktap_l"))))) {
                playTap(tap, float(e.a) / 1000.0f, t);
                if (std::getenv("GD06_TAPLOG")) SDL_Log("taps: %.0f ms sticktap_l (%s), blend %.1f", t, qbkey::name(keyOf(aa->find(K("sticktap_l")))).c_str(), e.a / 1000.0);
            }
        break;
    case Ev::ArmsBack:
        if (e.gen == bodyGen_) armBranch_.set(1, t, 0.25), handIk_.set(1, t, 0.25);
        break;
    case Ev::ArmDone:
        // play_drummer_<arm>_arm_anim after its clip + drummer_arm_blend_out_delay:
        // stickdown_<arm> cycled over drum_blend_out_time, then after
        // drummer_clear_arm_twist_value_delay last_<arm>_arm_note = 0.
        if (e.gen == armGen_[e.a]) {
            const qb::Struct* da = drummerArmAnims();
            drumArm_[e.a].play(clip(da ? keyOf(da->find(K(e.a ? "stickdown_r" : "stickdown_l"))) : 0), t, drumBlendOut_, true);
            schedule(t + double(clearArmDelay_) * 1000.0, Ev::ArmClear, e.a, 0, e.gen);
        }
        break;
    case Ev::HiHat: {
        // Drum_iterator on drums note 70 with a hi-hat countoff (stage.md R3-2):
        // skipped while playing_special_anim; desired_twist = 0 (our twist is
        // recomputed from the arm notes each frame); play_drummer_right_arm_anim
        // countoff_hihat_r, blend 0.2, no delay; at its end +
        // drummer_arm_blend_out_delay, stickdown_r cycled with drum_blend_out_time.
        // Through play_drummer_right_arm_anim: last_right_arm_note = 70 (the
        // next right hit's delay and blend are another note's).
        if (specialOnce_) break;
        const qb::Struct* aa = drummerArmAnims();
        const anim::Clip* c = aa ? clip(keyOf(aa->find(K("countoff_hihat_r")))) : nullptr;
        if (!c) break;
        playDrumArm(1, 70, c, 0.2f, t);
        break;
    }
    case Ev::Cymbal: {
        // Drum_cymbal_iterator: 44/56 cymbal1, 45/57 cymbal2, 43/55 cymbal3,
        // 41/53 and 42/54 cymbal4, cymbal_anims[0..3] [C script].
        const int n = e.a >= 49 ? e.a - 12 : e.a;
        const int which = n == 44 ? 0 : n == 45 ? 1 : n == 43 ? 2 : (n == 41 || n == 42) ? 3 : -1;
        if (which < 0) break;
        // The drummer's cymbal_anims: the profile's, else the global (create_drummer) [stage.md 3.3; C script].
        const qb::Value* ca = model_->member.profile ? model_->member.profile->find(K("cymbal_anims")) : nullptr;
        if (ca && (ca->type == qb::Type::Key || ca->type == qb::Type::KeyPtr)) ca = g_->find(ca->key);
        if (!ca) ca = g_->find(K("cymbal_anims"));
        if (!ca || ca->type != qb::Type::Array || !ca->arr || size_t(which) >= ca->arr->values.size()) break;
        if (const anim::Clip* c = clip(keyOf(&ca->arr->values[size_t(which)]))) {
            cymbal_[which].play(c, t, cymbalBlend_);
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
}

void Animator::evaluate(double ms, std::vector<Mat34>& world, std::vector<Mat34>& skin) const {
    std::vector<anim::BonePose> tmp;
    Pose pose = rig_.bind;
    evalNode(rig_, body_, ms, pose, true, tmp);
    evalNode(rig_, face_, ms, pose, false, tmp);
    if (guitarLike()) {
        const float l = leftStrength_.at(ms), r = rightStrength_.at(ms);
        evalDelta(rig_, leftArm_, ms, l, pose, tmp);
        evalDelta(rig_, leftHand_, ms, l, pose, tmp);
        evalDelta(rig_, rightArm_, ms, r, pose, tmp);
    }
    if (role_ == band::Role::Drummer) {
        // arm_branch (the drum arms) at its strength over the body (count-off taps).
        const float arms = armBranch_.at(ms);
        if (arms >= 1.0f) {
            for (const Node& n : drumArm_) evalNode(rig_, n, ms, pose, false, tmp);
            evalNode(rig_, kick_, ms, pose, false, tmp);
        } else if (arms > 0.0f) {
            const Pose under = pose;
            for (const Node& n : drumArm_) evalNode(rig_, n, ms, pose, false, tmp);
            evalNode(rig_, kick_, ms, pose, false, tmp);
            for (size_t b = 0; b < pose.size(); ++b) pose[b] = lerpXf(under[b], pose[b], arms);
        }
        for (const Node& n : cymbal_) evalNode(rig_, n, ms, pose, false, tmp);
        if (twistClip_) {
            // drummer_twist_branch: a timeonscriptglobal node, the BodyTwist
            // difference clip at the time drummer_twist_factor gives [I: the
            // factor (0-1) as the fraction of the clip].
            Node tw;
            tw.plays.push_back({twistClip_, ms - double(std::clamp(twist_, 0.0f, 1.0f)) * double(twistClip_->duration) * 1000.0, 0});
            evalDelta(rig_, tw, ms, 1.0f, pose, tmp);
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
            const float s = c.leg ? 1.0f
                            : role_ == band::Role::Drummer ? handIk_.at(ms)  // count-off taps (S1)
                            : !guitarLike()                ? 1.0f
                            : c.right                      ? rightStrength_.at(ms)
                                                           : leftStrength_.at(ms);
            static const bool noLegIk = std::getenv("GD06_NO_LEG_IK") != nullptr;  // development aid (#211)
            if (s <= 0 || (noLegIk && c.leg)) continue;
            const Vec A = posOf(world[size_t(c.b0)]), B = posOf(world[size_t(c.b1)]), C = posOf(world[size_t(c.b2)]);
            const Vec T = posOf(world[size_t(c.target)]);
            const Vec BA = vsub(A, B), BC = vsub(C, B);
            const float lab = vlen(BA), lbc = vlen(BC);
            if (lab < 1e-5f || lbc < 1e-5f) continue;
            // 1. The hinge: the angle at B between BA and BC to reach |AT|.
            const float lat = vlen(vsub(T, A));
            float cosWant = (lab * lab + lbc * lbc - lat * lat) / (2 * lab * lbc);
            cosWant = std::clamp(cosWant, std::max(-1.0f, c.cosMax), std::min(1.0f, c.cosMin));
            const float cosNow = std::clamp(vdot(BA, BC) / (lab * lbc), -1.0f, 1.0f);
            const Vec axis = vnorm(qrot(rotOf(world[size_t(c.b1)]), c.hinge));  // the hinge axis in model space
            const float want = std::acos(cosWant);
            float turn = 0;
            static const bool legacySign = std::getenv("GD06_IK_SIGN_LEGACY") != nullptr;  // development aid: the old per-frame sign pick
            if (legacySign) {
                const float d = std::acos(cosWant) - std::acos(cosNow);
                auto angleAfter = [&](float a) {
                    const Vec bc = qrot(Quat{axis.x * std::sin(a * 0.5f), axis.y * std::sin(a * 0.5f), axis.z * std::sin(a * 0.5f), std::cos(a * 0.5f)}, BC);
                    return std::acos(std::clamp(vdot(BA, bc) / (lab * lbc), -1.0f, 1.0f));
                };
                turn = std::fabs(angleAfter(d) - want) <= std::fabs(angleAfter(-d) - want) ? d : -d;
            } else {
                // The joint turns about its hinge only, so its bend keeps one
                // side: the signed bend about the hinge axis (0 straight) goes
                // to the wanted size on the side it is on, on the chain's own
                // side (its bend in the rig) when
                // nearly straight. Picking, each frame, whichever turn about the
                // axis reached the wanted angle took either side when the limb
                // was nearly straight: Midori's knees bent forwards and
                // backwards on alternate frames (#211) [I: a hinge's one side].
                const Vec u = vnorm(vsub(B, A));
                const float bendNow = std::atan2(vdot(vcross(u, BC), axis), vdot(u, BC));
                const float side = std::fabs(bendNow) > 0.02f ? (bendNow < 0 ? -1.0f : 1.0f) : c.side;
                turn = side * (float(M_PI) - want) - bendNow;
            }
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
                const Quat want = rotOf(world[size_t(c.target)]);
                const Quat endModel = qmul(w1b, pose[size_t(c.b2)].q);
                pose[size_t(c.b2)].q = qmul(qconj(w1b), nlerp(endModel, want, s));
            }
            changed = true;
        }
        if (changed) worldOf(rig_, pose, world);
    }
    static const bool noConstraints = std::getenv("GD06_NO_CONSTRAINTS") != nullptr;  // development aid: compare without them
    if (!constraints_.empty() && !noConstraints) {
        applyConstraints(pose);
        worldOf(rig_, pose, world);
    }
    skin.resize(world.size());
    for (size_t b = 0; b < world.size(); ++b) skin[b] = mmul(world[b], rig_.invBind[b]);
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

void Animator::endSongEvents(double t) {
    if (fixedAt_ >= fixed_.size()) return;
    fixed_.erase(std::remove_if(fixed_.begin() + std::ptrdiff_t(fixedAt_), fixed_.end(), [t](const Event& e) { return e.t >= t; }),
                 fixed_.end());
}

}  // namespace bandanim
