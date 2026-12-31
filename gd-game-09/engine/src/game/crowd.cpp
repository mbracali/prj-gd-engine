// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "game/crowd.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

#include "audio/synth.h"
#include "data/dta.h"
#include "data/game_data.h"
#include "game/venue.h"
#include "game/world.h"
#include "script/tasks.h"

namespace {

std::string textOf(Interp& in, const Value& v) {
    const Value e = in.evalValue(v);
    return e.type == Value::Type::Object && e.object ? e.object->name() : e.str();
}

// GD09_CROWD_LEGACY=1: the crowd as before GD09-071 (no intro_start, no
// BandCamShot crowd part, play_group_flags a stub): the archetypes keep
// their bind pose, lying on the floor; the rb_crowd walk's before numbers.
// GD09_CROWDSTREAMS_LEGACY=1: no RB crowd streams, crowd_begin at every intro (GD09-115).
bool crowdStreamsLegacy() {
    static const bool on = [] {
        const char* e = SDL_getenv("GD09_CROWDSTREAMS_LEGACY");
        return e && *e == '1';
    }();
    return on;
}

bool crowdLegacy() {
    static const bool on = [] {
        const char* e = SDL_getenv("GD09_CROWD_LEGACY");
        return e && *e == '1';
    }();
    return on;
}

// C11: the gd09 crowd (spec r5 7). GD09_CROWDCHAR_LEGACY=1: as before C11
// (the crowd characters, their clip sets and tempo not found: no crowd).
bool crowdCharLegacy() {
    static const bool on = [] {
        const char* e = SDL_getenv("GD09_CROWDCHAR_LEGACY");
        return e && *e == '1';
    }();
    return on;
}

}  // namespace
// A gd09 WorldCrowd (rev 10: environ_3d / per-placement colours).
bool p9Crowd(const scene::WorldCrowd& c) { return !crowdCharLegacy() && !c.placementExtra.empty(); }
namespace {

uint32_t flagsArg(Interp& in, std::vector<Value>& args, size_t k, uint32_t def) {
    if (k >= args.size()) return def;
    const Value v = in.evalValue(args[k]);
    return v.isNumber() ? uint32_t(v.integerValue()) : def;
}

// (types (<type> ...)) for a class in an (objects ...) tree.
const DataNode* typeDef(const DataNode* objects, const std::string& cls, const std::string& type) {
    if (!objects || type.empty()) return nullptr;
    for (const DataNode& c : objects->children) {
        if (!c.isList() || c.children.empty() || !c.children[0].isText() || c.children[0].s != cls) continue;
        if (const DataNode* types = c.find("types"))
            if (const DataNode* t = types->find(type)) return t;
    }
    return nullptr;
}

// `rnd` for the world's own interpreter (crowd.dta's {rnd aspect}) when the
// host has none.
class RndObj : public ScriptObject {
public:
    RndObj() : ScriptObject("rnd", "Rnd") {}
    bool handleNative(Interp&, const std::string& msg, std::vector<Value>&, Value& r) override {
        r = Value::integer(0);
        return msg == "aspect" || msg == "reset_postproc" || msg == "reflect";
    }
};

// `crowd_audio` (GH2's CrowdAudio script object, 0x822DFD98): turn_off,
// enabled, set_enabled, set_paused, set_volume, play_stream, excitement.
class CrowdAudioObj : public ScriptObject {
public:
    CrowdAudioObj(CrowdAudio& a, World& w, std::function<void()> sync, std::function<void(const std::string&)> react)
        : ScriptObject("crowd_audio", "CrowdAudio"), a_(a), w_(w), sync_(std::move(sync)), react_(std::move(react)) {}
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        auto num = [&](size_t k) { return k < args.size() ? in.evalValue(args[k]).number() : 0.0f; };
        sync_();
        if (msg == "turn_off") return a_.turnOff(), true;
        if (msg == "enabled") return r = Value::integer(a_.enabled() ? 1 : 0), true;
        if (msg == "set_enabled") return react_(a_.setEnabled(num(0) != 0, w_.seconds())), true;
        if (msg == "set_paused") return a_.setPaused(num(0) != 0), true;
        if (msg == "set_volume") return a_.setVolumeDb(num(0)), true;
        if (msg == "play_stream") {
            // wingame (stone, after the game is beaten): not a venue level stream.
            in.onStub("crowd_audio", "play_stream " + (args.size() > 1 ? textOf(in, args[1]) : std::string()), r);
            return true;
        }
        if (msg == "excitement") return react_(a_.excitement(int(num(0)), w_.seconds())), true;
        if (msg == "post_load") return true;  // RB: the loops are loaded with the venue already
        return false;
    }

private:
    CrowdAudio& a_;
    World& w_;
    std::function<void()> sync_;
    std::function<void(const std::string&)> react_;
};

}  // namespace

// ---- the archetypes' script objects ------------------------------------------

// An archetype: $this in iterate_frac's scripts and $dude in its clips'
// events, with char_objects.dta's Character type crowd (enter, set_hand).
class Crowd::ArchetypeObj : public ScriptObject {
public:
    ArchetypeObj(Crowd& c, Actor& a, const std::string& scope) : ScriptObject(scope, "Character"), c_(c), a_(a) {
        nameScope = scope;
        random = &c.rng_;
    }
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        if (msg == "get" || msg == "set" || msg == "has" || msg == "name") return false;
        chr::Character* ch = a_.character.get();
        if (msg == "find" || msg == "exists") {
            const std::string n = args.empty() ? std::string() : textOf(in, args[0]);
            ScriptObject* so = n.empty() ? nullptr : in.findObject(ScriptObject::scoped(nameScope, n));
            if (msg == "exists") return r = Value::integer(so ? 1 : 0), true;
            r = Value::obj(so);
            return true;
        }
        if (msg == "dir") return r = Value::obj(c_.world_.script()), true;
        if (msg == "get_type") return r = Value::symbol("crowd"), true;
        if (msg == "set_showing") return ch && (ch->visible = !args.empty() && in.evalValue(args[0]).truthy()), true;
        if (msg == "showing") return r = Value::integer(ch && ch->visible ? 1 : 0), true;
        if (msg == "teleport" || msg == "recenter" || msg == "set_min_lod") return true;
        // Its dta handler ran and left nothing to do (set_hand with the hand
        // it already shows).
        if (handler(msg)) return true;
        in.onStub(name(), msg, r);
        return true;
    }

