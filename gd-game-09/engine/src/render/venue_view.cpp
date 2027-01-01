// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/venue_view.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>

#include "app_ids.h"
#include "char/char_objects.h"
#include "data/game_data.h"
#include "devaids/screenshot.h"
#include "game/band.h"
#include "game/camera_director.h"
#include "game/crowd.h"
#include "game/world.h"
#include "render/band_view.h"
#include "render/canvas.h"
#include "render/core_backend.h"
#include "render/crowd_view.h"
#include "render/renderer.h"
#include "scene/ui_objects.h"

using gfx::Mat4;

namespace {

bool drawable(const scene::Object* o) {
    return o->as<scene::Mesh>() || o->as<scene::Group>() || o->as<scene::ParticleSys>() || o->as<scene::WorldCrowd>() ||
           o->as<scene::CharacterObj>() ||  // a band slot (render/band_view.h)
           o->as<scene::ScreenMask>() ||    // RB2's music-video venues: background colours, overlays
           (o->as<scene::DirObj>() && !o->as<scene::DirObj>()->own);
}

const scene::Environ* dirEnv(const scene::Directory& d) {
    const auto* own = d.self ? d.self->as<scene::DirObj>() : nullptr;
    if (!own || !own->hasRnd || own->rnd.environment.empty()) return nullptr;
    return d.resolve<scene::Environ>(own->rnd.environment);
}

// SpotlightDrawer rev 4's proxy (the record's last name; "" when unreadable).
std::string spotlightDrawerProxy(const std::vector<unsigned char>& rec) {
    auto u32 = [&](size_t p) {
        return uint32_t(rec[p]) << 24 | uint32_t(rec[p + 1]) << 16 | uint32_t(rec[p + 2]) << 8 | uint32_t(rec[p + 3]);
    };
    if (rec.size() < 4 || u32(0) != 4) return {};
    size_t pos = 4;
    scene::Draw draw;
    try {
        scene::readDrawAt(rec, pos, draw);
    } catch (const std::exception&) {
        return {};
    }
    pos += 8 * 4;  // total, base_intensity, smoke_intensity, f32, color
    std::string name;
    for (int k = 0; k < 2; ++k) {
        if (pos + 4 > rec.size()) return {};
        const uint32_t n = u32(pos);
        if (n > rec.size() - pos - 4) return {};
        name.assign(reinterpret_cast<const char*>(rec.data() + pos + 4), n);
        pos += 4 + n;
    }
    return name;
}

// A directory's draw list: its drawables less those its Groups draw, by
// draw_order (stable: table order within one order).
std::vector<const scene::Object*> drawList(const std::vector<const scene::Directory*>& dirs,
                                          std::vector<const scene::Object*>* sdProxies = nullptr) {
    static const bool sdLegacy = SDL_getenv("GD09_SD_PROXY_LEGACY") != nullptr;
    std::set<const scene::Object*> children;
    std::vector<const scene::Object*> all;
    // A TexRenderer's draw (rev 3: its draw, then its output texture) goes
    // into that texture, not into the world: RB's tattoo and vehicle
    // directories (small_club_02's tattoos_a, vehicles) drew over the whole
    // venue [I: RndTexRenderer as the UI's RenderDir, render/ui_view.cpp].
    std::set<const scene::Directory*> rendered;
    for (const scene::Directory* d : dirs)
        d->forEach([&](scene::Object& o) {
            // A SpotlightDrawer lists its proxy as its draw child (RB
            // ListDrawChildren 0x82299DD0 pushes the object's +0x5c; RndDir
            // SyncObjects 0x821B3A48 then drops it from the draw list) and its
            // DrawShowing is empty (vtable +0x10: 0x824A3138, blr) [C]: the
            // proxy, every venue type's stage fog / smoke group, is never
            // drawn (GD09-069). Record (Load 0x82299660, rev 4) [C]: u32 4,
            // Draw, total, base_intensity, smoke_intensity, f32, color, then
            // two object names, the proxy the second.
            if (o.cls == "SpotlightDrawer" && o.dir) {
                const std::string proxy = spotlightDrawerProxy(o.record);
                if (const scene::Object* c = proxy.empty() ? nullptr : o.dir->resolve(proxy)) {
                    if (!sdLegacy) children.insert(c);
                    if (sdProxies) sdProxies->push_back(c);
                }
                return;
            }
            if (o.cls != "TexRenderer" || !o.dir) return;
            for (const std::string& n : scene::recordNames(o.record)) {
                if (const scene::Object* c = o.dir->resolve(n); c && c != &o) children.insert(c);
                for (const auto& [owner, sub] : o.dir->subdirs)
                    if (sub && owner == n) rendered.insert(sub.get());
            }
        });
    auto inRendered = [&](const scene::Directory* d) {
        for (; d; d = d->parent)
            if (rendered.count(d)) return true;
        return false;
    };
    // A Character's own directory (inline, owned by its Character object:
    // the crowd's archetypes crowd_male_02 .. crowd_female_05 under "chars")
    // draws through that Character (the band's slots: BandView; the crowd's
    // archetypes: CrowdView's cards and 3D placements), never as the venue's
    // roots: their hands.grp (clap / fist / horns / lighter, in no group of
    // the directory) stood in the bind pose at the world origin, in front of
    // the stage, and filled close shots from the floor (coop_v_c05: a fan's
    // back and raised fist over the singer) [C data: the owner's class] (C13).
    auto inCharacter = [](const scene::Directory* d) {
        for (; d && d->parent; d = d->parent)
            for (const auto& [owner, sub] : d->parent->subdirs)
                if (sub.get() == d)
                    if (const scene::Object* o = d->parent->get(owner); o && o->as<scene::CharacterObj>()) return true;
        return false;
    };
    for (const scene::Directory* d : dirs)
        d->forEach([&](scene::Object& o) {
            if (!o.decoded || inRendered(o.dir) || inCharacter(o.dir)) return;
            if (auto* g = o.as<scene::Group>())
                for (const std::string& n : g->objects)
                    if (const scene::Object* c = g->dir ? g->dir->resolve(n) : nullptr; c && c != g) children.insert(c);
            // A spotlight's can and additional objects are its draw children (0x822348F8).
            if (auto* s = o.as<scene::Spotlight>()) {
                if (const scene::Object* c = s->dir && !s->lightCan.empty() ? s->dir->resolve(s->lightCan) : nullptr) children.insert(c);
                for (const std::string& n : s->additionalObjects)
                    if (const scene::Object* c = s->dir ? s->dir->resolve(n) : nullptr) children.insert(c);
            }
            if (drawable(&o)) all.push_back(&o);
        });
    std::vector<const scene::Object*> roots;
    for (const scene::Object* o : all)
        if (!children.count(o)) roots.push_back(o);
    // C46: at one draw order a venue's ScreenMasks draw after the other
    // directories' objects (the band, the crowd): video_02's traced frames
    // draw the band silhouettes, then overlay_film_grain (last but one), then
    // transitions_fake.mask's +0.8 green last, so the silhouettes turn dark
    // green (16 96 48) [C rev 2 trace, docs/spec/gd09_postproc_fx.md section
    // 4]. GD09_MASK_ORDER_LEGACY=1: table order only.
    static const bool maskOrderLegacy = SDL_getenv("GD09_MASK_ORDER_LEGACY") != nullptr;
    std::stable_sort(roots.begin(), roots.end(), [](const scene::Object* a, const scene::Object* b) {
        const scene::Draw* da = gfx::drawOf(a);
        const scene::Draw* db = gfx::drawOf(b);
        const float oa = da ? da->order : 0, ob = db ? db->order : 0;
        if (oa != ob || maskOrderLegacy) return oa < ob;
        return !a->as<scene::ScreenMask>() && b->as<scene::ScreenMask>();
    });
    return roots;
}

}  // namespace

VenueView::VenueView(World& world, gfx::SceneCache& cache) : world_(world), cache_(cache) {
    cache.markVenue();
    particleRenderer_ = std::make_unique<gfx::ParticleRenderer>(cache.device());
    dynamic_ = std::make_unique<gfx::DynamicMesh>(cache.device());
    maskMesh_ = std::make_unique<gfx::DynamicMesh>(cache.device());
    spotlights_ = std::make_unique<gfx::SpotlightView>(world, cache);
    crowdView_ = std::make_unique<CrowdView>(world, cache);
    bandView_ = std::make_unique<BandView>(world, cache);
    spotlights_->setBandView(bandView_.get());
    build();
    buildMovies();
    setShot(world_.firstShot());
}

VenueView::~VenueView() {
    for (const TexRender& t : texRenders_)
        if (t.id) cache_.device().destroyTarget(t.id);
}

