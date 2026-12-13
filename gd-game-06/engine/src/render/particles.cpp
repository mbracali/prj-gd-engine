// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/particles.h"
#include "render/venue_view.h"

#include <SDL3/SDL_log.h>

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <functional>

#include "data/disc.h"
#include "data/pak.h"
#include "data/qbkey.h"
#include "data/texture.h"
#include "data/venue.h"
#include "render/camera.h"
#include "render/gh3_shader.h"
#include "render/rmath.h"
#include "render/venue_lights.h"
#include "script/natives_core.h"
#include "script/vm.h"

namespace {

constexpr uint32_t K(const char* s) { return qbkey::key(s); }
constexpr double kStepMs = 1000.0 / 60.0;
constexpr size_t kMaxParticles = 20000;

const qb::Struct* structOf(const qb::Value* v) { return v && v->type == qb::Type::Struct && v->st ? v->st.get() : nullptr; }
uint32_t keyOf(const qb::Value* v) { return v && (v->type == qb::Type::Key || v->type == qb::Type::KeyPtr) ? v->key : 0; }
float num(const qb::Value* v, float f) { return v && (v->type == qb::Type::Float || v->type == qb::Type::Int) ? v->number() : f; }
venue::Vec3 vec(const qb::Value* v, venue::Vec3 f) {
    if (!v || (v->type != qb::Type::Vector && v->type != qb::Type::Pair)) return f;
    return {v->f[0], v->f[1], v->type == qb::Type::Vector ? v->f[2] : 0.0f};
}

// A particle's random numbers: a hash of the system's seed and the index.
float rnd(uint64_t seed, uint64_t i, uint32_t k) {
    uint64_t x = seed ^ (i * 0x9E3779B97F4A7C15ull) ^ (uint64_t(k) << 48);
    x ^= x >> 33, x *= 0xFF51AFD7ED558CCDull, x ^= x >> 33, x *= 0xC4CEB9FE1A85EC53ull, x ^= x >> 33;
    return float(x >> 40) / float(1 << 24);
}

const char* kVertex = R"(
layout(location = 0) in vec3 aPos;
layout(location = 2) in vec4 aColor;
layout(location = 3) in vec2 aUv;
layout(std140) uniform GdParticleFrame { mat4 uViewProj; vec4 uParams; };
out vec4 vColor;
out vec2 vUv;
void main() {
    vColor = aColor;
    vUv = aUv;
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
)";

// The quick material's look [I: GH3's particlequickmaterial shaders draw the
// texture x the particle colour; lighting and burn are not reproduced].
const char* kFragment = R"(
in vec4 vColor;
in vec2 vUv;
layout(std140) uniform GdParticleFrame { mat4 uViewProj; vec4 uParams; };
uniform sampler2D sTex;
out vec4 fragColor;
void main() {
    vec4 c = texture(sTex, vUv) * vColor;
    if (c.a < uParams.x) discard;
    // The burn (ParticleQuickMaterialNoLighting, m_Burn): a' = (1 - burn) a,
    // rgb x a x a', drawn premultiplied [C].
    if (uParams.y > 0.0) {
        float a2 = (1.0 - uParams.y) * c.a;
        c.rgb *= c.a * a2;
        c.a = a2;
    }
    fragColor = c;
}
)";

struct PVtx {
    float pos[3];
    uint8_t col[4];
    float uv[2];
};

}  // namespace

Particles::Particles() = default;
Particles::~Particles() { shutdown(); }

gfx::ProgramDesc Particles::programDesc() {
    gfx::ProgramDesc d;
    d.name = "particles";
    d.vertex = kVertex;
    d.fragment = kFragment;
    d.uniformBlocks = {"GdParticleFrame"};
    d.samplers = {"sTex"};
    return d;
}

double Particles::System::end() const { return start + (p.delay + p.lifetime + p.lifeMax) * 1000.0; }

