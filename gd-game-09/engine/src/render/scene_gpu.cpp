// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/scene_gpu.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <set>
#include <cmath>

#include "render/image_enhance.h"
#include "render/texture_codec.h"
#include "scene/milo.h"
#include "scene/ui_objects.h"
#include "scene/world_objects.h"

namespace gfx {

Mat4 toMat4(const scene::Xfm& x) { return Mat4::fromRnd(x.rot.data(), x.pos.data()); }

const scene::Trans* transOf(const scene::Object* o) {
    if (!o) return nullptr;
    if (auto* m = o->as<scene::Mesh>()) return &m->trans;
    if (auto* t = o->as<scene::TransObj>()) return &t->trans;
    if (auto* g = o->as<scene::Group>()) return &g->trans;
    if (auto* c = o->as<scene::Cam>()) return &c->trans;
    if (auto* l = o->as<scene::Light>()) return &l->trans;
    if (auto* p = o->as<scene::ParticleSys>()) return &p->trans;
    if (auto* t = o->as<scene::Text>()) return &t->trans;
    if (auto* d = o->as<scene::DirObj>(); d && d->hasRnd) return &d->rnd.trans;
    if (auto* u = o->as<scene::UIComponent>()) return &u->trans;
    if (auto* b = o->as<scene::BandPlacer>()) return &b->trans;
    // The venue's (scene/world_objects.h): spotlights, flares, waypoints.
    if (auto* s = o->as<scene::Spotlight>()) return &s->trans;
    if (auto* f = o->as<scene::Flare>()) return &f->trans;
    if (auto* w = o->as<scene::Waypoint>()) return &w->trans;
    return nullptr;
}

const scene::Draw* drawOf(const scene::Object* o) {
    if (!o) return nullptr;
    if (auto* m = o->as<scene::Mesh>()) return &m->draw;
    if (auto* g = o->as<scene::Group>()) return &g->draw;
    if (auto* p = o->as<scene::ParticleSys>()) return &p->draw;
    if (auto* t = o->as<scene::Text>()) return &t->draw;
    if (auto* w = o->as<scene::TrackWidget>()) return &w->draw;
    if (auto* d = o->as<scene::DirObj>(); d && d->hasRnd) return &d->rnd.draw;
    if (auto* u = o->as<scene::UIComponent>()) return &u->draw;
    if (auto* m = o->as<scene::ScreenMask>()) return &m->draw;
    if (auto* b = o->as<scene::BandPlacer>()) return &b->draw;
    if (auto* c = o->as<scene::WorldCrowd>()) return &c->draw;
    if (auto* s = o->as<scene::Spotlight>()) return &s->draw;
    if (auto* f = o->as<scene::Flare>()) return &f->draw;
    if (auto* w = o->as<scene::Waypoint>()) return &w->draw;
    return nullptr;
}

// ---- ScenePose ----------------------------------------------------------

namespace {

// Rows of a row-vector rotation scaled by s (Harmonix Scale(s, m, m)).
void scaleRows(std::array<float, 9>& m, const std::array<float, 3>& s) {
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) m[size_t(r * 3 + c)] *= s[size_t(r)];
}

void normalizeRows(std::array<float, 9>& m) {
    for (int r = 0; r < 3; ++r) {
        float l = std::sqrt(m[size_t(r * 3)] * m[size_t(r * 3)] + m[size_t(r * 3 + 1)] * m[size_t(r * 3 + 1)] +
                            m[size_t(r * 3 + 2)] * m[size_t(r * 3 + 2)]);
        if (l > 0)
            for (int c = 0; c < 3; ++c) m[size_t(r * 3 + c)] /= l;
    }
}

// Euler angles (radians) to a row-vector rotation: x, then y, then z [I].
std::array<float, 9> eulerRot(const std::array<float, 3>& e) {
    const float cx = std::cos(e[0]), sx = std::sin(e[0]), cy = std::cos(e[1]), sy = std::sin(e[1]);
    const float cz = std::cos(e[2]), sz = std::sin(e[2]);
    scene::Xfm rx, ry, rz;
    rx.rot = {1, 0, 0, 0, cx, sx, 0, -sx, cx};
    ry.rot = {cy, 0, -sy, 0, 1, 0, sy, 0, cy};
    rz.rot = {cz, sz, 0, -sz, cz, 0, 0, 0, 1};
    return scene::compose(scene::compose(rx, ry), rz).rot;
}

template <class A> const A* keysOf(const A& a) {
    if (a.keysOwner.empty() || a.keysOwner == a.name || !a.dir) return &a;
    const A* o = a.dir->template resolve<A>(a.keysOwner);
    return o ? o : &a;
}

}  // namespace

void ScenePose::clear() {
    local_.clear();
    dirXfm_.clear();
    meshMats_.clear();
    mats_.clear();
    showing_.clear();
    meshAnims_.clear();
    animFrames_.clear();
    keyedFrames_.clear();
    envs_.clear();
    lights_.clear();
    texTargets_.clear();
}

void ScenePose::forget(const std::unordered_set<const scene::Object*>& objects) {
    if (objects.empty()) return;
    auto drop = [&](auto& map) {
        for (auto it = map.begin(); it != map.end();) it = objects.count(it->first) ? map.erase(it) : std::next(it);
    };
    drop(local_), drop(mats_), drop(showing_), drop(animFrames_), drop(keyedFrames_), drop(envs_), drop(lights_);
    for (auto it = texTargets_.begin(); it != texTargets_.end();) it = objects.count(it->first) ? texTargets_.erase(it) : std::next(it);
    for (auto it = meshAnims_.begin(); it != meshAnims_.end();)
        it = objects.count(it->first) || objects.count(it->second.anim) ? meshAnims_.erase(it) : std::next(it);
}

const ScenePose::EnvState* ScenePose::env(const scene::Environ* e) const {
    auto it = envs_.find(e);
    return it == envs_.end() ? nullptr : &it->second;
}

const ScenePose::LightState* ScenePose::light(const scene::Light* l) const {
    auto it = lights_.find(l);
    return it == lights_.end() ? nullptr : &it->second;
}

scene::Xfm ScenePose::local(const scene::Object* o) const {
    if (auto it = local_.find(o); it != local_.end()) return it->second;
    const scene::Trans* t = transOf(o);
    return t ? t->local : scene::Xfm{};
}

namespace {

using V = std::array<float, 3>;
V rowOf(const scene::Xfm& x, int r) { return {x.rot[size_t(r * 3)], x.rot[size_t(r * 3 + 1)], x.rot[size_t(r * 3 + 2)]}; }
void setRow(scene::Xfm& x, int r, const V& v) {
    for (size_t i = 0; i < 3; ++i) x.rot[size_t(r) * 3 + i] = v[i];
}
V crossV(const V& a, const V& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
float lenV(const V& a) { return std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); }
V normV(const V& a) {
    const float l = lenV(a);
    return l > 1e-9f ? V{a[0] / l, a[1] / l, a[2] / l} : a;
}

}  // namespace

// The world transform (0x821AF988): constraint 1 LocalRotate keeps the local
// rotation at the parent-carried position, 2 ParentWorld is the parent's, the
// others the local one composed; then 0x821AEC78 against the camera being
// drawn: 3 LookAtTarget (y at the target), 5 BillboardZ (y away from the
// camera about the z kept), 6 BillboardXZ, 7 BillboardXYZ (y away, the
// camera's z), 8 FastBillboardXYZ (the camera's rotation); preserve_scale
// keeps the rows' lengths. 4 ShadowTarget (flattened on (shadow_plane)) has
// no object on the disc's venues [C data].
scene::Xfm ScenePose::world(const scene::Object* o, const scene::Xfm& own) const {
    scene::Xfm x = own;
    const scene::Trans* t = transOf(o);
    // A proxy file's object whose parent is the file's own root (loading.milo's
    // load_icon_guitar: guitar.mesh under "loading") hangs from the directory,
    // so from the object that holds it (RndTransformable's parent is the dir).
    const bool toDir = t && o->dir && !o->dir->proxyRoot.empty() && t->parent == o->dir->proxyRoot;
    if (toDir) {
        if (auto it = dirBase_.find(o->dir); it != dirBase_.end() && it->second && it->second != o) x = scene::compose(own, world(it->second));
        // gd09 C16 (r9 1.3): a dreamscape scene's own file (its root named as
        // the parent) hung from the shot camera.
        else if (auto jt = dirXfm_.find(o->dir); jt != dirXfm_.end() && !SDL_getenv("GD09_SCENECAM_LEGACY")) x = scene::compose(own, jt->second);
    } else if (t && t->parent.empty() && o->dir && !dirBase_.empty())
        if (auto it = dirBase_.find(o->dir); it != dirBase_.end() && it->second && it->second != o) x = scene::compose(own, world(it->second));
    // gd09 C16 (r9 1.3): parented to its own dir by name, with a dir
    // transform set (a dreamscape scene hung from the shot camera): that,
    // even when the name also resolves to an object elsewhere (the linked
    // milos). GD09_SCENECAM_LEGACY=1: the resolve first, as before.
    static const bool dirFirstLegacy = SDL_getenv("GD09_SCENECAM_LEGACY") != nullptr;
    bool dirHit = false;
    if (!dirFirstLegacy && t && !t->parent.empty() && o->dir && !toDir && !dirXfm_.empty())
        for (const scene::Directory* d = o->dir; d; d = d->parent)
            if (d->name == t->parent) {
                if (auto it = dirXfm_.find(d); it != dirXfm_.end()) x = scene::compose(own, it->second), dirHit = true;
                break;
            }
    if (t && !t->parent.empty() && o->dir && !toDir && !dirHit) {
        const scene::Object* p = o->dir->resolve(t->parent);
        // Parented to its own directory (not an object of it): a RndDir is
        // a RndTransformable too (RB's RndDir rev 10 keeps one), so the
        // object hangs from the directory's own transform (qp_selsong's
        // RenderDir: turned 9.5 degrees and set back 121; the tour hub's 217
        // to the left) [C data; I: the root directory's world is its local].
        if (!p && t->parent == o->dir->name)
            if (auto it = dirXfm_.find(o->dir); it != dirXfm_.end()) x = scene::compose(own, it->second);

        if (p && p != o && transOf(p)) {
            // A Cam parent in a pose that draws through a camera (the venue's:
            // VenueView sets the shot's camera each frame, setCamParentsFollow) is that camera: what
            // hangs from it follows the shot. RB2's band lights (chars:
            // char_left / char_right / char_rim.lit) hang from default.cam, a
            // rim light behind the subject and key / fill lights about the
            // view [C data: their local transforms; I: the drawn camera is
            // the one they hang from].
            // r67 A2: not a render-to-texture rig's own Cam (setOwnCams).
            const bool followsView = hasCamera_ && camParentsFollow_ && p->as<scene::Cam>() && !ownCams_.count(p);
            if (followsView && SDL_getenv("GD09_ENVLOG")) {
                static std::set<const scene::Object*> seen;
                if (seen.insert(o).second) {
                    std::string path;
                    for (const scene::Directory* d = p->dir; d; d = d->parent) path += "/" + d->name;
                    SDL_Log("pose: %s (%s) follows the view camera through %s (dirs %s)", o->name.c_str(), o->cls.c_str(), p->name.c_str(), path.c_str());
                }
            }
            const scene::Xfm pw = followsView ? camera_ : world(p);
            if (t->constraint == 2) {
                x = pw;
            } else if (t->constraint == 1) {
                x.pos = scene::compose(own, pw).pos;
            } else {
                x = scene::compose(own, pw);
            }
        }
    }
    if (!t || t->constraint < 3 || t->constraint == 4 || !hasCamera_) return x;
    const int c = t->constraint;
    const float sx = lenV(rowOf(x, 0)), sy = lenV(rowOf(x, 1)), sz = lenV(rowOf(x, 2));
    const V pos = x.pos;
    const V cam = camera_.pos;
    V y{pos[0] - cam[0], pos[1] - cam[1], pos[2] - cam[2]};
    if (c == 3) {
        const scene::Object* to = !t->target.empty() && o->dir ? o->dir->resolve(t->target) : nullptr;
        if (!to || !transOf(to)) return x;
        const V tp = world(to).pos;
        y = {tp[0] - pos[0], tp[1] - pos[1], tp[2] - pos[2]};
    }
    if (c == 8) {
        x.rot = camera_.rot;
    } else if (c == 5) {
        const V z = t->preserveScale ? normV(rowOf(x, 2)) : rowOf(x, 2);
        const V xr = normV(crossV(y, z));
        setRow(x, 0, xr), setRow(x, 2, z), setRow(x, 1, crossV(z, xr));
    } else if (c == 6) {
        y = normV(y);
        const V xr = normV(crossV(y, rowOf(x, 2)));
        setRow(x, 0, xr), setRow(x, 1, y), setRow(x, 2, crossV(xr, y));
    } else {  // 3, 7: y, with the z kept or the camera's, made orthonormal (0x8214F7F0)
        const V z0 = c == 7 ? rowOf(camera_, 2) : rowOf(x, 2);
        y = normV(y);
        const V xr = normV(crossV(y, z0));
        setRow(x, 0, xr), setRow(x, 1, y), setRow(x, 2, normV(crossV(xr, y)));
    }
    if (t->preserveScale) {
        const float s[3] = {sx, sy, sz};
        for (int r = 0; r < 3; ++r)
            for (int i = 0; i < 3; ++i) x.rot[size_t(r * 3 + i)] *= s[r];
    }
    return x;
}

