// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/rb_track_view.h"
#include "render/tutorial_tv.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <set>
#include <functional>
#include <cmath>
#include <cstring>
#include <stdexcept>

#include "data/dta.h"
#include "data/game_data.h"
#include "render/anim_rate.h"
#include "render/draw_order.h"
#include "render/rb_hud_view.h"
#include "render/rb_prop_anim.h"
#include "render/renderer.h"
#include "render/text_layout.h"
#include "scene/milo.h"
#include "scene/ui_objects.h"
#include "scene/world_objects.h"

RbTrackView::RbTrackView() = default;
RbTrackView::~RbTrackView() = default;

const scene::Object* RbTrackView::obj(const std::string& name) const { return track_ ? track_->find(name) : nullptr; }

template <class T> const T* RbTrackView::get(const std::string& name) const {
    const scene::Object* o = obj(name);
    return o ? o->as<T>() : nullptr;
}

// The song time of the last whole beat at or before `ms` (card C22).
static double beatFloorMs(const TempoMap* tempo, float ms) {
    const double b = std::floor(gfx::beatAt(tempo, ms));
    double lo = double(ms) - 4000, hi = double(ms);
    for (int i = 0; i < 40; ++i) {
        const double mid = (lo + hi) * 0.5;
        (gfx::beatAt(tempo, float(mid)) < b ? lo : hi) = mid;
    }
    return hi;
}

// Card C22's deploy-flash fixes off (tex_xfm scale subs, colour keys
// interpolated, launches at the system's current transform).
static bool flashLegacy() {
    static const bool legacy = SDL_getenv("GD09_FLASH_LEGACY") != nullptr;
    return legacy;
}

float RbTrackView::slotX(int slot) const {
    const float x = slotX_[size_t(std::clamp(slot, 0, 4))];
    return lefty_ ? -x : x;
}

void RbTrackView::load(const GameData& data, scene::MiloLibrary& library, const std::string& part) {
    part_ = part;
    drums_ = part == "drum";
    // ui/track_panel.dta: track_panel (file ../track/trackpanel.milo); its
    // TrackDirs guitar / bass / drum proxy track/tracksystem.milo [C data].
    scene::Milo& panel = library.load("track/gen/trackpanel.milo_xbox");
    scene::Milo* track = nullptr;
    for (const auto& o : panel.root().objects)
        if ((o->cls == "TrackDir" || o->cls == "GemTrackDir") && o->name == part)
            if ((track = library.proxy(panel, *o))) break;
    if (!track) track = &library.load("track/gen/tracksystem.milo_xbox");
    auto* self = track->root().self ? track->root().self->as<scene::DirObj>() : nullptr;
    if (!self || !self->hasTrack) {
        const scene::Object* raw = track->root().self.get();
        throw std::runtime_error("tracksystem: not a TrackDir (" + (raw ? raw->cls + " " + raw->name + ": " + raw->error : std::string("no record")) + ")");
    }
    track_ = track;
    // The textures the track's materials name (prism_gems.tex ...) are in
    // track/track_shared.milo [C data]; linked for the names [I: how the
    // original shares them, a sub-directory of the panel, is not read].
    try {
        scene::Milo& shared = library.load("track/gen/track_shared.milo_xbox");
        auto& linked = track_->root().linked;
        if (std::find(linked.begin(), linked.end(), &shared.root()) == linked.end()) linked.push_back(&shared.root());
    } catch (const std::exception& e) {
        SDL_Log("RB track: track_shared.milo: %s", e.what());
    }
    if (SDL_getenv("GD09_TRACKDUMP")) {  // development aid (card C16): the track milo's meshes, materials, undecoded objects
        std::function<void(const scene::Directory&, const std::string&)> dump = [&](const scene::Directory& d, const std::string& path) {
            for (const auto& o : d.objects) {
                if (const auto* m = o->as<scene::Mesh>()) {
                    const scene::Mat* mt = m->dir ? m->dir->resolve<scene::Mat>(m->mat) : nullptr;
                    const scene::Trans* t = gfx::transOf(o.get());
                    float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f}, alo = 1e9f, ahi = -1e9f;
                    for (const auto& v : m->verts)
                        for (int k = 0; k < 3; ++k) lo[k] = std::min(lo[k], v.pos[k]), hi[k] = std::max(hi[k], v.pos[k]), alo = std::min(alo, v.color[3]), ahi = std::max(ahi, v.color[3]);
                    SDL_Log("TRACKDUMP %s/%s bbox %.1f %.1f %.1f .. %.1f %.1f %.1f vcol alpha %.2f..%.2f wpos %.1f %.1f %.1f", path.c_str(), o->name.c_str(), double(lo[0]), double(lo[1]),
                            double(lo[2]), double(hi[0]), double(hi[1]), double(hi[2]), double(alo), double(ahi), double(pose_.world(m).pos[0]), double(pose_.world(m).pos[1]),
                            double(pose_.world(m).pos[2]));
                    SDL_Log("TRACKDUMP %s/%s mesh mat %s showing %d parent %s verts %d | %s", path.c_str(), o->name.c_str(), m->mat.c_str(), int(m->draw.showing),
                            t ? t->parent.c_str() : "-", int(m->verts.size()),
                            mt ? (std::string("blend ") + std::to_string(mt->blend) + " col " + std::to_string(mt->color[0]) + "," + std::to_string(mt->color[1]) + "," +
                                  std::to_string(mt->color[2]) + "," + std::to_string(mt->color[3]) + " tex " + mt->diffuseTex + " texgen " + std::to_string(mt->texGen) +
                                  " zmode " + std::to_string(mt->zMode) + " next " + mt->nextPass + " emis " + mt->emissiveMap + " env " + mt->environMap +
                                  " useenv " + std::to_string(mt->useEnviron) + " prelit " + std::to_string(mt->prelit))
                                     .c_str()
                               : "no mat");
                } else if (const auto* g = o->as<scene::Group>()) {
                    std::string l;
                    for (const auto& n : g->objects) l += " " + n;
                    SDL_Log("TRACKDUMP %s/%s group showing %d:%s", path.c_str(), o->name.c_str(), int(g->draw.showing), l.c_str());
                } else if (const auto* mt = o->as<scene::Mat>()) {
                    SDL_Log("TRACKDUMP %s/%s mat blend %d col %.2f %.2f %.2f %.2f tex %s texgen %d zmode %d next %s emis %s useenv %d prelit %d alphacut %d thr %d stencil %d",
                            path.c_str(), o->name.c_str(), mt->blend, double(mt->color[0]), double(mt->color[1]), double(mt->color[2]), double(mt->color[3]),
                            mt->diffuseTex.c_str(), mt->texGen, mt->zMode, mt->nextPass.c_str(), mt->emissiveMap.c_str(), int(mt->useEnviron), int(mt->prelit),
                            int(mt->alphaCut), mt->alphaThreshold, mt->stencilMode);
                } else if (const auto* ma = o->as<scene::MatAnim>()) {
                    std::string l;
                    for (const auto& k : ma->texKeys) l += " tex(" + k.tex + " @" + std::to_string(k.frame) + ")";
                    for (const auto& k : ma->colorKeys)
                        l += " c(" + std::to_string(k.v[0]) + "," + std::to_string(k.v[1]) + "," + std::to_string(k.v[2]) + "," + std::to_string(k.v[3]) + " @" +
                             std::to_string(k.frame) + ")";
                    for (const auto& k : ma->alphaKeys) l += " a(" + std::to_string(k.v[0]) + " @" + std::to_string(k.frame) + ")";
                    for (const auto& k : ma->transKeys) l += " t(" + std::to_string(k.v[0]) + "," + std::to_string(k.v[1]) + " @" + std::to_string(k.frame) + ")";
                    SDL_Log("TRACKDUMP %s/%s mnm mat %s:%s", path.c_str(), o->name.c_str(), ma->mat.c_str(), l.c_str());
                } else if (const auto* af = o->as<scene::AnimFilter>()) {
                    SDL_Log("TRACKDUMP %s/%s filt anim %s scale %.3f offset %.3f range %.3f..%.3f type %d period %.3f", path.c_str(), o->name.c_str(), af->anim.c_str(),
                            double(af->scale), double(af->offset), double(af->start), double(af->end), af->type, double(af->period));
                } else if (o->cls == "PropAnim" || o->cls == "EventTrigger") {
                    const auto* t = o->as<scene::EventTrigger>();
                    std::string l;
                    if (!t) {
                        std::vector<rbprop::KeySet> sets;
                        rbprop::parse(o->record, sets);
                        for (const auto& k : sets) {
                            l += " [" + k.target + "." + k.prop + (k.sub.empty() ? "" : "." + k.sub) + " t" + std::to_string(k.type) + ":";
                            for (const auto& key : k.keys)
                                l += " " + (key.name.empty() ? std::to_string(key.v[0]) + (k.type == 1 ? "," + std::to_string(key.v[1]) + "," + std::to_string(key.v[2]) + "," + std::to_string(key.v[3]) : "") : key.name) +
                                     "@" + std::to_string(key.frame);
                            l += "]";
                        }
                    }
                    if (t) {
                        for (const auto& a : t->anims)
                            l += " anim:" + a.anim + (a.enable ? "[" + std::to_string(a.start) + ".." + std::to_string(a.end) + " " + a.type + " p" + std::to_string(a.period) + "]" : "") +
                                 (a.delay > 0 ? "+" + std::to_string(a.delay) : "");
                        for (const auto& x : t->shows) l += " show:" + x;
                        for (const auto& [x, dl] : t->hideDelays) l += " hide:" + x;
                    }
                    SDL_Log("TRACKDUMP %s/%s %s%s", path.c_str(), o->name.c_str(), o->cls.c_str(), l.c_str());
                } else if (const auto* w = o->as<scene::TrackWidget>()) {
                    std::string l;
                    for (const auto& n : w->meshes) l += " " + n;
                    SDL_Log("TRACKDUMP %s/%s widget env %s base %.2f multi %d rot %d:%s", path.c_str(), o->name.c_str(), w->environment.c_str(), double(w->baseLength),
                            int(w->multiMesh), int(w->allowRotation), l.c_str());
                } else if (!o->error.empty()) {
                    SDL_Log("TRACKDUMP %s/%s %s undecoded: %s", path.c_str(), o->name.c_str(), o->cls.c_str(), o->error.c_str());
                    std::string hex;
                    char b[4];
                    for (size_t i = 0; i < o->record.size() && i < 4000; ++i) std::snprintf(b, sizeof b, "%02x", o->record[i]), hex += b;
                    SDL_Log("TRACKHEX %s %d %s", o->name.c_str(), int(o->record.size()), hex.c_str());
                }
            }
            for (const auto& [o2, sd] : d.subdirs)
                if (sd) dump(*sd, path + "/" + o2);
        };
        dump(track->root(), part);
    }
    const scene::TrackDirData& td = self->track;
    yPerSecond_ = td.yPerSecond > 0 ? td.yPerSecond : 60;
    bottomY_ = td.bottomY, topY_ = td.topY > td.bottomY ? td.topY : 120;
    drawGroup_ = td.drawGroup, animGroup_ = td.animGroup;
    // The slots: five for the guitar and the drums (the kick's slot 0 is the
    // whole track's middle) [C data: TrackDir slots].
    for (size_t i = 0; i < slotX_.size() && i < td.slots.size(); ++i) slotX_[i] = td.slots[i][0];
    // The drums' four pads across the track (slots 1..4), the kick (slot 0)
    // its middle [I: the drum TrackDir shares the guitar's five slots; the
    // pads' spacing is the smasher plate's pads, not read].
    if (drums_ && slotX_[4] > slotX_[1]) {
        const float lo = slotX_[0], hi = slotX_[4], step = (hi - lo) / 4.0f;
        slotX_ = {0.5f * (lo + hi), lo + step * 0.5f, lo + step * 1.5f, lo + step * 2.5f, lo + step * 3.5f};
    }

    // config/track_graphics.dtb (gem (gems (guitar GUITAR_SET) (drum DRUM_SET)))
    // [C data]: per slot the widget of each kind.
    const DataNode cfg = parseDtb(data.read("config/gen/track_graphics.dtb"));
    if (const DataNode* sc = cfg.find("slot_colors"))
        for (size_t i = 0; i < 5 && i + 1 < sc->children.size(); ++i) slotColors_[i] = sc->textAt(i + 1);
    const DataNode* gem = cfg.find("gem");
    // The tails' values (TailBuilder RB 0x8281A970 reads them from (gem ...)) [C].
    if (gem) {
        auto num = [&](const char* k, float& v) {
            if (const DataNode* n = gem->find(k); n && n->children.size() > 1) v = n->floatAt(1);
        };
        num("tail_pulse_rate", tailCfg_.pulseRate), num("tail_pulse_smoothing", tailCfg_.pulseSmoothing);
        num("tail_offset_x", tailCfg_.offsetX), num("tail_min_alpha", tailCfg_.minAlpha), num("tail_max_alpha", tailCfg_.maxAlpha);
        num("tail_alpha_smoothing", tailCfg_.alphaSmoothing), num("tail_fade_distance", tailCfg_.fadeDistance);
        num("tail_min_freq", tailCfg_.minFreq), num("tail_max_freq", tailCfg_.maxFreq);
        num("tail_min_amp", tailCfg_.minAmp), num("tail_max_amp", tailCfg_.maxAmp);
    }
    const DataNode* gems = gem ? gem->find("gems") : nullptr;
    const DataNode* set = gems ? gems->find(drums_ ? "drum" : part == "bass" ? "bass" : "guitar") : nullptr;
    auto widget = [&](const DataNode* slot, const char* kind) -> const scene::TrackWidget* {
        const DataNode* k = slot ? slot->find(kind) : nullptr;
        return k && k->children.size() > 1 ? get<scene::TrackWidget>(k->textAt(1)) : nullptr;
    };
    // (guitar GUITAR_SET): the .dtb keeps the #define; the macro's body
    // (the list after the Define node) holds the slots' lists.
    if (set && set->children.size() == 2 && set->children[1].isText()) {
        const std::string macro = set->children[1].s;
        set = nullptr;
        for (size_t k = 0; k + 1 < cfg.children.size(); ++k)
            if (cfg.children[k].type == DataNode::Type::Define && cfg.children[k].s == macro) set = &cfg.children[k + 1];
    } else if (set) {
        set = nullptr;  // an inline list is not what the disc has [C data]
    }
    for (size_t k = 0; set && k < set->children.size(); ++k) {
        const DataNode& s = set->children[k];
        if (!s.isList() || s.children.empty()) continue;
        const int i = s.children[0].type == DataNode::Type::Int ? s.children[0].i : -1;
        if (i < 0 || i > 4) continue;
        SlotSet& o = sets_[size_t(i)];
        o.normal = widget(&s, "normal"), o.hopo = widget(&s, "normal_hopo"), o.star = widget(&s, "star");
        o.starHopo = widget(&s, "star_hopo"), o.miss = widget(&s, "miss"), o.missHopo = widget(&s, "miss_hopo");
        o.mash = widget(&s, "mash");
        if (!o.hopo) o.hopo = o.normal;
        if (!o.starHopo) o.starHopo = o.star;
        if (!o.missHopo) o.missHopo = o.miss;
    }
    if (!sets_[1].normal)
        throw std::runtime_error("tracksystem: no gem widgets for " + part + " (gems " + std::to_string(gems ? gems->children.size() : 0) +
                                 ", set " + std::to_string(set ? set->children.size() : 0) + ", gem_red.wid " +
                                 (obj("gem_red.wid") ? obj("gem_red.wid")->cls : std::string("missing")) + ")");
    barW_ = get<scene::TrackWidget>("bar_measure.wid");
    beatW_ = get<scene::TrackWidget>("bar_beat.wid");
    halfBeatW_ = get<scene::TrackWidget>("bar_half_beat.wid");
    soloMaskW_ = get<scene::TrackWidget>("guitar_solo_mask.wid");

    // The smasher plate (the now bar's frets / pads): the inline directory
    // smasher_plate_guitar / _drum, its draw_order.grp [C data].
    for (const auto& [owner, d] : track_->root().subdirs)
        if (owner == (drums_ ? "smasher_plate_drum" : "smasher_plate_guitar")) smasherGroup_ = d->get("draw_order.grp") ? d->get("draw_order.grp")->as<scene::Group>() : nullptr;
    loadFx();
    colorSmashers();
    if (SDL_getenv("GD09_GEMCURVE_LOG")) gemCurveCheck();
    // The sustain tails' template and materials (track/gem_tail.milo) [C data].
    try {
        tails_ = &library.load("track/gen/gem_tail.milo_xbox");
        // tail02.mesh's first row (its lowest y), by x: the cross-section
        // every row of the tail repeats (0x8281A8C8 copies its vertices) [C].
        if (const scene::Mesh* t = tails_->find<scene::Mesh>("tail02.mesh"); t && t->verts.size() >= 4) {
            float y0 = 1e9f, y1 = 1e9f;
            for (const auto& v : t->verts) y0 = std::min(y0, v.pos[1]);
            for (const auto& v : t->verts)
                if (v.pos[1] > y0 + 1e-3f) y1 = std::min(y1, v.pos[1]);
            for (const auto& v : t->verts)
                if (std::fabs(v.pos[1] - y0) < 1e-3f) tailRow_.push_back({v.pos[0], v.pos[2], v.uv[0], v.uv[1]});
            for (const auto& v : t->verts)
                if (y1 < 1e9f && std::fabs(v.pos[1] - y1) < 1e-3f) tailRowV1_ = v.uv[1];
            std::sort(tailRow_.begin(), tailRow_.end(), [](const auto& a, const auto& b) { return a[0] < b[0]; });
        }
        if (SDL_getenv("GD09_TRACKLOG"))
            for (const char* n : {"tail_red.mat", "tail_glow_red.mat", "tail_star.mat"})
                if (const scene::Mat* mt = tails_->find<scene::Mat>(n))
                    SDL_Log("RB track: %s blend %d color %.2f %.2f %.2f %.2f tex %s texgen %d z %d cull %d next %s", n, mt->blend, double(mt->color[0]), double(mt->color[1]),
                            double(mt->color[2]), double(mt->color[3]), mt->diffuseTex.c_str(), mt->texGen, mt->zMode, int(mt->cull), mt->nextPass.c_str());
        if (SDL_getenv("GD09_TRACKLOG"))
            if (const scene::Mesh* t = tails_->find<scene::Mesh>("tail02.mesh"))
                for (const auto& v : t->verts)
                    SDL_Log("RB track: tail02 vert %.2f %.2f %.2f uv %.2f %.2f", double(v.pos[0]), double(v.pos[1]), double(v.pos[2]), double(v.uv[0]), double(v.uv[1]));
        // Its materials' textures are track_shared's too [I].
        scene::Milo& shared = library.load("track/gen/track_shared.milo_xbox");
        auto& linked = tails_->root().linked;
        if (std::find(linked.begin(), linked.end(), &shared.root()) == linked.end()) linked.push_back(&shared.root());
    } catch (const std::exception& e) {
        SDL_Log("RB track: gem_tail.milo: %s", e.what());
    }
    // The camera: the track's game.cam [C data; the choice is I].
    cam_ = get<scene::Cam>("game.cam");
    if (!cam_)
        for (const auto& o : track_->root().objects)
            if ((cam_ = o->as<scene::Cam>())) break;
    if (!cam_) throw std::runtime_error("tracksystem: no camera");
    screenRect_ = cam_->screenRect;
    if (const scene::Group* g = get<scene::Group>(drawGroup_))
        if (!g->environment.empty() && g->dir) trackEnv_ = g->dir->resolve<scene::Environ>(g->environment);
    if (SDL_getenv("GD09_TRACKLOG"))
        for (const scene::TrackWidget* w : {sets_[0].normal, sets_[0].star, barW_})
            for (const std::string& n : w ? w->meshes : std::vector<std::string>{}) {
                const scene::Mesh* m = w->dir->resolve<scene::Mesh>(n);
                const scene::Mat* mt = m && w->dir ? w->dir->resolve<scene::Mat>(m->mat) : nullptr;
                SDL_Log("  widget %s mesh %s (%s) mat %s (%s) tex %s color %.2f %.2f %.2f %.2f", w->name.c_str(), n.c_str(), m ? "ok" : "missing",
                        m ? m->mat.c_str() : "", mt ? "ok" : "missing", mt ? mt->diffuseTex.c_str() : "", mt ? double(mt->color[0]) : 0.0,
                        mt ? double(mt->color[1]) : 0.0, mt ? double(mt->color[2]) : 0.0, mt ? double(mt->color[3]) : 0.0);
            }
    if (SDL_getenv("GD09_TRACKLOG"))
        if (const scene::Group* g = get<scene::Group>(drawGroup_))
            for (const std::string& n : g->objects) {
                const scene::Object* o = g->dir->resolve(n);
                const scene::Mesh* m = o ? o->as<scene::Mesh>() : nullptr;
                const scene::Mat* mt = m ? g->dir->resolve<scene::Mat>(m->mat) : nullptr;
                const scene::Object* tx = mt && !mt->diffuseTex.empty() ? g->dir->resolve(mt->diffuseTex) : nullptr;
                SDL_Log("  draw %s %s mat %s tex %s (%s) blend %d alpha %.2f color %.2f %.2f %.2f texgen %d z %d env %s next %s verts %d", o ? o->cls.c_str() : "?",
                        n.c_str(), m ? m->mat.c_str() : "", mt ? mt->diffuseTex.c_str() : "", tx ? tx->cls.c_str() : "missing", mt ? mt->blend : -1,
                        mt ? double(mt->color[3]) : 0.0, mt ? double(mt->color[0]) : 0.0, mt ? double(mt->color[1]) : 0.0, mt ? double(mt->color[2]) : 0.0,
                        mt ? mt->texGen : -1, mt ? mt->zMode : -1, mt ? mt->environMap.c_str() : "", mt ? mt->nextPass.c_str() : "", m ? int(m->verts.size()) : 0);
            }
    SDL_Log("RB track %s: y_per_second %.1f, y %.1f..%.1f, slots %.2f %.2f %.2f %.2f %.2f, draw %s, anim %s, camera %s", part.c_str(),
            double(yPerSecond_), double(bottomY_), double(topY_), double(slotX_[0]), double(slotX_[1]), double(slotX_[2]), double(slotX_[3]),
            double(slotX_[4]), drawGroup_.c_str(), animGroup_.c_str(), cam_->name.c_str());
}