private:
    Crowd& c_;
    Actor& a_;
};

// An object of an archetype's directory (hand_L-clap.mesh, lighter_flame,
// main.drv...), in the archetype's name scope.
class Crowd::PartObj : public ScriptObject {
public:
    PartObj(Crowd& c, Actor& a, const std::string& scope, scene::Object* o)
        : ScriptObject(ScriptObject::scoped(scope, o->name), o->cls), c_(c), a_(a), o_(o) {
        drv_ = a.character->driver(o->name);
        random = &c.rng_;
    }
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        chr::Character& ch = *a_.character;
        if (msg == "name") return r = Value::symbol(o_->name), true;
        if (drv_) return driver(in, msg, args, r);
        if (msg == "get" || msg == "has") {
            if (!args.empty() && textOf(in, args[0]) == "showing") return r = Value::integer(ch.showing(o_) ? 1 : 0), true;
            return false;
        }
        if (msg == "set" && args.size() >= 2 && textOf(in, args[0]) == "showing") return ch.setShowing(o_, in.evalValue(args[1]).truthy()), true;
        if (msg == "set_showing") return ch.setShowing(o_, !args.empty() && in.evalValue(args[0]).truthy()), true;
        if (msg == "showing") return r = Value::integer(ch.showing(o_) ? 1 : 0), true;
        // lighter_flame, a RndDir of type world_fx (rnd_objects.dta) [C data]:
        // enter / exit {$this stop}; start {$this animate (range 0
        // kHugeFloat)} {$this set_showing TRUE}; stop {$this stop_animation}
        // {$this set_showing FALSE} (and frees its particles: it has none).
        // So the flame shows only while started, its filter running from
        // frame 0 at each start (render/crowd_view.h).
        if (o_->as<scene::DirObj>() && (msg == "start" || msg == "stop")) {
            a_.lighter = msg == "start";
            if (a_.lighter) a_.lighterStart = c_.world_.seconds();
            return true;
        }
        in.onStub(name(), msg, r);
        return true;
    }

private:
    // CharDriver Handle 0x8216CAB0: what crowd.dta sends main.drv.
    bool driver(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) {
        chr::ClipDriver& d = *drv_;
        static const bool dlog = SDL_getenv("GD09_CROWDLOG") != nullptr;
        if (dlog && msg != "get") SDL_Log("crowd: %s main.drv %s (%zu args: %s %s %s)", a_.name.c_str(), msg.c_str(), args.size(), args.size() > 0 ? args[0].str().c_str() : "", args.size() > 1 ? args[1].str().c_str() : "", args.size() > 2 ? args[2].str().c_str() : "");
        if (msg == "play_group" && !args.empty()) {
            a_.group = textOf(in, args[0]);
            d.playGroup(a_.group, flagsArg(in, args, 1, chr::kPlayLast));
            return true;
        }
        // Rock Band's play_group_flags <group> <flags> [<play flags>] (CharDriver
        // handler RB 0x82313140 [C]): the group's clip holding every flag
        // (CharClipGroup FindClip RB 0x8231BF10; crowd.dta passes the song's
        // anim_tempo, kTempoSlow / Medium / Fast, or 0 for any), played with
        // the play flags (default 4). [I: no clip holding them: the group's next.]
        if (msg == "play_group_flags" && !args.empty() && !crowdLegacy()) {
            a_.group = textOf(in, args[0]);
            const uint32_t want = flagsArg(in, args, 1, 0);
            const uint32_t play = flagsArg(in, args, 2, 4);
            chr::ClipSet* set = d.clipSet();
            scene::CharClipGroup* g = set ? set->group(a_.group) : nullptr;
            scene::CharClipSamples* clip = g ? set->nextMatching(*g, want) : nullptr;
            if (g && !clip) clip = set->next(*g);
            // gd09: the tempo outfit's groups (ClipDriver::setOutfitSet).
            if (!clip)
                if (chr::ClipSet* os = d.outfitSet())
                    if (scene::CharClipGroup* og = os->group(a_.group)) {
                        g = og;
                        clip = os->nextMatching(*og, want);
                        if (!clip) clip = os->next(*og);
                    }
            if (clip) d.playClip(clip, play);
            static const bool glog = SDL_getenv("GD09_CROWDLOG") != nullptr;
            if (glog && clip) SDL_Log("crowd: %s plays %s (group %s, flags %#x)", a_.name.c_str(), clip->name.c_str(), a_.group.c_str(), play);
            if (!g) SDL_Log("crowd: %s: main.drv has no clip group %s", a_.name.c_str(), a_.group.c_str());
            return true;
        }
        if (msg == "set" && args.size() >= 2) {
            const std::string k = textOf(in, args[0]);
            if (k == "beat_scale") d.beatScale = a_.beatScale = in.evalValue(args[1]).number();
            else if (k == "realign") d.realign = in.evalValue(args[1]).truthy();
            else in.onStub(name(), "set " + k, r);
            return true;
        }
        if (msg == "set_beat_scale") {
            if (!args.empty()) d.setBeatScale(a_.beatScale = in.evalValue(args[0]).number());
            return true;
        }
        if (msg == "get" && !args.empty() && textOf(in, args[0]) == "beat_scale") return r = Value::real(d.beatScale), true;
        if (msg == "enter") return true;
        in.onStub(name(), msg, r);
        return true;
    }

    Crowd& c_;
    Actor& a_;
    scene::Object* o_;
    chr::ClipDriver* drv_ = nullptr;
};

// ---- State --------------------------------------------------------------------

std::vector<std::pair<int, int>> Crowd::State::shown() const {
    std::vector<std::pair<int, int>> v;
    for (size_t a = 0; a < archetypes.size(); ++a) {
        const Archetype& ar = archetypes[a];
        if (!ar.milo) continue;
        if (!show3dOnly) {
            const int n = std::min(int(ar.cards.size()), int(float(ar.cards.size()) * full2d));
            for (int i = 0; i < n; ++i) v.push_back({int(a), ar.cards[size_t(i)]});
        }
        const int n3 = std::min(int(ar.threeD.size()), int(float(ar.threeD.size()) * full3d));
        for (int i = 0; i < n3; ++i) v.push_back({int(a), ar.threeD[size_t(i)]});
    }
    return v;
}