const ScenePose::MatState* ScenePose::mat(const scene::Mat* m) const {
    auto it = mats_.find(m);
    return it == mats_.end() ? nullptr : &it->second;
}

bool ScenePose::showing(const scene::Object* o) const {
    if (auto it = showing_.find(o); it != showing_.end()) return it->second;
    const scene::Draw* d = drawOf(o);
    return !d || d->showing;
}

namespace {
// The inline directory an object of `dir` holds (a RndDir as an object), or nullptr.
const scene::Directory* heldDir(const scene::Object* o) {
    if (!o || !o->dir || !o->as<scene::DirObj>()) return nullptr;
    for (const auto& [owner, sub] : o->dir->subdirs)
        if (sub && owner == o->name) return sub.get();
    return nullptr;
}
bool dirAnimatable(const scene::Object& o) {
    return o.as<scene::TransAnim>() || o.as<scene::MatAnim>() || o.as<scene::MeshAnim>() || o.as<scene::LightAnim>() || o.as<scene::EnvAnim>();
}
}  // namespace

float ScenePose::endFrame(const scene::Object* anim) {
    if (!anim) return 0;
    if (auto* t = anim->as<scene::TransAnim>()) {
        const scene::TransAnim* k = keysOf(*t);
        return scene::lastFrame(k->rotKeys, k->transKeys, k->scaleKeys);
    }
    if (auto* m = anim->as<scene::MatAnim>()) {
        const scene::MatAnim* k = keysOf(*m);
        float f = scene::lastFrame(k->colorKeys, k->alphaKeys, k->transKeys, k->scaleKeys, k->rotKeys);
        if (!k->texKeys.empty()) f = std::max(f, k->texKeys.back().frame);
        return f;
    }
    if (auto* f = anim->as<scene::AnimFilter>()) return f->dir && f->dir->resolve(f->anim) ? f->endFrame() : 0.0f;
    if (auto* l = anim->as<scene::LightAnim>()) return scene::lastFrame(keysOf(*l)->colorKeys);
    if (auto* e = anim->as<scene::EnvAnim>()) {
        const scene::EnvAnim* k = keysOf(*e);
        return scene::lastFrame(k->ambientKeys, k->fogColorKeys, k->fogRangeKeys);
    }
    if (auto* g = anim->as<scene::Group>()) {
        float f = 0;
        for (const std::string& n : g->objects)
            if (const scene::Object* o = g->dir ? g->dir->resolve(n) : nullptr; o && o != g) f = std::max(f, endFrame(o));
        return f;
    }
    if (const scene::Directory* d = heldDir(anim)) {
        float f = 0;
        for (const auto& o : d->objects)
            if (dirAnimatable(*o)) f = std::max(f, endFrame(o.get()));
        return f;
    }
    return 0;
}

void ScenePose::setFrame(const scene::Object* anim, float frame) {
    if (!anim) return;
    if (auto* t = anim->as<scene::TransAnim>()) {
        transAnim(*t, frame);
    } else if (auto* m = anim->as<scene::MatAnim>()) {
        matAnim(*m, frame);
    } else if (auto* f = anim->as<scene::AnimFilter>()) {
        if (const scene::Object* a = f->dir ? f->dir->resolve(f->anim) : nullptr; a && a != f) setFrame(a, f->filter(frame, f->animatable.rate == 1 ? 480.0f : f->animatable.rate == 3 ? 1.0f : 30.0f));
    } else if (auto* g = anim->as<scene::Group>()) {
        for (const std::string& n : g->objects)
            if (const scene::Object* o = g->dir ? g->dir->resolve(n) : nullptr; o && o != g) setFrame(o, frame);
    } else if (auto* ma = anim->as<scene::MeshAnim>()) {
        if (const scene::Mesh* m = ma->dir ? ma->dir->resolve<scene::Mesh>(ma->mesh) : nullptr) meshAnims_[m] = {ma, frame};
    } else if (auto* la = anim->as<scene::LightAnim>()) {
        // RndLightAnim::SetFrame [I: GH1's]: the colour keys set the light's colour.
        if (const scene::Light* l = la->dir ? la->dir->resolve<scene::Light>(la->light) : nullptr) {
            std::array<float, 4> c;
            if (scene::sampleLinear(keysOf(*la)->colorKeys, frame, c)) {
                LightState& st = lights_[l];
                st.hasColor = true;
                st.color = c;
            }
        }
    } else if (auto* ea = anim->as<scene::EnvAnim>()) {
        // RndEnvAnim::SetFrame [I: GH1's, plus the fog keys of v2 / v3].
        if (const scene::Environ* e = ea->dir ? ea->dir->resolve<scene::Environ>(ea->environName) : nullptr) {
            const scene::EnvAnim& k = *keysOf(*ea);
            EnvState& st = envs_[e];
            std::array<float, 4> c;
            if (scene::sampleLinear(k.ambientKeys, frame, c)) st.hasAmbient = true, st.ambient = c;
            if (scene::sampleLinear(k.fogColorKeys, frame, c)) st.hasFogColor = true, st.fogColor = c;
            std::array<float, 2> r;
            if (scene::sampleLinear(k.fogRangeKeys, frame, r)) st.hasFogRange = true, st.fogStart = r[0], st.fogEnd = r[1];
        }
    } else if (anim->as<scene::ParticleSys>() || anim->as<scene::ParticleSysAnim>()) {
        animFrames_[anim] = frame;
    } else if (const scene::Directory* d = heldDir(anim)) {
        // RndDir::SetFrame: the directory's anims at the frame [I: which of
        // its objects count as its anims] (loading.milo's band icons, the
        // AnimFilters' load_icon_* targets: MatAnims swapping textures).
        for (const auto& o : d->objects)
            if (dirAnimatable(*o)) setFrame(o.get(), frame);
    }
}

const float* ScenePose::animFrame(const scene::Object* o) const {
    auto it = animFrames_.find(o);
    return it == animFrames_.end() ? nullptr : &it->second;
}

const ScenePose::MeshAnimState* ScenePose::meshAnim(const scene::Mesh* m) const {
    auto it = meshAnims_.find(m);
    return it == meshAnims_.end() ? nullptr : &it->second;
}

std::vector<float> meshAnimVertices(const scene::Mesh& geometry, const scene::MeshAnim& anim, float frame) {
    std::vector<float> v = packVertices(geometry);
    const scene::MeshAnim* k = &anim;
    if (!anim.keysOwner.empty() && anim.keysOwner != anim.name && anim.dir)
        if (auto* o = anim.dir->resolve<scene::MeshAnim>(anim.keysOwner)) k = o;
    const auto& keys = k->pointKeys;
    if (keys.empty()) return v;
    size_t a = 0, b = 0;
    float t = 0;
    if (frame >= keys.back().frame) {
        a = b = keys.size() - 1;
    } else if (frame > keys.front().frame) {
        while (b < keys.size() && keys[b].frame < frame) ++b;
        a = b - 1;
        const float span = keys[b].frame - keys[a].frame;
        t = span > 0 ? (frame - keys[a].frame) / span : 0;
    }
    const size_t n = std::min({geometry.verts.size(), keys[a].values.size(), keys[b].values.size()});
    for (size_t i = 0; i < n; ++i)
        for (int c = 0; c < 3; ++c)
            v[i * 16 + size_t(c)] = keys[a].values[i][size_t(c)] + (keys[b].values[i][size_t(c)] - keys[a].values[i][size_t(c)]) * t;
    return v;
}

