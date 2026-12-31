// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/rb_hud_view.h"
#include "render/tutorial_tv.h"

#include "data/midi.h"
#include "render/rb_prop_anim.h"
#include "render/rb_track_view.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <stdexcept>

#include "data/game_data.h"
#include "render/anim_rate.h"
#include "render/draw_order.h"
#include "render/material.h"
#include "render/renderer.h"
#include "render/text_layout.h"
#include "render/ui_view.h"
#include "scene/milo.h"
#include "scene/ui_objects.h"
#include "scene/world_objects.h"

namespace {

constexpr float kFps = 30;  // the triggers' anims (rate k30_fps) [C data]; every rate 30 [I]

bool soloBoxLegacy() {
    static const bool on = SDL_getenv("GD09_SOLOBOX_LEGACY") != nullptr;
    return on;
}

bool isPropAnim(const scene::Object* o) { return o && o->cls == "PropAnim"; }

// A PropAnim's frame range end (its RndAnimatable part) [C data].
float propAnimEnd(const scene::Object& a) {
    std::vector<rbprop::KeySet> sets;
    float end = 0;
    rbprop::parse(a.record, sets, &end);
    // C11: gd09's PropAnims leave the record's frame range 0 (player_feedback's
    // hide_solo.anim, keys 0 / 89 / 90): the end is the last key's frame, so
    // solo_end.trig's whole-range play hides the solo box at frame 89 [I:
    // RndAnimatable end frame = the last key]. GD09_SOLOBOX_LEGACY=1: 0.
    static const bool legacy = SDL_getenv("GD09_SOLOBOX_LEGACY") != nullptr;
    if (!legacy && (!std::isfinite(end) || end <= 0)) {
        end = 0;
        for (const auto& k : sets)
            for (const auto& kk : k.keys) end = std::max(end, kk.frame);
    }
    return std::isfinite(end) ? end : 0.0f;
}

// {localize_separated_int n} (ui/global.dta fmt_score) [C data; the
// separator I: ","].
std::string fmtScore(int n) {
    const std::string d = std::to_string(std::max(0, n));
    std::string out;
    for (size_t i = 0; i < d.size(); ++i) {
        if (i > 0 && (d.size() - i) % 3 == 0) out += ',';
        out += d[i];
    }
    return out;
}

// A property of an object's header (its type's fields: (stars (star1 ...)),
// (level_colors (...))) [C data].
// A plain Object's record (class "Object", not decoded by the loader) is
// its Hmx::Object part alone [C data: the configurations, rev 2].
const scene::DataNode* headerProp(const scene::Object* o, const char* key) {
    if (!o) return nullptr;
    const scene::ObjectHeader* h = &o->header;
    if (!h->hasProps && !o->typed && !o->record.empty()) {
        static std::map<const scene::Object*, scene::ObjectHeader> parsed;
        auto it = parsed.find(o);
        if (it == parsed.end()) {
            scene::ObjectHeader ph;
            try {
                size_t pos = 0;
                ph = scene::readObjectHeaderAt(o->record, pos);
            } catch (const std::exception&) {
            }
            it = parsed.emplace(o, ph).first;
        }
        h = &it->second;
    }
    if (!h->hasProps) return nullptr;
    const auto& c = h->props.children;
    for (size_t i = 0; i + 1 < c.size(); ++i)
        if (c[i].str == key) return &c[i + 1];
    return nullptr;
}

}  // namespace

RbHudView::RbHudView() = default;
RbHudView::~RbHudView() = default;

const scene::Object* RbHudView::panelObj(const std::string& name) const { return panel_ ? panel_->root().get(name) : nullptr; }

RbTrackView::Config RbHudView::trackConfig(int tracks) const {
    RbTrackView::Config c;
    auto num = [](const scene::DataNode* n, float& out) {
        if (n) out = n->type == 1 ? n->asFloat() : float(int32_t(n->raw));
    };
    static const bool legacy = SDL_getenv("GD09_BANDCAM_LEGACY") != nullptr;  // C42: every track 1_player_wide's
    const int n = legacy ? 1 : std::clamp(tracks, 1, 3);
    const scene::Object* cfg = panelObj(std::to_string(n) + "_player_wide");
    if (!cfg) cfg = panelObj("1_player_wide");
    if (n > 1) {
        float own = 0;
        num(headerProp(cfg, "own_perspective"), own);
        c.ownPerspective = own != 0;
        num(headerProp(cfg, "x_offset"), c.xOffset), num(headerProp(cfg, "side_angle"), c.sideAngle);
    }
    num(headerProp(cfg, "pitch"), c.pitch), num(headerProp(cfg, "fov"), c.fov);
    num(headerProp(cfg, "y_pos"), c.yPos), num(headerProp(cfg, "z_pos"), c.zPos);
    num(headerProp(cfg, "fade_start"), c.fadeStart), num(headerProp(cfg, "fade_length"), c.fadeLength);
    const scene::Object* self = panel_ && panel_->root().self ? panel_->root().self.get() : nullptr;
    num(headerProp(self, "view_time_easy"), c.viewTimeEasy), num(headerProp(self, "view_time_expert"), c.viewTimeExpert);
    // GD09_BANDCAM=pitch,y,z,fov: the band configuration's camera overridden (development aid).
    if (const char* o = SDL_getenv("GD09_BANDCAM"); o && n > 1) std::sscanf(o, "%f,%f,%f,%f", &c.pitch, &c.yPos, &c.zPos, &c.fov);
    return c;
}

scene::Directory* RbHudView::subdir(const std::string& name) const {
    if (!panel_) return nullptr;
    for (const auto& [owner, d] : panel_->root().subdirs)
        if (owner == name) return d.get();
    return nullptr;
}

const scene::Object* RbHudView::in(const std::string& elem, const std::string& name) const {
    const scene::Directory* d = subdir(elem);
    return d ? d->get(name) : nullptr;
}

// scoreboard's (stars (star1 .. star5)) [C data].
std::vector<const scene::Object*> RbHudView::starList() const {
    std::vector<const scene::Object*> st;
    scene::Directory* sb = subdir("scoreboard");
    if (!sb) return st;
    if (const scene::DataNode* stars = headerProp(sb->self.get(), "stars"))
        for (const auto& c : stars->children)
            if (const scene::Object* o = sb->get(c.str)) st.push_back(o);
    if (st.empty())
        for (int k = 1; k <= 5; ++k)
            if (const scene::Object* o = sb->get("star" + std::to_string(k))) st.push_back(o);
    return st;
}

scene::Directory* RbHudView::starDir(const scene::Object* star) const {
    scene::Directory* sb = subdir("scoreboard");
    if (!sb || !star) return nullptr;
    for (const auto& [o2, d2] : sb->subdirs)
        if (o2 == star->name && d2) return d2.get();
    return nullptr;
}

void RbHudView::load(const GameData& data, scene::MiloLibrary& library) {
    data_ = &data, lib_ = &library;
    try {
        styles_.load(data);
        locale_.load(data);
    } catch (const std::exception& e) {
        SDL_Log("RB HUD: the labels' styles / locale: %s", e.what());
    }
    panel_ = &library.load("track/gen/trackpanel.milo_xbox");
    // The HUD's materials name track_shared.milo's textures (each element
    // milo links ../track_shared.milo) [C data: the RndDir records' subdir].
    try {
        scene::Milo& shared = library.load("track/gen/track_shared.milo_xbox");
        std::function<void(scene::Directory&)> link = [&](scene::Directory& d) {
            if (std::find(d.linked.begin(), d.linked.end(), &shared.root()) == d.linked.end()) d.linked.push_back(&shared.root());
            for (auto& [o, s] : d.subdirs)
                if (s) link(*s);
        };
        link(panel_->root());
    } catch (const std::exception& e) {
        SDL_Log("RB HUD: track_shared.milo: %s", e.what());
    }
    auto* self = panel_->root().self ? panel_->root().self->as<scene::DirObj>() : nullptr;
    cam_ = self && self->hasPanel && !self->panel.cam.empty() ? panel_->root().get(self->panel.cam) : nullptr;
    if (!cam_) cam_ = panel_->root().get("Cam.cam");
    if (!cam_ || !cam_->as<scene::Cam>()) throw std::runtime_error("trackpanel: no camera");
    // Each inline element's loose objects hang from the panel object that
    // holds it (RndDir proxies, as qp_endgame's players).
    for (const auto& [owner, d] : panel_->root().subdirs)
        if (d)
            if (const scene::Object* o = panel_->root().get(owner)) pose_.setDirBase(d.get(), o);
    // Drawn elsewhere: the gem tracks (RbTrackView), the vocals' HUD
    // (VocalTrackView), the guitar / bass effect selectors, the tutorials'
    // pop-ups and the vocalist volume [I: not ported].
    if (SDL_getenv("GD09_HUDLOG"))
        if (const scene::Object* og = panel_->root().get("draw_order.grp"); og && og->as<scene::Group>()) {
            std::string l;
            for (const std::string& n : og->as<scene::Group>()->objects) l += " " + n;
            SDL_Log("RB HUD: draw_order.grp:%s", l.c_str());
            for (const auto& o : panel_->root().objects)
                if (const auto* g = o->as<scene::Group>(); g && o.get() != og) {
                    std::string m;
                    for (const std::string& n : g->objects) m += " " + n;
                    SDL_Log("RB HUD: %s:%s", o->name.c_str(), m.c_str());
                }
        }
    if (SDL_getenv("GD09_HUDLOG"))
        for (const auto& [owner, d] : panel_->root().subdirs) {
            auto* ds = d && d->self ? d->self->as<scene::DirObj>() : nullptr;
            SDL_Log("RB HUD: element %s environ '%s'", owner.c_str(), ds && ds->hasRnd ? ds->rnd.environment.c_str() : "-");
        }
    if (const char* dump = SDL_getenv("GD09_HUDDUMP"); dump && std::string(dump) == "root")
        for (const auto& o : panel_->root().objects) {
            const scene::Trans* t = gfx::transOf(o.get());
            SDL_Log("HUDDUMP root %-28s %-14s showing %d parent %s pos %.1f %.1f %.1f v%d %s", o->name.c_str(), o->cls.c_str(), int(pose_.showing(o.get())),
                    t ? t->parent.c_str() : "-", t ? double(t->local.pos[0]) : 0.0, t ? double(t->local.pos[1]) : 0.0, t ? double(t->local.pos[2]) : 0.0,
                    o->version, o->error.c_str());
            if (!o->error.empty()) {
                std::string hex;
                char b[4];
                for (size_t i = 0; i < o->record.size() && i < 1200; ++i) std::snprintf(b, sizeof b, "%02x", o->record[i]), hex += b;
                SDL_Log("HUDDUMP hex %s %d %s", o->name.c_str(), int(o->record.size()), hex.c_str());
            }
        }
    // development aid: an element's objects (GD09_HUDDUMP=<elem> or <elem>/<subdir>)
    std::vector<std::pair<std::string, scene::Directory*>> dumpDirs;
    for (const auto& [owner, d] : panel_->root().subdirs) {
        if (!d) continue;
        dumpDirs.emplace_back(owner, d.get());
        for (const auto& [o2, d2] : d->subdirs)
            if (d2) dumpDirs.emplace_back(owner + "/" + o2, d2.get());
    }
    if (const char* dump = SDL_getenv("GD09_HUDDUMP"))
        for (const auto& [owner, d] : dumpDirs)
            if (d && owner == dump) {
                const scene::Object* po = panel_->root().get(owner);
                SDL_Log("HUDDUMP %s: holder %s cls %s, dir cls %s, %d objects, %d subdirs", owner.c_str(), po ? po->name.c_str() : "-",
                        po ? po->cls.c_str() : "-", d->cls.c_str(), int(d->objects.size()), int(d->subdirs.size()));
                if (d->self) {
                    std::string hex;
                    char b[4];
                    for (size_t i = 0; i < d->self->record.size() && i < 3000; ++i) std::snprintf(b, sizeof b, "%02x", d->self->record[i]), hex += b;
                    SDL_Log("HUDDUMP hex SELF %d %s", int(d->self->record.size()), hex.c_str());
                    if (const auto* ds = d->self->as<scene::DirObj>())
                        for (size_t i = 0; i < ds->hud.levelColors.size(); ++i)
                            SDL_Log("HUDDUMP level_color %d %.3f %.3f %.3f %.3f", int(i), double(ds->hud.levelColors[i][0]), double(ds->hud.levelColors[i][1]),
                                    double(ds->hud.levelColors[i][2]), double(ds->hud.levelColors[i][3]));
                }
                for (const auto& o : d->objects) {
                    const scene::Trans* t = gfx::transOf(o.get());
                    SDL_Log("HUDDUMP   %-28s %-14s showing %d parent %s pos %.1f %.1f %.1f", o->name.c_str(), o->cls.c_str(), int(pose_.showing(o.get())),
                            t ? t->parent.c_str() : "-", t ? double(t->local.pos[0]) : 0.0, t ? double(t->local.pos[1]) : 0.0, t ? double(t->local.pos[2]) : 0.0);
                }
                for (const auto& o : d->objects)
                    if (const auto* t = o->as<scene::EventTrigger>()) {
                        std::string l;
                        for (const auto& a : t->anims) l += " anim:" + a.anim + (a.enable ? "[" + std::to_string(a.start) + ".." + std::to_string(a.end) + "]" : "");
                        for (const auto& x : t->shows) l += " show:" + x;
                        for (const auto& [x, dl] : t->hideDelays) l += " hide:" + x;
                        for (const auto& x : t->proxyEvents) l += " proxyev:" + x;
                        for (const auto& [a, b] : t->proxyCalls) l += " call:" + a + "." + b;
                        SDL_Log("HUDDUMP   trig %s:%s", o->name.c_str(), l.c_str());
                    } else if (isPropAnim(o.get())) {
                        std::vector<rbprop::KeySet> sets;
                        rbprop::parse(o->record, sets);
                        for (const rbprop::KeySet& k : sets) {
                            std::string l;
                            char b[128];
                            for (const rbprop::Key& key : k.keys) {
                                std::snprintf(b, sizeof b, " @%.1f(%.3f %.3f %.3f %.3f %s)", double(key.frame), double(key.v[0]), double(key.v[1]), double(key.v[2]),
                                              double(key.v[3]), key.name.c_str());
                                l += b;
                            }
                            SDL_Log("HUDDUMP   propanim %s: %s.%s%s type %d:%s", o->name.c_str(), k.target.c_str(), k.prop.c_str(), k.sub.empty() ? "" : ("." + k.sub).c_str(), k.type, l.c_str());
                        }
                    } else if (const auto* ma = o->as<scene::MatAnim>()) {
                        std::string l;
                        char b[96];
                        for (const auto& k : ma->transKeys) std::snprintf(b, sizeof b, " t(%g %g %g @%g)", double(k.v[0]), double(k.v[1]), double(k.v[2]), double(k.frame)), l += b;
                        for (const auto& k : ma->colorKeys) std::snprintf(b, sizeof b, " c(%g %g %g %g @%g)", double(k.v[0]), double(k.v[1]), double(k.v[2]), double(k.v[3]), double(k.frame)), l += b;
                        for (const auto& k : ma->alphaKeys) std::snprintf(b, sizeof b, " a(%g @%g)", double(k.v[0]), double(k.frame)), l += b;
                        for (const auto& k : ma->texKeys) l += " tex(" + k.tex + ")";
                        SDL_Log("HUDDUMP   mnm %s mat %s:%s", o->name.c_str(), ma->mat.c_str(), l.c_str());
                    } else if (const auto* mt = o->as<scene::Mat>()) {
                        SDL_Log("HUDDUMP   mat %s blend %d color %.2f %.2f %.2f %.2f tex %s zmode %d texgen %d wrap %d xfmpos %.2f %.2f", o->name.c_str(), mt->blend,
                                double(mt->color[0]), double(mt->color[1]), double(mt->color[2]), double(mt->color[3]), mt->diffuseTex.c_str(), mt->zMode, mt->texGen,
                                mt->texWrap, double(mt->texXfm.pos[0]), double(mt->texXfm.pos[1]));
                    } else if (const auto* ta = o->as<scene::TransAnim>()) {
                        std::string l;
                        char b[96];
                        for (const auto& k : ta->transKeys) std::snprintf(b, sizeof b, " t(%g %g %g @%g)", double(k.v[0]), double(k.v[1]), double(k.v[2]), double(k.frame)), l += b;
                        for (const auto& k : ta->scaleKeys) std::snprintf(b, sizeof b, " s(%g %g %g @%g)", double(k.v[0]), double(k.v[1]), double(k.v[2]), double(k.frame)), l += b;
                        SDL_Log("HUDDUMP   tnm %s trans %s rate %u:%s", o->name.c_str(), ta->trans.c_str(), ta->anim.rate, l.c_str());
                    } else if (o->cls == "CrowdMeterIcon" || !o->error.empty()) {
                        std::string hex;
                        char b[4];
                        for (size_t i = 0; i < o->record.size() && i < 1500; ++i) std::snprintf(b, sizeof b, "%02x", o->record[i]), hex += b;
                        SDL_Log("HUDDUMP hex %s %d %s", o->name.c_str(), int(o->record.size()), hex.c_str());
                        SDL_Log("HUDDUMP   undecoded %s %s: %s", o->name.c_str(), o->cls.c_str(), o->error.c_str());
                    }
                for (const auto& [o2, s2] : d->subdirs) SDL_Log("HUDDUMP   subdir %s (%d objects)", o2.c_str(), s2 ? int(s2->objects.size()) : -1);
            }
    if (SDL_getenv("GD09_CONFIGLOG"))
        for (const char* c : {"2_player_wide", "3_player_wide", "vocal_only_wide"}) applyConfiguration(c);
    // The one-player meter, the tracks' reference (trackRects).
    applyConfiguration("1_player_wide");
    setCamera();
    if (float cx, cy, w; meterBox(0, cx, cy, w)) refMeter_ = {cx, cy, w};
    hiddenElems_ = {"guitar", "bass", "drum", "vocals", "guitar_effects", "bass_effects", "vocalist_volume",
                    "popup_help_01", "popup_help_02", "popup_help_03"};
    // The crowd meter icons' particle systems (card C22) [C data: each
    // CrowdMeterIcon's star_power.part, parent icon.lbl, played by its
    // star_power.panim from deploy.trig 0..10, stopped at 10 by
    // stop_deploy.trig]. GD09_HUDPARTS_LEGACY=1: none (the original's
    // sparkles around the icon and down the tube were missing).
    hudParts_ = gfx::ParticleSet{}, hudSys_.clear();
    if (!SDL_getenv("GD09_HUDPARTS_LEGACY")) {
        // Every directory under crowd_meter, at any depth (the icons are
        // nested: crowd_meter's own deployment_sparkler.part too).
        std::function<void(const scene::Directory&, int)> walk = [&](const scene::Directory& d, int depth) {
            for (const auto& o : d.objects)
                if (o->as<scene::ParticleSys>() || o->as<scene::ParticleSysAnim>()) hudParts_.add(o.get(), 4111u);
            if (depth < 6)
                for (const auto& [o2, sd] : d.subdirs)
                    if (sd) walk(*sd, depth + 1);
        };
        for (const auto& [owner, d] : panel_->root().subdirs)
            if (d && (owner == "crowd_meter" || owner.find("crowd") != std::string::npos)) walk(*d, 0);
        if (SDL_getenv("GD09_HUDPARTLOG"))
            for (const auto& [owner, d] : panel_->root().subdirs)
                if (d) SDL_Log("HUDPART elem %s (%d subdirs)", owner.c_str(), int(d->subdirs.size()));
    }
    for (gfx::ParticleSystem& sys : hudParts_.systems()) {
        hudSys_[&sys.def()] = &sys;
        if (SDL_getenv("GD09_HUDPARTLOG")) {
            const scene::ParticleSys& d = sys.def();
            SDL_Log("HUDPART have %s %p dir %s life %.1f %.1f speed %.2f %.2f size %.2f %.2f emit %.1f %.1f mat %s rel %.1f parent %s pos %.1f %.1f %.1f..%.1f %.1f %.1f max %d persp %d", d.name.c_str(), (const void*)&d, d.dir ? d.dir->name.c_str() : "-",
                    double(d.life[0]), double(d.life[1]), double(d.speed[0]), double(d.speed[1]), double(d.startSize[0]), double(d.startSize[1]), double(d.emitRate[0]), double(d.emitRate[1]), d.mat.c_str(),
                    double(d.relativeMotion), d.relativeParent.c_str(), double(d.posLow[0]), double(d.posLow[1]), double(d.posLow[2]), double(d.posHigh[0]), double(d.posHigh[1]), double(d.posHigh[2]), d.maxParticles, int(d.perspective));
            SDL_Log("HUDPART have2 %s pitch %.2f %.2f yaw %.2f %.2f force %.2f %.2f %.2f type %d stretch %d %.2f valign %d frameDrive %d drag %.2f grow %.2f shrink %.2f delta %.2f %.2f burst %d", d.name.c_str(), double(d.pitch[0]), double(d.pitch[1]), double(d.yaw[0]), double(d.yaw[1]),
                    double(d.force[0]), double(d.force[1]), double(d.force[2]), d.type, int(d.stretchWithVelocity), double(d.stretchScale), int(d.velocityAlign), int(d.frameDrive), double(d.drag), double(d.growRatio), double(d.shrinkRatio), double(d.deltaSize[0]), double(d.deltaSize[1]), d.maxBurst);
        }
    }
    reset(-1e30f, nullptr);
}

