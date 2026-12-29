// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "char/deform.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include <SDL3/SDL.h>
#include <cstdio>
#include <cstring>
#include <vector>

#include "char/character.h"
#include "char/clip.h"
#include "char/rig.h"
#include "char/char_objects.h"
#include "char/skeleton.h"
#include "scene/objects.h"

namespace chr {

namespace {

struct Pt {
    float x, y;
};
constexpr Pt kPoints[5] = {{0.5f, 0.5f}, {1, 1}, {1, 0}, {0, 1}, {0, 0}};
constexpr int kTris[4][3] = {{0, 2, 1}, {0, 1, 3}, {0, 3, 4}, {0, 4, 2}};

}  // namespace

float deformFrameWeight(float weight, float height, int frame) {
    const Pt p{weight, height};
    for (const auto& t : kTris) {
        // Inside: every edge's cross product of one sign (<= 0 counts as -1).
        int sign = 0;
        bool inside = true;
        for (int e = 0; e < 3 && inside; ++e) {
            const Pt a = kPoints[t[e]], b = kPoints[t[(e + 1) % 3]];
            const float cross = (b.y - a.y) * (p.x - a.x) - (p.y - a.y) * (b.x - a.x);
            const int s = cross <= 0 ? -1 : 1;
            if (e > 0 && s != sign) inside = false;
            sign = s;
        }
        if (!inside) continue;
        // Barycentric weights: the right angle at vertex 0.
        float w[3];
        for (int k = 1; k < 3; ++k) {
            const Pt v = kPoints[t[k]], o = kPoints[t[0]];
            const float ex = o.x - v.x, ey = o.y - v.y;
            const float tk = ((p.x - v.x) * ex + (p.y - v.y) * ey) / (ex * ex + ey * ey);
            w[k] = 1 - std::fabs(tk);
        }
        w[0] = 1 - w[1] - w[2];
        for (int k = 0; k < 3; ++k)
            if (t[k] == frame) return w[k];
        return 0;
    }
    return -1;
}

const scene::CharClipSamples* deformClip(Character& c) {
    const scene::CharClipSamples* clip = nullptr;
    c.forEachObject([&](scene::Object& o) {
        if (clip || o.name != "deform" || !o.dir) return;
        if (const auto* s = o.as<scene::CharClipSamples>()) clip = s;
    });
    return clip;
}

namespace {

// C61 (GD08-092): a MeshDeform record (kept raw by the scene loader) [C
// data: the disc's 86 records of the rocker maker's characters all read
// to their end this way]: u32 revision (0), the object header (revision
// 2, type "", no props, note ""), the mesh's name, u32 vertices, u32
// bones, a weight per vertex and bone (each vertex's sum 1), then per
// bone its name, its offset (mesh space -> the bone's bind space) and that
// offset's inverse (the bone's bind in mesh space), then an identity
// transform. The bones are the outfit's exo_* girth bones (the eyebrows:
// exo_head and the brow bones).
struct MeshDeformRec {
    std::string mesh;
    uint32_t nVerts = 0;
    std::vector<std::string> bones;
    std::vector<float> weights;  // nVerts x bones
    std::vector<scene::Xfm> offset, rest;
    scene::Xfm meshXfm;        // the mesh transform M (identity: skipped)
    bool meshIdentity = true;
};

bool readMeshDeform(const scene::Object& o, MeshDeformRec& r) {
    const auto& d = o.record;
    size_t p = 0;
    auto u32 = [&](uint32_t& v) {
        if (p + 4 > d.size()) return false;
        v = o.bigEndian ? (uint32_t(d[p]) << 24 | uint32_t(d[p + 1]) << 16 | uint32_t(d[p + 2]) << 8 | uint32_t(d[p + 3]))
                        : (uint32_t(d[p + 3]) << 24 | uint32_t(d[p + 2]) << 16 | uint32_t(d[p + 1]) << 8 | uint32_t(d[p]));
        return p += 4, true;
    };
    auto f32 = [&](float& f) {
        uint32_t v;
        if (!u32(v)) return false;
        std::memcpy(&f, &v, 4);
        return true;
    };
    auto str = [&](std::string& out) {
        uint32_t n;
        if (!u32(n) || p + n > d.size()) return false;
        out.assign(reinterpret_cast<const char*>(d.data() + p), n);
        return p += n, true;
    };
    auto xfm = [&](scene::Xfm& x) {
        for (float& f : x.rot)
            if (!f32(f)) return false;
        for (float& f : x.pos)
            if (!f32(f)) return false;
        return true;
    };
    uint32_t rev, hrev, nb;
    std::string type, note;
    if (!u32(rev) || rev != 0 || !u32(hrev) || !str(type) || p >= d.size() || d[p++] != 0) return false;
    if (hrev > 0 && !str(note)) return false;
    if (!str(r.mesh) || !u32(r.nVerts) || !u32(nb) || nb > 256 || r.nVerts > 200000) return false;
    r.weights.resize(size_t(r.nVerts) * nb);
    for (float& w : r.weights)
        if (!f32(w)) return false;
    r.bones.resize(nb), r.offset.resize(nb), r.rest.resize(nb);
    for (uint32_t b = 0; b < nb; ++b)
        if (!str(r.bones[b]) || !xfm(r.offset[b]) || !xfm(r.rest[b])) return false;
    if (!xfm(r.meshXfm) || p != d.size()) return false;
    for (int i = 0; i < 9; ++i)
        if (std::fabs(r.meshXfm.rot[size_t(i)] - (i % 4 == 0 ? 1.0f : 0.0f)) > 1e-6f) r.meshIdentity = false;
    for (float f : r.meshXfm.pos)
        if (std::fabs(f) > 1e-6f) r.meshIdentity = false;
    return true;
}

}  // namespace

int applyDeform(Character& c, float weight, float height) {
    const scene::CharClipSamples* clip = deformClip(c);
    if (!clip) return 0;
    weight = std::clamp(weight, 0.0f, 1.0f), height = std::clamp(height, 0.0f, 1.0f);
    Bones b;
    b.addChannelsOf(clip->full);
    b.addChannelsOf(clip->one);
    for (int i = 0; i < 5; ++i)
        if (const float w = deformFrameWeight(weight, height, i); w > 0) b.scaleAdd(*clip, w, float(i), 0);
    Skeleton& sk = c.skeleton();
    auto boneOf = [&](const std::string& ch) {
        const std::string base = ch.substr(0, ch.rfind('.'));
        const int i = sk.find(base + ".trans");
        return i >= 0 ? i : sk.find(base + ".mesh");
    };
    int n = 0;
    // C47 development aid: GD08_DEFORMLOG=1 lists the clip's channels.
    if (SDL_getenv("GD08_DEFORMLOG")) {
        std::string s;
        for (const Bones::Channel& ch : b.channels()) s += " " + ch.name + (boneOf(ch.name) < 0 ? "(-)" : "");
        SDL_Log("deform %s (%.2f, %.2f):%s", c.name().c_str(), double(weight), double(height), s.c_str());
        // C56: each sample's left arm (|forearm pos| = upper arm b, |hand
        // pos| = forearm a), its weight here, the skeleton's before.
        auto armLen = [](const Bones& x, const char* n) {
            const int i = x.find(n);
            if (i < 0) return -1.0f;
            const auto& v = x.channels()[size_t(i)].v;
            return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        };
        for (int f = 0; f < 5; ++f) {
            Bones one;
            one.addChannelsOf(clip->full);
            one.addChannelsOf(clip->one);
            one.scaleAdd(*clip, 1, float(f), 0);
            SDL_Log("deform %s sample %d (w %.3f): L upper arm b %.3f fore arm a %.3f, R b %.3f a %.3f", c.name().c_str(), f, double(deformFrameWeight(weight, height, f)),
                    double(armLen(one, "bone_L-foreArm.pos")), double(armLen(one, "bone_L-hand.pos")), double(armLen(one, "bone_R-foreArm.pos")),
                    double(armLen(one, "bone_R-hand.pos")));
        }
        auto skLen = [&](const char* n) {
            const int i = c.skeleton().find(n);
            return i >= 0 ? std::sqrt(c.skeleton().local(i).pos[0] * c.skeleton().local(i).pos[0] + c.skeleton().local(i).pos[1] * c.skeleton().local(i).pos[1] +
                                      c.skeleton().local(i).pos[2] * c.skeleton().local(i).pos[2])
                          : -1.0f;
        };
        // rules6 §5.3: the upper arms' girth after the blend (e.g. male
        // contestant_number_one (0.25, 0.0): 0.903).
        for (const char* gn : {"exo_L-upperarm.scale", "exo_L-upperTwist1.scale", "exo_L-upperTwist2.scale", "exo_L-shoulder.scale"})
            if (const int gi = b.find(gn); gi >= 0)
                SDL_Log("deform %s girth %s %.3f %.3f %.3f", c.name().c_str(), gn, double(b.channels()[size_t(gi)].v[0]), double(b.channels()[size_t(gi)].v[1]),
                        double(b.channels()[size_t(gi)].v[2]));
        SDL_Log("deform %s before: L upper arm b %.3f fore arm a %.3f; blended b %.3f a %.3f", c.name().c_str(), double(skLen("bone_L-foreArm.mesh")),
                double(skLen("bone_L-hand.mesh")), double(armLen(b, "bone_L-foreArm.pos")), double(armLen(b, "bone_L-hand.pos")));
    }
    // C61 development aid: GD08_MESHDEFORM_DUMP=<dir> writes the character's
    // MeshDeform records (kept raw) to <dir>/<object>.bin.
    if (const char* dir = SDL_getenv("GD08_MESHDEFORM_DUMP"))
        c.forEachObject([&](scene::Object& o) {
            if (o.cls != "MeshDeform") return;
            const std::string path = std::string(dir) + "/" + o.name + ".bin";
            if (FILE* f = std::fopen(path.c_str(), "wb")) std::fwrite(o.record.data(), 1, o.record.size(), f), std::fclose(f);
        });
    // The bind before the deform (the MeshDeform bake below).
    std::vector<scene::Xfm> before(size_t(sk.size()));
    for (int i = 0; i < sk.size(); ++i) before[size_t(i)] = sk.bind(i);
    // Each CharIKScale keeps its dest's local z (spec section 3) [C].
    c.rig().deformBefore();
    // PoseMeshes (RB 0x823630F0) [C]: positions, rotations, then scales.
    for (const Bones::Channel& ch : b.channels()) {
        const int i = boneOf(ch.name);
        if (i < 0) continue;
        scene::Xfm x = sk.local(i);
        if (ch.type == scene::CharBonesSamples::kPos) {
            x.pos = {ch.v[0], ch.v[1], ch.v[2]};
        } else if (ch.type == scene::CharBonesSamples::kQuat) {
            scene::Quat q{ch.v[0], ch.v[1], ch.v[2], ch.v[3]};
            const float l = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
            if (l <= 1e-12f) continue;
            for (float& v : q) v /= l;
            scene::quatToRot(q, x.rot);
        } else {
            continue;
        }
        sk.setLocal(i, x), ++n;
    }
    for (const Bones::Channel& ch : b.channels()) {
        const int i = boneOf(ch.name);
        if (i < 0 || ch.type != scene::CharBonesSamples::kScale) continue;
        scene::Xfm x = sk.local(i);
        for (int r = 0; r < 3; ++r) {
            float* row = &x.rot[size_t(r * 3)];
            const float l = std::sqrt(row[0] * row[0] + row[1] * row[1] + row[2] * row[2]);
            if (l > 1e-12f)
                for (int k = 0; k < 3; ++k) row[k] *= ch.v[r] / l;
        }
        sk.setLocal(i, x), ++n;
    }
    // The deformed pose is the bones' rest from now on (the IK measures
    // its lengths from it: CharIKHand measure_lengths RB 0x8232E150).
    for (const Bones::Channel& ch : b.channels())
        if (const int i = boneOf(ch.name); i >= 0) sk.setBind(i, sk.local(i));
    // Each CharIKScale takes the ratio and each CharIKHand recomputes its
    // arm lengths from the deformed pose (docs/spec/gd08_char_ik.md section 3) [C].
    c.rig().deformAfter();
    // C61 (GD08-092): the outfit meshes' girth. Each MeshDeform moves its
    // mesh's vertices by its exo_* bones, weighted per vertex [C data: the
    // record]: a bone's change is its new local transform against the one
    // before the deform, through the chain of exo bones above it (a bone_*
    // parent kept as it was: the meshes' own skinning moves the limbs) [I:
    // RB's bake routine is not read], taken into the mesh's space through
    // the record's offset and rest. Before: never applied, the maker's
    // default rocker (weight 1.0, height 1.0) had the limbs' lengths but a
    // neutral build, thin against the original's (round5/tour 10).
    // GD08_MESHDEFORM_LEGACY=1: not applied.
    static const bool meshLegacy = SDL_getenv("GD08_MESHDEFORM_LEGACY") != nullptr;
    // C63 (docs/spec/gd08_venue_light.md D.2, D.3) [C]: D = A . Chain_now
    // . B with the record's B as stored (B = (A . Chain_bind)^-1 on the
    // disc), M after the blend when it is not identity, the normals through
    // two tangents. Before (C61): A . (Chain_now . Chain_bind^-1) . B, the
    // bind chain removed twice (exo_spine1's z scale 1.165, the shoulders',
    // neck's, ankles' and boots' offsets: girth lost where shirts and
    // jackets weight to them). GD08_MESHDEFORM_BAKE_LEGACY=1: C61's bake.
    static const bool bakeLegacy = SDL_getenv("GD08_MESHDEFORM_BAKE_LEGACY") != nullptr;
    if (!meshLegacy) {
        auto isExo = [&](int i) { return i >= 0 && sk.name(i).rfind("exo_", 0) == 0; };
        // The bone's transform relative to its first non-exo ancestor, with
        // the given locals.
        auto chain = [&](int i, bool after) {
            scene::Xfm x = after ? sk.local(i) : before[size_t(i)];
            for (int q = sk.parent(i); isExo(q); q = sk.parent(q)) x = scene::compose(x, after ? sk.local(q) : before[size_t(q)]);
            return x;
        };
        int meshes = 0, verts = 0, skipped = 0;
        c.forEachObject([&](scene::Object& o) {
            if (o.cls != "MeshDeform") return;
            MeshDeformRec rec;
            if (!readMeshDeform(o, rec)) return void(++skipped);
            scene::Mesh* mesh = nullptr;
            c.forEachObject([&](scene::Object& m) {
                if (!mesh && m.name == rec.mesh && m.dir == o.dir) mesh = m.as<scene::Mesh>();
            });
            if (!mesh || mesh->verts.size() != rec.nVerts) return void(++skipped);
            const size_t nb = rec.bones.size();
            std::vector<scene::Xfm> m(nb);
            bool any = false;
            for (size_t b = 0; b < nb; ++b) {
                const int i = sk.find(rec.bones[b]);
                if (i < 0) continue;  // identity
                if (SDL_getenv("GD08_DEFORMLOG")) {
                    auto dev = [](const scene::Xfm& x) {
                        float e = 0;
                        for (int k = 0; k < 9; ++k) e = std::max(e, std::fabs(x.rot[size_t(k)] - (k % 4 == 0 ? 1.0f : 0.0f)));
                        for (float f : x.pos) e = std::max(e, std::fabs(f));
                        return e;
                    };
                    const scene::Xfm idB = scene::compose(scene::compose(rec.offset[b], chain(i, false)), rec.rest[b]);
                    const scene::Xfm idN = scene::compose(scene::compose(rec.offset[b], chain(i, true)), rec.rest[b]);
                    const scene::Xfm cn = chain(i, true), cb = chain(i, false);
                    auto rl = [](const scene::Xfm& x, int r) {
                        return std::sqrt(x.rot[size_t(r * 3)] * x.rot[size_t(r * 3)] + x.rot[size_t(r * 3 + 1)] * x.rot[size_t(r * 3 + 1)] + x.rot[size_t(r * 3 + 2)] * x.rot[size_t(r * 3 + 2)]);
                    };
                    SDL_Log("meshdeform %s %s bone %s parent %s: |A.Cbind.B - I| %.4f, |A.Cnow.B - I| %.4f; chain scale now %.3f %.3f %.3f pos %.2f %.2f %.2f, bind %.3f %.3f %.3f pos %.2f %.2f %.2f",
                            c.name().c_str(), rec.mesh.c_str(), rec.bones[b].c_str(), sk.parent(i) >= 0 ? sk.name(sk.parent(i)).c_str() : "-", double(dev(idB)),
                            double(dev(idN)), double(rl(cn, 0)), double(rl(cn, 1)), double(rl(cn, 2)), double(cn.pos[0]), double(cn.pos[1]), double(cn.pos[2]),
                            double(rl(cb, 0)), double(rl(cb, 1)), double(rl(cb, 2)), double(cb.pos[0]), double(cb.pos[1]), double(cb.pos[2]));
                }
                if (bakeLegacy) {
                    // C61: offset, then the bone's change in its own space, then its rest.
                    const scene::Xfm d = scene::compose(chain(i, true), inverse(chain(i, false)));
                    m[b] = scene::compose(scene::compose(rec.offset[b], d), rec.rest[b]);
                } else if (isExo(i)) {
                    m[b] = scene::compose(scene::compose(rec.offset[b], chain(i, true)), rec.rest[b]);
                } else {
                    // A non-exo bone (the face's bone_*-brow*, bone_jaw...: the
                    // eyebrows' and heads' records) has an empty exo chain:
                    // A . B, identity on the disc [C data: |A.B - I| = 0 where
                    // A . local . B is 65-106 off] [I: the walk starts at the
                    // bone itself].
                    m[b] = scene::compose(rec.offset[b], rec.rest[b]);
                }
                any = true;
            }
            if (!any) return;
            auto xform = [](const scene::Xfm& x, const float* in, float* out, bool point) {
                for (int k = 0; k < 3; ++k)
                    out[k] = in[0] * x.rot[size_t(k)] + in[1] * x.rot[size_t(3 + k)] + in[2] * x.rot[size_t(6 + k)] + (point ? x.pos[size_t(k)] : 0.0f);
            };
            for (size_t v = 0; v < rec.nVerts; ++v) {
                scene::MeshVertex& vx = mesh->verts[v];
                // The blended transform (sum of w_i D_i), then M.
                scene::Xfm bx;
                bx.rot.fill(0), bx.pos = {0, 0, 0};
                for (size_t b = 0; b < nb; ++b) {
                    const float w = rec.weights[v * nb + b];
                    if (w == 0) continue;
                    for (size_t k = 0; k < 9; ++k) bx.rot[k] += w * m[b].rot[k];
                    for (size_t k = 0; k < 3; ++k) bx.pos[k] += w * m[b].pos[k];
                }
                if (!rec.meshIdentity) bx = scene::compose(bx, rec.meshXfm);
                float pp[3], nn[3];
                xform(bx, vx.pos, pp, true);
                if (bakeLegacy) {
                    xform(bx, vx.normal, nn, false);
                } else {
                    // Two tangents perpendicular to the normal through the
                    // blended 3x3, their cross product [C, spec D.2].
                    const float* n = vx.normal;
                    float t0[3] = {0, 0, 0}, t1[3], a[3], c[3];
                    const int ax = std::fabs(n[0]) < 0.6f ? 0 : std::fabs(n[1]) < 0.6f ? 1 : 2;
                    t0[ax] = 1;
                    t1[0] = n[1] * t0[2] - n[2] * t0[1], t1[1] = n[2] * t0[0] - n[0] * t0[2], t1[2] = n[0] * t0[1] - n[1] * t0[0];
                    t0[0] = t1[1] * n[2] - t1[2] * n[1], t0[1] = t1[2] * n[0] - t1[0] * n[2], t0[2] = t1[0] * n[1] - t1[1] * n[0];
                    // (t1 x n ... ) keeps t0 x t1 along n: t0 = t1 x n, so t0 x t1 = n |t1|^2.
                    xform(bx, t0, a, false), xform(bx, t1, c, false);
                    nn[0] = a[1] * c[2] - a[2] * c[1], nn[1] = a[2] * c[0] - a[0] * c[2], nn[2] = a[0] * c[1] - a[1] * c[0];
                }
                const float nl = std::sqrt(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]);
                for (int k = 0; k < 3; ++k) vx.pos[k] = pp[k];
                if (nl > 1e-6f)
                    for (int k = 0; k < 3; ++k) vx.normal[k] = nn[k] / nl;
            }
            ++meshes, verts += int(rec.nVerts);
        });
        if (SDL_getenv("GD08_DEFORMLOG")) SDL_Log("deform %s: mesh deform %d meshes, %d vertices, %d skipped", c.name().c_str(), meshes, verts, skipped);
    }
    return n;
}

}  // namespace chr