void VenueView::build() {
    Venue& v = world_.venue();
    static const bool texRigLegacy = SDL_getenv("GD09_TEXRIG_LEGACY") != nullptr;
    // The chain: one draw list over every directory (FindObject's view).
    std::vector<const scene::Directory*> dirs;
    for (const auto& p : v.parts()) dirs.push_back(&p.milo->root());
    std::vector<const scene::Object*> proxies;
    for (const scene::Object* o : drawList(dirs, &proxies)) {
        const scene::Environ* env = o->dir ? dirEnv(*o->dir) : nullptr;
        roots_.push_back({o, env});
    }
    if (SDL_getenv("GD09_VENUELOG"))
        for (const Root& r : roots_) {
            const scene::Draw* dr = gfx::drawOf(r.object);
            SDL_Log("venue root %s (%s) order %g dir %s", r.object->name.c_str(), r.object->cls.c_str(), dr ? double(dr->order) : 0.0,
                    r.object->dir && r.object->dir->self ? r.object->dir->self->name.c_str() : "-");
        }
    if (SDL_getenv("GD09_VENUELOG"))
        for (const Root& r : roots_)
            if (auto* sm = r.object->as<scene::ScreenMask>()) {
                const scene::Mat* mat = sm->dir && !sm->mat.empty() ? sm->dir->resolve<scene::Mat>(sm->mat) : nullptr;
                SDL_Log("venue mask %s: order %g showing %d colour %.2f %.2f %.2f %.2f rect %.2f %.2f %.2f %.2f mat %s blend %d colour %.2f %.2f %.2f %.2f tex '%s'",
                        sm->name.c_str(), double(sm->draw.order), int(sm->draw.showing), double(sm->color[0]), double(sm->color[1]),
                        double(sm->color[2]), double(sm->color[3]), double(sm->screenRect[0]), double(sm->screenRect[1]),
                        double(sm->screenRect[2]), double(sm->screenRect[3]), sm->mat.c_str(), mat ? mat->blend : -1,
                        mat ? double(mat->color[0]) : -1.0, mat ? double(mat->color[1]) : -1.0, mat ? double(mat->color[2]) : -1.0,
                        mat ? double(mat->color[3]) : -1.0, mat ? mat->diffuseTex.c_str() : "");
            }
    // The shots' postproc_overrides (RB2 CamShot rev 36): those objects draw
    // after the post-process, over the graded picture (render order [I]: the
    // captures' vignette darkens the graded band and backgrounds alike, the
    // dark band stays green (0 109 46 centre, 0 62 24 corners), which no
    // multiply before the grade's bias gives).
    v.forEach([&](scene::Object& o) {
        if (auto* s = o.as<scene::CamShot>())
            for (const std::string& n : s->postProcOverrides) {
                if (const scene::Object* x = s->dir ? s->dir->resolve(n) : nullptr) postListed_.insert(x);
                else if (const scene::Object* y = v.find(n)) postListed_.insert(y);
            }
    });
    // The walks' check (rb_look): every SpotlightDrawer proxy out of the list.
    sdProxies_ = int(proxies.size()), sdProxiesListed_ = 0;
    for (const Root& r : roots_) sdProxiesListed_ += int(std::count(proxies.begin(), proxies.end(), r.object));
    // The venue's SpotlightDrawer (one per venue type's lighting milo) and
    // its proxy for RB's beams (render/spotlight_view.h, GD09-093).
    for (const scene::Directory* d : dirs) {
        if (spotlights_->drawerProxy()) break;
        d->forEach([&](scene::Object& o) {
            if (o.cls != "SpotlightDrawer" || !o.dir || spotlights_->drawerProxy()) return;
            gfx::DrawerParams dp;
            if (!gfx::readDrawerParams(o.record, dp)) return;
            spotlights_->setDrawer(&o, dp.proxy.empty() ? nullptr : o.dir->resolve(dp.proxy));
        });
    }
    // The venue's TexRenderers drawing a band member through a camera of
    // their own (RB2's video_03: rendered_screen_rect.rndtex, cam Cam.cam,
    // into rendered_screen_rec.tex, which the rendered_screen_* meshes'
    // materials show; the band shots hide the members themselves and show
    // the screens) [C data]. The characters' skin renderers name no camera.
    if (SDL_getenv("GD09_VENUELOG"))
        for (const scene::Directory* d : dirs)
            d->forEach([&](scene::Object& o) {
                auto* t = o.as<scene::TexRenderer>();
                if (!t || o.as<scene::PatchRenderer>() || !o.dir) return;
                std::string path;
                for (const scene::Directory* q = o.dir; q; q = q->parent) path += "/" + q->name;
                const scene::Object* dr = o.dir->resolve(t->drawName);
                SDL_Log("venue texrenderer listed %s (dirs %s): draw '%s' (%s) cam '%s' out '%s' showing %d force %d", o.name.c_str(), path.c_str(),
                        t->drawName.c_str(), dr ? dr->cls.c_str() : "-", t->cam.c_str(), t->outputTexture.c_str(), int(t->draw.showing), int(t->force));
                if (!t->decoded) {
                    std::string hx;
                    for (size_t i = 0; i < t->record.size() && i < 200; ++i) {
                        char h[4];
                        SDL_snprintf(h, sizeof h, "%02x", t->record[i]);
                        hx += h;
                    }
                    SDL_Log("venue texrenderer %s rev %u undecoded (%s) %zu bytes: %s", o.name.c_str(), t->version, t->error.c_str(), t->record.size(), hx.c_str());
                }
            });
    for (const scene::Directory* d : dirs)
        d->forEach([&](scene::Object& o) {
            auto* t = o.as<scene::TexRenderer>();
            if (!t || o.as<scene::PatchRenderer>() || !o.dir) return;
            const scene::Object* drawn = o.dir->resolve(t->drawName);
            if (!drawn) drawn = v.find(t->drawName);
            if (!drawn) return;
            const scene::Cam* named = t->cam.empty() ? nullptr : o.dir->resolve<scene::Cam>(t->cam);
            const bool member = drawn->as<scene::CharacterObj>() != nullptr;
            const scene::Cam* own = nullptr;
            const scene::Object* camBase = nullptr;
            if (member) {
                if (!named) return;
            } else {
                // r67 A3: a rig rendered into a texture (big_club_06's
                // crows_flying.rndtex: cam empty, draw the crows_flying
                // RndDir, rendered through that directory's own Cam.cam;
                // bandname_gold.rndtex: bandname_render.cam, inside the
                // drawn group). GD09_TEXRIG_LEGACY=1: not rendered, and the
                // rig drawn in the world following the shot (the
                // background sheet).
                if (texRigLegacy) return;
                own = named;
                if (!own)
                    if (auto* dob = drawn->as<scene::DirObj>())
                        for (const auto& p : v.proxies())
                            if (p.object == dob) {
                                // The proxied directory's camera: the own record's
                                // second PostLoad name when it is a Cam, else its first Cam.
                                const scene::Directory& pd = p.milo->root();
                                const auto* rec = pd.self ? pd.self->as<scene::DirObj>() : nullptr;
                                if (rec && !rec->objectDir.postRef1.empty()) own = pd.get(rec->objectDir.postRef1) ? pd.get(rec->objectDir.postRef1)->as<scene::Cam>() : nullptr;
                                if (!own) {
                                    std::vector<scene::Cam*> cams = pd.all<scene::Cam>();
                                    if (!cams.empty()) own = cams.front();
                                }
                                camBase = dob;
                                break;
                            }
                if (!own) return;
            }
            const scene::Tex* out = o.dir->resolve<scene::Tex>(t->outputTexture);
            if (!out) return;
            TexRender tr;
            tr.renderer = t, tr.out = out;
            tr.ownCam = own, tr.camBase = camBase, tr.drawn = drawn;
            tr.w = out->width > 0 ? out->width : 512, tr.h = out->height > 0 ? out->height : 512;
            v.forEach([&](scene::Object& m) {
                if (auto* mat = m.as<scene::Mat>(); mat && mat->dir && !mat->diffuseTex.empty() && mat->dir->resolve<scene::Tex>(mat->diffuseTex) == out)
                    tr.mats.push_back(mat);
            });
            if (SDL_getenv("GD09_VENUELOG"))
                SDL_Log("venue tex renderer %s: draw %s cam %s -> %s %dx%d, %zu materials", o.name.c_str(), t->drawName.c_str(),
                        own ? own->name.c_str() : t->cam.c_str(), t->outputTexture.c_str(), tr.w, tr.h, tr.mats.size());
            texRenders_.push_back(std::move(tr));
        });
    // r67 A1 / A2: what a rig's TexRenderer draws (and every group member
    // under it) appears only through its texture, never in the world pass
    // (master_animation.grp holds crows_flying: it stays a target of the
    // animation and draws nothing); the rigs' Cams keep their own transform.
    {
        std::unordered_set<const scene::Object*> ownCams;
        std::vector<const scene::Object*> stack;
        for (const TexRender& tr : texRenders_) {
            if (!tr.ownCam) continue;
            ownCams.insert(tr.ownCam);
            stack.push_back(tr.drawn);
            if (auto* dob = tr.drawn->as<scene::DirObj>())
                for (const auto& p : v.proxies())
                    if (p.object == dob)
                        for (scene::Cam* c : p.milo->root().all<scene::Cam>()) ownCams.insert(c);
            // The rig's inline copy (the venue's sub-directory of the same name).
            for (const scene::Directory* d : dirs)
                for (const auto& [owner, sub] : d->subdirs)
                    if (sub && owner == tr.drawn->name)
                        for (scene::Cam* c : sub->all<scene::Cam>()) ownCams.insert(c);
        }
        while (!stack.empty()) {
            const scene::Object* o = stack.back();
            stack.pop_back();
            if (!o || !texOnly_.insert(o).second) continue;
            if (auto* g = o->as<scene::Group>())
                for (const std::string& n : g->objects)
                    if (const scene::Object* c = g->dir ? g->dir->resolve(n) : nullptr; c && c != g) stack.push_back(c);
        }
        world_.pose().setOwnCams(std::move(ownCams));
        if (SDL_getenv("GD09_VENUELOG"))
            for (const scene::Object* o : texOnly_) SDL_Log("venue tex-only (not drawn in the world) %s (%s)", o->name.c_str(), o->cls.c_str());
    }
    for (const auto& p : v.proxies()) {
        auto& list = proxyRoots_[p.object];
        for (const scene::Object* o : drawList({&p.milo->root()})) list.push_back({o, dirEnv(p.milo->root())});
    }
    // Every particle system of the venue as one running copy.
    v.forEach([&](scene::Object& o) {
        if (o.as<scene::ParticleSys>() || o.as<scene::ParticleSysAnim>()) particleSet_.add(&o, uint32_t(particleSet_.systems().size() + 7));
    });
    for (size_t i = 0; i < particleSet_.systems().size(); ++i) systemIndex_[&particleSet_.systems()[i].def()] = i;
    systemMilo_.assign(particleSet_.systems().size(), std::string());
    systemDrawn_.assign(particleSet_.systems().size(), 0);
    auto tag = [&](const scene::Milo& m, const std::string& path) {
        m.root().forEach([&](const scene::Object& o) {
            if (auto* p = o.as<scene::ParticleSys>())
                if (auto it = systemIndex_.find(p); it != systemIndex_.end()) systemMilo_[it->second] = path;
        });
    };
    for (const auto& p : v.parts()) tag(*p.milo, p.milo->path());
    for (const auto& p : v.proxies()) tag(*p.milo, p.path);
}