int Crowd::State::shownCount() const { return int(shown().size()); }

int Crowd::State::total() const {
    int n = 0;
    for (const Archetype& a : archetypes) n += int(a.placements.size());
    return n;
}

// ---- Crowd --------------------------------------------------------------------

Crowd::Crowd(World& world) : world_(world) {
    Venue& v = world.venue();
    clips_ = std::make_unique<chr::ClipLibrary>(v.data());
    if (!v.all<scene::WorldCrowd>().empty()) {
        try {
            ScriptLoader loader(v.data());
            objects_ = &world.interp().keep(loader.load("char/char_objects.dta"));
        } catch (const std::exception& e) {
            SDL_Log("crowd: char/char_objects.dta: %s", e.what());
        }
    }
    for (scene::WorldCrowd* c : v.all<scene::WorldCrowd>()) {
        if (!c->decoded) continue;
        State s;
        s.crowd = c;
        s.show3dOnly = c->show3dOnly;
        s.rotate = c->rotate;
        for (const auto& ch : c->characters) {
            Archetype a;
            a.name = ch.character;
            a.height = ch.height;
            a.placements = ch.placements;
            // gd09 (spec r5 7.3): the crowds are 3D characters at each
            // placement (no cards) [I]. GD09_CROWDCHAR_LEGACY=1: cards.
            if (p9Crowd(*c)) {
                for (int i = 0; i < int(a.placements.size()); ++i) a.threeD.push_back(i);
            } else {
                for (int i = 0; i < int(a.placements.size()); ++i) a.cards.push_back(i);
            }
            if ((a.actor = actor(a.name))) a.milo = &a.actor->character->milo();
            s.archetypes.push_back(std::move(a));
        }
        s.script = world.scriptFor(c);
        if (SDL_getenv("GD09_CROWDLOG")) {
            int n = 0;
            for (const auto& a : s.archetypes) n += int(a.placements.size());
            SDL_Log("crowd: %s: %zu characters, %d placements, lod %d, p9 %d", c->name.c_str(), s.archetypes.size(), n, c->lod, int(p9Crowd(*c)));
        }
        crowds_.push_back(std::move(s));
    }

    // The venue's sound: the WorldDir type's (sound ...).
    const DataNode* sound = nullptr;
    if (ScriptObject* w = world.script(); w && w->typeDef()) sound = w->typeDef()->find("sound");
    audio_ = std::make_unique<CrowdAudio>(v.data(), v.name(), sound);

    Interp& in = world.interp();
    world.addObjectNatives([this](Interp& i, scene::Object& o, const std::string& msg, std::vector<Value>& args, Value& r) {
        return objectNative(i, o, msg, args, r);
    });
    world.addListener([this](Interp& i, const std::string& msg, const std::vector<Value>& args) { listen(i, msg, args); });
    if (!in.findObject("rnd")) {
        auto rnd = std::make_unique<RndObj>();
        in.registerObject(rnd.get());
        owned_.push_back(std::move(rnd));
    }
    prevAudioObj_ = in.findObject("crowd_audio");
    audioObj_ = std::make_unique<CrowdAudioObj>(
        *audio_, world, [this] { syncAudio(world_.interp()); }, [this](const std::string& r) { reactionSound(r); });
    in.registerAs("crowd_audio", audioObj_.get());
}

Crowd::~Crowd() {
    Interp& in = world_.interp();
    in.tasks().killFor(audioObj_.get());
    in.unregisterName("crowd_audio", audioObj_.get());
    if (prevAudioObj_) in.registerAs("crowd_audio", prevAudioObj_);
    for (auto& o : owned_) in.unregisterName(o->name(), o.get());
    for (auto& a : actors_) {
        for (auto& p : a->parts) in.tasks().killFor(p.get()), in.unregisterObject(p.get());
        if (a->object) in.tasks().killFor(a->object.get()), in.unregisterObject(a->object.get());
    }
}