void RbTrackView::configure(const Config& c, float meanDifficulty) {
    if (!track_ || !cam_) return;
    // set_pitch: rotater.grp's local rotation x = pitch, its y / z kept (0
    // in the data) [C data]; Hmx's rotation rows as RbHudView's.
    if (const scene::Object* rot = obj("rotater.grp")) {
        float pitch = c.pitch;
        if (const char* tp = SDL_getenv("GD09_TRACKPITCH")) pitch = std::strtof(tp, nullptr);  // development aid
        const float a = pitch * 3.14159265f / 180.0f, cx = std::cos(a), sx = std::sin(a);
        scene::Xfm x = pose_.local(rot);
        x.rot = {1, 0, 0, 0, cx, sx, 0, -sx, cx};
        pose_.setLocal(rot, x);
    }
    pitchDeg_ = c.pitch;
    applyStreakPitch(c.pitch);
    // set_cam_pos 0 y_pos z_pos: game.cam's local place; set_fov: its y_fov
    // (degrees) [C data].
    scene::Xfm cx = pose_.local(cam_);
    cx.pos = {0, c.yPos, c.zPos};
    pose_.setLocal(cam_, cx);
    camFov_ = c.fov * 3.14159265f / 180.0f;
    // set_fade: track.env's fade from the camera to (0, fade_start, 0) and
    // to fade_start + fade_length; the far plane at its end [C data].
    auto dist = [&](float y) { return std::sqrt((y - c.yPos) * (y - c.yPos) + c.zPos * c.zPos); };
    envFadeStart_ = dist(c.fadeStart), envFadeEnd_ = dist(c.fadeStart + c.fadeLength);
    camFar_ = envFadeEnd_;
    fadeEnv_ = get<scene::Environ>("track.env");
    topY_ = c.fadeStart + c.fadeLength + 5;
    // Card C22: the original's Expert gems run 1.25x ours (y_per_second
    // 87.5, view time 1.2 s, not view_time_expert's 1.5 s): the first
    // Expert guitar gem of We Got the Beat, matched frame by frame over its
    // last 0.84 s against xn/run2 (screen y at each time to the strikeline:
    // ours at the time t' = 1.257 t + 6 ms gives the original's y at t,
    // eight frames). 1.2 = view_time_easy + 4/3 (view_time_expert -
    // view_time_easy): the mean difficulty counted from 1 (easy 1 ..
    // expert 4) over 3 [I: the formula; only Expert is measured: Easy 2.1,
    // Medium 1.8, Hard 1.5 s follow from it unchecked].
    // GD09_VIEWTIME_LEGACY=1: difficulty / 3 (Expert 1.5 s).
    static const bool viewLegacy = SDL_getenv("GD09_VIEWTIME_LEGACY") != nullptr;
    const float d = viewLegacy ? std::clamp(meanDifficulty / 3.0f, 0.0f, 1.0f) : std::clamp((meanDifficulty + 1.0f) / 3.0f, 0.0f, 4.0f / 3.0f);
    const float viewTime = c.viewTimeEasy + d * (c.viewTimeExpert - c.viewTimeEasy);
    yPerSecond_ = topY_ / std::max(0.1f, viewTime);
    if (SDL_getenv("GD09_FLASHLOG"))
        SDL_Log("FLASHLOG configure top_y %.1f view %.3f (easy %.2f expert %.2f) mean diff %.2f yps %.1f fade %.1f %.1f cam %.1f %.1f fov %.1f pitch %.1f", double(topY_), double(viewTime),
                double(c.viewTimeEasy), double(c.viewTimeExpert), double(meanDifficulty), double(yPerSecond_), double(c.fadeStart), double(c.fadeLength), double(c.yPos), double(c.zPos), double(c.fov), double(c.pitch));
    configured_ = true;
    if (SDL_getenv("GD09_CONFIGLOG")) {
        const scene::Xfm w = pose_.world(cam_);
        SDL_Log("CONFIG track %s: screen rect %.3f %.3f %.3f %.3f, cam world pos %.2f %.2f %.2f fwd row %.3f %.3f %.3f, yfov %.3f, top_y %.1f yps %.1f", part_.c_str(),
                double(screenRect_[0]), double(screenRect_[1]), double(screenRect_[2]), double(screenRect_[3]), double(w.pos[0]), double(w.pos[1]), double(w.pos[2]),
                double(w.rot[3]), double(w.rot[4]), double(w.rot[5]), double(camFov_), double(topY_), double(yPerSecond_));
        // gd09 C9: the camera's parent chain (the 16 px track offset hunt).
        std::string parent = cam_->trans.parent;
        for (int depth = 0; depth < 8 && !parent.empty(); ++depth) {
            const scene::Object* po = obj(parent);
            const scene::Trans* pt = po ? gfx::transOf(po) : nullptr;
            if (!pt) break;
            const scene::Xfm l = pose_.local(po), pw = pose_.world(po);
            SDL_Log("CONFIG track %s: cam parent %s (%s) local pos %.2f %.2f %.2f y row %.3f %.3f %.3f, world pos %.2f %.2f %.2f y row %.3f %.3f %.3f", part_.c_str(), parent.c_str(),
                    po->cls.c_str(), double(l.pos[0]), double(l.pos[1]), double(l.pos[2]), double(l.rot[3]), double(l.rot[4]), double(l.rot[5]), double(pw.pos[0]), double(pw.pos[1]),
                    double(pw.pos[2]), double(pw.rot[3]), double(pw.rot[4]), double(pw.rot[5]));
            parent = pt->parent;
        }
    }
}


// Card C42: the camera as the band's one camera sees this track: the track
// placed at x = slot * x_offset and turned about its vertical axis by
// side_angle (its far end toward the centre), the camera fixed, so the
// track's own frame sees the camera through the placement's inverse.
// GD09_SIDE_SIGN=-1 turns the side tracks the other way (development aid).
// Card C45: that placement is not RB's. The original's side tracks fit
// (b4 at song 3.0, buttons within 1 px across and 3-5 px down, every
// band track) the camera rig moved instead: rotater.grp turned by
// side_angle about z after its pitch about x (so the turn is about the
// pitched axis) and moved x_offset across, the track left where it is
// [I: the rig; the fields C data]. The C42 placement turned the track
// about the world's vertical: the side tracks stood 10-15 px high and
// short on their outer edge. GD09_SIDE_LEGACY=1: the C42 placement.
bool RbTrackView::sideLegacy() {
    static const bool legacy = SDL_getenv("GD09_SIDE_LEGACY") != nullptr;
    return legacy;
}

void RbTrackView::applyBandRig() {
    const scene::Object* rot = obj("rotater.grp");
    if (!rot || !configured_) return;
    const float a = pitchDeg_ * 3.14159265f / 180.0f, cx = std::cos(a), sx = std::sin(a);
    const float sideSign = bandSlot_ > 0 ? 1.0f : bandSlot_ < 0 ? -1.0f : 0.0f;
    const float b = hasBand_ && !sideLegacy() ? sideSign * bandAngle_ * 3.14159265f / 180.0f : 0.0f, cz = std::cos(b), sz = std::sin(b);
    scene::Xfm x = pose_.local(rot);
    // Hmx rows (a point is a row times the matrix): Rx(pitch) then Rz(side).
    const float rx[9] = {1, 0, 0, 0, cx, sx, 0, -sx, cx}, rz[9] = {cz, sz, 0, -sz, cz, 0, 0, 0, 1};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) x.rot[size_t(i * 3 + j)] = rx[i * 3 + 0] * rz[0 * 3 + j] + rx[i * 3 + 1] * rz[1 * 3 + j] + rx[i * 3 + 2] * rz[2 * 3 + j];
    x.pos = {hasBand_ && !sideLegacy() ? -bandSlot_ * bandXOffset_ : 0.0f, 0, 0};
    pose_.setLocal(rot, x);
}

gfx::Mat4 RbTrackView::bandCamera(const gfx::Mat4& camWorld) const {
    if (!hasBand_ || !sideLegacy()) return camWorld;  // C45: the rig carries the place (applyBandRig)
    static const float sign = SDL_getenv("GD09_SIDE_SIGN") ? float(std::atof(SDL_getenv("GD09_SIDE_SIGN"))) : 1.0f;
    const float a = -sign * bandAngle_ * (bandSlot_ > 0 ? 1.0f : bandSlot_ < 0 ? -1.0f : 0.0f) * 3.14159265f / 180.0f;
    gfx::Mat4 place;  // track -> band: rotate about z, then move across
    place.at(0, 0) = std::cos(a), place.at(0, 1) = -std::sin(a);
    place.at(1, 0) = std::sin(a), place.at(1, 1) = std::cos(a);
    place.at(0, 3) = bandSlot_ * bandXOffset_;
    return place.inverseAffine() * camWorld;
}

// Card C14 (gd09 r8 section 3): set_pitch p's other two steps, for every
// track. streak.grp's local y = streak_meter_offset x -1 / tan(-(p + 30)
// deg), its x / z / scale kept; streak_meter's local euler x = streak_meter_
// tilt + p + 90 degrees, its euler y / z and scale kept. The offset and the
// tilt are the GemTrackDir's own (2.25 / -34 on the disc): the file's
// streak.grp y -8.707 is the rule at the file's pitch -44.5. Solo / 2-player
// wide (-41) puts the group at -11.575, the meter at 15 deg: the hub ~18 px
// lower at 720p than the stored place. GD09_STREAKPITCH_LEGACY=1: the stored
// place (and, in a band, C45's measured placeBandMeters).
bool RbTrackView::streakPitchLegacy() {
    static const bool legacy = SDL_getenv("GD09_STREAKPITCH_LEGACY") != nullptr;
    return legacy;
}

void RbTrackView::applyStreakPitch(float pitch) {
    if (streakPitchLegacy() || !track_) return;
    const auto* self = track_->root().self ? track_->root().self->as<scene::DirObj>() : nullptr;
    if (!self || !self->hasStreakMeter) return;
    const float kDeg = 3.14159265f / 180.0f;
    const float t = std::tan(-(pitch + 30.0f) * kDeg);
    if (const scene::Object* grp = obj("streak.grp"); grp && std::fabs(t) > 1e-4f) {
        scene::Xfm x = pose_.local(grp);
        x.pos[1] = -self->streakMeterOffset / t;
        pose_.setLocal(grp, x);
        if (SDL_getenv("GD09_METERLOG"))
            SDL_Log("RB track %s: set_pitch %.2f offset %.3f tilt %.2f: streak.grp y %.3f", part_.c_str(), double(pitch), double(self->streakMeterOffset), double(self->streakMeterTilt),
                    double(x.pos[1]));
    }
    if (const scene::Object* meter = obj("streak_meter")) {
        scene::Xfm l = pose_.local(meter);
        // Rows (Hmx) = scale x unit rows of MakeRotMatrix (UiView::setLocalEuler's
        // form): row 1 = (-sz cx, cz cx, sx), rows 0 / 2 carry y.
        float sc[3], u[9];
        for (int r = 0; r < 3; ++r) {
            sc[r] = std::sqrt(l.rot[size_t(r * 3)] * l.rot[size_t(r * 3)] + l.rot[size_t(r * 3 + 1)] * l.rot[size_t(r * 3 + 1)] + l.rot[size_t(r * 3 + 2)] * l.rot[size_t(r * 3 + 2)]);
            for (int k = 0; k < 3; ++k) u[r * 3 + k] = sc[r] > 0 ? l.rot[size_t(r * 3 + k)] / sc[r] : 0;
        }
        const float ex0 = std::atan2(u[5], std::sqrt(u[3] * u[3] + u[4] * u[4]));
        const float ez = std::atan2(-u[3], u[4]), ey = std::atan2(-u[2], u[8]);
        const float ex = (self->streakMeterTilt + pitch + 90.0f) * kDeg;
        const float cx = std::cos(ex), sx = std::sin(ex), cy = std::cos(ey), sy = std::sin(ey), cz = std::cos(ez), sz = std::sin(ez);
        const float m[9] = {cz * cy - sz * sx * sy, sz * cy + cz * sx * sy, -cx * sy, -sz * cx, cz * cx, sx, cz * sy + sz * sx * cy, sz * sy - cz * sx * cy, cx * cy};
        for (int r = 0; r < 3; ++r)
            for (int k = 0; k < 3; ++k) l.rot[size_t(r * 3 + k)] = m[r * 3 + k] * sc[r];
        pose_.setLocal(meter, l);
        if (SDL_getenv("GD09_METERLOG"))
            SDL_Log("RB track %s: set_pitch %.1f streak.grp y %.3f, streak_meter euler x %.1f (was %.1f) y %.1f z %.1f scale %.3f", part_.c_str(), double(pitch),
                    double(-self->streakMeterOffset / t), double(ex / kDeg), double(ex0 / kDeg), double(ey / kDeg), double(ez / kDeg), double(sc[0]));
    }
}