// track_configuration's update (track_paneldir.dta) [C data]: each object
// of `objects` gets its visible and nine xfm values (position, rotation in
// degrees, scale).
void RbHudView::applyConfiguration(const std::string& name) {
    const scene::Object* cfg = panelObj(name);
    if (!cfg) return;
    // GD09_CONFIGLOG=1: the configuration's camera fields and object places.
    if (SDL_getenv("GD09_CONFIGLOG")) {
        auto f = [](const scene::DataNode* n) { return n ? double(n->type == 1 ? n->asFloat() : float(int32_t(n->raw))) : -9999.0; };
        SDL_Log("CONFIG %s: pitch %.2f fov %.2f y %.2f z %.2f fade %.1f+%.1f own %.0f cam_offset %.3f x_offset %.2f side_angle %.2f track_speed %.2f", name.c_str(),
                f(headerProp(cfg, "pitch")), f(headerProp(cfg, "fov")), f(headerProp(cfg, "y_pos")), f(headerProp(cfg, "z_pos")), f(headerProp(cfg, "fade_start")),
                f(headerProp(cfg, "fade_length")), f(headerProp(cfg, "own_perspective")), f(headerProp(cfg, "cam_offset")), f(headerProp(cfg, "x_offset")),
                f(headerProp(cfg, "side_angle")), f(headerProp(cfg, "track_speed")));
        const scene::DataNode* objs = headerProp(cfg, "objects");
        const scene::DataNode* xf = headerProp(cfg, "xfms");
        if (objs && xf)
            for (size_t i = 0; i < objs->children.size() && xf->children.size() >= (i + 1) * 9; ++i) {
                double v[9];
                for (int k = 0; k < 9; ++k) v[k] = f(&xf->children[i * 9 + size_t(k)]);
                SDL_Log("CONFIG   %-24s pos %.1f %.1f %.1f rot %.1f %.1f %.1f scale %.2f %.2f %.2f", objs->children[i].str.c_str(), v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8]);
            }
    }
    config_ = name;
    configured_.clear();
    const scene::DataNode* objs = headerProp(cfg, "objects");
    const scene::DataNode* vis = headerProp(cfg, "visibles");
    const scene::DataNode* xf = headerProp(cfg, "xfms");
    if (!objs || !vis || !xf) return;
    for (size_t i = 0; i < objs->children.size(); ++i) {
        const scene::Object* o = panelObj(objs->children[i].str);
        if (!o) continue;
        configured_.push_back(o->name);
        if (i < vis->children.size()) {
            const scene::DataNode& v = vis->children[i];
            pose_.setShowing(o, v.type == 1 ? v.asFloat() != 0 : int32_t(v.raw) != 0);
        }
        if (xf->children.size() < (i + 1) * 9) continue;
        float f[9];
        for (int k = 0; k < 9; ++k) {
            const scene::DataNode& n = xf->children[i * 9 + size_t(k)];
            f[k] = n.type == 1 ? n.asFloat() : float(int32_t(n.raw));
        }
        // set_local_rot x y z (degrees), set_local_scale [I: the Euler order
        // as Hmx's MakeRotMatrix: z, then x, then y].
        const float d = 3.14159265f / 180.0f;
        const float cx = std::cos(f[3] * d), sx = std::sin(f[3] * d), cy = std::cos(f[4] * d), sy = std::sin(f[4] * d),
                    cz = std::cos(f[5] * d), sz = std::sin(f[5] * d);
        // Rows are the local axes (scene::Xfm): R = Rz * Rx * Ry in row-vector form [I].
        const float rz[9] = {cz, sz, 0, -sz, cz, 0, 0, 0, 1};
        const float rx[9] = {1, 0, 0, 0, cx, sx, 0, -sx, cx};
        const float ry[9] = {cy, 0, -sy, 0, 1, 0, sy, 0, cy};
        auto mul = [](const float* a, const float* b, float* o3) {
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 3; ++c) o3[r * 3 + c] = a[r * 3] * b[c] + a[r * 3 + 1] * b[3 + c] + a[r * 3 + 2] * b[6 + c];
        };
        float t[9], m[9];
        mul(ry, rx, t);
        mul(t, rz, m);
        scene::Xfm x;
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c) x.rot[size_t(r * 3 + c)] = m[r * 3 + c] * f[6 + r];
        x.pos = {f[0], f[1], f[2]};
        pose_.setLocal(o, x);
    }
}

void RbHudView::reset(float introAtMs, const TempoMap* tempo) {
    tempo_ = tempo;
    if (!panel_) return;
    pose_.clear();
    // A3-012: the tutorial's trackpanel triggers survive the HUD's reset for
    // a lesson's next song (run again at the next draw; empty outside a tutorial).
    tutorial_tv::pendingTriggers() = tutorial_tv::firedTriggers();
    for (const auto& [owner, d] : panel_->root().subdirs)
        if (d)
            if (const scene::Object* o = panel_->root().get(owner)) pose_.setDirBase(d.get(), o);
    tasks_.clear();
    animFrame_.clear();
    texts_.clear();
    labelColors_.clear();
    envFade_.clear();
    mtvPlayed_ = false;
    introAtMs_ = introAtMs;
    introPlayed_ = false;
    lastMs_ = -1e30f;
    seen_ = {};
    crowdDeployed_ = 0;
    hudParts_.reset();
    scoreShown_.clear();
    bandMultShown_ = 0;
    wonSeen_ = lostSeen_ = codaSeen_ = false;
    codaResultSeen_ = 0;
    for (const std::string& n : endHidden_) hiddenElems_.erase(std::remove(hiddenElems_.begin(), hiddenElems_.end(), n), hiddenElems_.end());
    endHidden_.clear();
    unisonSeen_ = -1, unisonResultSeen_ = 0;  // card C48
    unisonPendingId_ = -1, unisonDueMs_ = unisonResultDueMs_ = -1e30f;  // card C49
    excitementSeen_ = -1, starsSeen_ = -1;
    config_.clear();
    // The panel's reset: reset_all.trig, then each element's (track_paneldir.dta
    // reset, turn_everything_off) [C data].
    trigger(&panel_->root(), "reset_all.trig", 0);
    for (const auto& [owner, d] : panel_->root().subdirs)
        if (d && std::find(hiddenElems_.begin(), hiddenElems_.end(), owner) == hiddenElems_.end()) trigger(d.get(), "reset.trig", 0);
    // RB2's scoreboard: set_config normal (config_normal.trig: the band's
    // score alone, the Battle of the Bands opponent and VS hidden) and
    // set_num_stars 0 (the first star shown) [C data: scoreboard.dta; I:
    // who sends normal; solo and band play are normal].
    if (scene::Directory* sb = subdir("scoreboard")) {
        // scoreboard.dta reset: every star hidden at frame 0 and reset,
        // stars_offset.tnm and gold_stars.anim at 0; set_config normal:
        // config_normal.trig, set_star_battle FALSE (star_battle_off.trig),
        // config_normal's show_stars TRUE (stars.grp shown) [C data] (card
        // C16: the star battle's two indicators drew in and under the box).
        currentStar_ = 0, sweepPct_ = 0, gold_ = false;
        for (const scene::Object* star : starList()) {
            pose_.setShowing(star, false);
            if (scene::Directory* d = starDir(star)) {
                setFrame(d->get("sweep.mnm"), 0);
                trigger(d, "reset.trig", 0);
            }
        }
        setFrame(sb->get("stars_offset.tnm"), 0);
        setFrame(sb->get("gold_stars.anim"), 0);
        trigger(sb, "config_normal.trig", 0);
        trigger(sb, "star_battle_off.trig", 0);
        if (const scene::Object* g = sb->get("stars.grp")) pose_.setShowing(g, true);
    }
    // C4: The Beatles' trackpanel saves crowd_meter (the band meter left of
    // the track: the tube and each player's instrument icon) hidden; the
    // modes show it (config/modes.dta (show_crowd_meter TRUE), FALSE in the
    // practice / tutorial modes) and the reference's every song frame has it
    // (20_song_*, 21_autoplay_*: the tube at x 70..100, y 245..560) [C data;
    // I: the panel shows it as the song starts]. GD09_CROWDSHOW_LEGACY=1: hidden.
    if (!SDL_getenv("GD09_CROWDSHOW_LEGACY"))
        if (const scene::Object* cm = panelObj("crowd_meter")) pose_.setShowing(cm, true);
    // C30: mtv_overlay hidden until intro_end (fade.anim frame 0:
    // mtv_overlay.showing FALSE, ui.env.fade_max 0) [C data].
    if (scene::Directory* mo = subdir("mtv_overlay")) setFrame(mo->get("fade.anim"), 0);
    runTasks(0);
}

