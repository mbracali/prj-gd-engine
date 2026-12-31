// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/band_view.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <string>
#include <set>

#include "char/character.h"
#include "game/band.h"
#include "game/world.h"
#include "render/char_skin.h"

using gfx::Mat4;

float screenSize(const gfx::Camera& camera, const std::array<float, 4>& sphere) {
    // The camera looks down its local +y (GH2's view axis, render/camera.h).
    const Mat4& w = camera.world;
    const float eye[3] = {w.m[12], w.m[13], w.m[14]};
    const float fwd[3] = {w.m[4], w.m[5], w.m[6]};
    const float d[3] = {sphere[0] - eye[0], sphere[1] - eye[1], sphere[2] - eye[2]};
    float depth = d[0] * fwd[0] + d[1] * fwd[1] + d[2] * fwd[2];
    const float fl = std::sqrt(fwd[0] * fwd[0] + fwd[1] * fwd[1] + fwd[2] * fwd[2]);
    if (fl > 0) depth /= fl;
    if (depth < 1e-3f) return 1e30f;
    const float t = std::tan(std::max(0.01f, camera.yFov) * 0.5f);
    return std::fabs(sphere[3] / (depth * t));
}

BandView::BandView(World& world, gfx::SceneCache& cache) : world_(&world), cache_(cache) {
    dynamic_ = std::make_unique<gfx::DynamicMesh>(cache.device());
    skin_ = std::make_unique<gfx::CharSkin>(cache);
}

BandView::BandView(gfx::SceneCache& cache) : cache_(cache) {
    dynamic_ = std::make_unique<gfx::DynamicMesh>(cache.device());
    skin_ = std::make_unique<gfx::CharSkin>(cache);
}

BandView::~BandView() = default;

const scene::Environ* BandView::environFor(const scene::Object* slot, const scene::Environ* fallback) const {
    Band* band = world_ ? world_->band : nullptr;
    Band::Member* m = band ? band->memberOf(slot) : nullptr;
    if (!m || !m->character) return nullptr;
    const chr::Character& c = *m->character;
    return c.shotEnviron ? c.shotEnviron : c.slotEnviron ? c.slotEnviron : fallback;
}

bool BandView::draw(gfx::MaterialRenderer& mr, const scene::Object* slot, const scene::Environ* fallback, const gfx::Camera& camera,
                    bool hdr, const std::function<void(const scene::Environ*, const float*)>& selectEnv) {
    Band* band = world_ ? world_->band : nullptr;
    Band::Member* m = band ? band->memberOf(slot) : nullptr;
    if (!m || !m->character) return false;
    chr::Character& c = *m->character;
    if (!c.visible) return true;
    // A shot's env_override for this member (band_norim.env...) over its slot's.
    // The environ selected at the character's root (its feet) [C, spec
    // gd09_venue_light.md section 0]: where its fake spots are evaluated.
    const scene::Xfm root = c.xfm();
    selectEnv(c.shotEnviron ? c.shotEnviron : c.slotEnviron ? c.slotEnviron : fallback, root.pos.data());
    drawCharacter(mr, c, camera, hdr);
    if (!m->fx.empty()) drawFx(mr, c, m, camera);
    return true;
}

void BandView::drawFx(gfx::MaterialRenderer& mr, chr::Character& c, const void* member, const gfx::Camera& camera) {
    const auto* m = static_cast<const Band::Member*>(member);
    if (!particles_) particles_ = std::make_unique<gfx::ParticleRenderer>(cache_.device());
    particles_->setHdr(hdr_);
    const double now = world_ ? world_->seconds() : 0.0;
    for (const auto& [name, f] : m->fx) {
        if (!f || !f->obj || !f->milo) continue;
        FxState& st = fx_[f.get()];
        if (st.parts.empty()) {
            uint32_t seed = 11;
            for (const auto& o : f->milo->root().objects)
                if (o->as<scene::ParticleSys>() || o->as<scene::ParticleSysAnim>()) st.parts.add(o.get(), seed++);
            if (st.parts.empty()) continue;
        }
        // The animatables (the AnimFilters over the MatAnims, the particle
        // systems) from frame 0 at each start, on the world clock's forward
        // steps (the band enters before a song resets that clock).
        if (st.start != f->start) st.start = f->start, st.elapsed = 0, st.last = now;
        if (now > st.last && now - st.last < 1.0) st.elapsed += now - st.last;
        st.last = now;
        const float frame = float(st.elapsed * 30.0);
        // The MatAnims run through their AnimFilters (x.filt over x.mnm) when
        // the effect has filters [I: the filters' targets].
        bool filters = false;
        for (const auto& o : f->milo->root().objects) filters = filters || o->cls == "AnimFilter";
        for (const auto& o : f->milo->root().objects)
            if (o->cls == "AnimFilter" || (!filters && o->as<scene::MatAnim>()) || o->as<scene::ParticleSysAnim>() || o->as<scene::ParticleSys>())
                st.pose.setFrame(o.get(), frame);
        scene::Xfm parent = c.xfm();
        if (!f->obj->rnd.trans.parent.empty()) c.worldOf(f->obj->rnd.trans.parent, parent);
        const scene::Xfm base = scene::compose(f->obj->rnd.trans.local, parent);
        st.parts.sync(st.pose);
        st.parts.setEmitting(f->on);
        st.parts.update(st.pose, base, float(now * 30.0));
        const int before = particles_->drawnParticles();
        st.parts.draw(*particles_, mr, cache_, camera, Mat4::identity(), &st.pose);
        fxParticles_ += particles_->drawnParticles() - before;
    }
}