// Card C45: the band configuration's meters. The GemTrackDir keeps
// streak_meter_offset (2.25, "the projected distance between the now bar
// and the streak meter") and streak_meter_tilt (-34, "relative to
// game.cam"), re-applied by set_pitch [C data: band_objects.dta, the
// fields in the record]: the meters are placed from the camera, not where
// tracksystem.milo stores them (the solo camera's place). How the offset
// is projected is not in the data; measured instead on the original's
// 3-track band (b4, settled at song 3.0): the hub disc's centre stands
// 0.149 x tan(fov / 2) below the now bar on the screen, on a plane through
// the now bar rising 4.96 deg toward the camera (the hub disc 56 px wide
// against solo's 76 px gives its depth: within 3 % of that plane) [I: the
// rule; measured]. The meters keep their size. GD09_METERPLACE=k,deg,k_side
// overrides; GD09_METERPLACE=0 keeps the stored place (before C45).
void RbTrackView::placeBandMeters() {
    static float k = 0.149f, deg = 4.96f, kSide = 0.107f;
    static const bool off = [] {
        const char* e = SDL_getenv("GD09_METERPLACE");
        if (e && std::strcmp(e, "0") == 0) return true;
        if (e) std::sscanf(e, "%f,%f,%f", &k, &deg, &kSide);
        return false;
    }();
    const scene::Object* grp = obj("streak.grp");
    const scene::Object* meter = obj("streak_meter");
    if (off || !grp || !meter || camFov_ <= 0) return;
    if (!meterBaseSet_) meterBase_ = pose_.local(grp), meterBaseSet_ = true;
    pose_.setLocal(grp, meterBase_);
    // The camera at rest (game.cam under scaler.grp and rotater.grp; not
    // cameras.grp's intro or kick bounce, which move the meters with the
    // track).
    // The centre track's camera for every track (the rig's pitch only):
    // the side tracks' own cameras put their hubs 16 px low.
    scene::Xfm cw = pose_.local(cam_);
    if (const scene::Object* o = obj("scaler.grp")) cw = scene::compose(cw, pose_.local(o));
    {
        scene::Xfm r;
        const float a = pitchDeg_ * 3.14159265f / 180.0f, cx = std::cos(a), sx = std::sin(a);
        r.rot = {1, 0, 0, 0, cx, sx, 0, -sx, cx};
        cw = scene::compose(cw, r);
    }
    // The side tracks' hubs stand nearer the now bar: 0.107 there (guitar
    // hub at 235,675 and bass at 1045,677 in b4, ours 235,675 / 1045,675).
    const float kk = bandSlot_ != 0 && !sideLegacy() ? kSide : k;
    const std::array<float, 3> c = cw.pos, f = {cw.rot[3], cw.rot[4], cw.rot[5]}, u = {cw.rot[6], cw.rot[7], cw.rot[8]};
    auto dot = [](const std::array<float, 3>& a, const std::array<float, 3>& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    const std::array<float, 3> rel = {-c[0], -c[1], -c[2]};  // the now bar (0, 0, 0) from the camera
    const float d0 = dot(rel, f);
    if (d0 <= 0) return;
    const float t1 = dot(rel, u) / d0 - kk * std::tan(camFov_ * 0.5f);
    const std::array<float, 3> dir = {f[0] + t1 * u[0], f[1] + t1 * u[1], f[2] + t1 * u[2]};
    const std::array<float, 3> n = {0, std::tan(deg * 3.14159265f / 180.0f), 1};
    const float nd = dot(n, dir);
    if (std::fabs(nd) < 1e-6f) return;
    const float s = -dot(n, c) / nd;
    const std::array<float, 3> p = {c[0] + s * dir[0], c[1] + s * dir[1], c[2] + s * dir[2]};
    const scene::Xfm mw = pose_.world(meter);
    scene::Xfm x = meterBase_;
    x.pos = {x.pos[0], x.pos[1] + p[1] - mw.pos[1], x.pos[2] + p[2] - mw.pos[2]};
    pose_.setLocal(grp, x);
}

int RbTrackView::drawNowBarGems(gfx::Renderer& r, gfx::SceneCache& cache) {
    if (!track_ || !cam_) return 0;
    int vx, vy, vw, vh;
    r.pictureRect(vx, vy, vw, vh);
    const std::array<float, 4> rect = hasBand_ ? std::array<float, 4>{0, 0, 1, 1} : hasLayout_ ? layout_ : screenRect_;
    const bool sub = rect != std::array<float, 4>{0, 0, 1, 1};
    viewW_ = std::max(1, int(float(vw) * rect[2])), viewH_ = std::max(1, int(float(vh) * rect[3]));
    if (sub) r.device().setViewport(vx + int(float(vw) * rect[0]), vy + int(float(vh) * rect[1]), viewW_, viewH_);
    frameSet_ = false;
    gfx::MaterialRenderer& mr = r.materials();
    setEnv(mr, cache, trackEnv_);
    int lanes = 0;
    for (int f = drums_ ? 1 : 0; f < 5; ++f) {
        const scene::TrackWidget* w = sets_[size_t(f)].normal;
        if (!w) continue;
        drawWidget(mr, cache, w, !drums_ ? slotX(f) : drumX_[size_t(f)], 0, f, f);
        ++lanes;
    }
    if (sub) r.device().setViewport(vx, vy, vw, vh);
    viewW_ = vw, viewH_ = vh;
    return lanes;
}


// PropAnim (RB rev 5; RB2 rev 9: render/rb_prop_anim.h) [C data: rev 5 checked against all 120 PropAnims of
// tracksystem.milo, each read to its end]: the object header, the
// RndAnimatable part (its rev, the frame range's end, the rate), then
// keysets: the target's name, its property path (a DataArray: u8 1, u16
// count, u32 line, then per node u32 type and a symbol (5, 0x12) or u32),
// the key type (0 float, 1 colour, 2 object, 3 bool), 4 x type bytes, the
// keys (float: value, frame; colour: rgba, frame; object: name, frame;
// bool: u8, frame), then 12 - 4 x type bytes. Colours and objects step
// (the key at or before the frame), floats are linear [I: the
// interpolation field is not identified]. Applied: a Mat's color / alpha
// / diffuse_tex, an object's showing, a ParticleSys' emit_rate (x low, y
// high) and start / end colours (of `fx`'s running copy), a Mat's
// emissive_map / emissive_multiplier; others ignored.
bool RbTrackView::applyPropAnim(const scene::Object& anim, float frame) { return applyPropAnimFx(anim, frame, nullptr); }

bool RbTrackView::applyPropAnimFx(const scene::Object& anim, float frame, FxDir* fx) {
    std::vector<rbprop::KeySet> sets;
    const bool whole = rbprop::parse(anim.record, sets);
    if (static const char* kd = SDL_getenv("GD09_KEYDUMP"); kd && anim.name.find(kd) != std::string::npos) {
        static std::set<std::string> done;
        if (done.insert(anim.name).second)
            for (const rbprop::KeySet& k : sets) {
                std::string ks;
                for (const rbprop::Key& key : k.keys) ks += " " + std::to_string(key.frame) + ":" + std::to_string(key.v[0]) + (k.type == 1 ? "," + std::to_string(key.v[1]) + "," + std::to_string(key.v[2]) + "," + std::to_string(key.v[3]) : "");
                SDL_Log("KEYDUMP %s %s %s/%s type %d interp %d:%s", anim.name.c_str(), k.target.c_str(), k.prop.c_str(), k.sub.c_str(), k.type, int(k.interp), ks.c_str());
            }
    }
    for (const rbprop::KeySet& k : sets) {
        const std::string& prop = k.prop;
        const std::string& sub = k.sub;
        const scene::Object* obj = anim.dir ? anim.dir->resolve(k.target) : nullptr;
        const scene::Mat* mat = obj ? obj->as<scene::Mat>() : nullptr;
        const scene::ParticleSys* ps = obj ? obj->as<scene::ParticleSys>() : nullptr;
        gfx::ParticleSystem* sys = nullptr;
        if (ps && fx)
            if (auto it = fxSystem_.find(ps); it != fxSystem_.end()) sys = it->second;
        if (k.keys.empty()) continue;
        // Step keys: the key at or before the frame (else the first).
        const rbprop::Key* step = &k.keys[0];
        for (const rbprop::Key& key : k.keys)
            if (key.frame <= frame + 1e-3f) step = &key;
        if (k.type == 2) {
            const std::string& pick = step->name;
            if (mat && prop == "diffuse_tex")
                if (const scene::Tex* t = anim.dir->resolve<scene::Tex>(pick)) pose_.matState(mat).tex = t;
            if (mat && prop == "emissive_map") {
                gfx::ScenePose::MatState& st = pose_.matState(mat);
                st.hasEmissiveMap = true;
                st.emissiveTex = pick.empty() ? nullptr : anim.dir->resolve<scene::Tex>(pick);
            }
        } else if (k.type == 1) {
            // Linear between keys when the set interpolates (rb_hud_view's
            // rule, card C16; card C22: success_flasher_deploy.anim fades
            // the deploy flash white 1000 -> black 1049 [C data]).
            // GD09_FLASH_LEGACY=1: step keys.
            std::array<float, 4> out = step->v;
            if (k.interp != 0 && !flashLegacy())
                for (size_t i = 0; i + 1 < k.keys.size(); ++i) {
                    const rbprop::Key &a = k.keys[i], &b = k.keys[i + 1];
                    if (a.frame <= frame && frame < b.frame && b.frame > a.frame) {
                        const float u = (frame - a.frame) / (b.frame - a.frame);
                        for (size_t j = 0; j < 4; ++j) out[j] = a.v[j] + (b.v[j] - a.v[j]) * u;
                    }
                }
            if (mat && prop == "color") {
                gfx::ScenePose::MatState& st = pose_.matState(mat);
                st.hasColor = true;
                st.rgb[0] = out[0], st.rgb[1] = out[1], st.rgb[2] = out[2];
                st.hasAlpha = true;
                st.alpha = out[3];
            } else if (sys) {
                auto& pr = sys->params();
                auto* c = prop == "start_color_high" ? &pr.startColorHigh : prop == "start_color_low" ? &pr.startColorLow
                        : prop == "end_color_high"   ? &pr.endColorHigh   : prop == "end_color_low"   ? &pr.endColorLow : nullptr;
                if (c) *c = out;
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
                // along x with the energy (-0.5 empty .. 0 full) [C data].
                gfx::ScenePose::MatState& st = pose_.matState(mat);
                if (!st.hasXfm) st.texXfm = mat->texXfm;
                st.hasXfm = true;
                // x / y / z the offset; x_scale / y_scale / z_scale the
                // diagonal (card C22: the deploy flash's y_scale 0.9 -> 5
                // over 1000..1030 squeezes track_flash_yellow up the track
                // [C data]); pitch / roll / yaw (0 on every track key) are
                // not applied. Before, every sub wrote the x offset.
                if (sub == "x" || sub == "y" || sub == "z" || flashLegacy()) {
                    const int axis = sub == "y" ? 1 : sub == "z" ? 2 : 0;
                    st.texXfm.pos[size_t(axis)] = out;
                } else if (sub == "x_scale" || sub == "y_scale" || sub == "z_scale") {
                    st.texXfm.rot[sub[0] == 'x' ? 0 : sub[0] == 'y' ? 4 : 8] = out;
                }
            } else if (mat && prop == "emissive_multiplier") {
                gfx::ScenePose::MatState& st = pose_.matState(mat);
                st.hasEmissive = true;
                st.emissiveMultiplier = out;
            } else if (sys && prop == "emit_rate") {
                auto& er = sys->params().emitRate;
                if (sub == "x") er[0] = out;
                else if (sub == "y") er[1] = out;
                else er = {out, out};
            }
        } else if (k.type == 3) {
            if (obj && prop == "showing") pose_.setShowing(obj, step->v[0] != 0);
            if (static const bool lg = SDL_getenv("GD09_FLASHLOG") != nullptr; lg && obj && prop == "showing")
                SDL_Log("FLASHLOG %s frame %.2f %s showing %d", anim.name.c_str(), double(frame), obj->name.c_str(), int(step->v[0] != 0));
        }
    }
    return whole;
}

void RbTrackView::colorSmashers() {
    // gem_smasher.dta set_color [C data]: particle_slot_colors.anim at the
    // colour's index (green 0 .. orange 4), smasher_glow.anim at 20 x it.
    // The guitar's smashers are the slots' colours (slot_colors); the drums'
    // kick (gem_smasher0) orange, the pads red, yellow, blue, green [I: the
    // native caller of set_color is not read].
    static const char* kNames[5] = {"green", "red", "yellow", "blue", "orange"};
    for (const auto& [owner, plate] : track_->root().subdirs) {
        if (!plate || owner != (drums_ ? "smasher_plate_drum" : "smasher_plate_guitar")) continue;
        for (const auto& [o2, d] : plate->subdirs) {
            if (!d || o2.rfind("gem_smasher", 0) != 0 || o2.size() != 12) continue;
            const int slot = o2[11] - '0';
            if (slot < 0 || slot > 4) continue;
            if (const scene::Object* holder = plate->get(o2)) {
                const scene::Xfm wx = pose_.world(holder);
                if (drums_) drumX_[size_t(slot)] = wx.pos[0];
                // RB's gem manager (RB 0x828167F0, at its set-up 0x82816BB0)
                // [C]: each slot's TrackDir slot is its smasher's world (x, z)
                // (0x82251F28), and the euler y of its world matrix (0x8238E000)
                // the slot's roll; a gem's transform is then MakeSecondsXfm
                // (0x822509D8: identity, x = slot x, z = slot z, y = y_per_second
                // x seconds) turned by that roll (0x8238EA48), in the gem add
                // 0x82818B68. The smashers stand on flat_curve.mesh's curve
                // (z -0.0044 x^2, rolled), so the outer gems do too.
                SlotCurve& c = slotCurve_[size_t(slot)];
                c.set = true, c.x = wx.pos[0], c.z = wx.pos[2];
                // The roll alone (RB keeps the euler y, drops x / z).
                const float roll = std::atan2(wx.rot[2], wx.rot[0]);
                c.rot = {std::cos(roll), 0, std::sin(roll), 0, 1, 0, -std::sin(roll), 0, std::cos(roll)};
                static const bool log = SDL_getenv("GD09_GEMCURVE_LOG") != nullptr;
                if (log)
                    SDL_Log("RB track: gem curve %s slot %d smasher x %.3f z %.3f roll %.4f (rot %.4f %.4f %.4f) data slot x %.3f", part_.c_str(),
                            slot, double(c.x), double(c.z), double(roll), double(wx.rot[0]), double(wx.rot[1]), double(wx.rot[2]),
                            double(slotX_[size_t(slot)]));
            }
            std::string color = drums_ ? (slot == 0 ? "orange" : slot == 1 ? "red" : slot == 2 ? "yellow" : slot == 3 ? "blue" : "green") : slotColors_[size_t(slot)];
            int index = 0;
            for (int i = 0; i < 5; ++i)
                if (color == kNames[i]) index = i;
            bool ok = true;
            FxDir* fx = smashFx_[size_t(slot)].dir == d.get() ? &smashFx_[size_t(slot)] : nullptr;
            if (const scene::Object* a = d->get("particle_slot_colors.anim")) ok = applyPropAnimFx(*a, float(index), fx) && ok;
            if (const scene::Object* a = d->get("smasher_glow.anim")) {
                ok = applyPropAnimFx(*a, float(20 * index), fx) && ok;
                animFrame_[a] = float(20 * index);
            }
            if (!ok) SDL_Log("RB track: %s: a PropAnim was not read", o2.c_str());
        }
    }
}

// ---- The track's effects (GD09-045) -----------------------------------------

RbTrackView::FxStats& RbTrackView::fxStats() {
    static FxStats s;
    return s;
}

namespace {
constexpr float kFxFps = 30;  // the triggers' anims: rate 0 (k30_fps) [C data]; every rate taken as 30 [I]

bool isPropAnim(const scene::Object* o) { return o && o->cls == "PropAnim"; }

// The object list of a header property (systems (a b c)) [C data].
std::vector<std::string> headerList(const scene::Object& o, const char* key) {
    std::vector<std::string> out;
    if (!o.header.hasProps) return out;
    // The property array is key, value, key, value ... [C data].
    const auto& c = o.header.props.children;
    for (size_t i = 0; i + 1 < c.size(); ++i)
        if (c[i].str == key)
            for (const scene::DataNode& n : c[i + 1].children)
                if (!n.str.empty()) out.push_back(n.str);
    return out;
}

// A PropAnim's frame range end (its RndAnimatable part) [C data].
float propAnimEnd(const scene::Object& a) {
    std::vector<rbprop::KeySet> sets;
    float end = 0;
    rbprop::parse(a.record, sets, &end);
    return std::isfinite(end) ? end : 0.0f;
}
}  // namespace

void RbTrackView::loadFx() {
    fxSystem_.clear();
    // Each smasher's directory: its particle systems as one running copy
    // [I: RB's smasher_plate collect_drawables moves same-named systems
    // into one shared by the plate; a copy per smasher draws the same].
    for (const auto& [owner, plate] : track_->root().subdirs) {
        if (!plate || owner != (drums_ ? "smasher_plate_drum" : "smasher_plate_guitar")) continue;
        if (const scene::Object* holder = track_->root().get(owner)) pose_.setDirBase(plate.get(), holder);
        for (const auto& [o2, d] : plate->subdirs) {
            if (!d || o2.rfind("gem_smasher", 0) != 0 || o2.size() != 12) continue;
            const int slot = o2[11] - '0';
            if (slot < 0 || slot > 4) continue;
            if (const scene::Object* holder = plate->get(o2)) pose_.setDirBase(d.get(), holder);
            FxDir& fx = smashFx_[size_t(slot)];
            fx.dir = d.get();
            for (const auto& o : d->objects)
                if (o->as<scene::ParticleSys>() || o->as<scene::ParticleSysAnim>()) fx.parts.add(o.get(), uint32_t(17 + slot * 101));
        }
    }
    trackFx_.dir = &track_->root();
    // RB2's meters (card C6): the inline streak_meter / band_power_meter
    // under their objects' transforms, each with its particle systems.
    streakFx_ = FxDir{}, powerFx_ = FxDir{};
    for (const auto& [owner, d] : track_->root().subdirs) {
        FxDir* fx = owner == "streak_meter" ? &streakFx_ : owner == "band_power_meter" ? &powerFx_ : nullptr;
        if (!fx || !d) continue;
        fx->dir = d.get();
        if (const scene::Object* holder = track_->root().get(owner)) pose_.setDirBase(d.get(), holder);
        for (const auto& o : d->objects)
            if (o->as<scene::ParticleSys>() || o->as<scene::ParticleSysAnim>()) fx->parts.add(o.get(), owner == "streak_meter" ? 401u : 409u);
        if (SDL_getenv("GD09_METERLOG")) {
            for (const auto& o : d->objects)
                if (auto* ta = o->as<scene::TransAnim>()) {
                    std::string k;
                    for (const auto& x : ta->transKeys) k += " T" + std::to_string(x.frame) + ":" + std::to_string(x.v[0]) + "," + std::to_string(x.v[1]) + "," + std::to_string(x.v[2]);
                    for (const auto& x : ta->scaleKeys) k += " S" + std::to_string(x.frame) + ":" + std::to_string(x.v[0]) + "," + std::to_string(x.v[1]) + "," + std::to_string(x.v[2]);
                    for (const auto& x : ta->rotKeys) k += " R" + std::to_string(x.frame);
                    SDL_Log("RB track meters: %s %s -> %s keys owner '%s':%s", owner.c_str(), ta->name.c_str(), ta->trans.c_str(), ta->keysOwner.c_str(), k.c_str());
                }
            std::string l;
            for (const scene::Object* c : gfx::dirDrawList(*d)) l += " " + c->name;
            SDL_Log("RB track meters: %s draws%s", owner.c_str(), l.c_str());
            for (const auto& o : d->objects)
                if (auto* g = o->as<scene::Group>()) {
                    std::string m;
                    for (const std::string& n : g->objects) m += " " + n;
                    SDL_Log("RB track meters:   %s:%s", g->name.c_str(), m.c_str());
                }
        }
    }
    for (const char* n : {"spotlight_draw.grp", "spotlight_FX.grp"})
        if (const scene::Object* o = obj(n)) trackFx_.parts.add(o, 977);
    for (FxDir* fx : {&smashFx_[0], &smashFx_[1], &smashFx_[2], &smashFx_[3], &smashFx_[4], &trackFx_})
        for (gfx::ParticleSystem& s : fx->parts.systems()) fxSystem_[&s.def()] = &s;
    // GD09_TRACKLOG: every EventTrigger of the track system (the effects' inventory).
    if (SDL_getenv("GD09_TRACKLOG")) {
        std::function<void(const scene::Directory&, const std::string&, int)> walk = [&](const scene::Directory& d, const std::string& path, int depth) {
            std::string l;
            for (const auto& o : d.objects)
                if (o->as<scene::EventTrigger>()) l += " " + o->name;
            if (!l.empty()) SDL_Log("RB track triggers %s:%s", path.c_str(), l.c_str());
            if (depth < 4)
                for (const auto& [owner, sd] : d.subdirs)
                    if (sd && !(owner.rfind("gem_smasher", 0) == 0 && owner != "gem_smasher0")) walk(*sd, path + "/" + owner, depth + 1);
        };
        walk(track_->root(), track_->root().name, 0);
    }
    if (SDL_getenv("GD09_TRACKLOG"))
        for (FxDir* fx : {&smashFx_[0], &trackFx_})
            for (gfx::ParticleSystem& s : fx->parts.systems()) {
                const scene::ParticleSys& d = s.def();
                SDL_Log("RB track fx: %s life %.1f..%.1f emit %.1f..%.1f size %.1f..%.1f max %d burst %d frame_drive %d mat %s type %d grow %.2f shrink %.2f persp %d area %d aspect %.2f stretch %.2f", d.name.c_str(), double(d.life[0]),
                        double(d.life[1]), double(d.emitRate[0]), double(d.emitRate[1]), double(d.startSize[0]), double(d.startSize[1]), d.maxParticles,
                        d.maxBurst, int(d.frameDrive), d.mat.c_str(), d.type, double(d.growRatio), double(d.shrinkRatio), int(d.perspective), int(d.constantArea), double(d.screenAspect), double(d.stretchScale));
            }
}

// The smashers' reset (gem_smasher.dta reset: set_color, reset.trig) and
// the track's deploy look put away [C data; I: the track's own reset.trig
// is not played, its intro is RbTrackView's].
void RbTrackView::fxReset(FxDir& fx) {
    fx.tasks.clear();
    fx.parts.reset();
    fx.burning = fx.glowing = false;
    if (&fx == &trackFx_) {
        for (const char* n : {"spotlight_draw.grp", "now_bar_rising_sun_draw.grp"})
            if (const scene::Object* o = obj(n)) pose_.setShowing(o, false);
        return;
    }
    fxTrigger(fx, "reset.trig", 0);
}

bool RbTrackView::fxTrigger(FxDir& fx, const std::string& name, float nowMs) {
    const scene::Object* o = fx.dir ? fx.dir->get(name) : nullptr;
    const scene::EventTrigger* t = o ? o->as<scene::EventTrigger>() : nullptr;
    if (!t) return false;
    fxTrigger(fx, *t, nowMs);
    return true;
}

// EventTrigger::Trigger [C data: the record; I: the order of its parts]:
// its anims (with their filter: range / loop / dest, period or scale,
// delay), shows, hides, the type's trigger (particle_trigger: each
// launcher's launch_particles; part_launcher: each system's launch_part),
// and the proxy calls' events (gem_smasher's hit.trig fires break.trig).
// Development aid (GD09_KEYDUMP=<trigger anim>): a trigger anim's members and keys.
static void keyDump(const scene::Object* o, int depth) {
    if (!o || depth > 4) return;
    std::string ks;
    auto k3 = [&](const char* what, const std::vector<scene::Key<3>>& keys) {
        ks += std::string(" ") + what;
        for (const auto& k : keys) ks += " " + std::to_string(k.frame) + ":" + std::to_string(k.v[0]) + "," + std::to_string(k.v[1]) + "," + std::to_string(k.v[2]);
    };
    if (auto* ta = o->as<scene::TransAnim>()) {
        const scene::TransAnim* src = ta;
        if (!ta->keysOwner.empty() && ta->keysOwner != ta->name && ta->dir)
            if (auto* ow = ta->dir->resolve<scene::TransAnim>(ta->keysOwner)) src = ow;
        ks = " rate " + std::to_string(ta->anim.rate) + " trans " + ta->trans;
        k3("pos", src->transKeys), k3("scale", src->scaleKeys);
    } else if (auto* ma = o->as<scene::MatAnim>()) {
        const scene::MatAnim* src = ma;
        if (!ma->keysOwner.empty() && ma->keysOwner != ma->name && ma->dir)
            if (auto* ow = ma->dir->resolve<scene::MatAnim>(ma->keysOwner)) src = ow;
        ks = " rate " + std::to_string(ma->anim.rate) + " mat " + ma->mat;
        k3("uvpos", src->transKeys), k3("uvscale", src->scaleKeys), k3("uvrot", src->rotKeys);
        ks += " color";
        for (const auto& k : src->colorKeys) ks += " " + std::to_string(k.frame) + ":" + std::to_string(k.v[0]) + "," + std::to_string(k.v[3]);
        ks += " alpha";
        for (const auto& k : src->alphaKeys) ks += " " + std::to_string(k.frame) + ":" + std::to_string(k.v[0]);
    }
    SDL_Log("KEYDUMP %*s%s %s%s", depth * 2, "", o->name.c_str(), o->cls.c_str(), ks.substr(0, 700).c_str());
    if (auto* g = o->as<scene::Group>())
        for (const std::string& n : g->objects)
            if (const scene::Object* c = g->dir ? g->dir->resolve(n) : nullptr; c && c != o) keyDump(c, depth + 1);
}

void RbTrackView::fxTrigger(FxDir& fx, const scene::EventTrigger& t, float nowMs) {
    const scene::Directory* d = t.dir ? t.dir : fx.dir;
    if (!d) return;
    static const bool log = SDL_getenv("GD09_FXLOG") != nullptr;
    if (log)
        SDL_Log("RB track fx: %.0f ms %s %s (type %s, %d anims, %d shows, %d hides, %d proxy)", double(nowMs), d->name.c_str(), t.name.c_str(),
                t.header.type.c_str(), int(t.anims.size()), int(t.shows.size()), int(t.hideDelays.size()), int(t.proxyEvents.size()));
    for (const auto& a : t.anims) {
        const scene::Object* anim = a.anim.empty() ? nullptr : d->resolve(a.anim);
        if (!anim) continue;
        if (static const char* kd = SDL_getenv("GD09_KEYDUMP"); kd && a.anim.find(kd) != std::string::npos) keyDump(anim, 0);
        if (static const char* skip = SDL_getenv("GD09_FXSKIP"); skip && a.anim.find(skip) != std::string::npos) continue;  // development aid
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
        const float scale = a.enable && a.period > 0 ? (len > 0 ? len / (a.period * kFxFps) : 1.0f) : (a.scale != 0 ? std::fabs(a.scale) : 1.0f);
        // The entry's rate (GD09-070): star_deploy.trig's track_streak_glow.mnm
        // loops 1000..1480 at k480_fpb (a beat), not 16 s at 30 a second.
        if (log)
            SDL_Log("RB track fx:   anim %s %.1f..%.1f type %d scale %.3f period %.3f rate %d delay %.3f", a.anim.c_str(), double(from), double(to), type, double(scale), double(a.period), int(a.rate), double(a.delay));
        fxAnimate(fx, anim, from, to, type, scale, nowMs + std::max(0.0f, a.delay) * 1000.0f,
                  a.period > 0 || gfx::highwayLegacy() ? gfx::k30Fps : int(a.rate));
    }
    for (const auto& s : t.shows)
        if (const scene::Object* o = d->resolve(s)) pose_.setShowing(o, true);
    for (const auto& [name, delay] : t.hideDelays)
        if (const scene::Object* o = d->resolve(name)) {
            if (delay <= 0) pose_.setShowing(o, false);
            else fxAnimate(fx, o, 0, 0, 2, 1, nowMs + delay * 1000.0f);  // a hide later (type 2)
        }
    if (t.header.type == "particle_trigger") {
        for (const std::string& n : headerList(t, "systems"))
            if (const scene::Object* l = d->resolve(n)) fxLaunch(fx, l);
    } else if (t.header.type == "part_launcher") {
        // rnd_objects.dta part_launcher: {$elem launch_part} on each system:
        // one burst (max_burst, at least 1) [I: launch_part's count].
        for (const std::string& n : headerList(t, "systems"))
            if (auto it = fxSystem_.find(d->resolve<scene::ParticleSys>(n)); it != fxSystem_.end()) {
                fxLaunchXfm(*it->first, *it->second);
                fxLaunchedNow_ += it->second->launch(std::max(1, it->first->maxBurst));
            }
    }
    for (const std::string& e : t.proxyEvents)
        if (const scene::Object* o = !e.empty() ? d->get(e) : nullptr)
            if (auto* next = o->as<scene::EventTrigger>(); next && next != &t) fxTrigger(fx, *next, nowMs);
}

void RbTrackView::fxAnimate(FxDir& fx, const scene::Object* anim, float from, float to, int type, float scale, float startMs, int rate) {
    fx.tasks.erase(std::remove_if(fx.tasks.begin(), fx.tasks.end(), [&](const AnimTask& k) { return k.anim == anim && k.type != 2; }), fx.tasks.end());
    AnimTask k;
    k.anim = anim, k.from = from, k.to = to, k.type = type, k.scale = scale, k.t0 = startMs, k.rate = rate;
    fx.tasks.push_back(k);
    if (type != 2 && startMs <= lastFxMs_ + 0.5f) fxSetFrame(fx, anim, from);  // the first frame now
}

// RndAnimatable::SetFrame through the view: a Group's members one by one
// (a PropAnim among them is read here; ScenePose plays the others).
void RbTrackView::fxSetFrame(FxDir& fx, const scene::Object* anim, float frame) {
    if (!anim) return;
    if (static const char* skip = SDL_getenv("GD09_FXSKIP"); skip && anim->name.find(skip) != std::string::npos) return;  // development aid
    animFrame_[anim] = frame;
    if (isPropAnim(anim)) {
        applyPropAnimFx(*anim, frame, &fx);
    } else if (auto* g = anim->as<scene::Group>()) {
        for (const std::string& n : g->objects)
            if (const scene::Object* o = g->dir ? g->dir->resolve(n) : nullptr; o && o != g)
                if (isPropAnim(o) || o->as<scene::Group>() || o->as<scene::TransAnim>() || o->as<scene::MatAnim>() || o->as<scene::AnimFilter>() ||
                    o->as<scene::ParticleSysAnim>() || o->as<scene::MeshAnim>())
                    fxSetFrame(fx, o, frame);
    } else {
        pose_.setFrame(anim, frame);
    }
}

// BandMeshLauncher (rev 1) particle_launcher's launch_particles
// [C data: the record after its header: the part, the trans, num_parts,
// then use_life / life, use_speed / speed, use_size / size,
// use_delta_size / delta_size, use + colour + alpha for the start, mid and
// end colours, use_emit_direction + pitch / yaw ranges; band_objects.dta
// names them]: num_parts particles of the part with those values in place
// of its ranges [I: the mid colour and the emit direction are not applied;
// launch_particles' native is not read]. gem_smasher.dta
// set_launcher_color makes radial_debris / broken_glass_* take the part's
// own high colours.
// A launch starts its particles where the system is now (RndParticleSys
// launches at its current world transform [I: as the emission]), after the
// trigger's own anims took their first frame (card C22: star_deploy.trig's
// spotlight_FX.grp brings spotlight_flare_*.tnm from y 300, where the last
// phrase's frame 65 left them, to y -30 at frame 1000, then launches the
// flares, which fly up the whole track at 25 a frame (the original's
// whole-track yellow flash); the copy's transform was the last update's,
// so the flares started at the far end, off the track).
// GD09_FLASH_LEGACY=1: the last update's transform.
void RbTrackView::fxLaunchXfm(const scene::ParticleSys& def, gfx::ParticleSystem& sys) {
    if (flashLegacy()) return;
    const scene::Xfm world = pose_.world(&def);
    scene::Xfm parent = world;
    if (!def.relativeParent.empty() && def.relativeParent != def.name && def.dir)
        if (const scene::Object* p = def.dir->resolve(def.relativeParent); p && gfx::transOf(p)) parent = pose_.world(p);
    sys.setTransform(world, parent);
}

int RbTrackView::fxLaunch(FxDir& fx, const scene::Object* launcher) {
    const Bytes& r = launcher->record;
    auto u32at = [&](size_t at) { return at + 4 <= r.size() ? uint32_t(r[at]) << 24 | uint32_t(r[at + 1]) << 16 | uint32_t(r[at + 2]) << 8 | r[at + 3] : 0u; };
    auto f32at = [&](size_t at) {
        const uint32_t b = u32at(at);
        float f;
        std::memcpy(&f, &b, 4);
        return f;
    };
    // The part's name: the first string ending ".part".
    size_t p = 0;
    std::string part;
    for (size_t i = 8; i + 4 < r.size(); ++i) {
        const uint32_t n = u32at(i);
        if (n < 6 || n > 64 || i + 4 + n > r.size()) continue;
        const std::string s(reinterpret_cast<const char*>(r.data() + i + 4), n);
        if (s.size() > 5 && s.compare(s.size() - 5, 5, ".part") == 0) {
            part = s, p = i + 4 + n;
            break;
        }
    }
    if (part.empty() || !fx.dir) return 0;
    const scene::ParticleSys* def = launcher->dir ? launcher->dir->resolve<scene::ParticleSys>(part) : nullptr;
    auto it = fxSystem_.find(def);
    if (it == fxSystem_.end()) return 0;
    gfx::ParticleSystem& sys = *it->second;
    p += 4 + u32at(p);  // the trans
    const int num = int(std::min(u32at(p), 256u));
    p += 4;
    const gfx::ParticleSystem::Params saved = sys.params();
    gfx::ParticleSystem::Params& pr = sys.params();
    auto opt = [&](std::array<float, 2>& range) {
        if (p + 5 > r.size()) return;
        if (r[p]) range = {f32at(p + 1), f32at(p + 1)};
        p += 5;
    };
    opt(pr.life), opt(pr.speed), opt(pr.startSize), opt(pr.deltaSize);
    const std::string& ln = launcher->name;
    const bool partColors = ln.rfind("radial_debris", 0) == 0 || ln.rfind("broken_glass", 0) == 0;
    for (int c = 0; c < 3 && p + 17 <= r.size(); ++c, p += 17) {
        if (!r[p] || c == 1) continue;  // unused; the mid colour [I]
        std::array<float, 4> v{f32at(p + 1), f32at(p + 5), f32at(p + 9), f32at(p + 13)};
        if (partColors) v = c == 0 ? saved.startColorHigh : saved.endColorHigh;
        if (c == 0) pr.startColorLow = pr.startColorHigh = v;
        else pr.endColorLow = pr.endColorHigh = v;
    }
    fxLaunchXfm(*def, sys);
    const int n = sys.launch(num);
    if (static const bool log = SDL_getenv("GD09_FXLOG") != nullptr; log)
        SDL_Log("RB track fx: %s launches %d of %d %s (life %.1f size %.1f), %d alive; at %.2f %.2f %.2f, x axis %.2f %.2f %.2f, rel %.1f", ln.c_str(), n, num, part.c_str(), double(pr.life[0]), double(pr.startSize[0]), sys.count(),
                double(pose_.world(def).pos[0]), double(pose_.world(def).pos[1]), double(pose_.world(def).pos[2]), double(pose_.world(def).rot[0]), double(pose_.world(def).rot[1]), double(pose_.world(def).rot[2]), double(def->relativeMotion));
    sys.params() = saved;
    fxLaunchedNow_ += n;
    return n;
}

// The player's changes this frame, as RB's natives send them [I: which
// native sends each; the scripts are C data]: a gem struck: hit (hit_bonus
// while Overdrive is deployed) on its smashers, and the last gem of an
// intact Overdrive phrase: combo (spotlight_phrase_success.trig) on them
// and gem_track's spotlight_phrase_success; a gem let pass: miss; a
// sustain held: burn, let go: stop_burn; a fret held: set_glow TRUE
// (smasher_glow.anim at base_frame + 19), released: set_glow FALSE (to
// base_frame); Overdrive deployed: gem_track deploy (star_deploy.trig),
// over: stop_deploy (star_stop_deploy.trig).
void RbTrackView::fxEvents(const PlayerView& player, float nowMs) {
    FxStats& st = fxStats();
    if (hitsPending_ && (nowMs - hitsPendingMs_ > 100.0f || nowMs < hitsPendingMs_)) st.hitsUnseen += hitsPending_, hitsPending_ = 0;
    const Chart* chart = player.chart;
    if (chart != seenChart_ || !chart || gemSeen_.size() != chart->gems.size()) {
        seenChart_ = chart;
        gemSeen_.assign(chart ? chart->gems.size() : 0, 0);
        phraseLast_.clear();
        for (size_t i = 0; chart && i < chart->gems.size(); ++i)
            if (const int ph = chart->gems[i].phrase; ph >= 0) {
                if (size_t(ph) >= phraseLast_.size()) phraseLast_.resize(size_t(ph) + 1, -1);
                phraseLast_[size_t(ph)] = int(i);
            }
    }
    auto slotsOf = [&](uint32_t bits) {
        uint32_t s = 0;
        for (int b = 0; b < 5; ++b)
            if (bits & (1u << b)) s |= 1u << player.laneOfBit[size_t(b)];
        return s;
    };
    if (chart) {
        const auto& gems = chart->gems;
        auto first = std::lower_bound(gems.begin(), gems.end(), nowMs - 1000.0f, [](const Gem& g, float v) { return g.ms < v; });
        for (auto it = first; it != gems.end() && it->ms < nowMs + 400.0f; ++it) {
            const int i = int(it - gems.begin());
            uint8_t& seen = gemSeen_[size_t(i)];
            const bool struck = player.struck ? player.struck(i) : player.hit && player.hit(i);
            if (struck && !(seen & 1)) {
                seen |= 1;
                const uint32_t slots = slotsOf(it->frets);
                const bool combo = it->phrase >= 0 && size_t(it->phrase) < phraseLast_.size() && phraseLast_[size_t(it->phrase)] == i &&
                                   (!player.phraseIntact || player.phraseIntact(it->phrase));
                fxLaunchedNow_ = 0;
                // C38 (GAP-061): a white gem of an intact Overdrive phrase
                // bursts white (gem_smasher.dta hit_bonus: hit_bonus.trig),
                // as in the original (bass 59.0 s); the port flashed the
                // lane's colour [I: the native's pick, from the original's
                // frames]. GD09_HITBONUS_LEGACY=1: only while deployed.
                static const bool bonusLegacy = SDL_getenv("GD09_HITBONUS_LEGACY") != nullptr;
                const bool phraseGem = !bonusLegacy && it->phrase >= 0 && (!player.phraseIntact || player.phraseIntact(it->phrase));
                for (int s = 0; s < 5; ++s)
                    if (slots & (1u << s)) {
                        if (!fxTrigger(smashFx_[size_t(s)], player.overdriveActive || phraseGem ? "hit_bonus.trig" : "hit.trig", nowMs)) fxTrigger(smashFx_[size_t(s)], "hit.trig", nowMs);
                        if (combo) fxTrigger(smashFx_[size_t(s)], "spotlight_phrase_success.trig", nowMs);
                    }
                ++st.hits;
                if (fxLaunchedNow_ == 0) ++st.hitsNoFx;
                if (!hitsPending_) hitsPendingMs_ = nowMs;
                ++hitsPending_;
                if (combo) fxTrigger(trackFx_, "spotlight_phrase_success.trig", nowMs), ++st.phrases;
                // A kick struck: gem_track.dta kick_hit {kick_drummer.trig
                // trigger}, the drum track's bounce (kick_neighbor.tnm ...)
                // [C data]; the port never sent it (GD09-100).
                // A note hit in a solo: gem_track.dta solo_note ($in_slot):
                // its smasher's hit_fill, the track's solo_hit.trig [C data;
                // I: the native sends it for every gem hit in a solo].
                if (player.soloActive && !SDL_getenv("GD09_TRACKFX_LEGACY")) {
                    for (int s = 0; s < 5; ++s)
                        if (slots & (1u << s)) fxTrigger(smashFx_[size_t(s)], "hit_fill.trig", nowMs);
                    if (fxTrigger(trackFx_, "solo_hit.trig", nowMs)) ++st.soloNotes;
                }
                if (drums_ && (slots & 1u) && !SDL_getenv("GD09_KICK_LEGACY")) {  // the kick's slot 0
                    ++st.kicks;
                    if (fxTrigger(trackFx_, "kick_drummer.trig", nowMs)) ++st.kickTriggers;
                }
            }
            const bool missed = !struck && player.missed && player.missed(i);
            if (missed && !(seen & 2)) {
                seen |= 2;
                const uint32_t slots = slotsOf(it->frets);
                for (int s = 0; s < 5; ++s)
                    if (slots & (1u << s)) {
                        fxTrigger(smashFx_[size_t(s)], "miss.trig", nowMs);
                        if (smashFx_[size_t(s)].burning) fxTrigger(smashFx_[size_t(s)], "stop_burn.trig", nowMs), smashFx_[size_t(s)].burning = false;
                    }
                ++st.misses;
            }
        }
        // The sustain held: burn on its smashers.
        const int held = player.heldGem >= 0 && size_t(player.heldGem) < gems.size() ? player.heldGem : -1;
        if (held != lastHeld_) {
            if (lastHeld_ >= 0 && size_t(lastHeld_) < gems.size()) {
                const uint32_t slots = slotsOf(gems[size_t(lastHeld_)].frets);
                for (int s = 0; s < 5; ++s)
                    if ((slots & (1u << s)) && smashFx_[size_t(s)].burning)
                        fxTrigger(smashFx_[size_t(s)], "stop_burn.trig", nowMs), smashFx_[size_t(s)].burning = false;
            }
            if (held >= 0) {
                const uint32_t slots = slotsOf(gems[size_t(held)].frets);
                for (int s = 0; s < 5; ++s)
                    if (slots & (1u << s)) {
                        FxDir& fx = smashFx_[size_t(s)];
                        if (!fxTrigger(fx, player.overdriveActive ? "burn_bonus.trig" : "burn.trig", nowMs)) fxTrigger(fx, "burn.trig", nowMs);
                        fx.burning = true;
                    }
                ++st.burns;
            }
            lastHeld_ = held;
        }
    }
    // The frets held: their smashers glow.
    const uint32_t heldSlots = drums_ ? 0u : slotsOf(player.heldFrets);
    static const char* kNames[5] = {"green", "red", "yellow", "blue", "orange"};
    for (int s = 0; s < 5; ++s) {
        const bool on = (heldSlots >> s) & 1, was = (lastHeldSlots_ >> s) & 1;
        if (on == was) continue;
        FxDir& fx = smashFx_[size_t(s)];
        const scene::Object* glow = fx.dir ? fx.dir->get("smasher_glow.anim") : nullptr;
        if (!glow) continue;
        int index = 0;
        for (int i = 0; i < 5; ++i)
            if (slotColors_[size_t(s)] == kNames[i]) index = i;
        const float base = float(20 * index);
        if (on) fxAnimate(fx, glow, base + 19, base + 19, 0, 1, nowMs), ++st.glows;
        else fxAnimate(fx, glow, animFrame_.count(glow) ? animFrame_[glow] : base + 19, base, 0, 1, nowMs);
        fx.glowing = on;
    }
    lastHeldSlots_ = heldSlots;
    // A solo section (player.dta solo_start / solo_end): the track's
    // guitar_solo_start.trig / guitar_solo_stop.trig [C data]; the port fired
    // neither (GD09-096).
    if (player.soloActive != wasSolo_ && !SDL_getenv("GD09_TRACKFX_LEGACY")) {
        wasSolo_ = player.soloActive;
        if (fxTrigger(trackFx_, wasSolo_ ? "guitar_solo_start.trig" : "guitar_solo_stop.trig", nowMs)) ++(wasSolo_ ? st.soloStarts : st.soloStops);
    }
    // The song failed: the band track's game_lost fires its retract_trig
    // (band_objects.dta COMMON_BANDTRACK_EDITOR: retract_trig; the gem
    // track's retract.trig) [C data]. The original's track goes dark and
    // drops off the bottom within ~0.6 s of the fail, leaving the TV static
    // (fail run, song 17.86..18.5 s); the port kept scrolling gems (GAP-035).
    // Audit 3 B1: at [end] every gem track's win retract (win_retract.trig:
    // the flame glow under the strikeline, gold lane lines, folded away in
    // ~0.5 s); without one in the track, retract.trig. GD09_WINRETRACT_LEGACY=1: none.
    if (player.won && !player.failed && !retracted_ && !SDL_getenv("GD09_WINRETRACT_LEGACY")) {
        retracted_ = true;
        if (!fxTrigger(trackFx_, "win_retract.trig", nowMs)) fxTrigger(trackFx_, "retract.trig", nowMs);
        if (SDL_getenv("GD09_SHOTLOG")) SDL_Log("RB track %s: win retract at %.0f", part_.c_str(), double(nowMs));
    }
    if (player.failed && !retracted_ && !SDL_getenv("GD09_RETRACT_LEGACY")) {
        retracted_ = true;
        fxTrigger(trackFx_, "retract.trig", nowMs);
        // C38 (GAP-057): the failed player's track leaves its warning red
        // as it drops (the original's dropping track is dark, 47/29/24 mid
        // track; the port's stayed red, 64/27/22) [I: the original's frames].
        // GD09_FAILRED_LEGACY=1: red.
        static const bool redLegacy = SDL_getenv("GD09_FAILRED_LEGACY") != nullptr;
        if (!redLegacy && meterSeen_.warning == 1) {
            fxTrigger(trackFx_, "indv_player_warning_off.trig", nowMs);
            meterSeen_.warning = 0;
        }
    }
    // The bass's super streak: track_handlers.dta set_streak calls
    // super_streak TRUE as the multiplier reaches 5 (the bass's 5x / 6x),
    // streak_broken super_streak FALSE; gem_track.dta super_streak fires
    // BassSuperStreak_ON / _OFF.trig on the bass's track [C data].
    if (part_ == "bass" && !SDL_getenv("GD09_TRACKFX_LEGACY")) {
        const bool on = player.baseMultiplier >= 5;
        if (on != superStreak_) {
            superStreak_ = on;
            if (fxTrigger(trackFx_, on ? "BassSuperStreak_ON.trig" : "BassSuperStreak_OFF.trig", nowMs) && on) ++st.superStreaks;
        }
    }
    // Overdrive deployed / over.
    if (player.overdriveActive != wasOd_) {
        wasOd_ = player.overdriveActive;
        if (wasOd_) {
            fxLaunchedNow_ = 0;
            const bool fired = fxTrigger(trackFx_, "star_deploy.trig", nowMs);
            ++st.deploys;
            const scene::Object* sd = obj("spotlight_draw.grp");
            if (!fired || !sd || !pose_.showing(sd) || fxLaunchedNow_ == 0) ++st.deploysNoFx;
        } else {
            fxTrigger(trackFx_, "star_stop_deploy.trig", nowMs);
        }
    }
}

// ---- RB2's meters on the track (card C6) -----------------------------------

namespace {
std::map<std::string, RbTrackView::MeterState>& meterStore() {
    static std::map<std::string, RbTrackView::MeterState> m;
    return m;
}
}  // namespace

void RbTrackView::setMeterState(const std::string& part, const MeterState& m) { meterStore()[part] = m; }

// The meters driven as their scripts drive them [C data]:
// band_power_meter.dta set_energy: extend_anim.grp (band_meter_fill.anim)
// at the energy; the state none / ready / deploying fires be_filling /
// be_ready / be_deploying (stop_deploy puts extend_anim.grp back at the
// energy). streak_meter.dta set_multiplier: on_build_streak (show_blue.trig
// past max_multiplier: the bass's super streak); multiplier_changed with
// the total: multi-meter_anim.tnm (2: animate 0..8; 5, 6: frame 8; 10:
// frame 10; 12: frame 9), multiplier.txt "Nx" shown over 1, new_streak.trig;
// set_pct: meter_wipe.mnm at the share. StreakMeterDir star_deploy /
// star_deploy_stop with the Overdrive. [I: ready at half the meter
// (scoring.dtb's deploy minimum), be_ready at once (RB waits for the next
// beat), the wipe's share ten gems a multiplier (RB1's rule), the streak
// broken: end_streak.trig (on_break_streak's broken_glow.trig is not in
// RB2's meter).]
void RbTrackView::meterEvents(float nowMs) {
    auto it = meterStore().find(part_);
    const MeterState m = it != meterStore().end() ? it->second : MeterState{};
    meterShown_.streakMeter = streakFx_.dir != nullptr, meterShown_.powerMeter = powerFx_.dir != nullptr;
    if (!m.valid) return;
    if (static const bool log = SDL_getenv("GD09_METERLOG") != nullptr; log) {
        static float next = -1e30f;
        if (nowMs >= next || nowMs < next - 10000) {
            next = nowMs + 2000;
            SDL_Log("RB track meters: %.0f ms %s streak %d mult %d total %d energy %.2f deploying %d", double(nowMs), part_.c_str(), m.streak, m.streakMultiplier,
                    m.totalMultiplier, double(m.energy), int(m.deploying));
        }
    }
    MeterSeen& w = meterSeen_;
    // The warning track (card C16): under the crowd's bad_level (0.33,
    // config/scoring.dta crowd) the track turns red, indv_player_warning.trig
    // (warning_track_emissive.anim); back over it, indv_player_warning_off.trig
    // [C data: the triggers and anim; I: the level RB's native code tests,
    // from the captures: red at ratings 0.02 / 0.16 / 0.31, black at 0.5].
    if (m.rating >= 0 && !(retracted_ && !SDL_getenv("GD09_FAILRED_LEGACY"))) {
        const int warn = m.rating < 0.33f ? 1 : 0;
        if (warn != w.warning) {
            if (warn || w.warning >= 0) fxTrigger(trackFx_, warn ? "indv_player_warning.trig" : "indv_player_warning_off.trig", nowMs);
            w.warning = warn;
        }
    }
    if (powerFx_.dir) {
        const scene::Object* extend = powerFx_.dir->get("extend_anim.grp");
        if (w.energy >= 0 && m.energy - w.energy > 0.1f && !m.deploying) fxTrigger(powerFx_, "spotlight_phrase_success.trig", nowMs);
        if (m.energy != w.energy) fxSetFrame(powerFx_, extend, m.energy), w.energy = m.energy;
        const int st = m.deploying ? 2 : m.energy >= 0.5f ? 1 : 0;
        if (st != w.state) {
            fxTrigger(powerFx_, st == 2 ? "be_deploying.trig" : st == 1 ? "be_ready.trig" : "be_filling.trig", nowMs);
            if (st == 0) fxSetFrame(powerFx_, extend, m.energy);
            if (w.state >= 0 && (st == 2) != (w.state == 2) && streakFx_.dir) fxTrigger(streakFx_, st == 2 ? "star_deploy.trig" : "star_deploy_stop.trig", nowMs);
            w.state = st;
        }
        meterShown_.energy = m.energy;
    }
    if (streakFx_.dir) {
        const int mult = std::max(1, m.streakMultiplier), total = std::max(1, m.totalMultiplier);
        // on_break_streak: broken_glow.trig, hide_blue.trig (streak_meter.dta) [C data].
        if (w.mult > 1 && mult < w.mult) {
            fxTrigger(streakFx_, "end_streak.trig", nowMs);
            fxTrigger(streakFx_, "broken_glow.trig", nowMs);
            fxTrigger(streakFx_, "hide_blue.trig", nowMs);
        }
        // on_build_streak's super streak: show_blue.trig once the streak
        // multiplier reaches the part's max (guitar 4x, bass 6x) [C data:
        // the script; card C16: the original's tag is blue at 4x on the
        // guitar without Overdrive (xref play guitar_019959); before, only
        // over 4 (the bass) turned it blue].
        if (mult != w.mult && mult >= std::max(2, m.maxMultiplier)) fxTrigger(streakFx_, "show_blue.trig", nowMs);
        w.mult = mult;
        if (total != w.total) {
            const scene::Object* mm = streakFx_.dir->get("multi-meter_anim.tnm");
            switch (total) {
            case 2: fxAnimate(streakFx_, mm, 0, 8, 0, 1, nowMs); break;
            case 5: case 6: fxSetFrame(streakFx_, mm, 8); break;
            case 10: fxSetFrame(streakFx_, mm, 10); break;
            case 12: fxSetFrame(streakFx_, mm, 9); break;
            default: break;
            }
            if (const scene::Object* txt = streakFx_.dir->get("multiplier.txt")) {
                pose_.setShowing(txt, total > 1);
                texts_[txt] = std::to_string(total) + "x";
            }
            // Card C6: the Beatles' meter has a BandLabel, multiplier.lbl
            // (streak_multiplier_fmt "%dx"), shown by new_streak.trig and
            // hidden by end_streak / hide_multiplier.trig [C data].
            // GD09_MULTLBL_LEGACY=1: not set (not drawn).
            static const bool lblLegacy = SDL_getenv("GD09_MULTLBL_LEGACY") != nullptr;
            if (const scene::Object* lbl = streakFx_.dir->get("multiplier.lbl"); lbl && !lblLegacy) {
                texts_[lbl] = std::to_string(total) + "x";
                if (total <= 1) pose_.setShowing(lbl, false);
                else if (w.total <= 1) pose_.setShowing(lbl, true);  // new_streak.trig's show (also when it does not fire)
            }
            if (total > 1 && w.total > 0) {
                // The tag's frame before the trigger (card C22): kept below.
                auto had = mm ? animFrame_.find(mm) : animFrame_.end();
                const float tagFrame = had != animFrame_.end() ? had->second : 0.0f;
                const bool tagRunning = mm && std::any_of(streakFx_.tasks.begin(), streakFx_.tasks.end(), [&](const AnimTask& k) { return k.anim == mm; });
                fxTrigger(streakFx_, "new_streak.trig", nowMs);
                // The tag's width (card C20): multi-meter_anim.tnm scales its
                // x from 0 (frame 0) to 1 (frame 10). new_streak.trig plays it
                // 0..10, but the original's one-digit tag stays at frame 8
                // (0.8: 79 px at 4x, 6x and 8x vs 98 px at frame 10 [captures:
                // xref/play guitar_029980, bass_030053, guitar_od_active_*]),
                // the width multiplier_changed gives 5x / 6x; 10x keeps 10,
                // 12x 9 [C data: streak_meter.dta; I: why the trigger's range
                // ends there is not read]. GD09_TAGWIDTH_LEGACY=1: frame 10.
                //
                // Card C22: and the open tag does not close and re-open on a
                // later change: at the Overdrive deploy (4x -> 8x) the
                // original's tag is open (blue, "8x") in its first frame
                // while number.tnm pops the digit (scale 1 -> 2 at frame 5
                // -> 1 at 10: big at +0.1 / +0.2 s, normal at +0.3 s) [captures:
                // xn/run2 41.384..41.685]; before, the tag shrank to 0 and
                // re-opened, the "8" drawn alone on the flash. So the
                // trigger's multi-meter_anim.tnm is undone: the 2x case
                // (multiplier_changed: animate 0..8, the tag opening) runs
                // on, the 5x / 6x / 10x / 12x set_frame width stands, other
                // totals keep the width they had [I: why the trigger's own
                // range does not show is not read]. GD09_TAGREOPEN_LEGACY=1:
                // the tag re-opens 0..8 on every change.
                static const bool legacyTag = SDL_getenv("GD09_TAGWIDTH_LEGACY") != nullptr;
                static const bool legacyReopen = SDL_getenv("GD09_TAGREOPEN_LEGACY") != nullptr;
                if (!legacyTag && mm) {
                    const float width = total == 10 ? 10.0f : total == 12 ? 9.0f : 8.0f;
                    if (legacyReopen || total == 2 || tagRunning || had == animFrame_.end())
                        fxAnimate(streakFx_, mm, total == 2 || legacyReopen || had == animFrame_.end() ? 0.0f : tagFrame, width, 0, 1, nowMs);
                    else {
                        streakFx_.tasks.erase(std::remove_if(streakFx_.tasks.begin(), streakFx_.tasks.end(), [&](const AnimTask& k) { return k.anim == mm; }), streakFx_.tasks.end());
                        fxSetFrame(streakFx_, mm, total == 5 || total == 6 || total == 10 || total == 12 ? width : tagFrame);
                    }
                }
            }
            w.total = total;
        }
        const float wipe = mult >= m.maxMultiplier ? 1.0f : float(m.streak % 10) / 10.0f;
        fxSetFrame(streakFx_, streakFx_.dir->get("meter_wipe.mnm"), wipe);
        // Card C6: the Beatles' glass fill is meter_wipe.anim (meter_wipe.mat's
        // tex_xfm x from -0.5 at frame 0 to 0 at 1: multiplier_meter.tex slides
        // in) [C data]; the share as RB2's wipe [I]. The original's glass is
        // dark with no streak, all teal at 4x [xref 20_song_hellogoodbye_3,
        // 21_autoplay_hellogoodbye_1]. GD09_STREAKWIPE_LEGACY=1: not driven.
        static const bool wipeLegacy = SDL_getenv("GD09_STREAKWIPE_LEGACY") != nullptr;
        if (!wipeLegacy) fxSetFrame(streakFx_, streakFx_.dir->get("meter_wipe.anim"), wipe);
        meterShown_.wipe = wipe;
        meterShown_.multiplier = total > 1 ? std::to_string(total) + "x" : "";
    }
}

// The anims running (30 frames a second of song time) and the particles.
void RbTrackView::fxUpdate(float nowMs) {
    for (FxDir* fx : {&smashFx_[0], &smashFx_[1], &smashFx_[2], &smashFx_[3], &smashFx_[4], &trackFx_, &streakFx_, &powerFx_}) {
        if (!fx->dir) continue;
        for (size_t k = 0; k < fx->tasks.size();) {
            AnimTask t = fx->tasks[k];
            if (nowMs < t.t0) {
                ++k;
                continue;
            }
            if (t.type == 2) {  // a delayed hide
                pose_.setShowing(t.anim, false);
                fx->tasks.erase(fx->tasks.begin() + long(k));
                continue;
            }
            // A loop at one frame a beat (be_ready.trig's sunburst.anim /
            // be_color_pulse.anim: the Overdrive meter's glow) runs on the
            // song's beats: frame 0 on each beat (card C22: the original's
            // rail glow peaks at beat fractions 0.00..0.06 and fades by 0.5,
            // 10 beats of xn/run2 37.0..41.3 s; ours started its loop when
            // the meter reached half, at any phase) [I: RB starts be_ready
            // on the next beat]. GD09_BEATLOOP_LEGACY=1: from the trigger.
            static const bool beatLegacy = SDL_getenv("GD09_BEATLOOP_LEGACY") != nullptr;
            const float t0 = !beatLegacy && t.type == 1 && t.rate == gfx::k1Fpb ? float(beatFloorMs(tempo_, float(t.t0))) : float(t.t0);
            const float run = float(gfx::animFrames(t.rate, t0, nowMs, tempo_)) * t.scale;
            const float len = t.to - t.from;
            bool done = false;
            float f;
            if (t.type == 1 && std::fabs(len) > 1e-4f) {
                f = t.from + std::fmod(run, std::fabs(len)) * (len < 0 ? -1.0f : 1.0f);
            } else if (run >= std::fabs(len)) {
                f = t.to, done = true;
            } else {
                f = t.from + run * (len < 0 ? -1.0f : 1.0f);
            }
            fxSetFrame(*fx, t.anim, f);
            if (done) fx->tasks.erase(fx->tasks.begin() + long(k));
            else ++k;
        }
        const float clock = nowMs * 0.001f * kFxFps;
        fx->parts.sync(pose_);
        fx->parts.setFrame(clock);
        fx->parts.update(pose_, scene::Xfm{}, clock);
    }
}

// The draw group's members the view draws itself, at their place in it
// (static.grp) [C data]: beat_markers.grp's bar widgets, now_bar.grp's
// smasher plate, widgets.grp's tails and gems, smasher_fx.grp's
// after_gems.grp. False: an ordinary group.
bool RbTrackView::drawPart(gfx::MaterialRenderer& mr, gfx::SceneCache& cache, const scene::Group* g, const scene::Environ* env) {
    if (g->name == "beat_markers.grp") {
        drawBeatLines(mr, cache, *curSong_, curNowMs_);
        return true;
    }
    if (g->name == "now_bar.grp") {
        drawSmasherPlate(mr, cache, env);
        return true;
    }
    if (g->name == "widgets.grp") {
        // [I: a gem's tail before the gems, as RB's TrackWidget draws its
        // instances; the order of the two is not read.]
        drawTails(mr, cache, *curPlayer_, curNowMs_), drawLog_.push_back("tails");
        drawGems(mr, cache, *curPlayer_, curNowMs_), drawLog_.push_back("gems");
        return true;
    }
    if (g->name == "smasher_fx.grp") {
        if (static bool once = false; !once && SDL_getenv("GD09_TRACKLOG")) {
            once = true;
            std::string l;
            for (const std::string& n : g->objects) {
                const scene::Object* o = g->dir->resolve(n);
                l += " " + n + (o ? "(" + o->cls + (pose_.showing(o) ? "" : ", hidden") + ")" : "(missing)");
            }
            SDL_Log("RB track: smasher_fx.grp:%s", l.c_str());
        }
        for (const std::string& n : g->objects)
            if (const scene::Object* o = g->dir->resolve(n); o && o != g)
                if (auto* sub = o->as<scene::Group>()) drawGroup(mr, cache, sub, env, 2);
        drawSmasherFx(mr, cache), drawLog_.push_back("effects.grp");
        return true;
    }
    return false;
}

// now_bar.grp's smasher plate after its setup_draworder (smasher_plate.dta,
// run by its reset) [C data]: its draw_order.grp's smasher_plate.mesh, then
// before_gems.grp (collect_groups: each smasher of smasher_list's
// base_bottom.grp, then each one's base_top.grp); after_hide.grp and
// gem_smashers.grp hidden, so the smashers' effects.grp draw only after the
// gems (smasher_fx.grp). Before GD09-070 every smasher drew whole
// (bottom, top, effects) in gem_smashers.grp's order (2 3 1 0 4), the
// effects under the gems and the next smasher.
void RbTrackView::drawSmasherPlate(gfx::MaterialRenderer& mr, gfx::SceneCache& cache, const scene::Environ* env) {
    if (!smasherGroup_ || !smasherGroup_->dir) return;
    const scene::Directory& plate = *smasherGroup_->dir;
    for (const std::string& n : smasherGroup_->objects) {
        const scene::Object* o = plate.resolve(n);
        if (!o || !pose_.showing(o)) continue;
        if (auto* m = o->as<scene::Mesh>()) {
            setEnv(mr, cache, env);
            gfx::drawMesh(mr, cache, *m, gfx::toMat4(pose_.world(m)), &pose_);
            drawLog_.push_back(m->name);
        }
    }
    // smasher_list: the plate's property, else its smashers by name [I].
    std::vector<const scene::Directory*> smashers;
    std::vector<std::string> names;
    if (const scene::Object* holder = track_->root().get(drums_ ? "smasher_plate_drum" : "smasher_plate_guitar")) names = headerList(*holder, "smasher_list");
    if (names.empty() && plate.self) names = headerList(*plate.self, "smasher_list");
    if (names.empty())
        for (int i = 0; i < 5; ++i) names.push_back("gem_smasher" + std::to_string(i));
    for (const std::string& n : names)
        for (const auto& [owner, d] : plate.subdirs)
            if (d && owner == n) smashers.push_back(d.get());
    for (const char* part : {"base_bottom.grp", "base_top.grp"}) {
        for (const scene::Directory* d : smashers)
            if (const scene::Object* o = d->get(part))
                if (auto* g = o->as<scene::Group>()) drawGroup(mr, cache, g, env, 2);
        drawLog_.push_back(part);
    }
}

std::vector<std::string> RbTrackView::expectedDrawOrder() const {
    std::vector<std::string> out;
    const scene::Group* g = get<scene::Group>(drawGroup_);
    if (!g || !g->dir || !pose_.showing(g)) return out;
    for (const std::string& n : g->objects) {
        const scene::Object* o = g->dir->resolve(n);
        if (!o || o == g || !pose_.showing(o) || !(o->as<scene::Mesh>() || o->as<scene::Group>())) continue;
        out.push_back(o->name);
        if (o->name == "now_bar.grp") out.insert(out.end(), {"smasher_plate.mesh", "base_bottom.grp", "base_top.grp"});
        if (o->name == "widgets.grp") out.insert(out.end(), {"tails", "gems"});
        if (o->name == "smasher_fx.grp") out.push_back("effects.grp");
    }
    return out;
}

void RbTrackView::drawLastTails(gfx::Renderer& r, gfx::SceneCache& cache, bool star) {
    if (tailRanges_.empty() || !tailMesh_ || !tails_) return;
    const scene::Mesh* tmpl = tails_->find<scene::Mesh>("tail02.mesh");
    if (!tmpl) return;
    gfx::MaterialRenderer& mr = r.materials();
    frameSet_ = false;
    const gfx::GpuMesh all = tailMesh_->upload(tailVerts_, tailIndices_);
    setEnv(mr, cache, trackEnv_);
    for (const TailRange& t : tailRanges_) {
        if (t.star != star) continue;
        gfx::GpuMesh part = all;
        part.firstIndex = t.firstIndex, part.indexCount = t.indexCount;
        gfx::drawMesh(mr, cache, *tmpl, gfx::Mat4::identity(), &pose_, t.mat, nullptr, &part);
    }
}

// The smashers' effects after the gems (smasher_plate.dta setup_draworder:
// each smasher's effects.grp into after_gems.grp, drawn after the gems).
void RbTrackView::drawSmasherFx(gfx::MaterialRenderer& mr, gfx::SceneCache& cache) {
    drawParticles_ = true;
    const int before = particles_ ? particles_->drawnParticles() : 0;
    for (const FxDir& fx : smashFx_)
        if (const scene::Object* e = fx.dir ? fx.dir->get("effects.grp") : nullptr)
            if (auto* g = e->as<scene::Group>()) drawGroup(mr, cache, g, trackEnv_, 1);
    drawParticles_ = false;
    const int drawn = (particles_ ? particles_->drawnParticles() : 0) - before;
    FxStats& st = fxStats();
    if (drawn > 0) st.fxParticlesDrawn += drawn, st.hitsSeen += hitsPending_, hitsPending_ = 0;
}

void RbTrackView::setEnv(gfx::MaterialRenderer& mr, gfx::SceneCache& cache, const scene::Environ* env) {
    if (env == currentEnv_ && frameSet_) return;
    currentEnv_ = env;
    frameSet_ = true;
    gfx::LightEnv le;
    if (env) le = cache.lightEnv(*env, &pose_);
    if (env && env == fadeEnv_ && configured_) le.fade = true, le.fadeStart = envFadeStart_, le.fadeEnd = envFadeEnd_;  // set_fade
    mr.setFrame(camera_, le, viewW_, viewH_);
}

// The draw group's meshes and sub-groups; the widgets' own meshes (drawn
// per gem) and the effects' directories are not part of it.
void RbTrackView::drawGroup(gfx::MaterialRenderer& mr, gfx::SceneCache& cache, const scene::Group* g, const scene::Environ* env,
                            int depth) {
    if (!g || depth > 8 || !pose_.showing(g) || !g->dir) return;
    if (!g->environment.empty())
        if (auto* e = g->dir->resolve<scene::Environ>(g->environment)) env = e;
    if (depth == 1 && curSong_ && g->dir == &track_->root()) drawLog_.push_back(g->name);
    if (curSong_ && g->dir == &track_->root() && !gfx::highwayLegacy() && drawPart(mr, cache, g, env)) return;
    for (const std::string& n : g->objects) {
        const scene::Object* o = g->dir->resolve(n);
        if (!o || o == g) continue;
        if (depth == 0 && curSong_ && g->dir == &track_->root() && o->as<scene::Mesh>() && pose_.showing(o)) drawLog_.push_back(o->name);
        drawMember(mr, cache, o, g->dir, env, depth);
    }
}

void RbTrackView::drawMember(gfx::MaterialRenderer& mr, gfx::SceneCache& cache, const scene::Object* o, const scene::Directory* dir,
                             const scene::Environ* env, int depth) {
    if (!o || !pose_.showing(o)) return;
    if (auto* m = o->as<scene::Mesh>()) {
        if (static const bool lg = SDL_getenv("GD09_FLASHLOG") != nullptr; lg && m->name.find("styleFX") != std::string::npos) {
            const scene::Mat* mt = m->dir ? m->dir->resolve<scene::Mat>(m->mat) : nullptr;
            const gfx::ScenePose::MatState* ms = mt ? pose_.mat(mt) : nullptr;
            SDL_Log("FLASHLOG draw %s col %.2f %.2f %.2f %.2f xfm %.2f %.2f pos %.2f %.2f", m->name.c_str(), ms && ms->hasColor ? double(ms->rgb[0]) : -1.0, ms ? double(ms->rgb[1]) : -1.0,
                    ms ? double(ms->rgb[2]) : -1.0, ms && ms->hasAlpha ? double(ms->alpha) : -1.0, ms ? double(ms->texXfm.rot[0]) : 0.0, ms ? double(ms->texXfm.rot[4]) : 0.0,
                    ms ? double(ms->texXfm.pos[0]) : 0.0, ms ? double(ms->texXfm.pos[1]) : 0.0);
        }
        if (static int n = 0; SDL_getenv("GD09_TRACKLOG") && n < 40 && depth > 0) {
            ++n;
            const scene::Mat* mt = m->dir ? m->dir->resolve<scene::Mat>(m->mat) : nullptr;
            SDL_Log("  smasher mesh %s (%s) mat '%s' %s color %.2f %.2f %.2f %.2f tex %s blend %d verts %d vcol %.2f %.2f %.2f %.2f", m->name.c_str(),
                    m->dir ? m->dir->name.c_str() : "", m->mat.c_str(), mt ? "ok" : "none", mt ? double(mt->color[0]) : 0.0, mt ? double(mt->color[1]) : 0.0,
                    mt ? double(mt->color[2]) : 0.0, mt ? double(mt->color[3]) : 0.0, mt ? mt->diffuseTex.c_str() : "", mt ? mt->blend : -1, int(m->verts.size()),
                    m->verts.empty() ? 0.0 : double(m->verts[0].color[0]), m->verts.empty() ? 0.0 : double(m->verts[0].color[1]),
                    m->verts.empty() ? 0.0 : double(m->verts[0].color[2]), m->verts.empty() ? 0.0 : double(m->verts[0].color[3]));
        }
        setEnv(mr, cache, env);
        // A mesh a MeshAnim plays (card C20: BassSuperStreak_ON.trig's
        // bass_superstreak.msnm brings bass_superstreak_plane.mesh's vertex
        // alpha up from 0; drawn with its stored vertices the 6x bass
        // track's blue pattern never showed [captures: xref/play
        // bass_030053]). GD09_TRACKMESHANIM_LEGACY=1: stored vertices.
        static const bool maLegacy = SDL_getenv("GD09_TRACKMESHANIM_LEGACY") != nullptr;
        if (const gfx::ScenePose::MeshAnimState* ma = maLegacy ? nullptr : pose_.meshAnim(m); ma && ma->anim) {
            const scene::Mesh* geom = gfx::meshGeometry(m);
            if (!geom->faces.empty()) {
                if (!meshAnimBuffer_) meshAnimBuffer_ = std::make_unique<gfx::DynamicMesh>(cache.device());
                std::vector<uint16_t> idx;
                for (const auto& f : geom->faces) idx.insert(idx.end(), {f[0], f[1], f[2]});
                std::vector<float> verts = gfx::meshAnimVertices(*geom, *ma->anim, ma->frame);
                // Its colour keys too (meshAnimVertices plays the positions
                // only): RndMeshAnim's vertex colours, linear between keys
                // [I: linear, as its positions].
                const scene::MeshAnim* k = ma->anim;
                if (!k->keysOwner.empty() && k->keysOwner != k->name && k->dir)
                    if (auto* o = k->dir->resolve<scene::MeshAnim>(k->keysOwner)) k = o;
                if (const auto& ck = k->colorKeys; !ck.empty()) {
                    size_t a = 0, b = 0;
                    float t = 0;
                    if (ma->frame >= ck.back().frame) a = b = ck.size() - 1;
                    else if (ma->frame > ck.front().frame) {
                        while (b < ck.size() && ck[b].frame < ma->frame) ++b;
                        a = b - 1;
                        const float span = ck[b].frame - ck[a].frame;
                        t = span > 0 ? (ma->frame - ck[a].frame) / span : 0;
                    }
                    const size_t n = std::min({verts.size() / 16, ck[a].values.size(), ck[b].values.size()});
                    for (size_t i = 0; i < n; ++i)
                        for (size_t c = 0; c < 4; ++c) verts[i * 16 + 6 + c] = ck[a].values[i][c] + (ck[b].values[i][c] - ck[a].values[i][c]) * t;
                }
                const gfx::GpuMesh g = meshAnimBuffer_->upload(verts, idx);
                gfx::drawMesh(mr, cache, *m, gfx::toMat4(pose_.world(m)), &pose_, nullptr, nullptr, &g);
                return;
            }
        }
        gfx::drawMesh(mr, cache, *m, gfx::toMat4(pose_.world(m)), &pose_);
    } else if (auto* ps = o->as<scene::ParticleSys>()) {
        if (static const bool lg = SDL_getenv("GD09_FLASHLOG") != nullptr; lg && ps->name.rfind("spotlight", 0) == 0)
            if (auto it = fxSystem_.find(ps); it != fxSystem_.end()) {
                auto& pr = it->second->params();
                SDL_Log("FLASHLOG part %.0f ms %s world %.2f %.2f %.2f local %d", double(curNowMs_), ps->name.c_str(), double(pose_.world(ps).pos[0]), double(pose_.world(ps).pos[1]), double(pose_.world(ps).pos[2]), int(it->second->localSpace()));
                SDL_Log("FLASHLOG part %s drawP %d count %d emit %.1f..%.1f size %.1f..%.1f life %.1f..%.1f col %.2f %.2f %.2f %.2f", ps->name.c_str(), int(drawParticles_), it->second->count(),
                        double(pr.emitRate[0]), double(pr.emitRate[1]), double(pr.startSize[0]), double(pr.startSize[1]), double(pr.life[0]), double(pr.life[1]),
                        double(pr.startColorLow[0]), double(pr.startColorLow[1]), double(pr.startColorLow[2]), double(pr.startColorLow[3]));
            }
        // A running copy's particles (the effects; drawn in their group's place).
        if (auto it = fxSystem_.find(ps); drawParticles_ && it != fxSystem_.end() && it->second->count() > 0) {
            if (!particles_) particles_ = std::make_unique<gfx::ParticleRenderer>(cache.device());
            setEnv(mr, cache, env);
            particles_->draw(mr, cache, *it->second, camera_, gfx::Mat4::identity(), &pose_);
        }
    } else if (auto* sub = o->as<scene::Group>()) {
        drawGroup(mr, cache, sub, env, depth + 1);
    } else if (auto* t = o->as<scene::Text>()) {
        // A Text (the streak meter's multiplier.txt), its string as its
        // script set it (card C6) [C data: Text's font, size, alignment].
        const scene::Font* font = t->dir && !t->font.empty() ? t->dir->resolve<scene::Font>(t->font) : nullptr;
        std::string str = t->text;
        if (auto it = texts_.find(t); it != texts_.end()) str = it->second;
        if (!font || str.empty()) return;
        setEnv(mr, cache, env);
        gfx::FontMetrics fm(*font);
        gfx::TextStyle st;
        st.size = t->size, st.leading = t->leading, st.wrapWidth = t->wrapWidth, st.italics = t->italics;
        st.align = t->align, st.capsMode = t->capsMode, st.markup = t->markup, st.color = t->color;
        const gfx::TextLayout layout = gfx::layoutText(&fm, str, st);
        if (!textDrawer_) textDrawer_ = std::make_unique<gfx::TextDrawer>(cache);
        textDrawer_->draw(mr, t, *font, layout, gfx::toMat4(pose_.world(t)));
    } else if (o->as<scene::BandLabel>() && labelHud_) {
        // Card C6: a BandLabel (the Beatles' multiplier.lbl) through the HUD's
        // label styles, its string as the meter set it.
        auto it = texts_.find(o);
        if (it == texts_.end() || it->second.empty()) return;
        RbHudView::LabelLayout ll;
        if (!labelHud_->layoutLabel(*o, it->second, ll) || !ll.layout) return;
        setEnv(mr, cache, env);
        if (!textDrawer_) textDrawer_ = std::make_unique<gfx::TextDrawer>(cache);
        const float rgb[3] = {ll.rgb[0], ll.rgb[1], ll.rgb[2]};
        textDrawer_->draw(mr, o, *ll.font, *ll.layout, gfx::toMat4(scene::compose(ll.fit, pose_.world(o))), rgb);
    } else if (o->as<scene::DirObj>() && dir) {
        // An inline RndDir in the group (the smasher plate's
        // gem_smashers.grp: gem_smasher0..4, one fret each): its own
        // draw_order.grp under the object's transform [C data; I: RndDir
        // draws that group]. One without it (RB2's streak.grp:
        // band_power_meter, streak_meter): its draw list (render/draw_order.h).
        for (const auto& [owner, d] : dir->subdirs)
            if (d && owner == o->name) {
                pose_.setDirBase(d.get(), o);
                if (const scene::Object* dg = d->get("draw_order.grp")) {
                    if (auto* dgg = dg->as<scene::Group>()) drawGroup(mr, cache, dgg, env, depth + 1);
                } else if (depth < 8) {
                    const scene::Environ* denv = env;
                    if (auto* self = d->self ? d->self->as<scene::DirObj>() : nullptr; self && self->hasRnd && !self->rnd.environment.empty())
                        if (auto* e = d->get(self->rnd.environment) ? d->get(self->rnd.environment)->as<scene::Environ>() : nullptr) denv = e;
                    for (const scene::Object* c : gfx::dirDrawList(*d)) drawMember(mr, cache, c, d.get(), denv, depth + 1);
                }
            }
    }
}

// TrackWidget instances as GH2's (0x82363A88 there; RB's TrackWidget
// Load RB 0x82254720) [C GH2, I RB]: the widget's meshes at (x, y, 0).
// The gem meshes share prism_mat.mat / prism_glow_blue.mat; the slot's
// colour is the same material named for it (prism_mat_<colour>.mat,
// prism_glow_<colour>.mat), slot_colors from track_graphics [C data; the swap
// itself is I: RB's gem code is not read].
const scene::Mat* RbTrackView::slotMat(const scene::Mesh& m, int slot) const {
    if (slot < 0 || slot > 4 || !track_) return nullptr;
    const std::string& c = slotColors_[size_t(slot)];
    std::string name;
    if (m.mat.rfind("prism_mat", 0) == 0) name = "prism_mat_" + c + ".mat";
    else if (m.mat.rfind("prism_glow", 0) == 0) name = "prism_glow_" + c + ".mat";
    if (name.empty() || name == m.mat) return nullptr;
    return track_->root().resolve<scene::Mat>(name);
}

// GD09_GEMCURVE_LOG=1: each lane's gem at the now line (y 0) against its
// smasher, in the smasher's own frame: the gem mesh's bounding-box centre and
// its two ends' height. RB puts every gem on its smasher the same way, so the
// offsets must be equal across the lanes (spread under 0.01 units).
void RbTrackView::gemCurveCheck() {
    float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f}, endLo = 1e9f, endHi = -1e9f;
    for (int f = drums_ ? 1 : 0; f < 5; ++f) {
        const scene::TrackWidget* w = sets_[size_t(f)].normal;
        const SlotCurve& c = slotCurve_[size_t(f)];
        if (!w || !w->dir || !c.set || w->meshes.empty()) continue;
        const scene::Mesh* m = gfx::meshGeometry(w->dir->resolve<scene::Mesh>(w->meshes.front()));
        if (!m || m->verts.empty()) continue;
        const scene::Mesh* owner = w->dir->resolve<scene::Mesh>(w->meshes.front());
        scene::Xfm inst;
        inst.pos = {!drums_ ? slotX_[size_t(f)] : drumX_[size_t(f)], 0, 0};
        if (!gemCurveLegacy()) inst.pos = {c.x, 0, c.z}, inst.rot = c.rot;
        scene::Xfm x0;
        if (w->allowRotation) x0.rot = pose_.local(owner).rot;
        x0 = scene::compose(x0, inst);
        float bl[3] = {1e9f, 1e9f, 1e9f}, bh[3] = {-1e9f, -1e9f, -1e9f};
        for (const auto& v : m->verts)
            for (int k = 0; k < 3; ++k) bl[k] = std::min(bl[k], v.pos[k]), bh[k] = std::max(bh[k], v.pos[k]);
        // A local point -> world -> the smasher's frame (rows are its axes).
        auto toSmasher = [&](float px, float py, float pz, float out[3]) {
            float wpt[3];
            for (int j = 0; j < 3; ++j) wpt[j] = x0.pos[j] + px * x0.rot[j] + py * x0.rot[3 + j] + pz * x0.rot[6 + j];
            const float d[3] = {wpt[0] - c.x, wpt[1], wpt[2] - c.z};
            for (int i = 0; i < 3; ++i) out[i] = d[0] * c.rot[i * 3] + d[1] * c.rot[i * 3 + 1] + d[2] * c.rot[i * 3 + 2];
        };
        float ctr[3], l[3], r[3];
        toSmasher(0.5f * (bl[0] + bh[0]), 0.5f * (bl[1] + bh[1]), 0.5f * (bl[2] + bh[2]), ctr);
        toSmasher(bl[0], 0.5f * (bl[1] + bh[1]), bl[2], l);
        toSmasher(bh[0], 0.5f * (bl[1] + bh[1]), bl[2], r);
        const float endDiff = r[2] - l[2];  // the base's tilt across the gem against the smasher's
        for (int k = 0; k < 3; ++k) lo[k] = std::min(lo[k], ctr[k]), hi[k] = std::max(hi[k], ctr[k]);
        endLo = std::min(endLo, endDiff), endHi = std::max(endHi, endDiff);
        SDL_Log("RB track: gem curve check %s lane %d gem centre - smasher (smasher frame) x %+.3f y %+.3f z %+.3f, base ends dz %+.3f%s", part_.c_str(), f,
                double(ctr[0]), double(ctr[1]), double(ctr[2]), double(endDiff), gemCurveLegacy() ? " (legacy)" : "");
    }
    const float spread = std::max({hi[0] - lo[0], hi[2] - lo[2], endHi - endLo});
    SDL_Log("RB track: gem curve check %s spread across lanes: centre x %.3f z %.3f, ends %.3f -> %s", part_.c_str(), double(hi[0] - lo[0]),
            double(hi[2] - lo[2]), double(endHi - endLo), spread < 0.01f ? "ok" : "FAIL");
}