VenueView::PartProbe VenueView::particleProbe(const std::string& part) const {
    PartProbe r;
    for (size_t i = 0; i < systemMilo_.size(); ++i)
        if (systemMilo_[i].find(part) != std::string::npos) {
            const gfx::ParticleSystem& s = particleSet_.systems()[i];
            ++r.systems, r.started += s.started(), r.alive += s.count(), r.drawn += systemDrawn_[i];
        }
    return r;
}

bool venueObjectXfm(const World& world, const std::string& name, bool multiplayer, scene::Xfm& out, const std::string& subpart) {
    static const std::pair<const char*, uint32_t> kSlots[] = {{"guitarist0", 1},  {"guitarist1", 2}, {"singer", 4},
                                                              {"keyboard", 8},    {"bassist", 16},   {"drummer", 32}};
    const Venue& v = world.venue();
    // The band, when loaded: the member itself (game/band.h).
    if (world.band && world.band->objectXfm(name, subpart, out)) return true;
    for (const auto& [slot, flag] : kSlots) {
        if (name != slot) continue;
        const uint32_t want = multiplayer && flag == 1 ? 512u : flag;
        for (const scene::Waypoint* w : v.all<scene::Waypoint>())
            if (w->flags & want) {
                out = world.pose().world(w);
                return true;
            }
        return false;
    }
    const scene::Object* o = v.find(name);
    if (!o || !gfx::transOf(o)) return false;
    out = world.pose().world(o);
    return true;
}

// Keyframe k of the shot (from its start, plus `frame`), as the camera
// director frames it (CameraDirector::evaluate: GH2's look-at, screen
// offset, path and parent, without the filter and the shake).
gfx::Camera shotCamera(const World& world, const scene::CamShot& shot, size_t k, float frame) {
    if (shot.keyframes.empty()) return {};
    float start = 0;
    for (size_t i = 0; i < std::min(k, shot.keyframes.size() - 1); ++i) start += shot.keyframes[i].duration + shot.keyframes[i].blend;
    return CameraDirector::evaluate(world, shot, start + frame);
}

void VenueView::setShot(const scene::CamShot* shot, size_t k) {
    shot_ = shot;
    if (!shot || shot->keyframes.empty()) {
        camera_ = gfx::Camera::lookAt({0, -400, 120}, {0, 0, 60});
        camera_.nearPlane = 10, camera_.farPlane = 20000;
        return;
    }
    camera_ = shotCamera(world_, *shot, k);
}

// C32 (GAP-024/025): RndMovie in the venue [C data: Movie rev 8 records name
// an .xbv and the Tex it plays into, e.g. countdown.mov '../textures/
// timecode.xbv' 'countdown.tex', drawn by timecode.mat on timecode.mesh over
// the leader's colour bars; I: the .xbv layout, as the menus' fx movies
// (render/ui_view.cpp): width, height, frame count, frame size, the DXT1
// frames at the end; or the "_VIS" header, below]. The frame shown is the Movie's anim frame (its
// triggers' ranges: countdown_needle.trig 0..29, verse_chorus_transition.trig
// 5..105 at x3) [I]. GD09_VENUE_MOVIES=0: not applied.
void VenueView::buildMovies() {
    static const bool off = [] {
        const char* e = SDL_getenv("GD09_VENUE_MOVIES");
        return e && *e == '0';
    }();
    if (off) return;
    Venue& v = world_.venue();
    std::vector<const scene::Mat*> mats;
    std::vector<std::pair<const scene::Object*, std::string>> movies;  // with the milo's path
    for (const auto& p : v.parts())
        p.milo->root().forEach([&](scene::Object& o) {
            if (o.cls == "Movie") movies.emplace_back(&o, p.path);
        });
    v.forEach([&](scene::Object& o) {
        if (const auto* m = o.as<scene::Mat>()) mats.push_back(m);
    });
    for (const auto& [o, miloPath] : movies) {
        std::string file, tex;
        for (const std::string& n : scene::recordNames(o->record)) {
            const auto ends = [&](const char* x) { const size_t k = std::strlen(x); return n.size() > k && n.compare(n.size() - k, k, x) == 0; };
            if (file.empty() && ends(".xbv")) file = n;
            else if (tex.empty() && ends(".tex")) tex = n;
        }
        if (file.empty() || tex.empty()) continue;
        VenueMovie u;
        u.movie = o;
        for (const scene::Mat* m : mats)
            if (m->diffuseTex == tex && (!o->dir || !m->dir || m->dir == o->dir)) u.mats.push_back(m);
        if (u.mats.empty()) continue;
        const std::string path = scene::findMiloRelative(v.data(), miloPath, file);
        try {
            const Bytes b = v.data().read(path);
            if (b.size() < 32) throw std::runtime_error("short");
            const auto u32 = [&](size_t at) { return uint32_t(b[at]) | uint32_t(b[at + 1]) << 8 | uint32_t(b[at + 2]) << 16 | uint32_t(b[at + 3]) << 24; };
            int w = int(u32(0)), h = int(u32(4));
            uint32_t n = u32(8), fs = u32(12);
            // "_VIS", 1, width, height, frames, 8, then the DXT1 frames
            // (timecode.xbv: 64 x 64, 29 frames of 2048 bytes after the
            // 24-byte header fill its 59416 bytes) [I: from the sizes].
            if (b[0] == '_' && b[1] == 'V' && b[2] == 'I' && b[3] == 'S') w = int(u32(8)), h = int(u32(12)), n = u32(16), fs = uint32_t(w * h / 2);
            if (w <= 0 || h <= 0 || n == 0 || fs != uint32_t(w * h / 2) || b.size() < size_t(n) * fs)
                throw std::runtime_error("not a DXT1 xbv (" + std::to_string(w) + "x" + std::to_string(h) + ", " + std::to_string(n) + " frames of " +
                                         std::to_string(fs) + ", " + std::to_string(b.size()) + " bytes)");
            const size_t base = b.size() - size_t(n) * fs;
            for (uint32_t f = 0; f < n; ++f) {
                auto t = std::make_unique<scene::Tex>();
                t->name = t->file = file + "#" + std::to_string(f);
                t->width = w, t->height = h, t->bpp = 4;
                t->bitmap.width = w, t->bitmap.height = h, t->bitmap.bpp = 4;
                t->bitmap.format = scene::Bitmap::Format::DXT1;
                t->bitmap.data.assign(b.begin() + std::ptrdiff_t(base + size_t(f) * fs), b.begin() + std::ptrdiff_t(base + size_t(f + 1) * fs));
                t->bitmap.levels.push_back({w, h, 0, fs});
                t->decoded = true;
                u.frames.push_back(std::move(t));
            }
        } catch (const std::exception& e) {
            SDL_Log("venue: movie %s: %s: %s", o->name.c_str(), path.c_str(), e.what());
            continue;
        }
        if (SDL_getenv("GD09_VENUEDUMP"))
            SDL_Log("venue: movie %s: %s, %zu frames, %zu materials", o->name.c_str(), path.c_str(), u.frames.size(), u.mats.size());
        movies_.push_back(std::move(u));
    }
}