void BandView::drawCharacter(gfx::MaterialRenderer& mr, chr::Character& c, const gfx::Camera& camera, bool hdr) {
    hdr_ = hdr;
    // Character::DrawShowing 0x82153090: the LOD, then the directory.
    c.updateLod(screenSize(camera, c.worldSphere()));
    // Its skins (the TexRenderers' proxies) into their textures first.
    skin_->update(mr, c);
    for (const scene::Mesh* m : meshesToDraw(c, world_ ? &world_->pose() : nullptr)) drawMesh(mr, c, *m);
}

void BandView::drawCharacterAt(gfx::MaterialRenderer& mr, chr::Character& c, const scene::Xfm& place, bool hdr, bool first) {
    hdr_ = hdr;
    if (first) {
        instMeshes_ = meshesToDraw(c, world_ ? &world_->pose() : nullptr);
        instSkin_.clear();
    }
    instance_ = &place;
    reuseSkin_ = !first;
    for (const scene::Mesh* m : instMeshes_) drawMesh(mr, c, *m);
    instance_ = nullptr;
    reuseSkin_ = false;
}

void BandView::drawShadow(gfx::MaterialRenderer& mr, chr::Character& c, const std::array<float, 3>& dir, bool hdr) {
    const scene::Group* g = c.shadowGroup();
    if (!g) return;
    hdr_ = hdr;
    flatten_ = true, flatDir_ = dir, flatZ_ = c.xfm().pos[2] + 1.5f;
    std::vector<const scene::Mesh*> meshes;
    std::function<void(const scene::Group*, int)> walk = [&](const scene::Group* grp, int depth) {
        if (depth > 8) return;
        for (const std::string& n : grp->objects) {
            const scene::Object* o = c.dir().get(n);
            if (!o) continue;
            if (auto* m = o->as<scene::Mesh>()) meshes.push_back(m);
            else if (auto* sub = o->as<scene::Group>(); sub && sub != grp) walk(sub, depth + 1);
        }
    };
    walk(g, 0);
    for (const scene::Mesh* m : meshes) drawMesh(mr, c, *m);
    flatten_ = false;
}

// A world transform pushed along the light onto z = flatZ_: each row of the
// rotation loses its height through the light's direction, as the
// shear of 0x82151B98 (P' = P - dir (P.z - plane) / dir.z).
scene::Xfm BandView::flattened(scene::Xfm x) const {
    if (!flatten_) return x;
    const float dx = flatDir_[0] / flatDir_[2], dy = flatDir_[1] / flatDir_[2];
    for (int r = 0; r < 3; ++r) {
        const float h = x.rot[size_t(r * 3 + 2)];
        x.rot[size_t(r * 3)] -= dx * h, x.rot[size_t(r * 3 + 1)] -= dy * h, x.rot[size_t(r * 3 + 2)] = 0;
    }
    const float h = x.pos[2] - flatZ_;
    x.pos[0] -= dx * h, x.pos[1] -= dy * h, x.pos[2] = flatZ_;
    return x;
}