bool RbTrackView::gemCurveLegacy() {
    static const bool legacy = SDL_getenv("GD09_GEMCURVE_LEGACY") != nullptr;
    return legacy;
}

void RbTrackView::drawWidget(gfx::MaterialRenderer& mr, gfx::SceneCache& cache, const scene::TrackWidget* w, float x, float y, int colorSlot,
                             int curveSlot) {
    if (!w || !w->dir) return;
    // A gem on its smasher's curve (see colorSmashers) [C];
    // GD09_GEMCURVE_LEGACY=1: flat at z 0, the data's slot x.
    const SlotCurve* curve = curveSlot >= 0 && curveSlot < 5 && !gemCurveLegacy() && slotCurve_[size_t(curveSlot)].set
                                 ? &slotCurve_[size_t(curveSlot)]
                                 : nullptr;
    scene::Xfm inst;
    inst.pos = {x, y, 0};
    if (curve) {
        inst.pos = {lefty_ ? -curve->x : curve->x, y, curve->z};
        inst.rot = curve->rot;
        if (lefty_) inst.rot[2] = -inst.rot[2], inst.rot[6] = -inst.rot[6];  // mirrored roll
    }
    for (const std::string& n : w->meshes) {
        const scene::Mesh* m = w->dir->resolve<scene::Mesh>(n);
        // A widget draws its meshes as templates: their own showing flag is
        // not the widget's (card C16: gem_red.wid's prism_glow_red.mesh is
        // stored hidden, and the red gems drew without their glowing line;
        // the original's red gems have it [captures]). A pose hide stays.
        if (!m || (!pose_.showing(m) && m->draw.showing)) continue;
        scene::Xfm x0;
        if (w->allowRotation) x0.rot = pose_.local(m).rot;
        x0 = scene::compose(x0, inst);
        // RB colours the gems by the meshes themselves (each slot's mesh maps
        // its colour of prism_gems.tex): the slot colours swap materials only
        // for the tails (0x82819A48, called by the TailBuilder 0x8281A970)
        // [C]. Swapping prism_mat for prism_mat_<colour> drew the green gems
        // with prism_green.tex through the atlas' coordinates (GD09-029).
        (void)colorSlot;
        gfx::drawMesh(mr, cache, *m, gfx::toMat4(x0), &pose_);
    }
}

