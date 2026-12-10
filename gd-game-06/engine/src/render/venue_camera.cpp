// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/venue_camera.h"
#include <SDL3/SDL_log.h>
#include <cstdlib>

#include <algorithm>
#include <cmath>
#include <string>
#include <limits>

#include "data/qbkey.h"
#include "script/globals.h"

namespace venue {
namespace {

constexpr uint32_t K(const char* s) { return qbkey::key(s); }
constexpr double kNever = std::numeric_limits<double>::infinity();

const qb::Struct* structOf(const qb::Value* v) { return v && v->type == qb::Type::Struct ? v->st.get() : nullptr; }
uint32_t keyOf(const qb::Value* v) { return v && (v->type == qb::Type::Key || v->type == qb::Type::KeyPtr) ? v->key : 0; }
bool hasFlag(const qb::Struct* st, uint32_t flag) {
    if (!st) return false;
    for (const qb::Item& it : st->items)
        if (it.name == 0 && it.value.type == qb::Type::Key && it.value.key == flag) return true;
    return false;
}
// An entry's field, looked up on the entry and then in its params
// (StartCallback reads Type and name that way) [C script CameraCuts_StartCallback].
const qb::Value* entryField(const qb::Struct* e, uint32_t name) {
    if (!e) return nullptr;
    if (const qb::Value* v = e->find(name)) return v;
    return structOf(e->find(K("params"))) ? structOf(e->find(K("params")))->find(name) : nullptr;
}

float smooth(float s) { return s * s * (3 - 2 * s); }  // camera movers' default motion (stage.md 2.5)
// A camera morph's curve by its `motion` (stage.md 2.5): ease_in t^2,
// ease_out 2t - t^2, linear t, else (smooth, none, gentle) 3t^2 - 2t^3.
float motionCurve(uint32_t motion, float t) {
    if (motion == qbkey::key("ease_in")) return t * t;
    if (motion == qbkey::key("ease_out")) return 2 * t - t * t;
    if (motion == qbkey::key("linear")) return t;
    return smooth(t);
}

Quat slerp(Quat a, Quat b, float t) {
    float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
    if (d < 0) {
        for (float& x : b) x = -x;
        d = -d;
    }
    Quat r;
    if (d > 0.9995f) {
        for (size_t i = 0; i < 4; ++i) r[i] = a[i] + (b[i] - a[i]) * t;
    } else {
        const float th = std::acos(d), s = std::sin(th);
        const float wa = std::sin((1 - t) * th) / s, wb = std::sin(t * th) / s;
        for (size_t i = 0; i < 4; ++i) r[i] = a[i] * wa + b[i] * wb;
    }
    const float l = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2] + r[3] * r[3]);
    for (float& x : r) x /= l;
    return r;
}

Vec3 lerp(const Vec3& a, const Vec3& b, float t) { return {a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t}; }

CamPose blend(const CamPose& a, const CamPose& b, float t) {
    return {lerp(a.pos, b.pos, t), slerp(a.rot, b.rot, t), a.fov + (b.fov - a.fov) * t};
}

Quat yRot(float a) { return {0, std::sin(a * 0.5f), 0, std::cos(a * 0.5f)}; }

}  // namespace

const qb::Value* CameraDirector::global(uint32_t name) const {
    if (const qb::Value* v = v_->find(name)) return v;
    const qb::Value* g = g_->find(name);
    return g && g->type == qb::Type::KeyPtr ? g_->resolve(*g) : g;
}

void CameraDirector::init(const Venue& v, const Globals& g, const Chart& chart, uint32_t seed, double leadInMs, double startMs) {
    v_ = &v, g_ = &g;
    notes_ = chart.cameras;
    std::stable_sort(notes_.begin(), notes_.end(), [](const ChartEvent& a, const ChartEvent& b) { return a.time < b.time; });
    for (const ChartEvent& e : chart.lightshow)
        if (e.note == 58) downbeats_.push_back(e.time);
    std::sort(downbeats_.begin(), downbeats_.end());
    (void)seed;
    own_.seed(ScriptRandom::kStartSeed);
    {
        const qb::Value* np = g.find(K("current_num_players"));
        twoPlayers_ = np && np->number() == 2;
        // do_starpower_camera returns in a one-player song whose song struct
        // names a band other than default_band (stage.md 2.7) [C script].
        uint32_t band = 0;
        if (const qb::Value* props = g.find(K("gh3_songlist_props")); props && props->type == qb::Type::Struct && props->st)
            if (const qb::Value* ss = g.field(*props->st, qbkey::key(chart.song)); ss && ss->type == qb::Type::Struct && ss->st)
                band = keyOf(ss->st->find(K("band")));
        noSpCamera_ = !twoPlayers_ && band && band != K("default_band");
    }
    // The guitarist's target node in a one-player song: <zone>_TRG_Waypoint_Guitarist_Start
    // [C script get_start_node_id: '%s_TRG_Waypoint_%a_start', character "guitarist"].
    targetNode_ = v.key("_TRG_Waypoint_Guitarist_Start");
    // create_cameracuts (start_gem_scroller), then the transition's
    // Transition_CameraCut at its time 0: prefix cameras_fastintro (the
    // 3 s fast intro) or cameras_intro (8 s), length = the transition's time
    // [C scripts start_gem_scroller, Common_FastIntro_Transition].
    now_ = startMs - leadInMs;
    prefix_ = "cameras";
    setDefaultCuts();
    qb::Struct p;
    qb::Value s;
    s.type = qb::Type::String;
    s.str = !introPrefix_.empty() ? introPrefix_ : leadInMs > 3000.5 ? "cameras_intro" : "cameras_fastintro";
    p.items.push_back({K("prefix"), s});
    qb::Value cn;
    cn.type = qb::Type::Key;
    cn.key = K("changenow");
    p.items.push_back({0, cn});
    setArrayPrefix(&p, int(leadInMs));
    transitionEnd_ = startMs;
    // The first shot's draws come from generator A in script order on the
    // main thread, not from a preload worker: started on the first update.
    firstShot_ = true;
}