// RndTransAnim::SetFrame [I: GH1's order, same fields in GH2; the splines
// [C] 0x821B6B00]: rotation keys
// replace the rotation (scale keys then scale it), scale keys alone rescale
// the normalised rotation, position keys replace the position.
void ScenePose::transAnim(const scene::TransAnim& a, float frame) {
    const scene::Object* target = a.dir ? a.dir->resolve(a.trans) : nullptr;
    if (!target || !transOf(target)) return;
    const scene::TransAnim& k = *keysOf(a);
    scene::Xfm x = local(target);
    std::array<float, 3> s{1, 1, 1};
    const bool hasScale = scene::sampleTrans(k.scaleKeys, frame, k.scaleSpline, s);
    scene::Quat q;
    if (scene::sampleRotation(k.rotKeys, frame, k.rotSlerp, q)) {
        scene::quatToRot(q, x.rot);
        if (hasScale) scaleRows(x.rot, s);
    } else if (hasScale) {
        normalizeRows(x.rot);
        scaleRows(x.rot, s);
    }
    std::array<float, 3> p;
    // repeat_trans: past its keys the move goes on, each span of the keys
    // adding the last key's position less the first's (tracksystem.milo's
    // rig_movement.tnm, 0 -> 100 over frames 0 -> 100, carries the track's
    // rig, surface and cameras along now_y for the whole song; clamped at
    // 100 the rig stopped a second in while the gems kept their song
    // places) [C data: the flag; I: the wrap's exact form].
    float f = frame;
    std::array<float, 3> extra{0, 0, 0};
    if (a.repeatTrans && k.transKeys.size() > 1) {
        const float f0 = k.transKeys.front().frame, f1 = k.transKeys.back().frame;
        if (f1 > f0 && (frame < f0 || frame > f1)) {
            const float n = std::floor((frame - f0) / (f1 - f0));
            f = frame - n * (f1 - f0);
            for (int i = 0; i < 3; ++i) extra[size_t(i)] = n * (k.transKeys.back().v[size_t(i)] - k.transKeys.front().v[size_t(i)]);
        }
    }
    if (scene::sampleTrans(k.transKeys, f, k.transSpline, p)) x.pos = {p[0] + extra[0], p[1] + extra[1], p[2] + extra[2]};  // trans_spline: 0x8226E560
    local_[target] = x;
}

void ScenePose::matAnim(const scene::MatAnim& a, float frame) {
    const scene::Mat* target = a.dir ? a.dir->resolve<scene::Mat>(a.mat) : nullptr;
    if (!target) return;
    const scene::MatAnim& k = *keysOf(a);
    MatState& st = mats_[target];
    std::array<float, 4> c;
    if (scene::sampleLinear(k.colorKeys, frame, c)) {
        st.hasColor = true;
        st.rgb[0] = c[0], st.rgb[1] = c[1], st.rgb[2] = c[2];
    }
    std::array<float, 1> al;
    if (scene::sampleLinear(k.alphaKeys, frame, al)) st.hasAlpha = true, st.alpha = al[0];
    if (!k.transKeys.empty() || !k.scaleKeys.empty() || !k.rotKeys.empty()) {
        scene::Xfm x = st.hasXfm ? st.texXfm : target->texXfm;
        std::array<float, 3> v;
        if (scene::sampleLinear(k.transKeys, frame, v)) x.pos = v;
        if (!k.scaleKeys.empty() || !k.rotKeys.empty()) {
            std::array<float, 3> s{1, 1, 1}, r{0, 0, 0};
            scene::sampleLinear(k.scaleKeys, frame, s);
            scene::sampleLinear(k.rotKeys, frame, r);
            x.rot = eulerRot(r);
            scaleRows(x.rot, s);
        }
        st.hasXfm = true;
        st.texXfm = x;
    }
    if (const scene::TexKey* t = scene::sampleStep(k.texKeys, frame))
        if (auto* tex = a.dir->resolve<scene::Tex>(t->tex)) st.tex = tex;
}

// The texture-coordinate matrix the game uploads (gTexCoord) for a Mat's
// tex_xfm T and tex_gen, from the Mat setup 0x8230A358 [C] (row vectors):
// - 0 None: identity;
// - 1 Xfm / 4 XfmOrigin (0x82300AC0): rows (m0, -m1), (-m4, m5) of T on the
//   mesh uv; Xfm turns about the uv centre: u' = m0 (u - 0.5 - p.x) -
//   m4 (v - 0.5 + p.y) + 0.5, v' = -m1 (u - 0.5 - p.x) + m5 (v - 0.5 + p.y)
//   + 0.5; XfmOrigin adds (p.x, p.y) instead;
// - 5 Environ: T^T then S = x -> 0.5 u, z -> -0.5 v, plus (0.5, 0.5) on the
//   world reflection vector (the camera terms the game multiplies in cancel);
// - 2 Sphere: the same on the world normal [simplified: the game halves the
//   camera's pitch and yaw relative to T first, 0x822695C8];
// - 3 Projected: T^-1 then (x, -z) on the world position.
scene::Xfm texCoordXfm(const scene::Xfm& t, int texGen) {
    scene::Xfm m;
    const auto& r = t.rot;
    switch (texGen) {
    case 1:
    case 4: {
        m.rot = {r[0], -r[1], 0, -r[3], r[4], 0, 0, 0, 1};
        const float px = t.pos[0], py = t.pos[1];
        if (texGen == 1) {
            // RB2's rule (docs/spec/gd09_render_misc.md A.2): the stored
            // matrix centred on (0.5, 0.5), the translation added before it
            // in the input UV space, u' = m00 x - m10 y + 0.5, v' = -m01 x +
            // m11 y + 0.5 with y = v - 0.5 + t.y (the off-diagonal sign flip
            // [I]). C52: x = u - 0.5 - t.x, not the spec's + t.x: no traced
            // material has a t.x (the four zero-translation ones and the
            // band's t.y settle the rest), and the disc's meter wipes say
            // otherwise: star_meter / meter_wipe / indv_player_meter_bar
            // store t.x -0.5 for empty over a texture lit in its left half
            // only, which + t.x would sample lit (a full meter at load).
            // GD09_TEXXFM_SPECX=1: the spec's + t.x.
            static const bool specX = SDL_getenv("GD09_TEXXFM_SPECX") != nullptr;
            const float a = specX ? -0.5f + px : -0.5f - px, b = -0.5f + py;
            m.pos = {r[0] * a - r[3] * b + 0.5f, -r[1] * a + r[4] * b + 0.5f, 0};
        } else {
            m.pos = {px, py, 0};
        }
        break;
    }
    case 2:
    case 5: {
        scene::Xfm tt;
        tt.rot = {r[0], r[3], r[6], r[1], r[4], r[7], r[2], r[5], r[8]};
        scene::Xfm sphere;
        sphere.rot = {0.5f, 0, 0, 0, 0, 1, 0, -0.5f, 0};
        m = scene::compose(tt, sphere);
        m.pos = {0.5f, 0.5f, 0};
        break;
    }
    case 3: {
        // Inverse of T (rotation may be scaled): through the column-vector helper.
        const Mat4 inv = toMat4(t).inverseAffine();
        scene::Xfm ti;
        for (int row = 0; row < 3; ++row)
            for (int c = 0; c < 3; ++c) ti.rot[size_t(row * 3 + c)] = inv.at(c, row);
        ti.pos = {inv.at(0, 3), inv.at(1, 3), inv.at(2, 3)};
        scene::Xfm swap;
        swap.rot = {1, 0, 0, 0, 0, 1, 0, -1, 0};
        m = scene::compose(ti, swap);
        break;
    }
    default: break;
    }
    return m;
}

// ---- SceneCache ---------------------------------------------------------

SceneCache::~SceneCache() {
    for (auto& [tex, id] : textures_)
        if (id) device_.destroyTexture(id);
    for (auto& [cube, id] : cubes_)
        if (id) device_.destroyTexture(id);
    for (BufferId b : buffers_) device_.destroyBuffer(b);
}

bool SceneCache::stale(const scene::Object* o) {
    auto [it, added] = owners_.try_emplace(o, o->uid);
    if (added || it->second == o->uid) return false;
    it->second = o->uid;
    return true;
}

TextureId SceneCache::texture(const scene::Object* owner, const std::string& name) {
    if (name.empty() || !owner || !owner->dir) return {};
    const scene::Tex* t = owner->dir->resolve<scene::Tex>(name);
    // C44: every texture a material names that does not come out as a GPU
    // texture is logged once (name, owning material, its directory chain):
    // a name that resolves to nothing, or a Tex whose bitmap cannot be
    // uploaded. Empty runtime placeholders (render targets, photos: no
    // bitmap and no file) are filled at draw time and only logged with
    // GD09_TEXLOG=1.
    static const bool verbose = SDL_getenv("GD09_TEXLOG") != nullptr;
    auto dirChain = [&] {
        std::string d;
        for (const scene::Directory* p = owner->dir; p && d.size() < 200; p = p->parent) d += (d.empty() ? "" : " < ") + p->name;
        return d;
    };
    static std::set<std::string> seen;
    if (!t) {
        if (seen.insert(owner->name + "|" + name).second)
            SDL_Log("texture miss: %s of %s %s: not found (dir %s)", name.c_str(), owner->cls.c_str(), owner->name.c_str(), dirChain().c_str());
        return {};
    }
    const TextureId id = texture(t);
    if (!id && (verbose || !t->bitmap.empty() || !t->file.empty()) && seen.insert(owner->name + "|" + name).second)
        SDL_Log("texture miss: %s of %s %s: %s (file '%s', ext %d, %dx%d enc %d bpp %d, dir %s)", name.c_str(), owner->cls.c_str(), owner->name.c_str(),
                t->bitmap.empty() ? "no bitmap" : "not uploadable", t->file.c_str(), int(t->useExtPath), t->bitmap.width, t->bitmap.height,
                t->bitmap.encoding, t->bitmap.bpp, dirChain().c_str());
    return id;
}

TextureId SceneCache::texture(const scene::Tex* tex) {
    if (!tex) return {};
    if (auto it = textures_.find(tex); it != textures_.end()) {
        if (!stale(tex)) return it->second;
        if (it->second) device_.destroyTexture(it->second);
        textures_.erase(it);
    }
    stale(tex);
    ++uploads_;
    TextureId id;
    const scene::Bitmap& b = tex->bitmap;
    TexFormat format = TexFormat::RGBA8;
    bool known = true;
    switch (b.format) {
    case scene::Bitmap::Format::DXT1: format = TexFormat::BC1; break;
    case scene::Bitmap::Format::DXT5: format = TexFormat::BC3; break;
    case scene::Bitmap::Format::ATI2: format = TexFormat::BC5; break;
    case scene::Bitmap::Format::RGBA8: format = TexFormat::RGBA8; break;
    default: known = false; break;
    }
    if (!known && !b.empty()) {
        static std::set<std::string> seen;
        if (seen.insert(tex->name).second)
            SDL_Log("texture decode fallback: %s (file '%s'): encoding %d bpp %d %dx%d has no decoder, not drawn", tex->name.c_str(), tex->file.c_str(), b.encoding, b.bpp,
                    b.width, b.height);
    }
    // Development aid: GD09_TEXDUMP=<dir> saves each texture's first level as <name>.bmp.
    if (const char* dump = SDL_getenv("GD09_TEXDUMP"); dump && known && !b.empty()) {
        std::vector<uint8_t> rgba;
        if (decodeToRgba8(format, b.level(0), b.levels[0].size, b.width, b.height, rgba))
            if (SDL_Surface* sf = SDL_CreateSurfaceFrom(b.width, b.height, SDL_PIXELFORMAT_RGBA32, rgba.data(), b.width * 4)) {
                std::string n = tex->name;
                for (char& c : n)
                    if (c == '/' || c == '\\') c = '_';
                SDL_SaveBMP(sf, (std::string(dump) + "/" + n + ".bmp").c_str());
                SDL_DestroySurface(sf);
            }
    }
    std::vector<uint8_t> sharp;
    int sw = b.width, sh = b.height;
    // Enhanced Options > Sharper Text and Sprites (the menus' cache): the
    // texture decoded, upscaled (render/image_enhance.h) and mipmapped anew.
    if (known && !b.empty() && enhance_ && format != TexFormat::BC5 && decodeToRgba8(format, b.level(0), b.levels[0].size, b.width, b.height, sharp) &&
        enhanceImage(sharp, sw, sh)) {
        const std::vector<std::vector<uint8_t>> mips = mipChain(sharp, sw, sh);
        std::vector<TexLevel> levels{{sharp.data(), sharp.size()}};
        for (const auto& m : mips) levels.push_back({m.data(), m.size()});
        std::string error;
        id = device_.createTexture({sw, sh, int(levels.size()), TexFormat::RGBA8, TexKind::Tex2D}, levels.data(), error);
        if (id) ++enhancedTextures_;
    }
    if (!id && known && !b.empty()) {
        std::vector<TexLevel> levels;
        for (size_t i = 0; i < b.levels.size(); ++i) levels.push_back({b.level(i), b.levels[i].size});
        std::string error;
        id = device_.createTexture({b.width, b.height, int(levels.size()), format, TexKind::Tex2D}, levels.data(), error);
        if (!id) SDL_Log("render: texture %s: %s", tex->name.c_str(), error.c_str());
    } else {
        ++skippedTextures_;
    }
    textures_[tex] = id;
    return id;
}