// An archetype's character, loaded once per name: the <v>_chars proxy's
// file (../../../char/crowd/og/<name>.milo -> char/crowd/ng/gen/<name>.
// milo_xbox), its environ, the script objects of it and its directory, its
// clips' events.
Crowd::Actor* Crowd::actor(const std::string& name) {
    for (auto& a : actors_)
        if (a->name == name) return a->character ? a.get() : nullptr;
    auto own = std::make_unique<Actor>();
    Actor& a = *own;
    a.name = name;
    actors_.push_back(std::move(own));
    Venue& v = world_.venue();
    const GameData& data = v.data();
    const scene::CharacterObj* proxy = v.find<scene::CharacterObj>(name);
    const std::string from = "world/" + v.name() + "/gen/" + v.name() + "_chars.milo_xbox";
    const std::string rel = proxy && !proxy->objectDir.proxyFile.empty() ? proxy->objectDir.proxyFile : "../../../char/crowd/og/" + name + ".milo";
    std::string path = scene::findMiloRelative(data, from, rel);
    // gd09 (spec r4 6 / r5 7.1): the venue's crowd Characters are inline
    // directories without a proxy record the port reads; their milo is
    // char/crowd/<name>.milo (char/crowd/gen/<name>.milo_xbox) [C files].
    // GD09_CROWDCHAR_LEGACY=1: the RB2 path only (nothing loads).
    if (!proxy && !data.exists(path) && !crowdCharLegacy()) {
        const std::string p9 = scene::findMiloRelative(data, "", "char/crowd/" + name + ".milo");
        if (data.exists(p9)) path = p9;
    }
    try {
        a.character = std::make_unique<chr::Character>(data, path, *clips_);
    } catch (const std::exception& e) {
        SDL_Log("crowd: %s: %s: %s", name.c_str(), path.c_str(), e.what());
        return nullptr;
    }
    chr::Character& c = *a.character;
    // C30 (GAP-028): main.drv names its clips by an object outside the
    // character (crowd_male01's main.drv: clips object male_base), the
    // venue's CharClipSet of that name, its file char/crowd/anims/
    // <name>.milo (male_base / female_base: realtime_idle, crowd_reaching,
    // bad, ok, great, win, lose ... and clips.outfit, whose load_tempo adds
    // anims/<gender>/tempo/<tempo>.milo) [C data: the records and files; I:
    // the venue object's proxy, else that path]. Before: no clip set, so
    // play_group_flags found no group ("main.drv has no clip group
    // realtime_idle") and the crowd's idle / reaching never played.
    if (chr::ClipDriver* d = c.mainDriver(); d && !d->clipSet())
        for (const auto& o : c.dir().objects)
            if (auto* drv = o->as<scene::CharDriver>(); drv && drv->name == "main.drv" && drv->clips.empty() && !drv->clipsObject.empty()) {
                chr::ClipSet* set = nullptr;
                if (const scene::Object* co = v.find(drv->clipsObject))
                    if (const std::string pf = scene::clipSetProxyFile(*co); !pf.empty()) set = clips_->get(from, pf);
                if (!set && !crowdCharLegacy()) set = clips_->get("", "char/crowd/anim/" + drv->clipsObject + ".milo");  // gd09 (spec r5 7.1)
                if (!set) set = clips_->get("", "char/crowd/anims/" + drv->clipsObject + ".milo");
                if (set) {
                    d->setClipSet(set);
                    c.addSetChannels(d, set);
                } else {
                    SDL_Log("crowd: %s: main.drv clips %s not found", name.c_str(), drv->clipsObject.c_str());
                }
            }
    if (proxy && !proxy->rnd.environment.empty() && proxy->dir) a.env = proxy->dir->resolve<scene::Environ>(proxy->rnd.environment);
    Interp& in = world_.interp();
    const std::string scope = "crowd:" + name;
    auto obj = std::make_unique<ArchetypeObj>(*this, a, scope);
    if (const DataNode* def = typeDef(objects_, "Character", c.type())) obj->setTypeDef(def, 1);
    else SDL_Log("crowd: %s: no Character type '%s'", name.c_str(), c.type().c_str());
    a.object = std::move(obj);
    in.registerObject(a.object.get());
    std::function<void(const scene::Directory&)> parts = [&](const scene::Directory& d) {
        for (const auto& o : d.objects) {
            auto p = std::make_unique<PartObj>(*this, a, scope, o.get());
            in.registerObject(p.get());
            a.parts.push_back(std::move(p));
        }
        for (const auto& [_, sub] : d.subdirs)
            if (sub) parts(*sub);
    };
    parts(c.dir());
    // Clip events ($dude = the archetype, 0x8219BFF0).
    c.runScript = [this, &a](const std::string& script) { runClipScript(a, script); };
    if (chr::ClipDriver* d = c.mainDriver()) {
        d->rng = &rng_;
        d->onPlay = [this, &a](const scene::CharClipSamples& clip, uint32_t) {
            ++a.clipsStarted;
            if (onClip) onClip(beats_, a.name, clip.name);
            // Development aid (GD09_CROWDCLIPLOG=1): each archetype clip started.
            static const bool clipLog = SDL_getenv("GD09_CROWDCLIPLOG") != nullptr;
            if (clipLog) SDL_Log("crowd clip: %8.2f %s %s", beats_, a.name.c_str(), clip.name.c_str());
        };
    }
    return &a;
}

void Crowd::runClipScript(Actor& a, const std::string& script) {
    if (script.empty() || !a.object) return;
    auto it = scripts_.find(script);
    if (it == scripts_.end()) {
        DataNode tree;
        try {
            tree = parseDtaText(script);
        } catch (const std::exception& e) {
            SDL_Log("crowd: clip script %s: %s", script.c_str(), e.what());
        }
        it = scripts_.emplace(script, std::move(tree)).first;
    }
    Interp& in = world_.interp();
    const Value savedDude = in.var("dude"), savedThis = in.var("this");
    in.var("dude") = Value::obj(a.object.get());
    in.var("this") = Value::obj(a.object.get());
    const std::string hand = a.object->getProp(in, "hand").str();
    for (const DataNode& n : it->second.children) in.eval(n);
    const std::string now = a.object->getProp(in, "hand").str();
    if (now != hand && onHand) onHand(beats_, a.name, now);
    a.hand = now;
    in.var("dude") = savedDude;
    in.var("this") = savedThis;
}

Crowd::State* Crowd::find(const std::string& name) {
    for (State& s : crowds_)
        if (s.crowd->name == name) return &s;
    return nullptr;
}

void Crowd::enter() {
    Interp& in = world_.interp();
    // CrowdAudio ctor 0x822E0928 -> set_enabled with the mode's crowd_audio
    // (modes.dta: FALSE in practice and tutorial) [C].
    if (ScriptObject* cfg = in.findObject("gamecfg")) {
        std::vector<Value> key{Value::symbol("crowd_audio")};
        Value on = Value::integer(1);
        if (cfg->handleNative(in, "get", key, on)) audio_->setEnabled(in.evalValue(on).truthy(), world_.seconds());
    }
    // gd09 (spec r5 7.3): the venue's RndDir of type crowd (world_objects.dta)
    // keeps crowd.dta's globals: on enter game Okay, authored Idle, no
    // action, the idle / play flags; its sinks set them (listen). The port
    // keeps that directory's part here (the P9 chain does not run its type)
    // [I]. GD09_CROWDEXCITE_LEGACY=1: the globals unset (every crowd Boot).
    bool p9 = false;
    for (const State& s : crowds_) p9 = p9 || (s.crowd && p9Crowd(*s.crowd));
    p9Excite_ = p9 && !SDL_getenv("GD09_CROWDEXCITE_LEGACY");
    if (p9Excite_) {
        in.var("crowd.game_excitement") = Value::integer(2);
        in.var("crowd.authored_excitement") = Value::integer(-1);
        in.var("crowd.authored_action") = Value::symbol("");
        in.var("crowd.idle_flags") = Value::integer(chr::kPlayNoBlend | chr::kPlayGraphLoop | chr::kPlayRealTime);
        in.var("crowd.play_flags") = Value::integer(chr::kPlayNoBlend | chr::kPlayGraphLoop);
    }
    for (State& s : crowds_)
        if (s.script) in.send(s.script, "enter", {}, false);
    // The archetypes enter with the directory (Character Enter: the dta
    // `enter`, clap hands on and the others off).
    for (auto& a : actors_)
        if (a->object) {
            in.send(a->object.get(), "enter", {}, false);
            a->hand = a->object->getProp(in, "hand").str();
        }
    entered_ = true;
}