uint32_t CameraDirector::random(uint32_t n) {
    // GetRandomValue / random_range with whole numbers: one generator A draw in [0, n - 1] (stage.md 2.2).
    ScriptRandom& r = sharedGen ? *sharedGen : own_;
    return n ? uint32_t(r.draw(int32_t(n))) : 0;
}

uint32_t CameraDirector::findArray(const std::string& prefix, const char* perf) const {
    // The first that exists of <z>_<p>_<perf>_2p, <z>_<p>_2p (two players),
    // <z>_<p>_<perf>, <z>_<p>, default_<p>_<perf>, default_<p> (stage.md 2.4) [C].
    std::vector<std::string> names;
    if (twoPlayers_) names = {v_->zone + "_" + prefix + "_" + perf + "_2p", v_->zone + "_" + prefix + "_2p"};
    for (const std::string& n : {v_->zone + "_" + prefix + "_" + perf, v_->zone + "_" + prefix, "default_" + prefix + "_" + perf,
                                 "default_" + prefix})
        names.push_back(n);
    for (const std::string& n : names) {
        const qb::Value* a = global(qbkey::key(n));
        if (a && a->type == qb::Type::Array) return qbkey::key(n);
    }
    return 0;
}

void CameraDirector::setDefaultCuts() {
    if (uint32_t a = findArray(prefix_, "good")) goodArray_ = a;
    if (uint32_t a = findArray(prefix_, "normal")) normalArray_ = a;
    if (uint32_t a = findArray(prefix_, "poor")) poorArray_ = a;
}

void CameraDirector::setArrayPrefix(const qb::Struct* params, int length) {
    // CameraCuts_SetArrayPrefix {prefix='cameras' Type=none name=none length=0} [C].
    std::string prefix = "cameras";
    uint32_t type = 0, name = 0;
    if (params) {
        if (const qb::Value* p = params->find(K("prefix")); p && p->type == qb::Type::String) prefix = p->str;
        type = keyOf(params->find(K("type")));
        name = keyOf(params->find(K("name")));
        if (hasFlag(params, K("selectguitartype"))) type = K("normal");  // no Demonik guitar here
    }
    if (type == K("none")) type = 0;
    if (name == K("none")) name = 0;
    prefix_ = prefix;
    forceType_ = type;
    nextName_ = name;
    setDefaultCuts();
    if (const qb::Value* ct = params ? params->find(K("changetime")) : nullptr) forceChange_ = ct->number();
    if (hasFlag(params, K("changenow"))) {
        if (length > 200) nextTimeMs_ = length;
        enabled_ = true, changeNow_ = true;
    }
}

void CameraDirector::applyNote(const ChartEvent& e) {
    // cameracuts_iterator: GetNoteMapping section=cameras (CameraCuts_NoteMapping),
    // then the mapped script with its params and the note's length [C].
    const qb::Value* map = global(K("CameraCuts_NoteMapping"));
    if (!map || map->type != qb::Type::Array || !map->arr) return;
    for (const qb::Value& m : map->arr->values) {
        const qb::Struct* st = structOf(&m);
        if (!st) continue;
        const qb::Value* note = st->find(K("midinote"));
        if (!note || int(note->number()) != e.note) continue;
        const uint32_t scr = keyOf(st->find(K("scr")));
        const qb::Struct* params = structOf(st->find(K("params")));
        if (!allowNotes_) return;  // cameracuts_iterator skips the scripts [C]
        if (scr == K("CameraCuts_EnableChangeCam")) {
            enabled_ = params && keyOf(params->find(K("enable"))) == K("true");
            changeNow_ = true;
        } else if (scr == K("CameraCuts_SetArrayPrefix")) {
            setArrayPrefix(params, e.length);
        }
        return;
    }
}

double CameraDirector::calcTime(double t) {
    // CameraCuts_CalcTime: NextTime (a note's length) or 3..8 s rounded up to
    // the next downbeat (lightshow note 58) [C].
    if (nextTimeMs_ > 0) {
        const double s = nextTimeMs_ / 1000.0;
        nextTimeMs_ = 0;
        return s;
    }
    // random_range (3, 8): whole seconds, 3 to 8 (stage.md 2.2, 2.5).
    const double r = 3.0 + double(random(6));
    double end = t + r * 1000.0;
    for (size_t i = downbeatAt_; i < downbeats_.size(); ++i)
        if (double(downbeats_[i]) > end) {
            downbeatAt_ = i;
            end = downbeats_[i];
            break;
        }
    return (end - t) / 1000.0;
}