// ---- EventTriggers, anims, PropAnims (as RbTrackView's, GD09-045) --------

bool RbHudView::trigger(const scene::Directory* d, const std::string& name, float nowMs) {
    const scene::Object* o = d ? d->get(name) : nullptr;
    const scene::EventTrigger* t = o ? o->as<scene::EventTrigger>() : nullptr;
    if (!t) return false;
    trigger(*t, nowMs);
    return true;
}

void RbHudView::trigger(const scene::EventTrigger& t, float nowMs) {
    const scene::Directory* d = t.dir;
    if (!d) return;
    static const bool log = SDL_getenv("GD09_HUDLOG") != nullptr;
    if (log) SDL_Log("RB HUD: %.0f ms %s %s (%d anims, %d shows, %d hides)", double(nowMs), d->name.c_str(), t.name.c_str(), int(t.anims.size()),
                     int(t.shows.size()), int(t.hideDelays.size()));
    for (const auto& a : t.anims) {
        const scene::Object* anim = a.anim.empty() ? nullptr : d->resolve(a.anim);
        if (!anim) continue;
        float from = 0, to = isPropAnim(anim) ? propAnimEnd(*anim) : gfx::ScenePose::endFrame(anim);
        int type = 0;
        if (a.enable) {
            from = a.start, to = a.end;
            if (a.type == "loop") type = 1;
            if (a.type == "dest") {
                auto it = animFrame_.find(anim);
                from = it != animFrame_.end() ? it->second : a.end;
            }
        }
        const float len = std::fabs(to - from);
        const float scale = a.enable && a.period > 0 ? (len > 0 ? len / (a.period * kFps) : 1.0f) : (a.scale != 0 ? std::fabs(a.scale) : 1.0f);
        // The entry's rate (GD09-070): be_ready.trig's be_color_pulse.anim
        // loops 0..1 at k1_fpb, one pulse a beat; at 30 a second it pulsed
        // 30 times a second and the Overdrive meter flickered.
        if (log)
            SDL_Log("RB HUD:   anim %s %.1f..%.1f type %d scale %.2f delay %.2f rate %d period %.2f", a.anim.c_str(), double(from), double(to), type, double(scale), double(a.delay),
                    int(a.rate), double(a.period));
        animate(anim, from, to, type, scale, nowMs + std::max(0.0f, a.delay) * 1000.0f, a.period > 0 || gfx::highwayLegacy() ? gfx::k30Fps : int(a.rate));
    }
    for (const auto& s : t.shows)
        if (const scene::Object* o = d->resolve(s)) pose_.setShowing(o, true);
    for (const auto& [name, delay] : t.hideDelays)
        if (const scene::Object* o = d->resolve(name)) {
            if (delay <= 0) pose_.setShowing(o, false);
            else animate(o, 0, 0, 2, 1, nowMs + delay * 1000.0f);
        }
    for (const std::string& e : t.proxyEvents)
        if (const scene::Object* o = !e.empty() ? d->get(e) : nullptr)
            if (auto* next = o->as<scene::EventTrigger>(); next && next != &t) trigger(*next, nowMs);
}

void RbHudView::animate(const scene::Object* anim, float from, float to, int type, float scale, float startMs, int rate) {
    tasks_.erase(std::remove_if(tasks_.begin(), tasks_.end(), [&](const Task& k) { return k.anim == anim && k.type != 2; }), tasks_.end());
    Task k;
    k.anim = anim, k.from = from, k.to = to, k.type = type, k.scale = scale, k.t0 = startMs, k.rate = rate;
    tasks_.push_back(k);
    if (type != 2 && startMs <= lastMs_ + 0.5f) setFrame(anim, from);
}

void RbHudView::setFrame(const scene::Object* anim, float frame) {
    if (!anim) return;
    animFrame_[anim] = frame;
    if (isPropAnim(anim)) {
        applyPropAnim(*anim, frame);
    } else if (auto* g = anim->as<scene::Group>()) {
        for (const std::string& n : g->objects)
            if (const scene::Object* o = g->dir ? g->dir->resolve(n) : nullptr; o && o != g)
                if (isPropAnim(o) || o->as<scene::Group>() || o->as<scene::TransAnim>() || o->as<scene::MatAnim>() || o->as<scene::AnimFilter>() ||
                    o->as<scene::MeshAnim>())
                    setFrame(o, frame);
    } else {
        pose_.setFrame(anim, frame);
    }
}

void RbHudView::runTasks(float nowMs) {
    for (size_t k = 0; k < tasks_.size();) {
        const Task t = tasks_[k];
        if (nowMs < t.t0) {
            ++k;
            continue;
        }
        if (t.type == 2) {
            pose_.setShowing(t.anim, false);
            tasks_.erase(tasks_.begin() + long(k));
            continue;
        }
        const float run = float(gfx::animFrames(t.rate, t.t0, nowMs, tempo_)) * t.scale;
        const float len = t.to - t.from;
        bool done = false;
        float f;
        if (t.type == 1 && std::fabs(len) > 1e-4f) f = t.from + std::fmod(run, std::fabs(len)) * (len < 0 ? -1.0f : 1.0f);
        else if (run >= std::fabs(len)) f = t.to, done = true;
        else f = t.from + run * (len < 0 ? -1.0f : 1.0f);
        setFrame(t.anim, f);
        if (done) tasks_.erase(tasks_.begin() + long(k));
        else ++k;
    }
}

// PropAnim rev 5 / 9 (render/rb_prop_anim.h) [C data]:
// a Mat's color / alpha / diffuse_tex, an object's showing; other keys
// are skipped.
bool RbHudView::applyPropAnim(const scene::Object& anim, float frame) {
    return applyPropAnimTo(anim, frame, pose_, &labelColors_, &envFade_, [this](const std::string& n) { return panelObj(n); });
}

// Card C48: the keys onto any view's pose (RbHudView's, VocalTrackView's).
bool RbHudView::applyPropAnimTo(const scene::Object& anim, float frame, gfx::ScenePose& pose_, std::map<const scene::Object*, std::array<float, 3>>* labelColors,
                                std::map<const scene::Environ*, float>* envFade, const std::function<const scene::Object*(const std::string&)>& panelObj) {
    std::vector<rbprop::KeySet> sets;
    const bool whole = rbprop::parse(anim.record, sets);
    for (const rbprop::KeySet& k : sets) {
        const std::string& prop = k.prop;
        const scene::Object* obj = anim.dir ? anim.dir->resolve(k.target) : nullptr;
        const scene::Mat* mat = obj ? obj->as<scene::Mat>() : nullptr;
        if (k.keys.empty()) continue;
        const rbprop::Key* step = &k.keys[0];
        for (const rbprop::Key& key : k.keys)
            if (key.frame <= frame + 1e-3f) step = &key;
        if (k.type == 2) {
            if (mat && prop == "diffuse_tex")
                if (const scene::Tex* t = anim.dir->resolve<scene::Tex>(step->name)) pose_.matState(mat).tex = t;
        } else if (k.type == 1) {
            // Linear between keys when the set interpolates (card C16: the
            // crowd icon's icon_state.anim fades white -> red over frames
            // 0..20; the original's needle is pink part way [captures]).
            std::array<float, 4> c = step->v;
            if (k.interp != 0)
                for (size_t i = 0; i + 1 < k.keys.size(); ++i) {
                    const rbprop::Key &a = k.keys[i], &b = k.keys[i + 1];
                    if (a.frame <= frame && frame < b.frame && b.frame > a.frame) {
                        const float u = (frame - a.frame) / (b.frame - a.frame);
                        for (size_t j = 0; j < 4; ++j) c[j] = a.v[j] + (b.v[j] - a.v[j]) * u;
                    }
                }
            if (mat && prop == "color") {
                gfx::ScenePose::MatState& st = pose_.matState(mat);
                st.hasColor = true;
                st.rgb[0] = c[0], st.rgb[1] = c[1], st.rgb[2] = c[2];
                st.hasAlpha = true;
                st.alpha = c[3];
            } else if (obj && obj->as<scene::BandLabel>() && prop == "color_normal") {
                // A label's colour (crowd icon's icon.lbl) [C data].
                if (labelColors) (*labelColors)[obj] = {c[0], c[1], c[2]};
            }
        } else if (k.type == 0) {
            float out = 0, pv = 0, pf = 0;
            bool have = false;
            for (const rbprop::Key& key : k.keys) {
                const float kv = key.v[0], kf = key.frame;
                if (!have || kf <= frame) out = kv;
                else if (pf <= frame && kf > frame) out = pv + (kv - pv) * (frame - pf) / (kf - pf);
                pv = kv, pf = kf, have = true;
            }
            if (mat && prop == "alpha") {
                gfx::ScenePose::MatState& st = pose_.matState(mat);
                st.hasAlpha = true;
                st.alpha = std::clamp(out, 0.0f, 1.0f);
            } else if (mat && prop == "tex_xfm") {
                // band_meter_fill.anim: the Overdrive bar's texture slides
                // along x with the energy [C data].
                gfx::ScenePose::MatState& st = pose_.matState(mat);
                if (!st.hasXfm) st.texXfm = mat->texXfm;
                st.hasXfm = true;
                const int axis = k.sub == "y" ? 1 : k.sub == "z" ? 2 : 0;
                st.texXfm.pos[size_t(axis)] = out;
            }
        } else if (k.type == 3) {
            if (obj && prop == "showing") pose_.setShowing(obj, step->v[0] != 0);
            // C30: the directory's own showing (mtv_overlay's fade.anim keys
            // mtv_overlay.showing): the panel object that holds it [C data].
            if (prop == "showing" && anim.dir && k.target == anim.dir->name)
                if (const scene::Object* holder = panelObj ? panelObj(k.target) : nullptr; holder && holder != obj) pose_.setShowing(holder, step->v[0] != 0);
        } else if (k.type == 4 || k.type == 5) {
            // C30 (GAP-022): an object's position / scale (vector3) and
            // rotation (quat): player_intro's pop.anim scales intro.grp
            // 0 -> 1.3 -> 1 (the "Player 1" badge never grew from scale 0),
            // mtv_overlay's master / cover.anim place artist.lbl [C data;
            // linear between keys when the set interpolates I].
            const scene::Trans* tr = obj ? gfx::transOf(obj) : nullptr;
            if (!tr) continue;
            std::array<float, 4> v = step->v;
            if (k.interp != 0)
                for (size_t i = 0; i + 1 < k.keys.size(); ++i) {
                    const rbprop::Key &a = k.keys[i], &b = k.keys[i + 1];
                    if (a.frame <= frame && frame < b.frame && b.frame > a.frame) {
                        const float u = (frame - a.frame) / (b.frame - a.frame);
                        for (size_t j = 0; j < 4; ++j) v[j] = a.v[j] + (b.v[j] - a.v[j]) * u;
                    }
                }
            scene::Xfm x = pose_.local(obj);
            auto rowLen = [&](int r) {
                return std::sqrt(x.rot[size_t(r * 3)] * x.rot[size_t(r * 3)] + x.rot[size_t(r * 3 + 1)] * x.rot[size_t(r * 3 + 1)] + x.rot[size_t(r * 3 + 2)] * x.rot[size_t(r * 3 + 2)]);
            };
            if (k.type == 5 && prop == "position") {
                x.pos = {v[0], v[1], v[2]};
            } else if (k.type == 5 && prop == "scale") {
                // The rows' directions kept, their lengths the scale.
                for (int r = 0; r < 3; ++r) {
                    const float len = rowLen(r);
                    const float want = v[size_t(r)];
                    if (len > 1e-6f)
                        for (int c = 0; c < 3; ++c) x.rot[size_t(r * 3 + c)] *= want / len;
                    else
                        for (int c = 0; c < 3; ++c) x.rot[size_t(r * 3 + c)] = r == c ? want : 0.0f;
                }
            } else if (k.type == 4 && prop == "rotation") {
                const float qx = v[0], qy = v[1], qz = v[2], qw = v[3];
                const float m[9] = {1 - 2 * (qy * qy + qz * qz), 2 * (qx * qy + qz * qw),     2 * (qx * qz - qy * qw),
                                    2 * (qx * qy - qz * qw),     1 - 2 * (qx * qx + qz * qz), 2 * (qy * qz + qx * qw),
                                    2 * (qx * qz + qy * qw),     2 * (qy * qz - qx * qw),     1 - 2 * (qx * qx + qy * qy)};
                for (int r = 0; r < 3; ++r) {
                    const float len = rowLen(r) > 1e-6f ? rowLen(r) : 1.0f;
                    for (int c = 0; c < 3; ++c) x.rot[size_t(r * 3 + c)] = m[r * 3 + c] * len;
                }
            } else {
                continue;
            }
            pose_.setLocal(obj, x);
        }
        if (k.type == 0 && obj && obj->as<scene::Environ>() && prop == "fade_max") {
            float out = k.keys[0].v[0];
            for (size_t i = 0; i < k.keys.size(); ++i) {
                if (frame >= k.keys[i].frame) out = k.keys[i].v[0];
                if (i + 1 < k.keys.size() && frame > k.keys[i].frame && frame < k.keys[i + 1].frame) {
                    const float u = (frame - k.keys[i].frame) / (k.keys[i + 1].frame - k.keys[i].frame);
                    out = k.keys[i].v[0] + (k.keys[i + 1].v[0] - k.keys[i].v[0]) * u;
                    break;
                }
            }
            if (envFade) (*envFade)[obj->as<scene::Environ>()] = std::clamp(out, 0.0f, 1.0f);
        }
    }
    return whole;
}

