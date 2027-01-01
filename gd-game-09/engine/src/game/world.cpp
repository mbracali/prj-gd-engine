// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "game/world.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdint>
#include <map>
#include <cmath>
#include <functional>
#include <set>
#include <stdexcept>

#include "char/char_objects.h"
#include "data/game_data.h"
#include "audio/synth.h"
#include "game/band.h"
#include "game/crowd.h"
#include "render/rb_prop_anim.h"
#include "scene/anim.h"
#include "scene/ui_objects.h"
#include "scene/world_objects.h"
#include "scene/synth_objects.h"
#include "script/tasks.h"
#include "ui/sfx_args.h"

namespace {

constexpr float kHuge = 1e30f;

// config/macros.dta WORLDEVENTS (SYSTEMWORLDEVENTS) [C data]: the venue
// events; the world answers them (its EventTriggers) even when no trigger
// of this venue listens.
const std::set<std::string>& worldEvents() {
    static const std::set<std::string> s = {
        "chorus", "verse", "solo", "venue_effect", "excitement_bad", "excitement_okay", "excitement_great", "intro_skip",
        "intro_start", "intro_end", "kick_drum", "crash_symbal", "bass_hit", "post_switch_cam", "music_start", "game_over",
        "game_won", "game_lost", "campaign_won", "encore_lost", "crowd_update", "crowd_hide", "crowd_half_tempo",
        "crowd_double_tempo", "crowd_normal_tempo", "crowd_lighters_slow", "crowd_lighters_fast", "crowd_lighters_off",
        "build_streak", "single_player", "multi_player", "hit_p0_fret1", "hit_p0_fret2", "hit_p0_fret3", "hit_p0_fret4",
        "hit_p0_fret5", "hit_p1_fret1", "hit_p1_fret2", "hit_p1_fret3", "hit_p1_fret4", "hit_p1_fret5", "play_encore_fx",
        "skip_encore_fx", "encore_outro", "hit_snare", "hit_hihat", "peak_on", "peak_off", "star_power_ready",
        "star_power_start", "star_power_stop", "drummer_explode", "start",
        // Also events of the triggers on the disc that WORLDEVENTS does not list.
        "excitement_boot", "excitement_peak", "intro", "game_won_msg"};
    return s;
}

// The WorldDir's native methods not implemented yet (the camera director
// and lighting presets are game/camera_director.h and game/light_presets.h,
// through addNatives): they answer 0 and are reported as STUBs.
const std::set<std::string>& directorStubs() {
    // set_fullness / iterate_frac are the WorldCrowd's (game/crowd.h).
    static const std::set<std::string> s = {};
    return s;
}

std::string text(Interp& in, const Value& v) {
    const Value e = in.evalValue(v);
    return e.type == Value::Type::Object && e.object ? e.object->name() : e.str();
}

// A DataArray (header properties: alternating key, value) as script properties.
void propsFromHeader(Interp& in, const scene::ObjectHeader& h, std::map<std::string, Value>& props) {
    if (!h.hasProps) return;
    const auto& c = h.props.children;
    std::function<Value(const scene::DataNode&)> conv = [&](const scene::DataNode& n) -> Value {
        switch (n.type) {
        case 0: return Value::integer(int32_t(n.raw));
        case 1: return Value::real(n.asFloat());
        case 0x10: case 0x11: case 0x13: {
            std::vector<Value> v;
            for (const auto& k : n.children) v.push_back(conv(k));
            return Value::list(std::move(v));
        }
        case 0x12: return Value::string(n.str);
        default: return Value::symbol(n.str);
        }
    };
    (void)in;
    for (size_t i = 0; i + 1 < c.size(); i += 2) props[c[i].str] = conv(c[i + 1]);
}

// The (types (<type> ...)) entry for a class in an (objects ...) tree; the
// tree may hold several arrays of the class (#merge leaves them apart when
// they come from different files).
const DataNode* typeDef(const DataNode* objects, const std::string& cls, const std::string& type) {
    if (!objects || type.empty()) return nullptr;
    for (const DataNode& c : objects->children) {
        if (!c.isList() || c.children.empty() || !c.children[0].isText() || c.children[0].s != cls) continue;
        if (const DataNode* types = c.find("types"))
            if (const DataNode* t = types->find(type)) return t;
    }
    return nullptr;
}

}  // namespace

// ---- script objects --------------------------------------------------------

// `world`: the WorldDir's script type, then World::native.
class World::WorldObj : public ScriptObject {
public:
    explicit WorldObj(World& w) : ScriptObject("world", "WorldDir"), w_(w) {}
    bool handleNative(Interp&, const std::string& msg, std::vector<Value>& args, Value& r) override {
        bool handled = false;
        r = w_.native(msg, args, handled);
        return handled;
    }

private:
    World& w_;
};

// A venue object by name: animatables animate, drawables show and hide,
// EventTriggers trigger, proxy directories run their script type.
class World::VenueObj : public ScriptObject {
public:
    VenueObj(World& w, scene::Object* o) : ScriptObject(o->name, o->cls), w_(w), o_(o) {}
    scene::Object* object() const { return o_; }

    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        for (const ObjectHandler& h : w_.objectNatives_)
            if (msg != "get" && h(in, *o_, msg, args, r)) return true;
        if (msg == "animate") return animate(in, args), true;
        if (msg == "stop_animation") return w_.stopAnimation(o_), true;
        if (msg == "set_frame") return w_.setFrame(o_, args.empty() ? 0.0f : in.evalValue(args[0]).number()), true;
        if (msg == "frame") return r = Value::real(w_.currentFrame(o_)), true;
        if (msg == "end_frame") return r = Value::real(w_.endFrameOf(o_)), true;
        if (msg == "start_frame") return r = Value::real(w_.startFrameOf(o_)), true;
        if (msg == "is_animating") return r = Value::integer(w_.animating(o_) ? 1 : 0), true;
        if (msg == "set_showing") return w_.setShowing(o_, !args.empty() && in.evalValue(args[0]).truthy()), true;
        if (msg == "showing") return r = Value::integer(w_.pose_.showing(o_) ? 1 : 0), true;
        if (msg == "dir") return r = Value::obj(w_.script()), true;
        // RB's venue labels (world_objects.dta band_name_label; worldbase.dta's
        // intro cards): the text the venue view draws (render/venue_view.h).
        if ((msg == "set_localized" || msg == "set_text") && o_->cls == "BandLabel") {
            const std::string s = args.empty() ? std::string() : text(in, args[0]);
            w_.setLabelText(o_, s);
            if (w_.log) SDL_Log("world: %s %s '%s'", o_->name.c_str(), msg.c_str(), s.c_str());
            return true;
        }
        if (auto* t = o_->as<scene::EventTrigger>()) {
            if (msg == "trigger") return w_.trigger(t), true;
            if (msg == "enable") return w_.setTriggerEnabled(t, true), true;
            if (msg == "disable") return w_.setTriggerEnabled(t, false), true;
        }
        if (msg == "show_objects") return w_.showObjects(in, args), true;
        if (msg == "find") {
            if (w_.band)
                if (Band::Member* m = w_.band->memberOf(o_); m && m->script)
                    return r = in.send(m->script.get(), "find", args, false), true;
            scene::Object* f = args.empty() ? nullptr : w_.venue_.find(text(in, args[0]));
            return r = Value::obj(f ? w_.objectFor(f) : nullptr), true;
        }
        if ((o_->as<scene::Sfx>() || o_->as<scene::SequenceObj>()) && (msg == "play" || msg == "stop")) {
            if (w_.log) SDL_Log("world: sound %s %s", o_->name.c_str(), msg.c_str());
            if (msg == "stop") {
                if (w_.synth_) w_.synth_->stop(*o_);
                else in.onStub("world_sfx", o_->name + " " + msg, r);
                return true;
            }
            ++w_.stats_.sounds;
            // (volume {options get_fx_volume}) and the like (ui/sfx_args.h).
            const SfxArgs a = sfxArgs(in, args, 0);
            if (w_.silent) return true;
            if (w_.onSound) w_.onSound(o_->name);
            if (w_.synth_) w_.synth_->play(*o_, a.volume, a.pan, a.transpose);
            else in.onStub("world_sfx", o_->name + " " + msg, r);
            return true;
        }
        // The band's characters (M9): their methods answer 0 for now.
        if ((o_->cls == "Character" || o_->cls == "BandCharacter") && msg != "get" && msg != "set" && msg != "has" && msg != "name") {
            in.onStub(o_->name, msg, r);
            return true;
        }
        return false;
    }

    Value getProp(Interp& in, const std::string& key) override {
        std::vector<Value> a{Value::symbol(key)};
        Value r = Value::integer(0);
        for (const ObjectHandler& h : w_.objectNatives_)
            if (h(in, *o_, "get", a, r)) return r;
        return ScriptObject::getProp(in, key);
    }

private:
    // RndAnimatable `animate` options (GH2's OnAnimate [I: the option names
    // the disc's scripts use]): (range a b) (loop a b) (dest d) (period p)
    // (units u) (delay d) (blend b) (wait w) (scale s) (name n).
    void animate(Interp& in, std::vector<Value>& args) {
        AnimArgs a;
        for (const Value& raw : args) {
            const Value v = in.evalValue(raw);
            if (v.type != Value::Type::Array || !v.array || v.array->empty()) continue;
            const auto& l = *v.array;
            const std::string key = text(in, l[0]);
            auto num = [&](size_t k) { return k < l.size() ? in.evalValue(l[k]).number() : 0.0f; };
            if (key == "range" || key == "loop") {
                a.filter = true, a.start = num(1), a.end = num(2), a.type = key == "loop" ? 1 : 0;
            } else if (key == "dest") {
                a.fromCurrent = true, a.end = num(1);
            } else if (key == "period") {
                a.period = num(1);
            } else if (key == "units") {
                a.units = int(num(1));
            } else if (key == "delay") {
                a.delay = num(1);
            } else if (key == "blend") {
                a.blend = num(1);
            } else if (key == "wait") {
                a.wait = in.evalValue(l.size() > 1 ? l[1] : Value::integer(0)).truthy();
            } else if (key == "scale") {
                a.scale = num(1);
            }
        }
        w_.animate(o_, a);
    }

    World& w_;
    scene::Object* o_;
};

// One of the chain's directories (lighting, chars, geom): its RndDir type's
// handlers, and show_objects.
class DirScript : public ScriptObject {
public:
    DirScript(const std::string& name, std::function<void(Interp&, std::vector<Value>&)> show)
        : ScriptObject(name, "RndDir"), show_(std::move(show)) {}
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        if (msg == "show_objects") return show_(in, args), true;
        return false;
    }

private:
    std::function<void(Interp&, std::vector<Value>&)> show_;
};

// ---- World -----------------------------------------------------------------

World::World(Venue& venue, Interp* interp, const DataNode* objects) : venue_(venue), interp_(interp), objects_(objects) {
    const char* l = SDL_getenv("GD09_WORLDLOG");
    log = l && *l && *l != '0';
    if (!interp_) {
        own_ = std::make_unique<Interp>();
        interp_ = own_.get();
        loadOwnScripts();
    }
    for (const scene::Waypoint* w : venue_.all<scene::Waypoint>()) waypoints_.push_back(w);
    registerTriggers();
    attach();
    crowd_ = std::make_unique<Crowd>(*this);
}