// RndCubeTex (PostLoad 0x82209618): six inline bitmaps of one size and
// format, uploaded as a cube (faces right, left, top, bottom, front, back =
// +x -x +y -y +z -z, Direct3D's order, which OpenGL samples the same way).
TextureId SceneCache::cubeTexture(const scene::CubeTex* cube) {
    if (!cube) return {};
    if (auto it = cubes_.find(cube); it != cubes_.end()) {
        if (!stale(cube)) return it->second;
        if (it->second) device_.destroyTexture(it->second);
        cubes_.erase(it);
    }
    stale(cube);
    TextureId id;
    const scene::Bitmap& f0 = cube->faces[0];
    bool ok = cube->inlineBitmaps && !f0.empty();
    TexFormat format = TexFormat::BC1;
    switch (f0.format) {
    case scene::Bitmap::Format::DXT1: format = TexFormat::BC1; break;
    case scene::Bitmap::Format::DXT5: format = TexFormat::BC3; break;
    default: ok = false; break;
    }
    // Levels down to 4x4 (smaller ones are shorter than a block on the disc).
    int mips = 0;
    for (const auto& l : f0.levels)
        if (l.width >= 4 && l.height >= 4) ++mips;
    for (const auto& f : cube->faces)
        if (f.format != f0.format || f.width != f0.width || f.height != f0.height || int(f.levels.size()) < mips) ok = false;
    if (ok && mips > 0) {
        std::vector<TexLevel> levels;
        for (const auto& f : cube->faces)
            for (int i = 0; i < mips; ++i) levels.push_back({f.level(size_t(i)), f.levels[size_t(i)].size});
        std::string error;
        id = device_.createTexture({f0.width, f0.height, mips, format, TexKind::Cube}, levels.data(), error);
        if (!id) SDL_Log("render: cube texture %s: %s", cube->name.c_str(), error.c_str());
    } else {
        ++skippedTextures_;
    }
    cubes_[cube] = id;
    return id;
}

std::vector<float> packVertices(const scene::Mesh& m) {
    const size_t n = m.verts.size();
    std::vector<Vec3> tan(n), bit(n);
    for (const auto& f : m.faces) {
        if (f[0] >= n || f[1] >= n || f[2] >= n) continue;
        const scene::MeshVertex &a = m.verts[f[0]], &b = m.verts[f[1]], &c = m.verts[f[2]];
        const Vec3 e1{b.pos[0] - a.pos[0], b.pos[1] - a.pos[1], b.pos[2] - a.pos[2]};
        const Vec3 e2{c.pos[0] - a.pos[0], c.pos[1] - a.pos[1], c.pos[2] - a.pos[2]};
        const float du1 = b.uv[0] - a.uv[0], dv1 = b.uv[1] - a.uv[1], du2 = c.uv[0] - a.uv[0], dv2 = c.uv[1] - a.uv[1];
        const float det = du1 * dv2 - du2 * dv1;
        if (std::fabs(det) < 1e-12f) continue;
        const float r = 1.0f / det;
        const Vec3 t = (e1 * dv2 - e2 * dv1) * r, s = (e2 * du1 - e1 * du2) * r;
        for (int k = 0; k < 3; ++k) tan[f[k]] = tan[f[k]] + t, bit[f[k]] = bit[f[k]] + s;
    }
    std::vector<float> out;
    out.reserve(n * 16);
    for (size_t i = 0; i < n; ++i) {
        const scene::MeshVertex& v = m.verts[i];
        const Vec3 nrm{v.normal[0], v.normal[1], v.normal[2]};
        Vec3 t = normalize(tan[i] - nrm * dot(nrm, tan[i]));
        if (dot(t, t) < 0.5f) t = normalize(cross(nrm, std::fabs(nrm.z) < 0.9f ? Vec3{0, 0, 1} : Vec3{1, 0, 0}));
        const float w = dot(cross(nrm, t), bit[i]) < 0 ? -1.0f : 1.0f;
        out.insert(out.end(), {v.pos[0], v.pos[1], v.pos[2], v.normal[0], v.normal[1], v.normal[2], v.color[0], v.color[1],
                               v.color[2], v.color[3], v.uv[0], v.uv[1], t.x, t.y, t.z, w});
    }
    return out;
}

const scene::Mesh* meshGeometry(const scene::Mesh* m) {
    static const bool legacy = SDL_getenv("GD09_GEOMOWNER_LEGACY") != nullptr;
    if (!m || m->geomOwner.empty() || m->geomOwner == m->name || !m->dir) return m;
    if (legacy && !m->verts.empty()) return m;
    auto* owner = m->dir->resolve<scene::Mesh>(m->geomOwner);
    if (!owner || !owner->decoded || owner->verts.empty()) return m;
    return owner;
}

const GpuMesh* SceneCache::mesh(const scene::Mesh* m) {
    if (!m || !m->decoded) return nullptr;
    const scene::Mesh* geom = meshGeometry(m);
    if (auto it = meshes_.find(geom); it != meshes_.end()) {
        if (!stale(geom)) return it->second.get();
        meshes_.erase(it);  // its buffers stay in buffers_ until the cache goes
    }
    stale(geom);
    std::unique_ptr<GpuMesh> g;
    if (!geom->verts.empty() && !geom->faces.empty()) {
        ++uploads_;
        g = std::make_unique<GpuMesh>();
        const std::vector<float> verts = packVertices(*geom);
        g->vertices = device_.createBuffer(BufferKind::Vertex, verts.size() * sizeof(float), verts.data(), false);
        g->indices = device_.createBuffer(BufferKind::Index, geom->faces.size() * 6, geom->faces.data(), false);
        buffers_.push_back(g->vertices), buffers_.push_back(g->indices);
        g->indexCount = int(geom->faces.size() * 3);
        g->tangents = true;
        g->skinned = !geom->bones.empty();
    }
    const GpuMesh* r = g.get();
    meshes_[geom] = std::move(g);
    return r;
}

Material SceneCache::material(const scene::Mat& mat, const ScenePose* pose) {
    Material g;
    g.blend = MatBlend(std::clamp(mat.blend, 0, 7));
    g.color[0] = mat.color[0], g.color[1] = mat.color[1], g.color[2] = mat.color[2], g.alpha = mat.color[3];
    g.useEnviron = mat.useEnviron, g.prelit = mat.prelit;
    g.alphaCut = mat.alphaCut, g.alphaWrite = mat.alphaWrite;
    g.intensify = mat.intensify, g.cull = mat.cull;
    g.perPixelLit = mat.perPixelLit, g.normalize = mat.normalize;
    // gd09 C16 (r9 4.1): rev 55's second flag is proj_lights [C data: the
    // projected-on curtains, floor and riser have it, curtain_back not].
    // GD09_PROJFLAG_LEGACY=1: every material takes the projected lights.
    static const bool projFlagLegacy = SDL_getenv("GD09_PROJFLAG_LEGACY") != nullptr;
    g.noProjLights = !projFlagLegacy && mat.version == 55 && !mat.rb2Flags[1];
    g.zMode = ZMode(std::clamp(mat.zMode, 0, 4));
    g.texGen = TexGen(std::clamp(mat.texGen, 0, 5));
    g.texWrap = TexWrap(std::clamp(mat.texWrap, 0, 4));
    scene::Xfm texXfm = mat.texXfm;
    g.emissiveMultiplier = mat.emissiveMultiplier;
    for (int k = 0; k < 3; ++k) g.specularRgb[k] = mat.specularRgb[size_t(k)];
    g.specularPower = mat.specularPower;
    g.diffuseTex = texture(&mat, mat.diffuseTex);
    g.normalMap = texture(&mat, mat.normalMap);
    g.emissiveMap = texture(&mat, mat.emissiveMap);
    g.specularMap = texture(&mat, mat.specularMap);
    g.customDiffuseMap = texture(&mat, mat.customDiffuseMap);
    // gd09 C9 (r6 1.4): the rim light (GD09_RIM_LEGACY=1: none).
    static const bool rimLegacy = SDL_getenv("GD09_RIM_LEGACY") != nullptr;
    if (!rimLegacy && mat.rimPower > 0 && (mat.rimRgb[0] > 0 || mat.rimRgb[1] > 0 || mat.rimRgb[2] > 0)) {
        for (int k = 0; k < 3; ++k) g.rimRgb[k] = mat.rimRgb[size_t(k)];
        g.rimPower = mat.rimPower, g.rimAlways = mat.rimAlwaysShow;
    }
    if (mat.twoColor && !mat.twoColorMask.empty()) {
        g.twoColorMask = texture(&mat, mat.twoColorMask);
        for (int k = 0; k < 3; ++k) g.color2[k] = mat.color2[size_t(k)];
    } else if (static const bool tcLegacy = SDL_getenv("GD09_TWOCOLORALPHA_LEGACY") != nullptr; mat.twoColor && !tcLegacy) {
        // r70 rule 1: no mask file: mix(colour, colour2, diffuse alpha).
        // GD09_TWOCOLORALPHA_LEGACY=1: colour alone, as before.
        g.twoColorAlpha = true;
        for (int k = 0; k < 3; ++k) g.color2[k] = mat.color2[size_t(k)];
    }
    // The environment map: a CubeTex.
    if (!mat.environMap.empty() && mat.dir) g.environMap = cubeTexture(mat.dir->resolve<scene::CubeTex>(mat.environMap));
    if (const ScenePose::MatState* s = pose ? pose->mat(&mat) : nullptr) {
        if (s->hasColor) g.color[0] = s->rgb[0], g.color[1] = s->rgb[1], g.color[2] = s->rgb[2];
        if (s->hasAlpha) g.alpha = s->alpha;
        if (s->hasXfm) texXfm = s->texXfm;
        if (s->tex) g.diffuseTex = texture(s->tex);
        else if (s->texCleared) g.diffuseTex = TextureId{};
        if (s->texId.id) g.diffuseTex = s->texId;
        if (s->hasBlend) g.blend = MatBlend(std::clamp(s->blend, 0, 7));
        if (s->hasEmissive) g.emissiveMultiplier = s->emissiveMultiplier;
        if (s->hasEmissiveMap) g.emissiveMap = s->emissiveTex ? texture(s->emissiveTex) : TextureId{};
    }
    if (!g.diffuseTex && !mat.diffuseTex.empty() && mat.dir && !(pose && pose->mat(&mat) && pose->mat(&mat)->texCleared))
        if (const auto* t = mat.dir->resolve<scene::Tex>(mat.diffuseTex); t && t->bitmap.empty() && t->file.empty()) g.unfilled = true;
    // C52 audit: GD09_TEXGEN1LOG=1 logs once each tex_gen 1 material whose
    // translation x is not 0 (the materials the A.2 t.x sign touches).
    if (static const bool tg1Log = SDL_getenv("GD09_TEXGEN1LOG") != nullptr; tg1Log && mat.texGen == 1 && std::fabs(texXfm.pos[0]) > 1e-5f) {
        static std::set<std::string> seen;
        if (seen.insert(mat.name).second)
            SDL_Log("texgen1 %s: t %.4f %.4f m %.4f %.4f / %.4f %.4f tex %s", mat.name.c_str(), double(texXfm.pos[0]), double(texXfm.pos[1]), double(texXfm.rot[0]), double(texXfm.rot[1]),
                    double(texXfm.rot[3]), double(texXfm.rot[4]), mat.diffuseTex.c_str());
    }
    scene::Xfm uvXfm = texCoordXfm(texXfm, mat.texGen);
    if (const ScenePose::MatState* s = pose ? pose->mat(&mat) : nullptr; s && s->flipV) {
        scene::Xfm flip;
        flip.rot = {1, 0, 0, 0, -1, 0, 0, 0, 1};
        flip.pos = {0, 1, 0};
        uvXfm = scene::compose(uvXfm, flip);
    }
    g.texXfm = toMat4(uvXfm);
    return g;
}