// WorldCrowd::SetFullness (0x82247C08): only the counts are kept; shown()
// takes the first int(n x fraction) of each list.
void Crowd::setFullness(State& s, float a, float b) {
    if (s.full2d != a || s.full3d != b) ++revision_;
    s.full2d = std::clamp(a, 0.0f, 1.0f);
    s.full3d = std::clamp(b, 0.0f, 1.0f);
}

// crowd.dta crowd_update's fullness for a level, for the hosts without the
// game object (the script's {exists game} branch) [port: the dev modes].
static float fullnessFor(int excitement) {
    switch (excitement) {
    case 0: return 0.1f;
    case 1: return 0.25f;
    case 2: return 0.5f;
    default: return 1.0f;
    }
}

void Crowd::startShot(const scene::CamShot* shot, bool runScript) {
    static const bool glog = SDL_getenv("GD09_CROWDLOG") != nullptr;
    if (glog && shot) SDL_Log("crowd: shot %s crowd '%s'", shot->name.c_str(), shot->crowd.c_str());
    // gd09 extras: the shot's band targets of an extra's name place it and
    // play its group (spec r5 7.4; the targets' teleport transforms) [I].
    // Shown while the shot's show list names it (on_outfit_loaded hides
    // it; the shots' show lists show it) [C data: crowd_closeup's lists].
    for (auto& x : extras_) x->shown = shot && std::find(shot->showList.begin(), shot->showList.end(), x->category) != shot->showList.end();
    if (const auto* bs = dynamic_cast<const scene::BandCamShot*>(shot))
        for (const auto& tg : bs->bandTargets)
            for (auto& x : extras_)
                if (x->character && x->category == tg.target) {
                    x->place = tg.to, x->placed = true;
                    if (!tg.anim.empty() && tg.anim != x->group)
                        if (chr::ClipDriver* d = x->character->mainDriver()) {
                            x->group = tg.anim;
                            if (!d->playGroup(tg.anim, chr::kPlayNoBlend | chr::kPlayGraphLoop)) SDL_Log("crowd: extra %s has no group %s", x->category.c_str(), tg.anim.c_str());
                        }
                }
    if (!shot || shot->crowd.empty()) return;
    State* s = find(shot->crowd);
    if (!s) return;
    // StartAnim 0x82226120 sends start_shot first (camshot.dta: crowd_update,
    // rotate), then sets the crowd's 3D list.
    // Rock Band's BandCamShot (band_objects.dta, type band) start_shot does
    // the crowd's part itself [C data]: {[crowd] override_anim [crowd_anim]}
    // {[crowd] crowd_update} {[crowd] set rotate [crowd_face_camera]}
    // {[crowd] set_fullness [crowd_density] [crowd_density]}, the type's
    // defaults crowd_anim '', crowd_face_camera FALSE, crowd_density 1. The
    // port runs that part here (the world's scripts hold no BandCamShot type).
    const bool rbShot = dynamic_cast<const scene::BandCamShot*>(shot) != nullptr && !crowdLegacy();
    if (rbShot && s->script) {
        Interp& in = world_.interp();
        const std::string anim = shot->flag("crowd_anim"), face = shot->flag("crowd_face_camera"), density = shot->flag("crowd_density");
        const float full = density.empty() ? 1.0f : float(std::atof(density.c_str()));
        in.send(s->script, "override_anim", {Value::symbol(anim)}, false);
        in.send(s->script, "crowd_update", {}, false);
        if (glog)
            SDL_Log("crowd: %s crowd_update: game %s authored %s old %s override '%s'", shot->crowd.c_str(), s->script->getProp(in, "game_excitement").str().c_str(),
                    s->script->getProp(in, "authored_excitement").str().c_str(), s->script->getProp(in, "old_excitement").str().c_str(), anim.c_str());
        in.send(s->script, "set", {Value::symbol("rotate"), Value::integer(face == "1" || face == "TRUE" ? 1 : 0)}, false);
        setFullness(*s, full, full);
    } else if (runScript && s->script) {
        Interp& in = world_.interp();
        in.send(s->script, "crowd_update", {}, false);
        in.send(s->script, "set", {Value::symbol("rotate"), Value::integer(shot->flag("crowd_face_camera") == "1" ? 1 : 0)}, false);
    }
    if (!rbShot && !world_.interp().findObject("game")) setFullness(*s, fullnessFor(excitement_), fullnessFor(excitement_));
    // 0x82247FD0: the old 3D placements go back to the cards (in their
    // place), then each pair (archetype, card index) moves to the 3D list
    // (out-of-range pairs are reported and skipped), the 3D list sorted;
    // the fullness is applied again.
    if (s->crowd && p9Crowd(*s->crowd)) {
        ++revision_;
        return;  // gd09: every placement stays 3D
    }
    for (Archetype& a : s->archetypes) {
        a.cards.clear();
        for (int i = 0; i < int(a.placements.size()); ++i) a.cards.push_back(i);
        a.threeD.clear();
    }
    std::vector<std::pair<int, int>> moved;
    for (const auto& [ai, ci] : shot->crowd3d) {
        if (ai >= s->archetypes.size() || ci >= s->archetypes[ai].cards.size()) {
            SDL_Log("crowd: %s: crowd3d (%u %u) out of range", shot->name.c_str(), ai, ci);
            continue;
        }
        moved.push_back({int(ai), s->archetypes[ai].cards[ci]});
    }
    for (const auto& [ai, p] : moved) {
        Archetype& a = s->archetypes[size_t(ai)];
        a.cards.erase(std::remove(a.cards.begin(), a.cards.end(), p), a.cards.end());
        if (std::find(a.threeD.begin(), a.threeD.end(), p) == a.threeD.end()) a.threeD.push_back(p);
    }
    for (Archetype& a : s->archetypes) std::sort(a.threeD.begin(), a.threeD.end());
    ++revision_;
}

void Crowd::update() {
    audio_->update(world_.seconds());
    const double seconds = world_.seconds(), beats = world_.beats();
    const float dS = first_ ? 0.0f : float(std::max(0.0, seconds - seconds_));
    const float dB = first_ ? 0.0f : float(std::max(0.0, beats - beats_));
    first_ = false;
    seconds_ = seconds, beats_ = beats;
    if (!entered_) return;
    // The archetypes poll with the directory (Character Poll 0x82156B78):
    // main.drv on the song's beat (x beat_scale, or seconds with
    // kPlayRealTime), the servo poses the bones.
    for (auto& a : actors_) {
        if (!a->character) continue;
        chr::RigContext ctx;
        ctx.beat = beats, ctx.dBeats = dB, ctx.dSeconds = dS, ctx.seconds = seconds;
        a->character->poll(ctx);
    }
    for (auto& x : extras_) {
        if (!x->character || !x->shown) continue;
        chr::RigContext ctx;
        ctx.beat = beats, ctx.dBeats = dB, ctx.dSeconds = dS, ctx.seconds = seconds;
        x->character->poll(ctx);
    }
}