void World::waypointToEnd(const scene::Waypoint* w) {
    auto it = std::find(waypoints_.begin(), waypoints_.end(), w);
    if (it == waypoints_.end()) return;
    waypoints_.erase(it);
    waypoints_.push_back(w);
}

World::~World() {
    stopHolding();
    if (synth_)
        for (const auto& p : venue_.parts()) synth_->forget(p.milo->root());
    if (synth_)
        for (const auto& p : venue_.proxies())
            if (p.milo) synth_->forget(p.milo->root());
    crowd_.reset();
    tasks_.clear();
    if (!interp_) return;
    interp_->tasks().killFor(world_.get());
    for (auto& [o, v] : objs_) interp_->tasks().killFor(v.get());
    interp_->unregisterName("world", world_.get());
    if (prevWorld_) interp_->registerAs("world", prevWorld_);
    if (Value& w = interp_->var("world"); w.type == Value::Type::Object && w.object == world_.get()) w = prevWorldVar_;
    interp_->resolver = prevResolver_;
}

void World::loadOwnScripts() {
    try {
        ScriptLoader loader(venue_.data());
        objects_ = &interp_->keep(loader.load("world/world_objects.dta"));
    } catch (const std::exception& e) {
        SDL_Log("world: world/world_objects.dta: %s", e.what());
    }
    // Objects the world's scripts ask for that only the game has: stubs
    // (the band, M9; player0's Star Power) so the scripts run.
    for (const char* name : {"player0", "player1"}) {
        auto s = std::make_unique<StubObject>(name, "Player");
        interp_->registerObject(s.get());
        dirObjs_.push_back(std::move(s));
    }
}

void World::attach() {
    world_ = std::make_unique<WorldObj>(*this);
    const scene::DirObj* wd = venue_.worldDir();
    // The venue's type is its WorldDir header type (arena, small1...).
    const std::string type = wd && !wd->header.type.empty() ? wd->header.type : venue_.name();
    if (const DataNode* def = typeDef(objects_, "WorldDir", type)) world_->setTypeDef(def, 1);
    else SDL_Log("world: no WorldDir type '%s' in the scripts", type.c_str());
    if (wd) propsFromHeader(*interp_, wd->header, world_->props);
    // The chain's RndDir types (lighting, chars, geom).
    for (const auto& p : venue_.parts()) {
        if (p.milo == &venue_.world()) continue;
        const auto* own = p.milo->root().self ? p.milo->root().self->as<scene::DirObj>() : nullptr;
        if (!own || own->header.type.empty()) continue;
        auto o = std::make_unique<DirScript>(p.milo->root().name, [this](Interp& in, std::vector<Value>& a) { showObjects(in, a); });
        if (const DataNode* def = typeDef(objects_, "RndDir", own->header.type)) o->setTypeDef(def, 1);
        propsFromHeader(*interp_, own->header, o->props);
        if (SDL_getenv("GD09_CROWDLOG")) SDL_Log("world: dir %s type %s (%s)", p.milo->root().name.c_str(), own->header.type.c_str(), o->typeDef() ? "scripted" : "no type");
        dirObjs_.push_back(std::move(o));
    }
    prevWorld_ = interp_->findObject("world");
    interp_->registerObject(world_.get());
    // $world: the world entered (WorldDir; band_objects.dta's start_shot
    // finds ProFilm_a.pp / override_blender.pp through it: unset, every shot
    // notified "postproc missing" and drew without them) [C data].
    prevWorldVar_ = interp_->var("world");
    interp_->var("world") = Value::obj(world_.get());
    prevResolver_ = interp_->resolver;
    interp_->resolver = [this](const std::string& name) -> ScriptObject* {
        if (prevResolver_)
            if (ScriptObject* o = prevResolver_(name)) return o;
        return resolveName(name);
    };
    // {waypoint_find flags} (0x821956C8 -> 0x821954F8): the first waypoint
    // of the global list with any of the flags.
    interp_->addBuiltin("waypoint_find", [this](Interp& in, const DataNode& c) {
        const uint32_t flags = uint32_t(in.evalArg(c, 1).integerValue());
        for (const scene::Waypoint* w : waypoints_)
            if (w->flags & flags) return Value::obj(objectFor(const_cast<scene::Waypoint*>(w)));
        return Value::integer(0);
    });
    // {waypoint_nearest object flags} (0x82195738 -> Waypoint::Nearest
    // 0x82195548): the waypoint with any of the flags nearest the object.
    interp_->addBuiltin("waypoint_nearest", [this](Interp& in, const DataNode& c) {
        const std::string name = text(in, in.evalArg(c, 1));
        const uint32_t flags = uint32_t(in.evalArg(c, 2).integerValue());
        scene::Xfm x;
        bool got = band && band->objectXfm(name, "", x);
        if (!got)
            if (const scene::Object* o = venue_.find(name)) x = pose_.world(o), got = true;
        if (!got) return Value::integer(0);
        const scene::Waypoint* best = nullptr;
        float bd = 1e30f;
        for (const scene::Waypoint* w : waypoints_) {
            if (!(w->flags & flags)) continue;
            const auto q = pose_.world(w).pos;
            const float dx = x.pos[0] - q[0], dy = x.pos[1] - q[1], dz = x.pos[2] - q[2];
            const float d = dy * dy + dx * dx + dz * dz;
            if (d < bd) bd = d, best = w;
        }
        return best ? Value::obj(objectFor(const_cast<scene::Waypoint*>(best))) : Value::integer(0);
    });
    // {waypoint_last w} (0x821957C0): w to the end of the global list (the
    // start waypoint after a teleport: later walks prefer the others).
    interp_->addBuiltin("waypoint_last", [this](Interp& in, const DataNode& c) {
        const std::string name = text(in, in.evalArg(c, 1));
        if (const scene::Waypoint* w = venue_.find<scene::Waypoint>(name)) waypointToEnd(w);
        return Value::integer(0);
    });
}

ScriptObject* World::script() { return world_.get(); }

ScriptObject* World::objectFor(scene::Object* o) {
    if (!o) return nullptr;
    auto& slot = objs_[o];
    if (!slot) {
        slot = std::make_unique<VenueObj>(*this, o);
        // A proxy directory runs its own milo's type (small1's bottle_throw).
        if (const Venue::Proxy* p = venue_.proxyOf(o)) {
            slot->nameScope = o->name;  // its own names (each bottle's throw_task)
            const auto* own = p->milo->root().self ? p->milo->root().self->as<scene::DirObj>() : nullptr;
            if (own && !own->header.type.empty())
                if (const DataNode* def = typeDef(objects_, "RndDir", own->header.type)) slot->setTypeDef(def, 1);
        }
        // Its class's script type by its header type (CamShot band: camshot.dta) [C data].
        if (!slot->typeDef() && !o->header.type.empty())
            if (const DataNode* def = typeDef(objects_, o->cls, o->header.type)) slot->setTypeDef(def, 1);
        propsFromHeader(*interp_, o->header, slot->props);
    }
    return slot.get();
}

ScriptObject* World::resolveName(const std::string& name) {
    if (name.empty()) return nullptr;
    for (const auto& d : dirObjs_)
        if (d->name() == name) return d.get();
    return objectFor(venue_.find(name));
}

void World::setClock(double seconds, double beats) {
    seconds_ = seconds;
    beats_ = beats;
    if (own_) {
        own_->tasks().setTime(kTaskSeconds, seconds);
        own_->tasks().setTime(kTaskBeats, beats);
        own_->tasks().setTime(kTaskUISeconds, seconds);
        own_->tasks().setTime(kTaskTutorialSeconds, seconds);
    } else if (interp_) {
        // The menus' interpreter: the game sets the TaskMgr's seconds from
        // the song before the world and the band poll (0x822CDEB8) [C]; the
        // UI keeps it there for the frame (UiManager::taskSeconds).
        interp_->tasks().setTime(kTaskSeconds, seconds);
    }
}

double World::now(int units) const { return units == kTaskBeats ? beats_ : seconds_; }

float World::framesPerUnit(int rate) {
    switch (rate) {
    case 1: return 480;  // k480_fpb
    case 3: return 1;    // k1_fpb
    default: return 30;  // k30_fps, k30_fps_ui, k30_fps_tutorial
    }
}

int World::unitsOf(int rate) { return rate == 1 || rate == 3 ? kTaskBeats : kTaskSeconds; }

void World::update() {
    if (own_) own_->tasks().poll();
    crowd_->update();
    // runTask only sets frames, so the list stays as it is while it runs.
    for (AnimTask& t : tasks_) runTask(t);
    tasks_.erase(std::remove_if(tasks_.begin(), tasks_.end(), [](const AnimTask& t) { return t.anim == nullptr; }), tasks_.end());
    for (size_t i = 0; i < deferredTriggers_.size() && i < 64; ++i) trigger(deferredTriggers_[i]);
    deferredTriggers_.clear();
    for (size_t i = 0; i < hides_.size();) {
        if (seconds_ >= hides_[i].at) {
            pose_.setShowing(hides_[i].object, false);
            if (onTriggerShowing) onTriggerShowing(hides_[i].object);
            hides_.erase(hides_.begin() + std::ptrdiff_t(i));
        } else {
            ++i;
        }
    }
}

// One step of an AnimTask: frames advance by fpu x scale per unit from its
// start; range tasks end on `to`, loop / shuttle tasks run until replaced.
void World::runTask(AnimTask& t) {
    const double n = now(t.units);
    if (n < t.startTime) return;
    const float len = std::fabs(t.to - t.from);
    const float dir = t.to >= t.from ? 1.0f : -1.0f;
    const float f = float((n - t.startTime) * double(t.fpu) * double(t.scale));
    float frame;
    bool done = false;
    if (t.type == 1 && len > 0) {
        frame = t.from + dir * std::fmod(f, len);
    } else if (t.type == 2 && len > 0) {
        float p = std::fmod(f, 2 * len);
        frame = t.from + dir * (p <= len ? p : 2 * len - p);
    } else if (f >= len) {
        frame = t.to;
        done = true;
    } else {
        frame = t.from + dir * f;
    }
    const scene::Object* anim = t.anim;
    setFrame(anim, frame);
    if (done) {
        if (log) SDL_Log("world: %s done at frame %g", anim->name.c_str(), double(frame));
        t.anim = nullptr;
    }
}