void RbHudView::setText(const std::string& elem, const std::string& text, const std::string& value) {
    if (const scene::Object* o = in(elem, text)) texts_[o] = value;
}

// ---- What drives each element ------------------------------------------

void RbHudView::drive(const State& s, float nowMs) {
    // track_paneldir.dta configure_tracks: the configuration by the gem
    // tracks' count (widescreen: the port draws 16:9) [C data].
    const size_t n = std::min<size_t>(s.tracks.size(), 3);
    const std::string want = n == 0 ? "vocal_only_wide" : std::to_string(n) + "_player_wide";
    if (config_ != want) {
        applyConfiguration(want);
        // set_showing per instrument: the crowd meter's icons (configure_tracks) [C data].
        if (scene::Directory* cm = subdir("crowd_meter"); cm && SDL_getenv("GD09_CMDUMP"))
            for (const auto& o : cm->objects) {
                const scene::Trans* tr = gfx::transOf(o.get());
                SDL_Log("CMDUMP %s %s parent %s", o->cls.c_str(), o->name.c_str(), tr ? tr->parent.c_str() : "-");
            }
        if (scene::Directory* cm = subdir("crowd_meter"))
            for (const char* inst : {"guitar", "bass", "drum", "vocals"}) {
                bool on = std::string(inst) == "vocals" ? s.vocals : false;
                for (const Track& t : s.tracks)
                    if (t.part == inst) on = true;
                if (const scene::Object* o = cm->get(inst)) pose_.setShowing(o, on);
                if (const scene::Object* g = cm->get(std::string(inst) + ".grp")) pose_.setShowing(g, on);
            }
        trackRects_.clear();
        // No vocals: scoreboard_to_top.tnm at frame 1 [C data].
        setFrame(panelObj("scoreboard_to_top.tnm"), s.vocals && n > 0 ? 0.0f : 1.0f);
        // C30 (GAP-022): the title card's mtv_overlay_to_top.tnm the same way
        // (the vocal track's scroll holds the top otherwise) [C data: the
        // TransAnim beside scoreboard_to_top.tnm; I: the same rule].
        setFrame(panelObj("mtv_overlay_to_top.tnm"), s.vocals && n > 0 ? 0.0f : 1.0f);
    }
    // The tracks' places once the meters show (reset_all.trig hides
    // player_hud.grp until the intro).
    if (n > 1 && trackRects_.empty()) {
        setCamera();
        for (size_t i = 0; n > 1 && i < n; ++i) {
            float cx, cy, w;
            if (!meterBox(int(i), cx, cy, w)) {
                trackRects_.clear();
                break;
            }
            const float k = w / refMeter_[2];
            trackRects_.push_back({(cx - refMeter_[0] * k) / 1280.0f, (cy - refMeter_[1] * k) / 720.0f, k, k});
        }
        if (SDL_getenv("GD09_HUDLOG"))
            for (const auto& r : trackRects_)
                SDL_Log("RB HUD: %s track rect %.3f %.3f %.3f %.3f (meter ref %.0f %.0f %.0f)", want.c_str(), double(r[0]), double(r[1]), double(r[2]), double(r[3]),
                        double(refMeter_[0]), double(refMeter_[1]), double(refMeter_[2]));
    }
    // on_extend: play_intro (intro.trig) [C data].
    if (!introPlayed_ && nowMs >= introAtMs_) {
        introPlayed_ = true;
        trigger(&panel_->root(), "intro.trig", std::max(nowMs, introAtMs_));
    }
    // C30 (GAP-022): mtv_overlay intro_end (game.dta intro_start: intro_end
    // at beat 0, with on_extend): setup_text, then fade.anim when the mode
    // shows it (modes.dta show_mtv_overlay) [C data].
    if (!mtvPlayed_ && introPlayed_ && s.mtvOverlay)
        if (scene::Directory* mo = subdir("mtv_overlay")) {
            mtvPlayed_ = true;
            if (const scene::Object* o = mo->get("song.lbl")) texts_[o] = s.songName;
            if (const scene::Object* o = mo->get("artist.lbl")) texts_[o] = s.songArtist;
            setFrame(mo->get(s.songMaster ? "master.anim" : "cover.anim"), 0);
            if (const scene::Object* fade = mo->get("fade.anim")) {
                // {fade.anim animate}: its whole range at its own rate [C data].
                std::vector<rbprop::KeySet> sets;
                float end = 0;
                uint32_t rate = 0;
                rbprop::parse(fade->record, sets, &end, &rate);
                // Its keys run to frame 140 (hidden from 130) past the
                // record's range end (93, where fade_max is still 0.66): the
                // original's card fades out completely [captures], so the
                // last key [I].
                float last = std::isfinite(end) ? end : 0.0f;
                for (const rbprop::KeySet& k : sets)
                    for (const rbprop::Key& key : k.keys) last = std::max(last, key.frame);
                animate(fade, 0, last, 0, 1, std::max(nowMs, introAtMs_), rate <= 3 ? int(rate) : int(gfx::k30Fps));
            }
        }

    for (size_t i = 0; i < n; ++i) {
        const Track& t = s.tracks[i];
        TrackSeen& w = seen_[i];
        char nm[32];
        // The instrument's icon letter in the icon font (player_intro.dta
        // guitar_intro "G", player_feedback.dta setup_player B / D / G / V) [C data].
        const std::string icon = t.part == "bass" ? "B" : t.part == "drum" ? "D" : t.part == "vocals" ? "V" : "G";
        // gem_track.dta play_intro: player_intro intro (intro.trig 0.01 s
        // later), hide 2 s later; setup_player sets icon.lbl and
        // player_name.lbl (configure_tracks' setup_player_intro) [C data].
        std::snprintf(nm, sizeof nm, "player_intro_%02d", int(i + 1));
        if (scene::Directory* pi = subdir(nm)) {
            if (introSet_[i] != t.part + "/" + t.name) {
                introSet_[i] = t.part + "/" + t.name;
                if (const scene::Object* o = pi->get("icon.lbl")) texts_[o] = icon;
                if (const scene::Object* o = pi->get("player_name.lbl")) texts_[o] = t.name;
            }
            // Card C42: a band's "Player N" badges all pop in with the panel's
            // intro (song 0.02 s), not with their tracks [captures b4].
            const float labelAt = t.labelAtMs > -1e29f ? t.labelAtMs : t.introAtMs;
            if (!w.intro && nowMs >= labelAt) {
                w.intro = true;
                trigger(pi, "intro.trig", labelAt + 10);
            }
            // C30 (GAP-022): hide.trig when its 2 s are up, not scheduled at
            // once: its pop.anim (frame 0) replaced intro.trig's pop.anim
            // task in the same frame, so the "Player 1" badge never showed.
            if (w.intro && !w.introHidden && nowMs >= labelAt + 2000) {
                w.introHidden = true;
                trigger(pi, "hide.trig", labelAt + 2000);
            }
        }
        // crowd_meter.dta send_icon: each instrument's icon.lbl [C data].
        if (scene::Directory* cm = subdir("crowd_meter"))
            for (const auto& [o2, d2] : cm->subdirs)
                if (o2 == t.part && d2)
                    if (const scene::Object* o = d2->get("icon.lbl")) texts_[o] = icon;
        // band_power_meter.dta set_energy: extend_anim.grp at the energy;
        // the state none / ready / deploying fires be_filling / be_ready /
        // be_deploying [C data; ready at 0.5 (scoring.dtb) I].
        std::snprintf(nm, sizeof nm, "star_power_%02d", int(i + 1));
        if (scene::Directory* sp = subdir(nm)) {
            // gem_track.dta energy_added (a phrase captured: a quarter of
            // the meter at once) -> spotlight_phrase_success.trig [C data;
            // the jump as the sign I].
            if (w.energy >= 0 && t.energy - w.energy > 0.1f && !t.deploying) trigger(sp, "spotlight_phrase_success.trig", nowMs);
            if (t.energy != w.energy) setFrame(sp->get("extend_anim.grp"), t.energy), w.energy = t.energy;
            const int st = t.deploying ? 2 : t.energy >= 0.5f ? 1 : 0;
            if (st != w.state) {
                trigger(sp, st == 2 ? "be_deploying.trig" : st == 1 ? "be_ready.trig" : "be_filling.trig", nowMs);
                if (st == 0) setFrame(sp->get("extend_anim.grp"), t.energy);
                w.state = st;
            }
        }
        // streak_meter.dta: set_multiplier (super streak at the max:
        // show_blue / hide_blue), multiplier_changed (multiplier.txt "Nx"
        // over 1, multi-meter_anim.tnm, new_streak.trig), set_hit (the wipe:
        // the streak's share of the next multiplier) and break [C data; the
        // wipe's share I: ten notes a multiplier].
        std::snprintf(nm, sizeof nm, "streak_meter_%02d", int(i + 1));
        if (scene::Directory* sm = subdir(nm)) {
            const int mult = std::max(1, t.streakMultiplier), total = std::max(1, t.totalMultiplier);
            if (mult < w.mult && w.mult > 1) trigger(sm, "broken_glow.trig", nowMs);
            if (mult != w.mult) trigger(sm, mult >= t.maxMultiplier ? "show_blue.trig" : "hide_blue.trig", nowMs);
            w.mult = mult;
            if (total != w.total) {
                const scene::Object* mm = sm->get("multi-meter_anim.tnm");
                switch (total) {
                case 2: animate(mm, 0, 8, 0, 1, nowMs); break;
                case 5: case 6: setFrame(mm, 8); break;
                case 10: setFrame(mm, 10); break;
                case 12: setFrame(mm, 9); break;
                default: break;
                }
                if (const scene::Object* txt = sm->get("multiplier.txt")) {
                    pose_.setShowing(txt, total > 1);
                    texts_[txt] = std::to_string(total) + "x";
                }
                if (total > 1 && w.total > 0) trigger(sm, "new_streak.trig", nowMs);
                w.total = total;
            }
            const float hit = mult >= t.maxMultiplier ? 1.0f : float(t.streak % 10) / 10.0f;
            setFrame(sm->get("meter_wipe.mnm"), hit);
        }
        // failed_feedback.dta failed: strikes, failed.lbl, bfb_failed.trig;
        // saved: bfb_failed_end.trig, bfb_saved.trig 0.4 s later [C data].
        std::snprintf(nm, sizeof nm, "failed_feedback_%02d", int(i + 1));
        if (scene::Directory* ff = subdir(nm); ff && t.failed != w.failed) {
            if (t.failed) {
                trigger(ff, "reset.trig", nowMs);
                if (const scene::Object* o = ff->get("failed.lbl")) texts_[o] = locale_.text("Failed!");
                if (const scene::Object* o = ff->get("strikes_bg.grp")) pose_.setShowing(o, true);
                trigger(ff, "bfb_failed.trig", nowMs);
            } else {
                trigger(ff, "bfb_failed_end.trig", nowMs);
                trigger(ff, "bfb_saved.trig", nowMs + 400);
            }
            w.failed = t.failed;
        }
        // player_feedback.dta start_solo / set_percent / end_solo [C data].
        std::snprintf(nm, sizeof nm, "player_feedback_%02d", int(i + 1));
        if (scene::Directory* pf = subdir(nm)) {
            if (t.soloActive && !w.solo) {
                trigger(pf, "reset.trig", nowMs), trigger(pf, "solo_start.trig", nowMs);
                if (const scene::Object* o = pf->get("icon.lbl")) texts_[o] = icon;
                if (const scene::Object* o = pf->get("player_name.lbl")) texts_[o] = t.name;
            }
            // Audit 3 D1: player_feedback.dta solo_end ($sym $in_val): the
            // award's text (scoring.dta's token through the locale, in caps:
            // solid_solo reads "Good Solo!") and the bonus with fmt_score +
            // " POINTS" before solo_end.trig. GD09_SOLOTEXT_LEGACY=1: the
            // milo's own texts.
            static const bool soloTextLegacy = SDL_getenv("GD09_SOLOTEXT_LEGACY") != nullptr;
            if (!soloTextLegacy && t.soloResults != w.soloResults && !t.soloToken.empty()) {
                std::string rating = locale_.text(t.soloToken);
                for (char& c : rating) c = char(std::toupper(static_cast<unsigned char>(c)));
                if (const scene::Object* o = pf->get("solo_rating.lbl")) texts_[o] = rating;
                std::string pts = locale_.text("points");
                for (char& c : pts) c = char(std::toupper(static_cast<unsigned char>(c)));
                if (const scene::Object* o = pf->get("score.txt")) texts_[o] = fmtScore(t.soloPoints) + " " + pts;
                // C11: the Beatles' box names its labels score.lbl (the
                // number) and points.lbl (the word) [C data: player_feedback_01].
                if (!soloBoxLegacy()) {
                    if (const scene::Object* o = pf->get("score.lbl")) texts_[o] = fmtScore(t.soloPoints);
                    if (const scene::Object* o = pf->get("points.lbl")) texts_[o] = pts;
                }
                w.soloResults = t.soloResults;
            }
            if (!t.soloActive && w.solo) trigger(pf, "solo_end.trig", nowMs);
            if (t.soloActive) {
                const std::string pct = std::to_string(t.soloPercent) + "%";
                if (const scene::Object* txt = pf->get("solo_percent.txt")) texts_[txt] = pct;
                if (const scene::Object* lbl = pf->get("solo_percent.lbl"); lbl && !soloBoxLegacy()) texts_[lbl] = pct;  // C11: the Beatles' name
                // Audit 3 D2 (A3-058): set_percent's frame is v / 100 x
                // end_frame, but percent_growth.tnm's last segment (scale
                // keys 0.4 @0, 0.55 @5..25, 0.0001 @30) is solo_end.trig's
                // shrink: the measured box holds full size at 100 % until the
                // solo's end marker, so the frame stops at the last hold key
                // [I: the cap; measured]. pop.tnm (1.75 -> 2.25 -> 1.75 over 3
                // frames) plays on each change of the value.
                // GD09_SOLOPCT_LEGACY=1: the frame uncapped, no pop.
                static const bool pctLegacy = SDL_getenv("GD09_SOLOPCT_LEGACY") != nullptr;
                // Audit 3 batch 4 (rules3 3): the original drives the box
                // itself, never set_percent: frame = p x 0.1 (a float; 100 %
                // is frame 10, in the 0.55 hold), and solo_end.trig's dest
                // anim (to 30) shrinks it. GD09_SOLOFRAME_LEGACY=1: the
                // batch-2 v / 100 x end_frame capped at the last hold key.
                static const bool frameLegacy = SDL_getenv("GD09_SOLOFRAME_LEGACY") != nullptr;
                if (const scene::Object* g = pf->get("percent_growth.tnm")) {
                    float f = float(t.soloPercent) / 100.0f * gfx::ScenePose::endFrame(g);
                    if (!pctLegacy && !frameLegacy) f = float(t.soloPercent) * 0.1f;
                    else if (!pctLegacy)
                        if (const auto* ta = g->as<scene::TransAnim>(); ta && ta->scaleKeys.size() >= 2) f = std::min(f, ta->scaleKeys[ta->scaleKeys.size() - 2].frame);
                    setFrame(g, f);
                }
                if (!pctLegacy && (t.soloPercent != w.soloPercent || (!frameLegacy && !w.solo)))
                    if (const scene::Object* pop = pf->get("pop.tnm")) animate(pop, 0, gfx::ScenePose::endFrame(pop), 0, 1, nowMs, gfx::k30Fps);
                w.soloPercent = t.soloPercent;
            } else {
                w.soloPercent = -1;
            }
            w.solo = t.soloActive;
        }
        // crowd_meter.dta: each instrument's icon group at its health [I:
        // the rating 0..1 as the frame; the editor's range is -1..1].
        if (scene::Directory* cm = subdir("crowd_meter")) {
            if (const scene::Object* g = cm->get(t.part + ".grp")) setFrame(g, t.rating);
            // The icon itself rides <part>.tnm (guitar.tnm: frame 0 the
            // meter's bottom, 1 its top) [C data: the keys; card C16].
            if (const scene::Object* tn = cm->get(t.part + ".tnm")) setFrame(tn, std::clamp(t.rating, 0.0f, 1.0f));
            // GD09-073: crowd_meter.dta deploy / stop_deploy (the band's
            // band_energy_deploy.trig as the first member deploys,
            // band_energy_stop.trig as the last stops; the icon's
            // deploy.trig / stop_deploy.trig) and set_player_icon_state
            // failed / normal (state_failed.trig / state_normal.trig) [C data].
            scene::Directory* icon = nullptr;
            for (const auto& [o2, d2] : cm->subdirs)
                if (o2 == t.part && d2) icon = d2.get();
            if (t.deploying != w.deploying) {
                crowdDeployed_ = std::max(0, crowdDeployed_ + (t.deploying ? 1 : -1));
                if (t.deploying && crowdDeployed_ == 1) trigger(cm, "band_energy_deploy.trig", nowMs);
                if (!t.deploying && crowdDeployed_ == 0) trigger(cm, "band_energy_stop.trig", nowMs);
                if (icon) trigger(icon, t.deploying ? "deploy.trig" : "stop_deploy.trig", nowMs);
                w.deploying = t.deploying;
                ++fxCrowdTriggers_;
            }
            // The icon's three states (card C16): failed, failing (red: the
            // rating in the meter's bottom third, below scoring.dta's bad
            // 0.33, as the track's warning) and normal [C data: crowd_meter_
            // icon.milo state_failed / state_failing / state_normal.trig; I:
            // the failing rule, from the original: the needle turns red in
            // the same frames as the track (spec gd09_gameplay_look)].
            const int iconState = t.failed ? 2 : t.rating < 0.33f ? 1 : 0;
            if (icon && iconState != w.iconState) {
                trigger(icon, iconState == 2 ? "state_failed.trig" : iconState == 1 ? "state_failing.trig" : "state_normal.trig", nowMs);
                w.iconState = iconState;
                w.iconFailed = t.failed;
                ++fxCrowdTriggers_;
            }
        }
    }
    // Card C45: the vocalist's icon (vocals.tnm, as the gem players') and
    // the icons at one height spread in a row. The original's crowd meter
    // with three gem players at the top shows guitar, bass, drums side by
    // side at x 98, 133, 168 (b4, song 30), the vocalist's mic alone at the
    // tube; ours drew them on top of each other [I: the rule - icons
    // within an icon's height (0.1 of the meter) share a row, in the
    // meter's field order guitar, bass, drum, vocals; measured: the step].
    if (scene::Directory* cm = subdir("crowd_meter")) {
        struct Ic {
            const scene::Object* target;
            float rating;
        };
        std::vector<Ic> icons;
        auto add = [&](const std::string& part, float rating, bool failed) {
            const scene::Object* tn = cm->get(part + ".tnm");
            const auto* ta = tn ? tn->as<scene::TransAnim>() : nullptr;
            const scene::Object* tgt = ta ? cm->get(ta->trans) : nullptr;
            if (!tgt) return;
            if (part == "vocals") {
                setFrame(tn, std::clamp(rating, 0.0f, 1.0f));
                scene::Directory* icon = nullptr;
                for (const auto& [o2, d2] : cm->subdirs)
                    if (o2 == part && d2) icon = d2.get();
                // send_icon for the vocalist too (its icon.lbl kept the
                // guitar's letter: a guitar head rode the meter).
                if (icon)
                    if (const scene::Object* lbl = icon->get("icon.lbl")) texts_[lbl] = "V";
                const int st = failed ? 2 : rating < 0.33f ? 1 : 0;
                if (icon && st != vocalIconState_)
                    trigger(icon, st == 2 ? "state_failed.trig" : st == 1 ? "state_failing.trig" : "state_normal.trig", nowMs), vocalIconState_ = st;
            }
            icons.push_back({tgt, std::clamp(rating, 0.0f, 1.0f)});
        };
        for (const char* part : {"guitar", "bass", "drum", "vocals"}) {
            if (std::string(part) == "vocals") {
                if (s.vocals) add(part, s.vocalRating, s.vocalFailed);
                continue;
            }
            for (const Track& t : s.tracks)
                if (t.part == part) add(part, t.rating, t.failed);
        }
        static const bool legacy = SDL_getenv("GD09_ICONROW_LEGACY") != nullptr;
        static const float step = SDL_getenv("GD09_ICONSTEP") ? float(std::atof(SDL_getenv("GD09_ICONSTEP"))) : kIconStep;
        for (size_t i = 0; i < icons.size() && !legacy; ++i) {
            int slot = 0;
            for (size_t j = 0; j < i; ++j)
                if (std::fabs(icons[j].rating - icons[i].rating) < 0.1f) ++slot;
            scene::Xfm x = pose_.local(icons[i].target);
            const float base = iconBaseX_.try_emplace(icons[i].target, x.pos[0]).first->second;
            x.pos[0] = base + step * float(slot);
            pose_.setLocal(icons[i].target, x);
        }
    }
    // TrackPanel poll (0x82803750) [C]: the scoreboard's set_score.
    const std::string score = fmtScore(s.bandScore);
    if (score != scoreShown_) {
        setText("scoreboard", "score.txt", score), scoreShown_ = score;
        // C4: The Beatles' scoreboard has a BandLabel, score.lbl, in place of
        // RB2's score.txt [C data: scoreboard.milo]; the reference shows the
        // band's score over the stars ("0", 20_song_hellogoodbye_3; "3, 821",
        // 21_autoplay_hellogoodbye_2). GD09_SCORELBL_LEGACY=1: score.txt only.
        if (!SDL_getenv("GD09_SCORELBL_LEGACY")) setText("scoreboard", "score.lbl", score);
    }
    // scoreboard.dta set_num_stars, as the script runs it each update
    // (card C16): star 0 shows at 0; a star reached sweeps full, full.trig,
    // the next star shows and stars_offset.tnm moves the row to keep it
    // centred (dest current_star * 10); otherwise the current star sweeps
    // to the fraction (up to 0.95); at max_stars gold_stars.trig [C data].
    if (scene::Directory* sb = subdir("scoreboard")) {
        const std::vector<const scene::Object*> st = starList();
        // max_stars 6 (gold at six): the original shows the fifth star's
        // sweep at four stars and five white stars at five (card C20,
        // xref/play drums_120029, guitar_end_156151); scoreboard.dta's
        // default 5 hid the fifth at four and turned five gold [I: where
        // RB sets it is not read]. GD09_MAXSTARS_LEGACY=1: 5.
        static const int maxStars = SDL_getenv("GD09_MAXSTARS_LEGACY") ? 5 : 6;
        auto sweep = [&](int k, float f) {
            if (k >= 0 && size_t(k) < st.size())
                if (scene::Directory* d = starDir(st[size_t(k)])) setFrame(d->get("sweep.mnm"), f);
        };
        if (s.stars == 0 && !st.empty()) pose_.setShowing(st[0], true);
        if (s.stars >= float(maxStars)) {
            if (!gold_) {
                trigger(sb, "gold_stars.trig", nowMs);
                gold_ = true;
            }
        } else if (s.stars >= float(currentStar_ + 1)) {
            sweep(currentStar_, 1);
            if (size_t(currentStar_) < st.size())
                if (scene::Directory* d = starDir(st[size_t(currentStar_)])) trigger(d, "full.trig", nowMs);
            ++currentStar_;
            if (currentStar_ < maxStars - 1) {
                if (size_t(currentStar_) < st.size()) pose_.setShowing(st[size_t(currentStar_)], true);
                if (const scene::Object* off = sb->get("stars_offset.tnm")) {
                    const auto* ta = off->as<scene::TransAnim>();
                    auto it = animFrame_.find(off);
                    animate(off, it != animFrame_.end() ? it->second : 0.0f, float(currentStar_ * 10), 0, 1, nowMs, ta ? int(ta->anim.rate) : 0);
                }
                sweep(currentStar_, sweepPct_ - 1);
            }
        } else if (currentStar_ < maxStars - 1) {
            sweepPct_ = s.stars - float(currentStar_);
            // C12 (r7 6.2): the frame is min(sweep_pct, 0.95) (scoreboard.dta)
            // [C]. GD09_SWEEPMIN_LEGACY=1: only while at most 0.95.
            static const bool minLegacy = SDL_getenv("GD09_SWEEPMIN_LEGACY") != nullptr;
            if (minLegacy) {
                if (sweepPct_ <= 0.95f && currentStar_ < maxStars) sweep(currentStar_, sweepPct_);
            } else if (currentStar_ < maxStars) {
                sweep(currentStar_, std::min(sweepPct_, 0.95f));
            }
        }
    }
    // crowd_meter.dta set_crowd: crowd_meter.mnm at the value;
    // update_excitement: crowd_meter.mat's colour from level_colors [C data].
    if (scene::Directory* cm = subdir("crowd_meter")) {
        setFrame(cm->get("crowd_meter.mnm"), s.crowd);
        // The colour's level by the crowd's own thresholds (card C16):
        // scoring.dta crowd great 0.95 / okay 0.66 / bad 0.33 / warning 0.15
        // pick level_colors 4 green / 3 green / 2 yellow / 1 orange / 0 red
        // [C data: the levels and the five colours; I: the mapping, from the
        // original's meter: green above the upper tick (0.66), yellow between
        // the ticks, orange below the lower (0.33), red near the bottom
        // (spec gd09_gameplay_look)]. The fifths (s.excitement) turned it
        // green at 0.6 and orange at 0.39.
        const int level = s.crowd >= 0.95f ? 4 : s.crowd >= 0.66f ? 3 : s.crowd >= 0.33f ? 2 : s.crowd >= 0.15f ? 1 : 0;
        if (level != excitementSeen_) {
            excitementSeen_ = level;
            const scene::DataNode* lc = headerProp(cm->self.get(), "level_colors");
            if (!lc) lc = headerProp(panelObj("crowd_meter"), "level_colors");
            const scene::Mat* m = cm->get("crowd_meter.mat") ? cm->get("crowd_meter.mat")->as<scene::Mat>() : nullptr;
            // RB2: the colours are the BandCrowdMeterDir record's own (card
            // C16; the meter drew its 0.4 grey: a white fill).
            const auto* cmd = cm->self ? cm->self->as<scene::DirObj>() : nullptr;
            if (cmd && m && size_t(level) < cmd->hud.levelColors.size()) {
                const auto& c = cmd->hud.levelColors[size_t(level)];
                gfx::ScenePose::MatState& ms = pose_.matState(m);
                ms.hasColor = true;
                ms.rgb[0] = c[0], ms.rgb[1] = c[1], ms.rgb[2] = c[2];
            } else if (lc && m && size_t(level) < lc->children.size()) {
                const uint32_t c = lc->children[size_t(level)].raw;  // packed r | g << 8 | b << 16 [I]
                gfx::ScenePose::MatState& ms = pose_.matState(m);
                ms.hasColor = true;
                ms.rgb[0] = float(c & 0xff) / 255.0f, ms.rgb[1] = float((c >> 8) & 0xff) / 255.0f, ms.rgb[2] = float((c >> 16) & 0xff) / 255.0f;
            }
        }
    }
    // track_paneldir.dta set_multiplier: star_meter_multiplier shows over 1
    // with more than one participant; new_multiplier.trig [C data].
    if (s.bandMultiplier != bandMultShown_) {
        const bool visible = s.bandMultiplier > 1 && s.participants > 1;
        if (const scene::Object* o = panelObj("star_meter_multiplier")) pose_.setShowing(o, visible);
        setText("star_meter_multiplier", "multiplier.txt", std::to_string(s.bandMultiplier));
        if (s.bandMultiplier > 1) trigger(&panel_->root(), "star_multiplier_number.trig", nowMs), trigger(subdir("star_meter_multiplier"), "new_multiplier.trig", nowMs);
        bandMultShown_ = s.bandMultiplier;
    }
    // game_won / game_lost / coda (bre_start.trig) [C data].
    // Audit 3 B1 / C: the crowd meter leaves with the track at [end] (the
    // score box, stars and multiplier stay to the results); at the fail the
    // HUD (crowd meter, score and star bar) goes on the fail's camera cut.
    // GD09_ENDHUD_LEGACY=1: kept.
    if (static const bool endHudLegacy = SDL_getenv("GD09_ENDHUD_LEGACY") != nullptr; !endHudLegacy && (s.won || s.lost)) {
        auto hide = [&](const char* n) {
            if (std::find(hiddenElems_.begin(), hiddenElems_.end(), n) == hiddenElems_.end()) hiddenElems_.push_back(n), endHidden_.push_back(n);
        };
        hide("crowd_meter");
        if (s.lost) hide("scoreboard"), hide("applause_meter");
    }
    if (s.won && !wonSeen_) trigger(&panel_->root(), "game_won.trig", nowMs), wonSeen_ = true;
    if (s.lost && !lostSeen_) trigger(&panel_->root(), "game_lost.trig", nowMs), lostSeen_ = true;
    if (s.coda && !codaSeen_) {
        // Card C49: the coda's banner at the element's own place (a Unison
        // bonus before it moved the directory).
        if (const scene::Object* el = panelObj("ending_bonus")) pose_.resetLocal(el);
        trigger(&panel_->root(), "bre_start.trig", nowMs), codaSeen_ = true;
        // Audit 3 A3: the box at the solo box's place (inner x 555..725,
        // y 177..245, as the Unison bonus's) with its own start.trig (the
        // title zooms in and settles; the counter under it). bre_start.trig
        // alone left it at the camera (nothing drawn). GD09_BRE_LEGACY=1: as before.
        if (!SDL_getenv("GD09_BRE_LEGACY"))
            if (scene::Directory* eb = subdir("ending_bonus")) {
                if (const scene::Object* el = panelObj("ending_bonus")) {
                    scene::Xfm x = pose_.local(el);
                    x.pos = {kUnisonPos[0], kUnisonPos[1], kUnisonPos[2]};
                    pose_.setLocal(el, x);
                }
                for (const char* part : {"guitar", "bass", "drum", "vocals"})
                    if (const scene::Object* l = eb->get(std::string(part) + ".lbl")) pose_.setShowing(l, false);
                if (const scene::Object* l = eb->get("ending-bonus.lbl")) texts_[l] = locale_.text("ENDING-BONUS");
                trigger(eb, "start.trig", nowMs);
            }
    }
    if (s.coda) setText("ending_bonus", "score.txt", fmtScore(s.codaScore));
    // Audit 3 A5: the coda's result. Success: the box's success.trig (the
    // winged emblem BRE_success.grp / bre_sucess with the bonus on it, the
    // starburst) and the track panel's bre_success.trig; blown: the box's
    // failure.trig (the counter at 0). Both stay to the song-end cut.
    if (s.coda && s.codaResult != 0 && codaResultSeen_ == 0 && !SDL_getenv("GD09_BRE_LEGACY")) {
        codaResultSeen_ = s.codaResult;
        if (scene::Directory* eb = subdir("ending_bonus")) trigger(eb, s.codaResult > 0 ? "success.trig" : "failure.trig", nowMs);
        if (s.codaResult > 0) trigger(&panel_->root(), "bre_success.trig", nowMs);
    }
    // Card C48: the Unison bonus. EndingBonusDir's unison_start.trig at the
    // unison phrase's start (intro.tnm; ending_bonus.grp, unison-phrase.lbl
    // "UNISON BONUS" and the icons shown, the coda's texts hidden), then
    // unison_succeed.trig when every gem player completed it (the icons'
    // <part>.anim grey -> white, sun_scale / sucess_outro.tnm, ending_bonus.grp
    // hidden after its delay) or unison_end.trig (outro.tnm) when one broke
    // it [C data: the triggers; captures b4: the banner from song 32.5, the
    // icons white at 34.8, out by 35.5; I: the senders]. Each gem player's
    // icon (icons.grp's <part>.lbl, the icon font's letter) shows, the
    // others hide. GD09_UNISON_LEGACY=1: none.
    if (static const bool legacy = SDL_getenv("GD09_UNISON_LEGACY") != nullptr; !legacy && !s.coda)
        if (scene::Directory* eb = subdir("ending_bonus")) {
            // Card C49: the original's banner comes in one beat after the
            // unison phrase's first gem and succeeds one beat after the last
            // player's capture (b4: intro.tnm from song ~32.65 against the
            // first gem at 32.26, the icons white at ~34.1 against the
            // capture at 33.70; WGTB's beat 0.397 s) [I: the measured delay
            // read as a beat]. GD09_UNISON_NODELAY=1: at once, as C48.
            static const bool noDelay = SDL_getenv("GD09_UNISON_NODELAY") != nullptr;
            auto beatMs = [&](float at) {
                if (noDelay || !tempo_) return 0.0f;
                return float(tempo_->tickToMs(tempo_->msToTick(at) + tempo_->division()) - double(at));
            };
            if (s.unisonId >= 0 && s.unisonId != unisonSeen_ && s.unisonId != unisonPendingId_)
                unisonPendingId_ = s.unisonId, unisonDueMs_ = nowMs + beatMs(nowMs);
            if (s.unisonId >= 0 && s.unisonId != unisonSeen_ && nowMs >= unisonDueMs_) {
                unisonSeen_ = s.unisonId, unisonResultSeen_ = 0, unisonResultDueMs_ = -1e30f;
                // Not reset.trig: its delayed hides (ending_bonus.grp) would
                // land after unison_start's shows.
                for (const char* part : {"guitar", "bass", "drum", "vocals"}) {
                    const bool in = std::find(s.unisonParts.begin(), s.unisonParts.end(), part) != s.unisonParts.end();
                    if (const scene::Object* l = eb->get(std::string(part) + ".lbl")) {
                        pose_.setShowing(l, in);
                        texts_[l] = std::string(part) == "bass" ? "B" : std::string(part) == "drum" ? "D" : std::string(part) == "vocals" ? "V" : "G";
                    }
                    setFrame(eb->get(std::string(part) + ".anim"), 0);
                }
                if (const scene::Object* l = eb->get("unison-phrase.lbl")) texts_[l] = locale_.text("UNISON BONUS");
                // The banner's place: the element stands at the camera (its
                // configured place, the origin) until the coda's
                // ending_bonus.tnm moves it; the unison's is in front of the
                // camera above the tracks [I: RB's EndingBonusDir places it in
                // code; measured: the original's box centred at (642, 234),
                // 180 px wide]. GD09_UNISON_POS=x,y,z: development aid.
                if (const scene::Object* el = panelObj("ending_bonus")) {
                    float pos[3] = {kUnisonPos[0], kUnisonPos[1], kUnisonPos[2]};
                    if (const char* e = SDL_getenv("GD09_UNISON_POS")) std::sscanf(e, "%f,%f,%f", &pos[0], &pos[1], &pos[2]);
                    scene::Xfm x = pose_.local(el);
                    x.pos = {pos[0], pos[1], pos[2]};
                    pose_.setLocal(el, x);
                }
                trigger(eb, "unison_start.trig", nowMs);
                // The icons side by side in the players' order (centred) [I:
                // the step, the original's 49 px at x 593 / 642 / 691].
                std::vector<const scene::Object*> shown;
                for (const std::string& part : s.unisonParts)
                    if (const scene::Object* l = eb->get(part + ".lbl")) shown.push_back(l);
                if (!shown.empty()) {
                    if (unisonIconX_.empty())
                        for (const char* part : {"guitar", "bass", "drum", "vocals"})
                            if (const scene::Object* l = eb->get(std::string(part) + ".lbl")) unisonIconX_[l] = pose_.local(l).pos;
                    float cx = 0;
                    for (auto& [o, p] : unisonIconX_) cx += p[0];
                    cx /= float(unisonIconX_.size());
                    cx += kUnisonIconDx;
                    const float y = unisonIconX_.begin()->second[1], z = unisonIconX_.begin()->second[2];
                    for (size_t k = 0; k < shown.size(); ++k) {
                        scene::Xfm x = pose_.local(shown[k]);
                        x.pos = {cx + (float(k) - 0.5f * float(shown.size() - 1)) * kUnisonIconStep, y, z};
                        pose_.setLocal(shown[k], x);
                    }
                }
            }
            if (s.unisonId >= 0 && s.unisonId == unisonSeen_ && s.unisonResult != 0 && unisonResultSeen_ == 0 && unisonResultDueMs_ < -1e29f)
                unisonResultDueMs_ = nowMs + beatMs(nowMs);
            if (s.unisonId >= 0 && s.unisonId == unisonSeen_ && s.unisonResult != 0 && unisonResultSeen_ == 0 && nowMs >= unisonResultDueMs_) {
                unisonResultSeen_ = s.unisonResult;
                trigger(eb, s.unisonResult > 0 ? "unison_succeed.trig" : "unison_end.trig", nowMs);
            }
        }
}