void VenueView::applyMovies() {
    for (const VenueMovie& u : movies_) {
        const int f = std::clamp(int(world_.currentFrame(u.movie)), 0, int(u.frames.size()) - 1);
        for (const scene::Mat* m : u.mats) world_.pose().matState(m).tex = u.frames[size_t(f)].get();
    }
}

void VenueView::update() {
    applyMovies();
    const gfx::ScenePose& pose = world_.pose();
    particleSet_.sync(pose);
    // RB polls a venue system only when drawn since its last poll (D86);
    // GD09_PARTICLES_LEGACY=1: every system every frame (the code before).
    static const bool legacy = [] {
        const char* e = SDL_getenv("GD09_PARTICLES_LEGACY");
        return e && *e == '1';
    }();
    particleSet_.update(pose, scene::Xfm{}, float(world_.seconds() * 30.0), !legacy);
}

scene::Xfm VenueView::worldOf(const scene::Object* o, const scene::Xfm* base) const {
    const scene::Xfm w = world_.pose().world(o);
    return base ? scene::compose(w, *base) : w;
}

void VenueView::selectEnv(gfx::MaterialRenderer& mr, const scene::Environ* env, const float* at) {
    const bool sameAt = at ? currentAtSet_ && currentAt_ == std::array<float, 3>{at[0], at[1], at[2]} : !currentAtSet_;
    if (envSet_ && env == currentEnv_ && sameAt) return;
    envSet_ = true;
    currentEnv_ = env;
    currentAtSet_ = at != nullptr;
    if (at) currentAt_ = {at[0], at[1], at[2]};
    gfx::LightEnv le;
    if (env) le = cache_.lightEnv(*env, &world_.pose(), at);
    if (filling_) {
        static constexpr float kGain[4] = {1, 1.15f, 1.3f, 1.45f}, kLift[4] = {0, 0.035f, 0.07f, 0.1f};  // none, 1.5x, 2x, 2.5x
        const size_t ml = size_t(std::clamp(look_.moreLights, 0, 3));
        const float gain = kGain[ml], lift = kLift[ml];
        for (float* c : {&le.envAmbient.x, &le.envAmbient.y, &le.envAmbient.z}) *c = std::min(1.0f, *c * gain + lift);
        currentEnv_ = nullptr;  // the next unfilled draw selects it again
    }
    mr.setFrame(camera_, le, viewW_, viewH_);
}

void VenueView::draw(gfx::Renderer& r, int viewW, int viewH, bool hdr) {
    viewW_ = std::max(1, viewW), viewH_ = std::max(1, viewH);
    camera_.aspect = float(viewW_) / float(viewH_);
    // TAA moves the picture by a sub-pixel each frame (Enhanced Options).
    const std::array<float, 2> j = hdr ? r.post().jitter() : std::array<float, 2>{0, 0};
    camera_.jitterX = j[0], camera_.jitterY = j[1];
    hdr_ = hdr;
    envSet_ = false;
    meshes_ = particles_ = labels_ = 0;
    {
        // The billboard constraints face the camera being drawn.
        scene::Xfm cam;
        for (size_t i = 0; i < 9; ++i) cam.rot[i] = camera_.world.m[i / 3 * 4 + i % 3];
        cam.pos = {camera_.world.m[12], camera_.world.m[13], camera_.world.m[14]};
        world_.pose().setCamera(cam);
        world_.pose().setCamParentsFollow(true);
        // gd09 C16 (r9 1.3): a world dir whose own transform names a Cam
        // parent (every dreamscape scene and greenscreendir: world.cam) hangs
        // from the drawn shot camera, so its backdrop sits in front of the
        // shot; objects parented to the dir follow it. GD09_SCENECAM_LEGACY=1: not.
        static const bool sceneCamLegacy = SDL_getenv("GD09_SCENECAM_LEGACY") != nullptr;
        if (!sceneCamLegacy)
            for (const auto& part : world_.venue().parts()) {
                const scene::Directory& r = part.milo->root();
                const auto* own = r.self ? r.self->as<scene::DirObj>() : nullptr;
                if (static std::set<const scene::Directory*> seen; SDL_getenv("GD09_SHOTLOG") && seen.insert(&r).second)
                    SDL_Log("venue: dir %s own %d parent '%s' local %.0f %.0f %.0f", r.name.c_str(), own ? 1 : 0, own ? own->rnd.trans.parent.c_str() : "",
                            own ? double(own->rnd.trans.local.pos[0]) : 0.0, own ? double(own->rnd.trans.local.pos[1]) : 0.0, own ? double(own->rnd.trans.local.pos[2]) : 0.0);
                if (!own || own->rnd.trans.parent.empty()) continue;
                const scene::Object* par = r.find(own->rnd.trans.parent);
                const std::string& pn = own->rnd.trans.parent;
                if ((par && par->as<scene::Cam>()) || (!par && pn.size() > 4 && pn.compare(pn.size() - 4, 4, ".cam") == 0)) world_.pose().setDirXfm(&r, scene::compose(own->rnd.trans.local, cam));
            }
    }
    particleRenderer_->resetStats();
    std::fill(systemDrawn_.begin(), systemDrawn_.end(), 0);
    crowdView_->resetStats();
    bandView_->resetStats();
    particleRenderer_->setHdr(hdr);
    gfx::MaterialRenderer& mr = r.materials();
    if (!onlyCrowd_) drawTexRenderers(mr);
    ++rootLogFrame_;
    // C14: the environ the band leaves selected for the extras (CrowdView::
    // drawExtra): its last member's in draw order (Cavern's sorted_band.grp:
    // george john paul ringo), shown or not (the close-ups hide the band).
    lastBandEnv_ = nullptr;
    {
        std::function<void(const scene::Object*, const scene::Environ*, int)> walk = [&](const scene::Object* o, const scene::Environ* env, int depth) {
            if (!o || depth > 4) return;
            if (const auto* g = o->as<scene::Group>()) {
                if (!g->environment.empty() && g->dir)
                    if (auto* e = g->dir->resolve<scene::Environ>(g->environment)) env = e;
                for (const std::string& n : g->objects)
                    if (const scene::Object* c = g->dir ? g->dir->resolve(n) : nullptr; c && c != g) walk(c, env, depth + 1);
            } else if (o->as<scene::CharacterObj>()) {
                if (const scene::Environ* e = bandView_->environFor(o, env)) lastBandEnv_ = e;
            }
        };
        for (const Root& root : roots_) walk(root.object, root.env, 0);
    }
    for (const Root& root : roots_) {
        if (partFilter_) {
            const scene::Directory* top = root.object->dir;
            while (top && top->parent) top = top->parent;
            if (!partFilter_(top)) continue;
        }
        if (static const bool rootLog = SDL_getenv("GD09_ROOTLOG") != nullptr; rootLog && rootLogFrame_ == 600)
            SDL_Log("venue root %s (%s) env %s%s", root.object->name.c_str(), root.object->cls.c_str(), root.env ? root.env->name.c_str() : "-", [&] {
                std::string l;
                if (const auto* g = root.object->as<scene::Group>()) {
                    l = " env '" + g->environment + "':";
                    for (const std::string& n : g->objects) l += " " + n;
                }
                return l;
            }().c_str());
        drawObject(mr, root.object, root.env, nullptr, 0);
    }
    if (onlyCrowd_) {
        envSet_ = false;
        return;
    }
    particles_ = particleRenderer_->drawnParticles();
    // The Enhanced Options' shadows, pools, beams and dust (after the list, before GH2's beams).
    if (look_.any()) {
        if (!lights_) lights_ = std::make_unique<gfx::EnhancedLights>(cache_.device());
        lights_->draw(look_, feet_, camera_, hdr, timeSec_);
    } else if (lights_) {
        lights_->draw(look_, {}, camera_, hdr, timeSec_);  // clears its counts
    }
    // RB's beams' density map (0x822A9E58, GD09-093): the drawer's proxy,
    // the stage fog / smoke group, drawn through the shot's camera into a
    // quarter-size texture (not into the picture: D79 / D89).
    if (hdr && spotlights_->drawerProxy() && spotlights_->beginDensity(viewW_, viewH_)) {
        const int w = viewW_, h = viewH_;
        viewW_ = std::max(1, w / 4), viewH_ = std::max(1, h / 4);
        envSet_ = false;
        particleRenderer_->setHdr(false);
        hdr_ = false;
        const scene::Object* proxy = spotlights_->drawerProxy();
        drawObject(mr, proxy, proxy->dir ? dirEnv(*proxy->dir) : nullptr, nullptr, 0);
        hdr_ = hdr;
        particleRenderer_->setHdr(hdr);
        viewW_ = w, viewH_ = h;
        envSet_ = false;
        spotlights_->endDensity(r.post().worldTarget(), viewW_, viewH_);
    }
    // Spotlights (cans, floor spots, beams, lenses) and flares after the list.
    spotlights_->draw(mr, camera_, viewW_, viewH_, hdr, hdr ? r.post().worldTarget() : gfx::TargetId{},
                      hdr ? r.post().worldDepth() : gfx::TextureId{});
    {
        const gfx::SpotlightView::Fog& f = spotlights_->fog();
        gfx::PostFx::Fog pf;
        pf.on = hdr && f.on, pf.beams = f.beams, pf.density = f.density, pf.c82x = f.c82x, pf.c82y = f.c82y, pf.c91x = f.c91x;
        r.post().setFog(pf);
    }
    envSet_ = false;
}