int World::rateOf(const scene::Object* o) const {
    if (auto* a = o->as<scene::TransAnim>()) return int(a->anim.rate);
    if (auto* a = o->as<scene::MatAnim>()) return int(a->anim.rate);
    if (auto* a = o->as<scene::AnimFilter>()) return int(a->animatable.rate);
    if (auto* a = o->as<scene::Group>()) return int(a->anim.rate);
    if (auto* a = o->as<scene::ParticleSys>()) return int(a->anim.rate);
    if (auto* a = o->as<scene::ParticleSysAnim>()) return int(a->anim.rate);
    if (auto* a = o->as<scene::EventAnim>()) return int(a->anim.rate);
    if (auto* a = o->as<scene::MeshAnim>()) return int(a->anim.rate);
    if (auto* a = o->as<scene::LightAnim>()) return int(a->anim.rate);
    if (auto* a = o->as<scene::EnvAnim>()) return int(a->anim.rate);
    if (auto* a = o->as<scene::CamShot>()) return int(a->anim.rate);
    if (auto* a = o->as<scene::LightPreset>()) return int(a->anim.rate);
    if (auto* a = o->as<scene::DirObj>(); a && a->hasRnd) return int(a->rnd.anim.rate);
    if (o->cls == "PropAnim") return int(propAnim(o).rate);
    return 0;
}

// RndAnimFilter::StartFrame / EndFrame (0x82207AF8 / 0x82207B80) [C]; a
// loop or shuttle filter runs until replaced [I].
float World::startFrameOf(const scene::Object* o) const {
    if (auto* f = o->as<scene::AnimFilter>()) {
        const float fpu = framesPerUnit(int(f->animatable.rate));
        float sc = f->scaleOf(fpu);
        if (sc == 0) sc = 1;
        return (f->start - (f->offset + (f->end < f->start ? f->start - f->end : 0.0f))) / sc;
    }
    return 0;  // [I] keyed anims start at 0
}

float World::endFrameOf(const scene::Object* o) const {
    if (auto* f = o->as<scene::AnimFilter>()) {
        if (f->type != 0) return kHuge;  // loop / shuttle filters run until replaced
        return f->endFrame(framesPerUnit(int(f->animatable.rate)));
    }
    if (auto* g = o->as<scene::Group>()) {
        float e = 0;
        static thread_local int depth = 0;
        if (depth > 16) return 0;
        ++depth;
        for (const std::string& n : g->objects)
            if (const scene::Object* c = g->dir ? g->dir->resolve(n) : nullptr; c && c != g) e = std::max(e, endFrameOf(c));
        --depth;
        return e;
    }
    if (o->as<scene::ParticleSys>()) return kHuge;  // [I] runs while shown
    if (auto* e = o->as<scene::EventAnim>()) return e->keys.empty() ? 0.0f : e->keys.back().frame;  // RB 0x822CE390 [C]
    if (o->cls == "PropAnim") return propAnim(o).last;
    if (auto* d = o->as<scene::DirObj>())
        if (const Venue::Proxy* p = venue_.proxyOf(d)) {
            float e = 0;
            p->milo->root().forEach([&](scene::Object& c) {
                if (c.as<scene::TransAnim>() || c.as<scene::MatAnim>()) e = std::max(e, gfx::ScenePose::endFrame(&c));
            });
            return e;
        }
    return gfx::ScenePose::endFrame(o);
}

void World::setFrame(const scene::Object* anim, float frame) {
    if (!anim) return;
    frames_[anim] = frame;
    if (auto* e = anim->as<scene::EventAnim>()) return eventAnimFrame(*e, frame);
    if (anim->cls == "PropAnim") return propAnimFrame(anim, frame);
    if (auto* f = anim->as<scene::AnimFilter>()) {
        if (const scene::Object* a = f->dir ? f->dir->resolve(f->anim) : nullptr; a && a != f) setFrame(a, f->filter(frame, framesPerUnit(int(f->animatable.rate))));
        return;
    }
    if (auto* g = anim->as<scene::Group>()) {
        static thread_local int depth = 0;
        if (depth > 16) return;
        ++depth;
        for (const std::string& n : g->objects)
            if (const scene::Object* c = g->dir ? g->dir->resolve(n) : nullptr; c && c != g) setFrame(c, frame);
        --depth;
        return;
    }
    if (auto* d = anim->as<scene::DirObj>()) {
        // A proxy directory: RndDir::SetFrame on its anims [I].
        if (const Venue::Proxy* p = venue_.proxyOf(d))
            p->milo->root().forEach([&](scene::Object& c) {
                if (c.as<scene::TransAnim>() || c.as<scene::MatAnim>() || c.as<scene::ParticleSysAnim>()) pose_.setFrame(&c, frame);
            });
        return;
    }
    pose_.setFrame(anim, frame);
}

// RB2's PropAnim (rev 9, render/rb_prop_anim.h) on the venue's objects:
// the music-video venues' Screenmask_FX.anim (mask colours), intro_black /
// win_black (the black mask's showing and alpha), film_grain_recanim (the
// dust strip's scroll, its mat's colour and texture), snow_vhold, the
// countdown, char_strobe* (the band environs' levels). Keys between frames:
// linear for interpolation 1, else the earlier key [I]; before the first
// key the first, after the last the last [I].
const World::PropAnimData& World::propAnim(const scene::Object* o) const {
    auto [it, fresh] = propAnims_.try_emplace(o);
    if (fresh) {
        float end = 0;
        rbprop::parse(o->record, it->second.sets, &end, &it->second.rate);
        for (const rbprop::KeySet& k : it->second.sets)
            for (const rbprop::Key& key : k.keys) it->second.last = std::max(it->second.last, key.frame);
    }
    return it->second;
}

// gd09 C16 (r9 2.2): Trans position / rotation / scale (the local transform;
// rotation keeps the scale, scale keeps the rotation; quaternions nlerp'd
// when the set is linear), a Mesh's `mat`, a Mat's tex_xfm x / z / scales,
// blend and an empty diffuse_tex, an Environ's ambient_color. True when handled.
bool World::propAnim2(const scene::Object* anim, const rbprop::KeySet& k, size_t i, float frame, const rbprop::Key& v, scene::Object* o) {
    const std::string& pr = k.prop;
    if ((pr == "position" || pr == "rotation" || pr == "scale") && gfx::transOf(o)) {
        scene::Xfm x = pose_.local(o);
        auto rowLen = [&](int r) { return std::sqrt(x.rot[size_t(r * 3)] * x.rot[size_t(r * 3)] + x.rot[size_t(r * 3 + 1)] * x.rot[size_t(r * 3 + 1)] + x.rot[size_t(r * 3 + 2)] * x.rot[size_t(r * 3 + 2)]); };
        if (pr == "position") {
            if (k.type == 5) x.pos = {v.v[0], v.v[1], v.v[2]};
            else if (k.sub == "x" || k.sub == "y" || k.sub == "z") x.pos[size_t(k.sub[0] - 'x')] = v.v[0];
            else return false;
        } else if (pr == "rotation") {
            if (k.type != 4) return false;
            scene::Quat q{v.v[0], v.v[1], v.v[2], v.v[3]};
            if (k.interp == 1 && i + 1 < k.keys.size() && frame > k.keys[i].frame) {
                const rbprop::Key& a = k.keys[i];
                const rbprop::Key& b = k.keys[i + 1];
                const float span = b.frame - a.frame, t = span > 0 ? std::clamp((frame - a.frame) / span, 0.0f, 1.0f) : 1.0f;
                const float dot = a.v[0] * b.v[0] + a.v[1] * b.v[1] + a.v[2] * b.v[2] + a.v[3] * b.v[3], sg = dot < 0 ? -1.0f : 1.0f;
                float l = 0;
                for (size_t c = 0; c < 4; ++c) q[c] = a.v[c] + (sg * b.v[c] - a.v[c]) * t, l += q[c] * q[c];
                l = std::sqrt(l);
                if (l > 1e-6f)
                    for (float& c : q) c /= l;
            }
            const float s0 = rowLen(0), s1 = rowLen(1), s2 = rowLen(2);
            scene::quatToRot(q, x.rot);
            const float sc[3] = {s0, s1, s2};
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 3; ++c) x.rot[size_t(r * 3 + c)] *= sc[r] > 1e-6f ? sc[r] : 1.0f;
        } else {
            std::array<float, 3> sc{};
            if (k.type == 5) sc = {v.v[0], v.v[1], v.v[2]};
            else if (k.sub == "x" || k.sub == "y" || k.sub == "z") sc = {rowLen(0), rowLen(1), rowLen(2)}, sc[size_t(k.sub[0] - 'x')] = v.v[0];
            else return false;
            for (int r = 0; r < 3; ++r) {
                const float l = rowLen(r);
                for (int c = 0; c < 3; ++c) x.rot[size_t(r * 3 + c)] = l > 1e-6f ? x.rot[size_t(r * 3 + c)] / l * sc[size_t(r)] : (r == c ? sc[size_t(r)] : 0.0f);
            }
        }
        pose_.setLocal(o, x);
        return true;
    }
    if (pr == "mat" && k.type == 2 && o->as<scene::Mesh>()) {
        const scene::Mat* m = nullptr;
        if (!v.name.empty()) {
            m = anim->dir ? anim->dir->resolve<scene::Mat>(v.name) : nullptr;
            if (!m && o->dir) m = o->dir->resolve<scene::Mat>(v.name);
            if (!m) m = venue_.find<scene::Mat>(v.name);
        }
        pose_.setMeshMat(o, m);
        return true;
    }
    if (auto* m = o->as<scene::Mat>()) {
        auto& st = pose_.matState(m);
        if (pr == "tex_xfm" && (k.sub == "x" || k.sub == "z")) {
            if (!st.hasXfm) st.texXfm = m->texXfm, st.hasXfm = true;
            st.texXfm.pos[k.sub == "x" ? 0 : 2] = v.v[0];
            return true;
        }
        if (pr == "tex_xfm" && (k.sub == "x_scale" || k.sub == "y_scale" || k.sub == "z_scale")) {
            if (!st.hasXfm) st.texXfm = m->texXfm, st.hasXfm = true;
            const int r = k.sub[0] - 'x';
            auto& R = st.texXfm.rot;
            const float l = std::sqrt(R[size_t(r * 3)] * R[size_t(r * 3)] + R[size_t(r * 3 + 1)] * R[size_t(r * 3 + 1)] + R[size_t(r * 3 + 2)] * R[size_t(r * 3 + 2)]);
            for (int c = 0; c < 3; ++c) R[size_t(r * 3 + c)] = l > 1e-6f ? R[size_t(r * 3 + c)] / l * v.v[0] : (r == c ? v.v[0] : 0.0f);
            return true;
        }
        if (pr == "blend" && (k.type == 6 || k.type == 2)) {
            static const char* const kNames[] = {"kBlendDest", "kBlendSrc", "kBlendAdd", "kBlendSrcAlpha", "kBlendSrcAlphaAdd", "kBlendSubtract", "kBlendMultiply", "kBlendPreMultAlpha"};
            for (int b = 0; b < 8; ++b)
                if (v.name == kNames[b]) st.hasBlend = true, st.blend = b;
            return true;
        }
        if (pr == "blend" && k.type == 0) {
            st.hasBlend = true, st.blend = int(v.v[0] + 0.5f);
            return true;
        }
        if (pr == "diffuse_tex" && v.name.empty()) {
            st.tex = nullptr, st.texCleared = true;
            return true;
        }
        if (pr == "diffuse_tex") st.texCleared = false;  // the existing setter takes the name
        return false;
    }
    if (auto* e = o->as<scene::Environ>(); e && pr == "ambient_color") {
        auto& st = pose_.envState(e);
        st.hasAmbient = true, st.ambient = {v.v[0], v.v[1], v.v[2], 1};
        return true;
    }
    return false;
}

