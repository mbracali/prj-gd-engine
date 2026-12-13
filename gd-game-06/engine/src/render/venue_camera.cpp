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
    k.lockToBone = keyOf(st->find(K("locktobone")));
    k.lookat = keyOf(st->find(K("lookat")));
    k.lookatBone = keyOf(st->find(K("lookatbone")));
    if (const qb::Value* so = st->find(K("screenoffset")); so && (so->type == qb::Type::Pair || so->type == qb::Type::Vector))
        k.screenOffset[0] = so->f[0], k.screenOffset[1] = so->f[1];
    k.valid = true;
    return k;
}

CamPose CameraDirector::world(double ms, const Keyed& k) const {
    CamPose p{k.pos, k.rot, k.fov};
    if (!k.lockTo) return p;
    // LockTo a band member: the member's frame, its start waypoint (the
    // composite object stands there; its animation moves bones, not the object).
    const char* wp = k.lockTo == K("Bassist")    ? "_TRG_Waypoint_Bassist_Start"
                     : k.lockTo == K("Drummer")  ? "_TRG_Waypoint_Drummer_Start"
                     : k.lockTo == K("Vocalist") ? "_TRG_Waypoint_Vocalist_Start"
                     : k.lockTo == K("Rhythm")   ? "_TRG_Waypoint_Rhythm_Start"
                     : k.lockTo == K("vocalist2") ? "_TRG_Waypoint_vocalist2_Start"
                                                 : nullptr;
    // LockTo an animated stage object + locktobone (the MOCAP shots' camera
    // rigs, <zone>_TRG_Geo_Camera_*): the bone's frame at `ms`, pos / Quat
    // on top (all MOCAP entries: 0 / identity) (issue #196).
    CamPose base;
    if (!wp && k.lockTo != K("Guitarist") && objectLookup_ && objectLookup_(k.lockTo, k.lockToBone, ms, base)) {
        const Vec3 r = rotate(base.rot, k.pos);
        p.pos = {base.pos[0] + r[0], base.pos[1] + r[1], base.pos[2] + r[2]};
        p.rot = mul(base.rot, k.rot);
        return p;
    }
    // A venue object the lookup does not animate (no rig skeleton): its
    // node's placed frame. A missing object never gets here (hold_); the
    // guitarist (and the stand-alone tests' objects): the guitarist's
    // waypoint, as before.
    const Node* n = !wp && k.lockTo != K("Guitarist") ? v_->node(k.lockTo) : nullptr;
    if (!n) n = v_->node(wp ? v_->key(wp) : targetNode_);
    if (!n) return p;
    const Vec3 r = rotate(n->rot, k.pos);
    p.pos = {n->pos[0] + r[0], n->pos[1] + r[1], n->pos[2] + r[2]};
    p.rot = mul(n->rot, k.rot);
    return p;
}