// ---- Drawing ------------------------------------------------------------

void RbHudView::setCamera() {
    const scene::Cam* cam = cam_->as<scene::Cam>();
    // track_paneldir.dta reset: Cam.cam at the origin in widescreen [C data].
    scene::Xfm x = pose_.world(cam_);
    x.pos = {0, 0, 0};
    camera_.world = gfx::toMat4(x);
    camera_.yFov = cam->yFov, camera_.nearPlane = cam->nearPlane, camera_.farPlane = cam->farPlane;
    // A3-012: tutorials_tv_camera.anim (render/tutorial_tv.h): y_fov 34.52 ->
    // 60 degrees and screen_rect.y 0 -> -0.095 (the picture 9.5 % of the
    // screen higher: NDC + 0.19) as the track goes into the TV.
    if (const float t = tutorial_tv::hudT(); t > 0) {
        camera_.yFov = tutorial_tv::fov(cam->yFov, 34.52f, 60.0f, t);
        camera_.jitterY = 0.19f * t;
    } else {
        camera_.jitterY = 0;
    }
    camera_.aspect = float(viewW_) / float(viewH_);
    pose_.setCamera(x);
}

void RbHudView::setEnv(gfx::MaterialRenderer& mr, gfx::SceneCache& cache, const scene::Environ* env) {
    if (env == currentEnv_ && frameSet_) return;
    currentEnv_ = env;
    frameSet_ = true;
    // Without an environ of its own an element draws in the UI's (the
    // TrackPanel is a UI panel: config/default.dta (ui (env (ambient 1 1 1))))
    // [C data; I: which environ RB's panel draw leaves current].
    gfx::LightEnv le = gfx::UiView::defaultEnvironment();
    if (env) le = cache.lightEnv(*env, &pose_);
    mr.setFrame(camera_, le, viewW_, viewH_);
}