void World::propAnimFrame(const scene::Object* anim, float frame) {
    static const bool off = SDL_getenv("GD09_PROPANIM_OFF") != nullptr;
    if (off) return;
    const PropAnimData& d = propAnim(anim);
    if (static const bool kl = SDL_getenv("GD09_ENVKEYLOG") != nullptr; kl) {
        static std::map<const scene::Object*, float> lastF;
        if (auto it = lastF.find(anim); it == lastF.end() || std::fabs(it->second - frame) > 20) {
            lastF[anim] = frame;
            SDL_Log("propanim: %s@%zu (dir %s) frame %.1f, %zu key sets", anim->name.c_str(), size_t(reinterpret_cast<uintptr_t>(anim)),
                    anim->dir ? anim->dir->name.c_str() : "-", double(frame), d.sets.size());
        }
    }
    for (const rbprop::KeySet& k : d.sets) {
        if (k.keys.empty()) continue;
        // The value at `frame`.
        size_t i = 0;
        while (i + 1 < k.keys.size() && k.keys[i + 1].frame <= frame) ++i;
        rbprop::Key v = k.keys[i];
        if (frame > k.keys[i].frame && i + 1 < k.keys.size() && k.interp == 1 && (k.type == 0 || k.type == 1 || k.type == 5)) {
            const rbprop::Key& b = k.keys[i + 1];
            const float span = b.frame - k.keys[i].frame;
            const float t = span > 0 ? (frame - k.keys[i].frame) / span : 1.0f;
            for (size_t c = 0; c < 4; ++c) v.v[c] = k.keys[i].v[c] + (b.v[c] - k.keys[i].v[c]) * t;
        } else if (frame < k.keys[0].frame) {
            v = k.keys[0];
        }
        scene::Object* o = nullptr;
        if (!k.target.empty()) {
            o = anim->dir ? const_cast<scene::Object*>(anim->dir->resolve(k.target)) : nullptr;
            if (!o) o = const_cast<scene::Object*>(venue_.find(k.target));
        }
        // gd09 C16 (r9 2.2): the dreamscape PropAnim properties.
        // GD09_PROPANIM2_LEGACY=1: not applied, as before.
        static const bool prop2Legacy = SDL_getenv("GD09_PROPANIM2_LEGACY") != nullptr;
        if (!prop2Legacy && o && propAnim2(anim, k, i, frame, v, o)) continue;
        if (k.prop == "showing" && o) {
            pose_.setShowing(o, v.v[0] > 0.5f);
        } else if (auto* sm = o ? o->as<scene::ScreenMask>() : nullptr) {
            if (k.prop == "color") sm->color = {v.v[0], v.v[1], v.v[2], sm->color[3]};
            else if (k.prop == "alpha") sm->color[3] = v.v[0];
            else if (k.prop == "screen_rect" && k.sub == "y") sm->screenRect[1] = v.v[0];
            else if (k.prop == "screen_rect" && k.sub == "x") sm->screenRect[0] = v.v[0];
        } else if (auto* m = o ? o->as<scene::Mat>() : nullptr) {
            auto& st = pose_.matState(m);
            if (k.prop == "color") {
                st.hasColor = true;
                for (int c = 0; c < 3; ++c) st.rgb[c] = v.v[size_t(c)];
            } else if (k.prop == "alpha") {
                st.hasAlpha = true, st.alpha = v.v[0];
            } else if (k.prop == "diffuse_tex" && !v.name.empty()) {
                if (const scene::Tex* t = m->dir ? m->dir->resolve<scene::Tex>(v.name) : nullptr) st.tex = t;
            } else if (k.prop == "tex_xfm" && k.sub == "y") {
                if (!st.hasXfm) st.texXfm = m->texXfm, st.hasXfm = true;
                st.texXfm.pos[1] = v.v[0];
            } else if (k.prop == "tex_xfm" && k.sub == "yaw" && !SDL_getenv("GD09_TEXYAW_LEGACY")) {
                // C52 (docs/spec/gd09_render_misc.md A.4): the yaw setter keeps
                // the stored scale (each row's length) and rebuilds the matrix
                // as scale x rotation about z, rows s0 (cos, sin, 0), s1 (-sin,
                // cos, 0) [I: the order; snow_vhold.mat's stored rows give
                // -89 degrees this way, its keys run -80..-118].
                // GD09_TEXYAW_LEGACY=1: not applied.
                if (!st.hasXfm) st.texXfm = m->texXfm, st.hasXfm = true;
                auto& r = st.texXfm.rot;
                const float s0 = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]), s1 = std::sqrt(r[3] * r[3] + r[4] * r[4] + r[5] * r[5]);
                const float a = v.v[0] * 3.14159265f / 180.0f, c = std::cos(a), sn = std::sin(a);
                r[0] = s0 * c, r[1] = s0 * sn, r[2] = 0;
                r[3] = -s1 * sn, r[4] = s1 * c, r[5] = 0;
            }
        } else if (auto* e = o ? o->as<scene::Environ>() : nullptr) {
            // The colour adjust's inputs (char_strobe*: in_lo / in_hi swap,
            // the band's silhouettes flip black / white): scene_gpu rebuilds
            // the level part of the ColorXfm from them.
            auto& st = pose_.envState(e);
            std::array<float, 4>* lv = k.prop == "in_lo" ? &st.inLo : k.prop == "in_hi" ? &st.inHi : k.prop == "out_lo" ? &st.outLo
                                     : k.prop == "out_hi" ? &st.outHi : nullptr;
            if (lv) {
                if (!st.hasLevels) st.inLo = e->colorXfm.inLo, st.inHi = e->colorXfm.inHi, st.outLo = e->colorXfm.outLo, st.outHi = e->colorXfm.outHi;
                st.hasLevels = true;
                *lv = {v.v[0], v.v[1], v.v[2], v.v[3]};
            }
            // gd09 C22 (r14 2) [C data]: the five float inputs too (Come
            // Together's Char_colors.anim saturation / contrast / lightness
            // on the member envs, the studio's color_BW_shift.anim, Hello
            // Goodbye's rainbow_screen.env hue); scene_gpu rebuilds the
            // whole transform. GD09_ENVHSL_LEGACY=1: dropped (levels only).
            static const bool hslLegacy = SDL_getenv("GD09_ENVHSL_LEGACY") != nullptr;
            float* num = k.prop == "hue" ? &st.hue : k.prop == "saturation" ? &st.saturation : k.prop == "lightness" ? &st.lightness
                       : k.prop == "contrast" ? &st.contrast : k.prop == "brightness" ? &st.brightness : nullptr;
            if (num && !hslLegacy && k.type == 0) {
                if (!st.hasHsl) {
                    const auto& c = e->colorXfm;
                    st.hue = c.hue, st.saturation = c.saturation, st.lightness = c.lightness, st.contrast = c.contrast, st.brightness = c.brightness;
                }
                st.hasHsl = true;
                *num = v.v[0];
            }
            if ((num || lv) && SDL_getenv("GD09_ENVKEYLOG")) {
                static std::map<std::string, float> last;
                const std::string key = e->name + "@" + std::to_string(reinterpret_cast<uintptr_t>(e)) + "." + k.prop;
                if (auto it = last.find(key); it == last.end() || std::fabs(it->second - v.v[0]) > 0.5f) {
                    last[key] = v.v[0];
                    SDL_Log("envkey: %s %s = %.3f %.3f %.3f (anim %s frame %.1f)", key.c_str(), k.prop.c_str(), double(v.v[0]), double(v.v[1]), double(v.v[2]),
                            anim ? anim->name.c_str() : "-", double(frame));
                }
            }
        } else if (auto* pp = o ? o->as<scene::PostProc>() : nullptr) {
            // C36: a key on a PostProc sets that property (docs/spec/
            // gd09_postproc_fx.md section 3 / 8.2, rev 2) [C]; a colour
            // parameter rebuilds the whole ColorXfm from all of them
            // (video_01's [verse] verse_chorus.anim frame 0: contrast 0,
            // saturation 0 -> identity; video_04's [chorus] frame 1), the
            // hall-of-time colour follows kick_anim / snare_anim /
            // post_proc_color_switches. GD09_PP_PROPANIM=0: not applied.
            static const bool ppOff = [] {
                const char* e = SDL_getenv("GD09_PP_PROPANIM");
                return e && *e == '0';
            }();
            if (!ppOff) {
                const std::string& pr = k.prop;
                std::array<float, 4>* lv = pr == "in_lo" ? &pp->levels[0] : pr == "in_hi" ? &pp->levels[1] : pr == "out_lo" ? &pp->levels[2]
                                         : pr == "out_hi" ? &pp->levels[3] : nullptr;
                float* num = pr == "hue" ? &pp->hue : pr == "saturation" ? &pp->saturation : pr == "lightness" ? &pp->lightness
                           : pr == "contrast" ? &pp->contrast : pr == "brightness" ? &pp->brightness : nullptr;
                if (lv || num) {
                    bool changed = !pp->xfmRebuilt;
                    if (lv) {
                        for (size_t c = 0; c < 4; ++c) {
                            changed = changed || (*lv)[c] != v.v[c];
                            (*lv)[c] = v.v[c];
                        }
                    } else {
                        changed = changed || *num != v.v[0];
                        *num = v.v[0];
                    }
                    if (changed) scene::rebuildColorXfm(*pp);
                } else if (pr == "hall_of_time_color") {
                    pp->hallColor = {v.v[0], v.v[1], v.v[2], v.v[3]};
                } else if (pr == "hall_of_time_rate") {
                    pp->hallRate = v.v[0];
                } else if (pr == "hall_of_time_mix") {
                    pp->hallMix = v.v[0];
                } else if (pr == "hall_of_time_solid") {
                    pp->hallSolid = v.v[0] > 0.5f;
                } else if (pr == "mirror") {
                    pp->mirror = v.v[0];
                } else if (pr == "noise_intensity") {
                    pp->noiseIntensity = v.v[0];
                } else if (pr == "noise_base_scale") {
                    if (k.sub == "y") pp->noiseBaseScale[1] = v.v[0];
                    else if (k.sub == "x") pp->noiseBaseScale[0] = v.v[0];
                    else pp->noiseBaseScale = {v.v[0], v.v[1]};
                } else if (pr == "noise_map" && k.type == 2) {
                    pp->noiseMap = v.name;
                } else if (pr == "num_levels") {
                    pp->posterLevels = v.v[0];
                } else if (pr == "min_intensity") {
                    pp->posterMin = v.v[0];
                } else if (pr == "emulate_fps") {
                    pp->emulateFps = v.v[0];
                } else if (SDL_getenv("GD09_VENUELOG")) {
                    static std::set<std::string> seen;
                    if (seen.insert(pr + "/" + k.sub).second) SDL_Log("world: PostProc key %s.%s %s not applied", pp->name.c_str(), pr.c_str(), k.sub.c_str());
                }
            }
        } else if (auto* ps = o ? o->as<scene::ParticleSys>() : nullptr; ps && k.prop == "frame" && k.type == 0) {
            // gd09 C22 (r14 5) [C data]: Yellow Submarine's bubble01..06.anim
            // key mr_bubbles0N.part `frame` 0 -> 101..120: the system's own
            // time (render/particles.h setKeyedFrame).
            // GD09_PARTFRAME_LEGACY=1: not applied.
            static const bool partFrameLegacy = SDL_getenv("GD09_PARTFRAME_LEGACY") != nullptr;
            if (!partFrameLegacy) pose_.setKeyedFrame(ps, v.v[0]);
        } else if (auto* l = o ? o->as<scene::Light>() : nullptr) {
            // gd09 C22 (r14 6) [C data]: range (abbeyroad01 room_lights.anim's
            // back_wall.lit 235 / 140 / 161), intensity, top / bottom radius
            // and texture (the ocean's spot_switch) too.
            // GD09_LIGHTKEYS_LEGACY=1: only the colour.
            static const bool lightKeysLegacy = SDL_getenv("GD09_LIGHTKEYS_LEGACY") != nullptr;
            auto& st = pose_.lightState(l);
            if (k.prop == "color") {
                st.hasColor = true, st.color = {v.v[0], v.v[1], v.v[2], 1};
            } else if (lightKeysLegacy) {
            } else if (k.prop == "range" && k.type == 0) {
                st.hasRange = true, st.range = v.v[0];
            } else if (k.prop == "intensity" && k.type == 0) {
                st.hasIntensity = true, st.intensity = v.v[0];
            } else if (k.prop == "topradius" && k.type == 0) {
                st.hasTopRadius = true, st.topRadius = v.v[0];
            } else if (k.prop == "botradius" && k.type == 0) {
                st.hasBotRadius = true, st.botRadius = v.v[0];
            } else if (k.prop == "texture") {
                st.hasTexture = true, st.texture = v.name;
            }
        } else if (o && o->as<scene::TexRenderer>() && k.prop == "draw" && k.type == 2) {
            // The object the renderer draws into its texture (RB2's video_03:
            // render_tex_targets.anim, frame 0..3 = the member on the screens)
            // [C data: the key's object name; I: render/venue_view.cpp draws it].
            texDraws_[o] = v.name;
        } else if (k.type == 2 && (k.prop == "event" || k.prop.empty()) && !v.name.empty() && (k.target.empty() || o == nullptr || o->as<scene::DirObj>())) {
            // An object key naming a trigger (countdown.anim's needle): fired
            // once when the key is reached [I].
            auto& last = propEvents_[&k];
            if (last != i + 1) {
                last = i + 1;
                if (const auto* t = venue_.find<scene::EventTrigger>(v.name)) deferredTriggers_.push_back(t);  // after the task loop
            }
        }
    }
}