void RbTrackView::drawBeatLines(gfx::MaterialRenderer& mr, gfx::SceneCache& cache, const Song& song, float nowMs) {
    setEnv(mr, cache, trackEnv_);
    const int division = std::max(2, song.tempo.division());
    const long half = division / 2;
    const double fromMs = nowMs + (bottomY_ - 1) / (yPerSecond_ * speed_) * 1000.0f;
    const double toMs = nowMs + topY_ / (yPerSecond_ * speed_) * 1000.0f;
    drawSoloMasks(mr, cache, nowMs);
    long tick = std::max(0L, long(song.tempo.msToTick(std::max(0.0, fromMs))) / half * half);
    for (int guard = 0; guard < 4096; ++guard, tick += half) {
        const double ms = song.tempo.tickToMs(double(tick));
        if (ms > toMs || ms > song.endMs + 1) break;
        const float y = yOf(float(ms) - nowMs);
        if (y + 1 < bottomY_) continue;
        const scene::TrackWidget* w = halfBeatW_;
        if (tick % division == 0) {
            const double m = song.tempo.tickToMeasure(double(tick));
            w = std::abs(m - std::round(m)) < 1e-6 ? barW_ : beatW_;
        }
        drawWidget(mr, cache, w, 0, y);
    }
}

// A solo section's blue track (GD09-129): beat_markers.grp's
// guitar_solo_mask.wid (guitar_solo_mask.mesh, surface_w_norm.mat), one
// instance a solo, at the solo's start, its y scaled to the solo's length
// (the instance matrix's row 1 y) [C RB 0x828122D0: the bar builder adds it
// at the measure a solo starts in, the span from RB 0x8242A888 (the track's
// solo list)]. guitar_solo_cap.wid (the brackets) is never instanced by the
// executable (no reference) [C]. GD09_SOLOMASK_LEGACY=1: no mask.
void RbTrackView::drawSoloMasks(gfx::MaterialRenderer& mr, gfx::SceneCache& cache, float nowMs) {
    static const bool legacy = SDL_getenv("GD09_SOLOMASK_LEGACY") != nullptr;
    if (legacy || !soloMaskW_ || !soloMaskW_->dir || !curPlayer_ || !curPlayer_->chart) return;
    static const bool log = SDL_getenv("GD09_SOLOMASK_LOG") != nullptr;
    for (const Span& s : curPlayer_->chart->solos) {
        const float y0 = yOf(s.startMs - nowMs), len = yOf(s.endMs - s.startMs);
        if (y0 > topY_ || y0 + len < bottomY_ - 1 || len <= 0) continue;
        scene::Xfm inst;
        inst.rot = {1, 0, 0, 0, len, 0, 0, 0, 1};
        inst.pos = {0, y0, 0};
        for (const std::string& n : soloMaskW_->meshes) {
            const scene::Mesh* m = soloMaskW_->dir->resolve<scene::Mesh>(n);
            if (!m) continue;
            scene::Xfm x0;
            if (soloMaskW_->allowRotation) x0.rot = pose_.local(m).rot;
            x0 = scene::compose(x0, inst);
            if (log) {
                static int logged = 0;
                if (logged++ < 3) {
                    const scene::Mesh* g = gfx::meshGeometry(m);
                    float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
                    if (g)
                        for (const auto& v : g->verts)
                            for (int k = 0; k < 3; ++k) lo[k] = std::min(lo[k], v.pos[k]), hi[k] = std::max(hi[k], v.pos[k]);
                    SDL_Log("RB track: solo mask %s at y %.1f len %.1f (solo %.0f..%.0f ms), mesh %s mat %s showing %d, verts %zu box %.2f %.2f %.2f .. %.2f %.2f %.2f",
                            part_.c_str(), double(y0), double(len), double(s.startMs), double(s.endMs), n.c_str(), m->mat.c_str(), int(pose_.showing(m)),
                            g ? g->verts.size() : size_t(0), double(lo[0]), double(lo[1]), double(lo[2]), double(hi[0]), double(hi[1]), double(hi[2]));
                }
            }
            gfx::drawMesh(mr, cache, *m, gfx::toMat4(x0), &pose_);
        }
    }
}