void RbHudView::drawObject(gfx::MaterialRenderer& mr, gfx::SceneCache& cache, const scene::Object* o, const scene::Environ* env, int depth) {
    if (!o || depth > 20 || !pose_.showing(o)) return;
    if (auto* m = o->as<scene::Mesh>()) {
        if (suppress_) return;
        setEnv(mr, cache, env);
        gfx::drawMesh(mr, cache, *m, gfx::toMat4(pose_.world(m)), &pose_);
    } else if (auto* g = o->as<scene::Group>()) {
        if (!g->environment.empty() && g->dir)
            if (auto* e = g->dir->resolve<scene::Environ>(g->environment)) env = e;
        for (const std::string& n : g->objects)
            if (const scene::Object* c = g->dir ? g->dir->resolve(n) : nullptr; c && c != g) drawObject(mr, cache, c, env, depth + 1);
    } else if (auto* t = o->as<scene::Text>()) {
        const scene::Font* font = t->dir && !t->font.empty() ? t->dir->resolve<scene::Font>(t->font) : nullptr;
        std::string str = t->text;
        if (auto it = texts_.find(t); it != texts_.end()) str = it->second;
        if (!font || str.empty() || suppress_) return;
        setEnv(mr, cache, env);
        gfx::FontMetrics fm(*font);
        gfx::TextStyle st;
        st.size = t->size, st.leading = t->leading, st.wrapWidth = t->wrapWidth, st.italics = t->italics;
        st.align = t->align, st.capsMode = t->capsMode, st.markup = t->markup, st.color = t->color;
        const gfx::TextLayout layout = gfx::layoutText(&fm, str, st);
        if (!textDrawer_) textDrawer_ = std::make_unique<gfx::TextDrawer>(cache);
        textDrawer_->draw(mr, t, *font, layout, gfx::toMat4(pose_.world(t)));
        keepQuads(t, layout, pose_.world(t));
    } else if (auto* ps = o->as<scene::ParticleSys>()) {
        if (static const bool lg = SDL_getenv("GD09_HUDPARTLOG") != nullptr; lg)
            SDL_Log("HUDPART draw %s %p dir %s found %d of %d suppress %d world %.1f %.1f %.1f", ps->name.c_str(), (const void*)ps, ps->dir ? ps->dir->name.c_str() : "-", int(hudSys_.count(ps)), int(hudSys_.size()), int(suppress_), double(pose_.world(ps).pos[0]), double(pose_.world(ps).pos[1]), double(pose_.world(ps).pos[2]));
        if (auto it = hudSys_.find(ps); !suppress_ && it != hudSys_.end() && it->second->count() > 0) {
            if (!hudParticles_) hudParticles_ = std::make_unique<gfx::ParticleRenderer>(cache.device());
            setEnv(mr, cache, env);
            hudParticles_->draw(mr, cache, *it->second, camera_, gfx::Mat4::identity(), &pose_);
        }
    } else if (o->as<scene::BandLabel>()) {
        if (!suppress_) drawLabel(mr, cache, *o, env);
    } else if (auto* d = o->as<scene::DirObj>()) {
        // An inline element (a RndDir proxy): its directory under the object.
        if (!o->dir) return;
        // The probe: a nested directory alone, or the element without them.
        const bool nested = !onlyElem_.empty() && depth >= 1;
        if (nested && onlySub_ != o->name) return;
        const bool was = suppress_;
        if (nested) suppress_ = false;
        for (const auto& [owner, sd] : o->dir->subdirs)
            if (owner == o->name && sd) drawDir(mr, cache, *sd, env, depth + 1);
        suppress_ = was;
        (void)d;
    }
}

