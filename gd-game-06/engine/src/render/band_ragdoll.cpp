// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/band_ragdoll.h"

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_stdinc.h>

#include <algorithm>
#include <cmath>
#include <functional>

#include "data/qbkey.h"

namespace {

using bandanim::Mat34;
using bandanim::Quat;
using bandanim::Vec;
using Rt = AccessorySim::Rt;

constexpr double kStepMs = 1000.0 / 60.0;  // [I] GH3's frame time on the 360 (it keyframes with 1 / frame time [C 823FE8C8])
constexpr int kSubSteps = 4;               // hkWorldCinfo SOLVER_TYPE_4ITERS_MEDIUM [C 82253B10: setupSolverInfo(5)]
// The frame time the band is keyframed with [research r15 a: invTime = 1 /
// frame time, the game's per-frame delta (1/60 s x the game speed, capped at
// 4/60 s); the world steps exactly 1/60 s per frame whatever the frame
// time]. gd06 steps at a fixed 60 Hz of song time, so a frame is 1/60 s and
// invTime 60. GD06_RAGDOLL_FRAME_MS (development aid) sets another frame
// time, as a game running below 60 fps does: the world still steps 1/60 s a
// frame, so the hair moves slower than the body (a 20 fps emulator: 50).
double frameMs() {
    static const double ms = [] {
        const char* e = SDL_getenv("GD06_RAGDOLL_FRAME_MS");
        const double v = e ? std::atof(e) : 0.0;
        return v > 0 ? std::min(v, 4.0 * 1000.0 / 60.0) : 1000.0 / 60.0;
    }();
    return ms;
}
constexpr float kTau = 0.6f;               // solverTau [C the .rag worldCinfo; 4ITERS_MEDIUM]
constexpr float kDamp = 1.0f;              // solverDamp
constexpr float kFixError = 0.05f, kFixPart = 0.8f;  // checkAndFixConstraint(0.05, 0.8) [C 823FFC28: 8200C360, 820079F8]
constexpr size_t kHistory = 64;
// The world's collision tolerance is 0.001 (the .rag's 0.1 is not used
// [research r13 b]); the original's bodies are CRITICAL quality (continuous
// collision, TOI [r13 a]). Here a contact row is made for a pair within 0.1
// and, while the gap is open, only stops it closing past contact within the
// sub-step (a speculative contact: the continuous collision's no tunnelling
// [I]); it pushes only once the surfaces meet.
constexpr float kCollisionTolerance = 0.1f;
constexpr float kInertiaFactor = 1.5f;  // optimizeInertiasOfConstraintTree(factor 1.5) at load [research r13 c]
// A resting contact's overlap left alone (Havok's contact solver also keeps a
// small penetration rather than pushing out every step [I]); without it a hair
// piece resting on the body chattered (chartest's jump check).
constexpr float kAllowedPenetration = 0.01f;
// The approach speed below which a contact does not bounce [I].
constexpr float kBounceSpeed = 0.2f;
// An object move or turn this large within one evaluation is a jump, not motion [I].
constexpr float kJumpDistance = 0.5f, kJumpAngle = 0.5f;

Vec add(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec sub(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec mul(Vec a, float k) { return {a.x * k, a.y * k, a.z * k}; }
float dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec cross(Vec a, Vec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float len(Vec a) { return std::sqrt(dot(a, a)); }
Vec norm(Vec a) {
    const float l = len(a);
    return l > 1e-12f ? mul(a, 1.0f / l) : Vec{0, 0, 0};
}
Quat qnorm(Quat q) {
    const float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return l > 1e-12f ? Quat{q.x / l, q.y / l, q.z / l, q.w / l} : Quat{};
}

// The rotation of a 3x3 (rows r0 r1 r2, column vectors), orthonormal or nearly.
Quat quatOf(const float r[3][3]) {
    const float tr = r[0][0] + r[1][1] + r[2][2];
    Quat q;
    if (tr > 0) {
        const float s = std::sqrt(tr + 1.0f) * 2;
        q = {(r[2][1] - r[1][2]) / s, (r[0][2] - r[2][0]) / s, (r[1][0] - r[0][1]) / s, 0.25f * s};
    } else if (r[0][0] > r[1][1] && r[0][0] > r[2][2]) {
        const float s = std::sqrt(1.0f + r[0][0] - r[1][1] - r[2][2]) * 2;
        q = {0.25f * s, (r[0][1] + r[1][0]) / s, (r[0][2] + r[2][0]) / s, (r[2][1] - r[1][2]) / s};
    } else if (r[1][1] > r[2][2]) {
        const float s = std::sqrt(1.0f + r[1][1] - r[0][0] - r[2][2]) * 2;
        q = {(r[0][1] + r[1][0]) / s, 0.25f * s, (r[1][2] + r[2][1]) / s, (r[0][2] - r[2][0]) / s};
    } else {
        const float s = std::sqrt(1.0f + r[2][2] - r[0][0] - r[1][1]) * 2;
        q = {(r[0][2] + r[2][0]) / s, (r[1][2] + r[2][1]) / s, 0.25f * s, (r[1][0] - r[0][1]) / s};
    }
    return qnorm(q);
}

// A Havok transform (column-major 4x4: column k = axis k, column 3 = translation).
Rt rtOfHavok(const std::array<float, 16>& m) {
    float r[3][3];
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) r[i][j] = m[size_t(j * 4 + i)];
    return {quatOf(r), {m[12], m[13], m[14]}};
}

// A model-space bone matrix (its columns normalised: a pure rotation).
Rt rtOfMat(const Mat34& m) {
    float r[3][3];
    for (int j = 0; j < 3; ++j) {
        const Vec c = norm({m.m[j], m.m[4 + j], m.m[8 + j]});
        r[0][j] = c.x, r[1][j] = c.y, r[2][j] = c.z;
    }
    return {quatOf(r), {m.m[3], m.m[7], m.m[11]}};
}

Rt rtMul(const Rt& a, const Rt& b) { return {qnorm(bandanim::qmul(a.q, b.q)), add(a.t, bandanim::qrot(a.q, b.t))}; }
Rt rtInv(const Rt& a) {
    const Quat c = bandanim::qconj(a.q);
    return {c, mul(bandanim::qrot(c, a.t), -1.0f)};
}
Mat34 matOf(const Rt& a) { return bandanim::matOf(bandanim::Xf{a.q, a.t}); }

// The inverse of an affine 3x4.
Mat34 inverse(const Mat34& m) {
    const float* a = m.m;
    const float c00 = a[5] * a[10] - a[6] * a[9], c01 = a[6] * a[8] - a[4] * a[10], c02 = a[4] * a[9] - a[5] * a[8];
    const float det = a[0] * c00 + a[1] * c01 + a[2] * c02;
    const float id = std::fabs(det) > 1e-20f ? 1.0f / det : 0.0f;
    Mat34 r;
    r.m[0] = c00 * id, r.m[1] = (a[2] * a[9] - a[1] * a[10]) * id, r.m[2] = (a[1] * a[6] - a[2] * a[5]) * id;
    r.m[4] = c01 * id, r.m[5] = (a[0] * a[10] - a[2] * a[8]) * id, r.m[6] = (a[2] * a[4] - a[0] * a[6]) * id;
    r.m[8] = c02 * id, r.m[9] = (a[1] * a[8] - a[0] * a[9]) * id, r.m[10] = (a[0] * a[5] - a[1] * a[4]) * id;
    for (int i = 0; i < 3; ++i) r.m[i * 4 + 3] = -(r.m[i * 4] * a[3] + r.m[i * 4 + 1] * a[7] + r.m[i * 4 + 2] * a[11]);
    return r;
}

Vec axisOf(const Quat& q, int k) { return bandanim::qrot(q, k == 0 ? Vec{1, 0, 0} : k == 1 ? Vec{0, 1, 0} : Vec{0, 0, 1}); }

// The rotation by the rotation vector w*h, applied after q.
Quat integrate(const Quat& q, Vec w, float h) {
    const float a = len(w) * h;
    if (a < 1e-9f) return q;
    const Vec ax = mul(w, 1.0f / len(w));
    const float s = std::sin(a * 0.5f);
    return qnorm(bandanim::qmul(Quat{ax.x * s, ax.y * s, ax.z * s, std::cos(a * 0.5f)}, q));
}

// A body's collision core in model space: a segment (capsule) or an oriented
// box, and the convex radius around it (Havok's hkCapsuleShape radius,
// hkBoxShape convex radius: the surface is the core grown by it).
struct Core {
    bool box = false;
    Vec a, b;          // segment ends
    Vec c, half;       // box centre, half extents
    Quat q;            // box rotation
    float r = 0;
    Vec centre() const { return box ? c : mul(add(a, b), 0.5f); }
    float bound() const { return (box ? len(half) : 0.5f * len(sub(b, a))) + r; }
    Vec closest(Vec p) const {
        if (box) {
            const Vec l = bandanim::qrot(bandanim::qconj(q), sub(p, c));
            const Vec k = {std::clamp(l.x, -half.x, half.x), std::clamp(l.y, -half.y, half.y), std::clamp(l.z, -half.z, half.z)};
            return add(c, bandanim::qrot(q, k));
        }
        const Vec d = sub(b, a);
        const float dd = dot(d, d);
        const float t = dd > 1e-12f ? std::clamp(dot(sub(p, a), d) / dd, 0.0f, 1.0f) : 0.0f;
        return add(a, mul(d, t));
    }
};

bool coreOf(const havok::Shape& sh, const Rt& x, Core& out) {
    const Vec tr = {sh.translation[0], sh.translation[1], sh.translation[2]};
    out.r = sh.radius;
    if (sh.kind == havok::Shape::Capsule) {
        out.box = false;
        out.a = add(x.t, bandanim::qrot(x.q, add(tr, {sh.a[0], sh.a[1], sh.a[2]})));
        out.b = add(x.t, bandanim::qrot(x.q, add(tr, {sh.b[0], sh.b[1], sh.b[2]})));
        return true;
    }
    if (sh.kind == havok::Shape::Box) {
        out.box = true;
        out.c = add(x.t, bandanim::qrot(x.q, tr));
        out.q = x.q;
        out.half = {sh.a[0], sh.a[1], sh.a[2]};
        return true;
    }
    return false;
}

// The closest points of two convex cores (alternating projections: exact
// for disjoint convex sets in the limit, a segment / box pair settles in a
// few rounds); false when the cores themselves intersect (then pa = pb).
bool closestPair(const Core& A, const Core& B, Vec& pa, Vec& pb) {
    pb = B.closest(A.centre());
    pa = A.closest(pb);
    for (int i = 0; i < 16; ++i) {
        const Vec nb = B.closest(pa), na = A.closest(nb);
        const bool done = len(sub(nb, pb)) < 1e-5f && len(sub(na, pa)) < 1e-5f;
        pb = nb, pa = na;
        if (done) break;
    }
    return len(sub(pa, pb)) > 1e-6f;
}

// A contact: the separation along n (from B to A; < 0: overlap) and the
// points on the two surfaces.
struct Contact {
    Vec n, pa, pb;
    float d = 0;
};
bool contactOf(const Core& A, const Core& B, float tolerance, Contact& out) {
    if (len(sub(A.centre(), B.centre())) > A.bound() + B.bound() + tolerance) return false;
    Vec ca, cb;
    if (closestPair(A, B, ca, cb)) {
        const Vec dlt = sub(ca, cb);
        const float l = len(dlt);
        out.n = mul(dlt, 1.0f / l);
        out.d = l - A.r - B.r;
    } else {
        // The cores themselves intersect: no normal to push along (a guess,
        // the centres' line, shot thin pieces through the body at metres per
        // second); the joints bring the piece back out.
        return false;
    }
    if (out.d > tolerance) return false;
    out.pa = sub(ca, mul(out.n, A.r));
    out.pb = add(cb, mul(out.n, B.r));
    return true;
}
}  // namespace

bool AccessorySim::init(const bandanim::Rig& rig, const havok::Physics& rag, const std::vector<uint32_t>& bones,
                        const std::vector<std::vector<uint32_t>>& groups) {
    bodies_.clear();
    cons_.clear();
    dynamic_ = 0;
    parent_ = rig.parent;
    bodyOf_.assign(rig.size(), -1);
    std::vector<int> index(rag.bodies.size(), -1);
    // The inertia tree optimisation when the .rag loads (Havok's
    // optimizeInertiasOfConstraintTree from the body of bone 0, factor 1.5
    // [research r13 c]), on the .rag's diagonals, every body still dynamic:
    // walking parent to child, a body with children has each diagonal
    // raised to at least m = max(min(1.5 D, sum), largest child) (D its
    // largest diagonal, sum its children's results) and gives
    // max(min(1.5 D, D + sum), m); a leaf gives D; a fixed body 0.
    std::vector<std::array<float, 3>> inertia(rag.bodies.size());
    for (size_t i = 0; i < rag.bodies.size(); ++i)
        for (int k = 0; k < 3; ++k) inertia[i][size_t(k)] = rag.bodies[i].invInertia[size_t(k)] > 0 ? 1.0f / rag.bodies[i].invInertia[size_t(k)] : 0.0f;
    {
        std::vector<std::vector<int>> kids(rag.bodies.size());
        std::vector<char> hasParent(rag.bodies.size(), 0);
        for (const havok::Constraint& hc : rag.constraints)
            if (hc.bodyA >= 0 && hc.bodyB >= 0 && size_t(hc.bodyA) < kids.size() && size_t(hc.bodyB) < kids.size()) {
                kids[size_t(hc.bodyB)].push_back(hc.bodyA);
                hasParent[size_t(hc.bodyA)] = 1;
            }
        int root = -1;
        for (size_t i = 0; i < rag.bodies.size() && root < 0; ++i)
            if (rig.find(qbkey::key(rag.bodies[i].name)) == 0) root = int(i);
        for (size_t i = 0; i < rag.bodies.size() && root < 0; ++i)
            if (!hasParent[i]) root = int(i);
        std::vector<char> seen(rag.bodies.size(), 0);
        std::function<float(int)> walk = [&](int k) -> float {
            if (seen[size_t(k)]) return 0.0f;
            seen[size_t(k)] = 1;
            if (rag.bodies[size_t(k)].mass <= 0) return 0.0f;
            float sum = 0, maxChild = 0;
            for (int c : kids[size_t(k)]) {
                const float r = walk(c);
                sum += r, maxChild = std::max(maxChild, r);
            }
            std::array<float, 3>& in = inertia[size_t(k)];
            const float d = std::max({in[0], in[1], in[2]});
            if (sum == 0.0f) return d;
            const float m = std::max(std::min(kInertiaFactor * d, sum), maxChild);
            for (float& x : in) x = std::max(x, m);
            return std::max(std::min(kInertiaFactor * d, d + sum), m);
        };
        if (root >= 0) walk(root);
    }
    for (size_t i = 0; i < rag.bodies.size(); ++i) {
        const havok::Body& hb = rag.bodies[i];
        const uint32_t key = qbkey::key(hb.name);
        const int bone = rig.find(key);
        if (bone < 0 || bodyOf_[size_t(bone)] >= 0) continue;
        Body b;
        b.bone = bone;
        // ragdoll_setaccessorybones: the accessory bodies dynamic, the others keyframed [C 821B1418, 821AFC08].
        b.dynamic = std::find(bones.begin(), bones.end(), key) != bones.end() && hb.mass > 0;
        if (b.dynamic) {
            b.invMass = 1.0f / hb.mass;
            // MOTION_STABILIZED_SPHERE_INERTIA [C 821AFC08 setMotionType(3)]: one
            // inertia for every axis, Havok's sphere motion's largest of the
            // three [I: hkSphereMotion::setInertiaLocal].
            const float big = std::max({inertia[i][0], inertia[i][1], inertia[i][2]});
            b.invInertia = big > 0 ? 1.0f / big : 0.0f;
            ++dynamic_;
        }
        b.com = {hb.comLocal[0], hb.comLocal[1], hb.comLocal[2]};
        b.maxLin = hb.maxLinearVelocity > 0 ? hb.maxLinearVelocity : 200.0f;
        b.maxAng = hb.maxAngularVelocity > 0 ? hb.maxAngularVelocity : 200.0f;
        b.linDamp = hb.linearDamping;
        b.friction = hb.friction, b.restitution = hb.restitution;
        b.angDamp = hb.angularDamping;
        // The skeleton mapper's simple mapping [C 821AF798 hkaSkeletonMapperUtils::createMapping
        // by name]: bone = body * (body bind)^-1 * (bone bind), the .rag's bodies
        // sitting at the bind pose [C data].
        const Rt bodyBind = rtOfHavok(hb.transform);
        const Rt boneBind = rtOfMat(inverse(rig.invBind[size_t(bone)]));
        b.boneFromBody = rtMul(rtInv(bodyBind), boneBind);
        b.shape = hb.shape;
        b.name = hb.name;
        // The collision layer [research r13 a]: create_band_member's
        // ragdollcollisiongroup (the profile's ragdoll_collision_group, 8 bone
        // lists): the first list i holding the bone gives layer 16 + i, a
        // bone in none (or no lists) layer 31.
        b.layer = 31;
        for (size_t g = 0; g < groups.size() && b.layer == 31; ++g)
            if (std::find(groups[g].begin(), groups[g].end(), key) != groups[g].end()) b.layer = int(16 + g);
        index[i] = int(bodies_.size());
        bodyOf_[size_t(bone)] = int(bodies_.size());
        bodies_.push_back(b);
        if (SDL_getenv("GD06_RAGDOLL_LOG"))
            SDL_Log("ragdoll %s: %s mass %.2f invI %.2f com (%.3f %.3f %.3f) damp %.2f/%.2f maxAng %.1f; body-to-bone (%.4f %.4f %.4f)",
                    hb.name.c_str(), b.dynamic ? "dynamic" : "keyframed", hb.mass, b.invInertia, b.com.x, b.com.y, b.com.z, b.linDamp,
                    b.angDamp, b.maxAng, b.boneFromBody.t.x, b.boneFromBody.t.y, b.boneFromBody.t.z);
    }
    if (!dynamic_) return false;
    for (const havok::Constraint& hc : rag.constraints) {
        if (hc.bodyA < 0 || hc.bodyB < 0 || size_t(hc.bodyA) >= index.size() || size_t(hc.bodyB) >= index.size()) continue;
        Con c;
        c.a = index[size_t(hc.bodyA)];
        c.b = index[size_t(hc.bodyB)];
        if (c.a < 0 || c.b < 0) continue;
        c.kind = hc.type == "hkRagdollConstraintData"        ? Con::Ragdoll
                 : hc.type == "hkLimitedHingeConstraintData" ? Con::Hinge
                 : hc.type == "hkPrismaticConstraintData"    ? Con::Prismatic
                                                             : Con::Other;
        // In the world only when its child is an accessory body [C 821AFC08:
        // addConstraint for the accessory bones, removeConstraint for the others].
        c.active = bodies_[size_t(c.a)].dynamic && c.kind != Con::Other;
        c.fa = rtOfHavok(hc.transformA);
        c.fb = rtOfHavok(hc.transformB);
        c.d = hc;
        cons_.push_back(c);
    }
    // The contact pairs [research r13 a]: the game's 32-layer filter, the
    // pair colliding only when its row lets the other's layer in (the
    // ragdoll rows below; no layer collides with itself), never when a
    // constraint joins the two (a piece and the body it hangs from, two
    // segments of a chain), and never two keyframed bodies (neither moves).
    // The bodies' rest overlaps get no excuse: a piece that starts inside
    // an allowed shape is pushed out.
    auto row = [](int layer) -> uint32_t {
        auto bits = [](int lo, int hi) { uint32_t m = 0; for (int l = lo; l <= hi; ++l) m |= 1u << l; return m; };
        switch (layer) {
        case 16: return bits(17, 22);
        case 17: return bits(16, 21) & ~(1u << 17);
        case 18: return bits(16, 21) & ~(1u << 18);
        case 19: case 20: case 21: return bits(16, 21) & ~(1u << layer);
        case 22: return 1u << 16;
        default: return 0;  // 23 (group 7), 31 (no group): nothing
        }
    };
    const size_t n = bodies_.size();
    collides_.assign(n * n, 0);
    auto solid = [&](const Body& b) { return b.shape.kind == havok::Shape::Capsule || b.shape.kind == havok::Shape::Box; };
    std::vector<char> joined(n * n, 0);
    for (const Con& c : cons_) joined[size_t(c.a) * n + size_t(c.b)] = joined[size_t(c.b) * n + size_t(c.a)] = 1;
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < n; ++j) {
            if (i == j || !bodies_[i].dynamic || !solid(bodies_[i]) || !solid(bodies_[j]) || joined[i * n + j]) continue;
            if (bodies_[j].dynamic && j < i) continue;  // an accessory pair once
            if (row(bodies_[i].layer) & (1u << bodies_[j].layer)) {
                collides_[i * n + j] = 1;
                if (SDL_getenv("GD06_RAGDOLL_LOG")) SDL_Log("ragdoll pair: %s / %s", bodies_[i].name.c_str(), bodies_[j].name.c_str());
            }
        }
    if (SDL_getenv("GD06_RAGDOLL_LOG")) {
        // Development aid (r14's check): each accessory joint's cone and
        // planes angles at the .rag rest pose, and the planes angle with the
        // child tilted 10 degrees away from the parent body's centre.
        std::vector<Rt> bind(bodies_.size());
        for (size_t i = 0; i < rag.bodies.size(); ++i)
            if (index[i] >= 0) bind[size_t(index[i])] = rtOfHavok(rag.bodies[i].transform);
        for (const Con& c : cons_) {
            if (!c.active || c.kind != Con::Ragdoll || !c.d.planesOn) continue;
            auto angles = [&](const Rt& xa, float& cone, float& planes) {
                const Quat qa = bandanim::qmul(xa.q, c.fa.q), qb = bandanim::qmul(bind[size_t(c.b)].q, c.fb.q);
                cone = std::acos(std::clamp(dot(axisOf(qa, c.d.coneAxisA), axisOf(qb, c.d.coneAxisB)), -1.0f, 1.0f)) * 57.29578f;
                planes = std::asin(std::clamp(dot(axisOf(qa, c.d.planesAxisA), axisOf(qb, c.d.planesAxisB)), -1.0f, 1.0f)) * 57.29578f;
            };
            float cone = 0, planes = 0, coneT = 0, planesT = 0;
            const Rt& xa = bind[size_t(c.a)];
            angles(xa, cone, planes);
            // the tilt: about the axis (twist x outward), outward = from the parent's centre to the pivot
            const Vec pivot = add(xa.t, bandanim::qrot(xa.q, c.fa.t));
            const Vec out = norm(sub(pivot, add(bind[size_t(c.b)].t, bandanim::qrot(bind[size_t(c.b)].q, bodies_[size_t(c.b)].com))));
            const Vec tw = axisOf(bandanim::qmul(xa.q, c.fa.q), c.d.coneAxisA);
            const Vec ax = norm(cross(tw, out));
            const float hs = std::sin(0.5f * 0.1745f);
            const Quat r = {ax.x * hs, ax.y * hs, ax.z * hs, std::cos(0.5f * 0.1745f)};
            const Rt tilted = {qnorm(bandanim::qmul(r, xa.q)), add(pivot, bandanim::qrot(r, sub(xa.t, pivot)))};
            angles(tilted, coneT, planesT);
            SDL_Log("ragdoll rest %s: cone %.1f (max %.1f), planes %.1f in [%.1f, %.1f], tilted out 10 deg: planes %.1f", bodies_[size_t(c.a)].name.c_str(),
                    cone, c.d.coneMax * 57.29578f, planes, c.d.planesMin * 57.29578f, c.d.planesMax * 57.29578f, planesT);
        }
    }
    noContacts_ = SDL_getenv("GD06_RAGDOLL_NOCONTACTS") != nullptr;
    noBounce_ = SDL_getenv("GD06_RAGDOLL_NOBOUNCE") != nullptr;
    noFriction_ = SDL_getenv("GD06_RAGDOLL_NOFRICTION") != nullptr;
    started_ = false;
    framed_ = false;
    history_.clear();
    return true;
}

void AccessorySim::targets(const std::vector<Mat34>& world, std::vector<Rt>& out) const {
    out.resize(bodies_.size());
    for (size_t i = 0; i < bodies_.size(); ++i) {
        const Body& b = bodies_[i];
        out[i] = size_t(b.bone) < world.size() ? rtMul(frame_, rtMul(rtOfMat(world[size_t(b.bone)]), rtInv(b.boneFromBody))) : Rt{};
    }
}

// One row of the velocity solver: J = (linA, angA, linB, angB), the
// target velocity `rhs`, the impulse clamped to [lo, hi].
namespace {
struct Row {
    Vec linA, angA, linB, angB;
    float rhs = 0, lo = -1e30f, hi = 1e30f;
};
}  // namespace

void AccessorySim::solve(std::vector<BodyState>& s, const Con& c, float h) const {
    const Body& A = bodies_[size_t(c.a)];
    const Body& B = bodies_[size_t(c.b)];
    BodyState& sa = s[size_t(c.a)];
    BodyState& sb = s[size_t(c.b)];
    const Quat qa = bandanim::qmul(sa.x.q, c.fa.q), qb = bandanim::qmul(sb.x.q, c.fb.q);
    const Vec fa[3] = {axisOf(qa, 0), axisOf(qa, 1), axisOf(qa, 2)};
    const Vec fb[3] = {axisOf(qb, 0), axisOf(qb, 1), axisOf(qb, 2)};
    const Vec pa = add(sa.x.t, bandanim::qrot(sa.x.q, c.fa.t)), pb = add(sb.x.t, bandanim::qrot(sb.x.q, c.fb.t));
    const Vec ca = add(sa.x.t, bandanim::qrot(sa.x.q, A.com)), cb = add(sb.x.t, bandanim::qrot(sb.x.q, B.com));
    const Vec ra = sub(pa, ca), rb = sub(pb, cb);
    const float inv = 1.0f / h;
    auto apply = [&](const Row& r) {
        const float k = A.invMass * dot(r.linA, r.linA) + A.invInertia * dot(r.angA, r.angA) + B.invMass * dot(r.linB, r.linB) +
                        B.invInertia * dot(r.angB, r.angB);
        if (k < 1e-12f) return;
        const float jv = dot(r.linA, sa.v) + dot(r.angA, sa.w) + dot(r.linB, sb.v) + dot(r.angB, sb.w);
        const float l = std::clamp(kDamp * (r.rhs - jv) / k, r.lo, r.hi);
        sa.v = add(sa.v, mul(r.linA, A.invMass * l));
        sa.w = add(sa.w, mul(r.angA, A.invInertia * l));
        sb.v = add(sb.v, mul(r.linB, B.invMass * l));
        sb.w = add(sb.w, mul(r.angB, B.invInertia * l));
    };
    // A linear row along n between the pivots, C = (pa - pb).n.
    auto linear = [&](Vec n, float err, float lo, float hi) {
        Row r{n, cross(ra, n), mul(n, -1), mul(cross(rb, n), -1), -kTau * err * inv, lo, hi};
        apply(r);
    };
    // An angular row about n (the relative angle grows with (wA - wB).n).
    auto angular = [&](Vec n, float rhs, float lo, float hi) {
        Row r{{}, n, {}, mul(n, -1), rhs, lo, hi};
        apply(r);
    };
    // A two-sided angle limit: angle in [mn, mx] with the limit's tau.
    auto limit = [&](Vec n, float angle, float mn, float mx, float tau) {
        if (angle > mx) angular(n, -kTau * tau * (angle - mx) * inv, -1e30f, 0.0f);
        else if (angle < mn) angular(n, -kTau * tau * (angle - mn) * inv, 0.0f, 1e30f);
    };
    const havok::Constraint& d = c.d;
    if (c.kind == Con::Ragdoll || c.kind == Con::Hinge) {
        // Ball socket [C atoms TYPE_BALL_SOCKET].
        const Vec e = sub(pa, pb);
        linear({1, 0, 0}, e.x, -1e30f, 1e30f);
        linear({0, 1, 0}, e.y, -1e30f, 1e30f);
        linear({0, 0, 1}, e.z, -1e30f, 1e30f);
    }
    if (c.kind == Con::Ragdoll) {
        if (d.twistOn) {
            // The twist about the mean of the twist axes, measured between the ref axes.
            const Vec tw = norm(add(fa[d.twistAxis], fb[d.twistAxis]));
            Vec ra2 = fa[d.twistRefAxis], rb2 = fb[d.twistRefAxis];
            ra2 = norm(sub(ra2, mul(tw, dot(ra2, tw))));
            rb2 = norm(sub(rb2, mul(tw, dot(rb2, tw))));
            const float ang = std::atan2(dot(cross(rb2, ra2), tw), dot(rb2, ra2));
            limit(tw, ang, d.twistMin, d.twistMax, d.twistTau);
        }
        auto coneRow = [&](int axA, int axB, bool aligned, float mn, float mx, float tau) {
            const Vec a = fa[axA], b = fb[axB];
            if (aligned) {
                // The angle between the axes: only its maximum [I: minAngle -100 on the disc].
                const Vec n = cross(b, a);
                if (len(n) < 1e-6f) return;
                const float ang = std::acos(std::clamp(dot(a, b), -1.0f, 1.0f));
                if (ang > mx) angular(norm(n), -kTau * tau * (ang - mx) * inv, -1e30f, 0.0f);
            } else {
                // asin(a.b): zero when perpendicular, in [mn, mx].
                const Vec n = cross(a, b);
                if (len(n) < 1e-6f) return;
                const float ang = std::asin(std::clamp(dot(a, b), -1.0f, 1.0f));
                limit(norm(n), ang, mn, mx, tau);
            }
        };
        if (d.coneOn) coneRow(d.coneAxisA, d.coneAxisB, d.coneAligned, -1e30f, d.coneMax, d.coneTau);
        if (d.planesOn) coneRow(d.planesAxisA, d.planesAxisB, d.planesAligned, d.planesMin, d.planesMax, d.planesTau);
    } else if (c.kind == Con::Hinge) {
        // 2dAng: the hinge axes kept parallel.
        const int h0 = d.hingeAxis, h1 = (h0 + 1) % 3, h2 = (h0 + 2) % 3;
        for (int k : {h1, h2}) {
            const Vec u = fa[h0], v = fb[k];
            angular(cross(u, v), -kTau * dot(u, v) * inv, -1e30f, 1e30f);
        }
        if (d.twistOn) {
            const Vec ax = fb[h0];
            const float ang = std::atan2(dot(cross(fb[h1], fa[h1]), ax), dot(fb[h1], fa[h1]));
            limit(ax, ang, d.twistMin, d.twistMax, d.twistTau);
        }
    } else if (c.kind == Con::Prismatic) {
        // TYPE_ANG (3 axes): the frames' rotations kept equal.
        Quat dq = bandanim::qmul(qa, bandanim::qconj(qb));
        if (dq.w < 0) dq = {-dq.x, -dq.y, -dq.z, -dq.w};
        const Vec e = {2 * dq.x, 2 * dq.y, 2 * dq.z};
        angular({1, 0, 0}, -kTau * e.x * inv, -1e30f, 1e30f);
        angular({0, 1, 0}, -kTau * e.y * inv, -1e30f, 1e30f);
        angular({0, 0, 1}, -kTau * e.z * inv, -1e30f, 1e30f);
        const Vec dp = sub(pa, pb);
        linear(fb[d.linLock0], dot(dp, fb[d.linLock0]), -1e30f, 1e30f);
        linear(fb[d.linLock1], dot(dp, fb[d.linLock1]), -1e30f, 1e30f);
        const Vec ax = fb[d.linAxis];
        const float x = dot(dp, ax);
        if (x > d.linMax) linear(ax, x - d.linMax, -1e30f, 0.0f);
        else if (x < d.linMin) linear(ax, x - d.linMin, 0.0f, 1e30f);
        if (d.maxFriction > 0) linear(ax, 0.0f, -d.maxFriction * h, d.maxFriction * h);
    }
    if ((c.kind == Con::Ragdoll || c.kind == Con::Hinge) && d.maxFriction > 0) {
        // Angular friction: the relative spin held by up to maxFrictionTorque.
        const float lim = d.maxFriction * h;
        const int first = c.kind == Con::Hinge ? d.hingeAxis : 0;
        for (int k = 0; k < std::min(3, std::max(1, d.frictionAxes)); ++k) angular(fb[(first + k) % 3], 0.0f, -lim, lim);
    }
}

void AccessorySim::contacts(std::vector<BodyState>& s, float h) const {
    // Havok's contact constraint as a velocity row: the separating speed of
    // the two surface points along the normal at least -d / h (a gap closes
    // no further than to contact this sub-step), an overlap pushed out at
    // tau, the impulse only pushing apart [I: hkSimpleContactConstraint].
    const size_t n = bodies_.size();
    const float inv = 1.0f / h;
    // An overlap is recovered over the frame's step, not each sub-step (Havok
    // solves the step's contacts with 4 iterations of one 60 Hz step [I]); at
    // the sub-step's rate a deep overlap shot the piece out (chartest's jump check).
    const float invStep = inv / float(kSubSteps);
    std::vector<Core> cores(n);
    std::vector<char> has(n, 0);
    for (size_t i = 0; i < n; ++i) has[i] = coreOf(bodies_[i].shape, s[i].x, cores[i]);
    for (size_t i = 0; i < n; ++i) {
        if (!bodies_[i].dynamic || !has[i]) continue;
        const Body& A = bodies_[i];
        for (size_t j = 0; j < n; ++j) {
            if (!collides_[i * n + j] || !has[j]) continue;
            Contact ct;
            if (!contactOf(cores[i], cores[j], kCollisionTolerance, ct)) continue;
            const Body& B = bodies_[j];
            const float slop = kAllowedPenetration;
            BodyState& sa = s[i];
            BodyState& sb = s[j];
            const Vec ca = add(sa.x.t, bandanim::qrot(sa.x.q, A.com)), cb = add(sb.x.t, bandanim::qrot(sb.x.q, B.com));
            const Vec ra = sub(ct.pa, ca), rb = sub(ct.pb, cb);
            float rhs = ct.d < -slop ? -kTau * (ct.d + slop) * invStep : ct.d < 0 ? 0.0f : -ct.d * inv;
            // A keyframed body (B) has no inverse mass: it keeps its keyframe
            // (an infinite mass); an accessory body (GD06-218) takes its share.
            const float imB = B.dynamic ? B.invMass : 0.0f, iiB = B.dynamic ? B.invInertia : 0.0f;
            auto speed = [&](const Vec& linA, const Vec& angA, const Vec& linB, const Vec& angB) {
                return dot(linA, sa.v) + dot(angA, sa.w) + dot(linB, sb.v) + dot(angB, sb.w);
            };
            auto mass = [&](const Vec& linA, const Vec& angA, const Vec& linB, const Vec& angB) {
                return A.invMass * dot(linA, linA) + A.invInertia * dot(angA, angA) + imB * dot(linB, linB) + iiB * dot(angB, angB);
            };
            const Row r{ct.n, cross(ra, ct.n), mul(ct.n, -1), mul(cross(rb, ct.n), -1), 0.0f, 0.0f, 1e30f};
            const float k = mass(r.linA, r.angA, r.linB, r.angB);
            if (k < 1e-12f) continue;
            const float jv = speed(r.linA, r.angA, r.linB, r.angB);
            // Restitution [research r15: the .rag's 0.8 on hair, head, chest,
            // collars; I: Havok's sqrt(rA * rB)]: an approaching pair that
            // meets this sub-step leaves at e times the approach speed along
            // the normal. Approaching only (a slower approach is a resting
            // contact: gravity's per-sub-step speed must not bounce it).
            const float e = std::sqrt(std::max(0.0f, A.restitution) * std::max(0.0f, B.restitution));
            if (!noBounce_ && e > 0 && jv < -kBounceSpeed && jv * h < -std::max(0.0f, ct.d)) rhs = std::max(rhs, -e * jv);
            const float l = std::max(0.0f, kDamp * (rhs - jv) / k);
            sa.v = add(sa.v, mul(r.linA, A.invMass * l));
            sa.w = add(sa.w, mul(r.angA, A.invInertia * l));
            if (B.dynamic) {
                sb.v = add(sb.v, mul(r.linB, imB * l));
                sb.w = add(sb.w, mul(r.angB, iiB * l));
            }
            // Friction [I: Havok's sqrt(fA * fB), the tangential impulse at
            // most mu times the normal one]: the sliding speed at the contact.
            const float mu = std::sqrt(std::max(0.0f, A.friction) * std::max(0.0f, B.friction));
            if (noFriction_ || mu <= 0 || l <= 0) continue;
            const Vec vrel = sub(add(sa.v, cross(sa.w, ra)), add(sb.v, cross(sb.w, rb)));
            Vec t = sub(vrel, mul(ct.n, dot(vrel, ct.n)));
            const float ts = len(t);
            if (ts < 1e-6f) continue;
            t = mul(t, 1.0f / ts);
            const Vec la = t, aa = cross(ra, t), lb = mul(t, -1), ab = mul(cross(rb, t), -1);
            const float kt = mass(la, aa, lb, ab);
            if (kt < 1e-12f) continue;
            const float lt = std::clamp(-speed(la, aa, lb, ab) / kt, -mu * l, mu * l);
            sa.v = add(sa.v, mul(la, A.invMass * lt));
            sa.w = add(sa.w, mul(aa, A.invInertia * lt));
            if (B.dynamic) {
                sb.v = add(sb.v, mul(lb, imB * lt));
                sb.w = add(sb.w, mul(ab, iiB * lt));
            }
        }
    }
}

float AccessorySim::worstOverlap(const std::vector<BodyState>& s, int& who, int& into) const {
    const size_t n = bodies_.size();
    float worst = 0;
    who = into = -1;
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < n; ++j) {
            if (!collides_[i * n + j]) continue;
            Core A, B;
            Contact ct;
            if (coreOf(bodies_[i].shape, s[i].x, A) && coreOf(bodies_[j].shape, s[j].x, B) && contactOf(A, B, 0.0f, ct) && -ct.d - kAllowedPenetration > worst)
                worst = -ct.d - kAllowedPenetration, who = int(i), into = int(j);
        }
    return worst;
}