// EventAnim::SetFrame (RB 0x822CE3A0) [C]: the keys from the last frame set
// (inclusive) up to `frame` fire their triggers, each the named trigger of
// the named WorldInstance (proxy); the last frame becomes `frame`. Nothing
// resets it on a new start (no StartAnim of its own) [C: the vtable's
// StartAnim / EndAnim are the empty defaults]; it starts at 0 [I: the
// constructor not read].
void World::eventAnimFrame(const scene::EventAnim& e, float frame) {
    auto [it, fresh] = eventAnimLast_.emplace(&e, 0.0f);
    const float last = it->second;
    for (const auto& k : e.keys) {
        if (k.frame > frame) break;
        if (k.frame < last) continue;
        for (const auto& [proxy, trig] : k.events) {
            const scene::Object* o = venue_.find(proxy);
            const Venue::Proxy* p = o ? venue_.proxyOf(o) : nullptr;
            const scene::EventTrigger* t = p ? p->milo->root().resolve<scene::EventTrigger>(trig) : nullptr;
            if (log) SDL_Log("world: %s at %g: %s %s%s", e.name.c_str(), double(k.frame), proxy.c_str(), trig.c_str(), t ? "" : " (not found)");
            ++stats_.eventAnimTriggers;
            if (t) trigger(t);
        }
    }
    it->second = frame;
}

float World::currentFrame(const scene::Object* anim) const {
    auto it = frames_.find(anim);
    return it == frames_.end() ? 0.0f : it->second;
}

void World::animate(const scene::Object* anim, const AnimArgs& a) {
    if (!anim) return;
    stopAnimation(anim);
    AnimTask t;
    t.anim = anim;
    const int rate = a.rate >= 0 ? a.rate : rateOf(anim);
    t.units = a.units >= 0 ? (a.units == kTaskBeats ? kTaskBeats : kTaskSeconds) : unitsOf(rate);
    t.fpu = framesPerUnit(rate);
    t.type = a.type;
    if (a.filter) {
        t.filtered = true;
        t.from = a.start, t.to = a.end;
        // A looping trigger range far short of a PropAnim's own keys
        // (video_02's game_start.trig: Screenmask_FX.anim 0..20 at 30 fps,
        // its keys 0..480 at 480 per beat, the backgrounds' colour change at
        // 240): the anim's own keys at its own rate [I, C19: the original's
        // backgrounds change on the beat; with the range they never left
        // the first key: yellow 59% of the poster frames vs the original's
        // 25%]. GD09_PROPANIM_RANGE=1 keeps the trigger's range.
        // C46: the trigger's range is kept by default. With the video_02
        // masks drawn in the traced order (transitions_fake's green last),
        // the original's We Got the Beat holds one yellow background for up
        // to 10.5 s (48.5 .. 59.0 s of the 15 Hz recording), never flipping on
        // the beat; the cyan stretches are shots showing ScreenMask_blue. The
        // range kept: yellow 28.6 / cyan 25.5 % (orig 35.5 / 17.8) vs 15.5 /
        // 32.5 % with the anim's full keys. GD09_PROPANIM_FULL=1: the C19 rule.
        static const bool keepRange = SDL_getenv("GD09_PROPANIM_FULL") == nullptr || SDL_getenv("GD09_PROPANIM_RANGE") != nullptr;
        if (!keepRange && a.type == 1 && anim->cls == "PropAnim") {
            const PropAnimData& d = propAnim(anim);
            if (d.last > 0 && std::max(a.start, a.end) < 0.25f * d.last) {
                t.from = 0, t.to = d.last;
                t.fpu = framesPerUnit(int(d.rate));
                t.units = unitsOf(int(d.rate));
            }
        }
        const float len = std::fabs(t.to - t.from);
        t.scale = a.period > 0 ? (len > 0 ? len / (a.period * t.fpu) : 1.0f) : (a.scale != 0 ? std::fabs(a.scale) : 1.0f);
    } else if (a.fromCurrent) {
        t.from = currentFrame(anim), t.to = a.end;
        const float len = std::fabs(t.to - t.from);
        t.scale = a.period > 0 ? (len > 0 ? len / (a.period * t.fpu) : 1.0f) : 1.0f;
        t.type = 0;
    } else {
        t.from = startFrameOf(anim), t.to = endFrameOf(anim);
        t.scale = a.scale != 0 ? std::fabs(a.scale) : 1.0f;
        t.type = 0;
    }
    t.startTime = now(t.units) + double(std::max(0.0f, a.delay));
    ++stats_.animsStarted;
    tasks_.push_back(t);
    // The first frame now (an anim started this frame shows its start).
    if (a.delay <= 0) {
        AnimTask& added = tasks_.back();
        runTask(added);
        if (!added.anim) tasks_.pop_back();
    }
}

// C52 (docs/spec/gd09_render_misc.md A.4 / A.6): snow_vhold.anim runs from
// song_start.trig (loop 0..500) but its frame 0 lines up with the fail
// static's first frame: the LOSE shot coop_lose02 shows Snow_Vhold.mask
// and the band rolls from there. A shot that shows a mask restarts the
// running PropAnims keying it or its materials (the mat and its
// next_pass chain) [I: the trigger the original uses for it is not known;
// the capture fixes the alignment]. GD09_SHOWRESTART_LEGACY=1: not done.
void World::restartAnimsKeying(const scene::Object* shown) {
    static const bool legacy = SDL_getenv("GD09_SHOWRESTART_LEGACY") != nullptr;
    if (legacy || !shown) return;
    std::unordered_set<std::string> names{shown->name};
    if (const auto* sm = shown->as<scene::ScreenMask>(); sm && sm->dir && !sm->mat.empty()) {
        const scene::Mat* m = sm->dir->resolve<scene::Mat>(sm->mat);
        for (int i = 0; m && i < 4; ++i) {
            names.insert(m->name);
            const scene::Mat* n = m->nextPass.empty() || !m->dir ? nullptr : m->dir->resolve<scene::Mat>(m->nextPass);
            m = n != m ? n : nullptr;
        }
    }
    for (AnimTask& t : tasks_) {
        if (!t.anim || t.anim->cls != "PropAnim") continue;
        const PropAnimData& d = propAnim(t.anim);
        const bool keys = std::any_of(d.sets.begin(), d.sets.end(), [&](const rbprop::KeySet& k) { return names.count(k.target) != 0; });
        if (!keys) continue;
        t.startTime = now(t.units);
        runTask(t);
        if (SDL_getenv("GD09_TRIGLOG")) SDL_Log("world: %s restarted (%s shown)", t.anim->name.c_str(), shown->name.c_str());
    }
}

void World::stopAnimation(const scene::Object* anim) {
    tasks_.erase(std::remove_if(tasks_.begin(), tasks_.end(), [&](const AnimTask& t) { return t.anim == anim; }), tasks_.end());
}

void World::stopAnimations(const std::unordered_set<const scene::Object*>& anims) {
    tasks_.erase(std::remove_if(tasks_.begin(), tasks_.end(), [&](const AnimTask& t) { return anims.count(t.anim) != 0; }), tasks_.end());
    for (const scene::Object* a : anims) frames_.erase(a);
}

bool World::animating(const scene::Object* anim) const {
    return std::any_of(tasks_.begin(), tasks_.end(), [&](const AnimTask& t) { return t.anim == anim; });
}

// ---- EventTriggers ----------------------------------------------------------