void VenueView::drawTexRenderers(gfx::MaterialRenderer& mr) {
    texRenderMembers_ = 0;
    // GD09_TEXRENDER_LEGACY=1: not rendered (the code before C25: video_03's band unseen).
    static const bool legacy = SDL_getenv("GD09_TEXRENDER_LEGACY") != nullptr;
    if (texRenders_.empty() || legacy) return;
    ++texRenderFrames_;
    gfx::RenderDevice& dev = cache_.device();
    gfx::ScenePose& pose = world_.pose();
    const gfx::TargetId prev = dev.currentTarget();
    int vx, vy, vw, vh;
    dev.currentViewport(vx, vy, vw, vh);
    const gfx::Camera cam0 = camera_;
    const gfx::Camera mrCam0 = mr.camera();
    const gfx::LightEnv env0 = mr.lightEnv();
    const int mw0 = mr.viewportW(), mh0 = mr.viewportH();
    const gfx::TextureId depth0 = mr.sceneDepth();
    const bool hdr0 = hdr_;
    const int w0 = viewW_, h0 = viewH_;
    static const bool tlog = SDL_getenv("GD09_VENUELOG") != nullptr;
    for (TexRender& tr : texRenders_) {
        const scene::TexRenderer& t = *tr.renderer;
        // DrawShowing: only while the renderer shows [I: as any drawable];
        // force: every frame (video_03's renderer is forced).
        if (!pose.showing(&t)) continue;
        const std::string* over = world_.texRendererDraw(&t);
        const std::string& name = over ? *over : t.drawName;
        const scene::Object* drawn = t.dir->resolve(name);
        if (!drawn) drawn = world_.venue().find(name);
        const scene::Cam* cam = tr.ownCam ? tr.ownCam : t.dir->resolve<scene::Cam>(t.cam);
        if (!drawn || !cam) continue;
        if (!tr.id) {
            std::string error;
            tr.id = dev.createTarget(gfx::TargetDesc{tr.w, tr.h, true, gfx::TargetFormat::RGBA8}, error);
            if (!tr.id) {
                SDL_Log("venue tex renderer %s: no target (%s)", t.name.c_str(), error.c_str());
                tr.w = 0;
                continue;
            }
        }
        dev.setTarget(tr.id);
        dev.setViewport(0, 0, tr.w, tr.h);
        const float clear[4] = {0, 0, 0, 0};
        dev.clear(clear, true);
        // The renderer's camera is the world's camera, the one the shots
        // move (video_03's Cam.cam: the screens hang from it, 406 units
        // ahead, and fill the view), so the texture is the shot's view of the
        // member, in the view's proportions, stretched back over the screens
        // [I: as what hangs from a Cam follows the drawn camera, ScenePose;
        // the original's band shots: the member framed as the shot frames
        // it, filling the picture]. GD09_TEXRENDER_OWNCAM=1: the Cam's own
        // transform and field of view (the members far off, small).
        static const bool ownCam = SDL_getenv("GD09_TEXRENDER_OWNCAM") != nullptr;
        gfx::Camera gc = cam0;
        gc.jitterX = gc.jitterY = 0;
        // r67 A3: a rig (crows_flying, bandname_render) through its own Cam,
        // in the frame of the proxy that carries it; the billboards face it.
        if (tr.ownCam) {
            scene::Xfm cw = pose.world(cam);
            if (tr.camBase) cw = scene::compose(cw, pose.world(tr.camBase));
            gc.world = gfx::toMat4(cw);
            gc.yFov = cam->yFov, gc.nearPlane = cam->nearPlane, gc.farPlane = cam->farPlane;
            gc.ortho = cam->yFov == 0;
            gc.aspect = float(tr.w) / float(tr.h);
            pose.setCamera(cw);
        } else if (ownCam) {
            gc.world = gfx::toMat4(pose.world(cam));
            gc.yFov = cam->yFov, gc.nearPlane = cam->nearPlane, gc.farPlane = cam->farPlane;
            gc.ortho = cam->yFov == 0;
            gc.aspect = float(tr.w) / float(tr.h);
        }
        camera_ = gc;
        viewW_ = tr.w, viewH_ = tr.h;
        hdr_ = false;
        envSet_ = false;
        const scene::Environ* env = t.dir ? dirEnv(*t.dir) : nullptr;
        // The draw itself, shown or not: the band shots hide the members in
        // the world (their hide lists) while the screens show them [I: the
        // data only works that way].
        if (drawn->as<scene::CharacterObj>()) {
            if (bandView_->draw(mr, drawn, env, camera_, false, [&](const scene::Environ* e, const float* at) { selectEnv(mr, e, at); })) ++texRenderMembers_;
        } else {
            inTexPass_ = true;
            drawObject(mr, drawn, env, nullptr, 0);
            inTexPass_ = false;
        }
        if (tr.ownCam) {
            scene::Xfm sc;
            for (size_t i = 0; i < 9; ++i) sc.rot[i] = cam0.world.m[i / 3 * 4 + i % 3];
            sc.pos = {cam0.world.m[12], cam0.world.m[13], cam0.world.m[14]};
            pose.setCamera(sc);
        }
        // The walks' check: the texture's lit pixels, now and then, and only
        // for the walks and logs (a read stalls the GPU): GD09_QP_VIDEO (the
        // walk's video venue), GD09_VENUELOG or GD09_TEXRENDER_DUMP set.
        static const bool probe = SDL_getenv("GD09_QP_VIDEO") || tlog || SDL_getenv("GD09_TEXRENDER_DUMP");
        if (probe && texRenderFrames_ % 30 == 1)
            if (SDL_Surface* sf = dev.readTarget(tr.id, 0, 0, tr.w, tr.h)) {
                int lit = 0;
                for (int y = 0; y < sf->h; ++y)
                    for (int x = 0; x < sf->w; ++x) {
                        Uint8 cr, cg, cb, ca;
                        SDL_ReadSurfacePixel(sf, x, y, &cr, &cg, &cb, &ca);
                        lit += std::max({cr, cg, cb}) > 8;
                    }
                texRenderPixels_ = lit;
                texRenderLitSamples_ += lit * 100 > sf->w * sf->h;
                if (tlog) SDL_Log("venue tex renderer %s: %s, %d of %d pixels lit", t.name.c_str(), name.c_str(), lit, sf->w * sf->h);
                if (const char* dump = SDL_getenv("GD09_TEXRENDER_DUMP"))
                    SDL_SaveBMP(sf, (std::string(dump) + "/rndtex_" + std::to_string(texRenderFrames_) + ".bmp").c_str());
                SDL_DestroySurface(sf);
            }
        // The materials naming the output sample the target (flipped: the
        // target's rows run bottom up).
        for (const scene::Mat* m : tr.mats) {
            gfx::ScenePose::MatState& st = pose.matState(m);
            st.texId = dev.targetTexture(tr.id);
            st.flipV = true;
        }
        // gd09 C16 (r9 4.1): the output texture reaches the projected lights
        // that name it (Hello Goodbye's flower_projection01/02.lit).
        // GD09_PROJRT_LEGACY=1: materials only.
        static const bool projRtLegacy = SDL_getenv("GD09_PROJRT_LEGACY") != nullptr;
        if (!projRtLegacy) pose.setTexTarget(tr.out, dev.targetTexture(tr.id));
    }
    camera_ = cam0;
    viewW_ = w0, viewH_ = h0;
    hdr_ = hdr0;
    envSet_ = false;
    dev.setTarget(prev);
    dev.setViewport(vx, vy, vw, vh);
    mr.setFrame(mrCam0, env0, mw0, mh0, depth0);
}