CameraDirector::Keyed CameraDirector::readCam(const qb::Struct* st) const {
    Keyed k;
    if (!st) return k;
    const qb::Value* pos = st->find(K("pos"));
    const qb::Value* q = st->find(K("quat"));
    if (!pos || pos->type != qb::Type::Vector || !q || q->type != qb::Type::Vector) return k;
    k.pos = {pos->f[0], pos->f[1], pos->f[2]};
    // Quat: x, y, z; w = sqrt(1 - clamp(x^2 + y^2 + z^2, 0, 1)) >= 0 (stage.md 2.5).
    const float s2 = std::clamp(q->f[0] * q->f[0] + q->f[1] * q->f[1] + q->f[2] * q->f[2], 0.0f, 1.0f);
    k.rot = {q->f[0], q->f[1], q->f[2], std::sqrt(1.0f - s2)};
    if (const qb::Value* f = st->find(K("fov"))) k.fov = f->number();
    k.lockTo = keyOf(st->find(K("lockto")));
    if (k.lockTo == K("world")) k.lockTo = 0;
    k.lookat = keyOf(st->find(K("lookat")));
    k.lookatBone = keyOf(st->find(K("lookatbone")));
    if (const qb::Value* so = st->find(K("screenoffset")); so && (so->type == qb::Type::Pair || so->type == qb::Type::Vector))
        k.screenOffset[0] = so->f[0], k.screenOffset[1] = so->f[1];
    k.valid = true;
    return k;
}

CamPose CameraDirector::world(const Keyed& k) const {
    CamPose p{k.pos, k.rot, k.fov};
    if (!k.lockTo) return p;
    // LockTo a band member: the member's frame, its start waypoint [I: no
    // characters yet, so no animation or bone (locktobone) on top].
    const char* wp = k.lockTo == K("Bassist")    ? "_TRG_Waypoint_Bassist_Start"
                     : k.lockTo == K("Drummer")  ? "_TRG_Waypoint_Drummer_Start"
                     : k.lockTo == K("Vocalist") ? "_TRG_Waypoint_Vocalist_Start"
                     : k.lockTo == K("Rhythm")   ? "_TRG_Waypoint_Rhythm_Start"
                     : k.lockTo == K("vocalist2") ? "_TRG_Waypoint_vocalist2_Start"
                                                 : nullptr;
    const Node* n = v_->node(wp ? v_->key(wp) : targetNode_);
    if (!n) return p;
    const Vec3 r = rotate(n->rot, k.pos);
    p.pos = {n->pos[0] + r[0], n->pos[1] + r[1], n->pos[2] + r[2]};
    p.rot = mul(n->rot, k.rot);
    return p;
}

std::vector<CameraDirector::Candidate> CameraDirector::candidates() const {
    std::vector<Candidate> out;
    const qb::Value* arr = shot_.array ? global(shot_.array) : nullptr;
    if (!arr || arr->type != qb::Type::Array || !arr->arr) return out;
    for (size_t i = 0; i < arr->arr->values.size(); ++i) {
        const qb::Struct* e = structOf(&arr->arr->values[i]);
        if (!e) continue;
        Candidate c;
        c.index = int(i);
        c.name = keyOf(entryField(e, K("name")));
        const qb::Struct* params = structOf(e->find(K("params"))) ? structOf(e->find(K("params"))) : e;
        for (const char* n : {"cam1", "cam2", "cam3", "cam4"})
            if (const Keyed k = readCam(structOf(params->find(K(n)))); k.valid) c.cams.push_back(world(k));
        if (c.cams.empty())
            if (const Keyed k = readCam(e); k.valid) c.cams.push_back(world(k));
        out.push_back(std::move(c));
    }
    return out;
}