bool Particles::start(const Disc& disc, const Globals& g, const venue::Venue& v, const Chart& chart, const venue::PerfTimeline* perf,
                      double startMs, std::string& error) {
    (void)disc;
    v_ = &v;
    perf_ = perf;
    systems_.clear();
    const qb::Struct* map = structOf(v.find(v.key("_lightshow_mapping")));
    if (!map) {
        error = v.zone + ": no light show mapping";
        return false;
    }
    pyroScript_ = keyOf(map->find(K("pyro_script")));
    perfScripts_.clear();
    if (const qb::Struct* tr = structOf(map->find(K("transitions"))))
        if (const qb::Value* a = tr->find(K("performance")); a && a->type == qb::Type::Array && a->arr)
            for (const qb::Value& s : a->arr->values) perfScripts_.push_back(keyOf(&s));
    // LightShow_NoteMapping: note 56 runs LightShow_PyroEvent, lightshow_offset_ms early [C; I: the sign].
    offsetMs_ = qbNumber(g, K("lightshow_offset_ms"), 100);
    fretbars_ = chart.fretbars;
    pyroTimes_.clear();
    for (const ChartEvent& e : chart.lightshow)
        if (e.note == 56) pyroTimes_.push_back(double(e.time) - offsetMs_);
    std::sort(pyroTimes_.begin(), pyroTimes_.end());
    // The drum iterator: drum note 36 broadcasts drumkick_left, 48
    // drumkick_right, kickevent_lead_time (185 ms) before the note (it waits
    // drum_anim_lead_time - kickevent_lead_time after reaching the note
    // drum_anim_lead_time early) [M: lab, anim round 3 answers 1.4]; the
    // speakers' Venue_PulseDrum* then wait drum_kick_anim_delay (0.2 s) and
    // pulse [C data: the scripts].
    kicks_.clear(), kickAt_ = 0, gemOffsetMs_ = 0;
    {
        const double lead = qbInt(g, K("kickevent_lead_time"), 185);
        for (const ChartEvent& e : chart.drums)
            if (e.note == 36 || e.note == 48) kicks_.push_back({double(e.time) - lead, K(e.note == 36 ? "drumkick_left" : "drumkick_right")});
        std::sort(kicks_.begin(), kicks_.end());
    }
    pyroAt_ = perfAt_ = 0;
    lastPerf_ = venue::Performance::Medium;
    vmTime_ = startMs;
    // A VM of its own over the globals plus the zone's scripts.
    g_ = std::make_unique<Globals>(g);
    for (const qb::File& f : v.files) g_->add(f);
    vm_ = std::make_unique<qs::Vm>(*g_);
    qs::addCoreNatives(*vm_);
    vm_->addNative("GetUniqueCompositeObjectID", [](qs::Vm&, qs::ScriptRun& run, qb::Struct& p) {
        if (!run.frames.empty() && run.frames.back().locals)
            qs::Vm::set(*run.frames.back().locals, K("uniqueid"), qs::Vm::makeKey(keyOf(qs::Vm::param(p, K("preferredid")))));
        return true;
    });
    vm_->addNative("CreateParticleSystem_fast", [this](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        create(vec(qs::Vm::param(p, K("pos")), {}), qs::Vm::param(p, K("params_script")), vmTime_);
        return true;
    });
    // CreateParticleSystem name = id pos = ... params_script = ... groupid =
    // (Z_Party_Pyro's lantern sparks): the same emitter, named [C script; I:
    // the name and group only matter to its destroy calls, none in a song].
    // Named and grouped (DestroyParticlesByGroupID below); with ObjID = a
    // zone node and no pos, at that node and moving with it (z_HOF's
    // firework rockets on z_HOF_GFX_FX_Fireworks_LaunchBox_01, which
    // obj_movetopos lifts 17 m in 1 s) [C scripts z_HOF_Encore_FireworkLaunch01..04].
    vm_->addNative("CreateParticleSystem", [this](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        const qb::Value* pv = qs::Vm::param(p, K("pos"));
        const uint32_t obj = keyOf(qs::Vm::param(p, K("ObjID")));
        const venue::Node* node = !pv && obj ? v_->node(obj) : nullptr;
        const size_t before = systems_.size();
        create(node ? node->pos : vec(pv, {}), qs::Vm::param(p, K("params_script")), vmTime_);
        if (systems_.size() == before) return true;
        System& s = systems_.back();
        s.name = keyOf(qs::Vm::param(p, K("name"))), s.group = keyOf(qs::Vm::param(p, K("groupID")));
        if (node) s.node = obj;
        return true;
    });
    vm_->addNative("DestroyParticlesByGroupID", [this](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        const uint32_t g = keyOf(qs::Vm::param(p, K("groupID")));
        if (!g) return true;
        // ifEmpty = 1: no new particles, gone when the last one is (as `destroy ifempty`) [I].
        if (qs::Vm::number(qs::Vm::param(p, K("ifEmpty")), 0) != 0) {
            for (System& s : systems_)
                if (s.group == g) s.p.lifetime = std::max(0.0f, std::min(s.p.lifetime, float((vmTime_ - s.start) / 1000.0 - s.p.delay)));
        } else {
            destroyGroup(g);
        }
        return true;
    });
    // SetShadowDirFromLight name = <light> (z_soundcheck's node scripts, the
    // character hub): the dynamic shadow's light (VenueStage::shadowPass) [C
    // scripts]. `shadow` (the same scripts' bare call) is absorbed [I: its use].
    vm_->addNative("SetShadowDirFromLight", [this](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        const qb::Value* n = qs::Vm::param(p, K("name"));
        if (n) shadowLight = n->key;
        return true;
    });
    vm_->addNative("shadow", [](qs::Vm&, qs::ScriptRun&, qb::Struct&) { return true; });
    // The camera scripts' calls [C scripts CameraCuts_NewIntro, <zone>_camera_encore]:
    // ccam_domorph {LockTo pos Quat FOV time}; ccam_waitmorph waits for it;
    // the hand-cam amplitudes, the crowd-model switch and CameraCuts_CalcTime /
    // WaitScript are the director's (its shot length) [I].
    vm_->addNative("ccam_domorph", [this](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        if (camMorph) camMorph(p, vmTime_);
        return true;
    });
    vm_->addNative("ccam_waitmorph", [this](qs::Vm&, qs::ScriptRun& run, qb::Struct&) {
        if (!camMorphDone || camMorphDone(vmTime_)) return true;
        run.waitFor = [this] { return !camMorphDone || camMorphDone(vmTime_); };
        return true;
    });
    // ccam_freeze: the camera stays where it is, unlocked [I: as the menus']; every
    // venue script that calls it cuts with ccam_domorph next (the Aerosmith
    // entrance's last shot), so nothing is drawn of the frozen pose.
    // The hand cam: CameraCuts_SetHandCamParams {amplitudeposition
    // amplituderotation} runs as the script it is (guitar_cameras.qb):
    // ccam_enablehandcam {shakeenabled driftenabled}, then
    // ccam_sethandcamparams with the motion / drift signals the director
    // already holds (stage.md R2-5) and the two amplitudes, which differ by
    // caller (z_MaxsKC_Camera_Encore 0.05 / -0.08 from its first shot on,
    // CameraCuts_HandCamSmooth 0.05 / -0.08 or 0.01 / -0.01 while zooming)
    // [C scripts].
    vm_->addNative("ccam_enablehandcam", [this](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        auto flag = [&](const char* n) {
            const qb::Value* v = qs::Vm::param(p, K(n));
            return v && (v->type == qb::Type::Key || v->type == qb::Type::KeyPtr) ? v->key == K("true") : v && v->number() != 0;
        };
        if (camHandCam) camHandCam(flag("shakeenabled"), flag("driftenabled"), vmTime_);
        return true;
    });
    vm_->addNative("ccam_sethandcamparams", [this](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        auto amp = [&](const char* n, float d) {
            const qb::Value* v = qs::Vm::param(p, K(n));
            const qb::Value* a = v && v->type == qb::Type::Struct && v->st ? v->st->find(K("amplitude")) : nullptr;
            return a ? a->number() : d;
        };
        if (camHandCamParams) camHandCamParams(amp("amplitudeposition", 0.24f), amp("amplituderotation", -0.384f));
        return true;
    });
    for (const char* n : {"enable_crowd_models_cfunc", "CameraCuts_CalcTime", "CameraCuts_WaitScript", "ccam_freeze"})
        vm_->addNative(n, [](qs::Vm&, qs::ScriptRun&, qb::Struct&) { return true; });
    // The node is the call's first unnamed value (`IsCreated <nodeName>`):
    // a key, which Vm::positional skips as a flag. With positional the
    // SafeCreate guard never passed and SafeCreate never created anything
    // (z_MaxsKC's encore flares, #214).
    auto nodeArg = [](const qb::Struct& p) -> const qb::Value* {
        for (const qb::Item& it : p.items)
            if (it.name == 0) return &it.value;
        return nullptr;
    };
    vm_->addNative("IsCreated", [this, nodeArg](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        const qb::Value* n = nodeArg(p);
        const venue::Node* node = n ? v_->node(keyOf(n)) : nullptr;
        if (!node) return false;
        // Create / Kill by the zone's scripts (SafeCreate / SafeKill) override createdatstart.
        if (auto it = visibility_.find(node->name); it != visibility_.end()) return it->second != 0;
        return node->createdAtStart;
    });
    // IsInNodeArray <node> (SafeCreate's guard): the zone has that node [C scripts].
    vm_->addNative("IsInNodeArray", [this, nodeArg](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        const qb::Value* n = nodeArg(p);
        return n && v_->node(keyOf(n)) != nullptr;
    });
    addObjectNatives();
    // Create / Kill {name = node} (misclightutils.qb SafeCreate / SafeKill:
    // z_party's Christmas lights by performance): shown / hidden; a
    // particleobject stops emitting when killed [C scripts; I: the drawing].
    // ScreenFX_* on bg_viewport's FlashBS (ScreenFlashOn / Off, misclightutils.qb):
    // a bright_sat at the given Brightness / Contrast; an update with `time`
    // eases to its values over that time [C scripts; I: the ease is linear].
    auto fxParams = [](const qb::Struct& p, float& b, float& c, double& time) {
        b = 1, c = 1, time = 0;
        for (const qb::Item& it : p.items) {
            if (it.name == 0 && it.value.st) {  // ( $ScreenFlash_TOD_Manager.screen_FX[0] )
                b = num(it.value.st->find(K("Brightness")), b), c = num(it.value.st->find(K("Contrast")), c);
                continue;
            }
            if (it.name == K("Brightness")) b = num(&it.value, b);
            if (it.name == K("Contrast")) c = num(&it.value, c);
            if (it.name == K("time")) time = num(&it.value, 0);
        }
    };
    auto isFlash = [](const qb::Struct& p) {
        const qb::Value* n = qs::Vm::param(p, K("name"));
        return n && n->key == K("FlashBS");
    };
    // Any other instance on the venue viewport (z_MaxsKC_Encore_ScreenFX, a
    // bright_sat with colour mixes): kept by name until removed; VenueStage
    // runs it after the TOD's [C scripts z_MaxsKC_Encore_FX_AddBlueScreenFX].
    auto fxName = [](const qb::Struct& p) {
        const qb::Value* n = qs::Vm::param(p, K("name"));
        return n ? n->key : 0u;
    };
    auto fxFind = [this](uint32_t name) {
        return std::find_if(fxInstances_.begin(), fxInstances_.end(), [name](const auto& e) { return e.first == name; });
    };
    vm_->addNative("ScreenFX_AddFXInstance", [this, fxParams, isFlash, fxName, fxFind](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        if (!isFlash(p)) {
            if (const uint32_t n = fxName(p); n && fxFind(n) == fxInstances_.end()) fxInstances_.emplace_back(n, p);
            return true;
        }
        double time = 0;
        fxParams(p, flash_.b1, flash_.c1, time);
        flash_.on = true, flash_.b0 = flash_.b1, flash_.c0 = flash_.c1, flash_.t0 = vmTime_, flash_.dur = 0;
        ++flashes;
        return true;
    });
    vm_->addNative("ScreenFX_UpdateFXInstanceParams", [this, fxParams, isFlash](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        if (!isFlash(p) || !flash_.on) return true;
        float b = 1, c = 1;
        double time = 0;
        flash(vmTime_, flash_.b0, flash_.c0);
        fxParams(p, b, c, time);
        flash_.b1 = b, flash_.c1 = c, flash_.t0 = vmTime_, flash_.dur = time * 1000.0;
        if (flash_.dur <= 0) flash_.b0 = b, flash_.c0 = c;
        return true;
    });
    vm_->addNative("ScreenFX_RemoveFXInstance", [this, isFlash, fxName, fxFind](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        if (isFlash(p)) flash_.on = false;
        else if (auto it = fxFind(fxName(p)); it != fxInstances_.end()) fxInstances_.erase(it);
        return true;
    });
    vm_->addNative("ScreenFX_FXInstanceExists", [this, isFlash, fxName, fxFind](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        return isFlash(p) ? flash_.on : fxFind(fxName(p)) != fxInstances_.end();
    });
    addLightNatives();
    vm_->addNative("ViewportExists", [](qs::Vm&, qs::ScriptRun&, qb::Struct&) { return true; });
    // CompositeObjectExists {name}: a band member of the venue's band (Band_PlaySimpleAnim's
    // guard: the Rhythm member does not exist with one player) or a created node [C scripts].
    vm_->addNative("CompositeObjectExists", [this](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        const qb::Value* n = qs::Vm::param(p, K("name"));
        if (!n)
            for (const qb::Item& it : p.items)
                if (!it.name && (it.value.type == qb::Type::Key || it.value.type == qb::Type::KeyPtr)) n = &it.value;
        if (!n) return false;
        if (memberExists_ && memberExists_(n->key)) return true;
        if (auto it = visibility_.find(n->key); it != visibility_.end()) return it->second != 0;
        const venue::Node* node = v_->node(n->key);
        return node && node->createdAtStart;
    });
    // CastToInteger <local> (SetLightIntensityOverTime's step count) [C script use].
    vm_->addNative("CastToInteger", [](qs::Vm&, qs::ScriptRun& run, qb::Struct& p) {
        const qb::Value* n = nullptr;
        for (const qb::Item& it : p.items)
            if (!it.name) n = &it.value;
        if (!n || run.frames.empty() || !run.frames.back().locals) return false;
        qb::Struct& l = *run.frames.back().locals;
        if (const qb::Value* v = qs::Vm::param(l, n->key)) qs::Vm::set(l, n->key, qs::Vm::makeInt(int32_t(qs::Vm::number(v, 0))));
        return true;
    });
    // Create {name | prefix} / Kill {name | prefix}: the node, or every node
    // whose name starts with the prefix (z_nipmuc_create_encorevan's
    // `Create prefix = z_nipmuc_encorevan`: the static van and its 26
    // speaker cones; the entrance FX's `Create prefix = FX_BandTrans`) [C
    // scripts; S: research cutscenes_r11 Q1.2 B.1, D]. A node created later
    // than the level's start runs its triggerscript then (the van's cones'
    // Venue_PulseAny, the commander box's z_nipmuc_van_rumble) [C data; I: at
    // the Create]; a killed node's scripts stop.
    auto byPrefix = [this](const qb::Struct& p, auto&& fn) {
        if (const qb::Value* n = qs::Vm::param(p, K("name"))) return fn(n->key);
        const qb::Value* pre = qs::Vm::param(p, K("prefix"));
        if (!pre) return;
        std::string prefix = pre->type == qb::Type::String ? pre->str : qbkey::names().get(keyOf(pre));
        std::transform(prefix.begin(), prefix.end(), prefix.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        if (prefix.empty()) return;
        for (const venue::Node& nd : v_->nodes) {
            std::string name = qbkey::names().get(nd.name);
            std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            if (name.compare(0, prefix.size(), prefix) == 0) fn(nd.name);
        }
    };
    vm_->addNative("Create", [this, byPrefix](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        byPrefix(p, [this](uint32_t key) { createNode(key); });
        return true;
    });
    vm_->addNative("Kill", [this, byPrefix](qs::Vm&, qs::ScriptRun& run, qb::Struct& p) {
        byPrefix(p, [this, &run](uint32_t key) {
            const bool wasCreated = visibility_.count(key) && visibility_[key] == 1;
            visibility_[key] = 0, setEmitRate(key, 0, vmTime_);
            const venue::Node* n = v_->node(key);
            if (wasCreated && n && !n->createdAtStart)
                for (auto& r : vm_->runs())
                    if (r && r->object == key && r.get() != &run) vm_->kill(r->id);
        });
        return true;
    });
    // The particleobject nodes (class particleobject, scriptreference = its
    // GP_* parameters): one emitter each at the node; the created ones emit
    // their emit_rate from the start, `<node> : emitrate {rate}` changes it
    // (z_party's Performance_Changed) [C data; I: the emitter model].
    // The flexibleparticle component's init (821CE4A8) reads the
    // scriptreference struct when the node has one, else the node's own
    // keys (z_hell's, z_video's, z_wikker's fires have only those) [C].
    nodeEmitters_.clear();
    for (const venue::Node& n : v.nodes) {
        if (n.cls != K("particleobject") || !n.st) continue;
        NodeEmitter e;
        e.pos = n.pos;
        if (const qb::Value* ref = n.st->find(K("scriptreference"))) {
            e.params = *ref;
        } else {
            e.params.type = qb::Type::Struct;
            e.params.st = std::make_shared<qb::Struct>(*n.st);
        }
        const qb::Value* gp = (e.params.type == qb::Type::Key || e.params.type == qb::Type::KeyPtr) ? g_->find(e.params.key) : &e.params;
        const qb::Struct* gs = structOf(gp);
        e.ownRate = gs ? num(g_->field(*gs, K("emit_rate")), 0) : 0;
        e.ownLifetime = gs ? num(g_->field(*gs, K("lifetime")), 0) : 0;
        e.atStart = n.createdAtStart;
        nodeEmitters_[n.name] = e;
        if (n.createdAtStart) setEmitRate(n.name, e.ownRate, startMs);
    }
    if (!nodeEmitters_.empty()) SDL_Log("particles %s: %llu particle objects", v.zone.c_str(), static_cast<unsigned long long>(nodeEmitters_.size()));
    // The nodes' trigger scripts: a created node runs its triggerscript on
    // itself [C data: e.g. z_party's globes (Z_Party_GlobeRot01Script),
    // z_video's fans (Z_Video_G_RMM_fantop02Script); I: at the level's start].
    size_t triggers = 0;
    for (const venue::Node& n : v.nodes) {
        if (!n.st) continue;
        if (!n.createdAtStart) {
            // crowd_create_lighters creates the lighter geometry at the song's start [C script].
            std::string nm = qbkey::names().get(n.name);
            std::transform(nm.begin(), nm.end(), nm.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            if (nm.find("_lighter_geo") == std::string::npos) continue;
        }
        const uint32_t ts = keyOf(n.st->find(K("triggerscript")));
        if (!ts || !vm_->code(ts)) continue;
        vm_->spawnOn(ts, qb::Struct{}, n.name);
        ++triggers;
    }
    for (const char* noop : {"SpawnSound", "PlaySound", "Obj_PlaySound", "SoundEvent", "SetSpawnInstanceLimits", "RequireParams"})
        vm_->addNative(noop, [](qs::Vm&, qs::ScriptRun&, qb::Struct&) { return true; });
    using ull = unsigned long long;
    // A mid-song start: the drum kicks and pyro notes before it are past.
    kickAt_ = size_t(std::lower_bound(kicks_.begin(), kicks_.end(), std::make_pair(startMs, uint32_t(0))) - kicks_.begin());
    pyroAt_ = size_t(std::lower_bound(pyroTimes_.begin(), pyroTimes_.end(), startMs) - pyroTimes_.begin());
    SDL_Log("particles %s: %llu pyro notes (%s), %llu performance scripts", v.zone.c_str(), ull(pyroTimes_.size()),
            pyroScript_ ? qbkey::names().get(pyroScript_).c_str() : "no pyro script", ull(perfScripts_.size()));
    if (std::getenv("GD06_PARTICLES_LOG"))
        for (double t : pyroTimes_) SDL_Log("particles: pyro at %.0f ms", t);
    if (triggers) SDL_Log("particles %s: %llu node trigger scripts", v.zone.c_str(), ull(triggers));
    return pyroScript_ || !perfScripts_.empty() || triggers;
}

float Particles::Axis::at(double t) const {
    if (rate == 0) return a0;
    const float a = a0 + rate * float((t - t0) / 1000.0);
    if (!target) return a;
    return rate > 0 ? std::min(a, to) : std::max(a, to);
}

float Particles::Motion::scale(double t) const {
    if (sDur <= 0 || t >= sT0 + sDur) return sTo;
    const float u = float(std::max(0.0, (t - sT0) / sDur));
    return s0 + (sTo - s0) * u;
}

void Particles::playerHit(double ms, uint8_t frets) {
    if (frets) hits_.push_back({ms, frets});
}

float Particles::pulse(const Motion& m, double ms) const {
    // AddPulseEvent: on the event the scale goes to amount for a game frame,
    // then back over `time` [I: as Venue_PulseOnEvents' own delay branch:
    // obj_applyscaling, Wait 1 gameframe, obj_morphscaling].
    if (!m.pulseFrets) return 1;
    for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
        if (ms - it->first > 1000.0) break;
        if (it->first > ms || !(it->second & m.pulseFrets)) continue;
        const double dt = ms - it->first;
        if (dt < kStepMs) return m.pulseAmount;
        const double back = m.pulseTime * 1000.0;
        if (dt >= kStepMs + back) return 1;
        return m.pulseAmount + (1 - m.pulseAmount) * float((dt - kStepMs) / back);
    }
    return 1;
}

bool Particles::Axis::done(double t) const { return !target || rate == 0 || at(t) == to; }

venue::Vec3 Particles::Motion::pos(double t) const {
    if (mDur <= 0 || t >= m0 + mDur) return to;
    const float u = float(std::max(0.0, (t - m0) / mDur));
    return {from[0] + (to[0] - from[0]) * u, from[1] + (to[1] - from[1]) * u, from[2] + (to[2] - from[2]) * u};
}

void Particles::addLightNatives() {
    // The zones' transition / encore FX light natives (z_MaxsKC's encore
    // lightning, the Aerosmith entrances; misc_fx.qb SetLightIntensityOverTime)
    // on the venue's light show [C scripts; S: research cutscenes_r11 Q1.7, Q2].
    // GD06_LIGHT_LOG=1 (development aid): each call logged.
    static const bool log = SDL_getenv("GD06_LIGHT_LOG") != nullptr;
    auto nameOf = [](const qb::Struct& p) {
        const qb::Value* n = qs::Vm::param(p, K("name"));
        return n ? keyOf(n) : 0u;
    };
    auto say = [this](const char* what, uint32_t name, float v, bool ok) {
        if (log) SDL_Log("lights: %.0f ms %s %s %.2f%s", vmTime_, what, qbkey::names().get(name).c_str(), double(v), ok ? "" : " (no such light)");
    };
    vm_->addNative("EnableLight", [this, nameOf, say](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        const uint32_t n = nameOf(p);
        say("EnableLight", n, 1, lightCtl_ && lightCtl_->setLightEnabled(n, true));
        return true;
    });
    vm_->addNative("DisableLight", [this, nameOf, say](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        const uint32_t n = nameOf(p);
        say("DisableLight", n, 0, lightCtl_ && lightCtl_->setLightEnabled(n, false));
        return true;
    });
    vm_->addNative("SetLightIntensity", [this, nameOf, say](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        const uint32_t n = nameOf(p);
        const float i = num(qs::Vm::param(p, K("intensity")), 0);
        say("SetLightIntensity", n, i, lightCtl_ && lightCtl_->setLightIntensity(n, i, vmTime_));
        return true;
    });
    // GetLightIntensity {name}: <i> = its intensity now (SetLightIntensityOverTime reads <i>) [C script].
    vm_->addNative("GetLightIntensity", [this, nameOf](qs::Vm&, qs::ScriptRun& run, qb::Struct& p) {
        float i = 0;
        if (!lightCtl_ || !lightCtl_->lightIntensity(nameOf(p), vmTime_, i)) return false;
        if (!run.frames.empty() && run.frames.back().locals) qs::Vm::set(*run.frames.back().locals, K("i"), qs::Vm::makeFloat(i));
        return true;
    });
    // SetLightColor {name r g b}: 0..255 a channel [C scripts: the entrance FX].
    vm_->addNative("SetLightColor", [this, nameOf, say](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        const uint32_t n = nameOf(p);
        const venue::Vec3 c{num(qs::Vm::param(p, K("r")), 255) / 255.0f, num(qs::Vm::param(p, K("g")), 255) / 255.0f,
                            num(qs::Vm::param(p, K("b")), 255) / 255.0f};
        say("SetLightColor", n, c[0], lightCtl_ && lightCtl_->setLightColor(n, c, vmTime_));
        return true;
    });
    vm_->addNative("PushWorldLights", [this](qs::Vm&, qs::ScriptRun&, qb::Struct&) {
        if (lightCtl_) lightCtl_->pushWorldLights();
        if (log) SDL_Log("lights: %.0f ms PushWorldLights", vmTime_);
        return true;
    });
    vm_->addNative("PopWorldLights", [this](qs::Vm&, qs::ScriptRun&, qb::Struct&) {
        if (lightCtl_) lightCtl_->popWorldLights();
        if (log) SDL_Log("lights: %.0f ms PopWorldLights", vmTime_);
        return true;
    });
    vm_->addNative("EnableLightGroup", [this, nameOf, say](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        const uint32_t n = nameOf(p);
        if (lightCtl_ && n) lightCtl_->enableGroup(n);
        say("EnableLightGroup", n, 1, true);
        return true;
    });
    vm_->addNative("DisableLightGroup", [this, nameOf, say](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        const uint32_t n = nameOf(p);
        if (lightCtl_ && n) lightCtl_->disableGroup(n);
        say("DisableLightGroup", n, 0, true);
        return true;
    });
    // SetShadowDir {heading pitch} (degrees): the global shadow direction
    // [M: research floor_r6 Q5; gh3shader::setShadowDirHeadingPitch].
    vm_->addNative("SetShadowDir", [](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        gh3shader::setShadowDirHeadingPitch(num(qs::Vm::param(p, K("heading")), 0), num(qs::Vm::param(p, K("pitch")), 0));
        return true;
    });
    // ChangeNodeFlag {<flag> <0|1>} / GetNodeFlag {<flag>} / NodeFlagExists
    // {<flag>}: the node flags (createdonprogress / createdfromvariable) the
    // light show and the venue's nodes are created by [C scripts z_MaxsKC_CreateJack, Load_Venue].
    auto flagArgs = [](const qb::Struct& p, uint32_t& flag, int& value) {
        flag = 0, value = -1;
        for (const qb::Item& it : p.items) {
            if (it.name) continue;
            if (!flag && (it.value.type == qb::Type::Key || it.value.type == qb::Type::KeyPtr)) flag = it.value.key;
            else if (it.value.type == qb::Type::Int || it.value.type == qb::Type::Float) value = it.value.number() != 0 ? 1 : 0;
        }
    };
    vm_->addNative("ChangeNodeFlag", [this, flagArgs](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        uint32_t f = 0;
        int v = -1;
        flagArgs(p, f, v);
        if (lightCtl_ && f && v >= 0) lightCtl_->setFlag(f, v != 0);
        if (log) SDL_Log("lights: %.0f ms ChangeNodeFlag %s %d", vmTime_, qbkey::names().get(f).c_str(), v);
        return true;
    });
    vm_->addNative("GetNodeFlag", [this, flagArgs](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        uint32_t f = 0;
        int v = -1;
        flagArgs(p, f, v);
        return show_ && f && show_->flag(f);
    });
    vm_->addNative("NodeFlagExists", [this, flagArgs](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        uint32_t f = 0;
        int v = -1;
        flagArgs(p, f, v);
        if (!f || !v_) return false;
        for (const venue::Node& n : v_->nodes)
            if (n.createdOn == f) return true;
        for (const venue::Light& l : v_->lights)
            if (l.createdOn == f) return true;
        return false;
    });
}

void Particles::createNode(uint32_t key) {
    static const bool plog = std::getenv("GD06_PARTICLES_LOG") != nullptr;
    if (plog)
        SDL_Log("particles: %.0f ms Create %s (%s)", vmTime_, qbkey::names().get(key).c_str(),
                nodeEmitters_.count(key) ? "a particle object" : "not a particle object");
    const bool already = visibility_.count(key) && visibility_[key] == 1;
    visibility_[key] = 1;
    // A particleobject created (z_wikker's Z_Wikker_Start_DinoFlames):
    // it emits its emit_rate [C scripts; I: from the Create].
    if (auto it = nodeEmitters_.find(key); it != nodeEmitters_.end() && !it->second.system) {
        NodeEmitter& e = it->second;
        setEmitRate(key, e.ownRate, vmTime_);
        // One with a lifetime (z_MaxsKC's encore flares, lifetime
        // 1): it emits for that long and is gone, so the next
        // SafeCreate creates it again [S: research cutscenes_r11 Q2
        // "they die by their own lifetime"; I: emission = the life].
        // GD06_NODE_LIFETIME_LEGACY=1 (development aid): emits until killed, as before.
        static const bool legacy = SDL_getenv("GD06_NODE_LIFETIME_LEGACY") != nullptr;
        if (!legacy && !e.atStart && e.ownLifetime > 0 && e.system) {
            for (System& s : systems_)
                if (s.seed == e.system) s.p.lifetime = e.ownLifetime;
            e.expires = true, e.expire = vmTime_ + double(e.ownLifetime) * 1000.0;
        }
        if (plog)
            SDL_Log("particles: %.0f ms %s emits, lifetime %.2f s (until %.0f ms)", vmTime_, qbkey::names().get(key).c_str(), double(e.ownLifetime),
                    e.expire);
    }
    // Its triggerscript, when created after the level's start.
    const venue::Node* n = v_->node(key);
    if (already || !n || n->createdAtStart || !n->st) return;
    const uint32_t ts = keyOf(n->st->find(K("triggerscript")));
    if (ts && vm_->code(ts)) vm_->spawnOn(ts, qb::Struct{}, key);
}

void Particles::addObjectNatives() {
    auto setLocal = [](qs::ScriptRun& run, uint32_t name, qb::Value v) {
        if (!run.frames.empty() && run.frames.back().locals) qs::Vm::set(*run.frames.back().locals, name, std::move(v));
    };
    // GameObj_PlayAnim {Anim blendduration} / GameObj_WaitAnimFinished on a
    // stage ped (the scripts' anim_command degenerateblend_addbranch and
    // timer_waitanimcomplete) [C scripts gameobj; I: the C anim tree].
    vm_->addNative("GameObj_PlayAnim", [this](qs::Vm&, qs::ScriptRun& run, qb::Struct& p) {
        if (!run.object) return true;
        // No stage peds in the zone (no hook): as an object that is not a
        // ped (the hook's -1), the wait is one game frame. It was none, and
        // crowd_play_adjusting_random_anims on z_Fenway's TRG_Ped_Crowd
        // (begin ... GameObj_PlayAnim / GameObj_WaitAnimFinished ... repeat)
        // looped the VM's whole instruction budget at every step: ~8 ms of
        // every frame, the frame rate under 60 (GD06 #198) [I].
        const uint32_t anim = keyOf(qs::Vm::param(p, K("Anim")));
        const double len = animHook_ ? animHook_(run.object, anim, qs::Vm::number(qs::Vm::param(p, K("blendduration")), -1), vmTime_) : -1.0;
        animEnd_[run.object] = vmTime_ + std::max(kStepMs, len);
        return true;
    });
    vm_->addNative("GameObj_WaitAnimFinished", [this](qs::Vm&, qs::ScriptRun& run, qb::Struct&) {
        const uint32_t obj = run.object;
        if (!animEnd_.count(obj)) return true;
        run.waitFor = [this, obj] { return vmTime_ >= animEnd_[obj]; };
        return true;
    });
    // LightShow_GetParams: the light show's parameters, of which the zones'
    // node scripts read <performance> (z_artdeco's dragon and knights:
    // begin / if LightShow_GetParams / switch <performance> ... repeat) [C
    // scripts; I: performance from the rock meter's bands, as the light
    // show's]. Without it the call returned true with no <performance>, no
    // case matched and the loop never waited: the VM's whole instruction
    // budget each step, 3 x ~2 ms of every frame in z_artdeco (GD06-121).
    vm_->addNative("LightShow_GetParams", [this, setLocal](qs::Vm&, qs::ScriptRun& run, qb::Struct&) {
        const venue::Performance pf = perf_ ? perf_->at(vmTime_) : venue::Performance::Medium;
        setLocal(run, K("performance"),
                 qs::Vm::makeKey(K(pf == venue::Performance::Poor ? "poor" : pf == venue::Performance::Good ? "good" : "medium")));
        return true;
    });
    vm_->addNative("obj_getid", [setLocal](qs::Vm&, qs::ScriptRun& run, qb::Struct&) {
        setLocal(run, K("ObjID"), qs::Vm::makeKey(run.object));
        return true;
    });
    // hero_get_skill_level_cfunc: skill bad / normal / good by the rock
    // meter's bands [C: the crowd's script use; I: the bands, as the crowd's].
    vm_->addNative("hero_get_skill_level_cfunc", [this, setLocal](qs::Vm&, qs::ScriptRun& run, qb::Struct&) {
        const venue::Performance pf = perf_ ? perf_->at(vmTime_) : venue::Performance::Medium;
        setLocal(run, K("skill"), qs::Vm::makeKey(K(pf == venue::Performance::Poor ? "bad" : pf == venue::Performance::Good ? "good" : "normal")));
        return true;
    });
    // get_anim_speed_for_tempo_cfunc: slow / med / fast by the beat at the
    // time against slow_tempo / med_tempo / fast_tempo [I: as render/crowd.cpp].
    vm_->addNative("get_anim_speed_for_tempo_cfunc", [this, setLocal](qs::Vm& vm, qs::ScriptRun& run, qb::Struct&) {
        double beat = 500;
        if (fretbars_.size() >= 2) {
            size_t i = size_t(std::upper_bound(fretbars_.begin(), fretbars_.end(), int32_t(vmTime_)) - fretbars_.begin());
            i = std::clamp<size_t>(i, 1, fretbars_.size() - 1);
            beat = std::max(1, fretbars_[i] - fretbars_[i - 1]);
        }
        const double bpm = 60000.0 / beat;
        const float slow = qs::Vm::number(vm.global(K("slow_tempo")), 75), med = qs::Vm::number(vm.global(K("med_tempo")), 115),
                    fast = qs::Vm::number(vm.global(K("fast_tempo")), 145);
        setLocal(run, K("anim_speed"),
                 qs::Vm::makeKey(K(bpm < (slow + med) * 0.5 ? "slow" : bpm < (med + fast) * 0.5 ? "med" : "fast")));
        return true;
    });
    // CallScriptOnNode prefix=<name prefix> callBack_Script=<script> params={...}:
    // the script once for every node whose name starts so, with nodeName [C
    // script use, z_dive_performance_changed; I: the C side's order].
    vm_->addNative("CallScriptOnNode", [this](qs::Vm& vm, qs::ScriptRun&, qb::Struct& p) {
        const uint32_t cb = keyOf(qs::Vm::param(p, K("callBack_Script")));
        const qb::Value* pre = qs::Vm::param(p, K("prefix"));
        std::string prefix = pre ? (pre->type == qb::Type::String ? pre->str : qbkey::names().get(keyOf(pre))) : std::string();
        if (!cb || prefix.empty()) return true;
        std::transform(prefix.begin(), prefix.end(), prefix.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        qb::Struct base;
        if (const qb::Struct* ps = structOf(qs::Vm::param(p, K("params")))) base = *ps;
        for (const venue::Node& n : v_->nodes) {
            std::string name = qbkey::names().get(n.name);
            std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            if (name.compare(0, prefix.size(), prefix) != 0) continue;
            qb::Struct args = base;
            qs::Vm::set(args, K("nodeName"), qs::Vm::makeKey(n.name));
            vm.run(cb, args);
        }
        return true;
    });
    // Object members on a node (`<node> : obj_rotz Speed = 300`, or in a
    // node's trigger script): obj_rotx / roty / rotz {Speed (degrees a
    // second), angle (a turn by, else for ever)}, obj_rotate {absolute (x, y,
    // z) time}, obj_stoprotating, obj_movetopos (pos) {time | Speed},
    // obj_setposition position, Obj_WaitRotate / Obj_WaitMove [C: the
    // scripts' use; I: the units, the Euler order, the pivot = the node].
    vm_->objectCall = [this](qs::Vm&, qs::ScriptRun& run, uint32_t obj, uint32_t method, qb::Struct& p, bool& handled) -> bool {
        const venue::Node* node = v_->node(obj);
        // A band member (not a node): the venue's band (setBandHooks).
        if (!node && memberCall_ && memberExists_ && memberExists_(obj)) {
            handled = true;
            memberCall_(obj, method, p, vmTime_);
            return true;
        }
        handled = node != nullptr;
        if (!node) return false;
        const double t = vmTime_;
        Motion& m = motion_[obj];
        if (!m.moved) m.from = m.to = node->pos;
        auto rot = [&](int axis) {
            Axis& a = m.rot[axis];
            const float cur = a.at(t);
            const float speed = qs::Vm::number(qs::Vm::param(p, K("Speed")), 0);
            const qb::Value* ang = qs::Vm::param(p, K("angle"));
            a = Axis{};
            a.a0 = cur, a.t0 = t;
            if (ang) {
                const float by = qs::Vm::number(ang, 0);
                a.target = true, a.to = cur + by;
                a.rate = by == 0 ? 0 : (by > 0 ? std::fabs(speed) : -std::fabs(speed));
            } else {
                a.rate = speed;
            }
        };
        if (method == K("obj_rotx")) rot(0);
        else if (method == K("obj_roty")) rot(1);
        else if (method == K("obj_rotz")) rot(2);
        else if (method == K("obj_rotate")) {
            const venue::Vec3 abs = vec(qs::Vm::param(p, K("absolute")), {});
            const float time = qs::Vm::number(qs::Vm::param(p, K("time")), 0);
            for (int k = 0; k < 3; ++k) {
                Axis& a = m.rot[k];
                const float cur = a.at(t);
                a = Axis{};
                a.t0 = t;
                if (time <= 0) {
                    a.a0 = abs[size_t(k)];
                } else {
                    a.a0 = cur, a.target = true, a.to = abs[size_t(k)];
                    a.rate = (abs[size_t(k)] - cur) / time;
                }
            }
        } else if (method == K("obj_stoprotating")) {
            for (Axis& a : m.rot) a = Axis{a.at(t), t};
        } else if (method == K("obj_movetorelpos")) {
            // A move by an offset in the node's frame [I: as obj_movetopos, Speed m/s].
            const qb::Value* pv = qs::Vm::positional(p);
            if (!pv || (pv->type != qb::Type::Vector && pv->type != qb::Type::Pair)) return true;
            const venue::Vec3 off = venue::rotate(node->rot, vec(pv, {}));
            const venue::Vec3 cur = m.pos(t);
            m.moved = true;
            m.from = cur, m.to = {cur[0] + off[0], cur[1] + off[1], cur[2] + off[2]}, m.m0 = t;
            const float speed = qs::Vm::number(qs::Vm::param(p, K("Speed")), 0), time = qs::Vm::number(qs::Vm::param(p, K("time")), 0);
            const float dist = std::sqrt(off[0] * off[0] + off[1] * off[1] + off[2] * off[2]);
            m.mDur = time > 0 ? time * 1000.0 : speed > 0 ? dist / speed * 1000.0 : 0.0;
        } else if (method == K("obj_movetopos") || method == K("obj_setposition")) {
            const qb::Value* pv = qs::Vm::param(p, K("position"));
            if (!pv) pv = qs::Vm::positional(p);
            if (!pv || (pv->type != qb::Type::Vector && pv->type != qb::Type::Pair)) return true;
            const venue::Vec3 dst = vec(pv, node->pos);
            const venue::Vec3 cur = m.pos(t);
            m.moved = true;
            m.from = cur, m.to = dst, m.m0 = t, m.mDur = 0;
            if (method == K("obj_movetopos")) {
                const float time = qs::Vm::number(qs::Vm::param(p, K("time")), 0);
                const float speed = qs::Vm::number(qs::Vm::param(p, K("Speed")), 0);
                const float dx = dst[0] - cur[0], dy = dst[1] - cur[1], dz = dst[2] - cur[2];
                const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
                m.mDur = time > 0 ? time * 1000.0 : speed > 0 ? dist / speed * 1000.0 : 0.0;
            }
        } else if (method == K("hide") || method == K("Unhide")) {
            visibility_[obj] = method == K("hide") ? 0 : 1;
        } else if (method == K("lightvolume_getparams")) {
            // A light housing's volume now (Z_Party_LightSparks: sparks only
            // while a chimney flare's volumedensity is over 0.2) [C script; I:
            // the names returned besides volumedensity].
            venue::HousingState h;
            if (show_ && show_->housing(obj, t, h) && !run.frames.empty() && run.frames.back().locals) {
                qb::Struct& l = *run.frames.back().locals;
                qs::Vm::set(l, K("volumedensity"), qs::Vm::makeFloat(h.density));
                qs::Vm::set(l, K("startradius"), qs::Vm::makeFloat(h.startRadius));
                qs::Vm::set(l, K("endradius"), qs::Vm::makeFloat(h.endRadius));
                qs::Vm::set(l, K("innerradius"), qs::Vm::makeFloat(h.innerRadius));
                qs::Vm::set(l, K("range"), qs::Vm::makeFloat(h.range));
            }
        } else if (method == K("obj_locktoobject")) {
            // The object follows `objectname`, `offset` in its frame (the
            // dancer 11.4 below the cage) [C script Z_Prison_Caged_Ped; I: the frame].
            Lock lk;
            lk.target = keyOf(qs::Vm::param(p, K("objectname")));
            for (const qb::Item& it : p.items)
                if (it.name == 0 && it.value.type == qb::Type::Vector) lk.offset = {it.value.f[0], it.value.f[1], it.value.f[2]};
            if (lk.target) locks_[obj] = lk;
        } else if (method == K("emitrate")) {
            setEmitRate(obj, qs::Vm::number(qs::Vm::param(p, K("rate")), 0), t);
        } else if (method == K("AddPulseEvent")) {
            static const char* const kEv[5] = {"hitnote_green", "hitnote_red", "hitnote_yellow", "hitnote_blue", "hitnote_orange"};
            m.pulseFrets = 0;
            if (const qb::Value* ev = qs::Vm::param(p, K("events")); ev && ev->type == qb::Type::Array && ev->arr)
                for (const qb::Value& e : ev->arr->values)
                    for (int k = 0; k < 5; ++k)
                        if (keyOf(&e) == K(kEv[k])) m.pulseFrets |= uint8_t(1 << k);
            m.pulseAmount = qs::Vm::number(qs::Vm::param(p, K("amount")), 1.12f);
            m.pulseTime = qs::Vm::number(qs::Vm::param(p, K("time")), 0.1f);
        } else if (method == K("obj_enablescaling")) {
        } else if (method == K("obj_getscaling")) {
            if (!run.frames.empty() && run.frames.back().locals)
                qs::Vm::set(*run.frames.back().locals, K("scaling"), qs::Vm::makeFloat(m.scale(t)));
        } else if (method == K("obj_applyscaling")) {
            m.s0 = m.sTo = qs::Vm::number(qs::Vm::param(p, K("scale")), 1), m.sDur = 0;
            ++scalePulses;
        } else if (method == K("obj_morphscaling")) {
            m.s0 = m.scale(t), m.sT0 = t;
            m.sTo = qs::Vm::number(qs::Vm::param(p, K("target_scale")), 1);
            m.sDur = qs::Vm::number(qs::Vm::param(p, K("blend_duration")), 0) * 1000.0;
        } else if (method == K("obj_spawnscriptnow") || method == K("obj_spawnscriptlater") || method == K("Obj_SwitchScript")) {
            // `{ $script params = {...} }`: the arguments inside one struct.
            const qb::Struct* in = &p;
            if (const qb::Struct* inner = structOf(qs::Vm::positional(p))) in = inner;
            uint32_t scr = 0;
            for (const qb::Item& it : in->items)
                if (!it.name && (it.value.type == qb::Type::Key || it.value.type == qb::Type::KeyPtr) && !scr) scr = it.value.key;
            if (SDL_getenv("GD06_OBJLOG")) {
                std::string items;
                for (const qb::Item& it : p.items) items += qbkey::names().get(it.name) + ":" + std::to_string(int(it.value.type)) + " ";
                SDL_Log("objcall %s on %s: script %s; items %s", qbkey::names().get(method).c_str(), qbkey::names().get(obj).c_str(),
                        qbkey::names().get(scr).c_str(), items.c_str());
            }
            if (!scr) return true;
            qb::Struct args;
            if (const qb::Struct* ps = structOf(qs::Vm::param(*in, K("params")))) args = *ps;
            if (method == K("Obj_SwitchScript"))
                for (auto& r : vm_->runs())
                    if (r && r->object == obj && r.get() != &run) vm_->kill(r->id);
            vm_->spawnOn(scr, args, obj);
        } else if (method == K("obj_killspawnedscript")) {
            const uint32_t nm = keyOf(qs::Vm::param(p, K("name")));
            for (auto& r : vm_->runs())
                if (r && r->object == obj && r->name == nm) vm_->kill(r->id);
        } else if (method == K("obj_stopmoving")) {
            m.to = m.pos(t), m.from = m.to, m.mDur = 0;
        } else if (method == K("Obj_WaitRotate")) {
            run.waitFor = [this, obj] {
                const Motion& mm = motion_[obj];
                for (const Axis& a : mm.rot)
                    if (!a.done(vmTime_)) return false;
                return true;
            };
        } else if (method == K("Obj_WaitMove")) {
            run.waitFor = [this, obj] {
                const Motion& mm = motion_[obj];
                return mm.mDur <= 0 || vmTime_ >= mm.m0 + mm.mDur;
            };
        } else {
            handled = false;
            return false;
        }
        return true;
    };
}

bool Particles::nodeMotion(uint32_t node, double ms, gfx::Mat4& delta) const {
    auto it = motion_.find(node);
    if (it == motion_.end() || !v_) return false;
    const venue::Node* n = v_->node(node);
    if (!n) return false;
    const Motion& m = it->second;
    constexpr float kDeg = 3.14159265f / 180.0f;
    const venue::Vec3 extra{m.rot[0].at(ms) * kDeg, m.rot[1].at(ms) * kDeg, m.rot[2].at(ms) * kDeg};
    const venue::Vec3 p = m.pos(ms);
    // world' = T(p) R(node) R(extra) R(node)^-1 T(-node.pos) world [I].
    auto rotM = [](const venue::Quat& q) {
        gfx::Mat4 r;
        const venue::Vec3 ax = venue::rotate(q, {1, 0, 0}), ay = venue::rotate(q, {0, 1, 0}), az = venue::rotate(q, {0, 0, 1});
        for (int k = 0; k < 3; ++k) r.at(k, 0) = ax[size_t(k)], r.at(k, 1) = ay[size_t(k)], r.at(k, 2) = az[size_t(k)];
        return r;
    };
    const gfx::Mat4 rn = rotM(n->rot);
    gfx::Mat4 rnInv = rn.inverseAffine();
    const float sc = m.scale(ms) * pulse(m, ms);
    gfx::Mat4 sm;
    sm.at(0, 0) = sm.at(1, 1) = sm.at(2, 2) = sc;
    delta = gfx::Mat4::translation(p[0], p[1], p[2]) * rn * rotM(venue::quatFromAngles(extra)) * sm * rnInv *
            gfx::Mat4::translation(-n->pos[0], -n->pos[1], -n->pos[2]);
    return true;
}

bool Particles::attach(gfx::RenderDevice& dev, const Disc& disc, std::string& error) {
    dev_ = &dev;
    program_ = dev.createProgram(programDesc(), error);
    if (!program_) return false;
    const uint8_t px[4] = {255, 255, 255, 255};
    gfx::TexLevel l{px, 4};
    white_ = dev.createTexture({1, 1, 1, gfx::TexFormat::RGBA8, gfx::TexKind::Tex2D}, &l, error);
    // The quick materials' textures: .img entries of ZONES/global.pak by name [C data: JOW_Spark01].
    try {
        const auto pakPtr = Pak::shared(disc, "DATA/COMPRESSED/ZONES/global.pak.xen");
        const Pak& pak = *pakPtr;
        for (const PakEntry& e : pak.entries()) {
            if (e.type != K(".img")) continue;
            auto [p, size] = pak.data(e);
            gh3tex::Texture t = gh3tex::decodeImg(p, size);
            if (!t.supported || t.levels.empty() || t.kind != gfx::TexKind::Tex2D) continue;
            std::string err;
            auto levels = t.texLevels();
            if (const gfx::TextureId id = dev.createTexture(t.desc(), levels.data(), err)) textures_[e.name ? e.name : e.fullName] = id;
        }
    } catch (const std::exception& ex) {
        SDL_Log("particles: global.pak: %s", ex.what());
    }
    return true;
}

void Particles::shutdown() {
    if (flashes) SDL_Log("particles: %d screen flashes", flashes);
    if (drumKicks) SDL_Log("particles: %d drum kicks launched (%d left), %d scale pulses applied", drumKicks, leftKicks, scalePulses);
    if (dev_) {
        if (program_) dev_->destroyProgram(program_);
        if (vb_) dev_->destroyBuffer(vb_);
        if (white_) dev_->destroyTexture(white_);
        for (auto& [k, t] : textures_) dev_->destroyTexture(t);
    }
    program_ = {}, vb_ = {}, white_ = {};
    vbSize_ = 0;
    textures_.clear();
    dev_ = nullptr;
}

bool Particles::lockedPos(uint32_t node, double ms, venue::Vec3& pos) const {
    auto it = locks_.find(node);
    if (it == locks_.end() || !v_) return false;
    // The node keeps where the level placed it relative to the target and
    // moves as the target moves (its motion's transform) [I: the offset's
    // frame; read as the target's pivot offset, the dancer landed on the
    // floor 11.75 below her cage, so the placed position is kept].
    const venue::Node* self = v_->node(node);
    if (!self || !v_->node(it->second.target)) return false;
    venue::Vec3 w = self->pos;
    if (gfx::Mat4 d; nodeMotion(it->second.target, ms, d)) {
        venue::Vec3 o{};
        for (int r = 0; r < 3; ++r) o[size_t(r)] = d.at(r, 0) * w[0] + d.at(r, 1) * w[1] + d.at(r, 2) * w[2] + d.at(r, 3);
        w = o;
    }
    pos = w;
    return true;
}

bool Particles::flash(double ms, float& brightness, float& contrast) const {
    if (!flash_.on) return false;
    const double k = flash_.dur > 0 ? std::clamp((ms - flash_.t0) / flash_.dur, 0.0, 1.0) : 1.0;
    brightness = flash_.b0 + (flash_.b1 - flash_.b0) * float(k);
    contrast = flash_.c0 + (flash_.c1 - flash_.c0) * float(k);
    return true;
}

void Particles::setEmitRate(uint32_t node, float rate, double t) {
    auto it = nodeEmitters_.find(node);
    if (it == nodeEmitters_.end()) return;
    NodeEmitter& e = it->second;
    if (e.system && rate > 0 && rate == e.rate) return;  // already emitting so
    e.rate = rate;
    // The running emission stops now; its particles live out [I].
    for (System& s : systems_)
        if (e.system && s.seed == e.system) s.p.lifetime = float(std::max(0.0, (t - s.start) / 1000.0 - double(s.p.delay)));
    e.system = 0;
    e.expires = false;
    if (rate <= 0) return;
    create(e.pos, &e.params, t, rate);
    if (!systems_.empty()) e.system = systems_.back().seed;
}

void Particles::create(const venue::Vec3& pos, const qb::Value* params, double t, float rate) {
    const qb::Value* pv = params;
    if (pv && (pv->type == qb::Type::Key || pv->type == qb::Type::KeyPtr)) pv = g_->find(pv->key);
    const qb::Struct* src = structOf(pv);
    if (!src) return;
    // The parameters with their included structs ({$GP_Dive_CobraSparks01
    // color = ...}: an unnamed reference to a global struct, then overrides).
    qb::Struct merged;
    std::function<void(const qb::Struct&, int)> merge = [&](const qb::Struct& st, int depth) {
        for (const qb::Item& it : st.items) {
            if (it.name == 0 && depth < 4) {
                const qb::Value* inc = nullptr;
                if (it.value.type == qb::Type::Key || it.value.type == qb::Type::KeyPtr) inc = g_->find(it.value.key);
                else if (it.value.type == qb::Type::Struct) inc = &it.value;
                if (const qb::Struct* is = structOf(inc)) {
                    merge(*is, depth + 1);
                    continue;
                }
            }
            merged.items.push_back(it);
        }
    };
    merge(*src, 0);
    const qb::Struct* st = &merged;
    auto f = [&](const char* name) -> const qb::Value* {
        const qb::Value* r = nullptr;
        for (const qb::Item& it : merged.items)
            if (it.name == K(name)) r = &it.value;
        return r;
    };
    Params p;
    p.box = vec(f("emitrangedims"), {});
    p.target = vec(f("emit_target"), {0, 1, 0});
    p.force = vec(f("force"), {});
    // anglespread a: elevation within a / 2 of the target, any sweep [C
    // 821CCCD8: elev (-a/360, a/360), sweep (0, 2) in half turns];
    // elevspread (e0, e1) degrees: the same range as e1 - e0 [I: the cone].
    p.spread = num(f("anglespread"), 0);
    if (const qb::Value* el = f("elevspread"); el && !f("anglespread")) {
        const venue::Vec3 e = vec(el, {180, 180, 0});
        p.spread = e[1] - e[0];
    }
    const venue::Vec3 life = vec(f("liferange"), {1, 1, 0});
    p.lifeMin = life[0], p.lifeMax = std::max(life[0], life[1]);
    p.rate = num(f("emit_rate"), 0);
    p.lifetime = num(f("lifetime"), 0);
    p.burst = int(num(f("emitnum"), 0));
    p.delay = num(f("emitdelaystart"), 0);
    // sizerange: [(sw, sh), (ew, eh)] (vectors) or [s, e] (floats: square) [C 821CCCD8].
    if (const qb::Value* sr = f("sizerange"); sr && sr->type == qb::Type::Array && sr->arr && sr->arr->values.size() >= 2) {
        const qb::Value& a = sr->arr->values[0];
        const qb::Value& b = sr->arr->values[1];
        if (a.type == qb::Type::Float || a.type == qb::Type::Int) {
            p.w0 = p.h0 = a.number(), p.w1 = p.h1 = b.number();
        } else {
            const venue::Vec3 va = vec(&a, {0.1f, 0.1f, 0}), vb = vec(&b, {0.1f, 0.1f, 0});
            p.w0 = va[0], p.h0 = va[1], p.w1 = vb[0], p.h1 = vb[1];
        }
    }
    const venue::Vec3 speed = vec(f("speedrange"), {1, 1, 0});
    p.speedMin = speed[0], p.speedMax = std::max(speed[0], speed[1]);
    p.alignWithPath = false;
    for (const qb::Item& it : st->items)
        if (it.name == 0 && it.value.type == qb::Type::Key && it.value.key == K("alignwithpath")) p.alignWithPath = true;
    p.pathTime = num(f("pathfollowtime"), 0);
    // Type: flat 82427360, textureribbontrail 82427E08 (drawn), flatribbontrail
    // 82427A00 (none on the disc's swirls; drawn flat here) [C 824283D0].
    p.ribbon = keyOf(f("Type")) == K("textureribbontrail");
    if (keyOf(f("Type")) == K("v")) {
        p.vee = true;
        p.radiate = f("elevspread") != nullptr && f("sweepspread") != nullptr;
        const venue::Vec3 dr = vec(f("depthrange"), {0.1f, 0.1f, 0});
        p.d0 = dr[0], p.d1 = dr[1];
        const qb::Struct* ps = structOf(f("params"));
        if (ps && keyOf(f("updatescript")) == K("starPower_Butterflies")) {
            // The script's own defaults, then the system's params.
            auto pn = [&](const char* n, float d) { return num(g_->field(*ps, K(n)), d); };
            Params::SizeCycle& c = p.cycle;
            c.on = true;
            c.sMinW = pn("sMinW", 1.0f), c.sMaxW = pn("sMaxW", 0.4f), c.eMinW = pn("eMinW", 0.0f), c.eMaxW = pn("eMaxW", 0.0f);
            c.sMinH = pn("sMinH", 0.05f), c.sMaxH = pn("sMaxH", 0.1f), c.eMinH = pn("eMinH", 0.2f), c.eMaxH = pn("eMaxH", 0.02f);
            c.cycleTime = pn("cycleTime", 0.5f), c.updateTime = std::max(1.0f / 60.0f, pn("updateTime", 0.05f));
        }
    }
    p.history = std::max(0, int(num(f("history"), 0)));
    {
        const venue::Vec3 rv = vec(f("rotvel"), {});
        p.rotMin = rv[0], p.rotMax = rv[1];
        p.rotScale = num(f("rotveltimescale"), 0);
    }
    if (const qb::Value* bc = f("bouncecoeff"); bc && bc->number() > 0) {
        p.bounceHeight = num(f("bounceheight"), 0);
        p.bounceCoeff = float(bc->number());
        p.bounce = p.bounceHeight > -99.0f;
    }
    for (const qb::Item& it : st->items)
        if (it.name == 0 && it.value.type == qb::Type::Key && it.value.key == K("burn")) p.burn = std::max(0.0f, num(f("burnvalue"), 0.0f));
    {
        const uint32_t tl = keyOf(f("texturelayout"));
        p.layout = tl == K("layout2x2") ? 1 : tl == K("layout1x2") ? 2 : tl == K("layout2x1") ? 3 : 0;
        p.animFps = num(f("quadanimationfps"), 0);
    }
    if (const qb::Value* c = f("color"); c && c->type == qb::Type::Int) p.color = uint32_t(c->i);
    // particlecolor: pairs of RGBA words, a key each; vertexweight: the
    // keys' times after the first (key count = pairs = weights + 1) [C 821CCCD8, 822E37C8].
    if (const qb::Value* pc = f("particlecolor"); pc && pc->type == qb::Type::Array && pc->arr) {
        const auto& cv = pc->arr->values;
        std::vector<float> wt;
        if (const qb::Value* vw = f("vertexweight"); vw && vw->type == qb::Type::Array && vw->arr)
            for (const qb::Value& w : vw->arr->values) wt.push_back(w.number());
        const size_t n = cv.size() / 2;
        for (size_t k = 0; k < n; ++k) {
            Params::Key key;
            // [I: a key past the weights (none on the disc): evenly spread]
            key.t = k == 0 ? 0.0f : k - 1 < wt.size() ? wt[k - 1] : float(k) / float(std::max<size_t>(1, n - 1));
            for (int j = 0; j < 4; ++j) {
                key.a[j] = float((uint32_t(cv[2 * k].i) >> (24 - 8 * j)) & 0xFF) / 255.0f;
                key.b[j] = float((uint32_t(cv[2 * k + 1].i) >> (24 - 8 * j)) & 0xFF) / 255.0f;
            }
            p.keys.push_back(key);
        }
    }
    if (const qb::Struct* qm = structOf(f("quickmaterial"))) {
        p.texture = keyOf(g_->field(*qm, K("diffusetexture")));
        // blendmode (FUN_823a5f18): add 1, subtract / sub 2, blend 3, modulate 4, brighten 5, else 0 [C].
        const uint32_t bm = keyOf(g_->field(*qm, K("blendmode")));
        p.blend = bm == K("add") ? 1 : (bm == K("subtract") || bm == K("sub")) ? 2 : bm == K("blend") ? 3 : bm == K("modulate") ? 4
                  : bm == K("brighten") ? 5 : 0;
        p.additive = p.blend == 1;
        p.alphaCut = num(g_->field(*qm, K("alphacutoff")), 0) / 255.0f;
        // `burn` sits in the quick material on the zone objects.
        for (const qb::Item& it : qm->items)
            if (it.name == 0 && it.value.type == qb::Type::Key && it.value.key == K("burn"))
                p.burn = std::max(0.0f, num(g_->field(*qm, K("burnvalue")), 0.0f));
    }
    if (rate >= 0) p.rate = rate, p.lifetime = 1e6f, p.burst = 0, p.delay = 0;  // a node's emitter
    // lifetime 0 and no emitnum: emit_rate a second until the scripts stop or
    // destroy it (the Star Power FX and their swirls, the 4x finger flames:
    // Kill_StarPower_StageFX / kill_4x_fx end them); with an emitnum, the
    // burst alone (the poofs) [I: GH3's emitter; C data: every such GP
    // struct has its kill script].
    else if (p.lifetime <= 0 && p.burst == 0 && p.rate > 0) p.lifetime = 1e6f;
    System s;
    s.p = std::move(p);
    s.pos = pos;
    s.start = t;
    s.seed = nextSeed_ = nextSeed_ * 6364136223846793005ull + 1442695040888963407ull;
    static const bool log = std::getenv("GD06_PARTICLES_LOG") != nullptr;
    if (log)
        SDL_Log("particles: %.0f ms system at (%.2f %.2f %.2f): burst %d, rate %.0f for %.2f s, texture %s", t, pos[0], pos[1], pos[2],
                s.p.burst, double(s.p.rate), double(s.p.lifetime), qbkey::names().get(s.p.texture).c_str());
    systems_.push_back(std::move(s));
    ++created_;
}

bool Particles::createScripted(uint32_t name, uint32_t group, const qb::Value* params, const venue::Vec3& pos, uint32_t member, uint32_t bone,
                               double t) {
    if (!g_) return false;
    const size_t before = systems_.size();
    create(pos, params, t);
    if (systems_.size() == before) return false;
    System& s = systems_.back();
    s.name = name, s.group = group, s.member = member, s.bone = bone;
    ++scriptedCreated;
    return true;
}

void Particles::destroyNamed(uint32_t name) {
    if (!name) return;
    systems_.erase(std::remove_if(systems_.begin(), systems_.end(), [&](const System& s) { return s.name == name; }), systems_.end());
}

void Particles::stopEmitting(uint32_t name, double t) {
    static const bool log = std::getenv("GD06_PARTICLES_LOG") != nullptr;
    for (System& s : systems_)
        if (name && s.name == name) {
            s.p.lifetime = std::max(0.0f, std::min(s.p.lifetime, float((t - s.start) / 1000.0 - s.p.delay)));
            if (log) SDL_Log("particles: %.0f ms system %08x stops emitting", t, name);
        }
}

uint32_t Particles::spawnCameraScript(uint32_t script) {
    static const bool camLog = std::getenv("GD06_CAMLOG") != nullptr;
    if (!vm_ || !vm_->code(script)) {
        if (camLog) {
            const qb::Value* gv = vm_ ? vm_->global(script) : nullptr;
            SDL_Log("camera: no script %s in the zone VM (global: %s, type %d)", qbkey::name(script).c_str(), gv ? "yes" : "no", gv ? int(gv->type) : -1);
        }
        return 0;
    }
    const uint32_t run = vm_->spawn(script, qb::Struct{});
    if (camLog) SDL_Log("camera: script %s started (run %u)", qbkey::name(script).c_str(), run);
    return run;
}

void Particles::killRun(uint32_t run) {
    if (vm_ && run) vm_->kill(run);
}

bool Particles::hasNamed(uint32_t name) const {
    for (const System& s : systems_)
        if (name && s.name == name) return true;
    return false;
}

void Particles::destroyGroup(uint32_t group) {
    if (!group) return;
    systems_.erase(std::remove_if(systems_.begin(), systems_.end(), [&](const System& s) { return s.group == group; }), systems_.end());
}

void Particles::schedule(uint32_t script, const qb::Struct& params, double at) {
    Scheduled e{at, script, params};
    auto it = std::upper_bound(scheduled_.begin(), scheduled_.end(), at, [](double a, const Scheduled& s) { return a < s.at; });
    scheduled_.insert(it, std::move(e));
}

void Particles::step(double t) {
    // The transition table's entries due by this step.
    size_t due = 0;
    while (due < scheduled_.size() && scheduled_[due].at <= t) ++due;
    if (due) {
        std::vector<Scheduled> now(std::make_move_iterator(scheduled_.begin()), std::make_move_iterator(scheduled_.begin() + std::ptrdiff_t(due)));
        scheduled_.erase(scheduled_.begin(), scheduled_.begin() + std::ptrdiff_t(due));
        static const bool log = std::getenv("GD06_TRANSITION_LOG") != nullptr;
        for (const Scheduled& e : now) {
            if (log) SDL_Log("transition: %.0f ms %s", t, qbkey::names().get(e.script).c_str());
            vm_->spawn(e.script, e.params);
        }
    }
    // A Create'd node's lifetime over: killed (IsCreated false again).
    for (auto& [node, e] : nodeEmitters_)
        if (e.expires && t >= e.expire) {
            e.expires = false, e.system = 0, e.rate = 0;
            visibility_[node] = 0;
            static const bool plog = std::getenv("GD06_PARTICLES_LOG") != nullptr;
            if (plog) SDL_Log("particles: %.0f ms %s's lifetime is over", t, qbkey::names().get(node).c_str());
        }
    // The performance changes (LightShow_SetParams performance=...: the
    // mapping's transitions.performance scripts) and pyro notes at their times.
    while (perf_ && perfAt_ < perf_->changes.size() && perf_->changes[perfAt_].first <= t) {
        const venue::Performance p = perf_->changes[perfAt_++].second;
        if (p == lastPerf_) continue;
        lastPerf_ = p;
        qb::Struct params;
        qs::Vm::set(params, K("performance"),
                    qs::Vm::makeKey(K(p == venue::Performance::Poor ? "poor" : p == venue::Performance::Good ? "good" : "medium")));
        for (uint32_t s : perfScripts_) vm_->run(s, params);
    }
    while (kickAt_ < kicks_.size() && kicks_[kickAt_].first <= t) {
        const uint32_t type = kicks_[kickAt_++].second;
        vm_->launchEvent(type);
        ++drumKicks, leftKicks += type == K("drumkick_left");
    }
    while (pyroAt_ < pyroTimes_.size() && pyroTimes_[pyroAt_] <= t) {
        ++pyroAt_;
        if (!pyroScript_) continue;
        qb::Struct params;
        qs::Vm::set(params, K("performance"),
                    qs::Vm::makeKey(K(lastPerf_ == venue::Performance::Poor ? "poor" : lastPerf_ == venue::Performance::Good ? "good" : "medium")));
        vm_->run(pyroScript_, params);
    }
    vm_->update(kStepMs);
}

void Particles::setGemOffset(double ms) {
    const double delta = ms - gemOffsetMs_;
    gemOffsetMs_ = ms;
    for (size_t i = kickAt_; i < kicks_.size(); ++i) kicks_[i].first -= delta;
}

void Particles::advance(double ms) {
    if (!vm_) return;
    while (vmTime_ + kStepMs <= ms) {
        vmTime_ += kStepMs;
        step(vmTime_);
    }
    systems_.erase(std::remove_if(systems_.begin(), systems_.end(), [&](const System& s) { return s.end() < ms; }), systems_.end());
}

namespace {
// starPower_Butterflies (the Type v particles' updatescript), its float
// arithmetic step by step: the size it last set `t` seconds after it started
// (one setparticlesize, then a wait of updateTime, repeated) [C data: the script].
void butterflySize(const Particles::Params::SizeCycle& c, double t, float r, float& sw, float& ew, float& sh, float& eh) {
    const float numSteps = float(int(c.cycleTime / c.updateTime));
    const float sWStep = 2.0f * (c.sMaxW - c.sMinW) / numSteps, eWStep = 2.0f * (c.eMaxW - c.eMinW) / numSteps;
    const float sHStep = 2.0f * (c.sMaxH - c.sMinH) / numSteps, eHStep = 2.0f * (c.eMaxH - c.eMinH) / numSteps;
    const float f = 0.1f * (r * 10.0f) * numSteps;  // 0.1 x random_range (0, 10) x numSteps
    float sCurW = c.sMinW + f * sHStep, eCurW = c.eMinW + f * sHStep, sCurH = c.sMinH + f * sHStep, eCurH = c.eMinH + f * sHStep;
    float factor = 1.0f;
    // `Wait updateTime Seconds` on 60 Hz game frames, the start frame's delta
    // counted at once (natives_core.cpp Wait): 0.05 s resumes 2 frames later,
    // so a step every 2 frames, the top held 4 frames, a 0.4 s cycle [M: lab,
    // steps of 2-3 frames, the top held about 4, a 0.4-0.5 s period].
    const float dt = 1.0f / 60.0f;
    int frames = 0;
    for (float sum = dt; sum < c.updateTime && frames < 600; sum += dt) ++frames;
    const double step = double(std::max(1, frames)) / 60.0;
    const long n = std::min<long>(long(std::max(0.0, t) / step) + 1, 100000);
    for (long k = 0; k < n; ++k) {
        if (sCurH < c.sMinH || eCurH < c.eMinH) {
            sCurW = c.sMinW, eCurW = c.eMinW, sCurH = c.sMinH, eCurH = c.eMinH, factor = -factor;
        } else if (sCurH > c.sMaxH || eCurH > c.eMaxH) {
            sCurW = c.sMaxW, eCurW = c.eMaxW, sCurH = c.sMaxH, eCurH = c.eMaxH, factor = -factor;
        }
        sw = sCurW, ew = eCurW, sh = sCurH, eh = eCurH;
        sCurW += factor * sWStep, eCurW += factor * eWStep, sCurH += factor * sHStep, eCurH += factor * eHStep;
    }
}
}  // namespace

void Particles::draw(const venue::CamPose& cam, double ms) {
    lastQuads = 0;
    if (!dev_ || !program_ || systems_.empty()) return;
    gfx::RenderDevice& d = *dev_;
    const venue::Vec3 fwd = venue::rotate(cam.rot, {0, 0, 1});
    const venue::Vec3 up = venue::rotate(cam.rot, {0, 1, 0});
    const venue::Vec3 right = venue::rotate(cam.rot, {-1, 0, 0});
    gfx::Mat4 view;
    const venue::Vec3 rows[3] = {right, up, {-fwd[0], -fwd[1], -fwd[2]}};
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) view.at(r, c) = rows[r][size_t(c)];
        view.at(r, 3) = -(rows[r][0] * cam.pos[0] + rows[r][1] * cam.pos[1] + rows[r][2] * cam.pos[2]);
    }
    const float aspect = gfx::kLogicalW / gfx::kLogicalH;
    const float hfov = cam.fov * 3.14159265f / 180.0f;
    const float yfov = 2.0f * std::atan(std::tan(hfov * 0.5f) / aspect);
    gfx::Mat4 proj = gfx::Mat4::perspective(yfov, aspect, 0.05f, 4000.0f, d.info().clipDepthZeroToOne);
    proj.at(0, 2) -= VenueView::jitterX + VenueView::lensShiftX, proj.at(1, 2) -= VenueView::jitterY;  // Enhanced TAA, the lens shift
    const gfx::Mat4 vp = proj * view;

    struct Batch {
        uint32_t texture = 0;
        bool additive = true;
        int blend = 1;
        float burn = 0;
        float alphaCut = 0;
        size_t first = 0, count = 0;
    };
    std::vector<Batch> batches;
    std::vector<PVtx> verts;
    // GH3's flat flexparticle quads (Type flat: 82427360, chosen by 824283D0;
    // textureribbontrail 82427E08 and flatribbontrail 82427A00 are only the
    // star power swirls' types) [C]. The camera's axes: the columns of the
    // view matrix at system +0x2d0 [I: screen right, up, forward].
    constexpr float kTwoPi = 6.2831853f;
    for (const System& s : systems_) {
        const Params& p = s.p;
        const double age = (ms - s.start) / 1000.0 - p.delay;
        if (age < 0) continue;
        // The updatescript's current size, the same for every particle.
        float cyW0 = p.w0, cyW1 = p.w1, cyH0 = p.h0, cyH1 = p.h1;
        if (p.cycle.on) butterflySize(p.cycle, (ms - s.start) / 1000.0, rnd(s.seed, 0, 14), cyW0, cyW1, cyH0, cyH1);
        Batch b{p.texture, p.additive, p.blend, p.burn, p.alphaCut, verts.size(), 0};
        venue::Vec3 base = s.pos;
        if (s.member && !(bonePos && bonePos(s.member, s.bone, base))) continue;
        if (s.node && v_)
            if (gfx::Mat4 d; nodeMotion(s.node, ms, d)) {
                const venue::Vec3 w = base;
                for (int r = 0; r < 3; ++r) base[size_t(r)] = d.at(r, 0) * w[0] + d.at(r, 1) * w[1] + d.at(r, 2) * w[2] + d.at(r, 3);
            }
        // The burst at the start, then emit_rate a second for `lifetime` [I];
        // Enhanced > Particles 2x: twice as many of both.
        const int burst = int(float(p.burst) * density);
        const float rateD = p.rate * density;
        const int continuous = int(std::floor(double(rateD) * double(p.lifetime)));
        const int total = burst + continuous;
        venue::Vec3 dir = p.target;
        const float dl = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
        if (dl > 1e-6f) for (float& c : dir) c /= dl;
        else dir = {0, 1, 0};
        // Two axes across the emit direction for the spread cone.
        venue::Vec3 ax = std::fabs(dir[1]) < 0.9f ? venue::Vec3{dir[2], 0, -dir[0]} : venue::Vec3{1, 0, 0};
        float al = std::sqrt(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
        for (float& c : ax) c /= al;
        const venue::Vec3 ay{dir[1] * ax[2] - dir[2] * ax[1], dir[2] * ax[0] - dir[0] * ax[2], dir[0] * ax[1] - dir[1] * ax[0]};
        // Only the particles that can be alive now: the burst while age < lifeMax,
        // then the continuous ones born in [age - lifeMax, age] (a long-lived
        // emitter has millions of indices; walking them all took seconds a frame).
        const double rate = std::max(1.0f, rateD);
        const int burstEnd = age <= double(p.lifeMax) ? burst : 0;
        const int contLo = burst + std::max(0, int(std::floor((age - double(p.lifeMax)) * rate)));
        const int contHi = int(std::min<double>(double(total), double(burst) + std::floor(age * rate) + 1.0));
        for (int i = 0; i < total && verts.size() / 6 < kMaxParticles; ++i) {
            if (i == burstEnd && i < contLo) i = contLo;
            if (i >= contHi) break;
            const double born = i < burst ? 0.0 : double(i - burst) / std::max(1.0f, rateD);
            const float life = p.lifeMin + (p.lifeMax - p.lifeMin) * rnd(s.seed, uint64_t(i), 0);
            const double a = age - born;
            if (a < 0 || a > life) continue;
            const float tl = float(a / life);
            // Start: the emitter box (half extents) [I]; direction within the spread cone.
            venue::Vec3 p0{base[0] + p.box[0] * (rnd(s.seed, uint64_t(i), 1) - 0.5f), base[1] + p.box[1] * (rnd(s.seed, uint64_t(i), 2) - 0.5f),
                           base[2] + p.box[2] * (rnd(s.seed, uint64_t(i), 3) - 0.5f)};
            const float th = p.spread * 0.5f * 3.14159265f / 180.0f * std::sqrt(rnd(s.seed, uint64_t(i), 4));
            const float ph = 6.2831853f * rnd(s.seed, uint64_t(i), 5);
            const float st = std::sin(th), ct = std::cos(th);
            venue::Vec3 vdir;
            for (size_t k = 0; k < 3; ++k) vdir[k] = dir[k] * ct + (ax[k] * std::cos(ph) + ay[k] * std::sin(ph)) * st;
            const float speed = p.speedMin + (p.speedMax - p.speedMin) * rnd(s.seed, uint64_t(i), 6);
            const float at = float(a);
            // The particle's place and velocity at age `at` (the ribbons walk back through it).
            auto place = [&](const float at, venue::Vec3& pos, venue::Vec3& vel) {
                if (p.radiate) {
                    // Type v (the Star Power wings; the hearts / bats / butterflies
                    // share the emitter and the wind): `$radiate` with elevspread
                    // (90, 90) is a ring around the emit target (horizontal for
                    // up), the sweep uniform; the spawn offset lies on the
                    // velocity's line (signed, 0.05-0.61 m), -0.43..+0.61 m
                    // vertically. No gravity: the per-particle wind is a ~5 m/s^2
                    // horizontal force 147 degrees from the heading, turning at
                    // 2.1-3.5 rad/s, and a_y = 0.593 - 0.1375 v_y [M: lab, round 4
                    // answers Q3; I: this closed form fitted to the numbers].
                    const float sweep = 6.2831853f * rnd(s.seed, uint64_t(i), 5);
                    const float cs = std::cos(sweep), sn = std::sin(sweep);
                    const float spd = p.speedMin + (p.speedMax - p.speedMin) * rnd(s.seed, uint64_t(i), 6);
                    const float off = -0.25f + 0.86f * rnd(s.seed, uint64_t(i), 7);
                    const float up = -0.45f + 1.05f * rnd(s.seed, uint64_t(i), 8);
                    const float om = 2.1f + 1.4f * rnd(s.seed, uint64_t(i), 11);
                    const float amag = 4.9f + 0.4f * rnd(s.seed, uint64_t(i), 12);
                    const std::complex<float> I(0, 1), v0(cs * spd, sn * spd);
                    const std::complex<float> A = amag * std::polar(1.0f, sweep + 2.57f), k = A / (I * om);
                    const std::complex<float> e = std::polar(1.0f, om * at);
                    const std::complex<float> hv = v0 + k * (e - 1.0f);
                    const std::complex<float> hp = std::complex<float>(cs * off, sn * off) + v0 * at + k * ((e - 1.0f) / (I * om) - at);
                    constexpr float kC = 0.593f, kD = 0.1375f;
                    const float ek = std::exp(-kD * at);
                    pos = {base[0] + hp.real(), base[1] + up + (kC / kD) * (at - (1.0f - ek) / kD), base[2] + hp.imag()};
                    vel = {hv.real(), (kC / kD) * (1.0f - ek), hv.imag()};
                    return;
                }
                for (size_t k = 0; k < 3; ++k) {
                    vel[k] = vdir[k] * speed + p.force[k] * at;
                    pos[k] = p0[k] + vdir[k] * speed * at + 0.5f * p.force[k] * at * at;
                }
                // Bounces off y = bounceheight: each hit (solved exactly under the
                // constant force) restarts the flight from the plane with the
                // velocity's y reflected and all of it scaled by bouncecoeff [I].
                if (p.bounce && p0[1] >= p.bounceHeight && pos[1] < p.bounceHeight) {
                    venue::Vec3 sp = p0, sv{vdir[0] * speed, vdir[1] * speed, vdir[2] * speed};
                    float left = at;
                    for (int hit = 0; hit < 6; ++hit) {
                        // sp.y + sv.y t + 0.5 f t^2 = h: the first t > 0.
                        const float A = 0.5f * p.force[1], B = sv[1], C = sp[1] - p.bounceHeight;
                        float th = -1;
                        if (std::fabs(A) < 1e-6f) th = B < 0 ? -C / B : -1;
                        else if (const float disc = B * B - 4 * A * C; disc >= 0) {
                            const float r = std::sqrt(disc), t1 = (-B - r) / (2 * A), t2 = (-B + r) / (2 * A);
                            th = t1 > 1e-5f ? (t2 > 1e-5f ? std::min(t1, t2) : t1) : t2;
                        }
                        if (th <= 1e-5f || th >= left) break;
                        for (size_t k = 0; k < 3; ++k) {
                            sp[k] += sv[k] * th + 0.5f * p.force[k] * th * th;
                            sv[k] = (sv[k] + p.force[k] * th) * p.bounceCoeff;
                        }
                        sp[1] = p.bounceHeight, sv[1] = -sv[1];
                        left -= th;
                    }
                    for (size_t k = 0; k < 3; ++k) {
                        vel[k] = sv[k] + p.force[k] * left;
                        pos[k] = sp[k] + sv[k] * left + 0.5f * p.force[k] * left * left;
                    }
                    pos[1] = std::max(pos[1], p.bounceHeight);
                }
                // EngineWind: the particle swirls about each wind's axis (angle =
                // speed x tangentweight x its age / distance) and drifts with it.
                for (const auto& [wn, w] : winds_) {
                    const float dx = pos[0] - w.pos[0], dz = pos[2] - w.pos[2];
                    const float dist = std::sqrt(dx * dx + dz * dz + (pos[1] - w.pos[1]) * (pos[1] - w.pos[1]));
                    if (w.range > 0 && dist > w.range) continue;
                    const float att = 1.0f / std::max(dist, 0.5f);
                    const float ang = w.speed * w.tangentWeight * at * att;
                    const float c = std::cos(ang), sn = std::sin(ang);
                    pos[0] = w.pos[0] + dx * c - dz * sn, pos[2] = w.pos[2] + dx * sn + dz * c;
                    for (size_t k = 0; k < 3; ++k) pos[k] += w.velocity[k] * at * w.speed * att;
                }
            };
            venue::Vec3 pos, vel;
            place(at, pos, vel);
            // Half sizes: +0xf0 = sw / 2 (+0x100 = sh / 2) plus t (ew - sw) / 2 [C 822E2390, 82427360, 82801948: 0.5].
            const float hw = 0.5f * p.w0 + tl * (p.w1 - p.w0) * 0.5f;
            const float hh = 0.5f * p.h0 + tl * (p.h1 - p.h0) * 0.5f;
            // Colour (823EDEC0): keys k, k + 1 around the life, each a + s (b - a)
            // with the particle's random s (+0x34), x `color`; truncated to bytes [C].
            uint8_t c8[4];
            {
                float col[4] = {1, 1, 1, 1};
                const size_t nk = p.keys.size();
                if (nk == 1) {
                    for (int k = 0; k < 4; ++k) col[k] = p.keys[0].a[k];
                } else if (nk >= 2) {
                    // The segment k runs from key k's time to key k + 1's; its
                    // progress stops at 1 in the last one [C 823EF088; I: GH3
                    // steps it a frame at a time, dropping the overshoot].
                    size_t k = 0;
                    while (k + 2 < nk && tl >= p.keys[k + 1].t) ++k;
                    const float span = p.keys[k + 1].t - p.keys[k].t;
                    const float u = span > 0 ? std::clamp((tl - p.keys[k].t) / span, 0.0f, 1.0f) : 1.0f;
                    const float rs = rnd(s.seed, uint64_t(i), 10);
                    for (int j = 0; j < 4; ++j) {
                        const float c0 = p.keys[k].a[j] + rs * (p.keys[k].b[j] - p.keys[k].a[j]);
                        const float c1 = p.keys[k + 1].a[j] + rs * (p.keys[k + 1].b[j] - p.keys[k + 1].a[j]);
                        col[j] = c0 + u * (c1 - c0);
                    }
                }
                for (int k = 0; k < 4; ++k) {
                    const float v = float((p.color >> (24 - 8 * k)) & 0xFF) * col[k];
                    c8[k] = uint8_t(std::clamp(v, 0.0f, 255.0f));
                }
            }
            if (p.ribbon && p.history > 0) {
                // textureribbontrail (82427E08) [C]: the history ring holds the
                // particle's last moves, one a frame (8233CAD0 -> 8233B688: a
                // direction and a length; empty, length 0, before its birth).
                // From the particle back, segment k runs from point k to point
                // k + 1 = point k - direction k x length k; the far end's edges
                // are +-(direction k x forward) x half width (not normalised),
                // the near end's the previous far end's (segment 0: its own).
                // u: the cell's u1 on the + edge, u0 on the - edge; v from the
                // cell's v0, + 1 / history a segment (layout1x2 / 2x2: 0.5 /
                // history); one colour [C 82427E08, tables 8291E360..8291E3FC].
                // [I: a frame is 1/60 s; the moves are the analytic path's,
                // relative to the emitter now.]
                constexpr float kFrame = 1.0f / 60.0f;
                float cu0 = 0, cv0 = 0, cu1 = 1, vstep = 1.0f / float(p.history);
                if (p.layout) {
                    const int mask = p.layout == 1 ? 3 : 1;
                    const int r = int(rnd(s.seed, uint64_t(i), 9) * 65536.0f);
                    const int cell = (p.animFps > 0 ? int(float(int(p.animFps)) * at) + r : r) & mask;
                    if (p.layout == 1) cu0 = 0.5f * float(cell & 1), cv0 = 0.5f * float(cell >> 1), cu1 = cu0 + 0.5f, vstep *= 0.5f;
                    else if (p.layout == 2) cu0 = 0.5f * float(cell), cu1 = cu0 + 0.5f, vstep *= 0.5f;
                    else cv0 = 0.5f * float(cell);
                }
                auto edge = [&](const venue::Vec3& from, const venue::Vec3& to) {
                    venue::Vec3 d{from[0] - to[0], from[1] - to[1], from[2] - to[2]};
                    const float l = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
                    if (l > 0) for (float& c : d) c /= l;
                    return venue::Vec3{(d[1] * fwd[2] - d[2] * fwd[1]) * hw, (d[2] * fwd[0] - d[0] * fwd[2]) * hw, (d[0] * fwd[1] - d[1] * fwd[0]) * hw};
                };
                venue::Vec3 nearP = pos, nearX{}, farP, fv;
                float vNear = cv0;
                for (int k = 0; k < p.history && verts.size() / 6 < kMaxParticles; ++k) {
                    const float back = at - float(k + 1) * kFrame;
                    if (back < 0) break;  // before its birth: empty entries
                    place(back, farP, fv);
                    const venue::Vec3 X = edge(nearP, farP);
                    if (k == 0) nearX = X;
                    const float vFar = vNear + vstep;
                    PVtx q[4];
                    const venue::Vec3 cp[4] = {{nearP[0] + nearX[0], nearP[1] + nearX[1], nearP[2] + nearX[2]},
                                               {nearP[0] - nearX[0], nearP[1] - nearX[1], nearP[2] - nearX[2]},
                                               {farP[0] - X[0], farP[1] - X[1], farP[2] - X[2]},
                                               {farP[0] + X[0], farP[1] + X[1], farP[2] + X[2]}};
                    const float qu[4] = {cu1, cu0, cu0, cu1}, qv[4] = {vNear, vNear, vFar, vFar};
                    for (int j = 0; j < 4; ++j) {
                        for (size_t m = 0; m < 3; ++m) q[j].pos[m] = cp[j][m];
                        std::memcpy(q[j].col, c8, 4);
                        q[j].uv[0] = qu[j], q[j].uv[1] = qv[j];
                    }
                    for (int j : {0, 1, 2, 0, 2, 3}) verts.push_back(q[j]);
                    nearP = farP, nearX = X, vNear = vFar;
                    ++ribbonSegments;
                }
                continue;
            }
            if (p.vee) {
                // The hinge: world up, `depth` tall, centred on the particle;
                // the tips: +-width / 2 along world x, `height` back along -z
                // (the V opens away from the stage front); white, the red
                // from the texture [M: lab; I: the size terms, see Params].
                const float W = cyW0 + tl * (cyW1 - cyW0);
                const float D = cyH0 + tl * (cyH1 - cyH0);
                const float H = p.d0 + tl * (p.d1 - p.d0);
                static const bool veeLog = std::getenv("GD06_VEE_LOG") != nullptr;  // development aid
                if (veeLog && i == contLo)
                    SDL_Log("vee %.0f ms: particle %d at (%.2f %.2f %.2f) age %.2f W %.3f D %.3f H %.3f alpha %d cam (%.2f %.2f %.2f)", ms, i, pos[0], pos[1],
                            pos[2], at, W, D, H, int(c8[3]), cam.pos[0], cam.pos[1], cam.pos[2]);
                for (int wing = 0; wing < 2 && verts.size() / 6 < kMaxParticles; ++wing) {
                    const float tx = (wing == 0 ? 0.5f : -0.5f) * W;
                    // Corners: hinge top (u 0, v 1), tip top (0, 0), tip bottom (1, 0), hinge bottom (1, 1).
                    const venue::Vec3 cp[4] = {{pos[0], pos[1] + 0.5f * H, pos[2]},
                                               {pos[0] + tx, pos[1] + 0.5f * H, pos[2] - D},
                                               {pos[0] + tx, pos[1] - 0.5f * H, pos[2] - D},
                                               {pos[0], pos[1] - 0.5f * H, pos[2]}};
                    const float qu[4] = {0, 0, 1, 1}, qv[4] = {1, 0, 0, 1};
                    PVtx q[4];
                    for (int k = 0; k < 4; ++k) {
                        for (size_t j = 0; j < 3; ++j) q[k].pos[j] = cp[k][j];
                        std::memcpy(q[k].col, c8, 4);
                        q[k].uv[0] = qu[k], q[k].uv[1] = qv[k];
                    }
                    for (int k : {0, 1, 2, 0, 2, 3}) verts.push_back(q[k]);
                }
                continue;
            }
            // The quad's half axes X (width, across) and Y (height, along).
            venue::Vec3 X, Y;
            bool skip = false;
            if (p.alignWithPath) {
                auto cross = [&](const venue::Vec3& v) {
                    return venue::Vec3{v[1] * fwd[2] - v[2] * fwd[1], v[2] * fwd[0] - v[0] * fwd[2], v[0] * fwd[1] - v[1] * fwd[0]};
                };
                if (p.pathTime > 0) {
                    // Along the path: Y = velocity x pathfollowtime / 2 (centred
                    // on the particle), X = unit(Y x forward) x half width [C].
                    for (size_t k = 0; k < 3; ++k) Y[k] = vel[k] * p.pathTime * 0.5f;
                    const venue::Vec3 sd = cross(Y);
                    const float l2 = sd[0] * sd[0] + sd[1] * sd[1] + sd[2] * sd[2];
                    if (l2 == 0) skip = true;
                    else {
                        const float inv = 1.0f / std::sqrt(l2);
                        for (size_t k = 0; k < 3; ++k) X[k] = sd[k] * inv * hw;
                    }
                } else {
                    // Y = unit velocity x half height, X = (unit velocity x forward) x half width [C].
                    const float l2 = vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2];
                    if (l2 == 0) skip = true;
                    else {
                        const float inv = 1.0f / std::sqrt(l2);
                        const venue::Vec3 dn{vel[0] * inv, vel[1] * inv, vel[2] * inv};
                        const venue::Vec3 sd = cross(dn);
                        for (size_t k = 0; k < 3; ++k) Y[k] = dn[k] * hh, X[k] = sd[k] * hw;
                    }
                }
            } else {
                venue::Vec3 r = right, u = up;
                if (p.rotMin != 0 || p.rotMax != 0) {
                    // Spin (+0x28): w = rotvel's random x 2 pi rad/s [C 8233B120],
                    // going to w x rotveltimescale over the life [C 823EF088;
                    // I: integrated exactly from angle 0]; quantised to GH3's
                    // 256-step table of Z rotations (row 0 (c, s), row 1 (-s, c))
                    // [C 823B8078, 82234750; I: c = cos].
                    const float w = (p.rotMin + rnd(s.seed, uint64_t(i), 11) * (p.rotMax - p.rotMin)) * kTwoPi;
                    const float ang = w * (at + (p.rotScale - 1.0f) * at * at / (2.0f * life));
                    const int idx = int(ang * 0.15915494f * 256.0f) & 0xFF;
                    const float ta = float(idx) * 0.024543693f;
                    const float c = std::cos(ta), sn = std::sin(ta);
                    for (size_t k = 0; k < 3; ++k) r[k] = c * right[k] + sn * up[k], u[k] = -sn * right[k] + c * up[k];
                }
                for (size_t k = 0; k < 3; ++k) X[k] = r[k] * hw, Y[k] = u[k] * hh;
            }
            if (skip) continue;
            // The flipbook cell: (int(age x quadanimationfps) + the particle's
            // random) & mask, or the random alone; cells (u0, v0, u1, v1) [C 82427360, table 8291E360].
            float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
            if (p.layout) {
                const int mask = p.layout == 1 ? 3 : 1;
                const int r = int(rnd(s.seed, uint64_t(i), 9) * 65536.0f);
                const int cell = (p.animFps > 0 ? int(float(int(p.animFps)) * at) + r : r) & mask;
                if (p.layout == 1) u0 = 0.5f * float(cell & 1), v0 = 0.5f * float(cell >> 1), u1 = u0 + 0.5f, v1 = v0 + 0.5f;
                else if (p.layout == 2) u0 = 0.5f * float(cell), u1 = u0 + 0.5f;
                else v0 = 0.5f * float(cell), v1 = v0 + 0.5f;
            }
            // Corners: P - X - Y (u1, v1), P + X - Y (u0, v1), P + X + Y (u0, v0), P - X + Y (u1, v0) [C 82427360].
            const float sx[4] = {-1, 1, 1, -1}, sy[4] = {-1, -1, 1, 1};
            const float cu[4] = {u1, u0, u0, u1}, cvv[4] = {v1, v1, v0, v0};
            PVtx q[4];
            for (int k = 0; k < 4; ++k) {
                for (size_t j = 0; j < 3; ++j) q[k].pos[j] = pos[j] + X[j] * sx[k] + Y[j] * sy[k];
                std::memcpy(q[k].col, c8, 4);
                q[k].uv[0] = cu[k], q[k].uv[1] = cvv[k];
            }
            for (int k : {0, 1, 2, 0, 2, 3}) verts.push_back(q[k]);
        }
        b.count = verts.size() - b.first;
        if (b.count) batches.push_back(b);
    }
    lastQuads = verts.size() / 6;
    if (verts.empty()) return;
    const size_t bytes = verts.size() * sizeof(PVtx);
    if (bytes > vbSize_) {
        if (vb_) d.destroyBuffer(vb_);
        vbSize_ = std::max(bytes, size_t(1) << 16);
        vb_ = d.createBuffer(gfx::BufferKind::Vertex, vbSize_, nullptr, true);
    }
    d.updateBuffer(vb_, 0, verts.data(), bytes);
    static const gfx::VertexLayout layout = [] {
        gfx::VertexLayout l;
        l.stride = sizeof(PVtx);
        l.attribs[0] = {gfx::kAttribPos, 3, gfx::AttribType::Float, uint16_t(offsetof(PVtx, pos))};
        l.attribs[1] = {gfx::kAttribColor, 4, gfx::AttribType::UNorm8, uint16_t(offsetof(PVtx, col))};
        l.attribs[2] = {gfx::kAttribUv, 2, gfx::AttribType::Float, uint16_t(offsetof(PVtx, uv))};
        return l;
    }();
    gfx::DrawCall c;
    c.program = program_;
    c.layout = &layout;
    c.vertices = vb_;
    c.state.blend = true;
    c.state.depthTest = true, c.state.depthWrite = false;
    c.state.depthFunc = gfx::CompareFunc::LessEqual;
    c.samplers[0] = {gfx::Filter::Trilinear, gfx::Wrap::Clamp, 0};
    for (const Batch& b : batches) {
        struct {
            float vp[16];
            float params[4];
        } u{};
        std::memcpy(u.vp, vp.m, sizeof u.vp);
        u.params[0] = b.alphaCut, u.params[1] = b.burn;
        c.uniforms[0] = {&u, sizeof u, 0};
        auto it = textures_.find(b.texture);
        c.textures[0] = it != textures_.end() ? it->second : white_;
        // The material blend table (823DC180) by the system's blendmode; burn:
        // mode 9, ONE / ONE_MINUS_SRC_ALPHA [C].
        c.state.blend = true, c.state.op = gfx::BlendOp::Add;
        using F = gfx::BlendFactor;
        if (b.burn > 0) c.state.src = F::One, c.state.dst = F::InvSrcAlpha;
        else switch (b.blend) {
            case 0: c.state.blend = false; break;
            case 1: c.state.src = F::SrcAlpha, c.state.dst = F::One; break;
            case 2: c.state.src = F::SrcAlpha, c.state.dst = F::One, c.state.op = gfx::BlendOp::ReverseSubtract; break;
            case 4: c.state.src = F::Zero, c.state.dst = F::SrcAlpha; break;
            case 5: c.state.src = F::DstColor, c.state.dst = F::One; break;
            default: c.state.src = F::SrcAlpha, c.state.dst = F::InvSrcAlpha; break;
            }
        c.first = int(b.first), c.count = int(b.count);
        d.draw(c);
    }
}