void VenueView::drawPostOverrides(gfx::Renderer& r, const scene::CamShot* shot) {
    static const bool plog = SDL_getenv("GD09_MASKLOG") != nullptr;
    if (plog) {
        static int n = 0;
        if (++n % 120 == 0) SDL_Log("postlist shot %s: %d", shot ? shot->name.c_str() : "-", shot ? int(shot->postProcOverrides.size()) : -1);
    }
    if (!shot || shot->postProcOverrides.empty() || SDL_getenv("GD09_NOPOSTLIST")) return;
    gfx::MaterialRenderer& mr = r.materials();
    const bool hdr = hdr_;
    hdr_ = false;
    envSet_ = false;
    for (const std::string& n : shot->postProcOverrides) {
        const scene::Object* o = shot->dir ? shot->dir->resolve(n) : nullptr;
        if (!o) o = world_.venue().find(n);
        if (!o || !world_.pose().showing(o)) continue;
        if (auto* sm = o->as<scene::ScreenMask>()) drawScreenMask(mr, *sm);
    }
    hdr_ = hdr;
    envSet_ = false;
}

void VenueView::drawObject(gfx::MaterialRenderer& mr, const scene::Object* o, const scene::Environ* env, const scene::Xfm* base,
                           int depth) {
    const gfx::ScenePose& pose = world_.pose();
    if (!o || depth > 24 || !pose.showing(o)) return;
    if (!inTexPass_ && texOnly_.count(o)) return;  // r67 A1
    if (onlyCrowd_ && (o->as<scene::Mesh>() || o->as<scene::CharacterObj>() || o->as<scene::ParticleSys>())) return;
    if (auto* m = o->as<scene::Mesh>()) {
        // gd09 C23 test aid (r15 section 5): the environ a rainbow_screen mesh draws with.
        if (static const bool kl = SDL_getenv("GD09_ENVKEYLOG") != nullptr; kl && m->name.rfind("rainbow", 0) == 0) {
            static std::map<const scene::Object*, const scene::Environ*> last;
            if (auto it = last.find(m); it == last.end() || it->second != env)
                last[m] = env, SDL_Log("envdraw: mesh %s@%zu draws with %s@%zu", m->name.c_str(), size_t(reinterpret_cast<uintptr_t>(m)), env ? env->name.c_str() : "-",
                                       size_t(reinterpret_cast<uintptr_t>(env)));
        }
        selectEnv(mr, env);
        drawMesh(mr, *m, base);
    } else if (auto* g = o->as<scene::Group>()) {
        // RndGroup::DrawShowing: its Environ while its members draw.
        if (!g->environment.empty() && g->dir)
            if (auto* e = g->dir->resolve<scene::Environ>(g->environment)) env = e;
        for (const std::string& n : g->objects)
            if (const scene::Object* c = g->dir ? g->dir->resolve(n) : nullptr; c && c != g) drawObject(mr, c, env, base, depth + 1);
    } else if (o->as<scene::CharacterObj>() && crowdView_->drawExtra(mr, o, env, lastBandEnv_, camera_, hdr_, [&](const scene::Environ* e, const float* at) { selectEnv(mr, e, at); })) {
        // gd09 (C11): an extra (game/crowd.h).
    } else if (o->as<scene::CharacterObj>()) {
        // A band slot: its member, when the band is loaded.
        // More Lights on Venues: a fill on the band (its Environ's ambient raised, gd01's).
        filling_ = look_.moreLights > 0;
        if (filling_) envSet_ = false;
        bandView_->draw(mr, o, env, camera_, hdr_, [&](const scene::Environ* e, const float* at) { selectEnv(mr, e, at); });
        if (filling_) envSet_ = false;
        filling_ = false;
    } else if (auto* c = o->as<scene::WorldCrowd>()) {
        // The audience (render/crowd_view.h); GD09_CROWD=0 leaves it out.
        static const bool noCrowd = [] {
            const char* e = SDL_getenv("GD09_CROWD");
            return e && *e == '0';
        }();
        selectEnv(mr, env);
        if (!noCrowd)
            crowdView_->draw(mr, *c, env, camera_, hdr_, [&](const scene::Environ* e) {
                envSet_ = false;  // the card pass set its own camera and lights
                selectEnv(mr, e);
            });
    } else if (auto* p = o->as<scene::ParticleSys>()) {
        auto it = systemIndex_.find(p);
        if (it == systemIndex_.end()) return;
        gfx::ParticleSystem& s = particleSet_.systems()[it->second];
        s.drawShowing(float(world_.seconds() * 30.0));  // RB DrawShowing 0x821D9408: zeroes the poll counter (catches up)
        if (s.count() == 0 && p->preserved.empty()) return;
        selectEnv(mr, env);
        particleRenderer_->draw(mr, cache_, s, camera_, base ? gfx::toMat4(*base) : Mat4::identity(), &pose);
        systemDrawn_[it->second] += s.count();
    } else if (auto* sm = o->as<scene::ScreenMask>()) {
        // C36 (rev 2, section 4, traced): a shot's postproc_overrides are
        // drawn in the world too (overlay01 the first scene draw, the film
        // grain the last but one), and again over the post output
        // (drawPostOverrides). GD09_POSTLIST_LEGACY=1: only after the post.
        static const bool postLegacy = SDL_getenv("GD09_POSTLIST_LEGACY") != nullptr;
        if (!postLegacy || !postListed_.count(o)) drawScreenMask(mr, *sm);
    } else if (auto* l = o->as<scene::BandLabel>()) {
        // The intro's name cards (intro_<part>.grp: name / gamertag / track
        // icon labels and their shadows) in their group's Environ.
        if (!labelDrawer_ || onlyCrowd_) return;
        selectEnv(mr, env);
        labelDrawer_(mr, *l, worldOf(l, base), hdr_);
        envSet_ = false;  // the text's material may have set its own frame state
        ++labels_;
    } else if (auto* d = o->as<scene::DirObj>()) {
        // A proxy directory: its milo's draw list at the proxy's transform.
        auto it = proxyRoots_.find(d);
        if (it == proxyRoots_.end()) return;
        const scene::Xfm b = worldOf(d, base);
        for (const Root& root : it->second) drawObject(mr, root.object, root.env ? root.env : env, &b, depth + 1);
    }
}

// RndScreenMask in a venue (RB2's world/video/video_0N: ScreenMask_yellow /
// _blue / _Pink.mask, the backgrounds a shot's show list turns on;
// overlay01 / overlay_film_grain.mask over the band): a quad over the
// shot's screen_rect (x y w h of the picture, from the top left) in the
// mask's colour times its mat (colour, texture, blend), at its place in the
// draw order, no depth test or write [C data: the objects, their show
// lists; I: drawn as a camera-facing quad just past the near plane].
void VenueView::drawScreenMask(gfx::MaterialRenderer& mr, const scene::ScreenMask& sm) {
    // Development aid: GD09_MASKLOG=1 logs the masks drawn (every 60th frame);
    // GD09_MASKSKIP=<name> leaves one out.
    static const bool maskLog = SDL_getenv("GD09_MASKLOG") != nullptr;
    static const char* maskSkip = SDL_getenv("GD09_MASKSKIP");
    if (maskSkip && sm.name == maskSkip) return;
    if (maskLog) {
        static uint64_t n = 0;
        if (++n % 60 == 0) {
            const scene::Mat* lm = sm.dir && !sm.mat.empty() ? sm.dir->resolve<scene::Mat>(sm.mat) : nullptr;
            const gfx::Material mm = lm ? cache_.material(*lm, &world_.pose()) : gfx::Material{};
            SDL_Log("mask draw %s colour %.2f %.2f %.2f %.2f mat colour %.2f %.2f %.2f a %.2f blend %d intensify %d hdr %d", sm.name.c_str(), double(sm.color[0]),
                    double(sm.color[1]), double(sm.color[2]), double(sm.color[3]), double(mm.color[0]), double(mm.color[1]), double(mm.color[2]),
                    double(mm.alpha), int(mm.blend), int(mm.intensify), int(hdr_));
        }
    }
    if (sm.color[3] <= 0.001f) return;
    // video_02's transitions_fake.mask (showing in the file, transitions_
    // fake.mat (0, 1, 0, 0.8), blend 4) is drawn last in the scene, +0.8
    // green on every pixel before the post [C rev 2, traced: section 4 / 5;
    // the posterize and the post vignette make the flat colours of it].
    // GD09_FAKE_MASK_LEGACY=1: not drawn (C34).
    static const bool fakeLegacy = SDL_getenv("GD09_FAKE_MASK_LEGACY") != nullptr;
    if (fakeLegacy && sm.name.size() > 10 && sm.name.compare(sm.name.size() - 10, 10, "_fake.mask") == 0) return;
    const scene::Mat* mat = sm.dir && !sm.mat.empty() ? sm.dir->resolve<scene::Mat>(sm.mat) : nullptr;
    // C52: the rect is drawn once per material pass, the mat then its
    // next_pass chain (docs/spec/gd09_render_misc.md A.1): Snow_Vhold.mask's
    // second pass snow_vhold_subtract.mat is the fail static's rolling band.
    // GD09_MASK_NEXTPASS_LEGACY=1: the first pass only.
    static const bool nextLegacy = SDL_getenv("GD09_MASK_NEXTPASS_LEGACY") != nullptr;
    if (mat && !nextLegacy) {
        const scene::Mat* p = mat;
        for (int pass = 0; p && pass < 4; ++pass) {
            drawScreenMaskPass(mr, sm, p);
            if (p->nextPass.empty() || !p->dir) break;
            const scene::Mat* next = p->dir->resolve<scene::Mat>(p->nextPass);
            p = next != p ? next : nullptr;
        }
        return;
    }
    drawScreenMaskPass(mr, sm, mat);
}