namespace {

void collect(const chr::Character& c, const gfx::ScenePose* pose, const scene::Object* o, int depth, std::vector<const scene::Mesh*>& out) {
    // The character's own showing (Character::DrawShowing: its LOD switch
    // sets the group's flag, 0x82151DE0) wins over the world pose's, which
    // only knows the saved flag (lod1.grp is saved hidden): otherwise a
    // lower LOD (set_min_lod 1 in the band_POV shots, or distance) drew
    // nothing and the band vanished, filmed from behind.
    if (!o || depth > 16 || !c.showing(o)) return;
    if (pose && !c.showingSet(o) && !pose->showing(o)) return;
    if (auto* m = o->as<scene::Mesh>()) {
        out.push_back(m);
    } else if (auto* g = o->as<scene::Group>()) {
        if (g == c.shadowGroup()) return;
        // draw_only (RndGroup, RB rev 13): only that member draws.
        const std::string only = c.drawOnly(*g);
        for (const std::string& n : g->objects) {
            if (!only.empty() && n != only) continue;
            if (const scene::Object* x = c.dir().get(n); x && x != g) collect(c, pose, x, depth + 1, out);
        }
    }
}

}  // namespace

std::vector<const scene::Mesh*> BandView::meshesToDraw(const chr::Character& c, const gfx::ScenePose* pose) {
    const scene::Directory& d = c.dir();
    std::set<const scene::Object*> children;
    std::vector<const scene::Object*> roots;
    for (const auto& o : d.objects) {
        if (auto* g = o->as<scene::Group>())
            for (const std::string& n : g->objects)
                if (const scene::Object* x = d.get(n); x && x != g) children.insert(x);
    }
    for (const auto& o : d.objects) {
        if (!o->decoded || children.count(o.get())) continue;
        if (o.get() == c.shadowGroup()) continue;
        if (o->as<scene::Mesh>() || o->as<scene::Group>()) roots.push_back(o.get());
    }
    std::stable_sort(roots.begin(), roots.end(), [](const scene::Object* a, const scene::Object* b) {
        const scene::Draw* da = gfx::drawOf(a);
        const scene::Draw* db = gfx::drawOf(b);
        return (da ? da->order : 0) < (db ? db->order : 0);
    });
    std::vector<const scene::Mesh*> out;
    for (const scene::Object* o : roots) collect(c, pose, o, 0, out);
    return out;
}

bool BandView::cpuSkinned(const scene::Mesh& geom) {
    auto it = cpuSkin_.find(&geom);
    if (it != cpuSkin_.end() && it->second.uid == geom.uid) return it->second.cpu;
    if (it != cpuSkin_.end()) cpuSkin_.erase(it);  // another mesh at a freed one's address
    CpuSkin& cs = cpuSkin_[&geom];
    cs.uid = geom.uid;
    cs.cpu = geom.bones.size() > 4;
    for (const auto& v : geom.verts)
        for (int k = 0; k < 4 && !cs.cpu; ++k)
            if (v.color[k] > 0 && v.bones[k] != k) cs.cpu = true;
    // r69 B3 development aid: GD09_MESHWEIGHTS=<part of a mesh name>: logs,
    // once per matching mesh, each skin bone's share (vertices it dominates,
    // weight sum, those vertices' position box).
    if (static const char* mw = SDL_getenv("GD09_MESHWEIGHTS"); mw && *mw && geom.name.find(mw) != std::string::npos) {
        struct Acc { int dom = 0, back = 0; double sum = 0, backSum = 0; float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f}; };
        std::vector<Acc> acc(geom.bones.size() + 1);
        for (const auto& v : geom.verts) {
            int best = -1;
            float bw = 0;
            for (int k = 0; k < 4; ++k) {
                const size_t bi = v.bones[k] < geom.bones.size() ? v.bones[k] : geom.bones.size();
                if (v.color[k] > 0) acc[bi].sum += v.color[k];
                if (v.color[k] > 0 && v.pos[1] < -3.0f) acc[bi].backSum += v.color[k];
                if (v.color[k] > bw) bw = v.color[k], best = int(bi);
            }
            if (best < 0) best = int(geom.bones.size());
            Acc& a = acc[size_t(best)];
            ++a.dom;
            a.back += v.pos[1] < -3.0f;
            for (int c = 0; c < 3; ++c) a.lo[c] = std::min(a.lo[c], v.pos[c]), a.hi[c] = std::max(a.hi[c], v.pos[c]);
        }
        SDL_Log("meshweights %s: %zu verts, %zu bones", geom.name.c_str(), geom.verts.size(), geom.bones.size());
        for (size_t i = 0; i < acc.size(); ++i)
            SDL_Log("meshweights   %-18s dominant %5d (y < -3: %4d, weight %6.1f)  weight sum %8.1f  box (%.1f %.1f %.1f)..(%.1f %.1f %.1f)",
                    i < geom.bones.size() ? geom.bones[i].name.c_str() : "(none)", acc[i].dom, acc[i].back, acc[i].backSum, acc[i].sum, acc[i].lo[0], acc[i].lo[1],
                    acc[i].lo[2], acc[i].hi[0], acc[i].hi[1], acc[i].hi[2]);
    }
    if (cs.cpu) {
        cs.packed = gfx::packVertices(geom);
        cs.indices.reserve(geom.faces.size() * 3);
        for (const auto& f : geom.faces) cs.indices.insert(cs.indices.end(), {f[0], f[1], f[2]});
        cs.mesh = std::make_unique<gfx::DynamicMesh>(cache_.device());
    }
    return cs.cpu;
}

