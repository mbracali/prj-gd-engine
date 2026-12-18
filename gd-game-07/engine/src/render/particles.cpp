// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/particles.h"
#include "render/venue_view.h"

#include <SDL3/SDL_log.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <functional>
#include <unordered_set>

#include "data/disc.h"
#include "data/pak.h"
#include "data/qbkey.h"
#include "data/texture.h"
#include "data/venue.h"
#include "render/camera.h"
#include "render/hitch.h"
#include "render/rmath.h"
#include "render/texture_codec.h"
#include "render/venue_lights.h"
#include "script/natives_core.h"
#include "script/vm.h"

namespace {

constexpr uint32_t K(const char* s) { return qbkey::key(s); }
constexpr double kStepMs = 1000.0 / 60.0;
constexpr size_t kMaxParticles = 20000;
// A live-system budget (a backstop under the named-emitter replace above):
// unnamed never-ending node emitters cannot climb past this, so the attract
// loop's live-system count stays bounded (GW-005) [I: GH3's finite pool].
constexpr size_t kMaxSystems = 384;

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
layout(std140) uniform GdParticleFrame { mat4 uViewProj; vec4 uParams; vec4 uSoft; vec4 uClip; vec4 uColor; };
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
layout(std140) uniform GdParticleFrame { mat4 uViewProj; vec4 uParams; vec4 uSoft; vec4 uClip; vec4 uColor; };
uniform sampler2D sTex;
uniform sampler2D sDepth;
out vec4 fragColor;
// A window depth (0..1) as the distance along the view axis (the venue's
// and the particles' projections give the same depth curve).
float gdViewZ(float d) { return uClip.x * uClip.y / (uClip.y - d * (uClip.y - uClip.x)); }
void main() {
    vec4 t = texture(sTex, vUv);
    vec4 c = t * vColor;
    if (c.a < uParams.x) discard;
    // Card 58c (uSoft.x < 0): the 320x180 smoke pass's depth test. The original downsamples the
    // scene depth into that buffer as the max of the depth [spec gd07_goth_frame round 3, 5]: the
    // largest of the full-res depths under this low-res texel (4 x 4 samples), no fade.
    if (uSoft.x < 0.0) {
        vec2 at = gl_FragCoord.xy * uSoft.yz;
        if (uSoft.w > 0.0) at.y = 1.0 - at.y;
        float dmax = 0.0;
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j)
                dmax = max(dmax, texture(sDepth, at + (vec2(float(i), float(j)) - 1.5) * 0.25 * uSoft.yz).r);
        if (gl_FragCoord.z > dmax) discard;
    }
    // Card 58c (uParams.w 2): z_goth's smoke, texture x the per-vertex 8888 colour, no constant,
    // no lighting term and no depth fade, ONE / 1 - srcA [spec gd07_goth_frame round 3, 1].
    if (uParams.w > 1.5) {
        fragColor = c;
        return;
    }
    float fade = 1.0;
    // softedge / softedgescale: the particle fades out where it nears the
    // scene behind it (uSoft.x the scale in metres, 0 off) [C data; I: the fade].
    if (uSoft.x > 0.0) {
        // The scene's depth copy (ScreenFx::depthSnapshot) holds its rows
        // reversed (copyDepth: as GH3's shaders read a screen texture, v =
        // 0.5 - 0.5 y): this pixel's own row is the mirrored one (uSoft.w 1;
        // 0 read the mirrored row: an upside-down band in the smoke, GD10-066).
        vec2 at = gl_FragCoord.xy * uSoft.yz;
        if (uSoft.w > 0.0) at.y = 1.0 - at.y;
        float scene = gdViewZ(texture(sDepth, at).r);
        fade = clamp((scene - gdViewZ(gl_FragCoord.z)) / uSoft.x, 0.0, 1.0);
        c.a *= fade;
        if (uParams.z > 0.0 || uParams.w > 0.0) c.rgb *= fade;
    }
    // Card 58 (uParams.w 1): the smoke's premultiplied sprites [spec gd07_goth_frame round 2]:
    // a = tex.a x C.w x depthFade, rgb = tex.rgb x C.rgb x a, alpha = a x 0.3 (70 % additive, 30 %
    // occluding), ONE / 1 - srcA. C (uColor) is the emitter's constant colour (lit systems) or 1 with
    // the per-particle 8888 vertex colour (the other smoke shaders) [I: the vertex alpha (the
    // particle's life fade) kept in a for both].
    if (uParams.w > 0.0) {
        float a = t.a * uColor.w * vColor.a * fade;
        fragColor = vec4(t.rgb * uColor.rgb * vColor.rgb * a, a * 0.3);
        return;
    }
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
    d.samplers = {"sTex", "sDepth"};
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
    // gh4: LightShow_NoteMapping's LightShow_PyroEvent notes (37 generic,
    // 35..32 front_1..4, 31..28 top_1..4, 27..24 mid_1..4, 23..20 back_1..4)
    // run the mapping's pyro_scripts.<type> (spawnscriptnow, performance)
    // [C scripts lightshow.qb LightShow_PyroEvent; I: LightShow_GetPyroScript
    // (821a3880) gives the mapping's pyro_scripts].
    std::unordered_map<int, uint32_t> pyroNotes;
    const qb::Struct* pyroScripts = structOf(map->find(K("pyro_scripts")));
    if (pyroScripts)
        if (const qb::Value* nm = g.find(K("LightShow_NoteMapping")); nm && nm->type == qb::Type::Array && nm->arr)
            for (const qb::Value& e : nm->arr->values) {
                const qb::Struct* st = structOf(&e);
                if (!st || keyOf(st->find(K("scr"))) != K("LightShow_PyroEvent")) continue;
                const qb::Struct* pp = structOf(st->find(K("params")));
                const uint32_t type = pp ? keyOf(pp->find(K("type"))) : 0;
                const uint32_t scr = type ? keyOf(pyroScripts->find(type)) : 0;
                if (scr && scr != K("nullscript")) pyroNotes[int(num(st->find(K("midinote")), -1))] = scr;
            }
    for (const ChartEvent& e : chart.lightshow) {
        if (e.note == 56 && pyroScript_) pyroTimes_.push_back({double(e.time) - offsetMs_, pyroScript_});
        else if (auto it = pyroNotes.find(e.note); it != pyroNotes.end()) pyroTimes_.push_back({double(e.time) - offsetMs_, it->second});
    }
    std::sort(pyroTimes_.begin(), pyroTimes_.end());
    // Drum_iterator_CFunc (0x821121D8): drum note 36 launches drumkick_left,
    // 48 drumkick_right, as it reaches them drum_anim_lead_time early (the
    // arms' lead, render/band_anim.cpp) [C]; the speakers' Venue_PulseDrum*
    // then wait drum_kick_anim_delay (0.2 s) and pulse [C script].
    kicks_.clear(), kickAt_ = 0;
    {
        const double lead = qbInt(g, K("drum_anim_lead_time"), 150);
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
    // (Z_Party_Pyro's lantern sparks): the same emitter, named [C script].
    // Tag the created system with its name / group so the zone's destroy
    // calls (DestroyParticlesByGroupID / a name's system) can reach it, and a
    // re-spawn replaces the previous instance instead of stacking a second
    // never-ending emitter. The attract demo loops its venue, so untagged
    // continuous emitters piled up and the live-system count climbed
    // song-over-song (GW-005) [I: GH3's named emitter is destroyable].
    vm_->addNative("CreateParticleSystem", [this](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        static const bool legacy = std::getenv("GD07_PARTICLE_NAMED_LEGACY") != nullptr;
        const uint32_t name = keyOf(qs::Vm::param(p, K("name")));
        const uint32_t group = keyOf(qs::Vm::param(p, K("groupid")));
        if (!legacy && name) destroyNamed(name);  // a re-spawn replaces its prior instance
        const size_t before = systems_.size();
        create(vec(qs::Vm::param(p, K("pos")), {}), qs::Vm::param(p, K("params_script")), vmTime_);
        if (!legacy && systems_.size() > before) systems_.back().name = name, systems_.back().group = group;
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
    for (const char* n : {"CameraCuts_SetHandCamParams", "enable_crowd_models_cfunc", "CameraCuts_CalcTime", "CameraCuts_WaitScript"})
        vm_->addNative(n, [](qs::Vm&, qs::ScriptRun&, qb::Struct&) { return true; });
    // IsCreated / IsInNodeArray <node>: the node name is the first unnamed
    // item, a key (Vm::positional skips keys as flags) [C scripts SafeCreate /
    // SafeKill: `IsInNodeArray <nodename>`].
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
        // A particleobject with a lifetime is gone once it has emitted for it
        // (z_meadowlands' Topsparks: SafeCreate again at each pyro moment) [I].
        if (auto em = nodeEmitters_.find(node->name); em != nodeEmitters_.end() && nodeExpired(em->second)) return false;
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
    vm_->addNative("ScreenFX_AddFXInstance", [this, fxParams, isFlash](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        if (!isFlash(p)) return true;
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
    vm_->addNative("ScreenFX_RemoveFXInstance", [this, isFlash](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        if (isFlash(p)) flash_.on = false;
        return true;
    });
    vm_->addNative("ScreenFX_FXInstanceExists", [this, isFlash](qs::Vm&, qs::ScriptRun&, qb::Struct& p) { return isFlash(p) && flash_.on; });
    vm_->addNative("ViewportExists", [](qs::Vm&, qs::ScriptRun&, qb::Struct&) { return true; });
    vm_->addNative("Create", [this](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        if (const qb::Value* n = qs::Vm::param(p, K("name"))) {
            if (std::getenv("GD07_HAZE_LOG")) SDL_Log("hazenode: Create %s at %.0f ms", qbkey::names().get(n->key).c_str(), vmTime_);
            visibility_[n->key] = 1;
            // A particleobject created (z_wikker's Z_Wikker_Start_DinoFlames):
            // it emits its emit_rate [C scripts; I: from the Create].
            if (auto it = nodeEmitters_.find(n->key); it != nodeEmitters_.end() && (!it->second.system || nodeExpired(it->second))) {
                it->second.system = 0;
                setEmitRate(n->key, it->second.ownRate, vmTime_);
            }
        }
        return true;
    });
    vm_->addNative("Kill", [this](qs::Vm&, qs::ScriptRun&, qb::Struct& p) {
        if (const qb::Value* n = qs::Vm::param(p, K("name"))) {
            if (std::getenv("GD07_HAZE_LOG")) SDL_Log("hazenode: Kill %s at %.0f ms", qbkey::names().get(n->key).c_str(), vmTime_);
            visibility_[n->key] = 0, setEmitRate(n->key, 0, vmTime_);
        }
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
        // `lifetime` > 0 (z_meadowlands' Topsparks 0.5 s, created by its
        // Pyro_Moments_Top_1 0.1 s apart): the node emits that long, then is
        // gone; created at start, its emission is over under the loading
        // screen [C data; I: the emitter's lifetime, not the particles'].
        e.ownLife = gs ? num(g_->field(*gs, K("lifetime")), 0) : 0;
        nodeEmitters_[n.name] = e;
        if (std::getenv("GD07_HAZE_LOG"))
            SDL_Log("hazenode: %s createdatstart %d params %s rate %.1f life %.2f at (%.2f %.2f %.2f)", qbkey::names().get(n.name).c_str(), int(n.createdAtStart),
                    (e.params.type == qb::Type::Key || e.params.type == qb::Type::KeyPtr) ? qbkey::names().get(e.params.key).c_str() : "(own keys)",
                    double(e.ownRate), double(e.ownLife), n.pos[0], n.pos[1], n.pos[2]);
        if (std::getenv("GD07_HAZE_LOG")) {
            std::string items;
            for (const qb::Item& it : n.st->items) {
                items += " " + (it.name ? qbkey::names().get(it.name) : std::string("-")) + "=";
                if (it.value.type == qb::Type::Key || it.value.type == qb::Type::KeyPtr) items += qbkey::names().get(it.value.key);
                else if (it.value.type == qb::Type::Int) items += std::to_string(it.value.i);
                else if (it.value.type == qb::Type::Float) items += std::to_string(it.value.number());
                else items += "t" + std::to_string(int(it.value.type));
            }
            SDL_Log("hazenode:   items%s", items.c_str());
        }
        if (n.createdAtStart && e.ownLife > 0) nodeEmitters_[n.name].endsAt = startMs;
        else if (n.createdAtStart) setEmitRate(n.name, e.ownRate, startMs);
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
    pyroAt_ = size_t(std::lower_bound(pyroTimes_.begin(), pyroTimes_.end(), std::make_pair(startMs, uint32_t(0))) - pyroTimes_.begin());
    SDL_Log("particles %s: %llu pyro notes (%s), %llu performance scripts", v.zone.c_str(), ull(pyroTimes_.size()),
            pyroScript_ ? qbkey::names().get(pyroScript_).c_str() : pyroNotes.empty() ? "no pyro script" : "pyro_scripts", ull(perfScripts_.size()));
    if (std::getenv("GD07_PARTICLES_LOG"))
        for (const auto& [t, scr] : pyroTimes_) SDL_Log("particles: pyro at %.0f ms: %s", t, qbkey::names().get(scr).c_str());
    if (triggers) SDL_Log("particles %s: %llu node trigger scripts", v.zone.c_str(), ull(triggers));
    return !pyroTimes_.empty() || pyroScript_ || !perfScripts_.empty() || triggers;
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

void Particles::addObjectNatives() {
    auto setLocal = [](qs::ScriptRun& run, uint32_t name, qb::Value v) {
        if (!run.frames.empty() && run.frames.back().locals) qs::Vm::set(*run.frames.back().locals, name, std::move(v));
    };
    // GameObj_PlayAnim {Anim blendduration} / GameObj_WaitAnimFinished on a
    // stage ped (the scripts' anim_command degenerateblend_addbranch and
    // timer_waitanimcomplete) [C scripts gameobj; I: the C anim tree].
    vm_->addNative("GameObj_PlayAnim", [this](qs::Vm&, qs::ScriptRun& run, qb::Struct& p) {
        if (!animHook_ || !run.object) return true;
        const uint32_t anim = keyOf(qs::Vm::param(p, K("Anim")));
        const double len = animHook_(run.object, anim, qs::Vm::number(qs::Vm::param(p, K("blendduration")), -1), vmTime_);
        animEnd_[run.object] = vmTime_ + std::max(kStepMs, len);
        return true;
    });
    vm_->addNative("GameObj_WaitAnimFinished", [this](qs::Vm&, qs::ScriptRun& run, qb::Struct&) {
        const uint32_t obj = run.object;
        if (!animEnd_.count(obj)) return true;
        run.waitFor = [this, obj] { return vmTime_ >= animEnd_[obj]; };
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
            if (std::getenv("GD07_HAZE_LOG"))
                SDL_Log("hazenode: %s emitrate %.1f at %.0f ms", qbkey::names().get(obj).c_str(), qs::Vm::number(qs::Vm::param(p, K("rate")), 0), t);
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
            if (SDL_getenv("GD07_OBJLOG")) {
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

struct Particles::Prepared {
    std::vector<std::pair<uint32_t, gh3tex::Texture>> textures;
    size_t next = 0;
    bool started = false;  // the program and the white texture made
};

void Particles::prepare(const Disc& disc) {
    auto pr = std::make_shared<Prepared>();
    // The quick materials' textures: .img entries of ZONES/global.pak by name [C data: JOW_Spark01].
    try {
        const auto pakPtr = Pak::shared(disc, "DATA/COMPRESSED/ZONES/global.pak.xen");
        const Pak& pak = *pakPtr;
        for (const PakEntry& e : pak.entries()) {
            if (e.type != K(".img")) continue;
            if (!texOnly_.empty() && !texOnly_.count(e.name ? e.name : e.fullName)) continue;  // startNodes (#258)
            auto [p, size] = pak.data(e);
            gh3tex::Texture t = gh3tex::decodeImg(p, size);
            if (!t.supported || t.levels.empty() || t.kind != gfx::TexKind::Tex2D) continue;
            pr->textures.emplace_back(e.name ? e.name : e.fullName, std::move(t));
        }
    } catch (const std::exception& ex) {
        SDL_Log("particles: global.pak: %s", ex.what());
    }
    // Card 64: the venue's own pak's .img entries too (z_goth's LowFog_01 smoke, JOW_SteamFill01, is
    // only in z_goth.pak: with the white fallback it drew ~700 flat grey-white quads). global.pak's
    // copy wins a name both paks hold. GD07_PARTICLE_TEX_LEGACY=1: global.pak only.
    static const bool texLegacy = [] {
        const char* x = SDL_getenv("GD07_PARTICLE_TEX_LEGACY");
        return x && *x && *x != '0';
    }();
    if (v_ && !texLegacy && !v_->zone.empty()) {
        const std::string zp = "DATA/COMPRESSED/ZONES/" + v_->zone + ".pak.xen";
        try {
            if (disc.exists(zp)) {
                std::unordered_set<uint32_t> have;
                for (const auto& t : pr->textures) have.insert(t.first);
                const auto pakPtr = Pak::shared(disc, zp);
                int added = 0;
                for (const PakEntry& e : pakPtr->entries()) {
                    if (e.type != K(".img")) continue;
                    const uint32_t key = e.name ? e.name : e.fullName;
                    if (have.count(key) || (!texOnly_.empty() && !texOnly_.count(key))) continue;
                    auto [p, size] = pakPtr->data(e);
                    gh3tex::Texture t = gh3tex::decodeImg(p, size);
                    if (!t.supported || t.levels.empty() || t.kind != gfx::TexKind::Tex2D) continue;
                    have.insert(key);
                    pr->textures.emplace_back(key, std::move(t));
                    ++added;
                }
                SDL_Log("particles: %s: %d textures besides global.pak's", zp.c_str(), added);
            }
        } catch (const std::exception& ex) {
            SDL_Log("particles: %s: %s", zp.c_str(), ex.what());
        }
    }
    prepared_ = std::move(pr);
}

bool Particles::attach(gfx::RenderDevice& dev, const Disc& disc, std::string& error) {
    int r;
    while ((r = attachStep(dev, disc, error)) == 0) {}
    return r > 0;
}

int Particles::attachStep(gfx::RenderDevice& dev, const Disc& disc, std::string& error) {
    if (!prepared_) prepare(disc);  // (not prepared on a worker: now)
    Prepared& pr = *prepared_;
    if (!pr.started) {
        pr.started = true;
        dev_ = &dev;
        program_ = dev.createProgram(programDesc(), error);
        if (!program_) {
            prepared_.reset();
            return -1;
        }
        const uint8_t px[4] = {255, 255, 255, 255};
        gfx::TexLevel l{px, 4};
        white_ = dev.createTexture({1, 1, 1, gfx::TexFormat::RGBA8, gfx::TexKind::Tex2D}, &l, error);
        return 0;
    }
    for (; pr.next < pr.textures.size() && hitch::slice(); ++pr.next) {
        const auto& [key, t] = pr.textures[pr.next];
        std::string err;
        auto levels = t.texLevels();
        // GD07_PARTICLES_TEX_LOG=1 (development aid): each texture's level 0 means (is it premultiplied?).
        if (static const bool texLog = std::getenv("GD07_PARTICLES_TEX_LOG") != nullptr; texLog && !t.levels.empty()) {
            std::vector<uint8_t> px;
            if (gfx::decodeToRgba8(t.format, t.levels[0].data(), t.levels[0].size(), t.width, t.height, px)) {
                double rgb = 0, a = 0, over = 0, maxOver = 0;
                const size_t n = px.size() / 4;
                for (size_t i = 0; i < n; ++i) {
                    const double m = (px[i * 4] + px[i * 4 + 1] + px[i * 4 + 2]) / 3.0, al = px[i * 4 + 3];
                    rgb += m, a += al;
                    if (m > al + 8) over += 1, maxOver = std::max(maxOver, m - al);
                }
                SDL_Log("particles tex %s %dx%d fmt %d: mean rgb %.1f a %.1f; rgb > a at %.1f%% (max %.0f)", qbkey::names().get(key).c_str(), t.width,
                        t.height, int(t.format), rgb / double(n), a / double(n), 100.0 * over / double(n), maxOver);
            }
        }
        if (const gfx::TextureId id = dev.createTexture(t.desc(), levels.data(), err)) textures_[key] = id;
    }
    if (pr.next < pr.textures.size()) return 0;
    prepared_.reset();
    return 1;
}

void Particles::shutdown() {
    if (flashes) SDL_Log("particles: %d screen flashes", flashes);
    if (drumKicks) SDL_Log("particles: %d drum kicks launched (%d left), %d scale pulses applied", drumKicks, leftKicks, scalePulses);
    if (dev_) {
        if (program_) dev_->destroyProgram(program_);
        if (blurProg_) dev_->destroyProgram(blurProg_);
        if (lowA_) dev_->destroyTarget(lowA_);
        if (lowB_) dev_->destroyTarget(lowB_);
        if (quadVb_) dev_->destroyBuffer(quadVb_);
        if (vb_) dev_->destroyBuffer(vb_);
        if (white_) dev_->destroyTexture(white_);
        for (auto& [k, t] : textures_) dev_->destroyTexture(t);
    }
    program_ = {}, vb_ = {}, white_ = {};
    blurProg_ = {}, lowA_ = {}, lowB_ = {}, quadVb_ = {};
    lowFailed_ = false;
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

void Particles::startNodes(const venue::Venue& v, const std::vector<uint32_t>& nodes) {
    v_ = &v;
    systems_.clear();
    nodeEmitters_.clear();
    g_ = std::make_unique<Globals>();
    for (const qb::File& f : v.files) g_->add(f);
    // The nodes' params as the node emitters' (start): the scriptreference struct, else the node's own keys.
    texOnly_.clear();
    for (uint32_t name : nodes) {
        const venue::Node* n = v.node(name);
        if (!n || !n->st) continue;
        NodeEmitter e;
        e.pos = n->pos;
        if (const qb::Value* ref = n->st->find(K("scriptreference"))) {
            e.params = *ref;
        } else {
            e.params.type = qb::Type::Struct;
            e.params.st = std::make_shared<qb::Struct>(*n->st);
        }
        const qb::Value* gp = (e.params.type == qb::Type::Key || e.params.type == qb::Type::KeyPtr) ? g_->find(e.params.key) : &e.params;
        if (const qb::Struct* gs = structOf(gp))
            if (const qb::Struct* qm = structOf(g_->field(*gs, K("quickmaterial"))))
                if (const uint32_t tex = keyOf(g_->field(*qm, K("diffusetexture")))) texOnly_.insert(tex);
        nodeEmitters_[name] = std::move(e);
    }
    if (texOnly_.empty()) texOnly_.insert(0);  // nothing to read (an empty set would read every texture)
}

void Particles::createNode(uint32_t node, double t) {
    auto it = nodeEmitters_.find(node);
    if (it == nodeEmitters_.end()) return;
    create(it->second.pos, &it->second.params, t);
    static const bool log = std::getenv("GD07_INTRO_RAY_LOG") != nullptr;  // development aid
    if (log && !systems_.empty())
        SDL_Log("intro fx: %.0f ms %s: burst %d rate %.0f for %.2f s, delay %.2f, life %.2f..%.2f, size %.2f..%.2f, bloom %d", t,
                qbkey::names().get(node).c_str(), systems_.back().p.burst, double(systems_.back().p.rate), double(systems_.back().p.lifetime),
                double(systems_.back().p.delay), double(systems_.back().p.lifeMin), double(systems_.back().p.lifeMax), double(systems_.back().p.w0),
                double(systems_.back().p.w1), int(systems_.back().p.bloom));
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
    if (rate <= 0) return;
    create(e.pos, &e.params, t, rate, e.ownLife > 0 ? e.ownLife : 1e6f);
    if (e.ownLife > 0) e.endsAt = t + double(e.ownLife) * 1000.0;
    if (!systems_.empty()) e.system = systems_.back().seed;
}

void Particles::create(const venue::Vec3& pos, const qb::Value* params, double t, float rate, float emitFor) {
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
        // Card 66: elevspread is the elevation from the target itself (90: across it), sweepspread the
        // turn around it [I: the data reads so - z_goth's LowFog_01 (90, 90) / (-90, 90) is a floor-hugging
        // sheet whose vertices the GPU trace puts at y -1.43..0.86 (spec gd07_goth_frame card 65, 3; drawn
        // rising straight up they reached 2.3 m), its MouthFog / MouthDust (90..120, -20..20) pour out level
        // or down]. GD07_LOWFOG_LEGACY=1: the cone of width e1 - e0 about the target.
        static const bool legacy = [] {
            const char* v = SDL_getenv("GD07_LOWFOG_LEGACY");
            return v && *v && *v != '0';
        }();
        if (!legacy) {
            p.elevSweep = true;
            p.elev0 = e[0], p.elev1 = e[1];
            if (const qb::Value* sw = f("sweepspread")) {
                const venue::Vec3 sv = vec(sw, {0, 360, 0});
                p.sweep0 = sv[0], p.sweep1 = sv[1];
            }
        }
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
        // `burn` sits in the quick material on the zone objects; `lighting`
        // (gh4's smoke, glows and dust): the particles take the venue's light.
        // GD07_PARTICLES_QM_LOG=1 (development aid): every blend-mode-`blend` system's params and quick material, by name.
        if (static const bool qmLog = std::getenv("GD07_PARTICLES_QM_LOG") != nullptr; qmLog && p.blend == 3) {
            auto dump = [](const char* what, const qb::Struct& st) {
                std::string line;
                for (const qb::Item& it : st.items) {
                    line += " " + (it.name ? qbkey::names().get(it.name) : std::string("-")) + "=";
                    if (it.value.type == qb::Type::Key || it.value.type == qb::Type::KeyPtr) line += qbkey::names().get(it.value.key);
                    else if (it.value.type == qb::Type::Int || it.value.type == qb::Type::Float) line += std::to_string(it.value.number());
                    else line += "#" + std::to_string(int(it.value.type));
                }
                SDL_Log("particles qm %s:%s", what, line.c_str());
            };
            dump("params", merged);
            dump("material", *qm);
        }
        for (const qb::Item& it : qm->items) {
            if (it.name == 0 && it.value.type == qb::Type::Key && it.value.key == K("burn"))
                p.burn = std::max(0.0f, num(g_->field(*qm, K("burnvalue")), 0.0f));
            if (it.name == 0 && it.value.type == qb::Type::Key && it.value.key == K("lighting")) p.lit = true;
            if (it.name == 0 && it.value.type == qb::Type::Key && it.value.key == K("bloom")) p.bloom = true;
            if (it.name == 0 && it.value.type == qb::Type::Key && it.value.key == K("softedge"))
                p.softEdge = std::max(0.01f, num(g_->field(*qm, K("softedgescale")), 1.0f));
        }
    }
    if (rate >= 0) p.rate = rate, p.lifetime = emitFor, p.burst = 0, p.delay = 0;  // a node's emitter
    // `max`: the most particles alive at once (z_forum's stage glows: 20 a
    // second for 1.2..1.7 s, max 10): the rate held to max / the mean life
    // [C data; I: the emitter's pool modelled as a steady rate].
    if (const float mx = num(f("max"), 0); mx > 0 && p.rate > 0)
        p.rate = std::min(p.rate, mx / std::max(0.05f, 0.5f * (p.lifeMin + p.lifeMax)));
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
    static const bool log = std::getenv("GD07_PARTICLES_LOG") != nullptr;
    if (log)
        SDL_Log("particles: %.0f ms system at (%.2f %.2f %.2f): burst %d, rate %.0f for %.2f s, texture %s, size %.2f..%.2f, "
                "colour %08x, blend %d%s", t, pos[0], pos[1], pos[2], s.p.burst, double(s.p.rate), double(s.p.lifetime),
                qbkey::names().get(s.p.texture).c_str(), double(s.p.w0), double(s.p.w1), s.p.color, s.p.blend, s.p.lit ? ", lit" : "");
    // Development aid (card 62): GD07_HAZE_LOG=1, the system's motion and colour keys.
    if (static const bool hz = std::getenv("GD07_HAZE_LOG") != nullptr; hz) {
        std::string keys;
        for (const Params::Key& k : s.p.keys)
            keys += " t" + std::to_string(k.t).substr(0, 4) + " a" + std::to_string(k.a[3]).substr(0, 4) + "/" + std::to_string(k.b[3]).substr(0, 4) + " rgb" +
                    std::to_string(k.a[0]).substr(0, 4);
        SDL_Log("hazesys: %s at (%.2f %.2f %.2f) box (%.2f %.2f %.2f) target (%.2f %.2f %.2f) spread %.1f speed %.2f..%.2f force (%.2f %.2f %.2f) "
                "life %.2f..%.2f rate %.1f size %.2fx%.2f..%.2fx%.2f burn %.2f soft %.2f bounce %d %.2f keys%s",
                qbkey::names().get(s.p.texture).c_str(), pos[0], pos[1], pos[2], s.p.box[0], s.p.box[1], s.p.box[2], s.p.target[0], s.p.target[1],
                s.p.target[2], double(s.p.spread), double(s.p.speedMin), double(s.p.speedMax), s.p.force[0], s.p.force[1], s.p.force[2], double(s.p.lifeMin),
                double(s.p.lifeMax), double(s.p.rate), double(s.p.w0), double(s.p.h0), double(s.p.w1), double(s.p.h1), double(s.p.burn), double(s.p.softEdge),
                int(s.p.bounce), double(s.p.bounceHeight), keys.c_str());
    }
    // GD07_PARTICLES_SKIP=<texture>,...: leaves those systems out (development aid).
    if (const char* skip = std::getenv("GD07_PARTICLES_SKIP");
        skip && ("," + std::string(skip) + ",").find("," + qbkey::names().get(s.p.texture) + ",") != std::string::npos)
        return;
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
    static const bool log = std::getenv("GD07_PARTICLES_LOG") != nullptr;
    for (System& s : systems_)
        if (name && s.name == name) {
            s.p.lifetime = std::max(0.0f, std::min(s.p.lifetime, float((t - s.start) / 1000.0 - s.p.delay)));
            if (log) SDL_Log("particles: %.0f ms system %08x stops emitting", t, name);
        }
}

uint32_t Particles::spawnCameraScript(uint32_t script) {
    static const bool camLog = std::getenv("GD07_CAMLOG") != nullptr;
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

void Particles::step(double t) {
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
    while (pyroAt_ < pyroTimes_.size() && pyroTimes_[pyroAt_].first <= t) {
        const uint32_t scr = pyroTimes_[pyroAt_++].second;
        qb::Struct params;
        qs::Vm::set(params, K("performance"),
                    qs::Vm::makeKey(K(lastPerf_ == venue::Performance::Poor ? "poor" : lastPerf_ == venue::Performance::Good ? "good" : "medium")));
        vm_->run(scr, params);
    }
    vm_->update(kStepMs);
}

void Particles::advance(double ms) {
    // startNodes (#258): no zone scripts; the systems are only pruned.
    while (vm_ && vmTime_ + kStepMs <= ms) {
        vmTime_ += kStepMs;
        step(vmTime_);
    }
    systems_.erase(std::remove_if(systems_.begin(), systems_.end(), [&](const System& s) { return s.end() < ms; }), systems_.end());
    // Backstop: evict the oldest unnamed never-ending emitters past the
    // budget so a looping attract venue cannot grow the live count without
    // bound. Named / grouped systems (destroyable by their scripts) and
    // finite-lifetime systems are left untouched.
    static const bool capLegacy = std::getenv("GD07_PARTICLE_CAP_LEGACY") != nullptr;
    if (!capLegacy && systems_.size() > kMaxSystems) {
        std::vector<size_t> cont;
        for (size_t i = 0; i < systems_.size(); ++i) {
            const System& s = systems_[i];
            if (s.name == 0 && s.group == 0 && s.member == 0 && s.p.lifetime >= 1e6f) cont.push_back(i);
        }
        std::sort(cont.begin(), cont.end(), [&](size_t a, size_t b) { return systems_[a].start < systems_[b].start; });
        const size_t want = systems_.size() - kMaxSystems, toDrop = std::min(cont.size(), want);
        if (toDrop > 0) {
            std::vector<char> drop(systems_.size(), 0);
            for (size_t k = 0; k < toDrop; ++k) drop[cont[k]] = 1;
            size_t w = 0;
            for (size_t i = 0; i < systems_.size(); ++i)
                if (!drop[i]) systems_[w++] = std::move(systems_[i]);
            systems_.resize(w);
        }
    }
    // GD07_PARTICLES_COUNT_LOG=1: the live-system count, about twice a second
    // (the GW-005 objective: it must stay bounded across the attract loop).
    static const bool countLog = std::getenv("GD07_PARTICLES_COUNT_LOG") != nullptr;
    if (countLog && ms - lastCountLogMs_ >= 500.0) {
        lastCountLogMs_ = ms;
        SDL_Log("particles: %zu live systems at %.0f ms", systems_.size(), ms);
    }
}

void Particles::draw(const venue::CamPose& cam, double ms, bool bloomOnly) {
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
        float softEdge = 0;
        float C[4] = {1, 1, 1, 1};  // card 58: the smoke's constant colour (uColor)
        bool premul = false, lowres = false;
        bool vcol = false;  // card 58c: the smoke as texture x vertex colour (round 3)
        bool glow = false;  // card 256: a candle glow ($add) into the 320x180 buffer
    };
    // Cards 58 / 66 (spec gd07_goth_frame rounds 2-3, card 65): the `blend` smoke (z_goth's BackFog,
    // CrowdFog and LowFog) as the original's smoke shaders into the 320x180 buffer.
    // GD07_LOWFOG_LEGACY=1 (or GD07_GAMEPLAY_FX_LEGACY=1): as before card 66.
    static const bool fxLegacy = [] {
        for (const char* n : {"GD07_LOWFOG_LEGACY", "GD07_GAMEPLAY_FX_LEGACY"})
            if (const char* v = SDL_getenv(n); v && *v && *v != '0') return true;
        return false;
    }();
    // Card 58c: the `blend` smoke [spec gd07_goth_frame round 3]: texture x the per-vertex colour,
    // every such emitter into the 320x180 buffer. GD07_SMOKE_HOB=1: the House of Blues constant-colour
    // shader of round 2 instead (no emitter in our data is known to use it: z_hob starts no `blend`
    // systems, and z_goth's lit smoke does not), with its size rule (largest size >= GD07_SMOKE_LOWRES
    // metres, default 2, to the 320x180 buffer).
    static const bool smokeHob = [] {
        const char* v = SDL_getenv("GD07_SMOKE_HOB");
        return v && *v && *v != '0';
    }();
    static const float lowresMin = SDL_getenv("GD07_SMOKE_LOWRES") ? float(std::atof(SDL_getenv("GD07_SMOKE_LOWRES"))) : 2.0f;
    std::vector<Batch> batches;
    std::vector<PVtx> verts;
    // GH3's flat flexparticle quads (Type flat: 82427360, chosen by 824283D0;
    // textureribbontrail 82427E08 and flatribbontrail 82427A00 are only the
    // star power swirls' types) [C]. The camera's axes: the columns of the
    // view matrix at system +0x2d0 [I: screen right, up, forward].
    constexpr float kTwoPi = 6.2831853f;
    for (const System& s : systems_) {
        const Params& p = s.p;
        if (bloomOnly && !p.bloom) continue;
        const double age = (ms - s.start) / 1000.0 - p.delay;
        if (age < 0) continue;
        Batch b{p.texture, p.additive, p.blend, p.burn, p.alphaCut, verts.size(), 0, p.softEdge};
        venue::Vec3 base = s.pos;
        if (s.member && !(bonePos && bonePos(s.member, s.bone, base))) continue;
        // A lit material: its colour x the light at the system (one value a
        // system a frame) [I: the quick material's lit shaders not translated].
        float lit[3] = {1, 1, 1};
        bool constColour = false;
        // Card 66: the LowFog-type emitters (`blend`, no soft edge: z_goth's LowFog_01) [spec card 65, 3].
        // The soft-edged puffs (BackFog, CrowdFog) keep their full-res draw: card 58c's round-3 rule for
        // them drew opaque white clouds over the stage. GD07_BACKFOG_LOWRES=1 (development aid): them too.
        static const bool backLow = SDL_getenv("GD07_BACKFOG_LOWRES") != nullptr;
        b.vcol = !fxLegacy && !smokeHob && p.blend == 3 && (p.softEdge <= 0 || backLow);
        b.premul = !fxLegacy && smokeHob && p.blend == 3;
        if (b.premul) {
            b.softEdge = 0.3f;  // depthFade = clamp((scene - particle) x 3.333) [spec round 2]
            b.lowres = sceneDepth && std::max({p.w0, p.w1, p.h0, p.h1}) >= lowresMin;
        }
        // Card 256 (spec gd07_light_flicker_glow): the large $add glows without a soft edge (z_goth's
        // Sconce / Small candle glows, 5 x 3 / 3 x 3 m) go into the 320x180 buffer (trace 8, draws
        // 389-396: SRC_ALPHA + ONE there), coloured texture x vertex colour (the emitter colour and the
        // colour keys' fade), no gain, burn or light. Same size rule as the smoke (>= GD07_SMOKE_LOWRES
        // metres). GD07_CANDLE_GLOW_LEGACY=1: as before card 256 (full res, as any $add emitter).
        static const bool glowLegacy = [] {
            const char* v = SDL_getenv("GD07_CANDLE_GLOW_LEGACY");
            return v && *v && *v != '0';
        }();
        if (!glowLegacy && !fxLegacy && sceneDepth && p.blend == 1 && p.softEdge <= 0 &&
            std::max({p.w0, p.w1, p.h0, p.h1}) >= lowresMin) {
            static const bool fullRes = SDL_getenv("GD07_SMOKE_FULLRES") != nullptr;  // development aid: no 320x180 pass
            b.glow = true, b.softEdge = 0, b.burn = 0, b.lowres = !fullRes;
        }
        if (b.vcol) {
            // No depth fade; every $blend emitter to the 320x180 buffer, $add ones stay at full res
            // [spec round 3, 1 and 5].
            b.softEdge = 0, b.burn = 0;
            static const bool fullRes = SDL_getenv("GD07_SMOKE_FULLRES") != nullptr;  // development aid: no 320x180 pass
            b.lowres = bool(sceneDepth) && !fullRes;
        }
        if (p.lit && lightAt && !b.glow) {
            lightAt(base, lit);
            if (b.premul) {
                // C: the light at the emitter (unclamped) x the emitter's `color`; w the largest
                // channel [spec round 2: C "looks like light colour x intensity", its CPU source
                // not traced; I: the emitter colour in it].
                float w = 0;
                for (int k = 0; k < 3; ++k) {
                    b.C[k] = std::max(0.0f, lit[k]) * float((p.color >> (24 - 8 * k)) & 0xFF) / 255.0f;
                    w = std::max(w, b.C[k]);
                }
                b.C[3] = w;
                constColour = true;  // the particle's vertex colour: alpha only (the shader has no vertex colour)
            }
            // GD07_PARTICLES_LIT_LOG=1 (development aid): the lit systems' light, every 5 s.
            if (static const bool litLog = std::getenv("GD07_PARTICLES_LIT_LOG") != nullptr; litLog && std::fmod(std::fabs(ms), 5000.0) < 17.0)
                SDL_Log("particles lit %s at %.0f ms: light %.3f %.3f %.3f colour %08x burn %.2f%s: C %.3f %.3f %.3f w %.3f", qbkey::names().get(p.texture).c_str(),
                        ms, double(lit[0]), double(lit[1]), double(lit[2]), p.color, double(p.burn), b.lowres ? " lowres" : "", double(b.C[0]),
                        double(b.C[1]), double(b.C[2]), double(b.C[3]));
            if (static const bool litLog = std::getenv("GD07_PARTICLES_LIT_LOG") != nullptr; litLog && std::fmod(std::fabs(ms), 5000.0) < 17.0) {
                std::string ks;
                for (const auto& kk : p.keys)
                    ks += " [" + std::to_string(kk.t).substr(0, 4) + ": " + std::to_string(kk.a[0]).substr(0, 4) + " " + std::to_string(kk.a[1]).substr(0, 4) + " " +
                          std::to_string(kk.a[2]).substr(0, 4) + " " + std::to_string(kk.a[3]).substr(0, 4) + " / " + std::to_string(kk.b[3]).substr(0, 4) + "]";
                SDL_Log("particles lit %s at (%.2f %.2f %.2f) blend %d keys%s", qbkey::names().get(p.texture).c_str(), double(base[0]), double(base[1]), double(base[2]),
                        p.blend, ks.c_str());
            }
            for (float& c : lit) c = std::clamp(c, 0.0f, 1.0f);  // a vertex colour [I] (premul lit: 1, rgb to 255)
        }
        // The burst at the start, then emit_rate a second for `lifetime` [I].
        const int continuous = int(std::floor(double(p.rate) * double(p.lifetime)));
        const int total = p.burst + continuous;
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
        const double rate = std::max(1.0f, p.rate);
        const int burstEnd = age <= double(p.lifeMax) ? p.burst : 0;
        const int contLo = p.burst + std::max(0, int(std::floor((age - double(p.lifeMax)) * rate)));
        const int contHi = int(std::min<double>(double(total), double(p.burst) + std::floor(age * rate) + 1.0));
        for (int i = 0; i < total && verts.size() / 6 < kMaxParticles; ++i) {
            if (i == burstEnd && i < contLo) i = contLo;
            if (i >= contHi) break;
            const double born = i < p.burst ? 0.0 : double(i - p.burst) / std::max(1.0f, p.rate);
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
            if (p.elevSweep) {
                // Card 66: elevation e from the target, sweep w around it from the +z side (towards +x).
                constexpr float kD = 3.14159265f / 180.0f;
                const float e = kD * (p.elev0 + (p.elev1 - p.elev0) * rnd(s.seed, uint64_t(i), 4));
                const float w = kD * (p.sweep0 + (p.sweep1 - p.sweep0) * rnd(s.seed, uint64_t(i), 5));
                venue::Vec3 z0{0, 0, 1};
                const float dz = dir[2];
                for (size_t k = 0; k < 3; ++k) z0[k] -= dir[k] * dz;
                float zl = std::sqrt(z0[0] * z0[0] + z0[1] * z0[1] + z0[2] * z0[2]);
                if (zl < 1e-4f) z0 = {1, 0, 0}, zl = 1;
                for (float& c : z0) c /= zl;
                const venue::Vec3 x0{dir[1] * z0[2] - dir[2] * z0[1], dir[2] * z0[0] - dir[0] * z0[2], dir[0] * z0[1] - dir[1] * z0[0]};
                for (size_t k = 0; k < 3; ++k) vdir[k] = dir[k] * std::cos(e) + (z0[k] * std::cos(w) + x0[k] * std::sin(w)) * std::sin(e);
            }
            const float speed = p.speedMin + (p.speedMax - p.speedMin) * rnd(s.seed, uint64_t(i), 6);
            const float at = float(a);
            // The particle's place and velocity at age `at` (the ribbons walk back through it).
            auto place = [&](const float at, venue::Vec3& pos, venue::Vec3& vel) {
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
                    float v = float((p.color >> (24 - 8 * k)) & 0xFF) * col[k] * (k < 3 ? lit[k] : 1.0f);
                    if (b.glow) {
                        // Card 256: rgb the emitter colour (x the keys' rgb), alpha the keys' fade alone
                        // (0 -> 255 -> 255 -> 0; trace 8: 0x34, 0x62, 0xAE, 0xFF).
                        v = k < 3 ? float((p.color >> (24 - 8 * k)) & 0xFF) * col[k] : 255.0f * col[3];
                    } else if (b.vcol && p.softEdge > 0) {
                        // Card 58c (BackFog, CrowdFog: the soft-edged puffs): the vertex alpha is the
                        // particlecolor fade alone (0x00 .. 0xFF), the emitter colour's alpha is not in it,
                        // and the rgb is not x the fade [spec round 3, 3].
                        if (k == 3) v = 255.0f * col[3];
                    } else if (b.vcol) {
                        // Card 66 (LowFog, no soft edge): the vertex alpha peaks at the emitter's alpha (0x5D:
                        // colour alpha x the fade) and the rgb is grey, 2..58 (mean ~23) [spec gd07_goth_frame
                        // card 65, 3]: the emitter's rgb x the fade x the light's luminance [I: grey, and x the
                        // fade, from the trace's range; the CPU rule was not read].
                        if (k < 3) {
                            const float luma = p.lit && lightAt ? 0.299f * lit[0] + 0.587f * lit[1] + 0.114f * lit[2] : 1.0f;
                            v = float((p.color >> (24 - 8 * k)) & 0xFF) * col[k] * col[3] * luma;
                        }
                    }
                    c8[k] = constColour && k < 3 ? uint8_t(255) : uint8_t(std::clamp(v, 0.0f, 255.0f));
                }
                // Development aid (card 62): GD07_HAZE_LOG=1, each system's first live particle's vertex colour, ~every 2 s.
                if (static const bool hz = std::getenv("GD07_HAZE_LOG") != nullptr; hz) {
                    static uint64_t lastT = 0;
                    static const System* logged = nullptr;
                    const uint64_t now = SDL_GetTicks();
                    if (now - lastT > 2000) lastT = now, logged = nullptr;
                    if (now - lastT < 20 && logged != &s && (logged == nullptr || &s > logged)) {
                        logged = &s;
                        SDL_Log("haze: %s blend %d burn %.2f lit %d light (%.3f %.3f %.3f) colour %08x tl %.2f vtx %02x%02x%02x%02x soft %.2f",
                                qbkey::names().get(p.texture).c_str(), p.blend, double(p.burn), int(p.lit), double(lit[0]), double(lit[1]), double(lit[2]),
                                p.color, double(tl), c8[0], c8[1], c8[2], c8[3], double(p.softEdge));
                    }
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
        // Development aid (card 66): GD07_LOWFOG_LOG=1, the LowFog-type draw (`blend`, no soft edge) next to the
        // spec's trace values (401-454 particles, y -1.43..0.86, vertex alpha peak 0x5D, rgb 2..58 mean ~23), ~every 2 s.
        if (static const bool lg = SDL_getenv("GD07_LOWFOG_LOG") != nullptr; lg && b.vcol && p.softEdge <= 0 && b.count) {
            static uint64_t last = 0;
            if (const uint64_t now = SDL_GetTicks(); now - last > 2000) {
                last = now;
                double sum = 0, n = 0;
                int mn = 255, mx = 0, amx = 0;
                float y0 = 1e9f, y1 = -1e9f;
                for (size_t k = b.first; k < verts.size(); ++k) {
                    const PVtx& q = verts[k];
                    if (q.col[3] == 0) continue;
                    sum += q.col[0], n += 1, mn = std::min<int>(mn, q.col[0]), mx = std::max<int>(mx, q.col[0]), amx = std::max<int>(amx, q.col[3]);
                    y0 = std::min(y0, q.pos[1]), y1 = std::max(y1, q.pos[1]);
                }
                SDL_Log("lowfog: %.0f ms %zu particles (%d visible verts), y %.2f..%.2f, alpha max %02x, rgb %d..%d mean %.1f, lowres %d", ms, b.count / 6, int(n),
                        double(y0), double(y1), amx, mn, mx, n > 0 ? sum / n : 0.0, int(b.lowres));
            }
        }
        // Development aid (#258): GD07_INTRO_RAY_LOG=1, each drawn system's quads (startNodes' only).
        if (static const bool il = SDL_getenv("GD07_INTRO_RAY_LOG") != nullptr; il && !vm_ && b.count) {
            int amx = 0;
            for (size_t k = b.first; k < verts.size(); ++k) amx = std::max<int>(amx, verts[k].col[3]);
            SDL_Log("intro fx draw: %.0f ms%s %s: %zu quads, alpha max %02x, blend %d burn %.2f soft %.2f", ms, bloomOnly ? " (glow)" : "",
                    qbkey::names().get(p.texture).c_str(), b.count / 6, amx, b.blend, double(b.burn), double(b.softEdge));
        }
        if (b.count) batches.push_back(b);
    }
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
    // A batch into the bound target; low: the 320x180 buffer (no depth buffer of its own: a test against
    // the max-downsampled scene depth in the shader).
    auto drawBatch = [&](const Batch& b, bool low) {
        struct {
            float vp[16];
            float params[4];
            float soft[4];
            float clip[4];
            float color[4];
        } u{};
        std::memcpy(u.vp, vp.m, sizeof u.vp);
        u.params[0] = b.alphaCut, u.params[1] = b.burn, u.params[2] = b.blend == 5 ? 1.0f : 0.0f;
        u.params[3] = (b.vcol || b.glow) ? 2.0f : b.premul ? 1.0f : 0.0f;
        std::memcpy(u.color, b.C, sizeof u.color);
        // GD07_SOFT_DEPTH_LEGACY=1: the depth copy read unmirrored (before GD10-066).
        static const bool softLegacy = SDL_getenv("GD07_SOFT_DEPTH_LEGACY") != nullptr;
        static const bool noSoft = SDL_getenv("GD07_NO_SOFT_EDGE") != nullptr;  // development aid: the particles without their fade
        if (sceneDepth && depthW > 0 && depthH > 0 && b.softEdge > 0 && (!noSoft || low)) {
            u.soft[0] = b.softEdge, u.soft[3] = softLegacy ? 0.0f : 1.0f;
            u.soft[1] = 1.0f / float(low ? kLowW : depthW), u.soft[2] = 1.0f / float(low ? kLowH : depthH);
        } else if (sceneDepth && low && (b.vcol || b.glow) && !SDL_getenv("GD07_SMOKE_NO_LOWTEST")) {  // env: development aid
            // The 320x180 buffer's depth test against the max-downsampled scene depth [spec round 3, 5].
            u.soft[0] = -1, u.soft[3] = softLegacy ? 0.0f : 1.0f;
            u.soft[1] = 1.0f / float(kLowW), u.soft[2] = 1.0f / float(kLowH);
        }
        u.clip[0] = 0.05f, u.clip[1] = 4000.0f;
        c.textures[1] = sceneDepth ? sceneDepth : white_;
        c.samplers[1] = {gfx::Filter::Nearest, gfx::Wrap::Clamp, 0};
        c.uniforms[0] = {&u, sizeof u, 0};
        auto it = textures_.find(b.texture);
        c.textures[0] = it != textures_.end() ? it->second : white_;
        // Card 64: each particle texture drawn with the white fallback (not in global.pak nor the venue's pak), once.
        if (it == textures_.end() && b.texture) {
            static std::unordered_set<uint32_t> told;
            if (told.insert(b.texture).second)
                SDL_Log("particles: texture %s missing, drawn white (%s)", qbkey::names().get(b.texture).c_str(), v_ ? v_->zone.c_str() : "?");
        }
        // The material blend table (823DC180) by the system's blendmode; burn:
        // mode 9, ONE / ONE_MINUS_SRC_ALPHA [C].
        c.state.blend = true, c.state.op = gfx::BlendOp::Add;
        c.state.depthTest = !low;
        // The 320x180 buffer keeps its alpha: the composite blends by it (SRC_ALPHA) [spec round 2, 5]
        // (PipelineState's alphaWrite default is false: the buffer's alpha would stay 0).
        c.state.alphaWrite = low;
        using F = gfx::BlendFactor;
        if (b.burn > 0 || b.premul || b.vcol) c.state.src = F::One, c.state.dst = F::InvSrcAlpha;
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
    };
    bool anyLow = false;
    for (const Batch& b : batches) {
        if (b.lowres) anyLow = true;
        else drawBatch(b, false);
    }
    // glowPass: card 256 round 2 [spec gd07_light_flicker_glow, glow buffer]: the candle glows in their
    // own 320x180 buffer (cleared to 0, after the smoke's composite; the same targets reused), the
    // same blur, composited ONE + ONE: the glow only adds light, its alpha occludes nothing.
    auto lowPass = [&](const bool glowPass) {
        // Card 58, the 320x180 pass [spec gd07_goth_frame round 2, 3-5]: those emitters drawn into a
        // cleared 320x180 8888 buffer, blurred 7 taps across then down, and blended onto the scene
        // with SRC_ALPHA, 1 - SRC_ALPHA (the buffer's rgb is premultiplied: colour x alpha again).
        const gfx::TargetId prev = d.currentTarget();
        int vx, vy, vw, vh;
        d.currentViewport(vx, vy, vw, vh);
        const float zero[4] = {0, 0, 0, 0};
        d.setTarget(lowA_);
        d.setViewport(0, 0, kLowW, kLowH);
        d.clear(zero, false);
        for (const Batch& b : batches)
            if (b.lowres && b.glow == glowPass) drawBatch(b, true);
        // 7 taps: offsets 0, +-1.3, +-3.1, +-5.1 texels; weights 0.2821, 0.3235, 0.0349, 0.0006.
        auto blur = [&](gfx::TargetId from, gfx::TargetId to, float dx, float dy) {
            d.setTarget(to);
            d.setViewport(0, 0, kLowW, kLowH);
            struct { float dir[4]; } bu{{dx / float(kLowW), dy / float(kLowH), 0, 0}};
            gfx::DrawCall q;
            q.program = blurProg_;
            q.layout = &layout;
            q.vertices = quadVb_;
            q.state.blend = false, q.state.depthTest = false, q.state.depthWrite = false;
            q.state.alphaWrite = true;
            q.textures[0] = d.targetTexture(from);
            q.samplers[0] = {gfx::Filter::Linear, gfx::Wrap::Clamp, 0};
            q.uniforms[0] = {&bu, sizeof bu, 0};
            q.first = 0, q.count = 6;
            d.draw(q);
        };
        blur(lowA_, lowB_, 1, 0);
        blur(lowB_, lowA_, 0, 1);
        d.setTarget(prev);
        d.setViewport(vx, vy, vw, vh);
        struct { float dir[4]; } bu{{0, 0, 1, 0}};  // z 1: one fetch, the texel as it is
        gfx::DrawCall q;
        q.program = blurProg_;
        q.layout = &layout;
        q.vertices = quadVb_;
        q.state.blend = true, q.state.src = gfx::BlendFactor::SrcAlpha, q.state.dst = gfx::BlendFactor::InvSrcAlpha;
        if (glowPass) q.state.src = gfx::BlendFactor::One, q.state.dst = gfx::BlendFactor::One;
        if (SDL_getenv("GD07_SMOKE_LOWDEBUG")) q.state.src = gfx::BlendFactor::One, q.state.dst = gfx::BlendFactor::Zero;  // development aid: the buffer alone
        q.state.depthTest = false, q.state.depthWrite = false;
        q.textures[0] = d.targetTexture(lowA_);
        q.samplers[0] = {gfx::Filter::Linear, gfx::Wrap::Clamp, 0};
        q.uniforms[0] = {&bu, sizeof bu, 0};
        q.first = 0, q.count = 6;
        d.draw(q);
    };
    if (anyLow && lowResReady()) {
        bool smoke = false, glow = false;
        for (const Batch& b : batches)
            if (b.lowres) (b.glow ? glow : smoke) = true;
        if (smoke) lowPass(false);
        if (glow) lowPass(true);
    }
}

// The 320x180 smoke pass's buffers, its program and its quad, made once (false: unavailable, then
// those emitters are not drawn).
bool Particles::lowResReady() {
    if (lowFailed_) return false;
    if (blurProg_ && lowA_ && lowB_ && quadVb_) return true;
    gfx::RenderDevice& d = *dev_;
    std::string err;
    gfx::ProgramDesc pd;
    pd.name = "particles_lowres";
    pd.vertex = R"(
layout(location = 0) in vec3 aPos;
layout(location = 3) in vec2 aUv;
out vec2 vUv;
void main() {
    vUv = aUv;
    gl_Position = vec4(aPos.xy, 0.0, 1.0);
}
)";
    pd.fragment = R"(
in vec2 vUv;
layout(std140) uniform GdSmokeBlur { vec4 uDir; };
uniform sampler2D sTex;
out vec4 fragColor;
void main() {
    if (uDir.z > 0.0) {
        fragColor = texture(sTex, vUv);
        return;
    }
    vec2 d = uDir.xy;
    vec4 c = texture(sTex, vUv) * 0.2821;
    c += (texture(sTex, vUv - d * 1.3) + texture(sTex, vUv + d * 1.3)) * 0.3235;
    c += (texture(sTex, vUv - d * 3.1) + texture(sTex, vUv + d * 3.1)) * 0.0349;
    c += (texture(sTex, vUv - d * 5.1) + texture(sTex, vUv + d * 5.1)) * 0.0006;
    fragColor = c;
}
)";
    pd.uniformBlocks = {"GdSmokeBlur"};
    pd.samplers = {"sTex"};
    if (!blurProg_) blurProg_ = d.createProgram(pd, err);
    gfx::TargetDesc td;
    td.width = kLowW, td.height = kLowH;
    if (!lowA_) lowA_ = d.createTarget(td, err);
    if (!lowB_) lowB_ = d.createTarget(td, err);
    if (!quadVb_) {
        // Clip (-1, -1) at uv (0, 0): the buffer is read as it was written.
        PVtx q[6] = {};
        const float xy[6][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
        for (int i = 0; i < 6; ++i) {
            q[i].pos[0] = xy[i][0], q[i].pos[1] = xy[i][1];
            q[i].uv[0] = 0.5f * xy[i][0] + 0.5f, q[i].uv[1] = 0.5f * xy[i][1] + 0.5f;
        }
        quadVb_ = d.createBuffer(gfx::BufferKind::Vertex, sizeof q, q, false);
    }
    if (!blurProg_ || !lowA_ || !lowB_ || !quadVb_) {
        SDL_Log("particles: the 320x180 smoke pass is off: %s", err.c_str());
        lowFailed_ = true;
        return false;
    }
    return true;
}