// A BandLabel (BandLabel 0x8214B0A0 [C], as UiView draws them): its
// type's template Text (ui_objects.dta resource_file / texts), its own
// text fields, the label's colour on the font material; the string is a
// set_text, the localized token, or its own text.
bool RbHudView::layoutLabel(const scene::Object& o, const std::string& str0, LabelLayout& out) {
    const auto* lp = o.as<scene::BandLabel>();
    if (!lp) return false;
    const auto& l = *lp;
    const std::string& str = str0;
    if (str.empty() || !data_ || !lib_ || !styles_.loaded()) return false;
    const scene::UiStyle style = styles_.style(l.cls, l.header.type);
    const std::string file = style.resourceFile.empty() ? style.classResourceFile : style.resourceFile;
    scene::Milo* res = nullptr;
    if (auto it = resources_.find(file); it != resources_.end()) res = it->second;
    else {
        try {
            const std::string path = scene::UiStyles::resourcePath(*data_, file);
            if (data_->exists(path)) res = &lib_->load(path);
            // C30 (GAP-022): the resource's subdirectories (its ObjectDir
            // subdirs: the fonts' textures), as UiView links them; without
            // them player_intro's and mtv_overlay's labels drew white boxes.
            std::function<void(scene::Milo&, int)> link = [&](scene::Milo& m, int depth) {
                const auto* own = m.root().self ? m.root().self->as<scene::DirObj>() : nullptr;
                if (!own || depth > 4) return;
                for (const std::string& sub : own->objectDir.subdirs) {
                    const std::string p = scene::findMiloRelative(*data_, m.path(), sub);
                    if (!data_->exists(p)) continue;
                    scene::Milo& sm = lib_->load(p);
                    auto& linked = m.root().linked;
                    if (std::find(linked.begin(), linked.end(), &sm.root()) == linked.end()) linked.push_back(&sm.root()), link(sm, depth + 1);
                }
            };
            if (res) link(*res, 0);
        } catch (const std::exception& e) {
            SDL_Log("RB HUD: %s: %s", file.c_str(), e.what());
        }
        resources_[file] = res;
    }
    const scene::Text* tmpl = res && !style.textTemplate.empty() ? res->find<scene::Text>(style.textTemplate) : nullptr;
    // C4: The Beatles' label types are fonts (ui_fonts.dta: a resource_file
    // only, a UILabelDir milo holding "<type>.txt"), as UiView::layoutLabel
    // reads them [C data]: that Text, else the milo's first. Without it no
    // HUD label of the Beatles drew (the score, the crowd meter's icons).
    // GD09_HUDLABEL16_LEGACY=1: the RB2 template only.
    static const bool label16Legacy = SDL_getenv("GD09_HUDLABEL16_LEGACY") != nullptr;
    if (!tmpl && res && style.textTemplate.empty() && !label16Legacy) {
        tmpl = res->find<scene::Text>(l.header.type + ".txt");
        if (!tmpl)
            for (const auto& ro : res->root().objects)
                if (const auto* t = ro->as<scene::Text>(); t && t->decoded) {
                    tmpl = t;
                    break;
                }
    }
    const scene::Font* font = tmpl && tmpl->dir ? tmpl->dir->resolve<scene::Font>(tmpl->font) : nullptr;
    if (!font) return false;
    gfx::FontMetrics fm(*font);
    gfx::TextStyle st;
    st.italics = tmpl->italics, st.markup = tmpl->markup || l.markup;
    st.size = l.band.textSize, st.leading = l.band.leading, st.wrapWidth = l.band.wrapWidth;
    st.align = l.band.alignment, st.capsMode = l.band.allCaps ? 2 : 0;
    st.overrideKerning = true, st.kerning = l.band.kerning;
    // C14: BandLabel's fit 2 (see gfx::fitScale) steps the
    // text size down 0.2 at a time until the text, laid out at that size in
    // the box's width, fits the box: a text too wide for one line wraps at
    // the width of the smaller size. The solo box's solo_rating.lbl (box 12 x
    // 4.5, size 3) then reads "PERFECT / SOLO!" on two lines, as the
    // reference does (rec I Feel Fine, song 82.5 s); before, one line was
    // shrunk to the width [I: the wrap inside the loop; the reference].
    // GD09_HUDWRAP_LEGACY=1: the label's own wrap width only.
    static const bool hudWrapLegacy = SDL_getenv("GD09_HUDWRAP_LEGACY") != nullptr;
    const auto& b = l.band;
    if (!hudWrapLegacy && b.fitText == 2 && b.width > 0 && b.height > 0 && b.textSize > 0 && st.wrapWidth <= 0 && str.find('\n') == std::string::npos) {
        for (float size = b.textSize; size > 0.2f; size -= 0.2f) {
            const float k = size / b.textSize;
            gfx::TextStyle t = st;
            t.wrapWidth = b.width / k;
            const gfx::TextLayout lay = gfx::layoutText(&fm, str, t);
            if (gfx::fitScale(lay, t, 2, b.width, b.height)[0] >= k - 1e-4f) {
                if (lay.lines.size() > 1) st.wrapWidth = t.wrapWidth;
                break;
            }
        }
    }
    if (static const bool lg = SDL_getenv("GD09_HUDLABELLOG") != nullptr; lg)
        SDL_Log("HUDLABEL layout %s '%s': fit %d box %.1f x %.1f size %.1f leading %.2f wrap %.1f", o.name.c_str(), str.c_str(), int(b.fitText), double(b.width), double(b.height),
                double(b.textSize), double(b.leading), double(st.wrapWidth));
    out.layout = std::make_shared<gfx::TextLayout>(gfx::layoutText(&fm, str, st));
    const std::array<float, 2> fit = gfx::fitScale(*out.layout, st, l.band.fitText, l.band.width, l.band.height);
    out.fit = scene::Xfm{};
    out.fit.rot = {fit[0], 0, 0, 0, 1, 0, 0, 0, fit[1]};
    out.font = font;
    out.rgb = {l.color[0], l.color[1], l.color[2]};
    // C4: a rev-16 label's colour is its UIColor, by name in its directory
    // (scoreboard.milo's score.lbl: text_white.color) [C data].
    if (!label16Legacy && l.labelRev >= 16 && !l.colorName.empty() && o.dir)
        if (const scene::UIColor* uc = o.dir->resolve<scene::UIColor>(l.colorName); uc && uc->decoded) out.rgb = {uc->color[0], uc->color[1], uc->color[2]};
    if (auto it = labelColors_.find(&o); it != labelColors_.end()) out.rgb = it->second;
    return true;
}

// A BandLabel (BandLabel 0x8214B0A0 [C], as UiView draws them): its
// type's template Text (ui_objects.dta resource_file / texts), its own
// text fields, the label's colour on the font material; the string is a
// set_text, the localized token, or its own text.
void RbHudView::drawLabel(gfx::MaterialRenderer& mr, gfx::SceneCache& cache, const scene::Object& o, const scene::Environ* env) {
    const auto& l = *o.as<scene::BandLabel>();
    std::string str = l.localize ? (l.textToken.empty() ? std::string() : locale_.text(l.textToken)) : l.text;
    if (auto it = texts_.find(&o); it != texts_.end()) str = it->second;
    LabelLayout ll;
    if (!layoutLabel(o, str, ll)) return;
    const gfx::TextLayout& layout = *ll.layout;
    const scene::Font* font = ll.font;
    const scene::Xfm world = scene::compose(ll.fit, pose_.world(&o));
    if (static const bool lg = SDL_getenv("GD09_HUDLABELLOG") != nullptr; lg)
        SDL_Log("HUDLABEL %s/%s '%s' pos %.2f %.2f %.2f row0 %.2f %.2f %.2f", o.dir ? o.dir->name.c_str() : "-", o.name.c_str(), str.c_str(), double(world.pos[0]),
                double(world.pos[1]), double(world.pos[2]), double(world.rot[0]), double(world.rot[1]), double(world.rot[2]));
    setEnv(mr, cache, env);
    if (!textDrawer_) textDrawer_ = std::make_unique<gfx::TextDrawer>(cache);
    float rgb[3] = {ll.rgb[0], ll.rgb[1], ll.rgb[2]};
    if (auto it = envFade_.find(env); env && it != envFade_.end()) {
        if (it->second <= 0.0f) return;
        const float tint[4] = {1, 1, 1, it->second};
        textDrawer_->draw(mr, &o, *font, layout, gfx::toMat4(world), rgb, tint);
    } else {
        textDrawer_->draw(mr, &o, *font, layout, gfx::toMat4(world), rgb);
    }
    keepQuads(&o, layout, world);
    (void)l;
}

void RbHudView::keepQuads(const scene::Object* o, const gfx::TextLayout& layout, const scene::Xfm& world) {
    auto& q = textQuads_[o];
    q.clear();
    const gfx::Mat4 w = gfx::toMat4(world);
    for (const auto& v : layout.verts) {
        const gfx::Vec3 p = w.transformPoint({v.pos[0], v.pos[1], v.pos[2]});
        q.push_back({p.x, p.y, p.z});
    }
}

// A directory draws draw.grp when it has one, else its drawables that no
// group of its own holds, in table order [I: RndDir's draw list is not read].
void RbHudView::drawDir(gfx::MaterialRenderer& mr, gfx::SceneCache& cache, const scene::Directory& dir, const scene::Environ* env, int depth) {
    if (auto* self = dir.self ? dir.self->as<scene::DirObj>() : nullptr; self && self->hasRnd && !self->rnd.environment.empty())
        if (auto* e = dir.get(self->rnd.environment) ? dir.get(self->rnd.environment)->as<scene::Environ>() : nullptr) env = e;
    // RB's RndDir draw list: by draw order (render/draw_order.h, GD09-070):
    // the streak meter's dial (streak_meter.grp, order 2) over its
    // multiplier tag and text (multi_meter_anim.grp, order 1). In the
    // file's order (GD09_HWY_LEGACY=1) the multiplier drew on top.
    std::vector<const scene::Object*> list;
    if (gfx::highwayLegacy()) {
        std::set<std::string> grouped;
        for (const auto& o : dir.objects)
            if (auto* g = o->as<scene::Group>()) grouped.insert(g->objects.begin(), g->objects.end());
        for (const auto& o : dir.objects)
            if (!grouped.count(o->name) && (o->as<scene::Mesh>() || o->as<scene::Group>() || o->as<scene::DirObj>() || o->as<scene::Text>() || o->as<scene::BandLabel>()))
                list.push_back(o.get());
    } else {
        list = gfx::dirDrawList(dir);
    }
    std::vector<const scene::Object*> drawn;
    for (const scene::Object* o : list) {
        if (pose_.showing(o)) drawn.push_back(o);
        drawObject(mr, cache, o, env, depth);
    }
    if (countOrder_) orderInversions_ += gfx::drawOrderInversions(drawn), ++orderDirs_;
}

void RbHudView::drawElem(gfx::MaterialRenderer& mr, gfx::SceneCache& cache, const scene::Object* o) {
    if (!o) return;
    if (std::find(hiddenElems_.begin(), hiddenElems_.end(), o->name) != hiddenElems_.end()) return;
    // C15: the song's title card is not drawn behind the pause menu (the
    // original's pause early in the song, xref 19_pause_menu: no title at
    // the top left, ours "Hello Goodbye", audit a2 D20) [I: the original's
    // captures; whether its card fades on in the pause is not known].
    // GD09_PAUSETITLE_LEGACY=1: drawn.
    static const bool pauseTitleLegacy = SDL_getenv("GD09_PAUSETITLE_LEGACY") != nullptr;
    if (pausedNow_ && !pauseTitleLegacy && o->name == "mtv_overlay") return;
    if (!onlyElem_.empty() && o->as<scene::DirObj>() && o->name != onlyElem_) return;
    if (auto* g = o->as<scene::Group>()) {
        if (!pose_.showing(g)) return;
        for (const std::string& n : g->objects)
            if (const scene::Object* c = g->dir ? g->dir->resolve(n) : nullptr; c && c != g) drawElem(mr, cache, c);
        return;
    }
    if (!onlyElem_.empty() && o->name != onlyElem_) return;
    // Card C48: an element whose class the scene does not decode as a
    // directory (EndingBonusDir: the coda's and the Unison bonus's banner)
    // still has its inline directory: drawn as a RndDir's.
    if (!o->as<scene::DirObj>() && o->dir && pose_.showing(o) && !SDL_getenv("GD09_UNISON_LEGACY")) {
        // Card C49: the element's place (the Unison bonus's, set in drive)
        // as the camera moved the other way: BRE.grp hangs from the
        // directory itself (its parent is "ending_bonus", the directory's
        // name; the element has no transform of its own), so the element's
        // local place never reached it and the banner stood at the camera,
        // every vertex behind it (nothing drawn). GD09_UNIDIR_LEGACY=1: not moved.
        static const bool dirLegacy = SDL_getenv("GD09_UNIDIR_LEGACY") != nullptr;
        const scene::Xfm at = pose_.local(o);
        const bool moved = !dirLegacy && !gfx::transOf(o) && (at.pos[0] != 0 || at.pos[1] != 0 || at.pos[2] != 0);
        const gfx::Mat4 keepCam = camera_.world;
        if (moved) {
            scene::Xfm cx = pose_.world(cam_);
            cx.pos = {-at.pos[0], -at.pos[1], -at.pos[2]};
            camera_.world = gfx::toMat4(cx);
            pose_.setCamera(cx);
            frameSet_ = false;
        }
        for (const auto& [owner, sd] : o->dir->subdirs)
            if (owner == o->name && sd) {
                pose_.setDirBase(sd.get(), moved ? nullptr : o);  // moved: the camera carries the place
                drawDir(mr, cache, *sd, nullptr, 1);
            }
        if (moved) {
            camera_.world = keepCam;
            scene::Xfm cx = pose_.world(cam_);
            cx.pos = {0, 0, 0};
            pose_.setCamera(cx);
            frameSet_ = false;
        }
        return;
    }
    drawObject(mr, cache, o, nullptr, 0);
}