void World::registerTriggers() {
    // The chain's triggers answer world events, and so do the WorldInstances'
    // (proxies'): EventTrigger RegisterEvents (RB 0x8220C770) [C] adds the
    // trigger as a sink of its own directory (dynamic_cast<MsgSource*>(Dir()))
    // for its trigger / enable / disable / wait_for events, and the shared
    // fx milos' triggers listen for world events (24 on "start": the win
    // fountains' start_hide.trig hides their shared.grp; game_won, bonusfx,
    // bre_success, intro_end) [C data]; the path from the WorldDir's events
    // to an instance directory is [I]. A proxy's triggers also answer its
    // proxy calls (proxyCall). One registration per milo (instances of one
    // file share it here).
    std::vector<scene::Milo*> milos;
    for (const auto& p : venue_.parts()) milos.push_back(p.milo);
    for (const auto& p : venue_.proxies())
        if (std::find(milos.begin(), milos.end(), p.milo) == milos.end()) milos.push_back(p.milo);
    for (scene::Milo* m : milos)
        m->root().forEach([&](scene::Object& o) {
            auto* t = o.as<scene::EventTrigger>();
            if (!t || !t->decoded) return;
            triggers_[t] = {};
            for (const auto& e : t->triggerEvents) byEvent_.emplace(e, t);
            for (const auto& e : t->enableEvents) byEnable_.emplace(e, t);
            for (const auto& e : t->disableEvents) byDisable_.emplace(e, t);
            for (const auto& e : t->waitForEvents) byWaitFor_.emplace(e, t);
        });
}

void World::fire(const std::string& event) {
    ++stats_.eventsFired;
    ++stats_.events[event];
    for (auto [it, end] = byEnable_.equal_range(event); it != end; ++it) triggers_[it->second].enabled = true;
    for (auto [it, end] = byDisable_.equal_range(event); it != end; ++it) triggers_[it->second].enabled = false;
    std::vector<const scene::EventTrigger*> run;
    for (auto [it, end] = byWaitFor_.equal_range(event); it != end; ++it)
        if (triggers_[it->second].armed) {
            triggers_[it->second].armed = false;
            run.push_back(it->second);
        }
    for (auto [it, end] = byEvent_.equal_range(event); it != end; ++it) {
        const scene::EventTrigger* t = it->second;
        TriggerState& st = triggers_[t];
        if (!st.enabled) continue;
        if (!t->waitForEvents.empty()) {
            st.armed = true;
            continue;
        }
        run.push_back(t);
    }
    for (const scene::EventTrigger* t : run) {
        if (log) SDL_Log("world: %s -> %s", event.c_str(), t->name.c_str());
        trigger(t);
    }
}

void World::setTriggerEnabled(const scene::EventTrigger* t, bool on) { triggers_[t].enabled = on; }

// EventTrigger::Trigger (0x82257d00) [I: order of the parts].
bool World::playSound(const std::string& name, const scene::Directory* from, float volumeDb, float pan, float transpose) {
    const scene::Object* o = from ? from->resolve(name) : nullptr;
    if (!o) o = venue_.find(name);
    if (!o || (!o->as<scene::Sfx>() && !o->as<scene::SequenceObj>())) {
        interp_->onStub("world_sfx", name + " play (not in the bank)", Value::integer(0));
        return false;
    }
    ++stats_.sounds;
    if (silent) return true;
    if (onSound) onSound(name);
    if (synth_) synth_->play(*o, volumeDb, pan, transpose);
    else interp_->onStub("world_sfx", name + " play", Value::integer(0));
    return true;
}

void World::stopSound(const std::string& name) {
    if (const scene::Object* o = venue_.find(name); o && synth_) synth_->stop(*o);
}

const scene::Object* World::findInSubFiles(const scene::Directory& d, const std::string& name) const {
    std::string curPath;
    for (const auto& p : venue_.parts())
        if (&p.milo->root() == &d) curPath = p.path;
    const auto* own = d.self ? d.self->as<scene::DirObj>() : nullptr;
    if (!own || curPath.empty()) return nullptr;
    std::function<const scene::Object*(const scene::Directory&)> local = [&](const scene::Directory& x) -> const scene::Object* {
        if (const scene::Object* o = x.get(name)) return o;
        for (const auto& [owner, sd] : x.subdirs)
            if (sd)
                if (const scene::Object* o = local(*sd)) return o;
        return nullptr;
    };
    for (const std::string& sub : own->objectDir.subdirs) {
        const std::string sp = scene::findMiloRelative(venue_.data(), curPath, sub);
        for (const auto& p : venue_.parts())
            if (p.path == sp && &p.milo->root() != &d)
                if (const scene::Object* o = local(p.milo->root())) return o;
    }
    return nullptr;
}

void World::trigger(const scene::EventTrigger* t) {
    if (!t || !t->dir) return;
    if (auto it = triggers_.find(t); it != triggers_.end() && !it->second.enabled) return;
    ++stats_.triggersFired;
    const scene::Directory& d = *t->dir;
    for (const auto& a : t->anims) {
        if (a.anim.empty()) continue;
        const scene::Object* o = d.resolve(a.anim);
        if (!o) o = venue_.find(a.anim);
        // gd09 C22 (r14 2.1) [C data]: Come Together's wallfade triggers
        // (cometogether_BW_normal.trig: Char_colors.anim 300, color_BW_shift
        // .anim 1000) name anims of its sub-file abbeyroad01.milo's inline
        // dirs (abbey_road01_char / _geom), which neither lookup reaches.
        // GD09_TRIGSUBFILE_LEGACY=1: not looked for.
        static const bool subFileLegacy = SDL_getenv("GD09_TRIGSUBFILE_LEGACY") != nullptr;
        if (!o && !subFileLegacy) o = findInSubFiles(d, a.anim);
        if (static const bool kl = SDL_getenv("GD09_ENVKEYLOG") != nullptr; kl)
            SDL_Log("trigger %s: anim %s -> %s@%zu (%s, dir %s) enable %d range %.1f..%.1f type %s", t->name.c_str(), a.anim.c_str(), o ? o->name.c_str() : "-",
                    size_t(reinterpret_cast<uintptr_t>(o)), o ? o->cls.c_str() : "-", o && o->dir ? o->dir->name.c_str() : "-", int(a.enable), double(a.start),
                    double(a.end), a.type.c_str());
        if (!o) continue;
        AnimArgs args;
        args.blend = a.blend, args.wait = a.wait, args.delay = a.delay;
        if (a.enable) {
            args.filter = true;
            args.rate = int(a.rate);
            args.start = a.start, args.end = a.end, args.scale = a.scale, args.period = a.period;
            args.type = a.type == "loop" ? 1 : a.type == "shuttle" ? 2 : 0;
        }
        animate(o, args);
    }
    // A WorldInstance's trigger naming a sound neither its milo nor the
    // venue has (the shared fx milos' mushroom_burst.cue, in
    // world/shared/gen/venuesfx_bank.milo, which no venue loads): no sound,
    // not a gap [I: RB keeps the names as object pointers resolved in the
    // trigger's directory, an unresolved one plays nothing].
    const bool inProxy = std::any_of(venue_.proxies().begin(), venue_.proxies().end(),
                                     [&](const Venue::Proxy& p) { return &p.milo->root() == &d; });
    for (const auto& s : t->sounds) {
        if (log) SDL_Log("world: %s: sound %s", t->name.c_str(), s.c_str());
        if (inProxy && !d.resolve(s) && !venue_.find(s)) {
            ++stats_.unresolvedSounds;
            continue;
        }
        playSound(s, &d);
    }
    for (const auto& s : t->shows)
        if (const scene::Object* o = d.resolve(s) ? d.resolve(s) : venue_.find(s)) {
            pose_.setShowing(o, true);
            if (onTriggerShowing) onTriggerShowing(o);
            ++stats_.shows;
            // A hide waiting on it is cancelled [I].
            hides_.erase(std::remove_if(hides_.begin(), hides_.end(), [&](const DelayedHide& h) { return h.object == o; }), hides_.end());
        }
    for (const auto& [name, delay] : t->hideDelays)
        if (const scene::Object* o = d.resolve(name) ? d.resolve(name) : venue_.find(name)) {
            ++stats_.hides;
            if (delay <= 0) {
                pose_.setShowing(o, false);
                if (onTriggerShowing) onTriggerShowing(o);
            } else hides_.push_back({o, seconds_ + double(delay)});
        }
    for (const auto& [proxy, call] : t->proxyCalls) proxyCall(proxy, call);
    if (!t->nextRandom.empty())
        if (auto* n = venue_.find<scene::EventTrigger>(t->nextRandom); n && n != t) trigger(n);
}

// A proxy call: the message to the proxy directory's script type, and to
// the triggers of its milo listening for it [I].
void World::proxyCall(const std::string& proxy, const std::string& call) {
    ++stats_.proxyCalls;
    scene::Object* o = venue_.find(proxy);
    if (log) SDL_Log("world: proxy call %s %s%s", proxy.c_str(), call.c_str(), o ? "" : " (no such proxy)");
    if (!o) return;
    interp_->send(objectFor(o), call, {}, false);
    if (const Venue::Proxy* p = venue_.proxyOf(o))
        p->milo->root().forEach([&](scene::Object& c) {
            if (auto* t = c.as<scene::EventTrigger>())
                if (std::find(t->triggerEvents.begin(), t->triggerEvents.end(), call) != t->triggerEvents.end()) trigger(t);
        });
}

// ---- messages ---------------------------------------------------------------

Value World::message(const std::string& msg, std::vector<Value> args) { return interp_->send(world_.get(), msg, std::move(args), true); }

void World::start(bool multiplayer, bool players) {
    interp_->send(world_.get(), "enter", {}, false);
    crowd_->enter();
    // The band's characters enter with the directory (Character / GuitarCharacter Enter).
    started_ = true;
    if (band) band->enter();
    message("start");
    if (players) message(multiplayer ? "multi_player" : "single_player");
    // RB2's music-video venues (world/video/video_0N) start their looks from
    // game_start.trig (Screenmask_FX.anim, char_strobe*.anim, film grain,
    // the leader countdown) and song_start.trig (intro_black / snow_vhold,
    // overlay_film_grain.mask); no script names them, events [] [C data; I:
    // fired here by name, in this order].
    if (SDL_getenv("GD09_VENUEDUMP")) dumpVenue();
    // C32: not when a shot carries them (the INTRO_VENUE shot fires them as
    // it starts and ends, camera_director.cpp).
    std::unordered_set<std::string> shotTrigs;
    venue_.forEach([&](scene::Object& o) {
        if (auto* bs = o.as<scene::BandCamShot>(); bs && bs->category.rfind("INTRO", 0) == 0) shotTrigs.insert(bs->trigger1), shotTrigs.insert(bs->trigger2);
    });
    for (const char* name : {"game_start.trig", "song_start.trig"})
        if (const auto* t = venue_.find<scene::EventTrigger>(name); t && !shotTrigs.count(name)) trigger(t);
}