void CameraDirector::startShot(double t) {
    // GD06_CAMLOG=1: every shot as it starts (development aid).
    static const bool camLog = std::getenv("GD06_CAMLOG") != nullptr;
    if (camLog) SDL_Log("camera: %.0f ms shot from %s (change now %d, next %.0f ms)", t, prefix_.c_str(), int(changeNow_), nextTimeMs_);
    // GA-003 frame-rate independence: capture the outgoing camera at the exact
    // (deterministic) cut time `t` before this shot resets the state. A venue
    // VM camera shot (CameraCuts_HandCamSmooth) can morph to a *named* stored
    // camera gd06 cannot resolve, so the shot gets no morph target and its
    // Ctl::Script pose holds scriptHold_. Capturing it here, by song time,
    // makes the hold identical at 60 and 240 fps (the old lastPose_ fallback
    // was the previous shot's last *rendered* frame, a frame-rate-dependent
    // song time). This capture is free of frame state and harmless for non-
    // script shots; GD06_HANDCAM_LEGACY makes pose() ignore it. pose() caches
    // into lastPose_, so save and restore it to leave the legacy fallback (the
    // previous shot's last rendered frame) exactly as it was.
    const CamPose savedLast = lastPose_;
    scriptHold_ = pose(t);
    lastPose_ = savedLast;
    changeNow_ = false;
    if (scriptRun_ && stopScript) stopScript(scriptRun_);  // the last shot's camera script ends with it
    scriptRun_ = 0, haveMorph_ = false, scriptPending_ = false;
    // CameraCuts_Performance [I: CameraCuts_Performance starts good; the crowd's
    // performance is set by C code (cameracuts_setparams), here the rock meter's band].
    // The performance used for shots is always good on this disc: nothing
    // changes CameraCuts_Performance (stage.md 2.4). GD06_CAMERA_PERF_LEGACY:
    // the rock meter's band, as before.
    static const bool perfLegacy = std::getenv("GD06_CAMERA_PERF_LEGACY") != nullptr;
    const Performance perf = perfLegacy && perf_ ? perf_->at(t) : Performance::Good;
    uint32_t arrKey = perf == Performance::Poor ? poorArray_ : perf == Performance::Good ? goodArray_ : normalArray_;
    // GD06 camera framing [GD06_CAMERA_LEGACY restores the old behaviour]: gd06
    // cannot reproduce the venue's MOCAP cinematic cameras. They are motion-
    // captured camera paths anchored to floor-level placeholder nodes
    // (<zone>_TRG_Geo_Camera_*: angles 0, sitting among the performers), which
    // gd06 has no animation for, so statically they point +z into the crowd
    // with the band out of frame -- and MOCAP is a large share (~40 %) of a
    // song's cuts. Substitute the venue's own working guitarist / singer close-
    // ups, alternating, to match the real director's strong bias toward tight
    // single-performer close-ups (refcaps/gd06/OBSERVATIONS.md sec. 1).
    static const bool camLegacy = std::getenv("GD06_CAMERA_LEGACY") != nullptr;
    if (!camLegacy && prefix_ == "cameras_mocap") {
        const char* pb = perf == Performance::Poor ? "poor" : perf == Performance::Good ? "good" : "normal";
        if (uint32_t a = findArray(random(2) ? "cameras_singer" : "cameras_guitarist", pb)) arrKey = a;
    }
    const qb::Value* arr = arrKey ? global(arrKey) : nullptr;
    shot_ = Shot{};
    shot_.start = t;
    shot_.array = arrKey;
    ++cuts_;
    keys_.clear();
    ctl_ = Ctl::Static;
    zoomFov_ = 0, orbitRad_ = 0, handCam_ = false, handScale_ = 1, orbit1_ = orbit2_ = true;
    calcAt_ = t;
    if (!arr || arr->type != qb::Type::Array || !arr->arr || arr->arr->values.empty()) {
        camTime_ = calcTime(t);
        shot_.end = changeTime_ = t + camTime_ * 1000.0;
        history_.push_back(shot_);
        return;
    }
    const auto& vals = arr->arr->values;
    // CameraCut_GetArraySize / CameraCut_GetCameraIndex: the entries named
    // NextName, or of type ForceType, or not of the last type; entries with
    // includenodes only when the guitarist's target node is listed [I: the
    // C functions' filter, from their parameters and the data].
    std::vector<int> pick;
    for (size_t i = 0; i < vals.size(); ++i) {
        const qb::Struct* e = structOf(&vals[i]);
        if (!e) continue;
        const uint32_t type = keyOf(entryField(e, K("type"))), name = keyOf(entryField(e, K("name")));
        if (nextName_) {
            if (name != nextName_) continue;
        } else if (forceType_) {
            if (type != forceType_) continue;
        } else if (lastType_ && type == lastType_) {
            continue;
        }
        if (const qb::Value* inc = entryField(e, K("includenodes")); inc && inc->type == qb::Type::Array && inc->arr) {
            bool found = false;
            for (const qb::Value& n : inc->arr->values) found = found || n.key == targetNode_;
            if (!found) continue;
        }
        if (const qb::Value* exc = entryField(e, K("excludenodes")); exc && exc->type == qb::Type::Array && exc->arr) {
            bool found = false;
            for (const qb::Value& n : exc->arr->values) found = found || n.key == targetNode_;
            if (found) continue;
        }
        // includeobjects: kept if one listed object exists; excludeobjects:
        // dropped if one exists (the "with / without singer" copies) (stage.md 2.4).
        auto exists = [&](const qb::Value* list) {
            if (!list || list->type != qb::Type::Array || !list->arr) return false;
            for (const qb::Value& o : list->arr->values)
                if (std::find(objects_.begin(), objects_.end(), o.key) != objects_.end()) return true;
            return false;
        };
        if (const qb::Value* io = entryField(e, K("includeobjects")); io && !exists(io)) continue;
        if (const qb::Value* eo = entryField(e, K("excludeobjects")); eo && exists(eo)) continue;
        pick.push_back(int(i));
    }
    const int index = pick.empty() ? 0 : pick[random(uint32_t(pick.size()))];
    const qb::Struct* e = structOf(&vals[size_t(index)]);
    shot_.index = index;
    lastType_ = keyOf(entryField(e, K("type")));
    shot_.type = lastType_;
    shot_.name = keyOf(entryField(e, K("name")));
    const uint32_t script = keyOf(e ? e->find(K("controlscript")) : nullptr);
    const qb::Struct* params = e && structOf(e->find(K("params"))) ? structOf(e->find(K("params"))) : e;
    shot_.script = script;
    // CameraCuts_StartCallback: the dof of the entry's params, else of the
    // entry; none: DOF_Off_TOD_Manager [C].
    {
        const qb::Value* d = params ? params->find(K("dof")) : nullptr;
        if (!d && e) d = e->find(K("dof"));
        shot_.dof = keyOf(d);
        if (camLog) SDL_Log("camera: entry %d, dof %08x", index, shot_.dof);
    }
    auto cam = [&](const char* n) { return readCam(params ? structOf(params->find(K(n))) : nullptr); };
    if (!script || script == K("CameraCuts_StaticCamControl")) {
        keys_.push_back(readCam(e));
    } else if (script == K("CameraCuts_TwoCam") || script == K("CameraCuts_SpecialStepMove")) {
        ctl_ = Ctl::TwoCam;
        keys_ = {cam("cam1"), cam("cam2")};
        // UseHandCam or UseHandCamSmooth (97 of z_Nipmuc's shots): the
        // smooth shake is 0.05 / -0.08 against 0.24 / -0.384 (stage.md 2.5).
        handCam_ = hasFlag(params, K("UseHandCam")) || hasFlag(params, K("UseHandCamSmooth"));
        if (!hasFlag(params, K("UseHandCam")) && handCam_) handScale_ = 0.05f / 0.24f;
    } else if (script == K("CameraCuts_HandCam")) {
        ctl_ = Ctl::HandCam;
        keys_.push_back(readCam(params));
        handCam_ = true;
    } else if (script == K("CameraCuts_HandCamZoom2")) {
        ctl_ = Ctl::HandCamZoom2;
        keys_.push_back(readCam(params));
        handCam_ = true;
        calcAt_ = t + (2.0 + 0.6 + 0.1 + 0.25 + 0.03 + 0.3) * 1000.0;  // its morphs and waits before CalcTime [C]
    } else if (script == K("CameraCuts_QuickZoom")) {
        ctl_ = Ctl::QuickZoom;
        keys_ = {cam("cam1"), cam("cam2")};
        handCam_ = true;
        calcAt_ = t + 2750.0;
    } else if (script == K("CameraCuts_Pan")) {
        ctl_ = Ctl::Pan;
        keys_ = {cam("cam1"), cam("cam2")};
        handCam_ = true;
        calcAt_ = t + 3000.0;
    } else if (script == K("CameraCuts_Orbit")) {
        ctl_ = Ctl::Orbit;
        keys_.push_back(readCam(params));
    } else if (script == K("CameraCuts_OrbitAndMorphTwoCam")) {
        ctl_ = Ctl::OrbitMorph;
        keys_ = {cam("cam1"), cam("cam2")};
        orbit1_ = !hasFlag(params, K("DisableOrbit1"));
        orbit2_ = !hasFlag(params, K("DisableOrbit2"));
    } else if (script == K("CameraCuts_ThreePos") || script == K("CameraCuts_FourPos") || script == K("CameraCuts_SplineMorph")) {
        ctl_ = Ctl::Spline;
        if (const qb::Value* kf = params ? params->find(K("keyframes")) : nullptr; kf && kf->type == qb::Type::Array && kf->arr)
            for (const qb::Value& k : kf->arr->values) keys_.push_back(readCam(structOf(&k)));
        else
            keys_ = {cam("cam1"), cam("cam2"), cam("Cam3"), cam("Cam4")};
    } else if (script && startScript && (scriptRun_ = startScript(script, t)) != 0) {
        // A venue's own control script (the intro, encore, boss): run by
        // the zone VM, which morphs the camera (scriptMorph) [C scripts].
        ctl_ = Ctl::Script;
    } else {
        // A control script the VM does not have (yet): its first camera [I].
        scriptPending_ = script != 0;
        Keyed k = cam("cam1");
        keys_.push_back(k.valid ? k : readCam(params));
    }
    keys_.erase(std::remove_if(keys_.begin(), keys_.end(), [](const Keyed& k) { return !k.valid; }), keys_.end());
    camTime_ = calcTime(calcAt_);
    if (ctl_ == Ctl::HandCam && params) {
        // CameraCuts_HandCam: GetRandomValue 0..100 picks a slow zoom for
        // LongShot (< 25: FOV 62, > 95: 78) and mid shots (< 5: 64, > 85: 82) [C].
        const uint32_t type = keyOf(params->find(K("type")));
        if (type == K("LongShot") || type == K("mid")) {
            const uint32_t r = random(101);
            if (type == K("LongShot")) zoomFov_ = r < 25 ? 62.0f : r > 95 ? 78.0f : 0.0f;
            else zoomFov_ = r < 5 ? 64.0f : r > 85 ? 82.0f : 0.0f;
        }
    }
    if (ctl_ == Ctl::Orbit || ctl_ == Ctl::OrbitMorph) {
        const qb::Value* a = params ? params->find(K("orbitangle")) : nullptr;
        // orbitangle = 3.141 * orbitangle / 180 (the script's own pi) [C].
        orbitRad_ = a ? 3.1409998f * a->number() / 180.0f : 0.0f;
    }
    shot_.end = changeTime_ = calcAt_ + camTime_ * 1000.0;
    history_.push_back(shot_);
}