bool CameraDirector::objectExists(uint32_t o) const {
    for (const char* m : {"Guitarist", "Bassist", "Drummer", "vocalist", "Rhythm", "vocalist2"})
        if (o == K(m)) return objects_.empty() || std::find(objects_.begin(), objects_.end(), o) != objects_.end();
    return v_->node(o) != nullptr;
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
    static const bool camLegacy = std::getenv("GD06_CAMERA_LEGACY") != nullptr;
    const qb::Value* arr = arrKey ? global(arrKey) : nullptr;
    shot_ = Shot{};
    shot_.start = t;
    shot_.array = arrKey;
    ++cuts_;
    keys_.clear();
    hold_ = false;
    ctl_ = Ctl::Static;
    zoomFov_ = 0, orbitRad_ = 0, handCam_ = false, orbit1_ = orbit2_ = true;
    handPos_ = 0.24f, handRot_ = -0.384f, driftOnly_ = false;
    driftHave_ = false, driftAt_ = -1e18;
    calcAt_ = t;
    if (!arr || arr->type != qb::Type::Array || !arr->arr || arr->arr->values.empty()) {
        camTime_ = calcTime(t);
        shot_.end = changeTime_ = t + camTime_ * 1000.0;
        history_.push_back(shot_);
        return;
    }
    auto pickIn = [&](const std::vector<qb::Value>& vals) {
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
        return pick.empty() ? 0 : pick[random(uint32_t(pick.size()))];
    };
    const std::vector<qb::Value>* valsP = &arr->arr->values;
    int index = pickIn(*valsP);
    // GD06_CAMERA_FORCE=<shot name> (development aid): that entry whenever
    // its table plays, after the normal draw.
    if (const char* force = std::getenv("GD06_CAMERA_FORCE"))
        for (size_t i = 0; i < valsP->size(); ++i)
            if (keyOf(entryField(structOf(&(*valsP)[i]), K("name"))) == qbkey::key(force)) index = int(i);
    // MOCAP shots lock to the venue's camera rigs (<zone>_TRG_Geo_Camera_*,
    // locktobone bone_camera) that the song's SpecialCamera_PlayAnim animates
    // (objectLookup_). A rig never animated sits at its placed frame; an
    // entry whose rig is not in this venue (z_MaxsKC's MOCAP02 names
    // z_Nine_Lives' rig) holds the previous camera (hold_, below)
    // (stage research r3 2.1). GD06_CAMERA_LEGACY: every MOCAP shot
    // replaced by a singer / guitarist close-up, the old way.
    if (prefix_ == "cameras_mocap") {
        if (camLegacy) {
            const uint32_t altKey = findArray(random(2) ? "cameras_singer" : "cameras_guitarist", "good");
            if (const qb::Value* alt = altKey ? global(altKey) : nullptr; alt && alt->type == qb::Type::Array && alt->arr && !alt->arr->values.empty()) {
                shot_.array = altKey;
                valsP = &alt->arr->values;
                index = pickIn(*valsP);
                if (camLog) SDL_Log("camera: MOCAP entry has no rig animation: replaced");
            }
        }
    }
    const auto& vals = *valsP;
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
        if (!hasFlag(params, K("UseHandCam")) && handCam_) handPos_ = 0.05f, handRot_ = -0.08f;
    } else if (script == K("CameraCuts_HandCam")) {
        ctl_ = Ctl::HandCam;
        keys_.push_back(readCam(params));
        handCam_ = true;
    } else if (script == K("CameraCuts_HandCamZoom2")) {
        ctl_ = Ctl::HandCamZoom2;
        keys_.push_back(readCam(params));
        handCam_ = true;
        handPos_ = 0.05f, handRot_ = -0.08f;  // stage.md R2-5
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
        driftOnly_ = true;  // CameraCuts_SetHandCamDriftOnly: no shake, drift kept (stage.md R2-5)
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
    // Each frame the original evaluates the shot's cameras; a LockTo or
    // lookat object that does not exist fails it and the camera update is
    // skipped: the previous frame's camera (position, orientation, FOV)
    // stays for the whole shot, which is still picked and timed as usual
    // [C: stage research r3 2.1]. GD06_CAMERA_HOLD_LEGACY: drawn as before.
    static const bool holdLegacy = std::getenv("GD06_CAMERA_HOLD_LEGACY") != nullptr;
    hold_ = false;
    if (!holdLegacy && ctl_ != Ctl::Script)
        for (const Keyed& k : keys_) hold_ = hold_ || (k.lockTo && !objectExists(k.lockTo)) || (k.lookat && !objectExists(k.lookat));
    if (hold_ && camLog) SDL_Log("camera: %s's object is missing: the camera holds", qbkey::names().get(shot_.name).c_str());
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
        // While zooming: 0.01 / -0.01 (stage.md 2.5, R2-5).
        if (zoomFov_ > 0) handPos_ = 0.01f, handRot_ = -0.01f;
    }
    // The shake's reset: 5 generator A draws (stage.md R2-5). UNKNOWN (open):
    // when it runs (each ccam_enablehandcam, each shot, once per camera);
    // taken as once per shot that enables the hand cam or its drift.
    if (handCam_ || driftOnly_) resetShake(t);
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
        // Camera notes whose script runs now (step(), stage.md R2-1); without
        // steps, at note - gem_offset + 2 frames.
        double tNote = kNever;
        if (!noteDue_.empty() && noteDue_.front().frames == 0) tNote = noteDue_.front().at;
        else if (!stepped_ && noteAt_ < notes_.size()) tNote = nextNoteEstimate();
        const double tNoteEst = nextNoteEstimate();
        const double tPend = pending_.empty() ? kNever : pending_.front().t;
        // CameraCuts_WaitScript: ForceChangeTime ends the shot once it has
        // lasted that long, whether changes are enabled or not [C].
        const double tForce = forceChange_ > 0 ? shot_.start + forceChange_ + 1e-3 : kNever;
        const double tTrans = transitionDone_ ? kNever : transitionEnd_;
        double tCut = !enabled_ ? kNever : changeNow_ ? std::max(changeNowAt, now_) : changeTime_;
        // A timed cut within a game frame of a camera note is the note's own
        // cut (the original runs both in the same or the next frame) [I].
        if (!changeNow_ && tNoteEst >= tCut && tNoteEst - tCut < 1000.0 / 60.0) tCut = kNever;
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
            const double next = nextNoteEstimate();
            if (next != kNever && next - now_ < 2000) {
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
            if (!noteDue_.empty() && noteDue_.front().frames == 0) {
                const size_t i = noteDue_.front().note;
                noteDue_.erase(noteDue_.begin());
                applyNote(notes_[i]);
            } else {
                applyNote(notes_[noteAt_++]);
            }
            changeNowAt = now_;
        }
    }
    now_ = std::max(now_, ms);
}