gfx::GpuMesh BandView::skinOnCpu(const scene::Mesh& geom, chr::Skeleton& sk) {
    CpuSkin& cs = cpuSkin_[&geom];
    std::vector<scene::Xfm> xf(geom.bones.size());
    for (size_t i = 0; i < geom.bones.size(); ++i) {
        const int b = sk.find(geom.bones[i].name);
        xf[i] = flattened(b >= 0 ? scene::compose(geom.bones[i].offset, sk.world(b)) : sk.root());
        // Development aid: GD09_SKINLOG=1 logs each skin bone once (missing, or far from its bind).
        if (static const bool skinLog = SDL_getenv("GD09_SKINLOG") != nullptr; skinLog && cs.logged.insert(i).second)
            SDL_Log("skinbone %s %s: %s", geom.name.c_str(), geom.bones[i].name.c_str(), b >= 0 ? "ok" : "MISSING");
    }
    std::vector<float>& out = cs.work;
    out = cs.packed;
    const size_t n = std::min(geom.verts.size(), out.size() / 16);
    for (size_t i = 0; i < n; ++i) {
        const scene::MeshVertex& v = geom.verts[i];
        float* o = &out[i * 16];
        float w[4] = {v.color[0], v.color[1], v.color[2], v.color[3]};
        // gd09 C9 (C8 item 7's last spike): a weight whose bone index is past
        // the mesh's bone list is dropped (it took bone 0's transform and
        // flung the vertex) [I]. GD09_SKINOOB_LEGACY=1: bone 0, as before.
        static const bool oobLegacy = SDL_getenv("GD09_SKINOOB_LEGACY") != nullptr;
        if (!oobLegacy)
            for (int k = 0; k < 4; ++k)
                if (w[k] > 0 && v.bones[k] >= xf.size()) {
                    if (static const bool skinLog = SDL_getenv("GD09_SKINLOG") != nullptr; skinLog && cs.oob.insert(i).second)
                        SDL_Log("skinvert %s %zu: weight %d (%.3f) on bone %u of %zu", geom.name.c_str(), i, k, double(w[k]), unsigned(v.bones[k]), xf.size());
                    w[k] = 0;
                }
        float sum = w[0] + w[1] + w[2] + w[3];
        if (sum <= 1e-6f) w[0] = 1, sum = 1;
        float p[3] = {0, 0, 0}, nr[3] = {0, 0, 0}, t[3] = {0, 0, 0};
        for (int k = 0; k < 4; ++k) {
            if (w[k] <= 0) continue;
            const size_t bi = v.bones[k] < xf.size() ? v.bones[k] : 0;
            const scene::Xfm& x = xf[bi];
            const float wk = w[k] / sum;
            for (int c = 0; c < 3; ++c) {
                p[c] += wk * (v.pos[0] * x.rot[size_t(c)] + v.pos[1] * x.rot[size_t(3 + c)] + v.pos[2] * x.rot[size_t(6 + c)] + x.pos[size_t(c)]);
                nr[c] += wk * (v.normal[0] * x.rot[size_t(c)] + v.normal[1] * x.rot[size_t(3 + c)] + v.normal[2] * x.rot[size_t(6 + c)]);
                t[c] += wk * (o[12] * x.rot[size_t(c)] + o[13] * x.rot[size_t(3 + c)] + o[14] * x.rot[size_t(6 + c)]);
            }
        }
        const float nl = std::sqrt(nr[0] * nr[0] + nr[1] * nr[1] + nr[2] * nr[2]);
        const float tl = std::sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
        for (int c = 0; c < 3; ++c) {
            o[c] = p[c];
            o[3 + c] = nl > 0 ? nr[c] / nl : 0;
            o[12 + c] = tl > 0 ? t[c] / tl : 0;
        }
        o[6] = o[7] = o[8] = o[9] = 1;  // the weights were in the colour
    }
    return cs.mesh->upload(out, cs.indices);
}