void AccessorySim::step(State& s, const std::vector<Mat34>& world, const Vec& gravity) const {
    const float dt = float(kStepMs / 1000.0), h = dt / float(kSubSteps);
    const float invTime = float(1000.0 / frameMs());
    std::vector<Rt> tgt;
    targets(world, tgt);
    // Hard keyframes (hkKeyFrameUtility::applyHardKeyFrame, 1 / frame time [C 823FE8C8]):
    // velocities, not a placement [research r15 a]: (target COM - current COM)
    // x invTime and the rotation to the target x invTime, from the state at the
    // end of the last step.
    for (size_t i = 0; i < bodies_.size(); ++i) {
        const Body& b = bodies_[i];
        if (b.dynamic) continue;
        BodyState& st = s.b[i];
        const Vec c0 = add(st.x.t, bandanim::qrot(st.x.q, b.com)), c1 = add(tgt[i].t, bandanim::qrot(tgt[i].q, b.com));
        st.v = mul(sub(c1, c0), invTime);
        Quat dq = bandanim::qmul(tgt[i].q, bandanim::qconj(st.x.q));
        if (dq.w < 0) dq = {-dq.x, -dq.y, -dq.z, -dq.w};
        const float sn = std::sqrt(dq.x * dq.x + dq.y * dq.y + dq.z * dq.z);
        const float ang = 2.0f * std::atan2(sn, dq.w);  // 2 acos(|w|) of the normalised q, the short way round
        st.w = sn > 1e-9f ? mul(Vec{dq.x, dq.y, dq.z}, ang / sn * invTime) : Vec{0, 0, 0};
    }
    // checkAndFixConstraint(0.05, 0.8) from the last constraint until one is fixed
    // [C 823FFC28; I: the child (entity A) moved by 0.8 of the pivots' error].
    for (size_t k = cons_.size(); k-- > 0;) {
        const Con& c = cons_[k];
        BodyState& sa = s.b[size_t(c.a)];
        const BodyState& sb = s.b[size_t(c.b)];
        const Vec pa = add(sa.x.t, bandanim::qrot(sa.x.q, c.fa.t)), pb = add(sb.x.t, bandanim::qrot(sb.x.q, c.fb.t));
        const Vec e = sub(pb, pa);
        if (dot(e, e) > kFixError * kFixError) {
            sa.x.t = add(sa.x.t, mul(e, kFixPart));
            break;
        }
    }
    // Damping, then the sub-steps: gravity, one Gauss-Seidel pass over the
    // constraints in the world, the velocity caps, the integration [I: Havok's
    // solver steps].
    for (size_t i = 0; i < bodies_.size(); ++i) {
        const Body& b = bodies_[i];
        if (!b.dynamic) continue;
        s.b[i].v = mul(s.b[i].v, std::max(0.0f, 1.0f - b.linDamp * dt));
        s.b[i].w = mul(s.b[i].w, std::max(0.0f, 1.0f - b.angDamp * dt));
    }
    for (int n = 0; n < kSubSteps; ++n) {
        for (size_t i = 0; i < bodies_.size(); ++i)
            if (bodies_[i].dynamic) s.b[i].v = add(s.b[i].v, mul(gravity, h));
        // The contacts before the joints: where the two fight (a wrist
        // fringe squeezed between the forearm it hangs from and the hip) the
        // joint has the last word and the piece sinks a little, instead of
        // being spun out every sub-step (chartest's jump check).
        if (!noContacts_) contacts(s.b, h);
        for (const Con& c : cons_)
            if (c.active) solve(s.b, c, h);
        for (size_t i = 0; i < bodies_.size(); ++i) {
            const Body& b = bodies_[i];
            BodyState& st = s.b[i];
            if (b.dynamic) {
                const float lv = len(st.v), av = len(st.w);
                if (lv > b.maxLin) st.v = mul(st.v, b.maxLin / lv);
                if (av > b.maxAng) st.w = mul(st.w, b.maxAng / av);
            }
            const Vec com = add(add(st.x.t, bandanim::qrot(st.x.q, b.com)), mul(st.v, h));
            st.x.q = integrate(st.x.q, st.w, h);
            st.x.t = sub(com, bandanim::qrot(st.x.q, b.com));
        }
    }
}