LightEnv SceneCache::lightEnv(const scene::Environ& e, const ScenePose* pose, const float* at) {
    LightEnv env;
    // C14 (gd09 r8 section 5) [C data; M]: an Environ's ambient_fog_owner
    // (the record's name after the fog planes) gives it that environ's
    // ambient and fog. Cavern's george / john / ringo.env name paul.env:
    // the traced band member and extras all get paul.env's ambient (0.063
    // 0.071 0.094) while george / john / ringo.env store 0. Before: each
    // environ's own. GD09_AMBOWNER_LEGACY=1: its own.
    static const bool ownerLegacy = SDL_getenv("GD09_AMBOWNER_LEGACY") != nullptr;
    const scene::Environ* af = &e;
    if (!ownerLegacy && !e.ambientFogOwner.empty() && e.ambientFogOwner != e.name && e.dir)
        if (const auto* o = e.dir->resolve<scene::Environ>(e.ambientFogOwner)) af = o;
    env.envAmbient = {af->ambientColor[0], af->ambientColor[1], af->ambientColor[2]};
    env.fog = af->fogEnable;
    for (int k = 0; k < 4; ++k) env.fogColor[k] = af->fogColor[size_t(k)];
    env.fogStart = af->fogStart, env.fogEnd = af->fogEnd;
    if (const ScenePose::EnvState* st = pose ? pose->env(af) : nullptr) {
        if (st->hasAmbient) env.envAmbient = {st->ambient[0], st->ambient[1], st->ambient[2]};
        if (st->hasFogEnable) env.fog = st->fogEnable;
        if (st->hasFogColor)
            for (int k = 0; k < 4; ++k) env.fogColor[k] = st->fogColor[size_t(k)];
        if (st->hasFogRange) env.fogStart = st->fogStart, env.fogEnd = st->fogEnd;
    }
    env.fade = e.fadeOut, env.fadeStart = e.fadeStart, env.fadeEnd = e.fadeEnd;
    int point = 0, dir = 0;
    // Rock Band's environ select (RB ~0x827D7580) [C]: with any point light
    // (type 0) only the point lights, at most 4 (0x827D6F00); else the
    // directional ones (type 1, 0x827D7090) up to 7. Fake spots (2) need the
    // drawn object's direction and floor spots (3) the projected slots: not
    // drawn yet [I]; shadow refs (4) never light. A light whose colour is 0
    // in 8 bits is skipped.
    bool rbEnv = false, rbHasPoint = false;
    for (const std::string& name : e.lights)
        if (auto* l = e.dir ? e.dir->resolve<scene::Light>(name) : nullptr; l && l->bigEndian) {
            rbEnv = true;
            const bool lit = std::max({l->color[0], l->color[1], l->color[2]}) * 255.0f >= 0.5f;
            if (l->type == 0 && lit && (!pose || pose->showing(l))) rbHasPoint = true;
        }
    // C63 (docs/spec/gd09_venue_light.md A) [C]: a fake spot (type 2) is a
    // directional light evaluated once per drawn object at its select
    // position P (a character's root): towards the spot's apparent source,
    // its owner's colour times the cone and range terms at P, in light-list
    // order beside the directionals, dropped in point mode. Before: never
    // (big_club_08's band.env lit by its three directionals only, the band
    // region 81/58/45 against the original's 103/78/60 at 61.83 s).
    // GD09_FAKESPOT_LEGACY=1: none.
    static const bool fakeLegacy = SDL_getenv("GD09_FAKESPOT_LEGACY") != nullptr;
    const bool fakeSpots = at && rbEnv && !rbHasPoint && !fakeLegacy;
    for (const std::string& name : e.lights) {
        auto* l = e.dir ? e.dir->resolve<scene::Light>(name) : nullptr;
        if (!l || env.lightCount >= 7) continue;
        if (pose && !pose->showing(l)) continue;
        if (rbEnv && l->bigEndian) {
            if (rbHasPoint ? (l->type != 0 || point >= 4) : (l->type != 1 && !(fakeSpots && l->type == 2))) continue;
        }
        const scene::Xfm w = pose ? pose->world(l) : l->trans.world;
        Light& g = env.lights[env.lightCount++];
        g.color = {l->color[0], l->color[1], l->color[2]};
        g.range = l->range;
        g.falloffStart = l->bigEndian ? std::clamp(l->falloffStart, 0.0f, std::max(0.0f, l->range)) : 0.0f;
        // RB uploads the colour of the light's colour owner (RB 0x827D6F00:
        // *(light+0xCC)+0xB4) [C]: a light that names another takes its
        // colour, as a preset set it (GD09-042).
        const scene::Light* owner = l;
        if (l->bigEndian && !l->colorOwner.empty() && e.dir)
            if (auto* o = e.dir->resolve<scene::Light>(l->colorOwner)) owner = o;
        if (owner != l) g.color = {owner->color[0], owner->color[1], owner->color[2]};
        if (const ScenePose::LightState* st = pose ? pose->light(owner) : nullptr) {
            if (st->hasColor) g.color = {st->color[0], st->color[1], st->color[2]};
            if (st->hasRange) g.range = st->range;
        }
        // gd09 C22 (r14 6): the light's own keyed range and intensity.
        if (const ScenePose::LightState* st = pose && owner != l ? pose->light(l) : nullptr; st && st->hasRange) g.range = st->range;
        if (const ScenePose::LightState* st = pose ? pose->light(l) : nullptr; st && st->hasIntensity)
            g.color = {g.color.x * st->intensity, g.color.y * st->intensity, g.color.z * st->intensity};
        const ScenePose::LightState* lst = pose ? pose->light(l) : nullptr;
        const float topRadius = lst && lst->hasTopRadius ? lst->topRadius : l->topRadius;
        const float botRadius = lst && lst->hasBotRadius ? lst->botRadius : l->botRadius;
        if (rbEnv && std::max({g.color.x, g.color.y, g.color.z}) * 255.0f < 0.5f) {
            --env.lightCount;  // RB skips a light black in 8 bits [C]
            continue;
        }
        if (l->type == 2 && l->bigEndian) {
            // A.1: v = P - Lp, a along the axis Y, the cone's radius there,
            // the distance from the axis over it, soft edge, range falloff.
            Vec3 y{w.rot[3], w.rot[4], w.rot[5]};
            const float yl = std::sqrt(y.x * y.x + y.y * y.y + y.z * y.z);
            if (yl < 1e-6f) {
                --env.lightCount;
                continue;
            }
            y = {y.x / yl, y.y / yl, y.z / yl};
            const Vec3 v{at[0] - w.pos[0], at[1] - w.pos[1], at[2] - w.pos[2]};
            const float R = g.range > 0 ? g.range : 10000.0f, fs = l->falloffStart;
            const float a = y.x * v.x + y.y * v.y + y.z * v.z;
            const float radius = topRadius + (botRadius - topRadius) * a / R;
            float I = 0;
            float ratio = 0;
            if (radius >= 0.001f) {
                const float perp = std::sqrt(std::max(0.0f, v.x * v.x + v.y * v.y + v.z * v.z - a * a));
                ratio = perp / radius;
                const float s = l->softness;
                const float cone = s > 0.001f ? std::clamp((1 - ratio) / s, 0.0f, 1.0f) : (ratio > 1 ? 0.0f : 1.0f);
                const float dist = fs < R ? std::clamp((a - R) / (fs - R), 0.0f, 1.0f) : 1.0f;
                I = dist * cone;
            }
            g.color = {g.color.x * I, g.color.y * I, g.color.z * I};
            if (I < 0.001f || std::max({g.color.x, g.color.y, g.color.z}) * 255.0f < 0.5f) {
                --env.lightCount;
                continue;
            }
            const float t = l->displacement * a * ratio;
            const Vec3 src{w.pos[0] + y.x * t, w.pos[1] + y.y * t, w.pos[2] + y.z * t};
            g.vec = normalize(Vec3{src.x - at[0], src.y - at[1], src.z - at[2]});
            g.range = 0, g.falloffStart = 0;
            ++dir;
            if (SDL_getenv("GD09_FAKESPOTLOG")) {
                static int n = 0;
                if (n++ % 600 < 12)
                    SDL_Log("fake spot %s at %.0f %.0f %.0f: a %.0f radius %.1f ratio %.2f I %.3f colour %.3f %.3f %.3f dir %.2f %.2f %.2f slot %d", name.c_str(),
                            double(at[0]), double(at[1]), double(at[2]), double(a), double(radius), double(ratio), double(I), double(g.color.x), double(g.color.y),
                            double(g.color.z), double(g.vec.x), double(g.vec.y), double(g.vec.z), env.lightCount - 1);
            }
            continue;
        }
        // [I] GH1's light types: 0 point, 1 directional. A directional light
        // shines along its +y axis, so the vector towards it is -y.
        if (l->type == 1) {
            g.vec = normalize(Vec3{-w.rot[3], -w.rot[4], -w.rot[5]});
            ++dir;
        } else {
            g.vec = {w.pos[0], w.pos[1], w.pos[2]};
            ++point;
        }
    }
    // C39 (GAP-008): RB's projected lights (type 3 with a texture: the main
    // menu's projector.lit in projection.env, its texture projection.tex
    // drawn by projection.rndtex) [C data], after the regular ones. Model
    // [I]: the light is a projector looking along its +y like a Cam (x
    // right, z up), in its local space (its scale counts); the cone's
    // radius is top_radius at the light and grows by (bottom_radius -
    // top_radius) per `range` along the axis; the texture spans the cone
    // and its colour times the light's is added unshaded (no N.L: the menu's
    // tentacles face away from it and the original shows them lit).
    // GD09_PROJ_LEGACY=1: none (before C39).
    static const bool projLegacy = SDL_getenv("GD09_PROJ_LEGACY") != nullptr;
    if (rbEnv && e.dir && !projLegacy)
        for (const std::string& name : e.lights) {
            auto* l = e.dir->resolve<scene::Light>(name);
            if (!l || !l->bigEndian || l->type != 3 || env.lightCount >= 7 || env.projectedCount >= 3) continue;
            if (pose && !pose->showing(l)) continue;
            // gd09 C22 (r14 6): keyed texture / radii / range / intensity.
            const ScenePose::LightState* lst = pose ? pose->light(l) : nullptr;
            const std::string& texName = lst && lst->hasTexture ? lst->texture : l->texture;
            if (texName.empty()) continue;
            const float topRadius = lst && lst->hasTopRadius ? lst->topRadius : l->topRadius;
            const float botRadius = lst && lst->hasBotRadius ? lst->botRadius : l->botRadius;
            const float lrange = lst && lst->hasRange ? lst->range : l->range;
            const scene::Tex* tex = e.dir->resolve<scene::Tex>(texName);
            if (!tex) continue;
            TextureId id = pose ? pose->texTarget(tex) : TextureId{};
            const bool target = id.id != 0;
            // Floor spots (floor_spot_*.lit, Light.lit: a file texture). C50:
            // on in the practice space (docs/spec/gd09_render_misc.md C.4.4:
            // its lobby floor, speaker and road case now within 1-4 of the
            // original, 20 below without); a venue's (small_club_01's
            // floor_spot_guitar) stayed off. C62: on in the venues too
            // [data: big_club_08 at 61.83 s, the shared shot
            // coop_bdgv_f11, coop_dischord's floor_spot.lit teal (0.11,
            // 0.98, 0.74): the original's stage floor is teal under it; with
            // the spots the 4x3 luma cells of the stage go 29 -> 40 (orig
            // 39), 25 -> 36 (43), 85 -> 118 (138), the frame mean 45.0 ->
            // 50.2 (58.9)]. GD09_VENUE_FLOORSPOTS_LEGACY=1: off in the venues
            // (C50); GD09_PROJ_FLOORSPOTS=0: none (before C50), =1: all.
            static const char* fsEnv = SDL_getenv("GD09_PROJ_FLOORSPOTS");
            static const bool venueLegacy = SDL_getenv("GD09_VENUE_FLOORSPOTS_LEGACY") != nullptr;
            const bool floorSpots = fsEnv ? std::atoi(fsEnv) != 0 : (!venue_ || !venueLegacy);
            if (!target && floorSpots && (!tex->bitmap.empty() || !tex->file.empty())) id = texture(tex);
            // GD09_PROJ_ONLY=<substring>: only the floor spots so named (debug).
            if (static const char* only = SDL_getenv("GD09_PROJ_ONLY"); only && !target && name.find(only) == std::string::npos) continue;
            if (!id.id) continue;
            const float k = lrange > 0 ? (botRadius - topRadius) / lrange : 0.0f;
            if (topRadius <= 0 && k <= 0) continue;
            const scene::Light* owner = l;
            if (!l->colorOwner.empty())
                if (auto* o = e.dir->resolve<scene::Light>(l->colorOwner)) owner = o;
            Vec3 color{owner->color[0], owner->color[1], owner->color[2]};
            if (const ScenePose::LightState* st = pose ? pose->light(owner) : nullptr; st && st->hasColor)
                color = {st->color[0], st->color[1], st->color[2]};
            if (lst && lst->hasIntensity) color = {color.x * lst->intensity, color.y * lst->intensity, color.z * lst->intensity};
            if (std::max({color.x, color.y, color.z}) * 255.0f < 0.5f) continue;
            const scene::Xfm w = pose ? pose->world(l) : l->trans.world;
            const Mat4 toLocal = toMat4(w).inverseAffine();
            Mat4 proj;
            proj.at(0, 0) = 1, proj.at(0, 1) = 0, proj.at(0, 2) = 0, proj.at(0, 3) = 0;
            proj.at(1, 0) = 0, proj.at(1, 1) = 0, proj.at(1, 2) = target ? 1.0f : -1.0f, proj.at(1, 3) = 0;
            proj.at(2, 0) = 0, proj.at(2, 1) = k, proj.at(2, 2) = 0, proj.at(2, 3) = topRadius;
            proj.at(3, 0) = 0, proj.at(3, 1) = 0, proj.at(3, 2) = 0, proj.at(3, 3) = 1;
            const int slot = env.projectedCount++;
            env.spotXfm[slot] = proj * toLocal;
            // C50: the projected texture itself (it was computed and dropped,
            // so every cone sampled the empty slot) for the floor spots; the
            // main menu's projector (a render target, C39 matched its frame
            // mean without it: with projection.tex bound the menu is 8-11
            // darker than the original, 13.1 vs 8.8 mean abs difference)
            // keeps the empty slot unless GD09_PROJ_TARGETTEX=1 [I].
            // GD09_PROJ_NOTEX=1: no texture for any (before C50).
            static const bool noTex = SDL_getenv("GD09_PROJ_NOTEX") != nullptr;
            static const bool targetTex = SDL_getenv("GD09_PROJ_TARGETTEX") != nullptr;
            // gd09 C16 (r9 4.1): a venue's projector binds its render target.
            // GD09_PROJRT_LEGACY=1: the empty slot, as the menu's.
            static const bool projRtLegacy = SDL_getenv("GD09_PROJRT_LEGACY") != nullptr;
            if (!noTex && (!target || targetTex || (venue_ && !projRtLegacy))) env.spot[slot] = id;
            Light& g = env.lights[env.lightCount++];
            g.color = color;
            g.range = 0;
            g.directional = true;
            g.vec = normalize(Vec3{-w.rot[3], -w.rot[4], -w.rot[5]});
            // C50: a floor spot (a file texture, not a render target) adds
            // colour x N.dir x texture (docs/spec/gd09_render_misc.md C.1,
            // the lobby trace: dir (0, 0, 1) for the downward spots); flag in
            // the light's w (lightVec.w, unused by a directional light).
            g.falloffStart = target ? 0.0f : 1.0f;
        }
    // GH2 picks one light kind per environment. RB mixes them: with point
    // lights present the environment is a point one, its directional lights
    // flagged (render/material.h Light::directional) [I].
    env.directional = dir >= point;
    bool rb = false;
    for (const std::string& name : e.lights)
        if (auto* l = e.dir ? e.dir->resolve<scene::Light>(name) : nullptr) rb = rb || l->bigEndian;
    if (rb && !rbEnv && point > 0 && dir > 0) {
        env.directional = false;
        int k = 0;
        for (const std::string& name : e.lights) {
            auto* l = e.dir ? e.dir->resolve<scene::Light>(name) : nullptr;
            if (!l || (pose && !pose->showing(l))) continue;
            if (k >= env.lightCount) break;
            env.lights[k++].directional = l->type == 1;
        }
    }
    // RB2's colour adjust (use_color_adjust + its ColorXfm) [C data]: the
    // music-video venue's band_*_sillhouette.env (zero matrix, a flat
    // colour), band_bw_hicontrast01.env (every input channel to (0, 2645,
    // 26.45), bias (0, -1436, -14.36): a threshold to black / green-cyan).
    // Row vectors (out = in x M + pos, Milo's Transform) [I: the order; the
    // other reading turns the hicontrast band black / white, the captures
    // show green and cyan figures].
    if (e.useColorAdjust) {
        env.colorAdjust = true;
        const scene::Xfm& x = e.colorXfm.xfm;
        for (int c = 0; c < 3; ++c) {
            env.colorAdjustRows[c][0] = x.rot[size_t(0 * 3 + c)];
            env.colorAdjustRows[c][1] = x.rot[size_t(1 * 3 + c)];
            env.colorAdjustRows[c][2] = x.rot[size_t(2 * 3 + c)];
            env.colorAdjustRows[c][3] = x.pos[size_t(c)];
        }
        // A PropAnim's levels (char_strobe*.anim swapping in_lo / in_hi,
        // pink_yellow_blink): the stored transform is levels after the hue /
        // saturation / contrast part H [C data: band_strobe_slow (levels 0..1)
        // rows 2.4927, bias -1.0054; band_bw_strobe (in 1..0) rows -2.4927,
        // bias 2.0054 = 1 - (-1.0054)], per channel scale (out_hi - out_lo) /
        // (in_hi - in_lo), an empty input range as 1/255 [C data:
        // band_bw_hicontrast01's green row 100x its blue one, out 0.39 over
        // 1/255]. H comes back from the stored rows and the file's levels.
        const ScenePose::EnvState* st = pose ? pose->env(&e) : nullptr;
        // gd09 C22 (r14 2 / 3) [C]: with any of the nine inputs keyed, the
        // whole transform from them (the keyed value, else the file's) by the
        // rebuild that reproduces every stored Environ matrix; no recovery
        // from the stored rows. GD09_ENVREBUILD_LEGACY=1: C21's levels-only
        // recovery below.
        static const bool rebuildLegacy = SDL_getenv("GD09_ENVREBUILD_LEGACY") != nullptr;
        if (st && (st->hasLevels || st->hasHsl) && !rebuildLegacy) {
            const auto& f = e.colorXfm;
            std::array<float, 9> A;
            std::array<float, 3> t;
            const bool h = st->hasHsl, l = st->hasLevels;
            scene::buildColorXfm(h ? st->hue : f.hue, h ? st->saturation : f.saturation, h ? st->lightness : f.lightness, h ? st->contrast : f.contrast,
                                 h ? st->brightness : f.brightness, l ? st->inLo : f.inLo, l ? st->inHi : f.inHi, l ? st->outLo : f.outLo,
                                 l ? st->outHi : f.outHi, A, t);
            for (int c = 0; c < 3; ++c) {
                for (int k = 0; k < 3; ++k) env.colorAdjustRows[c][k] = A[size_t(c * 3 + k)];
                env.colorAdjustRows[c][3] = t[size_t(c)];
            }
        } else if (st && st->hasLevels) {
            const auto& f = e.colorXfm;
            auto scale = [](float lo, float hi, float olo, float ohi) {
                float d = hi - lo;
                if (std::fabs(d) < 1.0f / 255) d = d < 0 ? -1.0f / 255 : 1.0f / 255;
                return (ohi - olo) / d;
            };
            for (size_t c = 0; c < 3; ++c) {
                const float sf = scale(f.inLo[c], f.inHi[c], f.outLo[c], f.outHi[c]);
                const float sn = scale(st->inLo[c], st->inHi[c], st->outLo[c], st->outHi[c]);
                if (sn == 0) {
                    env.colorAdjustRows[c][0] = env.colorAdjustRows[c][1] = env.colorAdjustRows[c][2] = 0;
                    env.colorAdjustRows[c][3] = st->outLo[c];
                } else if (sf != 0) {
                    const float hb = (env.colorAdjustRows[c][3] - f.outLo[c]) / sf + f.inLo[c];
                    for (int k = 0; k < 3; ++k) env.colorAdjustRows[c][size_t(k)] *= sn / sf;
                    env.colorAdjustRows[c][3] = st->outLo[c] + (hb - st->inLo[c]) * sn;
                }
            }
        }
        // An empty input range at or below 0 stored as a steep ramp
        // (band_bw_hicontrast01's green: in 0..1/255, out 0..0.39, a 100x
        // row; the flat environs' empty ranges are stored flat): the channel
        // is at least out_hi and follows the environ's full-range channel
        // above it, and the environ goes on the final colour [I, C21, fitted
        // to the original's video_02 frames: the hicontrast band is a flat
        // (0, 114, 49) after the grade (green 0.39 -> 0.5, blue 0) where it
        // is dark and (0, 219, 221) (green = blue = 1) where it is light;
        // the stored 100x row turned the dark band black (navy after the
        // grade), green 0.39 alone turned the light parts blue].
        // GD09_ADJUST_STEP=1: the stored rows (C19).
        static const bool stepLegacy = SDL_getenv("GD09_ADJUST_STEP") != nullptr;
        if (!stepLegacy) {
            const auto& f = e.colorXfm;
            const bool anim = st && st->hasLevels;
            auto lo = [&](size_t c) { return anim ? st->inLo[c] : f.inLo[c]; };
            auto hi = [&](size_t c) { return anim ? st->inHi[c] : f.inHi[c]; };
            auto ramp = [&](size_t c) { return env.colorAdjustRows[c][0] != 0 || env.colorAdjustRows[c][1] != 0 || env.colorAdjustRows[c][2] != 0; };
            int full = -1;
            for (size_t c = 0; c < 3; ++c)
                if (ramp(c) && std::fabs(hi(c) - lo(c)) >= 1.5f / 255) full = int(c);
            for (size_t c = 0; c < 3; ++c) {
                if (!ramp(c) || std::fabs(hi(c) - lo(c)) >= 1.5f / 255 || lo(c) > 0.0f) continue;
                const float ohi = anim ? st->outHi[c] : f.outHi[c];
                for (int k = 0; k < 4; ++k) env.colorAdjustRows[c][k] = full >= 0 ? env.colorAdjustRows[size_t(full)][k] : (k == 3 ? ohi : 0.0f);
                env.colorAdjustRows[3][c] = ohi;
                env.colorAdjustRows[3][3] = 1;
            }
        }
    }
    // gd09 C23 test aid (r15 section 5): GD09_ENVKEYLOG=rainbow (any value)
    // logs each change of the colour adjust a rainbow_screen environ draws with.
    if (static const bool kl = SDL_getenv("GD09_ENVKEYLOG") != nullptr; kl && e.name.rfind("rainbow", 0) == 0) {
        static std::map<const scene::Environ*, std::string> last;
        const ScenePose::EnvState* st = pose ? pose->env(&e) : nullptr;
        char b[320];
        SDL_snprintf(b, sizeof b, "use %d keyed %d hue %.1f rows %.3f %.3f %.3f %.3f / %.3f %.3f %.3f %.3f", int(e.useColorAdjust), st ? int(st->hasHsl) : -1,
                     st ? double(st->hue) : double(e.colorXfm.hue), double(env.colorAdjustRows[0][0]), double(env.colorAdjustRows[0][1]), double(env.colorAdjustRows[0][2]),
                     double(env.colorAdjustRows[0][3]), double(env.colorAdjustRows[1][0]), double(env.colorAdjustRows[1][1]), double(env.colorAdjustRows[1][2]),
                     double(env.colorAdjustRows[1][3]));
        if (last[&e] != b) last[&e] = b, SDL_Log("envdraw: %s@%zu %s", e.name.c_str(), size_t(reinterpret_cast<uintptr_t>(&e)), b);
    }
    if (SDL_getenv("GD09_ENVLOG")) {
        static std::set<const scene::Environ*> seen;
        if (seen.insert(&e).second) {
            SDL_Log("environ %s (ambient/fog owner '%s', fog %d %.0f..%.0f %.2f %.2f %.2f): ambient %.2f %.2f %.2f, %d lights (first %.2f %.2f %.2f range %.0f), color adjust %d (rot %.2f %.2f %.2f / %.2f %.2f %.2f / %.2f %.2f %.2f, pos %.2f %.2f %.2f; b %.2f c %.2f)",
                    e.name.c_str(), e.ambientFogOwner.c_str(), int(env.fog), double(env.fogStart), double(env.fogEnd), double(env.fogColor[0]), double(env.fogColor[1]), double(env.fogColor[2]), double(env.envAmbient.x), double(env.envAmbient.y), double(env.envAmbient.z), env.lightCount,
                    env.lightCount ? double(env.lights[0].color.x) : 0.0, env.lightCount ? double(env.lights[0].color.y) : 0.0,
                    env.lightCount ? double(env.lights[0].color.z) : 0.0, env.lightCount ? double(env.lights[0].range) : 0.0, int(e.useColorAdjust),
                    double(e.colorXfm.xfm.rot[0]), double(e.colorXfm.xfm.rot[1]), double(e.colorXfm.xfm.rot[2]), double(e.colorXfm.xfm.rot[3]),
                    double(e.colorXfm.xfm.rot[4]), double(e.colorXfm.xfm.rot[5]), double(e.colorXfm.xfm.rot[6]), double(e.colorXfm.xfm.rot[7]),
                    double(e.colorXfm.xfm.rot[8]), double(e.colorXfm.xfm.pos[0]), double(e.colorXfm.xfm.pos[1]), double(e.colorXfm.xfm.pos[2]),
                    double(e.colorXfm.brightness), double(e.colorXfm.contrast));
            for (const std::string& name : e.lights)
                if (auto* l = e.dir ? e.dir->resolve<scene::Light>(name) : nullptr)
                    SDL_Log("environ %s:   light %s type %d colour %.3f %.3f %.3f range %.1f fs %.1f owner '%s' showing %d pos %.1f %.1f %.1f parent '%s'",
                            e.name.c_str(), name.c_str(), l->type, l->color[0], l->color[1], l->color[2], l->range, l->falloffStart,
                            l->colorOwner.c_str(), !pose || pose->showing(l), l->trans.world.pos[0], l->trans.world.pos[1], l->trans.world.pos[2],
                            l->trans.parent.c_str());
            for (const std::string& name : e.lights)
                if (auto* l = e.dir ? e.dir->resolve<scene::Light>(name) : nullptr; l && (l->type == 1 || l->type == 3))
                    SDL_Log("environ %s:   light %s local y row %.2f %.2f %.2f (towards it: minus that) radii %.1f %.1f soft %.2f disp %.2f tex '%s'", e.name.c_str(), name.c_str(),
                            double(l->trans.local.rot[3]), double(l->trans.local.rot[4]), double(l->trans.local.rot[5]), double(l->topRadius), double(l->botRadius),
                            double(l->softness), double(l->displacement), l->texture.c_str());
        }
    }
    return env;
}