// The WorldCrowd's natives, and a CamShot's [crowd].
bool Crowd::objectNative(Interp& in, scene::Object& o, const std::string& msg, std::vector<Value>& args, Value& r) {
    if (auto* shot = o.as<scene::CamShot>()) {
        if (msg == "get" && !args.empty() && textOf(in, args[0]) == "crowd") {
            State* s = shot->crowd.empty() ? nullptr : find(shot->crowd);
            r = s && s->script ? Value::obj(s->script) : Value::symbol("");
            return true;
        }
        return false;
    }
    if (!o.as<scene::WorldCrowd>()) return false;
    State* s = nullptr;
    for (State& c : crowds_)
        if (c.crowd == &o) s = &c;
    if (!s) return false;
    auto num = [&](size_t k) { return k < args.size() ? in.evalValue(args[k]).number() : 0.0f; };
    if (msg == "set_fullness") {
        setFullness(*s, num(0), args.size() > 1 ? num(1) : num(0));
        r = Value::integer(0);
        return true;
    }
    if (msg == "iterate_frac") {
        iterateFrac(in, *s, args);
        r = Value::integer(0);
        return true;
    }
    if ((msg == "set" || msg == "get") && !args.empty()) {
        const std::string key = textOf(in, args[0]);
        bool* flag = key == "show_3d_only" ? &s->show3dOnly : key == "rotate" ? &s->rotate : nullptr;
        if (!flag) return false;
        if (msg == "set") {
            const bool v = args.size() > 1 && in.evalValue(args[1]).truthy();
            if (*flag != v) ++revision_;
            *flag = v;
        }
        r = Value::integer(*flag ? 1 : 0);
        return true;
    }
    return false;
}

// iterate_frac (0x822452E0).
void Crowd::iterateFrac(Interp& in, State& s, std::vector<Value>& args) {
    std::vector<Actor*> chars;
    for (Archetype& a : s.archetypes)
        if (a.actor) chars.push_back(a.actor);
    static const bool glog = SDL_getenv("GD09_CROWDLOG") != nullptr;
    if (glog) SDL_Log("crowd: iterate_frac %zu chars, %zu args", chars.size(), args.size());
    if (chars.empty()) return;
    // Shuffled (Fisher-Yates from the end, the crowd's random numbers).
    for (int i = int(chars.size()) - 1; i > 0; --i) std::swap(chars[size_t(i)], chars[size_t(rng_.integer(0, i + 1))]);
    struct Entry {
        float frac;
        Value script;
    };
    std::vector<Entry> entries;
    float sum = 0;
    for (const Value& raw : args) {
        const Value v = in.evalValue(raw);
        if (v.type != Value::Type::Array || !v.array || v.array->size() < 2) continue;
        const float f = in.evalValue((*v.array)[0]).number();
        entries.push_back({f, (*v.array)[1]});
        if (f > 0) sum += f;
    }
    if (sum <= 0) return;
    const float scale = float(chars.size()) / sum;
    float acc = -0.5f;
    size_t next = 0;
    Value savedThis = in.var("this");
    ScriptObject* savedDrv = in.findObject("main.drv");
    for (const Entry& e : entries) {
        acc += e.frac * scale;
        while (next < chars.size() && float(next) < acc) {
            Actor& a = *chars[next++];
            in.var("this") = Value::obj(a.object.get());
            // `main.drv` is the archetype's (its name scope while it is $this).
            ScriptObject* drv = in.findObject(ScriptObject::scoped(a.object->nameScope, "main.drv"));
            if (drv) in.registerAs("main.drv", drv);
            if (glog && next == 1) SDL_Log("crowd: iterate_frac %s main.drv %s (scope '%s')", a.name.c_str(), drv ? "found" : "missing", a.object->nameScope.c_str());
            in.evalValue(e.script);
            if (drv) in.unregisterName("main.drv", drv);
        }
    }
    if (savedDrv) in.registerAs("main.drv", savedDrv);
    in.var("this") = savedThis;
    ++revision_;
}

// A reaction sound (0x822DF350) [C]: the one playing stops, the new one
// plays; the names the venue's bank lacks (crowd_upto_peak...) are silent
// (a null ObjPtr in GH2).
void Crowd::reactionSound(const std::string& name) {
    if (name.empty()) return;
    const scene::Object* o = world_.venue().find(name);
    if (!o) return;
    if (!reaction_.empty()) world_.stopSound(reaction_);
    // At the options' sound effects volume, 0 dB in the attract mode
    // (0x822DF140, 0x822B0F08) [C].
    world_.playSound(name, nullptr, attract_ || !world_.synth() ? 0.0f : world_.synth()->fxVolumeDb());  // crowd_reactions: TRUE (config/sound.dta) [C data]
    reaction_ = name;
}

// The options' sound effects volume for the crowd streams and reactions:
// 0 dB in the attract mode (0x822DF140, 0x822B0F08) [C].
void Crowd::syncAudio(Interp& in) {
    if (ScriptObject* cfg = in.findObject("gamecfg")) {
        std::vector<Value> key{Value::symbol("mode")};
        Value mode;
        attract_ = cfg->handleNative(in, "get", key, mode) && mode.isText() && mode.s == "attract";
    }
    audio_->setFxVolumeDb(attract_ || !world_.synth() ? 0.0f : world_.synth()->fxVolumeDb());
}

bool Crowd::winCheerLegacy() {
    static const bool v = [] { const char* e = SDL_getenv("GD09_WINCHEER_LEGACY"); return e && *e && *e != '0'; }();
    return v;
}