void RbTrackView::drawFillLanes(gfx::MaterialRenderer& mr, gfx::SceneCache& cache, const PlayerView& player, float nowMs) {
    if (SDL_getenv("GD09_FILLLANES_LEGACY")) return;
    // Audit 3 A3: the Big Rock Ending's lanes (every lane of every gem track,
    // the guitar's gem_mash0..4, the drums' drum_mash1..4 and the kick's
    // middle) from the [coda] to the lanes' end, a band the lane's width.
    std::vector<Span> spans;
    if (player.fills) spans = *player.fills;
    const bool coda = player.codaEndMs > player.codaStartMs && !SDL_getenv("GD09_BRE_LEGACY");
    if (coda) {
        Span c;
        c.startMs = player.codaStartMs, c.endMs = player.codaEndMs, c.lanes = 0x1f;
        spans.push_back(c);
    }
    if (spans.empty()) return;
    // drum_mash1..4.mesh are capsules (238 verts, y -2.04..1.98): the near
    // half (y <= 0) at the fill's start, the far half at its end, the body
    // stretched between [I: RB's mash builder is not read; the original's
    // fill lanes are thin tubes with round ends from the fill's start to its
    // end, card C20 captures]. All visible lanes in one upload a frame.
    struct Draw {
        const scene::Mesh* mesh;
        int first, count;
        float x, z;
        bool lit;
    };
    std::vector<Draw> draws;
    fillVerts_.clear(), fillIndices_.clear();
    for (size_t si = 0; si < spans.size(); ++si) {
        const Span& f = spans[si];
        const bool isCoda = coda && si + 1 == spans.size();
        const float y0 = yOf(f.startMs - nowMs), y1 = yOf(f.endMs - nowMs);
        if (y1 < bottomY_ - 6 || y0 > topY_) continue;
        for (int lane = drums_ ? 1 : 0; lane <= 4; ++lane) {
            const scene::TrackWidget* w = sets_[size_t(lane)].mash;
            if (!w || !w->dir || w->meshes.empty()) continue;
            const scene::Mesh* m = w->dir->resolve<scene::Mesh>(w->meshes.front());
            const scene::Mesh* g = m ? gfx::meshGeometry(m) : nullptr;
            if (!g || g->verts.empty() || g->faces.empty()) continue;
            float lo = 1e9f, hi = -1e9f;
            for (const auto& v : g->verts) lo = std::min(lo, v.pos[1]), hi = std::max(hi, v.pos[1]);
            const float mid = 0.5f * (lo + hi);
            std::vector<float> v = gfx::packVertices(*g);
            const size_t n = v.size() / 16;
            if (fillVerts_.size() / 16 + n > 65535) break;
            // The tube's width: the original's lanes are 0.36 of the mesh's
            // 4 units (red lane rims 18 px apart at y 450 vs 50 px unscaled,
            // card C20 [I: measured; RB's scale is not read]). The coda's
            // bands fill the lane (audit 3 A3: the guitar's lanes 75 px
            // wide at the strikeline, 1280x720 [I: measured]).
            const float width = isCoda ? (drums_ ? 0.9f : 0.85f) : 0.36f;
            for (size_t i = 0; i < n; ++i) {
                float& y = v[i * 16 + 1];
                y = y <= mid ? y0 + (y - lo) : y1 - (hi - y);
                v[i * 16 + 0] *= width;
            }
            const uint16_t base = uint16_t(fillVerts_.size() / 16);
            fillVerts_.insert(fillVerts_.end(), v.begin(), v.end());
            const int first = int(fillIndices_.size());
            for (const auto& fc : g->faces) fillIndices_.insert(fillIndices_.end(), {uint16_t(fc[0] + base), uint16_t(fc[1] + base), uint16_t(fc[2] + base)});
            const SlotCurve* curve = !gemCurveLegacy() && slotCurve_[size_t(lane)].set ? &slotCurve_[size_t(lane)] : nullptr;
            const float x = curve ? curve->x : drums_ ? drumX_[size_t(lane)] : slotX_[size_t(lane)];
            const bool lit = isCoda && nowMs - player.codaStruck[size_t(lane)] < 180.0f;
            draws.push_back({m, first, int(fillIndices_.size()) - first, lefty_ ? -x : x, curve ? curve->z : 0, lit});
        }
    }
    if (draws.empty()) return;
    if (!fillMesh_) fillMesh_ = std::make_unique<gfx::DynamicMesh>(cache.device());
    const gfx::GpuMesh all = fillMesh_->upload(fillVerts_, fillIndices_);
    for (const Draw& d : draws) {
        gfx::GpuMesh part = all;
        part.firstIndex = d.first, part.indexCount = d.count;
        scene::Xfm inst;
        inst.pos = {d.x, 0, d.z};
        gfx::drawMesh(mr, cache, *d.mesh, gfx::toMat4(inst), &pose_, nullptr, nullptr, &part);
        // A struck lane lights up (the original's lane turns bright for a
        // moment, audit 3 A3 captures) [I: drawn a second time].
        if (d.lit) gfx::drawMesh(mr, cache, *d.mesh, gfx::toMat4(inst), &pose_, nullptr, nullptr, &part);
    }
}