DynamicMesh::~DynamicMesh() {
    if (vb_) device_.destroyBuffer(vb_);
    if (ib_) device_.destroyBuffer(ib_);
}

GpuMesh DynamicMesh::upload(const std::vector<float>& verts, const std::vector<uint16_t>& indices) {
    GpuMesh g;
    if (verts.empty() || indices.empty()) return g;
    const size_t vbytes = verts.size() * sizeof(float), ibytes = indices.size() * sizeof(uint16_t);
    if (vbytes > vbSize_) {
        if (vb_) device_.destroyBuffer(vb_);
        vbSize_ = std::max<size_t>(vbytes * 2, 64 * 1024);
        vb_ = device_.createBuffer(BufferKind::Vertex, vbSize_, nullptr, true);
    }
    if (ibytes > ibSize_) {
        if (ib_) device_.destroyBuffer(ib_);
        ibSize_ = std::max<size_t>(ibytes * 2, 16 * 1024);
        ib_ = device_.createBuffer(BufferKind::Index, ibSize_, nullptr, true);
    }
    device_.updateBuffer(vb_, 0, verts.data(), vbytes);
    device_.updateBuffer(ib_, 0, indices.data(), ibytes);
    g.vertices = vb_, g.indices = ib_;
    g.indexCount = int(indices.size());
    g.tangents = true;
    return g;
}