void CameraDirector::update(double ms, const PerfTimeline& perf) {
    perf_ = &perf;
    if (firstShot_) firstShot_ = false, startShot(now_);
    double changeNowAt = now_;
    for (int guard = 0; guard < 100000; ++guard) {
        const double tNote = noteAt_ < notes_.size() ? double(notes_[noteAt_].time) : kNever;
        const double tPend = pending_.empty() ? kNever : pending_.front().t;
        // CameraCuts_WaitScript: ForceChangeTime ends the shot once it has
        // lasted that long, whether changes are enabled or not [C].
        const double tForce = forceChange_ > 0 ? shot_.start + forceChange_ + 1e-3 : kNever;
        const double tTrans = transitionDone_ ? kNever : transitionEnd_;
        double tCut = !enabled_ ? kNever : changeNow_ ? std::max(changeNowAt, now_) : changeTime_;
        // A timed cut within a game frame of a camera note is the note's own
        // cut (the original runs both in the same or the next frame) [I].
        if (!changeNow_ && tNote >= tCut && tNote - tCut < 1000.0 / 60.0) tCut = kNever;
        const double t = std::min({tNote, tTrans, tCut, tPend, tForce});
        if (t > ms || t == kNever) break;
        now_ = std::max(now_, t);
        if (t == tPend) {
            const Pending pd = pending_.front();
            pending_.erase(pending_.begin());
            qb::Struct p;
            qb::Value v;
            v.type = qb::Type::String;
            if (pd.what == 0) {
                // CameraCuts_SetArrayPrefix prefix='cameras_starpower' changetime=2500 length=7000 [C].
                allowNotes_ = false;
                v.str = "cameras_starpower";
                p.items.push_back({K("prefix"), v});
                qb::Value ct;
                ct.type = qb::Type::Float;
                ct.f[0] = 2500;
                p.items.push_back({K("changetime"), ct});
                nextTimeMs_ = 7000;  // and length = 7000: the next shot lasts 7 s (stage.md 2.7)
            } else {
                v.str = "cameras";
                p.items.push_back({K("prefix"), v});
                allowNotes_ = true;
                spCamera_ = false;
            }
            setArrayPrefix(&p, 0);
            continue;
        }
        if (t == tForce && t <= tNote && t <= tTrans) {
            forceChange_ = 0;
            startShot(now_);
            continue;
        }
        // At the same time: the transition's end, then the note, then the cut.
        if (t == tCut && t < tNote && t < tTrans) {
            startShot(now_);
        } else if (t == tTrans) {
            // Transition_Play_Spawned at the transition's end: EndWithDefaultCamera
            // + SyncWithNoteCameras: a note camera within 2 s waits for it, else
            // CameraCuts_SetArrayPrefix prefix='cameras' changenow [C].
            transitionDone_ = true;
            const double next = noteAt_ < notes_.size() ? double(notes_[noteAt_].time) : -1;
            if (next >= 0 && next - now_ < 2000) {
                enabled_ = false, changeNow_ = true;
            } else {
                qb::Struct p;
                qb::Value cn;
                cn.type = qb::Type::Key;
                cn.key = K("changenow");
                p.items.push_back({0, cn});
                setArrayPrefix(&p, 0);
            }
            changeNowAt = now_;
        } else {
            applyNote(notes_[noteAt_++]);
            changeNowAt = now_;
        }
    }
    now_ = std::max(now_, ms);
}