void VenueView::drawScreenMaskPass(gfx::MaterialRenderer& mr, const scene::ScreenMask& sm, const scene::Mat* mat) {
    gfx::Material m;
    if (mat) m = cache_.material(*mat, &world_.pose());
    else m.blend = gfx::MatBlend::SrcAlpha;  // mat-less: a flat vertex-coloured fill, normal alpha blend [C rev 2, traced]
    // A mat's alpha only matters to the blends that use it: video_04's
    // overlay01_subtract.mat stores alpha 0 and still subtracts (0 0.1 0.52)
    // x its texture (the original's corners: blue 33 under the red
    // overlay's 97) [I: C34, docs/spec/gd09_postproc_fx.md section 4].
    const bool alphaBlend = m.blend == gfx::MatBlend::SrcAlpha || m.blend == gfx::MatBlend::SrcAlphaAdd || m.blend == gfx::MatBlend::PreMultAlpha;
    if (alphaBlend && m.alpha <= 0.001f) return;
    m.zMode = gfx::ZMode::Disable;
    m.cull = false;
    m.useEnviron = false;
    m.texGen = gfx::TexGen::None;
    // The mask's colour times its mat's, as the quad's vertex colour (prelit).
    float col[4] = {sm.color[0] * m.color[0], sm.color[1] * m.color[1], sm.color[2] * m.color[2], sm.color[3] * (alphaBlend ? m.alpha : 1.0f)};
    // C36: a multiply mask is dst x src on the GPU (section 4's traced
    // blend); an intensify mat doubles its colour in the shader only, the
    // source clamped at 1 [I: video_04's overlay.mat (0.93, 0.38, 0.38),
    // intensify, over the white trail: the original's (254, 157, 139) at the
    // top centre, (254, 125, 90) mid right, (251, 93, 39) in the corners =
    // min(1, 2 x colour x whiteroom_screenrec); the 2x blend on top of the
    // shader's 2x left it white]. Done here as a doubled vertex colour with
    // the plain multiply blend. GD09_MASK_INTENSIFY_LEGACY=1: as before.
    static const bool intensifyLegacy = SDL_getenv("GD09_MASK_INTENSIFY_LEGACY") != nullptr;
    if (!intensifyLegacy && m.blend == gfx::MatBlend::Multiply && m.intensify) {
        for (int c = 0; c < 3; ++c) col[c] *= 2;
        m.intensify = false;
    }
    m.prelit = true;
    m.color[0] = m.color[1] = m.color[2] = 1, m.alpha = 1;
    // Camera space (Rnd axes: x right, y forward, z up), just past the near plane.
    const float d = camera_.nearPlane * 1.5f;
    const float th = std::tan(camera_.yFov * 0.5f), hh = d * th * 1.02f, hw = hh * camera_.aspect;
    const auto& r = sm.screenRect;
    const float x0 = -hw + 2 * hw * r[0], x1 = -hw + 2 * hw * (r[0] + r[2]);
    const float z0 = hh - 2 * hh * r[1], z1 = hh - 2 * hh * (r[1] + r[3]);
    std::vector<float> v;
    auto vert = [&](float x, float z, float u, float t) {
        v.insert(v.end(), {x, d, z, 0, -1, 0, col[0], col[1], col[2], col[3], u, t, 1, 0, 0, 1});
    };
    vert(x0, z0, 0, 0), vert(x1, z0, 1, 0), vert(x1, z1, 1, 1), vert(x0, z1, 0, 1);
    const std::vector<uint16_t> idx{0, 1, 2, 0, 2, 3};
    const gfx::GpuMesh g = maskMesh_->upload(v, idx);
    const Mat4 model[1] = {camera_.world};
    gfx::DrawContext ctx;
    ctx.lit = false;
    ctx.particles = true;
    ctx.hdr = hdr_;
    selectEnv(mr, nullptr);
    mr.draw(g, model, m, ctx);
}

void VenueView::drawMesh(gfx::MaterialRenderer& mr, const scene::Mesh& m, const scene::Xfm* base) {
    const gfx::ScenePose& pose = world_.pose();
    const gfx::GpuMesh* cached = cache_.mesh(&m);
    if (!cached || !m.dir) return;
    gfx::GpuMesh g = *cached;
    const scene::Mesh* geom = gfx::meshGeometry(&m);
    // MeshAnim vertices.
    if (const gfx::ScenePose::MeshAnimState* ma = pose.meshAnim(&m); ma && ma->anim) {
        const std::vector<float> v = gfx::meshAnimVertices(*geom, *ma->anim, ma->frame);
        std::vector<uint16_t> idx;
        idx.reserve(geom->faces.size() * 3);
        for (const auto& f : geom->faces) idx.insert(idx.end(), {f[0], f[1], f[2]});
        g = dynamic_->upload(v, idx);
        g.skinned = !geom->bones.empty();
    }
    Mat4 bones[4];
    const Mat4 world = gfx::toMat4(worldOf(&m, base));
    bones[0] = world;
    int boneCount = 1;
    if (g.skinned && !geom->bones.empty()) {
        boneCount = int(std::min<size_t>(geom->bones.size(), 4));
        for (int i = 0; i < boneCount; ++i) {
            const auto& bone = geom->bones[size_t(i)];
            const scene::Object* bo = m.dir->resolve(bone.name);
            bones[i] = bo && gfx::transOf(bo) ? gfx::toMat4(scene::compose(bone.offset, worldOf(bo, base))) : world;
        }
    } else {
        g.skinned = false;
    }
    gfx::DrawContext ctx;
    ctx.bones = boneCount;
    ctx.hdr = hdr_;
    const scene::Mat* mat = world_.pose().meshMat(&m);  // gd09 C16: a PropAnim mat key
    if (!mat) mat = m.dir->resolve<scene::Mat>(m.mat);
    if (!mat) {
        if (!m.mat.empty()) gfx::shaderaudit::note("venue mesh without its material", m.name + " (" + m.mat + ")");  // none named: the data's
        // Development aid (C36): GD09_MATLESS_LOG=1 logs the mat-less meshes
        // drawn (every 300th); GD09_MATLESS_SKIP=1 leaves them out.
        static const bool mlLog = SDL_getenv("GD09_MATLESS_LOG") != nullptr, mlSkip = SDL_getenv("GD09_MATLESS_SKIP") != nullptr;
        if (mlLog) {
            static uint64_t n = 0;
            if (++n % 300 == 1) SDL_Log("matless mesh %s (%zu faces)", m.name.c_str(), geom->faces.size());
        }
        if (mlSkip) return;
        mr.draw(g, bones, gfx::Material{}, ctx);
        ++meshes_;
        return;
    }
    // The material and its next passes (at most four, a loop guard).
    for (int pass = 0; mat && pass < 4; ++pass) {
        mr.draw(g, bones, cache_.material(*mat, &pose), ctx);
        if (mat->nextPass.empty() || !mat->dir) break;
        const scene::Mat* next = mat->dir->resolve<scene::Mat>(mat->nextPass);
        mat = next != mat ? next : nullptr;
    }
    ++meshes_;
}

// ---- the venue viewer --------------------------------------------------------

namespace {

// "arena", "world/arena/gen/arena_mp.milo_xbox" -> venue and variant.
bool parseVenue(const std::string& path, std::string& venue, VenueVariant& variant) {
    if (venues::known(path)) {
        venue = path, variant = VenueVariant::Single;
        return true;
    }
    for (const std::string& v : venues::names())
        for (VenueVariant var : {VenueVariant::Single, VenueVariant::Mp, VenueVariant::Coop})
            if (scene::miloArkPath(path) == venues::worldMilo(v, var)) {
                venue = v, variant = var;
                return true;
            }
    return false;
}

}  // namespace

bool isVenuePath(const std::string& path) {
    std::string v;
    VenueVariant var;
    return parseVenue(path, v, var);
}