void CameraDirector::step(double ms) {
    // The camera-note iterator, once per game frame (stage.md 2.1): a note
    // is due when song time + gem_offset >= its time (-66 on the 360: 66 ms
    // late). Lab (R2-1): the frame that handles it still draws the old shot,
    // the next has no shot evaluation, the new shot is drawn on the second
    // frame after it; so the note's script runs at that frame's song time.
    stepped_ = true;
    for (NoteDue& d : noteDue_)
        if (d.frames > 0 && --d.frames == 0) d.at = ms;
    while (noteAt_ < notes_.size() && double(notes_[noteAt_].time) - gemOffsetMs_ <= ms) noteDue_.push_back({noteAt_++, 2, ms + 2 * (1000.0 / 60.0)});
}

double CameraDirector::nextNoteEstimate() const {
    // When the next camera note's script runs: its frame if known, else the
    // note's due time + 2 frames of 60 Hz.
    constexpr double kFrame = 1000.0 / 60.0;
    if (!noteDue_.empty()) return noteDue_.front().at;  // its frame, or (not yet known) handled + 2 frames of 60 Hz
    if (noteAt_ < notes_.size()) return double(notes_[noteAt_].time) - gemOffsetMs_ + 2 * kFrame;
    return kNever;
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

CamPose CameraDirector::pose(double ms, bool shake) const {
    if (hold_) return lastPose_ = scriptHold_;
    if (keys_.empty() && ctl_ != Ctl::Script) return poseRaw(ms, nullptr);
    // A script shot (the zone VM's ccam_domorph): world-locked, no look-at to
    // drift; its hand cam's shake when the script enabled it (ccam_enablehandcam).
    if (ctl_ == Ctl::Script && !(shake && handCam_ && !driftOnly_ && !noShake)) return poseRaw(ms, nullptr);
    // The look-at drift (stage.md R2-6), on a 60 Hz grid from the cut so the
    // camera is the same at any frame rate: the state at the last grid frame
    // before `ms`, then one more slerp to `ms`.
    bool looked = false;
    CamPose p = poseRaw(ms, ctl_ == Ctl::Script ? nullptr : &looked);
    const bool drift = (handCam_ || driftOnly_) && looked;
    if (drift) {
        constexpr double kFrame = 1000.0 / 60.0;
        const double n = std::floor((ms - shot_.start) / kFrame + 1e-6);
        const double tick = shot_.start + n * kFrame;
        const bool onTick = ms - tick < 1e-6;
        const double last = onTick ? tick - kFrame : tick;  // the previous frame's time
        if (!driftHave_ || driftAt_ > last + 1e-6) {
            // From the cut: its first frame has no drift.
            driftHave_ = true;
            driftAt_ = shot_.start;
            past_ = true;
            driftRot_ = poseRaw(shot_.start, nullptr).rot;
            past_ = false;
        }
        while (driftAt_ + kFrame <= last + 1e-6) {
            driftAt_ += kFrame;
            past_ = true;
            const CamPose q = poseRaw(driftAt_, nullptr);
            past_ = false;
            driftRot_ = driftTurn(driftRot_, q.rot, q.fov, driftAt_);
        }
        if (ms - shot_.start > 1e-6) p.rot = driftTurn(driftRot_, p.rot, p.fov, ms);
    }
    if (shake && handCam_ && !driftOnly_ && !noShake) {  // Enhanced > Disable Shaky Camera: off
        // The hand-held shake (stage.md R2-5), after the shot's camera.
        const float mx = shakeValue(0, ms), my = shakeValue(1, ms), ap = shakeValue(2, ms), ar = shakeValue(3, ms);
        // zoomstabilitymap: 1.3 at FOV <= 30, 0.7 at >= 100, linear between.
        const float k = p.fov <= 30 ? 1.3f : p.fov >= 100 ? 0.7f : 1.3f + (p.fov - 30.0f) / 70.0f * (0.7f - 1.3f);
        const Vec3 r0 = rotate(p.rot, Vec3{1, 0, 0}), r1 = rotate(p.rot, Vec3{0, 1, 0});
        for (size_t i = 0; i < 3; ++i) p.pos[i] += ap * mx * r0[i] + ap * my * r1[i];
        // Which axis takes which angle is UNKNOWN in the spec; the lab's
        // Fenway M4 (pre / post shake) fits k ar mx about the camera's up
        // axis and k ar my about its right axis (the turn's local axis
        // ratio 0.673 = the offset's mx / my 0.674). The signs stay open.
        const float yaw = k * ar * mx, pitch = k * ar * my;
        p.rot = mul(p.rot, mul(yRot(yaw), Quat{std::sin(pitch * 0.5f), 0, 0, std::cos(pitch * 0.5f)}));
    }
    lastPose_ = p;
    return p;
}

Quat CameraDirector::driftTurn(const Quat& from, const Quat& to, float fov, double ms) const {
    // stage.md R2-6: the fraction from the angle between the old and new
    // forward axes through driftslerpmap (hand cam [(0.0, 0.8), (0.05,
    // 1.0)], drift only [(0.1, 0.3), (0.2, 0.3)]), times zoomdriftmap on
    // the FOV (1.2 at <= 30, 0.6 at >= 100) and the drift allowed amplitude
    // signal, clamped to [0, 1]. UNKNOWN (open): the order of the factors
    // and the angle's unit (taken as radians).
    const Vec3 a = rotate(from, Vec3{0, 0, 1}), b = rotate(to, Vec3{0, 0, 1});
    const float d = std::clamp(a[0] * b[0] + a[1] * b[1] + a[2] * b[2], -1.0f, 1.0f);
    const float ang = std::acos(d);
    auto map = [](float x, float x0, float y0, float x1, float y1) {
        if (x <= x0) return y0;
        if (x >= x1) return y1;
        return y0 + (x - x0) / (x1 - x0) * (y1 - y0);
    };
    const float m = driftOnly_ ? map(ang, 0.1f, 0.3f, 0.2f, 0.3f) : map(ang, 0.0f, 0.8f, 0.05f, 1.0f);
    const float z = map(fov, 30.0f, 1.2f, 100.0f, 0.6f);
    const float f = std::clamp(m * z * shakeValue(4, ms), 0.0f, 1.0f);
    return slerp(from, to, f);
}

void CameraDirector::resetShake(double ms) {
    // Reset: one generator A draw in [0, 10000) per signal x 0.0006283185
    // (stage.md R2-5): motionx, motiony, position, rotation, drift.
    ScriptRandom& r = sharedGen ? *sharedGen : own_;
    for (double& ph : shake_.phase) ph = double(float(r.draw(10000)) * 0.0006283185f);
    shake_.at = ms;
}

float CameraDirector::shakeValue(int i, double ms) const {
    // value = A x sum over m of sin(phase x m) / m + C; each frame phase +=
    // dt x 60 x P x pi, wrapped to [0, 2 pi) (stage.md R2-5): a phase linear
    // in time, so taken at `ms` directly.
    struct Sig {
        float a, c, p;
        int n;
        float m[3];
    };
    const Sig sig[5] = {{0.034f, 0, 0.013f, 3, {1, 3, 4}},
                        {0.04f, 0, 0.017f, 3, {1, 3, 4}},
                        {handPos_, 0, 0.0023f, 2, {1, 16, 0}},
                        {handRot_, 0, 0.0023f, 1, {1, 0, 0}},
                        {0.4f, 1.0f, 0.02f, 1, {1, 0, 0}}};
    const Sig& g = sig[i];
    constexpr double kTwoPi = 6.283185307179586;
    const double ph = std::fmod(shake_.phase[i] + (ms - shake_.at) / 1000.0 * 60.0 * double(g.p) * 3.141592653589793, kTwoPi);
    float v = 0;
    for (int j = 0; j < g.n; ++j) v += std::sin(float(ph) * g.m[j]) / g.m[j];
    return g.a * v + g.c;
}

CamPose CameraDirector::poseRaw(double ms, bool* lookedAt) const {
    if (ctl_ == Ctl::Script) {
        // ccam_domorph: from the pose at the call to its target over `time` (0: at once) [C].
        // GA-003: before (or without) a resolvable morph target, hold the pose
        // captured at the cut (scriptHold_), a pure function of song time, so
        // the camera is identical at 60 and 240 fps. GD06_HANDCAM_LEGACY=1
        // restores the old frame-rate-dependent lastPose_ fallback.
        static const bool handCamLegacy = std::getenv("GD06_HANDCAM_LEGACY") != nullptr;
        if (!haveMorph_) return handCamLegacy ? lastPose_ : scriptHold_;
        const CamPose to = world(ms, morphTo_);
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
    case Ctl::Static: p = world(ms, k0); break;
    case Ctl::TwoCam: p = blend(world(ms, k0), world(ms, k1), mix = smooth(s)); break;
    case Ctl::HandCam:
        p = world(ms, k0);
        if (zoomFov_ > 0) p.fov = k0.fov + (zoomFov_ - k0.fov) * smooth(s);
        break;
    case Ctl::HandCamZoom2: {
        // FOV 50 over 0.6 s after 2 s, wait 0.1, 53 over 0.25, wait 0.03, 51 over 0.3 [C].
        p = world(ms, k0);
        auto seg = [&](double a, double len, float from, float to) {
            return from + (to - from) * smooth(float(std::clamp((since - a) / len, 0.0, 1.0)));
        };
        if (since < 2.7) p.fov = seg(2.0, 0.6, k0.fov, 50);
        else if (since < 2.98) p.fov = seg(2.7, 0.25, 50, 53);
        else p.fov = seg(2.98, 0.3, 53, 51);
        break;
    }
    case Ctl::QuickZoom: p = blend(world(ms, k0), world(ms, k1), mix = smooth(float(std::clamp((since - 2.0) / 0.75, 0.0, 1.0)))); break;
    case Ctl::Pan: p = blend(world(ms, k0), world(ms, k1), mix = smooth(float(std::clamp((since - 2.0) / 1.0, 0.0, 1.0)))); break;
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
        if (ctl_ == Ctl::Orbit) p = world(ms, orbit(k0, true));
        else p = blend(world(ms, orbit(k0, orbit1_)), world(ms, orbit(k1, orbit2_)), mix = smooth(s));
        break;
    }
    case Ctl::Spline: {
        // ccam_splinemorph over camera_time: Catmull-Rom through the keys [I].
        const size_t n = keys_.size();
        if (n == 1) {
            p = world(ms, k0);
            break;
        }
        const float f = s * float(n - 1);
        const size_t i = std::min(n - 2, size_t(f));
        const float u = f - float(i);
        const CamPose a = world(ms, keys_[i > 0 ? i - 1 : 0]), b = world(ms, keys_[i]), c = world(ms, keys_[i + 1]),
                      d = world(ms, keys_[std::min(n - 1, i + 2)]);
        for (size_t j = 0; j < 3; ++j)
            p.pos[j] = 0.5f * ((2 * b.pos[j]) + (-a.pos[j] + c.pos[j]) * u + (2 * a.pos[j] - 5 * b.pos[j] + 4 * c.pos[j] - d.pos[j]) * u * u +
                               (-a.pos[j] + 3 * b.pos[j] - 3 * c.pos[j] + d.pos[j]) * u * u * u);
        p.rot = slerp(b.rot, c.rot, u);
        p.fov = b.fov + (c.fov - b.fov) * u;
        p = aim(p, keys_[i], keys_[i + 1], u, ms, lookedAt);
        break;
    }
    case Ctl::Script: p = world(ms, k0); break;  // returned above (ccam_domorph); here for the compiler
    }
    if (ctl_ != Ctl::Spline && ctl_ != Ctl::Script) p = aim(p, k0, k1, mix, ms, lookedAt);
    return p;
}