void AccessorySim::pose(const State& s, std::vector<Mat34>& world) const {
    // The ragdoll's pose mapped to the skeleton; the accessory bones take its
    // local transforms under their (current) animated parents, their
    // descendants follow [C 823FFC28: mapPose, then model-to-local].
    const std::vector<Mat34> anim = world;
    std::vector<char> moved(world.size(), 0);
    const Rt toModel = rtInv(frame_);
    auto ragModel = [&](int bone) -> Mat34 {
        const int bi = bone >= 0 && size_t(bone) < bodyOf_.size() ? bodyOf_[size_t(bone)] : -1;
        return bi >= 0 ? matOf(rtMul(toModel, rtMul(s.b[size_t(bi)].x, bodies_[size_t(bi)].boneFromBody))) : anim[size_t(bone)];
    };
    for (size_t b = 0; b < world.size(); ++b) {
        const int p = b < parent_.size() ? parent_[b] : -1;
        const bool hasParent = p >= 0 && size_t(p) < b;
        const int bi = b < bodyOf_.size() ? bodyOf_[b] : -1;
        if (bi >= 0 && bodies_[size_t(bi)].dynamic) {
            const Mat34 m = ragModel(int(b));
            world[b] = hasParent ? bandanim::mmul(world[size_t(p)], bandanim::mmul(inverse(ragModel(p)), m)) : m;
            moved[b] = 1;
        } else if (hasParent && moved[size_t(p)]) {
            world[b] = bandanim::mmul(world[size_t(p)], bandanim::mmul(inverse(anim[size_t(p)]), anim[b]));
            moved[b] = 1;
        }
    }
}