int runVenueView(const std::string& dataPath, const std::string& venueOrMilo) {
    std::string name;
    VenueVariant variant = VenueVariant::Single;
    if (!parseVenue(venueOrMilo, name, variant)) {
        std::fprintf(stderr, "%s --view: %s is not a venue\n", app::kProgram, venueOrMilo.c_str());
        return 2;
    }
    std::unique_ptr<GameData> data;
    std::unique_ptr<Venue> venue;
    try {
        data = std::make_unique<GameData>(dataPath);
        venue = std::make_unique<Venue>(*data, name, variant);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s --view: %s\n", app::kProgram, e.what());
        return 2;
    }
    for (const auto& p : venue->problems()) SDL_Log("venue: %s", p.c_str());
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "%s --view: cannot start video: %s\n", app::kProgram, SDL_GetError());
        return 2;
    }
    SDL_Window* window = SDL_CreateWindow(app::kWindowTitle, int(kScreenW), int(kScreenH), SDL_WINDOW_RESIZABLE | gfx::prepareWindowFor(gfx::rendererBackend()));
    Canvas canvas;
    std::string error;
    if (!window || !canvas.init(window, error)) {
        std::fprintf(stderr, "%s --view: cannot open the window: %s\n", app::kProgram, window ? error.c_str() : SDL_GetError());
        if (window) SDL_DestroyWindow(window);
        SDL_Quit();
        return 2;
    }
    int code = 0;
    {
        auto cache = std::make_unique<gfx::SceneCache>(canvas.renderer().device());
        World world(*venue);
        VenueView view(world, *cache);
        const std::vector<const scene::CamShot*> shots = world.shots();
        std::vector<const scene::LightPreset*> presets;
        for (const scene::LightPreset* p : venue->all<scene::LightPreset>())
            if (!p->keyframes.empty()) presets.push_back(p);
        size_t shot = 0, keyframe = 0, preset = 0;
        if (const scene::CamShot* first = world.firstShot())
            shot = size_t(std::find(shots.begin(), shots.end(), first) - shots.begin());
        if (const char* c = SDL_getenv("GD09_VIEW_CAM")) shot = size_t(std::max(0, std::atoi(c)));
        if (const char* c = SDL_getenv("GD09_VIEW_CATEGORY"))
            for (size_t i = shots.size(); i-- > 0;)
                if (shots[i]->category == c) shot = i;
        if (const char* s = SDL_getenv("GD09_VIEW_SHOT"))
            for (size_t i = 0; i < shots.size(); ++i)
                if (shots[i]->name == s) shot = i;
        if (const scene::LightPreset* p = world.firstPreset())
            preset = size_t(std::find(presets.begin(), presets.end(), p) - presets.begin());
        // GD09_VIEW_PRESET=<name> starts with that preset, "none" with none.
        bool noPreset = false;
        if (const char* pn = SDL_getenv("GD09_VIEW_PRESET")) {
            noPreset = std::string(pn) == "none";
            for (size_t i = 0; i < presets.size(); ++i)
                if (presets[i]->name == pn) preset = i;
        }
        if (preset < presets.size() && !noPreset) world.applyPreset(*presets[preset], 0);
        // The clock: 120 beats a minute.
        double t = 0;
        auto clock = [&](double s) {
            world.setClock(s, s * 2.0);
            world.update();
            view.update();
        };
        clock(0);
        world.start(variant != VenueVariant::Single);
        world.message("intro_start");
        // The crowd (game/crowd.h): GD09_VIEW_EXCITEMENT=<0..3> then each
        // shot's start (crowd_update); GD09_VIEW_ENCORE=1 the encore intro
        // (play_encore_fx), =2 also the encore outro.
        if (const char* e = SDL_getenv("GD09_VIEW_ENCORE")) {
            world.message("intro_start_msg", {Value::integer(0), Value::integer(1)});
            if (std::atoi(e) > 1) world.message("encore_outro");
        }
        if (const char* e = SDL_getenv("GD09_VIEW_EXCITEMENT")) world.message("excitement", {Value::integer(std::atoi(e))});
        size_t crowdShot = size_t(-1);
        if (const char* vt = SDL_getenv("GD09_VIEW_TIME"))
            for (double end = std::atof(vt); t < end; t += 1.0 / 30.0) clock(t);
        SDL_Log("view: venue %s %s: %d milos, %d proxies, %d draw roots, %d shots, %d presets", name.c_str(), venues::variantName(variant),
                int(venue->parts().size()), int(venue->proxies().size()), int(view.roots()), int(shots.size()), int(presets.size()));
        uint64_t last = SDL_GetTicksNS();
        bool running = true;
        while (running) {
            SDL_Event e;
            while (SDL_PollEvent(&e)) {
                if (e.type == SDL_EVENT_QUIT) running = false;
                if (e.type != SDL_EVENT_KEY_DOWN) continue;
                const SDL_Keycode k = e.key.key;
                if (k == SDLK_ESCAPE) running = false;
                if (!shots.empty() && k == SDLK_RIGHT) shot = (shot + 1) % shots.size(), keyframe = 0;
                if (!shots.empty() && k == SDLK_LEFT) shot = (shot + shots.size() - 1) % shots.size(), keyframe = 0;
                if (k == SDLK_UP) ++keyframe;
                if (k == SDLK_DOWN && keyframe > 0) --keyframe;
                if (k == SDLK_P && !presets.empty()) {
                    preset = (preset + 1) % presets.size();
                    world.applyPreset(*presets[preset], 0);
                    SDL_Log("view: preset %s (%s)", presets[preset]->name.c_str(), presets[preset]->category.c_str());
                }
                if (k >= SDLK_1 && k <= SDLK_5) world.message("hit_p0_fret" + std::to_string(int(k - SDLK_1) + 1));
                if (k == SDLK_K) world.message("kick_drum");
                if (k == SDLK_B) world.message("bass_hit");
                if (k == SDLK_E) world.message("venue_effect");
                if (k == SDLK_G) world.message("excitement", {Value::integer(3)}), crowdShot = size_t(-1);
                if (k == SDLK_O) world.message("excitement", {Value::integer(2)}), crowdShot = size_t(-1);
                if (k == SDLK_X) world.message("excitement", {Value::integer(1)}), crowdShot = size_t(-1);
            }
            const uint64_t now = SDL_GetTicksNS();
            t += std::min(0.1, double(now - last) / 1e9);
            last = now;
            clock(t);
            if (shot < shots.size()) view.setShot(shots[shot], std::min(keyframe, shots[shot]->keyframes.size() - 1));
            if (shot < shots.size() && shot != crowdShot) world.crowd().startShot(shots[shot], true), crowdShot = shot;
            canvas.begin({0, 0, 0, 255});
            gfx::Renderer& r = canvas.renderer();
            int vx, vy, vw, vh;
            r.pictureRect(vx, vy, vw, vh);
            // GH2's post-process with the shot's PostProc (GD09_POST=0: off).
            const scene::PostProc* pp = view.shot() ? venue->find<scene::PostProc>(view.shot()->flag("postprocess")) : nullptr;
            if (pp) r.post().select(gfx::postProcState(*pp, [&](const std::string& t) { return cache->texture(pp, t); }));
            else r.post().reset();
            const float black[4] = {0, 0, 0, 1};
            if (r.post().begin(black)) {
                r.post().size(vw, vh);
                view.draw(r, vw, vh, true);
                r.post().end();
            } else {
                view.draw(r, vw, vh, false);
            }
            if (!SDL_getenv("GD09_VIEW_CLEAN")) {
                char line[256];
                std::snprintf(line, sizeof line, "%s %s  shot %s (%s, %zu/%zu)  preset %s  %d meshes  %d particles  %d anims  t %.1f s",
                              name.c_str(), venues::variantName(variant), view.shot() ? view.shot()->name.c_str() : "-",
                              view.shot() ? view.shot()->category.c_str() : "-", shots.empty() ? 0 : shot + 1, shots.size(),
                              preset < presets.size() ? presets[preset]->name.c_str() : "-", view.meshesDrawn(), view.particlesDrawn(),
                              world.runningAnims(), t);
                canvas.flush();
                canvas.text(12, 8, 1.5f, {235, 235, 240, 255}, line);
                std::string crowdLine;
                for (const Crowd::State& c : world.crowd().crowds())
                    crowdLine += c.crowd->name + " " + std::to_string(c.shownCount()) + "/" + std::to_string(c.total()) +
                                 (c.rotate ? " rot" : "") + (c.show3dOnly ? " 3d-only" : "") + "  ";
                if (!crowdLine.empty())
                    canvas.text(12, 30, 1.5f, {235, 235, 240, 255},
                                "crowd: " + crowdLine + " drawn " + std::to_string(view.crowdView().charactersDrawn()) + " in " +
                                    std::to_string(view.crowdView().drawCalls()) + " draws");
            }
            if (captureDebugScreenshot(canvas, false, 0)) running = false;
            canvas.end();
        }
    }
    canvas.shutdown();
    SDL_DestroyWindow(window);
    SDL_Quit();
    return code;
}