void CameraDirector::retryScript() {
    if (!scriptPending_ || !startScript || !shot_.script) return;
    scriptPending_ = false;
    if ((scriptRun_ = startScript(shot_.script, shot_.start)) != 0) ctl_ = Ctl::Script, keys_.clear();
}

void CameraDirector::scriptHandCam(bool shake, bool drift, double ms) {
    // Shake and drift on: the hand cam; drift alone: CameraCuts_SetHandCamDriftOnly.
    // No reset of the shake's phases here (UNKNOWN when the original resets
    // them, stage.md R2-5): its 5 draws on the shared generator moved every
    // later random shot pick (chartest z_MaxsKC framing), so the phases run on.
    (void)ms;
    handCam_ = shake || drift;
    driftOnly_ = drift && !shake;
}

void CameraDirector::scriptMorph(const qb::Struct& params, double ms) {
    Keyed k = readCam(&params);
    if (!k.valid) return;
    morphFrom_ = haveMorph_ ? poseRaw(ms, nullptr) : world(ms, k);  // the shot's camera, without its hand-cam shake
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
// r0, then yaw about the new r1). The lab's rows are NOT our local axes:
// matched against the authored Quat (z_MaxsKC SINGER_Vert_Up01, line 4263)
// r0 = -our x, r1 = our y (up), r2 = -our z (the camera looks down -r2).
// That 180-degree yaw (D = Ry(pi)) turns the rows' Rx(P) Ry(Y) into
// D Rx(P) Ry(Y) D = Rx(-P) Ry(Y) in our axes: rot x Rx(-P) x Ry(Y). So
// x = +1 turns our forward h toward our +x, y = -1 (the disc's usual
// -0.75) h / aspect DOWN, putting the look-at bone in the upper half of
// the screen as in the original's frames (issue #196: with +P every
// singer close-up looked up over the singer's head at the sign).
// GD06_SCREENOFFSET_LEGACY: the old +P.
Quat CameraDirector::applyScreenOffset(const Quat& rot, float fov, float x, float y) {
    static const bool legacy = std::getenv("GD06_SCREENOFFSET_LEGACY") != nullptr;
    const float h = fov * 3.14159265f / 360.0f;
    const float yaw = h * x, pitch = (legacy ? 1.0f : -1.0f) * (h / aspect) * y;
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
CamPose CameraDirector::aim(const CamPose& p, const Keyed& k0, const Keyed& k1, float mix, double ms, bool* lookedAt) const {
    if (!lookup_) return p;
    const Keyed& k = mix < 0.5f || !k1.lookat ? k0 : k1;
    if (!k.lookat || !k.lookatBone) return p;
    Vec3 target;
    if (!(past_ && pastLookup_ ? pastLookup_ : lookup_)(k.lookat, k.lookatBone, ms, target)) {
        static const bool camLog = std::getenv("GD06_CAMLOG") != nullptr;
        static double lastMiss = -1e18;
        if (camLog && ms - lastMiss > 1000) lastMiss = ms, SDL_Log("camera: %.0f ms lookat %08x bone %08x not found", ms, k.lookat, k.lookatBone);
        return p;
    }
    if (lookedAt) *lookedAt = true;
    {
        static const bool camLog = std::getenv("GD06_CAMLOG") != nullptr;
        static double lastAim = -1e18;
        if (camLog && !past_ && ms - lastAim > 1000) {
            lastAim = ms;
            SDL_Log("camera: %.0f ms aim at %08x/%08x (%.2f %.2f %.2f) from (%.2f %.2f %.2f) offset %.2f %.2f", ms, k.lookat, k.lookatBone, target[0],
                    target[1], target[2], p.pos[0], p.pos[1], p.pos[2], k.screenOffset[0], k.screenOffset[1]);
        }
    }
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