// World messages the crowd audio follows (GH2's CrowdAudio is a game sink:
// intro_start_msg, music_start, game_won_msg, game_lost, excitement;
// 0x822DF9D8).
void Crowd::listen(Interp& in, const std::string& msg, const std::vector<Value>& args) {
    auto arg = [&](size_t k) { return k < args.size() ? in.evalValue(args[k]) : Value::integer(0); };
    const double now = world_.seconds();
    syncAudio(in);
    if (world_.silent) audio_->setEnabled(false, now);  // the backdrop: no crowd stream either
    if (p9Excite_) {
        static const std::map<std::string, int> authored = {{"crowd_won", -2}, {"crowd_realtime", -1}, {"crowd_mellow", 1}, {"crowd_normal", 2}, {"crowd_intense", 3}};
        static const std::map<std::string, int> game = {{"game_lost", -3}, {"game_won", -2}, {"game_won_band0", -2}, {"game_won_band1", -2}, {"game_won_tie", -2}, {"game_won_finale", -2}};
        static const bool xlog = SDL_getenv("GD09_CROWDLOG") != nullptr;
        if (auto it = authored.find(msg); it != authored.end()) {
            in.var("crowd.authored_excitement") = Value::integer(it->second);
            if (xlog) SDL_Log("crowd: authored excitement %d (%s)", it->second, msg.c_str());
        } else if (auto g = game.find(msg); g != game.end()) {
            in.var("crowd.game_excitement") = Value::integer(g->second);
        } else if (msg == "excitement") {
            in.var("crowd.game_excitement") = Value::integer(arg(0).integerValue());
            if (xlog) SDL_Log("crowd: game excitement %d", arg(0).integerValue());
        } else if (msg == "crowd_fists_on" || msg == "crowd_fists_off") {
            in.var("crowd.authored_action") = Value::symbol(msg == "crowd_fists_on" ? "fists" : "");
        } else if (msg == "playing_final_cam") {
            in.var("crowd.play_flags") = Value::integer(chr::kPlayNoBlend | chr::kPlayGraphLoop | chr::kPlayRealTime);
        }
    }
    if (msg == "intro_start_msg") {
        // 0x822DFCA8 [C]: crowd_begin (+0x64) whatever $encore, then the stream.
        const bool fast = arg(0).truthy(), encore = arg(1).truthy();
        // RB's CROWD_AUDIO_HANDLERS intro_start (config/crowd_audio.dta) [C
        // data]: crowd_begin and play_intro only when want_intro: no tour
        // performer, or its first song of the set (GD09-115).
        bool wantIntro = true;
        if (!crowdStreamsLegacy() && in.findObject("tour"))
            if (ScriptObject* perf = in.send("tour", "performer", {}).object) wantIntro = in.send(perf, "first_song", {}).truthy();
        if (wantIntro) {
            reactionSound("crowd_begin");
            audio_->introStart(fast, encore);
        }
        // GD09-115 timing check (GD09_SFXLOG=1): the stream at the intro's start.
        static const bool log = [] { const char* l = SDL_getenv("GD09_SFXLOG"); return l && *l && *l != '0'; }();
        if (log) SDL_Log("crowd timing: intro_start_msg at song %.0f ms, stream %d", now * 1000.0, int(audio_->playing()));
        // Rock Band's crowd.dta waits for intro_start instead: the game panel's
        // start (RB 0x8242E520) runs game.dta pick_intro, whose {handle ($this
        // intro_start)} reaches the game's sinks, the crowd's among them
        // (crowd.dta enter: add_sinks ... intro_start) [C data; I: at the
        // moment the port sends intro_start_msg]. It sets $crowd.tempo and
        // starts every archetype's realtime_idle.
        bool rb = false;
        for (State& s : crowds_)
            if (s.script && s.script->handler("intro_start") && !crowdLegacy()) rb = true, in.send(s.script, "intro_start", {}, false);
        if (!rb && !in.findObject("game"))
            for (State& s : crowds_) setFullness(s, encore ? 1.0f : 0.5f, encore ? 1.0f : 0.5f);
    } else if (msg == "music_start") {
        reactionSound(audio_->musicStart(excitement_, now));
        static const bool log = [] { const char* l = SDL_getenv("GD09_SFXLOG"); return l && *l && *l != '0'; }();
        if (log) SDL_Log("crowd timing: music_start at song %.0f ms, stream %d", now * 1000.0, int(audio_->playing()));
    } else if (msg == "excitement") {
        const int level = arg(0).integerValue();
        excitement_ = level;
        reactionSound(audio_->excitement(level, now));
        if (!in.findObject("game"))
            for (State& s : crowds_) setFullness(s, fullnessFor(level), fullnessFor(level));
    } else if (msg == "music_end" && !winCheerLegacy()) {
        // Audit 3 batch 4 (rules3 4.2): config/crowd_audio.dta music_end [C
        // data]: win_5.cue; in a band arrangement win_5.cue for band 0's
        // 5 stars, else win_4.cue. GD09_WINCHEER_LEGACY=1: crowd_win at
        // game_won_msg, as before.
        std::string cue = "win_5.cue";
        if (in.send("gamemode", "is_band_arrangement", {}, false).truthy()) {
            int stars = in.send("band", "num_stars", {}, false).integerValue();
            cue = stars == 5 ? "win_5.cue" : "win_4.cue";
        }
        const bool found = world_.venue().find(cue) != nullptr;
        if (found) {
            world_.stopSound(cue);
            world_.playSound(cue, nullptr, attract_ || !world_.synth() ? 0.0f : world_.synth()->fxVolumeDb());
        }
        winCheered_ = found;
        SDL_Log("crowd: music_end at %.0f ms: %s%s", now * 1000.0, cue.c_str(), found ? "" : " (not in the venue)");
    } else if (msg == "game_won_msg") {
        // RB's crowd_audio.dta has no game_won handler: the cheer came at
        // music_end (above) [C data].
        if (winCheerLegacy() || !winCheered_) reactionSound("crowd_win");
    } else if (msg == "game_lost") {
        // Only the reaction (+0x6c) [C 0x822DFD98]: the stream plays on until
        // lose.dta's {crowd_audio turn_off}.
        reactionSound("crowd_lose");
    } else if (msg == "encore_outro") {
        audio_->encoreOutro();
    }
}