// ragdoll_markforreset [research r14 3]: a reset counter of 2 frames
// (interleave_animations = 0 [data]); while it runs, each frame snaps every
// body, accessories included, to the animated pose with zero velocity in
// place of the keyframing. The frames of a reset at r: the first frame at or
// after r, and the next.
bool AccessorySim::resetting(int64_t step, const std::vector<double>* resets) {
    if (!resets) return false;
    for (auto it = resets->rbegin(); it != resets->rend(); ++it) {
        const int64_t first = int64_t(std::ceil(*it / frameMs() - 1e-9));
        if (step >= first && step < first + 2) return true;
        if (first + 2 <= step - 240) break;  // older resets are long over
    }
    return false;
}

void AccessorySim::apply(double ms, std::vector<Mat34>& world, const std::function<void(double, std::vector<Mat34>&)>& animate,
                         const Vec& gravityModel, const std::vector<double>* resets, const Mat34* root) {
    if (!dynamic_) return;
    // The simulation's world [research r15 b]: the object's rotation and
    // translation (scale dropped: GH3 places the ragdoll at scale 1); its
    // frame-to-frame motion reaches the keyframed bodies as velocity. A jump
    // (Band_MoveToNode, obj_rotate at once) carries the bodies with the
    // object instead [I: no fling across a teleport].
    const Rt frame = root ? rtOfMat(*root) : Rt{{0, 0, 0, 1}, {0, 0, 0}};
    if (framed_) {
        const Rt delta = rtMul(frame, rtInv(frame_));
        const float turn = 2.0f * std::acos(std::min(1.0f, std::fabs(delta.q.w)));
        if (len(sub(frame.t, frame_.t)) > kJumpDistance || turn > kJumpAngle) {
            auto carry = [&](State& st) {
                for (BodyState& b : st.b) b = {rtMul(delta, b.x), bandanim::qrot(delta.q, b.v), bandanim::qrot(delta.q, b.w)};
            };
            carry(cur_);
            for (State& h : history_) carry(h);
        }
    }
    frame_ = frame, framed_ = true;
    const Vec gravity = bandanim::qrot(frame_.q, gravityModel);  // the world's (0, -9.8, 0)
    // The pose read at a frame is the one before that frame's step [C 823FE140:
    // keyframe, read, then the world steps]: the state after step k - 1 at
    // step k's time. Between two step times the shown pose is interpolated
    // from the states after k - 1 and k [I: GH3 steps once per 60 Hz frame,
    // so it never shows a step held; a frame here (any refresh rate, frame
    // times that jitter around 16.7 ms) took the newest step's state as is,
    // and the accessories held a step for two frames then jumped two: the
    // hair / chains stuttered while the body moved smoothly, GD06-104].
    const double pos = ms / frameMs();
    const int64_t want = int64_t(std::floor(pos));  // the newest step whose time is not after ms
    const float frac = float(pos - std::floor(pos));
    std::vector<Mat34> w;
    auto restart = [&](int64_t s) {
        // ragdoll setPoseModelSpace: every body at the animated pose, at rest [C 823FE8C8 / 826BCEE0].
        w.clear();
        animate(double(s) * frameMs(), w);
        std::vector<Rt> tgt;
        targets(w, tgt);
        cur_.step = s;
        cur_.b.assign(bodies_.size(), {});
        for (size_t i = 0; i < bodies_.size(); ++i) cur_.b[i].x = tgt[i];
        history_.clear();
        history_.push_back(cur_);
        started_ = true;
    };
    if (!started_ || want > cur_.step + 120 || want - 1 < history_.front().step) restart(want - 1);
    while (cur_.step < want) {
        ++cur_.step;
        w.clear();
        animate(double(cur_.step) * frameMs(), w);
        static const bool noReset = SDL_getenv("GD06_RAGDOLL_NORESET") != nullptr;  // development aid
        if (!noReset && resetting(cur_.step, resets)) {
            // The snap, then the frame's step from it [I: our state after step
            // k is shown at frame k + 1, so the snapped pose shows one step on].
            std::vector<Rt> tgt;
            targets(w, tgt);
            for (size_t i = 0; i < bodies_.size(); ++i) cur_.b[i] = {tgt[i], {0, 0, 0}, {0, 0, 0}};
        }
        step(cur_, w, gravity);
        if (cur_.step % 60 == 0 && SDL_getenv("GD06_RAGDOLL_LOG")) {
            // Development aid: the worst pivot gap of the constraints in the world,
            // the fastest accessory body, the largest swing off the animation.
            std::vector<Rt> tgt;
            targets(w, tgt);
            float gap = 0, vmax = 0, wmax = 0, swing = 0;
            for (const Con& c : cons_) {
                if (!c.active) continue;
                const BodyState &sa = cur_.b[size_t(c.a)], &sb = cur_.b[size_t(c.b)];
                gap = std::max(gap, len(sub(add(sa.x.t, bandanim::qrot(sa.x.q, c.fa.t)), add(sb.x.t, bandanim::qrot(sb.x.q, c.fb.t)))));
            }
            for (size_t i = 0; i < bodies_.size(); ++i) {
                if (!bodies_[i].dynamic) continue;
                vmax = std::max(vmax, len(cur_.b[i].v)), wmax = std::max(wmax, len(cur_.b[i].w));
                const float d = std::fabs(bandanim::qmul(cur_.b[i].x.q, bandanim::qconj(tgt[i].q)).w);
                swing = std::max(swing, 2.0f * std::acos(std::min(1.0f, d)));
            }
            int who = -1, into = -1;
            const float ov = worstOverlap(cur_.b, who, into);
            SDL_Log("ragdoll step %lld: gap %.4f m, |v| %.2f m/s, |w| %.2f rad/s, swing %.1f deg, overlap %.4f m (%s into %s)",
                    static_cast<long long>(cur_.step), gap, vmax, wmax, swing * 57.29578f, ov, who >= 0 ? bodies_[size_t(who)].name.c_str() : "-",
                    into >= 0 ? bodies_[size_t(into)].name.c_str() : "-");
        }
        if (static const bool trace = SDL_getenv("GD06_RAGDOLL_TRACE") != nullptr; trace)
            for (size_t i = 0; i < bodies_.size(); ++i)
                if (bodies_[i].dynamic && len(cur_.b[i].v) > 1.0f)
                    SDL_Log("ragdoll trace step %lld: %s |v| %.2f m/s |w| %.2f", static_cast<long long>(cur_.step), bodies_[i].name.c_str(),
                            len(cur_.b[i].v), len(cur_.b[i].w));
        history_.push_back(cur_);
        while (history_.size() > kHistory) history_.pop_front();
    }
    const State *a = nullptr, *b = nullptr;
    for (const State& h : history_) {
        if (h.step == want - 1) a = &h;
        if (h.step == want) b = &h;
    }
    if (!b) b = &cur_;
    if (!a || frac <= 0.0f) {
        pose(*(a ? a : b), world);
        return;
    }
    State mix;
    mix.step = a->step;
    mix.b.resize(a->b.size());
    for (size_t i = 0; i < a->b.size(); ++i) {
        const Rt &x0 = a->b[i].x, &x1 = b->b[i].x;
        mix.b[i].x = {bandanim::nlerp(x0.q, x1.q, frac), add(x0.t, mul(sub(x1.t, x0.t), frac))};
    }
    pose(mix, world);
}