void drawMesh(MaterialRenderer& r, SceneCache& cache, const scene::Mesh& mesh, const Mat4& world, const ScenePose* pose,
              const scene::Mat* mat, const float* tint, const GpuMesh* geometry) {
    const GpuMesh* g = geometry ? geometry : cache.mesh(&mesh);
    if (!g || !mesh.dir) return;
    if (!mat && pose) mat = pose->meshMat(&mesh);
    if (!mat) mat = mesh.dir->resolve<scene::Mat>(mesh.mat);
    const Mat4 bones[1] = {world};
    const DrawContext bctx{1};
    if (!mat) {
        if (!mesh.mat.empty()) shaderaudit::note("mesh without its material", mesh.name + " (" + mesh.mat + ")");  // none named: the data's
        Material plain;
        r.draw(*g, bones, plain, bctx);
        return;
    }
    // The material and its next passes (a loop guard: at most four).
    for (int pass = 0; mat && pass < 4; ++pass) {
        Material m = cache.material(*mat, pose);
        // C52 debug: GD09_MATLOG=<material name> logs its GPU material whenever it changes.
        if (static const char* matLog = SDL_getenv("GD09_MATLOG"); matLog && mat->name == matLog) {
            static std::string last;
            const ScenePose::MatState* st = pose ? pose->mat(mat) : nullptr;
            char buf[512];
            SDL_snprintf(buf, sizeof buf, "diff %u norm %u emis %u spec %u env %u col %.2f %.2f %.2f a %.2f emul %.2f blend %d ppl %d state %d (col %d tex %p texId %u emis %d) tint %d env %d prelit %d dir %p specrgb %.2f %.2f %.2f pow %.1f cam %.0f %.0f %.0f vp %dx%d",
                         m.diffuseTex.id, m.normalMap.id, m.emissiveMap.id, m.specularMap.id, m.environMap.id,
                         double(m.color[0]), double(m.color[1]), double(m.color[2]), double(m.alpha), double(m.emissiveMultiplier), int(m.blend), int(m.perPixelLit),
                         st ? 1 : 0, st ? int(st->hasColor) : 0, st ? static_cast<const void*>(st->tex) : nullptr, st ? st->texId.id : 0u, st ? int(st->hasEmissiveMap) : 0, tint ? 1 : 0, int(m.useEnviron), int(m.prelit), static_cast<const void*>(mat), double(m.specularRgb[0]), double(m.specularRgb[1]), double(m.specularRgb[2]), double(m.specularPower),
                         double(r.camera().position().x), double(r.camera().position().y), double(r.camera().position().z), r.viewportW(), r.viewportH());
            if (last != buf) last = buf, SDL_Log("matlog %s: %s", mat->name.c_str(), buf);
        }
        if (tint) {
            for (int k = 0; k < 3; ++k) m.color[k] *= tint[k];
            m.alpha *= tint[3];
        }
        // C54 debug: GD09_DRAWLOG=<mesh name substring> logs everything the
        // draw sends (material, lights, spots, world, camera) whenever it changes.
        if (static const char* drawLog = SDL_getenv("GD09_DRAWLOG"); drawLog && mesh.name.find(drawLog) != std::string::npos) {
            static std::map<std::string, std::string> last;
            const LightEnv& le = r.lightEnv();
            std::string s;
            char buf[400];
            auto add = [&](const char* fmt, auto... a) { SDL_snprintf(buf, sizeof buf, fmt, a...), s += buf; };
            add("mat %s pass %d diff %u spec %u emis %u env %u norm %u col %.3f %.3f %.3f a %.2f emul %.2f blend %d z %d ppl %d useEnv %d prelit %d inten %d tg %d tex1 %.3f | ", mat->name.c_str(), pass, m.diffuseTex.id,
                m.specularMap.id, m.emissiveMap.id, m.environMap.id, m.normalMap.id, double(m.color[0]), double(m.color[1]), double(m.color[2]), double(m.alpha), double(m.emissiveMultiplier), int(m.blend),
                int(m.zMode), int(m.perPixelLit), int(m.useEnviron), int(m.prelit), int(m.intensify), int(m.texGen), double(m.texXfm.m[0]));
            add("amb %.3f env %.3f %.3f %.3f dir %d n %d proj %d fog %d fade %d cadj %d shadow %u | ", double(le.ambient.x), double(le.envAmbient.x), double(le.envAmbient.y), double(le.envAmbient.z), int(le.directional),
                le.lightCount, le.projectedCount, int(le.fog), int(le.fade), int(le.colorAdjust), le.shadowMap.id);
            for (int i = 0; i < 7; ++i) {
                const Light& L = le.lights[i];
                add("L%d %.1f %.1f %.1f c %.3f %.3f %.3f r %.1f f %.1f d %d; ", i, double(L.vec.x), double(L.vec.y), double(L.vec.z), double(L.color.x), double(L.color.y), double(L.color.z), double(L.range),
                    double(L.falloffStart), int(L.directional));
            }
            for (int i = 0; i < 3; ++i)
                add("S%d tex %u sh %u x %.3f %.3f %.3f %.3f %.3f %.3f; ", i, le.spot[i].id, le.spotShadow[i].id, double(le.spotXfm[i].m[0]), double(le.spotXfm[i].m[5]), double(le.spotXfm[i].m[10]), double(le.spotXfm[i].m[12]),
                    double(le.spotXfm[i].m[13]), double(le.spotXfm[i].m[14]));
            add("| world %.1f %.1f %.1f r %.3f | cam %.1f %.1f %.1f vp %dx%d depth %u fa %d", double(world.m[12]), double(world.m[13]), double(world.m[14]), double(world.m[0]), double(r.camera().position().x),
                double(r.camera().position().y), double(r.camera().position().z), r.viewportW(), r.viewportH(), r.sceneDepth().id, int(r.forceAlphaWrite));
            std::string& l = last[mesh.name + "#" + std::to_string(pass)];
            if (l != s) l = s, SDL_Log("drawlog %s: %s", mesh.name.c_str(), s.c_str());
        }
        // C54 debug: GD09_DRAWDBG=<mesh substring>:<notex|nolight|both> draws
        // such meshes without their diffuse texture and / or with no lights
        // (environment ambient 0.5 only), to tell the inputs apart.
        if (static const char* dbg = SDL_getenv("GD09_DRAWDBG"); dbg) {
            static const std::string spec = dbg;
            static const std::string sub = spec.substr(0, spec.find(':'));
            static const std::string mode = spec.find(':') == std::string::npos ? "both" : spec.substr(spec.find(':') + 1);
            if (mesh.name.find(sub) != std::string::npos) {
                // C61: "nocull" / "front" (also without the depth test).
                if (mode == "nocull" || mode == "front") m.cull = false;
                if (mode == "front") m.zMode = ZMode::Disable;
                if (mode == "notex" || mode == "both") m.diffuseTex = {};
                if (mode == "nolight" || mode == "both") {
                    const LightEnv saved = r.lightEnv();
                    LightEnv le = saved;
                    le.lightCount = 0, le.projectedCount = 0, le.envAmbient = {0.5f, 0.5f, 0.5f};
                    r.setLightEnv(le);
                    r.draw(*g, bones, m, bctx);
                    r.setLightEnv(saved);
                    if (mat->nextPass.empty() || !mat->dir) break;
                    const scene::Mat* next = mat->dir->resolve<scene::Mat>(mat->nextPass);
                    mat = next != mat ? next : nullptr;
                    continue;
                }
            }
        }
        // C54 debug: GD09_MESHBOX=<substring> logs each such mesh's world box once.
        if (static const char* boxLog = SDL_getenv("GD09_MESHBOX"); boxLog && pass == 0 && mesh.name.find(boxLog) != std::string::npos) {
            static std::set<std::string> seen;
            float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
            for (const auto& v : mesh.verts)
                for (int k = 0; k < 3; ++k) {
                    const float p = world.at(k, 0) * v.pos[0] + world.at(k, 1) * v.pos[1] + world.at(k, 2) * v.pos[2] + world.at(k, 3);
                    lo[k] = std::min(lo[k], p), hi[k] = std::max(hi[k], p);
                }
            char key[300];
            SDL_snprintf(key, sizeof key, "%s %.0f %.0f %.0f", mesh.name.c_str(), double(lo[0]), double(lo[1]), double(lo[2]));
            if (seen.insert(key).second)
                SDL_Log("meshbox %s: %.1f %.1f %.1f .. %.1f %.1f %.1f", mesh.name.c_str(), double(lo[0]), double(lo[1]), double(lo[2]), double(hi[0]), double(hi[1]), double(hi[2]));
        }
        // C54 debug: GD09_DRAWRECT=x0,y0,x1,y1 (1280x720 pixels) logs each
        // draw whose screen box overlaps the rect, whenever its line changes.
        if (static const char* rect = SDL_getenv("GD09_DRAWRECT"); rect) {
            static float R[4] = {0, 0, 0, 0};
            static bool parsed = SDL_sscanf(rect, "%f,%f,%f,%f", &R[0], &R[1], &R[2], &R[3]) == 4;
            static std::map<std::string, std::string> lastR;
            const Mat4 vp = r.camera().viewProj(true);
            float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
            bool behind = false;
            for (const auto& v : mesh.verts) {
                const float px = world.at(0, 0) * v.pos[0] + world.at(0, 1) * v.pos[1] + world.at(0, 2) * v.pos[2] + world.at(0, 3);
                const float py = world.at(1, 0) * v.pos[0] + world.at(1, 1) * v.pos[1] + world.at(1, 2) * v.pos[2] + world.at(1, 3);
                const float pz = world.at(2, 0) * v.pos[0] + world.at(2, 1) * v.pos[1] + world.at(2, 2) * v.pos[2] + world.at(2, 3);
                const float cx = vp.at(0, 0) * px + vp.at(0, 1) * py + vp.at(0, 2) * pz + vp.at(0, 3);
                const float cy = vp.at(1, 0) * px + vp.at(1, 1) * py + vp.at(1, 2) * pz + vp.at(1, 3);
                const float cw = vp.at(3, 0) * px + vp.at(3, 1) * py + vp.at(3, 2) * pz + vp.at(3, 3);
                if (cw <= 1e-4f) { behind = true; continue; }
                const float sx = (cx / cw + 1) * 640.0f, sy = (1 - cy / cw) * 360.0f;
                x0 = std::min(x0, sx), x1 = std::max(x1, sx), y0 = std::min(y0, sy), y1 = std::max(y1, sy);
            }
            // GD09_DRAWSEQ=1: every overlapping draw (no dedup) during ~one
            // frame every 3 s, in order, with a sequence number.
            static const bool seq = SDL_getenv("GD09_DRAWSEQ") != nullptr;
            static uint64_t bucket = 0, start = 0;
            static int seqNo = 0;
            const uint64_t now = SDL_GetTicks();
            if (seq && now / 3000 != bucket) bucket = now / 3000, start = now, seqNo = 0;
            if (seq && parsed && now - start < 12 && (behind || (x1 >= R[0] && x0 <= R[2] && y1 >= R[1] && y0 <= R[3])))
                SDL_Log("drawseq %llu #%d %s: mat %s pass %d blend %d z %d a %.2f box %.0f %.0f %.0f %.0f%s cam %.0f %.0f %.0f", static_cast<unsigned long long>(bucket), seqNo++, mesh.name.c_str(),
                        mat->name.c_str(), pass, int(m.blend), int(m.zMode), double(m.alpha), double(x0), double(y0), double(x1), double(y1), behind ? " behind" : "",
                        double(r.camera().position().x), double(r.camera().position().y), double(r.camera().position().z));
            if (!seq && parsed && (behind || (x1 >= R[0] && x0 <= R[2] && y1 >= R[1] && y0 <= R[3]))) {
                char buf[512];
                SDL_snprintf(buf, sizeof buf, "mat %s pass %d blend %d z %d diff %u col %.2f %.2f %.2f a %.2f useEnv %d box %.0f %.0f %.0f %.0f%s bones %d cam %.0f %.0f %.0f", mat->name.c_str(), pass, int(m.blend),
                             int(m.zMode), m.diffuseTex.id, double(m.color[0]), double(m.color[1]), double(m.color[2]), double(m.alpha), int(m.useEnviron), double(x0), double(y0), double(x1), double(y1),
                             behind ? " behind" : "", int(mesh.bones.size()), double(r.camera().position().x), double(r.camera().position().y), double(r.camera().position().z));
                std::string& l = lastR[mesh.name + "#" + std::to_string(pass)];
                if (l != buf) l = buf, SDL_Log("drawrect %s: %s", mesh.name.c_str(), buf);
            }
        }
        r.draw(*g, bones, m, bctx);
        if (mat->nextPass.empty() || !mat->dir) break;
        const scene::Mat* next = mat->dir->resolve<scene::Mat>(mat->nextPass);
        mat = next != mat ? next : nullptr;
    }
}

}  // namespace gfx