// Development aid (GD09_VENUEDUMP=1): the venue's masks, PropAnim keys,
// triggers, environs, PostProcs and shots' lists, logged at the start.
void World::dumpVenue() const {
    venue_.forEach([&](scene::Object& o) {
        char b[256];
        if (auto* sm = o.as<scene::ScreenMask>()) {
            SDL_Log("VDUMP mask %s order %g showing %d colour %.2f %.2f %.2f %.2f rect %.2f %.2f %.2f %.2f camrect %d mat %s", o.name.c_str(),
                    double(sm->draw.order), int(sm->draw.showing), double(sm->color[0]), double(sm->color[1]), double(sm->color[2]),
                    double(sm->color[3]), double(sm->screenRect[0]), double(sm->screenRect[1]), double(sm->screenRect[2]),
                    double(sm->screenRect[3]), int(sm->useCamRect), sm->mat.c_str());
        } else if (auto* g = o.as<scene::Group>(); g && (o.name.rfind("intro", 0) == 0 || o.name.find("screen") != std::string::npos)) {
            std::string l;
            for (const std::string& n : g->objects) l += " " + n;
            SDL_Log("VDUMP group %s environ %s parent %s pos %.2f %.2f %.2f showing %d:%s", o.name.c_str(), g->environment.c_str(), g->trans.parent.c_str(),
                    double(g->trans.local.pos[0]), double(g->trans.local.pos[1]), double(g->trans.local.pos[2]), int(g->draw.showing), l.c_str());
        } else if (auto* bl = o.as<scene::UILabel>()) {
            const scene::Trans& t = bl->trans;
            const auto* band = o.as<scene::BandLabel>();
            SDL_Log("VDUMP label %s cls %s type '%s' text '%s' token '%s' showing %d order %g parent %s pos %.2f %.2f %.2f rot %.2f %.2f %.2f size %.1f w %.1f h %.1f fit %u align %u colour %.2f %.2f %.2f dir %s",
                    o.name.c_str(), o.cls.c_str(), o.header.type.c_str(), bl->text.c_str(), bl->textToken.c_str(), int(bl->draw.showing), double(bl->draw.order),
                    t.parent.c_str(), double(t.local.pos[0]), double(t.local.pos[1]), double(t.local.pos[2]), double(t.local.rot[0]), double(t.local.rot[4]),
                    double(t.local.rot[8]), double(band ? band->band.textSize : 0), double(band ? band->band.width : 0), double(band ? band->band.height : 0),
                    band ? band->band.fitText : 0u, band ? band->band.alignment : 0u, double(band ? band->color[0] : 0), double(band ? band->color[1] : 0),
                    double(band ? band->color[2] : 0), o.dir ? o.dir->name.c_str() : "-");
        } else if (auto* m = o.as<scene::Mat>()) {
            SDL_Log("VDUMP mat %s blend %d colour %.2f %.2f %.2f %.2f z %d tex %s useEnv %d prelit %d texgen %d wrap %d xfm %g %g %g / %g %g %g / %g %g %g pos %g %g %g", o.name.c_str(), m->blend,
                    double(m->color[0]), double(m->color[1]), double(m->color[2]), double(m->color[3]), m->zMode, m->diffuseTex.c_str(),
                    int(m->useEnviron), int(m->prelit), int(m->texGen), int(m->texWrap), double(m->texXfm.rot[0]), double(m->texXfm.rot[1]),
                    double(m->texXfm.rot[2]), double(m->texXfm.rot[3]), double(m->texXfm.rot[4]), double(m->texXfm.rot[5]), double(m->texXfm.rot[6]),
                    double(m->texXfm.rot[7]), double(m->texXfm.rot[8]), double(m->texXfm.pos[0]), double(m->texXfm.pos[1]), double(m->texXfm.pos[2]));
        } else if (o.cls == "PropAnim") {
            std::vector<rbprop::KeySet> sets;
            float end = 0;
            uint32_t rate = 0;
            rbprop::parse(o.record, sets, &end, &rate);
            SDL_Log("VDUMP propanim %s end %g rate %u sets %d", o.name.c_str(), double(end), rate, int(sets.size()));
            for (const rbprop::KeySet& k : sets) {
                std::string l;
                for (const rbprop::Key& key : k.keys) {
                    std::snprintf(b, sizeof b, " @%g(%.2f %.2f %.2f %.2f %s)", double(key.frame), double(key.v[0]), double(key.v[1]),
                                  double(key.v[2]), double(key.v[3]), key.name.c_str());
                    if (l.size() < 3000) l += b;
                }
                SDL_Log("VDUMP   %s.%s%s type %d interp %d n %d:%s", k.target.c_str(), k.prop.c_str(), k.sub.empty() ? "" : ("." + k.sub).c_str(),
                        k.type, k.interp, int(k.keys.size()), l.c_str());
            }
        } else if (auto* t = o.as<scene::EventTrigger>()) {
            std::string l;
            for (const auto& e : t->triggerEvents) l += " ev:" + e;
            for (const auto& a : t->anims)
                l += " anim:" + a.anim + (a.enable ? "[" + std::to_string(a.start) + ".." + std::to_string(a.end) + " " + a.type + " rate " + std::to_string(a.rate) +
                                                         " scale " + std::to_string(a.scale) + " period " + std::to_string(a.period) + "]"
                                                   : "");
            for (const auto& x : t->shows) l += " show:" + x;
            for (const auto& [x, dl] : t->hideDelays) l += " hide:" + x;
            if (!t->nextRandom.empty()) l += " next:" + t->nextRandom;
            SDL_Log("VDUMP trig %s:%s", o.name.c_str(), l.c_str());
        } else if (auto* e = o.as<scene::Environ>()) {
            const auto& c = e->colorXfm;
            SDL_Log("VDUMP env %s amb %.2f %.2f %.2f adj %d hsl %.2f %.2f %.2f con %.2f bri %.2f lo %.2f %.2f %.2f hi %.2f %.2f %.2f olo %.2f %.2f %.2f ohi %.2f %.2f %.2f",
                    o.name.c_str(), double(e->ambientColor[0]), double(e->ambientColor[1]), double(e->ambientColor[2]), int(e->useColorAdjust),
                    double(c.hue), double(c.saturation), double(c.lightness), double(c.contrast), double(c.brightness), double(c.inLo[0]),
                    double(c.inLo[1]), double(c.inLo[2]), double(c.inHi[0]), double(c.inHi[1]), double(c.inHi[2]), double(c.outLo[0]),
                    double(c.outLo[1]), double(c.outLo[2]), double(c.outHi[0]), double(c.outHi[1]), double(c.outHi[2]));
            SDL_Log("VDUMP   env xfm %.4f %.4f %.4f / %.4f %.4f %.4f / %.4f %.4f %.4f pos %.4f %.4f %.4f", double(c.xfm.rot[0]), double(c.xfm.rot[1]),
                    double(c.xfm.rot[2]), double(c.xfm.rot[3]), double(c.xfm.rot[4]), double(c.xfm.rot[5]), double(c.xfm.rot[6]), double(c.xfm.rot[7]),
                    double(c.xfm.rot[8]), double(c.xfm.pos[0]), double(c.xfm.pos[1]), double(c.xfm.pos[2]));
        } else if (auto* p = o.as<scene::PostProc>()) {
            SDL_Log("VDUMP pp %s poster %g %g hsl %g %g %g con %g bri %g noise %g map %s lum %s bloom %g mirror %g tail %g %g %g %g %g %g %g flag %d",
                    o.name.c_str(), double(p->posterLevels), double(p->posterMin), double(p->hue), double(p->saturation), double(p->lightness),
                    double(p->contrast), double(p->brightness), double(p->noiseIntensity), p->noiseMap.c_str(), p->luminanceMap.c_str(),
                    double(p->bloomIntensity), double(p->mirror), double(p->rev20Tail[0]), double(p->rev20Tail[1]), double(p->rev20Tail[2]),
                    double(p->rev20Tail[3]), double(p->rev20Tail[4]), double(p->rev20Tail[5]), double(p->rev20Tail[6]), int(p->rev20Flag));
            std::string l;
            for (float v : p->colorXfm) std::snprintf(b, sizeof b, " %.3f", double(v)), l += b;
            l += " | levels";
            for (const auto& lv : p->levels) std::snprintf(b, sizeof b, " (%.3f %.3f %.3f %.3f)", double(lv[0]), double(lv[1]), double(lv[2]), double(lv[3])), l += b;
            std::snprintf(b, sizeof b, " | bloomcol %.2f %.2f %.2f %.2f thr %.2f size %.2f trail %.2f %.2f fps %.2f flick %.2f %.2f", double(p->bloomColor[0]),
                          double(p->bloomColor[1]), double(p->bloomColor[2]), double(p->bloomColor[3]), double(p->bloomThreshold), double(p->bloomSize),
                          double(p->trailThreshold), double(p->trailDuration), double(p->emulateFps), double(p->flickerIntensity[0]),
                          double(p->flickerIntensity[1]));
            l += b;
            SDL_Log("VDUMP   pp xfm%s", l.c_str());
        } else if (auto* s = o.as<scene::CamShot>()) {
            std::string l;
            for (const auto& x : s->showList) l += " show:" + x;
            for (const auto& x : s->hideList) l += " hide:" + x;
            for (const auto& x : s->drawOverrides) l += " draw:" + x;
            for (const auto& x : s->postProcOverrides) l += " pp:" + x;
            if (auto* bs = o.as<scene::BandCamShot>())
                for (const auto& tg : bs->bandTargets)
                    if (!tg.envOverride.empty()) l += " env:" + tg.target + "=" + tg.envOverride;
            if (auto* bs = o.as<scene::BandCamShot>()) {
                for (const auto& [f, t] : bs->triggers) l += " trig@" + std::to_string(f) + ":" + t;
                if (!bs->trigger1.empty()) l += " trig1:" + bs->trigger1;
                if (!bs->trigger2.empty()) l += " trig2:" + bs->trigger2;
            }
            SDL_Log("VDUMP shot %s cat %s:%s", o.name.c_str(), s->category.c_str(), l.c_str());
        } else if (auto* t = o.as<scene::TexRenderer>(); t && !o.as<scene::PatchRenderer>()) {
            SDL_Log("VDUMP rndtex %s draw '%s' cam '%s' out '%s' force %d showing %d flags %u %u %u %u dir %s", o.name.c_str(), t->drawName.c_str(),
                    t->cam.c_str(), t->outputTexture.c_str(), int(t->force), int(t->draw.showing), t->flags[0], t->flags[1], t->flags[2], t->flags[3],
                    o.dir ? o.dir->name.c_str() : "-");
        } else if (auto* c = o.as<scene::Cam>()) {
            SDL_Log("VDUMP cam %s parent '%s' pos %.1f %.1f %.1f fov %.2f near %g far %g target '%s' rect %.2f %.2f %.2f %.2f", o.name.c_str(),
                    c->trans.parent.c_str(), double(c->trans.local.pos[0]), double(c->trans.local.pos[1]), double(c->trans.local.pos[2]), double(c->yFov),
                    double(c->nearPlane), double(c->farPlane), c->targetTex.c_str(), double(c->screenRect[0]), double(c->screenRect[1]),
                    double(c->screenRect[2]), double(c->screenRect[3]));
        } else if (auto* m = o.as<scene::Mesh>(); m && (o.name.find("screen") != std::string::npos || o.name.find("render") != std::string::npos)) {
            SDL_Log("VDUMP mesh %s mat %s showing %d parent '%s' pos %.1f %.1f %.1f", o.name.c_str(), m->mat.c_str(), int(m->draw.showing),
                    m->trans.parent.c_str(), double(m->trans.local.pos[0]), double(m->trans.local.pos[1]), double(m->trans.local.pos[2]));
        }
    });
}