void BandView::drawMesh(gfx::MaterialRenderer& mr, chr::Character& c, const scene::Mesh& m) {
    const gfx::GpuMesh* cached = cache_.mesh(&m);
    if (!cached || !m.dir) return;
    // r68 A6 development aid: GD09_BANDHIDE=<a,b,...>: band meshes whose
    // name or one of whose skin bones' names holds one of them are not
    // drawn (the hair mask); GD09_BANDHIDE=? logs each mesh and its bones once.
    // GD09_BANDHIDE_AT=<song seconds>: only from then on.
    static const double hideAt = SDL_getenv("GD09_BANDHIDE_AT") ? std::atof(SDL_getenv("GD09_BANDHIDE_AT")) : -1e30;
    if (static const char* hide = SDL_getenv("GD09_BANDHIDE"); hide && *hide && chr::hairLogClock() >= hideAt) {
        static std::set<const scene::Mesh*> logged;
        const scene::Mesh* g0 = gfx::meshGeometry(&m);
        if (hide[0] == '?') {
            if (logged.insert(&m).second) {
                std::string b;
                for (const auto& bn : g0->bones) b += " " + bn.name;
                SDL_Log("bandmesh %s: %s, %zu bones:%s", c.name().c_str(), m.name.c_str(), g0->bones.size(), b.c_str());
            }
        } else {
            for (std::string all = hide, part; !all.empty();) {
                const size_t k = all.find(',');
                part = all.substr(0, k), all = k == std::string::npos ? "" : all.substr(k + 1);
                if (part.empty()) continue;
                if (m.name.find(part) != std::string::npos) return;
                for (const auto& bn : g0->bones)
                    if (bn.name.find(part) != std::string::npos) return;
            }
        }
    }
    gfx::GpuMesh g = *cached;
    const scene::Mesh* geom = gfx::meshGeometry(&m);
    const gfx::ScenePose* pose = world_ ? &world_->pose() : nullptr;
    if (pose)
        if (const gfx::ScenePose::MeshAnimState* ma = pose->meshAnim(&m); ma && ma->anim) {
            const std::vector<float> v = gfx::meshAnimVertices(*geom, *ma->anim, ma->frame);
            std::vector<uint16_t> idx;
            idx.reserve(geom->faces.size() * 3);
            for (const auto& f : geom->faces) idx.insert(idx.end(), {f[0], f[1], f[2]});
            g = dynamic_->upload(v, idx);
            g.skinned = !geom->bones.empty();
        }
    chr::Skeleton& sk = c.skeleton();
    Mat4 bones[4];
    const int self = sk.find(m.name);
    const scene::Xfm world = self >= 0 ? sk.world(self) : sk.root();
    bones[0] = gfx::toMat4(flattened(world));
    if (instance_) bones[0] = gfx::toMat4(scene::compose(world, *instance_));
    int boneCount = 1;
    if (g.skinned && !geom->bones.empty() && cpuSkinned(*geom)) {
        // Rock Band's meshes index any number of bones per vertex (four u16
        // indices into the mesh's bone list, docs/formats.md) where the
        // shader's palette has four: skinned here on the CPU, in world space.
        if (instance_) {
            // drawCharacterAt: skinned once at the root, placed by the matrix.
            auto it = instSkin_.find(geom);
            if (reuseSkin_ && it != instSkin_.end()) g = it->second;
            else g = instSkin_[geom] = skinOnCpu(*geom, sk);
            bones[0] = gfx::toMat4(*instance_);
        } else {
            g = skinOnCpu(*geom, sk);
            bones[0] = gfx::toMat4(flattened(scene::Xfm{}));
        }
        g.skinned = false;
    } else if (g.skinned && !geom->bones.empty()) {
        boneCount = int(std::min<size_t>(geom->bones.size(), 4));
        for (int i = 0; i < boneCount; ++i) {
            const auto& bone = geom->bones[size_t(i)];
            const int b = sk.find(bone.name);
            bones[i] = b >= 0 ? gfx::toMat4(flattened(scene::compose(bone.offset, sk.world(b)))) : bones[0];
            if (instance_ && b >= 0) bones[i] = gfx::toMat4(scene::compose(scene::compose(bone.offset, sk.world(b)), *instance_));
        }
    } else {
        if (instance_) bones[0] = gfx::toMat4(scene::compose(world, *instance_));
        g.skinned = false;
    }
    gfx::DrawContext ctx;
    ctx.bones = boneCount;
    ctx.hdr = hdr_;
    const scene::Mat* mat = m.dir->resolve<scene::Mat>(m.mat);
    if (!mat) {
        if (!m.mat.empty()) gfx::shaderaudit::note("band mesh without its material", m.name + " (" + m.mat + ")");  // none named: the data's
        mr.draw(g, bones, gfx::Material{}, ctx);
        ++meshes_;
        return;
    }
    for (int pass = 0; mat && pass < 4; ++pass) {
        gfx::Material gm = cache_.material(*mat, matPose ? matPose : pose);
        skin_->apply(*mat, gm);
        gm.band = true;
        if (forceAlphaWrite) gm.alphaWrite = true;
        if (crowdTint && gm.diffuseTex) {
            gm.twoColorAlpha = true;
            gm.opaqueDiffuse = false;
            gm.twoColorMask = {};
            for (int k = 0; k < 3; ++k) gm.color2[k] = gm.color[k], gm.color[k] *= crowdTint[k];
        }
        // r70 rule 3 development aid: GD09_DRAWLOG=<mesh substring> also logs
        // the band's meshes (CPU-skinned too) whenever what they send changes.
        if (static const char* drawLog = SDL_getenv("GD09_DRAWLOG"); drawLog && m.name.find(drawLog) != std::string::npos) {
            static std::map<std::string, std::string> last;
            const gfx::LightEnv& le = mr.lightEnv();
            char buf[640];
            SDL_snprintf(buf, sizeof buf,
                         "mat %s pass %d diff %u norm %u spec %u cdiff %u env %u mask %u col %.3f %.3f %.3f two %d/%d c2 %.3f %.3f %.3f opaque %d specrgb %.2f %.2f %.2f pow %.1f "
                         "blend %d ppl %d bones %d cpu %d | amb %.3f %.3f %.3f dir %d n %d proj %d spot %u %u %u",
                         mat->name.c_str(), pass, gm.diffuseTex.id, gm.normalMap.id, gm.specularMap.id, gm.customDiffuseMap.id, gm.environMap.id, gm.twoColorMask.id,
                         double(gm.color[0]), double(gm.color[1]), double(gm.color[2]), int(mat->twoColor), int(gm.twoColorAlpha), double(gm.color2[0]), double(gm.color2[1]),
                         double(gm.color2[2]), int(gm.opaqueDiffuse), double(gm.specularRgb[0]), double(gm.specularRgb[1]), double(gm.specularRgb[2]), double(gm.specularPower),
                         int(gm.blend), int(gm.perPixelLit), ctx.bones, int(boneCount == 1 && geom && !geom->bones.empty()), double(le.envAmbient.x), double(le.envAmbient.y),
                         double(le.envAmbient.z), int(le.directional), le.lightCount, le.projectedCount, le.spot[0].id, le.spot[1].id, le.spot[2].id);
            std::string s = buf;
            for (int i = 0; i < std::min(le.lightCount, 7); ++i) {
                SDL_snprintf(buf, sizeof buf, " L%d %.2f %.2f %.2f c %.3f %.3f %.3f", i, double(le.lights[i].vec.x), double(le.lights[i].vec.y), double(le.lights[i].vec.z),
                             double(le.lights[i].color.x), double(le.lights[i].color.y), double(le.lights[i].color.z));
                s += buf;
            }
            std::string& l = last[c.name() + "/" + m.name + "#" + std::to_string(pass)];
            if (l != s) l = s, SDL_Log("drawlog band %s/%s: %s", c.name().c_str(), m.name.c_str(), s.c_str());
        }
        mr.draw(g, bones, gm, ctx);
        if (mat->nextPass.empty() || !mat->dir) break;
        const scene::Mat* next = mat->dir->resolve<scene::Mat>(mat->nextPass);
        mat = next != mat ? next : nullptr;
    }
    ++meshes_;
}