// gd09 spec r5 7.2: the director's load_tempo <tempo> on male_base and
// female_base: clips.outfit (OutfitLoader type crowd_anim) loads
// char/crowd/anim/<sex>/tempo/<tempo>.milo (default medium), whose groups
// (bad, ok, great, rooftop_ok, rooftop_great) every crowd character of that
// sex plays [C files; I binding: one set per sex, attached to each main.drv].
void Crowd::loadTempo(const std::string& tempoIn) {
    if (crowdCharLegacy()) return;
    std::string tempo = tempoIn;
    for (char& ch : tempo) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    if (tempo.rfind("ktempo", 0) == 0) tempo = tempo.substr(6);
    if (tempo != "slow" && tempo != "medium" && tempo != "fast") tempo = "medium";
    int n = 0;
    for (auto& a : actors_) {
        if (!a->character) continue;
        chr::ClipDriver* d = a->character->mainDriver();
        if (!d) continue;
        const std::string sex = a->name.find("female") != std::string::npos ? "female" : "male";
        chr::ClipSet* set = clips_->get("", "char/crowd/anim/" + sex + "/tempo/" + tempo + ".milo");
        if (!set) continue;
        d->setOutfitSet(set);
        a->character->addSetChannels(d, set);
        ++n;
    }
    tempo_ = tempo;
    SDL_Log("crowd: load_tempo %s (from '%s'): %d characters", tempo.c_str(), tempoIn.c_str(), n);
    loadExtras();
}

// gd09 extras (spec r5 7.4, char/gen/extras.dta): the venue's OutfitLoader of
// type extras_<venue> names categories, each with its outfits; select_extras
// gathers every outfit, drops duplicates, shuffles them and gives each
// category a distinct one [C scripts]. [Q] simplest reading: in category
// order, the first shuffled outfit of the category's own list not yet taken
// (any of its list when all are). The loaded character is drawn for the
// venue's Character of the category's name while that shows; it starts
// hidden (on_outfit_loaded: set_showing FALSE). GD09_EXTRAS_LEGACY=1: none.
void Crowd::loadExtras() {
    static const bool legacy = SDL_getenv("GD09_EXTRAS_LEGACY") != nullptr;
    if (legacy || !extras_.empty()) return;
    Venue& v = world_.venue();
    const GameData& data = v.data();
    const scene::Object* loader = nullptr;
    v.forEach([&](scene::Object& o) {
        if (o.cls == "OutfitLoader" && o.header.type.rfind("extras_", 0) == 0) loader = &o;
    });
    if (!loader || !data.exists("char/gen/extras.dtb")) {
        SDL_Log("crowd: no extras (%s)", loader ? "no char/gen/extras.dtb" : "no extras_* OutfitLoader");
        return;
    }
    const std::string type = loader->header.type, venueName = type.substr(7);
    DataNode root;
    try {
        root = parseDtb(data.read("char/gen/extras.dtb"));
    } catch (const std::exception& e) {
        SDL_Log("crowd: extras.dtb: %s", e.what());
        return;
    }
    const DataNode* def = root.find(type);
    const DataNode* cats = def ? def->find("category") : nullptr;
    if (!cats) {
        SDL_Log("crowd: extras: %s has no categories", type.c_str());
        return;
    }
    std::vector<std::pair<std::string, std::vector<std::string>>> list;
    std::vector<std::string> all;
    for (size_t i = 1; i < cats->children.size(); ++i) {
        const DataNode& c = cats->children[i];
        if (!c.isList() || c.children.empty() || !c.children[0].isText()) continue;
        std::vector<std::string> outfits;
        if (const DataNode* os = c.find("outfits"))
            for (size_t k = 1; k < os->children.size(); ++k) {
                const DataNode& e = os->children[k];
                const std::string n = e.isList() && !e.children.empty() ? e.textAt(0) : e.isText() ? e.s : std::string();
                if (n.empty()) continue;
                outfits.push_back(n);
                if (std::find(all.begin(), all.end(), n) == all.end()) all.push_back(n);
            }
        list.emplace_back(c.children[0].s, outfits);
    }
    SDL_Log("crowd: %s: %zu categories, %zu outfits", type.c_str(), list.size(), all.size());
    for (size_t i = all.size(); i > 1; --i) std::swap(all[i - 1], all[size_t(rng_.integer(0, int(i)))]);
    std::vector<std::string> taken;
    for (const auto& [cat, outfits] : list) {
        if (outfits.empty()) {
            SDL_Log("crowd: extra %s: no outfits", cat.c_str());
            continue;
        }
        std::string pick;
        for (const std::string& o : all)
            if (std::find(outfits.begin(), outfits.end(), o) != outfits.end() && std::find(taken.begin(), taken.end(), o) == taken.end()) {
                pick = o;
                break;
            }
        if (pick.empty()) pick = outfits[size_t(rng_.integer(0, int(outfits.size())))];
        taken.push_back(pick);
        auto x = std::make_unique<Extra>();
        x->category = cat, x->outfit = pick;
        // The venue's Character of the name (in <venue>_char, which the
        // venue's find does not reach: every object is searched).
        v.forEach([&](scene::Object& o) {
            if (!x->proxy && o.name == cat && o.as<scene::CharacterObj>()) x->proxy = &o;
        });
        if (!x->proxy) {
            SDL_Log("crowd: extra %s: no venue Character", cat.c_str());
            continue;
        }
        const std::string path = scene::findMiloRelative(data, "", "char/extras/" + pick + ".milo");
        try {
            x->character = std::make_unique<chr::Character>(data, path, *clips_);
        } catch (const std::exception& e) {
            SDL_Log("crowd: extra %s: %s: %s", cat.c_str(), path.c_str(), e.what());
            continue;
        }
        const std::string sex = pick.rfind("female", 0) == 0 ? "female" : "male";
        if (chr::ClipDriver* d = x->character->mainDriver())
            if (chr::ClipSet* set = clips_->get("", "char/extras/body_" + sex + "/venues/" + venueName + ".milo")) {
                d->setClipSet(set);
                x->character->addSetChannels(d, set);
                d->rng = &rng_;
            }
        if (const auto* ch = x->proxy->as<scene::CharacterObj>(); ch && !ch->rnd.environment.empty() && ch->dir) x->env = ch->dir->resolve<scene::Environ>(ch->rnd.environment);
        SDL_Log("crowd: extra %s = %s (environ %s)", cat.c_str(), pick.c_str(), x->env ? x->env->name.c_str() : "none");
        extras_.push_back(std::move(x));
    }
}

Crowd::Extra* Crowd::extraFor(const scene::Object* proxy) {
    for (auto& x : extras_)
        if (x->proxy == proxy) return x->character ? x.get() : nullptr;
    return nullptr;
}