void World::showObjects(Interp& in, std::vector<Value>& args) {
    if (args.empty()) return;
    const Value list = in.evalValue(args[0]);
    const bool on = args.size() > 1 && in.evalValue(args[1]).truthy();
    auto one = [&](const Value& v) {
        const std::string n = text(in, v);
        if (const scene::Object* o = venue_.find(n)) pose_.setShowing(o, on);
    };
    if (list.type == Value::Type::Array && list.array)
        for (const Value& v : *list.array) one(v);
    else
        one(list);
}

// WorldDir's natives: the events (EventTriggers), the forwarding to the
// chain's directories, and the director stubs.
Value World::native(const std::string& msg, std::vector<Value>& args, bool& handled) {
    handled = true;
    if (SDL_getenv("GD09_SINKLOG") && (msg.rfind("game_", 0) == 0 || msg == "excitement" || msg == "music_end")) SDL_Log("world: message %s (%zu sinks)", msg.c_str(), sinks_.count(msg));
    for (const Listener& l : listeners_) l(*interp_, msg, args);
    // The sinks that asked for this message (MsgSource export [I]).
    if (sinks_.count(msg)) {
        std::vector<ScriptObject*> to;
        for (auto [it, end] = sinks_.equal_range(msg); it != end; ++it) to.push_back(it->second);
        for (ScriptObject* s : to) {
            bool held = false;  // a sink removed or deleted by an earlier one's handler is skipped
            for (auto [it, end] = sinks_.equal_range(msg); it != end && !held; ++it) held = it->second == s;
            if (held) interp_->send(s, msg, args, false);
        }
    }
    // C30 (GAP-029): {$world iterate_shot $shot body} (worldbase.dta reset:
    // clear kBCSBOneTimePlayed; game.dta unload: clear kBCSBBreakNextShot /
    // next_shot): the shots' per-song flags, which the port's shot picker
    // keeps itself and clears at each song (App::rbOneTimePlayed_) [C data;
    // decision: the body is not run over script shot objects].
    if (msg == "iterate_shot") return Value::integer(0);
    // The chain's RndDir types first (set_multiplayer, set_player1_bass...).
    bool forwarded = false;
    for (const auto& d : dirObjs_)
        if (d->handler(msg)) {
            interp_->send(d.get(), msg, args, false);
            forwarded = true;
        }
    const bool event = worldEvents().count(msg) || byEvent_.count(msg) || byEnable_.count(msg) || byDisable_.count(msg) ||
                       byWaitFor_.count(msg);
    if (event) {
        fire(msg);
        return Value::integer(0);
    }
    if (forwarded) return Value::integer(0);
    if (msg == "show_objects") {
        showObjects(*interp_, args);
        return Value::integer(0);
    }
    if (msg == "find") {
        scene::Object* f = args.empty() ? nullptr : venue_.find(text(*interp_, args[0]));
        return Value::obj(f ? objectFor(f) : nullptr);
    }
    if (msg == "add_sinks" && !args.empty()) {
        // {world add_sinks obj msg...}: the object and the messages it wants.
        const Value o = interp_->evalValue(args[0]);
        std::vector<std::string> msgs;
        for (size_t k = 1; k < args.size(); ++k) msgs.push_back(text(*interp_, args[k]));
        if (o.type == Value::Type::Object && o.object) addSink(o.object, msgs);
        return Value::integer(0);
    }
    // Audit 3 batch 4: {dir add_sink obj (msg ...) mode} (crowd.dta enter:
    // the crowd hears excitement, game_over, game_won / game_lost ...) and
    // {dir remove_sink obj msg ...} (game_over: those messages only; none:
    // all). Before, add_sink was ignored: the crowd never saw game_won and
    // never played win / lose. GD09_WORLDSINK_LEGACY=1: as before.
    static const bool sinkLegacy = [] { const char* e = SDL_getenv("GD09_WORLDSINK_LEGACY"); return e && *e && *e != '0'; }();
    if (msg == "add_sink" && args.size() >= 2 && !sinkLegacy) {
        const Value o = interp_->evalValue(args[0]);
        const Value l = interp_->evalValue(args[1]);
        std::vector<std::string> msgs;
        if (l.type == Value::Type::Array && l.array)
            for (const Value& v : *l.array) msgs.push_back(text(*interp_, v));
        if (o.type == Value::Type::Object && o.object && !msgs.empty()) addSink(o.object, msgs);
        if (SDL_getenv("GD09_SINKLOG")) SDL_Log("world: add_sink %s (%zu messages)", o.object ? o.object->name().c_str() : "-", msgs.size());
        return Value::integer(0);
    }
    if (msg == "remove_sink" && !args.empty()) {
        const Value o = interp_->evalValue(args[0]);
        if (o.type == Value::Type::Object && o.object) {
            if (args.size() > 1 && !sinkLegacy) {
                for (size_t k = 1; k < args.size(); ++k) {
                    const std::string m = text(*interp_, args[k]);
                    for (auto [it, end] = sinks_.equal_range(m); it != end;) it = it->second == o.object ? sinks_.erase(it) : std::next(it);
                }
            } else {
                removeSink(o.object);
            }
        }
        return Value::integer(0);
    }
    // {dir exists name}: a venue object, less the band slots left empty
    // (game/band.h) [C 0x822B7670: empty slots are deleted].
    if (msg == "exists" && !args.empty()) {
        const std::string n = text(*interp_, args[0]);
        scene::Object* o = venue_.find(n);
        bool there = o != nullptr;
        if (band && o && o->as<scene::CharacterObj>()) there = band->member(n) != nullptr;
        return Value::integer(there ? 1 : 0);
    }
    if (msg == "add_sink" || msg == "remove_sink" || msg == "add_sinks" || msg == "set_name") return Value::integer(0);
    // RB's world messages (world/worldbase.dta, the VENUE track) the port
    // has nothing for yet: the beat (sinks get it), the camera's random seed
    // and categories (App::rbShots picks the shots), the crowd's VENUE moods
    // (the crowd keeps the game's excitement) [I].
    // clear_lighting (worldbase.dta game_over, reached since $world is set,
    // GD09-054): the song is over; the port keeps the last preset's lights [I].
    if (msg == "downbeat" || msg == "camera_random_seed" || msg == "resync_categories" || msg.rfind("crowd_", 0) == 0 || msg == "clear_lighting")
        return Value::integer(0);
    // {world iterate <Class> $var body...}: the body per venue object of the class [C data].
    if (msg == "iterate" && args.size() >= 2) {
        const std::string cls = text(*interp_, args[0]);
        std::string var = args[1].str();
        if (!var.empty() && var[0] == '$') var = var.substr(1);
        const Value saved = interp_->var(var);
        std::vector<scene::Object*> found;
        venue_.forEach([&](scene::Object& o) {
            if (o.cls == cls) found.push_back(&o);
        });
        for (scene::Object* o : found) {
            interp_->var(var) = Value::obj(objectFor(o));
            for (size_t k = 2; k < args.size(); ++k) interp_->evalValue(args[k]);
        }
        interp_->var(var) = saved;
        return Value::integer(0);
    }
    for (const NativeHandler& h : natives_) {
        Value r = Value::integer(0);
        if (h(*interp_, msg, args, r)) return r;
    }
    if (directorStubs().count(msg)) {
        interp_->onStub("world", msg, Value::integer(0));
        return Value::integer(0);
    }
    handled = false;
    return Value::unhandled();
}

void World::removeSink(ScriptObject* sink) {
    for (auto it = sinks_.begin(); it != sinks_.end();) it = it->second == sink ? sinks_.erase(it) : std::next(it);
}

void World::addSink(ScriptObject* sink, const std::vector<std::string>& messages) {
    for (const std::string& m : messages) {
        bool have = false;
        for (auto [it, end] = sinks_.equal_range(m); it != end; ++it) have = have || it->second == sink;
        if (!have) sinks_.emplace(m, sink);
    }
}

// ---- lighting presets (plain state) -----------------------------------------

// The preset's keyframe as plain state, weight 1 (LightPreset apply
// 0x82239BB8 [C]: a spotlight only with animate_from_preset (+0x254), an
// Environ only with its animate_from_preset (+0x74; ambient, fog colour
// and range, fog on / off 0x82238920), a Light's colour and range with
// animate_color_from_preset (+0xcc), its local transform with
// animate_position_from_preset (+0xcd; 0x822387E8)).
void World::applyPreset(const scene::LightPreset& p, size_t k) {
    if (k >= p.keyframes.size() || !p.dir) return;
    const auto& kf = p.keyframes[k];
    for (size_t i = 0; i < p.spotlights.size() && i < kf.spots.size(); ++i)
        if (auto* s = venue_.find<scene::Spotlight>(p.spotlights[i]); s && s->animateFromPreset) {
            const auto& e = kf.spots[i];
            spots_[s] = {e.intensity, e.color, e.rotation, e.target, e.subpart, e.flare};
        }
    for (size_t i = 0; i < p.environs.size() && i < kf.environs.size(); ++i)
        if (auto* env = venue_.find<scene::Environ>(p.environs[i]); env && env->animateFromPreset) {
            const auto& e = kf.environs[i];
            auto& st = pose_.envState(env);
            st.hasAmbient = true, st.ambient = e.ambient;
            st.hasFogEnable = true, st.fogEnable = e.fogEnable;
            if (e.fogEnable) {
                st.hasFogRange = true, st.fogStart = e.fogStart, st.fogEnd = e.fogEnd;
                st.hasFogColor = true, st.fogColor = e.fogColor;
            }
        }
    for (size_t i = 0; i < p.lights.size() && i < kf.lights.size(); ++i)
        if (auto* l = venue_.find<scene::Light>(p.lights[i])) {
            const auto& e = kf.lights[i];
            if (l->animateColorFromPreset) {
                auto& st = pose_.lightState(l);
                st.hasColor = true, st.color = e.color;
                st.hasRange = true, st.range = e.range;
            }
            if (l->animatePositionFromPreset) {
                scene::Xfm x = pose_.local(l);
                scene::quatToRot(e.rotation, x.rot);
                x.pos = e.position;
                pose_.setLocal(l, x);
            }
        }
}

const scene::CamShot* World::firstShot(const std::string& category) const {
    const scene::CamShot* any = nullptr;
    for (const auto& o : venue_.world().root().objects)
        if (auto* c = o->as<scene::CamShot>(); c && c->decoded && !c->keyframes.empty()) {
            if (c->category == category) return c;
            if (!any) any = c;
        }
    return any;
}

std::vector<const scene::CamShot*> World::shots() const {
    std::vector<const scene::CamShot*> v;
    for (const auto& o : venue_.world().root().objects)
        if (auto* c = o->as<scene::CamShot>(); c && c->decoded && !c->keyframes.empty()) v.push_back(c);
    return v;
}

const scene::LightPreset* World::firstPreset(const std::string& category) const {
    const scene::LightPreset* any = nullptr;
    for (const scene::LightPreset* p : venue_.all<scene::LightPreset>()) {
        if (!p->decoded || p->keyframes.empty()) continue;
        if (p->category == category) return p;
        if (!any) any = p;
    }
    return any;
}