void RbTrackView::drawGems(gfx::MaterialRenderer& mr, gfx::SceneCache& cache, const PlayerView& player, float nowMs) {
    if (!player.chart) return;
    setEnv(mr, cache, trackEnv_);
    const auto& gems = player.chart->gems;
    const float aheadMs = topY_ / (yPerSecond_ * speed_) * 1000.0f;
    const float behindMs = (bottomY_ - 1) / (yPerSecond_ * speed_) * 1000.0f;
    auto first = std::lower_bound(gems.begin(), gems.end(), nowMs + behindMs, [](const Gem& g, float v) { return g.ms < v; });
    auto last = std::lower_bound(first, gems.end(), nowMs + aheadMs, [](const Gem& g, float v) { return g.ms < v; });
    drawFillLanes(mr, cache, player, nowMs);
    // Far to near; the drums' kick first (under the pads' gems).
    for (auto it = last; it != first;) {
        --it;
        const int i = int(it - gems.begin());
        const Gem& g = *it;
        if (player.hit && player.hit(i)) continue;
        if (g.players == 0x80) continue;  // a shown fill's freestyle gem: not drawn (modes.dta dont_show_gems_in_fills TRUE) [C data]
        const float y = yOf(g.ms - nowMs);
        const bool missed = player.missed && player.missed(i);
        const bool hopo = !drums_ && g.hopo && i > 0;
        const bool star = !missed && !player.overdriveActive && g.phrase >= 0 && (!player.phraseIntact || player.phraseIntact(g.phrase));
        for (int b = 0; b < 5; ++b) {
            if (!(g.frets & (1u << b))) continue;
            const int f = player.laneOfBit[size_t(b)];
            const SlotSet& s = sets_[size_t(f)];
            const scene::TrackWidget* w = missed ? (hopo ? s.missHopo : s.miss) : star ? (hopo ? s.starHopo : s.star) : hopo ? s.hopo : s.normal;
            if (!w) w = s.normal;
            // The kick's widget spans the track from its middle [I].
            // Colour: the guitar's slot f; the drums' pads are red, yellow, blue, green (lanes 1-4), the kick orange [C data: slot_colors; I: the drums' order].
            const int color = missed || star ? -1 : drums_ ? (f == 0 ? 4 : f) : f;
            // The drums' four pads between the five slots (-6, -2, 2, 6 for
            // slots -8..8) [I: RB's drum slot positions are not read].
            // The drums' pads where the drum smashers stand (-7.5 -2.5 2.5
            // 7.5) [C data]; wave 01 put them at -6 -2 2 6 [I].
            const float x = !drums_ ? slotX(f) : (lefty_ ? -drumX_[size_t(f)] : drumX_[size_t(f)]);
            drawWidget(mr, cache, w, x, y, color, f);
        }
    }
}

// One tail's poll (RB 0x8281C928) [C]: while held, at pulse_rate samples a
// second (TaskMgr time; the port's song clock), the whammy smoothed by
// pulse_smoothing, the frequency and amplitude between their min and max
// by it, a sample sin(phase) x amplitude written to the 300-entry ring and
// the phase advanced by frequency / pulse_rate; the alpha smoothed towards
// the whammy by alpha_smoothing once a poll, between min and max alpha.
// Not held: phase 0, alpha min_alpha. [I: the lerps' direction (the
// decompiler shows fnmsubs); the held / whammy states 2 and 3 as held.]
void RbTrackView::pollTail(TailState& t, bool held, float whammy, float nowMs) {
    const TailCfg& c = tailCfg_;
    if (!held) {
        t.phase = 0, t.smoothA = 0, t.clockMs = -1;
        return;
    }
    const double step = 1000.0 / std::max(1.0f, c.pulseRate);
    if (t.clockMs < 0 || nowMs < t.clockMs - 1000) t.clockMs = nowMs;
    for (int guard = 0; t.clockMs + step <= nowMs && guard < 256; ++guard) {
        t.clockMs += step;
        t.smoothW += (whammy - t.smoothW) * c.pulseSmoothing;
        const float freq = c.minFreq + (c.maxFreq - c.minFreq) * t.smoothW;
        const float amp = c.minAmp + (c.maxAmp - c.minAmp) * t.smoothW;
        t.head = (t.head + 1) % 300;
        t.ring[size_t(t.head)] = std::sin(t.phase) * amp;
        t.phase += freq / std::max(1.0f, c.pulseRate);
    }
    t.smoothA += (whammy - t.smoothA) * c.alphaSmoothing;
}

// The sustain tails as RB builds them (0x8281C4A0) [C]: tail02.mesh's
// cross-section repeated every segment (90 of 4.444), from the gem (the now
// bar while held) to the tail's end; a row d from the start is (1 +
// ring[head - d / 2]) wide (the wobble runs down the tail), the last
// fade_distance fade out, the alpha the poll's. tail_<colour>.mat (the
// slot's colour, 0x82819A48), tail_miss once missed; an Overdrive phrase's
// tail takes tail_star's colour [I: RB blends it by a value not read]. The
// glow line (tail_glow_*) is not drawn [I]. The drums have no tails.
void RbTrackView::drawTails(gfx::MaterialRenderer& mr, gfx::SceneCache& cache, const PlayerView& player, float nowMs) {
    if (!player.chart || !tails_ || drums_) return;
    const scene::Mesh* tmpl = tails_->find<scene::Mesh>("tail02.mesh");
    if (!tmpl) return;
    if (nowMs < lastTailMs_ - 1000) tailStates_.clear();  // a restart
    lastTailMs_ = nowMs;
    tailVerts_.clear(), tailIndices_.clear(), tailRanges_.clear();
    starTails_ = starTailsBonus_ = 0;
    const auto& gems = player.chart->gems;
    const float aheadMs = topY_ / (yPerSecond_ * speed_) * 1000.0f;
    auto last = std::lower_bound(gems.begin(), gems.end(), nowMs + aheadMs, [](const Gem& g, float v) { return g.ms < v; });
    const TailCfg& c = tailCfg_;
    static const std::vector<std::array<float, 4>> kFlat{{-0.5f, 0.05f, 0, 0}, {0.5f, 0.05f, 1, 0}};
    const auto& row = tailRow_.size() >= 2 ? tailRow_ : kFlat;
    for (auto& [k, t] : tailStates_) t.seen = false;
    for (auto it = gems.begin(); it != last; ++it) {
        Gem g = *it;
        // Development aid: GD09_TAILTEST=1 gives every gem a 600 ms tail.
        static const bool tailTest = SDL_getenv("GD09_TAILTEST") != nullptr;
        if (tailTest && !drums_) g.noSustain = false, g.durationMs = 600;
        if (g.noSustain || g.durationMs <= 0) continue;
        const float endRel = yOf(g.ms + g.durationMs - nowMs);
        if (endRel < bottomY_) continue;
        const int i = int(it - gems.begin());
        const bool hit = player.hit && player.hit(i);
        const bool held = hit && player.heldGem == i;
        if (hit && !held) continue;  // done or let go
        const bool missed = player.missed && player.missed(i);
        const bool star = !missed && g.phrase >= 0 && (!player.phraseIntact || player.phraseIntact(g.phrase));
        const float y0 = held ? 0.0f : std::max(yOf(g.ms - nowMs), bottomY_);
        const float y1 = std::min(endRel, topY_);
        if (y1 <= y0 + 0.01f) continue;
        TailState& ts = tailStates_[long(i)];
        ts.seen = true;
        pollTail(ts, held, player.whammy, nowMs);
        const float alpha = held ? c.minAlpha + (c.maxAlpha - c.minAlpha) * ts.smoothA : c.minAlpha;
        const float len = endRel - y0;  // the whole tail, its far end may be past the top
        for (int b = 0; b < 5; ++b) {
            if (!(g.frets & (1u << b))) continue;
            const int f = player.laneOfBit[size_t(b)];
            // The tail's material by its type (Tail SetType RB 0x8281BEC8 [C]):
            // a star (Overdrive phrase, or unison) tail takes the builder's
            // tail_bonus.mat (track_flash_style.tex: the whitish Overdrive
            // look), a missed one tail_miss.mat, the others their slot's
            // tail_<colour>.mat. (Before GD09-070 the star tail kept its
            // slot's coloured texture, only tinted by tail_star.mat's white.)
            const std::string name = missed ? "tail_miss.mat"
                                     : star && !gfx::highwayLegacy() ? "tail_bonus.mat"
                                                                : "tail_" + slotColors_[size_t(f)] + ".mat";
            const scene::Mat* mat = tails_->find<scene::Mat>(name);
            if (!mat) continue;
            const scene::Mat* starMat = star && gfx::highwayLegacy() ? tails_->find<scene::Mat>("tail_star.mat") : nullptr;
            const float* col = starMat ? starMat->color.data() : mat->color.data();
            const float x = slotX(f) + c.offsetX;
            // GD09-133: the tail on its slot's curve as the gem (the slot's
            // smasher x / z and roll, RB 0x828167F0 / MakeSecondsXfm [C]; the
            // tail builder's use of that xfm is I): a row's point (px, y, pz)
            // goes to (cx, 0, cz) + px * row0 + y * row1 + pz * row2.
            // GD09_TAILCURVE_LEGACY=1: flat at the data's slot x, z 0.
            static const bool tailCurveLegacy = SDL_getenv("GD09_TAILCURVE_LEGACY") != nullptr;
            const SlotCurve* sc = !tailCurveLegacy && !gemCurveLegacy() && slotCurve_[size_t(f)].set ? &slotCurve_[size_t(f)] : nullptr;
            std::array<float, 9> R{1, 0, 0, 0, 1, 0, 0, 0, 1};
            float ox = x, oz = 0;
            if (sc) {
                R = sc->rot;
                if (lefty_) R[2] = -R[2], R[6] = -R[6];
                ox = (lefty_ ? -sc->x : sc->x) + c.offsetX * R[0], oz = sc->z + c.offsetX * R[2];
            }
            const uint16_t base = uint16_t(tailVerts_.size() / 16);
            const size_t n = row.size();
            int rows = 0;
            for (int sgi = 0; sgi <= c.segments; ++sgi) {
                float d = float(sgi) * c.segLen;
                const bool lastRow = d >= y1 - y0;
                if (lastRow) d = y1 - y0;
                const float y = y0 + d;
                // 0x8281BC48: a row's vertices are the template row's, moved
                // sideways by the row's sample (x + (1 + sample) - 1), its uv
                // kept; the last row (0x8281BCD8) closes at the centre.
                const float shift = held ? ts.ring[size_t(((ts.head - int(d * 0.5f)) % 300 + 300) % 300)] : 0.0f;
                float a = alpha;
                if (len - d < c.fadeDistance) a *= std::max(0.0f, (len - d) / c.fadeDistance);
                for (const auto& p : row) {
                    if (!sc) {
                        tailVerts_.insert(tailVerts_.end(),
                                          {x + (lastRow ? 0.0f : p[0]) + shift, y, p[1], 0, 0, 1, col[0], col[1], col[2], col[3] * a, p[2], p[3], 1, 0, 0, 1});
                        continue;
                    }
                    const float px = (lastRow ? 0.0f : p[0]) + shift, pz = p[1];
                    const float wx = ox + px * R[0] + y * R[3] + pz * R[6], wy = px * R[1] + y * R[4] + pz * R[7], wz = oz + px * R[2] + y * R[5] + pz * R[8];
                    tailVerts_.insert(tailVerts_.end(), {wx, wy, wz, R[6], R[7], R[8], col[0], col[1], col[2], col[3] * a, p[2], p[3], 1, 0, 0, 1});
                }
                ++rows;
                if (lastRow) break;
            }
            // GD09_TAILCURVE_LOG=1: the tail's first row's middle against its
            // slot's smasher (x, z), and its roll against the smasher's: the
            // tail sits on the curve when both are ~0 on every lane.
            if (static unsigned tl = 0; SDL_getenv("GD09_TAILCURVE_LOG") && !(tl & (1u << f)) && rows > 0 && slotCurve_[size_t(f)].set) {
                tl |= 1u << f;
                const size_t mid = (base + n / 2) * size_t(16);
                const SlotCurve& k = slotCurve_[size_t(f)];
                const float d[3] = {tailVerts_[mid] - (lefty_ ? -k.x : k.x), tailVerts_[mid + 1] - y0, tailVerts_[mid + 2] - k.z};
                float o[3];  // in the smasher's frame (rows are its axes)
                for (int i = 0; i < 3; ++i) o[i] = d[0] * k.rot[i * 3] + d[1] * k.rot[i * 3 + 1] + d[2] * k.rot[i * 3 + 2];
                SDL_Log("RB track: tail curve lane %d: tail middle - smasher (smasher frame) x %+.3f z %+.3f%s", f, double(o[0]), double(o[2]), sc ? "" : " (flat)");
            }
            if (base + rows * n > 65000) break;
            const int first = int(tailIndices_.size());
            for (int r2 = 0; r2 + 1 < rows; ++r2)
                for (size_t q = 0; q + 1 < n; ++q) {
                    const uint16_t a0 = uint16_t(base + r2 * n + q), a1 = uint16_t(a0 + 1), b0 = uint16_t(a0 + n), b1 = uint16_t(b0 + 1);
                    for (uint16_t k : {a0, a1, b1, a0, b1, b0}) tailIndices_.push_back(k);
                }
            tailRanges_.push_back({mat, first, int(tailIndices_.size()) - first, star});
            if (star) ++starTails_, starTailsBonus_ += mat->name == "tail_bonus.mat" ? 1 : 0;
        }
    }
    for (auto it = tailStates_.begin(); it != tailStates_.end();) it = it->second.seen ? std::next(it) : tailStates_.erase(it);
    if (static int logs = 0; SDL_getenv("GD09_TRACKLOG") && logs < 6 && !tailRanges_.empty()) {
        ++logs;
        SDL_Log("RB track: %d tail strips, %d verts, held gem %d, row %d verts x %.2f..%.2f z %.2f, v1 %.2f", int(tailRanges_.size()), int(tailVerts_.size() / 16),
                player.heldGem, int(row.size()), double(row.front()[0]), double(row.back()[0]), double(row.front()[1]), double(tailRowV1_));
    }
    if (tailRanges_.empty()) return;
    if (!tailMesh_) tailMesh_ = std::make_unique<gfx::DynamicMesh>(cache.device());
    const gfx::GpuMesh all = tailMesh_->upload(tailVerts_, tailIndices_);
    setEnv(mr, cache, trackEnv_);
    for (const TailRange& t : tailRanges_) {
        gfx::GpuMesh part = all;
        part.firstIndex = t.firstIndex, part.indexCount = t.indexCount;
        gfx::drawMesh(mr, cache, *tmpl, gfx::Mat4::identity(), &pose_, t.mat, nullptr, &part);
    }
}