void CameraDirector::outro(double ms, const std::string& prefix) {
    if (perf_) update(ms, *perf_);
    pending_.clear();
    spCamera_ = false;     // Kill_StarPower_Camera changecamera = 0
    allowNotes_ = false;   // kill_cameracuts_iterator: the song's camera notes end
    qb::Struct p;
    qb::Value v;
    v.type = qb::Type::String;
    v.str = prefix;
    p.items.push_back({K("prefix"), v});
    qb::Item now;
    now.value.type = qb::Type::Key;
    now.value.key = K("changenow");
    p.items.push_back(now);
    setArrayPrefix(&p, 0);
}

void CameraDirector::starPower(double ms, bool on) {
    if (on) {
        // do_starpower_camera: not while a walk / Star Power camera runs; one
        // game frame later the cameras_starpower prefix (notes off), 7 s later
        // back to cameras (notes on) [C].
        if (spCamera_ || noSpCamera_) return;
        spCamera_ = true;
        const double t0 = std::max(ms, now_) + 1000.0 / 60.0;
        pending_.push_back({t0, 0});
        pending_.push_back({t0 + 7000.0, 1});
        return;
    }
    // Kill_StarPower_Camera (changecamera = 1): prefix cameras, notes on [C].
    if (!spCamera_) return;
    if (perf_) update(ms, *perf_);
    pending_.clear();
    spCamera_ = false;
    allowNotes_ = true;
    qb::Struct p;
    qb::Value v;
    v.type = qb::Type::String;
    v.str = "cameras";
    p.items.push_back({K("prefix"), v});
    setArrayPrefix(&p, 0);
}