void RbHudView::begin(gfx::Renderer& r, gfx::SceneCache& cache) {
    cache_ = &cache;
    int vx, vy;
    r.pictureRect(vx, vy, viewW_, viewH_);
    r.device().clear(nullptr, true);
    frameSet_ = false;
    currentEnv_ = nullptr;
    setCamera();
}

void RbHudView::draw(gfx::Renderer& r, gfx::SceneCache& cache, const State& state, float nowMs) {
    if (!panel_) return;
    tempo_ = state.tempo;
    pausedNow_ = state.paused;
    if (nowMs < lastMs_ - 1000.0f) reset(introAtMs_, state.tempo);
    // A3-012: the scripts' trackpanel triggers (tutorial_setup.trig hides
    // star_meter_multiplier, scoreboard and crowd_meter) [C data].
    if (auto& pend = tutorial_tv::pendingTriggers(); !pend.empty()) {
        for (const std::string& n : pend)
            if (!trigger(&panel_->root(), n, nowMs) && SDL_getenv("GD09_HUDLOG")) SDL_Log("RB HUD: no trigger %s", n.c_str());
        pend.clear();
    }
    // RB2's streak and Overdrive meters live in each gem track (card C6):
    // their inputs go to the track view by part.
    for (const Track& t : state.tracks) {
        RbTrackView::MeterState m;
        m.valid = true;
        m.streak = t.streak, m.streakMultiplier = t.streakMultiplier, m.totalMultiplier = t.totalMultiplier;
        m.maxMultiplier = t.maxMultiplier, m.energy = t.energy, m.deploying = t.deploying, m.rating = t.rating;
        RbTrackView::setMeterState(t.part, m);
    }
    drive(state, nowMs);
    lastMs_ = nowMs;
    runTasks(nowMs);
    if (!hudParts_.empty()) {
        const float clock = nowMs * 0.001f * 30.0f;
        hudParts_.sync(pose_);
        hudParts_.setFrame(clock);
        hudParts_.update(pose_, scene::Xfm{}, clock);
        if (static const bool lg = SDL_getenv("GD09_HUDPARTLOG") != nullptr; lg)
            for (gfx::ParticleSystem& sys : hudParts_.systems()) {
                const float* f = nullptr;
                for (const auto& o : sys.def().dir->objects)
                    if (o->as<scene::ParticleSysAnim>()) f = pose_.animFrame(o.get());
                SDL_Log("HUDPART %.0f %s count %d emit %.1f %.1f panim %.2f showing %d world %.1f %.1f %.1f", double(nowMs), sys.def().name.c_str(), sys.count(), double(sys.params().emitRate[0]),
                        double(sys.params().emitRate[1]), f ? double(*f) : -1.0, int(pose_.showing(&sys.def())), double(pose_.world(&sys.def()).pos[0]), double(pose_.world(&sys.def()).pos[1]), double(pose_.world(&sys.def()).pos[2]));
            }
    }
    // Before the intro the panel is not shown (track_panel.dta finish_load
    // set_showing FALSE, intro_start set_showing) [C data].
    if (!introPlayed_) return;
    begin(r, cache);
    onlyElem_.clear();
    const scene::Group* order = panel_->root().get("draw_order.grp") ? panel_->root().get("draw_order.grp")->as<scene::Group>() : nullptr;
    if (!order) return;
    gfx::MaterialRenderer& mr = r.materials();
    countOrder_ = true, orderInversions_ = orderDirs_ = 0;
    for (const std::string& n : order->objects) drawElem(mr, cache, panel_->root().get(n));
    // C30 (GAP-022): mtv_overlay, the song's title card, is an element of the
    // panel no group of draw_order.grp holds; drawn over the rest [I: the
    // panel's own draw list is not read; the original shows it on top].
    if (std::find(order->objects.begin(), order->objects.end(), "mtv_overlay") == order->objects.end()) drawElem(mr, cache, panel_->root().get("mtv_overlay"));
    countOrder_ = false;
    if (textDrawer_) textDrawer_->collect();
}

void RbHudView::drawOnly(gfx::Renderer& r, gfx::SceneCache& cache, const std::string& name) {
    if (!panel_ || !introPlayed_) return;
    begin(r, cache);
    const size_t slash = name.find('/');
    onlyElem_ = name.substr(0, slash);
    onlySub_ = slash == std::string::npos ? std::string() : name.substr(slash + 1);
    suppress_ = !onlySub_.empty();
    const scene::Group* order = panel_->root().get("draw_order.grp") ? panel_->root().get("draw_order.grp")->as<scene::Group>() : nullptr;
    if (order) {
        gfx::MaterialRenderer& mr = r.materials();
        for (const std::string& n : order->objects) drawElem(mr, cache, panel_->root().get(n));
    }
    onlyElem_.clear(), onlySub_.clear();
    suppress_ = false;
}

// The box each element's shown meshes cover through the panel camera,
// from the milo data and the configuration (1280 x 720) [C data].
std::vector<RbHudView::Box> RbHudView::expectedBoxes() const {
    std::vector<Box> out;
    if (!panel_) return out;
    const gfx::Mat4 vp = camera_.viewProj(false);
    auto project = [&](const gfx::Vec3& p, float& sx, float& sy) {
        const float cx = vp.at(0, 0) * p.x + vp.at(0, 1) * p.y + vp.at(0, 2) * p.z + vp.at(0, 3);
        const float cy = vp.at(1, 0) * p.x + vp.at(1, 1) * p.y + vp.at(1, 2) * p.z + vp.at(1, 3);
        const float cw = vp.at(3, 0) * p.x + vp.at(3, 1) * p.y + vp.at(3, 2) * p.z + vp.at(3, 3);
        if (cw <= 1e-4f) return false;
        sx = (cx / cw * 0.5f + 0.5f) * 1280.0f, sy = (0.5f - cy / cw * 0.5f) * 720.0f;
        return true;
    };
    for (const auto& [owner, d] : panel_->root().subdirs) {
        const scene::Object* o = panel_->root().get(owner);
        if (!d || !o || std::find(hiddenElems_.begin(), hiddenElems_.end(), owner) != hiddenElems_.end()) continue;
        // Shown: the object and every group above it.
        bool shown = pose_.showing(o);
        for (const scene::Trans* t = gfx::transOf(o); shown && t && !t->parent.empty();) {
            const scene::Object* p = panel_->root().get(t->parent);
            if (!p || p == o) break;
            shown = pose_.showing(p);
            t = gfx::transOf(p);
        }
        if (!shown) continue;
        Box b;
        std::vector<Box> nestedBoxes;
        std::function<void(const scene::Directory&, Box&, bool)> walk = [&](const scene::Directory& dir, Box& b, bool top) {
            for (const auto& ob : dir.objects) {
                const auto* m = ob->as<scene::Mesh>();
                if (!m || !pose_.showing(m) || m->verts.empty()) continue;
                bool vis = true;  // a hidden group holding it
                for (const auto& og : dir.objects)
                    if (auto* g = og->as<scene::Group>(); g && !pose_.showing(g) && std::find(g->objects.begin(), g->objects.end(), m->name) != g->objects.end()) vis = false;
                if (!vis) continue;
                const scene::Mat* mat = m->dir ? m->dir->resolve<scene::Mat>(m->mat) : nullptr;
                float alpha = mat ? mat->color[3] : 1.0f;
                if (const auto* ms = mat ? pose_.mat(mat) : nullptr; ms && ms->hasAlpha) alpha = ms->alpha;
                if (alpha <= 0.02f) continue;
                // A mesh a MatAnim's texture keys reveal in part (the streak
                // meter's meter_wipe.mnm at the hit share, streak_meter.dta
                // set_hit) covers only that part: left out until full.
                bool partial = false;
                for (const auto& oa : dir.objects)
                    if (const auto* ma = oa->as<scene::MatAnim>(); ma && mat && ma->mat == mat->name && (!ma->texKeys.empty() || !ma->transKeys.empty()))
                        if (auto it = animFrame_.find(ma); it != animFrame_.end() && it->second < gfx::ScenePose::endFrame(ma) - 1e-3f) partial = true;
                if (partial) continue;
                const gfx::Mat4 w = gfx::toMat4(pose_.world(m));
                const bool glow = mat && (mat->blend == int(gfx::MatBlend::Add) || mat->blend == int(gfx::MatBlend::SrcAlphaAdd));
                float mx0 = 1e9f, mx1 = -1e9f, my0 = 1e9f, my1 = -1e9f;
                for (const auto& v : m->verts) {
                    float sx, sy;
                    if (!project(w.transformPoint({v.pos[0], v.pos[1], v.pos[2]}), sx, sy)) continue;
                    if (!glow) b.x0 = std::min(b.x0, sx), b.y0 = std::min(b.y0, sy), b.x1 = std::max(b.x1, sx), b.y1 = std::max(b.y1, sy), b.valid = true;
                    b.ox0 = std::min(b.ox0, sx), b.oy0 = std::min(b.oy0, sy), b.ox1 = std::max(b.ox1, sx), b.oy1 = std::max(b.oy1, sy);
                    mx0 = std::min(mx0, sx), my0 = std::min(my0, sy), mx1 = std::max(mx1, sx), my1 = std::max(my1, sy);
                }
                if (SDL_getenv("GD09_HUDLOG"))
                    SDL_Log("RB HUD:   %s mesh %s box %.0f %.0f - %.0f %.0f alpha %.2f mat %s blend %d%s", owner.c_str(), m->name.c_str(), double(mx0), double(my0),
                            double(mx1), double(my1), double(alpha), m->mat.c_str(), mat ? mat->blend : -1, glow ? " (glow)" : "");
            }
            // Its texts and labels as last drawn (their glyph quads).
            for (const auto& ob : dir.objects) {
                if (!ob->as<scene::Text>() && !ob->as<scene::BandLabel>()) continue;
                auto it = textQuads_.find(ob.get());
                if (it == textQuads_.end() || !pose_.showing(ob.get())) continue;
                const scene::Trans* tt = gfx::transOf(ob.get());
                bool vis = true;
                for (const auto& og : dir.objects)
                    if (auto* g = og->as<scene::Group>(); g && !pose_.showing(g) && std::find(g->objects.begin(), g->objects.end(), ob->name) != g->objects.end()) vis = false;
                (void)tt;
                if (!vis) continue;
                for (const auto& p : it->second) {
                    float sx, sy;
                    if (!project({p[0], p[1], p[2]}, sx, sy)) continue;
                    b.x0 = std::min(b.x0, sx), b.y0 = std::min(b.y0, sy), b.x1 = std::max(b.x1, sx), b.y1 = std::max(b.y1, sy);
                    b.ox0 = std::min(b.ox0, sx), b.oy0 = std::min(b.oy0, sy), b.ox1 = std::max(b.ox1, sx), b.oy1 = std::max(b.oy1, sy);
                    b.valid = true;
                }
            }
            for (const auto& [o2, sd] : dir.subdirs)
                if (sd)
                    if (const scene::Object* so = dir.get(o2); so && pose_.showing(so)) {
                        if (!top) {
                            walk(*sd, b, false);
                            continue;
                        }
                        Box nb;
                        nb.name = owner + "/" + o2, nb.strict = false;
                        nb.x0 = nb.y0 = nb.ox0 = nb.oy0 = 1e9f, nb.x1 = nb.y1 = nb.ox1 = nb.oy1 = -1e9f;
                        walk(*sd, nb, false);
                        if (nb.valid) nestedBoxes.push_back(nb);
                    }
        };
        b.name = owner;
        b.x0 = b.y0 = b.ox0 = b.oy0 = 1e9f, b.x1 = b.y1 = b.ox1 = b.oy1 = -1e9f;
        walk(*d, b, true);
        nestedBoxes.insert(nestedBoxes.begin(), b);
        for (Box& bx : nestedBoxes)
            if (bx.valid) {
                bx.x0 = std::clamp(bx.x0, 0.0f, 1280.0f), bx.x1 = std::clamp(bx.x1, 0.0f, 1280.0f);
                bx.y0 = std::clamp(bx.y0, 0.0f, 720.0f), bx.y1 = std::clamp(bx.y1, 0.0f, 720.0f);
                bx.ox0 = std::clamp(std::min(bx.ox0, bx.x0), 0.0f, 1280.0f), bx.ox1 = std::clamp(std::max(bx.ox1, bx.x1), 0.0f, 1280.0f);
                bx.oy0 = std::clamp(std::min(bx.oy0, bx.y0), 0.0f, 720.0f), bx.oy1 = std::clamp(std::max(bx.oy1, bx.y1), 0.0f, 720.0f);
                if (bx.x1 > bx.x0 + 2 && bx.y1 > bx.y0 + 2) out.push_back(bx);  // shrunk to a point (an intro's hide): not on screen
            }
    }
    return out;
}

// Track `index`'s Overdrive meter (its own meshes) on the picture.
bool RbHudView::meterBox(int index, float& cx, float& cy, float& w) const {
    char nm[32];
    std::snprintf(nm, sizeof nm, "star_power_%02d", index + 1);
    for (const Box& b : expectedBoxes())
        if (b.name == nm && b.strict) {
            cx = 0.5f * (b.x0 + b.x1), cy = 0.5f * (b.y0 + b.y1), w = b.x1 - b.x0;
            return w > 1;
        }
    return false;
}

RbHudView::Shown RbHudView::shown(int track) const {
    Shown s;
    if (const scene::Object* o = in("scoreboard", "score.txt"))
        if (auto it = texts_.find(o); it != texts_.end()) s.score = it->second;
    char nm[32];
    std::snprintf(nm, sizeof nm, "streak_meter_%02d", track + 1);
    if (const scene::Object* o = in(nm, "multiplier.txt"))
        if (auto it = texts_.find(o); it != texts_.end() && pose_.showing(o)) s.multiplier = it->second;
    if (const scene::Object* o = in(nm, "meter_wipe.mnm"))
        if (auto it = animFrame_.find(o); it != animFrame_.end()) s.wipeFrame = it->second;
    std::snprintf(nm, sizeof nm, "star_power_%02d", track + 1);
    if (const scene::Object* o = in(nm, "extend_anim.grp"))
        if (auto it = animFrame_.find(o); it != animFrame_.end()) s.energyFrame = it->second;
    if (const scene::Object* o = in("crowd_meter", "crowd_meter.mnm"))
        if (auto it = animFrame_.find(o); it != animFrame_.end()) s.crowdFrame = it->second;
    return s;
}