void RbTrackView::draw(gfx::Renderer& r, gfx::SceneCache& cache, const Song& song, const PlayerView& player, float nowMs, float trackSpeed) {
    labelHud_ = player.labelHud;
    if (!track_) return;
    int vx, vy, vw, vh;
    r.pictureRect(vx, vy, vw, vh);
    const std::array<float, 4> rect = hasBand_ ? std::array<float, 4>{0, 0, 1, 1} : hasLayout_ ? layout_ : screenRect_;
    const bool sub = rect != std::array<float, 4>{0, 0, 1, 1};
    viewW_ = std::max(1, int(float(vw) * rect[2])), viewH_ = std::max(1, int(float(vh) * rect[3]));
    if (sub) r.device().setViewport(vx + int(float(vw) * rect[0]), vy + int(float(vh) * rect[1]), viewW_, viewH_);
    frameSet_ = false;
    // A configured track's y_per_second is the panel's (top_y / view_time):
    // the GH2 per-difficulty speed is not RB's.
    speed_ = configured_ ? 1.0f : trackSpeed;
    nowY_ = yOf(nowMs);
    gfx::MaterialRenderer& mr = r.materials();
    // The anim group at frame now_y (TrackDir::Poll, as GH2's): the surface's scroll [C GH2; I RB].
    if (!animGroup_.empty()) pose_.setFrame(obj(animGroup_), nowY_);
    // r69 C-A3 development aid: GD09_TRACKSYNCLOG=1 logs, every ~0.5 s, now_y
    // and the bass super-streak scroll chain's frames (track_motion_sync.filt
    // then bass_superstreak_sync.filt).
    if (static const bool syncLog = SDL_getenv("GD09_TRACKSYNCLOG") != nullptr; syncLog) {
        const scene::Object* oa = obj("track_motion_sync.filt"); const auto* a = oa ? oa->as<scene::AnimFilter>() : nullptr;
        const scene::Object* ob = obj("bass_superstreak_sync.filt"); const auto* b = ob ? ob->as<scene::AnimFilter>() : nullptr;
        if (a && b && std::fmod(nowMs, 500.0) < 20.0) {
            const float f1 = a->filter(nowY_), f2 = b->filter(f1);
            SDL_Log("tracksync %p ms %.1f now_y %.3f motion %.3f bass %.3f", static_cast<const void*>(this), double(nowMs), double(nowY_), double(f1), double(f2));
        }
    }
    // rig.grp (rig_movement.tnm, repeat_trans) carries the surface, the
    // smashers and the cameras along now_y while RB places the gems at
    // their song y [C data]. The port draws the gems relative to now, so it
    // keeps the rig at its origin: the same picture. (Before, the rig's move
    // stopped at its last key, y 100, a second into the song: the smashers
    // and camera sat 100 units ahead of the gems' now, so the gems crossed
    // the smashers 100 / y_per_second early and were struck below them.)
    if (const scene::Object* rig = animGroup_.empty() ? nullptr : obj(animGroup_)) {
        scene::Xfm x = pose_.local(rig);
        x.pos = {0, 0, 0};
        pose_.setLocal(rig, x);
    }
    // static.grp holds every instrument's parts; the other instrument's are
    // hidden, and the effects that show on events (the bass superstreak,
    // the Overdrive spotlight, a Unison phrase hit) until those are done [I].
    // smasher_fx.grp is not one of them: it is where smasher_plate.dta's
    // setup_draworder puts every smasher's effects.grp (after_gems), the hit
    // flares, shockwaves and debris [C data]; hidden here since GD09-070 it
    // drew none of them (GD09-096). GD09_SMASHFX_LEGACY=1: hidden as before.
    static const bool fxLegacy = SDL_getenv("GD09_SMASHFX_LEGACY") != nullptr;
    // The bass super streak's plane shows while the streak runs (card C20:
    // BassSuperStreak_ON.trig's bass_superstreak_emmissive_map.anim keys
    // bass_superstreak_plane.mesh showing 1 from frame 1; hidden every frame
    // here it never drew, the original's 6x bass track has its blue pattern
    // [captures]). GD09_SUPERSTREAK_LEGACY=1: hidden as before.
    static const bool ssLegacy = SDL_getenv("GD09_SUPERSTREAK_LEGACY") != nullptr;
    for (const char* n : {"bass_superstreak_plane.mesh", "unison_phrase_hit.grp", "smasher_fx.grp"}) {
        const scene::Object* o = obj(n);
        if (!o || (!fxLegacy && std::string(n) == "smasher_fx.grp")) continue;
        pose_.setShowing(o, std::string(n) == "bass_superstreak_plane.mesh" && superStreak_ && !ssLegacy);
    }
    // The effects (GD09-045): reset at the song's start (and a restart),
    // then this frame's events and the running anims / particles.
    tempo_ = &song.tempo;  // before the reset: never an older song's (GD09-086)
    if (lastFxMs_ < -1e29f || nowMs < lastFxMs_ - 1000.0f) {
        lastFxMs_ = nowMs;
        for (FxDir* fx : {&smashFx_[0], &smashFx_[1], &smashFx_[2], &smashFx_[3], &smashFx_[4], &trackFx_, &streakFx_, &powerFx_}) fxReset(*fx);
        meterSeen_ = MeterSeen{}, texts_.clear(), setupApplied_ = false;
        colorSmashers();
        gemSeen_.clear(), seenChart_ = nullptr, wasOd_ = false, wasSolo_ = false, superStreak_ = false, retracted_ = false, lastHeld_ = -1, lastHeldSlots_ = 0;
    }
    lastFxMs_ = nowMs;
    fxEvents(player, nowMs);
    meterEvents(nowMs);
    fxUpdate(nowMs);
    if (const scene::Object* o = obj(drums_ ? "guitar_draw.grp" : "drum_draw.grp")) pose_.setShowing(o, false);
    // The instrument's setup (card C16): instrument_setup.anim at the part's
    // frame (its keys: 0 bass, 0.99 drums, 1.99 guitar) shows that part's
    // draw group, gems and smasher plate and picks the Overdrive spotlight's
    // textures [C data: the PropAnim's keys; I: the frame per part, from
    // its keys' order bass / drums / guitar]. Before, guitar_draw.grp (stored
    // hidden) never showed, and with it the guitar / bass lanes
    // (guitar_rails.mesh: the lines between the five lanes) never drew; the
    // original's guitar track has them [captures].
    // Once per song (the reset above): applied each frame it put back
    // spotlight_2nd_pass.mat's emissive map over the bass super streak's
    // (bass_superstreak_emmissive_map.anim).
    if (const scene::Object* setup = obj("instrument_setup.anim"); setup && !setupApplied_)
        applyPropAnim(*setup, drums_ ? 1.0f : part_ == "bass" ? 0.0f : 2.0f), setupApplied_ = true;
    if (const scene::Object* o = obj(drums_ ? "drum_draw.grp" : "guitar_draw.grp")) pose_.setShowing(o, true);
    // The intro (tracksystem.milo intro.trig -> intro_anim.grp, 30 frames a
    // second [I: the rate]): camera_intro.tnm brings cameras.grp from 300
    // down the track to 0 by frame 20 (an overshoot to -6 at 15) and
    // intro_anim.anim shows static.grp from frame 0.1 [C data]. Retracted
    // before it: not drawn (track_panel.dta set_track_in) [I].
    if (introAtMs_ > -1e29f) {
        const float f = (nowMs - introAtMs_) * 0.03f;
        if (f < 0) {
            if (sub) r.device().setViewport(vx, vy, vw, vh);
            viewW_ = vw, viewH_ = vh;
            return;
        }
        // Played once: held at its last frame by re-setting it every frame,
        // it put cameras.grp back over kick_drummer.trig's kick_success.tnm
        // (the drum track's kick bounce never showed; GD09-100).
        if (f < 20.0f || introHeldAt_ != introAtMs_ || SDL_getenv("GD09_KICK_LEGACY")) {
            // Its frame is kept for a later dest trigger (retract.trig runs
            // intro_anim.grp from where it stands back to 0, GAP-035).
            if (const scene::Object* ia = obj("intro_anim.grp")) pose_.setFrame(ia, std::min(f, 20.0f)), animFrame_[ia] = std::min(f, 20.0f);
            introHeldAt_ = f >= 20.0f ? introAtMs_ : -1e30f;
        }
        if (const scene::Object* st = obj("static.grp"); st && !retracted_) pose_.setShowing(st, f >= 0.1f);
    }
    if (hasBand_ && configured_) {
        applyBandRig();
        if (streakPitchLegacy()) placeBandMeters();  // C14: set_pitch's rule (configure) covers the band too
    }
    camera_.world = bandCamera(gfx::toMat4(pose_.world(cam_)));
    camera_.yFov = cam_->yFov, camera_.nearPlane = cam_->nearPlane, camera_.farPlane = cam_->farPlane;
    if (configured_) camera_.yFov = camFov_, camera_.farPlane = camFar_;
    // A3-012: tutorials_game_camera.anim (render/tutorial_tv.h): game.cam
    // y_fov 21.05 -> 36.59 degrees and screen_rect.y 0 -> -0.095.
    if (const float tt = tutorial_tv::gameT(); tt > 0) {
        camera_.yFov = tutorial_tv::fov(camera_.yFov, 21.05f, 36.59f, tt);
        camera_.jitterY = 0.19f * tt / std::max(0.05f, rect[3]);
    } else {
        camera_.jitterY = 0;
    }
    camera_.aspect = float(viewW_) / float(viewH_);
    {
        const gfx::Mat4 vp = camera_.viewProj(false);
        const float cy = vp.at(1, 1) * 0 + vp.at(1, 3), cw = vp.at(3, 1) * 0 + vp.at(3, 3);
        nowBarY_ = cw != 0 ? 0.5f - 0.5f * cy / cw : -1;
        // GD09_METERLOG=1: where the meters stand in the view (0 top .. 1 bottom).
        if (static const bool log = SDL_getenv("GD09_METERLOG") != nullptr; log) {
            static float next = -1e30f;
            if (nowMs >= next) {
                next = nowMs + 5000;
                for (const char* n : {"streak_meter", "band_power_meter"})
                    if (const scene::Object* o = obj(n)) {
                        const scene::Xfm w = pose_.world(o);
                        gfx::Vec4 c;
                        c.x = vp.at(0, 0) * w.pos[0] + vp.at(0, 1) * w.pos[1] + vp.at(0, 2) * w.pos[2] + vp.at(0, 3);
                        c.y = vp.at(1, 0) * w.pos[0] + vp.at(1, 1) * w.pos[1] + vp.at(1, 2) * w.pos[2] + vp.at(1, 3);
                        c.w = vp.at(3, 0) * w.pos[0] + vp.at(3, 1) * w.pos[1] + vp.at(3, 2) * w.pos[2] + vp.at(3, 3);
                        SDL_Log("RB track meters: %s world %.1f %.1f %.1f view x %.3f y %.3f showing %d; now bar y %.3f fov %.1f", n, double(w.pos[0]), double(w.pos[1]),
                                double(w.pos[2]), c.w != 0 ? double(0.5f + 0.5f * c.x / c.w) : -1.0, c.w != 0 ? double(0.5f - 0.5f * c.y / c.w) : -1.0,
                                int(pose_.showing(o)), double(nowBarY_), double(camera_.yFov));
                    }
            }
        }
    }
    // GD09_BANDFIT=1: the camera and where track points land in pixels (card C45 fit).
    if (static int fitLogged = 0; fitLogged < 3 && SDL_getenv("GD09_BANDFIT") && nowMs > float(std::atof(SDL_getenv("GD09_BANDFIT")))) {
        ++fitLogged;
        const gfx::Mat4 vp = camera_.viewProj(false);
        const gfx::Mat4& cw = camera_.world;
        SDL_Log("BANDFIT %s slot %.1f cam pos %.3f %.3f %.3f x %.4f %.4f %.4f y %.4f %.4f %.4f z %.4f %.4f %.4f fov %.4f aspect %.4f bottom %.2f top %.2f slots %.3f %.3f", part_.c_str(),
                double(bandSlot_), double(cw.at(0, 3)), double(cw.at(1, 3)), double(cw.at(2, 3)), double(cw.at(0, 0)), double(cw.at(1, 0)), double(cw.at(2, 0)), double(cw.at(0, 1)),
                double(cw.at(1, 1)), double(cw.at(2, 1)), double(cw.at(0, 2)), double(cw.at(1, 2)), double(cw.at(2, 2)), double(camera_.yFov), double(camera_.aspect), double(bottomY_),
                double(topY_), double(slotX_[0]), double(slotX_[4]));
        for (const char* mn : {"streak_meter", "band_power_meter"})
            for (const scene::Object* o = obj(mn); o;) {
                const scene::Trans* t = gfx::transOf(o);
                const scene::Xfm l = pose_.local(o), w = pose_.world(o);
                SDL_Log("BANDFIT meter %s local pos %.3f %.3f %.3f rot %.3f %.3f %.3f / %.3f %.3f %.3f / %.3f %.3f %.3f world %.3f %.3f %.3f parent %s", o->name.c_str(), double(l.pos[0]),
                        double(l.pos[1]), double(l.pos[2]), double(l.rot[0]), double(l.rot[1]), double(l.rot[2]), double(l.rot[3]), double(l.rot[4]), double(l.rot[5]), double(l.rot[6]),
                        double(l.rot[7]), double(l.rot[8]), double(w.pos[0]), double(w.pos[1]), double(w.pos[2]), t ? t->parent.c_str() : "-");
                o = t && !t->parent.empty() ? obj(t->parent) : nullptr;
            }
        for (const scene::Object* o = cam_; o;) {
            const scene::Trans* t = gfx::transOf(o);
            const scene::Xfm l = pose_.local(o);
            SDL_Log("BANDFIT chain %s local pos %.2f %.2f %.2f rot %.3f %.3f %.3f / %.3f %.3f %.3f / %.3f %.3f %.3f parent %s", o->name.c_str(), double(l.pos[0]), double(l.pos[1]),
                    double(l.pos[2]), double(l.rot[0]), double(l.rot[1]), double(l.rot[2]), double(l.rot[3]), double(l.rot[4]), double(l.rot[5]), double(l.rot[6]), double(l.rot[7]),
                    double(l.rot[8]), t ? t->parent.c_str() : "-");
            o = t && !t->parent.empty() ? obj(t->parent) : nullptr;
        }
        for (float y : {bottomY_, 0.0f, 50.0f, topY_})
            for (float x : {-12.0f, 0.0f, 12.0f}) {
                const float px = vp.at(0, 0) * x + vp.at(0, 1) * y + vp.at(0, 3), py = vp.at(1, 0) * x + vp.at(1, 1) * y + vp.at(1, 3), pw = vp.at(3, 0) * x + vp.at(3, 1) * y + vp.at(3, 3);
                SDL_Log("BANDFIT %s pt %.1f %.1f -> %.1f %.1f", part_.c_str(), double(x), double(y), double((0.5f + 0.5f * px / pw) * 1280), double((0.5f - 0.5f * py / pw) * 720));
            }
    }
    if (static bool logged = false; !logged && SDL_getenv("GD09_TRACKLOG")) {
        logged = true;
        const gfx::Mat4 vp = camera_.viewProj(false);
        for (float y : {bottomY_, 0.0f, topY_}) {
            const float cy = vp.at(1, 1) * y + vp.at(1, 3), cw = vp.at(3, 1) * y + vp.at(3, 3);
            SDL_Log("RB track: y %.1f at screen %.3f (0 top .. 1 bottom), view %d x %d rect %.2f %.2f %.2f %.2f", double(y), double(0.5f - 0.5f * cy / cw),
                    viewW_, viewH_, double(rect[0]), double(rect[1]), double(rect[2]), double(rect[3]));
        }
        if (smasherGroup_) {
            SDL_Log("RB track: smasher group %s showing %d, %d objects", smasherGroup_->name.c_str(), int(pose_.showing(smasherGroup_)), int(smasherGroup_->objects.size()));
            std::function<void(const scene::Group*, int)> dump = [&](const scene::Group* g, int depth) {
                for (const std::string& n : g->objects) {
                    const scene::Object* o = g->dir ? g->dir->resolve(n) : nullptr;
                    if (!o) { SDL_Log("%*s%s: missing", depth * 2, "", n.c_str()); continue; }
                    const scene::Xfm w = pose_.world(o);
                    const scene::Trans* t = gfx::transOf(o);
                    SDL_Log("%*s%s %s showing %d at %.2f %.2f %.2f parent %s", depth * 2, "", o->cls.c_str(), n.c_str(), int(pose_.showing(o)), double(w.pos[0]), double(w.pos[1]),
                            double(w.pos[2]), t ? t->parent.c_str() : "-");
                    if (auto* sg = o->as<scene::Group>(); sg && depth < 3) dump(sg, depth + 1);
                }
            };
            dump(smasherGroup_, 1);
        }
        else SDL_Log("RB track: no smasher group");
    }

    // The draw group in its own order (GD09-070): static.grp's members as
    // the data lists them, the parts the view draws itself (the beat lines,
    // the smasher plate, the tails and gems, the smashers' effects) at
    // their group's place (drawPart).
    drawLog_.clear();
    curSong_ = &song, curPlayer_ = &player, curNowMs_ = nowMs;
    if (gfx::highwayLegacy()) {  // GD09_HWY_LEGACY=1: the order before GD09-070, for the walks' before numbers
        drawParticles_ = true;
        drawGroup(mr, cache, get<scene::Group>(drawGroup_), trackEnv_);
        drawParticles_ = false;
        drawBeatLines(mr, cache, song, nowMs), drawLog_.push_back("beat_markers.grp");
        drawGroup(mr, cache, smasherGroup_, trackEnv_), drawLog_.push_back("smasher_plate.mesh"), drawLog_.push_back("effects.grp");
        drawTails(mr, cache, player, nowMs), drawLog_.push_back("tails");
        drawGems(mr, cache, player, nowMs), drawLog_.push_back("gems");
        drawSmasherFx(mr, cache), drawLog_.push_back("effects.grp");
    } else {
        drawParticles_ = true;  // the deploy's spotlight flares in spotlight_draw.grp
        drawGroup(mr, cache, get<scene::Group>(drawGroup_), trackEnv_);
        drawParticles_ = false;
    }
    curSong_ = nullptr, curPlayer_ = nullptr;
    if (sub) r.device().setViewport(vx, vy, vw, vh);
    viewW_ = vw, viewH_ = vh;
}