CamPose CameraDirector::pose(double ms) const {
    if (ctl_ == Ctl::Script) {
        // ccam_domorph: from the pose at the call to its target over `time` (0: at once) [C].
        // GA-003: before (or without) a resolvable morph target, hold the pose
        // captured at the cut (scriptHold_), a pure function of song time, so
        // the camera is identical at 60 and 240 fps. GD06_HANDCAM_LEGACY=1
        // restores the old frame-rate-dependent lastPose_ fallback.
        static const bool handCamLegacy = std::getenv("GD06_HANDCAM_LEGACY") != nullptr;
        if (!haveMorph_) return handCamLegacy ? lastPose_ : scriptHold_;
        const CamPose to = world(morphTo_);
        const float u = morphDur_ > 0 ? float(std::clamp((ms - morphStart_) / morphDur_, 0.0, 1.0)) : 1.0f;
        lastPose_ = u >= 1.0f ? to : blend(morphFrom_, to, motionCurve(morphMotion_, u));
        return lastPose_;
    }
    if (keys_.empty()) return {};
    const double since = (ms - shot_.start) / 1000.0;  // s since the cut
    const double span = std::max(1e-3, camTime_);
    const float s = float(std::clamp((ms - calcAt_) / 1000.0 / span, 0.0, 1.0));
    const Keyed& k0 = keys_.front();
    const Keyed& k1 = keys_.size() > 1 ? keys_[1] : k0;
    CamPose p;
    float mix = 0;  // how much of k1's lookat framing the pose has
    switch (ctl_) {
    case Ctl::Static: p = world(k0); break;
    case Ctl::TwoCam: p = blend(world(k0), world(k1), mix = smooth(s)); break;
    case Ctl::HandCam:
        p = world(k0);
        if (zoomFov_ > 0) p.fov = k0.fov + (zoomFov_ - k0.fov) * smooth(s);
        break;
    case Ctl::HandCamZoom2: {
        // FOV 50 over 0.6 s after 2 s, wait 0.1, 53 over 0.25, wait 0.03, 51 over 0.3 [C].
        p = world(k0);
        auto seg = [&](double a, double len, float from, float to) {
            return from + (to - from) * smooth(float(std::clamp((since - a) / len, 0.0, 1.0)));
        };
        if (since < 2.7) p.fov = seg(2.0, 0.6, k0.fov, 50);
        else if (since < 2.98) p.fov = seg(2.7, 0.25, 50, 53);
        else p.fov = seg(2.98, 0.3, 53, 51);
        break;
    }
    case Ctl::QuickZoom: p = blend(world(k0), world(k1), mix = smooth(float(std::clamp((since - 2.0) / 0.75, 0.0, 1.0)))); break;
    case Ctl::Pan: p = blend(world(k0), world(k1), mix = smooth(float(std::clamp((since - 2.0) / 1.0, 0.0, 1.0)))); break;
    case Ctl::Orbit:
    case Ctl::OrbitMorph: {
        // ccam_orbit axis=(0,1,0) speed=angle/camera_time about the LockTo
        // object's origin [I: the orbit's centre], from the cut on.
        const float ang = float(orbitRad_ / span * std::max(0.0, (ms - calcAt_) / 1000.0));
        auto orbit = [&](Keyed k, bool on) {
            if (!on) return k;
            const Quat q = yRot(ang);
            k.pos = rotate(q, k.pos);
            k.rot = mul(q, k.rot);
            return k;
        };
        if (ctl_ == Ctl::Orbit) p = world(orbit(k0, true));
        else p = blend(world(orbit(k0, orbit1_)), world(orbit(k1, orbit2_)), mix = smooth(s));
        break;
    }
    case Ctl::Spline: {
        // ccam_splinemorph over camera_time: Catmull-Rom through the keys [I].
        const size_t n = keys_.size();
        if (n == 1) {
            p = world(k0);
            break;
        }
        const float f = s * float(n - 1);
        const size_t i = std::min(n - 2, size_t(f));
        const float u = f - float(i);
        const CamPose a = world(keys_[i > 0 ? i - 1 : 0]), b = world(keys_[i]), c = world(keys_[i + 1]),
                      d = world(keys_[std::min(n - 1, i + 2)]);
        for (size_t j = 0; j < 3; ++j)
            p.pos[j] = 0.5f * ((2 * b.pos[j]) + (-a.pos[j] + c.pos[j]) * u + (2 * a.pos[j] - 5 * b.pos[j] + 4 * c.pos[j] - d.pos[j]) * u * u +
                               (-a.pos[j] + 3 * b.pos[j] - 3 * c.pos[j] + d.pos[j]) * u * u * u);
        p.rot = slerp(b.rot, c.rot, u);
        p.fov = b.fov + (c.fov - b.fov) * u;
        p = aim(p, keys_[i], keys_[i + 1], u, ms);
        break;
    }
    case Ctl::Script: p = world(k0); break;  // returned above (ccam_domorph); here for the compiler
    }
    if (ctl_ != Ctl::Spline && ctl_ != Ctl::Script) p = aim(p, k0, k1, mix, ms);
    if (handCam_ && !noShake) {  // Enhanced > Disable Shaky Camera: off
        // CameraCuts_SetHandCamParams: motionx / motiony, amplitude 0.034 /
        // 0.04, period base 0.013 / 0.017 per frame with multiples 1, 3, 4 [C
        // data]; applied as small yaw / pitch sways [I: the units and the sum].
        const double fr = since * 60.0;
        auto sway = [&](double base) {
            double v = 0;
            for (double m : {1.0, 3.0, 4.0}) v += std::sin(2 * 3.14159265358979 * base * m * fr) / m;
            return float(v / 1.583);
        };
        const float yaw = handScale_ * 0.034f * 0.25f * sway(0.013), pitch = handScale_ * 0.04f * 0.25f * sway(0.017);
        p.rot = mul(p.rot, mul(yRot(yaw), Quat{std::sin(pitch * 0.5f), 0, 0, std::cos(pitch * 0.5f)}));
    }
    lastPose_ = p;
    return p;
}

void CameraDirector::retryScript() {
    if (!scriptPending_ || !startScript || !shot_.script) return;
    scriptPending_ = false;
    if ((scriptRun_ = startScript(shot_.script, shot_.start)) != 0) ctl_ = Ctl::Script, keys_.clear();
}

void CameraDirector::scriptMorph(const qb::Struct& params, double ms) {
    Keyed k = readCam(&params);
    if (!k.valid) return;
    morphFrom_ = haveMorph_ ? pose(ms) : world(k);
    morphTo_ = k;
    morphStart_ = ms;
    const qb::Value* tm = params.find(K("time"));
    // duration = trunc(time x 1000) ms; the curve by `motion` (stage.md 2.5).
    morphDur_ = tm ? std::trunc(double(float(tm->number()) * 1000.0f)) : 0.0;
    const qb::Value* mo = params.find(K("motion"));
    morphMotion_ = !mo ? 0 : mo->type == qb::Type::Key || mo->type == qb::Type::KeyPtr ? mo->key : mo->type == qb::Type::String ? qbkey::key(mo->str.c_str()) : 0;
    haveMorph_ = true;
}

// stage.md 2.5 (lab: 110 shots in z_hof, z_JPPlay, z_MaxsKC fit within
// 5e-7): Y = h x, P = (h / aspect) y, h = FOV x pi / 360, float32; the
// rows become r1' = cosP r1 + sinP r2, r0' = cosY r0 + sinY sinP r1 -
// sinY cosP r2, r2' = sinY r0 - cosY sinP r1 + cosY cosP r2 (pitch about
// r0, then yaw about the new r1): in our local axes rot x Rx(P) x Ry(Y).
// So x = -1 turns forward h toward -r0, y = +1 h / aspect toward -r1.
Quat CameraDirector::applyScreenOffset(const Quat& rot, float fov, float x, float y) {
    const float h = fov * 3.14159265f / 360.0f;
    const float yaw = h * x, pitch = (h / aspect) * y;
    const Quat ry{0, std::sin(yaw * 0.5f), 0, std::cos(yaw * 0.5f)};
    const Quat rx{std::sin(pitch * 0.5f), 0, 0, std::cos(pitch * 0.5f)};
    return mul(rot, mul(rx, ry));
}

// lookat / lookatbone / screenoffset (stage.md 2.5): with an active
// look-at the camera is first aimed straight at the target (the member's
// bone), then turned by applyScreenOffset. No tan, no clamp; without a
// look-at screenoffset is ignored. I: the aim keeps the authored roll (the
// least rotation from the authored forward); the HandCam smoothing rule
// is UNKNOWN (notes V1 step 3) and not applied. lookatpos: not read yet.
CamPose CameraDirector::aim(const CamPose& p, const Keyed& k0, const Keyed& k1, float mix, double ms) const {
    if (!lookup_) return p;
    const Keyed& k = mix < 0.5f || !k1.lookat ? k0 : k1;
    if (!k.lookat || !k.lookatBone) return p;
    Vec3 target;
    if (!lookup_(k.lookat, k.lookatBone, ms, target)) return p;
    float so[2] = {k.screenOffset[0], k.screenOffset[1]};
    if (k0.lookat && k1.lookat && &k0 != &k1)
        for (int i = 0; i < 2; ++i) so[i] = k0.screenOffset[i] + (k1.screenOffset[i] - k0.screenOffset[i]) * mix;
    auto norm = [](Vec3 v) {
        const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        return l > 1e-9f ? Vec3{v[0] / l, v[1] / l, v[2] / l} : v;
    };
    // 1. Aim straight at the target: the camera's forward (local +z) onto it.
    const Vec3 a = norm(rotate(p.rot, Vec3{0, 0, 1}));
    const Vec3 b = norm(Vec3{target[0] - p.pos[0], target[1] - p.pos[1], target[2] - p.pos[2]});
    const float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    Quat aimed = p.rot;
    if (d > -0.9999f) {
        const Vec3 c{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
        Quat r{c[0], c[1], c[2], 1 + d};
        const float n = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2] + r[3] * r[3]);
        for (float& x : r) x /= n;
        aimed = mul(r, p.rot);
    }
    // 2. The screen offset turn (stage.md 2.5).
    CamPose out = p;
    out.rot = applyScreenOffset(aimed, p.fov, so[0], so[1]);
    return out;
}

}  // namespace venue
