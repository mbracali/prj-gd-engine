// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/venue_stage.h"

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>

#include "data/disc.h"
#include "data/pak.h"
#include "data/qbkey.h"
#include "devaids/perf.h"
#include "render/gh3_shader.h"
#include "game/chart.h"
#include "script/globals.h"
#include "script/vm.h"

// <song>_performance's SpecialCamera_PlayAnim {obj anim}: at its time the
// composite object <zone>_<obj> (a camera rig: Profile_Ven_Camera_Obj,
// SkeletonName GH3_Camera, bones control_root / bone_camera) plays the clip,
// once (Cycle 0: held on its last frame) [C data: guitar_transitions.qb,
// profile_ven_params]. The clips come from the loaded paks (the script
// searches every asset context): the singer's song pak (GH3_Camera_Steven_*),
// JoeP's anims pak (gh3_camera_joep_mocap*).
void VenueStage::loadCameraRigs(const Disc& disc, const Globals& g, const std::string& song, double from) {
    camRigPlays_.clear();
    rigClips_.clear();
    camRig_ = {};
    noRenderFrom_ = noRenderTo_ = 0;
    // The song's transition (Transition_CameraCut prefix cameras_<name>):
    // Common_<name>_Transition's Transition_StopRendering at its time 0 and
    // Transition_StartRendering at 100: no frame is drawn in between [C data
    // Common_Intro_Transition; stage research r3 2.2].
    const std::string& pre = cameras_.introPrefix_;
    const std::string tname = !transitionName_.empty()       ? transitionName_
                              : pre.rfind("cameras_", 0) == 0 ? pre.substr(8)
                              : pre.empty()                   ? std::string("intro")
                                                              : std::string();
    if (!tname.empty())
        if (const qb::Value* c = g.find(qbkey::key("Common_" + tname + "_Transition")); c && c->type == qb::Type::Struct && c->st)
            if (const qb::Value* tab = c->st->find(qbkey::key("ScriptTable")); tab && tab->type == qb::Type::Array && tab->arr) {
                double stop = -1, startR = -1;
                for (const qb::Value& e : tab->arr->values) {
                    const qb::Value* scr = e.st ? e.st->find(qbkey::key("scr")) : nullptr;
                    const qb::Value* tm = e.st ? e.st->find(qbkey::key("time")) : nullptr;
                    if (!scr || !tm) continue;
                    if (scr->key == qbkey::key("Transition_StopRendering") && stop < 0) stop = tm->number();
                    if (scr->key == qbkey::key("Transition_StartRendering") && stop >= 0 && startR < 0) startR = tm->number();
                }
                if (stop >= 0 && startR > stop && !SDL_getenv("GD06_INTRO_RENDER_ALL")) noRenderFrom_ = from + stop, noRenderTo_ = from + startR;
            }
    if (!band_ || !venue_ || SDL_getenv("GD06_NO_CAMERA_RIGS")) return;
    const anim::Skeleton* ske = band_->library().skeleton(qbkey::key("GH3_Camera"));
    if (!ske) return;
    camRig_.init(*ske);
    auto findClip = [&](uint32_t key) -> const anim::Clip* {
        for (const Band::Entry& e : band_->members())
            if (const anim::Clip* c = e.model ? e.model->clip(key) : nullptr) return c;
        return nullptr;
    };
    int plays = 0, missing = 0;
    for (const qb::File& f : band_->songFiles()) {
        const qb::Value* pv = f.find(qbkey::key(song + "_performance"));
        if (!pv || pv->type != qb::Type::Array || !pv->arr) continue;
        for (const qb::Value& e : pv->arr->values) {
            if (e.type != qb::Type::Struct || !e.st) continue;
            const qb::Value* scr = e.st->find(qbkey::key("scr"));
            const qb::Value* tm = e.st->find(qbkey::key("time"));
            const qb::Value* pr = e.st->find(qbkey::key("params"));
            if (!scr || !tm || scr->key != qbkey::key("SpecialCamera_PlayAnim") || !pr || pr->type != qb::Type::Struct || !pr->st) continue;
            const qb::Value* obj = pr->st->find(qbkey::key("obj"));
            const qb::Value* an = pr->st->find(qbkey::key("anim"));
            if (!obj || !an) continue;
            const std::string objName = obj->type == qb::Type::String ? obj->str : std::string();
            const uint32_t node = objName.empty() ? obj->key : venue_->key("_" + objName);
            const anim::Clip* clip = findClip(an->key);
            if (!clip || !venue_->node(node)) {
                ++missing;
                continue;
            }
            camRigPlays_[node].push_back({tm->number(), clip});
            ++plays;
        }
    }
    // The transition's own table, <zone>_<name>_Transition: at its time,
    // Transition_PlayAnim {obj anim} switches a camera rig to
    // Transition_PlayAnim_Spawned (GameObj_PlayAnim, wait, Cycle 0: once,
    // held on the last frame). The intro's Ven_<Zone>_Camera_Intro on
    // <zone>_TRG_Geo_Camera, which <zone>_cameras_intro locks to (bone_camera)
    // [C data zone transitions, guitar_transitions.qb; stage research r3 2.2].
    // The clips are the zone pak's.
    if (!tname.empty()) {
        const qb::Value* zt = venue_->find(qbkey::key(venue_->zone + "_" + tname + "_Transition"));
        if (!zt) zt = g.find(qbkey::key(venue_->zone + "_" + tname + "_Transition"));
        const qb::Value* tab = zt && zt->type == qb::Type::Struct && zt->st ? zt->st->find(qbkey::key("ScriptTable")) : nullptr;
        if (tab && tab->type == qb::Type::Array && tab->arr)
            for (const qb::Value& e : tab->arr->values) {
                const qb::Value* scr = e.st ? e.st->find(qbkey::key("scr")) : nullptr;
                const qb::Value* tm = e.st ? e.st->find(qbkey::key("time")) : nullptr;
                const qb::Value* pr = e.st ? e.st->find(qbkey::key("params")) : nullptr;
                if (!scr || !tm || !pr || !pr->st) continue;
                // SpecialCamera_PlayAnim {obj = 'TRG_Geo_Camera' Anim blendduration = 0}
                // in a zone table (Nine Lives' DMCIntro: GH3_CAMERA_DMC_Singi_intro_thrust,
                // which cameras_dmcintro's MOCAP01 locks to): the song performance's
                // call, the object named without the zone prefix [C data].
                const bool special = scr->key == qbkey::key("SpecialCamera_PlayAnim");
                if (scr->key != qbkey::key("Transition_PlayAnim") && !special) continue;
                const qb::Value* objv = pr->st->find(qbkey::key("obj"));
                const qb::Value* an = pr->st->find(qbkey::key("Anim"));
                qb::Value objk;
                if (objv && objv->type == qb::Type::String) objk.type = qb::Type::Key, objk.key = venue_->key("_" + objv->str), objv = &objk;
                const qb::Value* obj = objv;
                const venue::Node* n = obj ? venue_->node(obj->key) : nullptr;
                const qb::Value* prof = n && n->st ? n->st->find(qbkey::key("profile")) : nullptr;
                if (!an || !n || !prof || (prof->key != qbkey::key("Profile_Ven_Camera_Obj") && prof->key != qbkey::key("Profile_Ven_CameraJoeP_Obj"))) {
                    if (std::getenv("GD06_CAMLOG"))
                        SDL_Log("camera rigs: transition PlayAnim on %s skipped (node %d, profile %08x)", obj ? qbkey::names().get(obj->key).c_str() : "?",
                                int(n != nullptr), prof ? prof->key : 0u);
                    continue;
                }
                if (rigClips_.empty()) try {
                        rigClips_ = band::readPakClips(*Pak::shared(disc, "DATA/COMPRESSED/ZONES/" + venue_->zone + ".pak.xen"));
                    } catch (const std::exception& ex) {
                        SDL_Log("camera rigs: %s", ex.what());
                    }
                const anim::Clip* clip = nullptr;
                if (auto it = rigClips_.find(an->key); it != rigClips_.end()) clip = it->second.get();
                if (!clip) clip = findClip(an->key);
                if (!clip) {
                    ++missing;
                    continue;
                }
                camRigPlays_[obj->key].push_back({from + tm->number(), clip});
                ++plays;
                if (std::getenv("GD06_CAMLOG"))
                    SDL_Log("camera rigs: %s plays %s at %.0f ms (%.0f ms long)", qbkey::names().get(obj->key).c_str(), qbkey::names().get(an->key).c_str(),
                            from + tm->number(), clip->duration * 1000.0);
            }
    }
    for (auto& [k, v] : camRigPlays_)
        std::stable_sort(v.begin(), v.end(), [](const CamRigPlay& a, const CamRigPlay& b) { return a.start < b.start; });
    SDL_Log("camera rigs: %d animations on %zu rigs (%d not found)", plays, camRigPlays_.size(), missing);
}

// The rig's bone in world space at song time `ms`: the object's node frame
// times the bone's model matrix under the latest clip started. A rig with
// no clip playing (never animated in this song, or before its first clip):
// the bone's bind pose, i.e. the node's placed frame [C: the camera's
// object x bone frame; stage research r3 2.1]. The camera's axes are the
// bone's: forward +z, up +y (bind pose: identity, the rig's +z) [I: checked
// against the singer in frame, issue #196]. False: no such object in the
// venue (the camera holds, CameraDirector::startShot).
bool VenueStage::cameraRigPose(uint32_t object, uint32_t bone, double ms, venue::CamPose& out) const {
    const venue::Node* n = venue_->node(object);
    const int b = camRig_.find(bone);
    if (!n || b < 0) return false;
    bandanim::Node node;
    double at = ms;
    if (auto it = camRigPlays_.find(object); it != camRigPlays_.end()) {
        const CamRigPlay* p = nullptr;
        for (const CamRigPlay& q : it->second)
            if (q.start <= ms) p = &q;
        if (p) node.play(p->clip, p->start, 0.0f);
    }
    bandanim::Pose pose = camRig_.bind;
    if (!node.empty()) bandanim::evalBody(camRig_, node, at, pose);
    std::vector<bandanim::Mat34> world;
    bandanim::worldMatrices(camRig_, pose, world);
    bandanim::Xf root;
    root.t = {n->pos[0], n->pos[1], n->pos[2]};
    root.q = {n->rot[0], n->rot[1], n->rot[2], n->rot[3]};
    const bandanim::Mat34 m = bandanim::mmul(bandanim::matOf(root), world[size_t(b)]);
    out.pos = {m.m[3], m.m[7], m.m[11]};
    // GD06_RIGLOG=1 (development aid): the rig camera's position, every 500 ms.
    if (static const bool rlog = SDL_getenv("GD06_RIGLOG") != nullptr; rlog) {
        static double lastLog = -1e18;
        if (std::fabs(ms - lastLog) >= 500)
            lastLog = ms, SDL_Log("camera rig: %.0f ms %s bone %d at (%.2f %.2f %.2f)%s", ms, qbkey::names().get(object).c_str(), b, out.pos[0], out.pos[1],
                                 out.pos[2], node.empty() ? " (no clip)" : "");
    }
    // Columns: the bone's axes. GD06_MOCAP_AXES=<perm> (development aid)
    // remaps them: "xyz" (default) or e.g. "XyZ" (capital: negated).
    static const char* axes = SDL_getenv("GD06_MOCAP_AXES");
    float c[3][3];  // c[i]: our axis i in world
    for (int i = 0; i < 3; ++i) {
        int src = i;
        float sg = 1;
        if (axes && std::strlen(axes) == 3) {
            const char ch = axes[i];
            src = (ch | 32) - 'x';
            sg = (ch >= 'A' && ch <= 'Z') ? -1.0f : 1.0f;
            if (src < 0 || src > 2) src = i, sg = 1;
        }
        for (int r = 0; r < 3; ++r) c[i][r] = sg * m.m[r * 4 + src];
    }
    // The rotation matrix R (columns c) as a quaternion.
    const float m00 = c[0][0], m11 = c[1][1], m22 = c[2][2];
    auto M = [&](int r, int col) { return c[col][r]; };
    venue::Quat q;
    const float tr = m00 + m11 + m22;
    if (tr > 0) {
        const float s = std::sqrt(tr + 1.0f) * 2;
        q = {(M(2, 1) - M(1, 2)) / s, (M(0, 2) - M(2, 0)) / s, (M(1, 0) - M(0, 1)) / s, 0.25f * s};
    } else if (m00 > m11 && m00 > m22) {
        const float s = std::sqrt(1.0f + m00 - m11 - m22) * 2;
        q = {0.25f * s, (M(0, 1) + M(1, 0)) / s, (M(0, 2) + M(2, 0)) / s, (M(2, 1) - M(1, 2)) / s};
    } else if (m11 > m22) {
        const float s = std::sqrt(1.0f + m11 - m00 - m22) * 2;
        q = {(M(0, 1) + M(1, 0)) / s, 0.25f * s, (M(1, 2) + M(2, 1)) / s, (M(0, 2) - M(2, 0)) / s};
    } else {
        const float s = std::sqrt(1.0f + m22 - m00 - m11) * 2;
        q = {(M(0, 2) + M(2, 0)) / s, (M(1, 2) + M(2, 1)) / s, 0.25f * s, (M(1, 0) - M(0, 1)) / s};
    }
    const float l = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    for (float& x : q) x /= l;
    out.rot = q;
    // GD06_MOCAP_LOG=1: where the singer's head sits from the rig's camera
    // (angle off each bone axis), to check the axes (development aid).
    static const bool log = SDL_getenv("GD06_MOCAP_LOG") != nullptr;
    if (log && band_) {
        venue::Vec3 head;
        static double lastLog = -1e18;
        if (ms - lastLog > 500 && band_->bonePos(qbkey::key("vocalist"), qbkey::key("bone_head"), head)) {
            lastLog = ms;
            float d[3] = {head[0] - out.pos[0], head[1] - out.pos[1], head[2] - out.pos[2]};
            const float dl = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            char buf[256];
            int k = std::snprintf(buf, sizeof buf, "mocap %08x %.0f ms pos (%.2f %.2f %.2f) head dist %.2f cos to x/y/z:", object, ms, out.pos[0], out.pos[1],
                                  out.pos[2], dl);
            for (int i = 0; i < 3; ++i)
                k += std::snprintf(buf + k, sizeof buf - size_t(k), " %.2f", (c[i][0] * d[0] + c[i][1] * d[1] + c[i][2] * d[2]) / std::max(dl, 1e-6f));
            SDL_Log("%s", buf);
        }
    }
    return true;
}

VenueStage::~VenueStage() {
    if (teslaFrames || (particles_ && particles_->scriptedCreated))
        SDL_Log("venue: %llu scripted particle systems (%llu ribbon segments drawn), %llu frames with Tesla bolts",
                (unsigned long long)(particles_ ? particles_->scriptedCreated : 0),
                (unsigned long long)(particles_ ? particles_->ribbonSegments : 0), (unsigned long long)teslaFrames);
    if (view_ && (view_->stats().raytraced || view_->stats().projected))
        SDL_Log("venue: %llu raytraced beam draws, %llu projector draws", (unsigned long long)view_->stats().raytraced,
                (unsigned long long)view_->stats().projected);
    fx_.shutdown();
    for (gfx::TargetId t : shadow_)
        if (device_ && t) device_->destroyTarget(t);
}

void VenueStage::playClip(int role, uint32_t clip, uint32_t stance, bool cycle, double ms) {
    if (band_) band_->playClip(role == 1 ? band::Role::Bassist : band::Role::Guitarist, clip, stance, cycle, ms);
}

bool VenueStage::bonePos(uint32_t member, uint32_t bone, venue::Vec3& out) const { return band_ && band_->bonePos(member, bone, out); }

bool VenueStage::smallVenue() {
    // UseSmallVenueAnims: z_party, z_dive, z_video, z_prison, z_hell, and
    // z_artdeco after the encore (LS_ENCORE_POST) [C script].
    const std::string& z = venue_ ? venue_->zone : std::string();
    return z == "z_party" || z == "z_dive" || z == "z_video" || z == "z_prison" || z == "z_hell" ||
           (z == "z_artdeco" && lights_.flag(qbkey::key("LS_ENCORE_POST")));
}

void VenueStage::introAnims(double ms, bool p2Career) {
    if (!band_) return;
    using band::Role;
    const uint32_t intro = qbkey::key(smallVenue() ? "intro_smstg" : "intro"), a = qbkey::key("Stance_A");
    // z_artdeco after the encore: the guitarist straight to Stance_A [C script play_intro_anims].
    const bool guitaristIntro = !(venue_ && venue_->zone == "z_artdeco" && lights_.flag(qbkey::key("LS_ENCORE_POST")));
    // player1 / player2_status.band_member: Guitarist / Bassist in the port's two-player career.
    band_->changeStance(Role::Guitarist, guitaristIntro ? intro : a, true, ms);
    band_->changeStance(Role::Bassist, guitaristIntro && p2Career ? a : intro, true, ms);
    band_->changeStance(Role::Vocalist, intro, true, ms);
    band_->changeStance(Role::Drummer, qbkey::key("intro"), true, ms);
    for (Role r : {Role::Guitarist, Role::Bassist, Role::Vocalist, Role::Drummer}) band_->changeStance(r, a, false, ms);
}

void VenueStage::outro(double ms, bool won, bool versus, bool p1Won, bool boss) {
    // UseSmallVenueAnims: z_party, z_dive, z_video, z_prison, z_hell, and
    // z_artdeco after the encore (LS_ENCORE_POST) -> Win_SmStg / Lose_SmStg [C script].
    const bool small = smallVenue();
    const uint32_t win = qbkey::key(small ? "Win_SmStg" : "win"), lose = qbkey::key(small ? "Lose_SmStg" : "lose");
    if (band_) {
        // play_win_anims / play_lose_anims: one player or co-op, both members
        // the same; a boss battle: the guitarist the player's outcome, the
        // bassist (the boss) the other; the versus modes by who won [C scripts].
        // play_outro kills the strum / fret / finger / drum iterators and
        // event_iterator: no more strums, drum hits or performance stance
        // changes over the win / lose anims [C script play_outro].
        band_->endSongEvents(ms);
        uint32_t g = won ? win : lose, b = g;
        if (boss) b = won ? lose : win;
        else if (versus) g = p1Won ? win : lose, b = p1Won ? lose : win;
        // blendduration 0.0; the drummer and the singer too, `win` / `lose`
        // whatever the venue (desired_twist 0) [C scripts play_win_anims,
        // play_lose_anims: they stayed in the song's loop].
        band_->playSpecial(band::Role::Guitarist, g, qbkey::key("idle"), ms, 0.0f);
        band_->playSpecial(band::Role::Bassist, b, qbkey::key("idle"), ms, 0.0f);
        const uint32_t rest = qbkey::key(won ? "win" : "lose");
        band_->playSpecial(band::Role::Drummer, rest, qbkey::key("idle"), ms, 0.0f);
        band_->playSpecial(band::Role::Vocalist, rest, qbkey::key("idle"), ms, 0.0f);
    }
    // Crowd_AllPlayAnim Anim = idle: the lighters end [C data].
    if (crowd_) crowd_->setLighterSpans({});
    cameras_.outro(ms, won ? "cameras_win" : "cameras_lose");
    ++outros;
}

std::string VenueStage::chooseZone(const Globals& g) {
    if (const char* env = SDL_getenv("GD06_VENUE")) return env;
    if (const qb::Value* lvl = g.find(qbkey::key("current_level")); lvl && (lvl->type == qb::Type::Key || lvl->type == qb::Type::KeyPtr)) {
        const std::string z = venue::zoneOfLevel(g, lvl->key);
        if (!z.empty()) return z;
    }
    const std::vector<std::string> all = venue::venueZones(g);
    return all.empty() ? std::string() : all.front();
}

venue::Performance VenueStage::performance(float health) {
    // get_skill_level: health < 0.66 bad, > 1.33 good [C script; I: the crowd's
    // performance follows the same bands].
    return health < 0.66f ? venue::Performance::Poor : health > 1.33f ? venue::Performance::Good : venue::Performance::Medium;
}

venue::Performance VenueStage::lightPerformance(float health) {
    // crowd_poor_medium / crowd_medium_good (stage.md R2-4).
    return health < 0.6666f ? venue::Performance::Poor : health < 1.3333f ? venue::Performance::Medium : venue::Performance::Good;
}

// GameObj_PlayAnim on a ghost gameobject (ghostPeds_): the clip's length
// (ms) from the disc anims (perm_anims, then the zone pak), < 0: not one of
// them or no such clip (the wait is then one game frame).
double VenueStage::ghostPlay(uint32_t obj, uint32_t anim, double t) const {
    if (!ghostLib_ || !ghostPeds_.count(obj)) return -1;
    const anim::Clip* c = nullptr;
    if (auto it = ghostLib_->permClips().find(anim); it != ghostLib_->permClips().end()) c = it->second.get();
    if (auto it = ghostZoneClips_.find(anim); !c && it != ghostZoneClips_.end()) c = it->second.get();
    static const bool log = SDL_getenv("GD06_STAGEPEDS_LOG") != nullptr;
    if (log) SDL_Log("stage objects: %.0f ms %s plays %s (%.0f ms)", t, qbkey::names().get(obj).c_str(), qbkey::names().get(anim).c_str(), c ? c->duration * 1000.0 : -1.0);
    return c ? double(c->duration) * 1000.0 : -1.0;
}

bool VenueStage::start(const Disc& disc, const Globals& g, const std::string& zone, const Chart& chart, uint32_t songKey, double leadInMs,
                       gfx::RenderDevice* device, std::string& error, double songStartMs) {
    const double from = songStartMs - leadInMs;  // the venue's first ms
    shadowLight_ = -1;
    try {
        venue_ = venue::load(disc, zone);
    } catch (const std::exception& e) {
        error = zone + ": " + e.what();
        return false;
    }
    perf_ = {};
    lightPerf_ = {};
    {
        // The transition's camera prefix (setIntroCameras, before start)
        // survives the reset: it was lost here, so every transition played
        // cameras_intro / _fastintro by its length and the zone's own table
        // (the encore's) was never found (#214).
        const std::string prefix = cameras_.introPrefix_;
        cameras_ = {};
        cameras_.setIntroCameras(prefix);
    }
    lights_ = {};
    lights_.init(*venue_, g, chart, lightCounter_);
    resetTransitionLighting();
    // The same script sets the global shadow direction (gh3shader::shadowDir)
    // in three zones; the others keep whatever an earlier venue (or the
    // startup) left [M: research/floor_r5_answers.md Q1; C scripts].
    {
        auto fromLight = [&](const char* name) {
            for (const venue::Light& l : venue_->lights)
                if (l.name == qbkey::key(name)) gh3shader::setShadowDirFromLight({l.dir[0], l.dir[1], l.dir[2]});
        };
        if (venue_->zone == "z_Fenway") fromLight("z_Fenway_gfx_L_Band_Center_Direct01");
        else if (venue_->zone == "z_JPPlay") fromLight("z_JPPlay_gfx_L_Band_Center_Direct01");
        else if (venue_->zone == "z_Nipmuc") gh3shader::setShadowDirHeadingPitch(15, 45);
    }
    // The band (create_band, at the song's start: the gem scroller's lead-in) [C script].
    band_.reset();
    if (!SDL_getenv("GD06_NO_BAND")) {
        band_ = std::make_unique<Band>();
        std::string berr;
        const uint64_t t0 = SDL_GetTicks();
        if (!band_->start(disc, g, *venue_, chart, songKey, &perf_, from, berr)) {
            SDL_Log("band: %s", berr.c_str());
            band_.reset();
        } else {
            std::string who;
            for (const Band::Entry& e : band_->members()) who += (who.empty() ? "" : ", ") + e.model->member.profileName;
            SDL_Log("band: %s (%llu ms)", who.c_str(), static_cast<unsigned long long>(SDL_GetTicks() - t0));
        }
    }
    // The cameras after the band: the shots' includeobjects / excludeobjects
    // read which members exist (stage.md 2.4).
    {
        std::vector<uint32_t> objects;
        if (band_)
            for (const Band::Entry& e : band_->members()) objects.push_back(e.model->member.object);
        cameras_.setObjects(std::move(objects));
    }
    loadCameraRigs(disc, g, chart.song, from);
    cameras_.setObjectLookup([this](uint32_t object, uint32_t bone, double ms, venue::CamPose& out) { return cameraRigPose(object, bone, ms, out); });
    cameras_.init(*venue_, g, chart, songKey ^ venue_->zoneKey, leadInMs, songStartMs);
    if (band_) {
        Band* b = band_.get();
        cameras_.setBoneLookup([b](uint32_t member, uint32_t bone, double ms, venue::Vec3& out) {
            b->evaluate(ms);
            return b->bonePos(member, bone, out);
        });
        cameras_.setPastBoneLookup([b](uint32_t member, uint32_t bone, double ms, venue::Vec3& out) { return b->bonePosAt(member, bone, ms, out); });
    }
    // The crowd (create_crowd_models) and its cards: textures the crowd
    // cameras' renders replace (<zone>_crowd_models[].textureasset,
    // CreateViewportTextureOverride) [C script]; hidden without a crowd.
    crowd_.reset();
    if (!SDL_getenv("GD06_NO_CROWD")) {
        crowd_ = std::make_unique<Crowd>();
        std::string cerr;
        if (!crowd_->start(disc, g, *venue_, chart, &perf_, band_ ? &band_->library() : nullptr, from, cerr)) {
            if (!cerr.empty()) SDL_Log("crowd: %s", cerr.c_str());
            crowd_.reset();
        }
    }
    // The lighters: <song>_performance's Crowd_StartLighters / Crowd_StopLighters [C data, 12 songs].
    lighterSpans_.clear();
    if (band_)
        for (const qb::File& f : band_->songFiles())
            if (const qb::Value* pv = f.find(qbkey::key(chart.song + "_performance")); pv && pv->type == qb::Type::Array && pv->arr) {
                double on = -1;
                for (const qb::Value& e : pv->arr->values) {
                    if (e.type != qb::Type::Struct || !e.st) continue;
                    const qb::Value* scr = e.st->find(qbkey::key("scr"));
                    const qb::Value* tm = e.st->find(qbkey::key("time"));
                    if (!scr || !tm) continue;
                    if (scr->key == qbkey::key("Crowd_StartLighters") && on < 0) on = tm->number();
                    else if (scr->key == qbkey::key("Crowd_StopLighters") && on >= 0) lighterSpans_.push_back({on, tm->number()}), on = -1;
                }
                if (on >= 0) lighterSpans_.push_back({on, 1e18});
            }
    if (crowd_) crowd_->setLighterSpans(lighterSpans_);
    // crowd_create_lighters: <zone>_LIGHTER_Geo00..14 created and hidden,
    // shown by Crowd_ToggleLighters (not in z_artdeco) [C script].
    lighterNodes_.clear();
    if (zone != "z_artdeco")
        for (int i = 0; i < 15; ++i) {
            char nm[64];
            std::snprintf(nm, sizeof nm, "%s_LIGHTER_Geo%02d", zone.c_str(), i);
            if (venue_->node(qbkey::key(nm))) lighterNodes_.push_back(qbkey::key(nm));
        }
    // The zone's particle systems (pyro notes, performance changes).
    particles_.reset();
    if (!SDL_getenv("GD06_NO_PARTICLES") && particlesOn) {
        particles_ = std::make_unique<Particles>();
        std::string perr;
        particles_->setLightShow(&lights_);
        particles_->setLightControl(&lights_);
        particles_->bonePos = [this](uint32_t member, uint32_t bone, venue::Vec3& out) { return band_ && band_->bonePos(member, bone, out); };
        // The camera's script shots run on the zone VM (CameraCuts_NewIntro, the encores, the boss cameras).
        particles_->camMorph = [this](const qb::Struct& p, double ms) { cameras_.scriptMorph(p, ms); };
        particles_->camMorphDone = [this](double ms) { return cameras_.scriptMorphDone(ms); };
        particles_->camHandCam = [this](bool shake, bool drift, double ms) { cameras_.scriptHandCam(shake, drift, ms); };
        particles_->camHandCamParams = [this](float position, float rotation) { cameras_.scriptHandCamParams(position, rotation); };
        // The band on the zone VM: a transition table's Band_PlaySimpleAnim
        // (the Aerosmith entrance's intro clips) [C scripts Band_PlaySimpleAnim, play_simple_anim].
        particles_->setBandHooks([this](uint32_t member) { return band_ && band_->animatorOf(member); },
                                 [this](uint32_t member, uint32_t method, const qb::Struct& p, double t) { return memberCall(member, method, p, t); });
        cameras_.startScript = [this](uint32_t script, double) { return particles_ ? particles_->spawnCameraScript(script) : 0u; };
        cameras_.stopScript = [this](uint32_t run) {
            if (particles_) particles_->killRun(run);
        };
        // The zone VM draws generator A from the cameras' generator (one
        // generator A, stage.md 2.2; stage research r3 3). GD06_ZONE_OWN_GEN=1
        // (development aid): its own, as before.
        struct GenScope {
            ScriptRandom* old = qs::Vm::shareGenA;
            explicit GenScope(ScriptRandom* g) { qs::Vm::shareGenA = g; }
            ~GenScope() { qs::Vm::shareGenA = old; }
        } genScope(SDL_getenv("GD06_ZONE_OWN_GEN") ? nullptr : &cameras_.generator());
        if (!particles_->start(disc, g, *venue_, chart, &perf_, from, perr)) {
            if (!perr.empty()) SDL_Log("particles: %s", perr.c_str());
            particles_.reset();
        }
        cameras_.retryScript();  // the intro's, started before the VM was there
        if (particles_) scheduleTransitionScripts(g, from);
    }
    // The stage peds: their trigger scripts run on the zone VM (Particles).
    peds_.reset();
    if (particles_ && !SDL_getenv("GD06_NO_STAGEPEDS")) {
        const band::Library* lib = band_ ? &band_->library() : nullptr;
        std::string serr;
        try {
            if (!lib) {
                pedLib_ = band::Library::shared(disc);
                lib = pedLib_.get();
            }
            peds_ = std::make_unique<StagePeds>();
            if (!peds_->start(disc, g, *venue_, *lib, serr)) {
                if (!serr.empty()) SDL_Log("%s", serr.c_str());
                peds_.reset();
            }
        } catch (const std::exception& ex) {
            SDL_Log("stage peds: %s", ex.what());
            peds_.reset();
        }
        // The gameobjects the original creates with an anim tree that no
        // stage ped draws: a skinned Model and a profile whose skeleton
        // exists (z_Fenway's TRG_Ped_Crowd, Real_Crowd\Crowd_Ped_01.skin on
        // GH3_ped, 51 m under the stage). Their GameObj_WaitAnimFinished
        // waits the clip's length (timer_waitanimcomplete), so
        // crowd_play_adjusting_random_anims draws generator A once a clip,
        // ~1.4 per second, not once a frame (stage research r3 3) [C][L].
        ghostPeds_.clear();
        ghostZoneClips_.clear();
        ghostLib_ = lib;
        if (lib)
            for (const venue::Node& n : venue_->nodes) {
                if (n.cls != qbkey::key("gameobject") || !n.createdAtStart || !n.st) continue;
                const qb::Value* mv = n.st->find(qbkey::key("Model"));
                const qb::Value* pv = n.st->find(qbkey::key("profile"));
                if (!mv || mv->type != qb::Type::String || !pv) continue;
                std::string lower = mv->str;
                std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return char(std::tolower(c)); });
                if (lower.size() < 5 || lower.compare(lower.size() - 5, 5, ".skin") != 0) continue;
                const qb::Value* prof = pv->type == qb::Type::Key || pv->type == qb::Type::KeyPtr ? g.find(pv->key) : pv;
                if (!prof || prof->type != qb::Type::Struct || !prof->st) continue;
                ghostPeds_[n.name] = true;
            }
        if (!ghostPeds_.empty()) try {
                ghostZoneClips_ = band::readPakClips(*Pak::shared(disc, "DATA/COMPRESSED/ZONES/" + venue_->zone + ".pak.xen"));
            } catch (const std::exception& ex) {
                SDL_Log("stage objects: %s", ex.what());
            }
        StagePeds* sp = peds_.get();
        particles_->setAnimHook([this, sp](uint32_t obj, uint32_t anim, float blend, double t) {
            const double len = sp ? sp->play(obj, anim, blend, t) : -1.0;
            return len >= 0 ? len : ghostPlay(obj, anim, t);
        });
    }
    // The venue viewport's screen effects: enable_bg_viewport_properties ->
    // TOD_Proxim_Update_LightFX_Viewport fxParam = Default_TOD_Manager (its
    // screen_FX: bright_sat, simple_bloom) [C scripts tod_proxims.qb,
    // guitar_*.qb]; global_brightness (bright_sat, Brightness 0.5 + 0.1 x
    // SE_Brightness) is viewport 0's, not the venue's [C].
    globals_ = &g;
    screenfx::readViewport(g, qbkey::key("Default_TOD_Manager"), fxParams_);
    hide_.clear();
    const qb::Value* cm = g.find(qbkey::key(zone + "_crowd_models"));
    if (cm && cm->type == qb::Type::Array && cm->arr)
        for (const qb::Value& e : cm->arr->values)
            if (e.type == qb::Type::Struct && e.st)
                if (const qb::Value* t = e.st->find(qbkey::key("textureasset"))) hide_.push_back(t->key);
    view_.reset();
    attachStep_ = 0;  // a restarted stage uploads again (attachStep)
    if (device && !attach(*device, disc, error)) return false;
    return true;
}

bool VenueStage::attach(gfx::RenderDevice& device, const Disc& disc, std::string& error) {
    if (!venue_) return bool(view_);
    while (!attachStep(device, disc, error))
        if (!view_) return false;
    return bool(view_);
}

bool VenueStage::attachStep(gfx::RenderDevice& device, const Disc& disc, std::string& error) {
    if (!venue_) return true;
    if (attachStep_ >= kAttachSteps) return true;
    switch (attachStep_) {
    case 0:
        view_ = std::make_unique<VenueView>();
        if (!view_->init(device, disc, *venue_, hide_, error)) {
            view_.reset();
            attachStep_ = kAttachSteps;  // failed: nothing more to upload
            return true;
        }
        break;
    case 1:
        if (band_) {
            std::string berr;
            if (!band_->attach(device, berr)) SDL_Log("band: %s", berr.c_str());
        }
        break;
    case 2: {
        // The dynamic shadow's cascades: shadow_map_size (1024, 512) of
        // Default_TOD_Manager's one_camera mode, the shadow_big / shadow_small
        // styles 1024 x 1024 / 512 x 512 depth only [C data tod_profiles.qb;
        // I: cascade 0 the big one].
        for (gfx::TargetId& t : shadow_) {
            if (device_ && t) device_->destroyTarget(t);
            t = {};
        }
        device_ = &device;
        if (!SDL_getenv("GD06_NO_SHADOWS"))
            for (int i = 0; i < 2; ++i) {
                std::string serr;
                gfx::TargetDesc td;
                td.width = td.height = i ? 512 : 1024;
                td.depth = true;
                shadow_[size_t(i)] = device.createTarget(td, serr);
                if (!shadow_[size_t(i)]) SDL_Log("venue: no shadow map: %s", serr.c_str());
            }
        fxReady_ = !SDL_getenv("GD06_NO_SCREENFX") && fx_.init(device, gh3shader::library(disc));
        break;
    }
    case 3:
        if (particles_) {
            std::string perr;
            if (!particles_->attach(device, disc, perr)) {
                SDL_Log("particles: %s", perr.c_str());
                particles_.reset();
            }
        }
        break;
    case 4:
        if (peds_) {
            std::string perr;
            if (!peds_->attach(device, gh3shader::library(disc), perr)) {
                SDL_Log("stage peds: %s", perr.c_str());
                peds_.reset();
                if (particles_)
                    particles_->setAnimHook([this](uint32_t obj, uint32_t anim, float, double t) { return ghostPlay(obj, anim, t); });
            }
        }
        break;
    case 5:
        if (crowd_) {
            std::string cerr;
            if (!crowd_->attach(device, gh3shader::library(disc), cerr)) {
                SDL_Log("crowd: %s", cerr.c_str());
                crowd_.reset();
            }
        }
        break;
    }
    return ++attachStep_ >= kAttachSteps;
}

bool VenueStage::lightersOn(double ms) const {
    if (crowd_) return crowd_->lightersOn(std::floor(ms / (1000.0 / 60.0)) * (1000.0 / 60.0));
    bool span = false;
    for (const auto& [a, b] : lighterSpans_) span = span || (ms >= a && ms < b);
    return span && perf_.at(ms) != venue::Performance::Poor;
}

void VenueStage::update(double ms, float health, bool starPower) {
    if (!venue_) return;
    perf_.record(ms, performance(health));
    // The rock meter's code sets the light show's performance on every
    // health change; skipped when the crowd value is 0 or less (stage.md
    // R2-4). Tutorial, crowd_debug_mode and end_credits are not seen here.
    if (health > 0) lightPerf_.record(ms, lightPerformance(health));
    // The camera notes: checked once per game frame (stage.md 2.1, R2-1);
    // before advance, so a note whose cut is due on this frame runs in it.
    cameras_.step(ms);
    advance(ms);
    {
        // The light show: once per game frame (its notes are handled on frames, stage.md 2.1).
        perf::Scope perfShow(perf::AdvShow);
        lights_.update(ms, lightPerf_);
    }
    if (starPower != starPower_) {
        starPower_ = starPower;
        cameras_.starPower(ms, starPower);
    }
}

void VenueStage::restartLights(const Globals& g, const Chart& chart, size_t k) {
    if (!venue_) return;
    lightCounter_ = k;
    lights_ = {};
    lights_.init(*venue_, g, chart, k);
    // The fresh show has every group on: the song's reset runs again (before
    // #199 round 11 it did not, so every song after a session's first had the
    // encore / transition lights lit: z_MaxsKC's Encore_Lightning_Flash_01 the
    // key light of its walls and pipes, Ambient_05 cyan on the floor).
    resetTransitionLighting();
}

void VenueStage::scheduleTransitionScripts(const Globals& g, double from) {
    // The song's transition (Transition_Play_Spawned): <zone>_<name>_TransitionSetup
    // at its start, its table <zone>_<name>_Transition's ScriptTable (each
    // entry's script on the zone VM at song time from + time), then
    // <zone>_<name>_TransitionEnd at from + its time [C data zone transitions,
    // guitar_transitions.qb Transition_Play / Transition_Play_Spawned: stage
    // research r3 2.2]. z_MaxsKC's encore: the blue screen FX and the
    // lightning (z_MaxsKC_Encore_FX_Combined at 0, its reset at 12 500) and
    // the Jack; every zone's aerosmith_entrance: the band's intro clips
    // (Band_PlaySimpleAnim) and the entrance FX [S: research cutscenes_r11
    // Q1.2 B, D, Q2]. play_intro is the port's own (the song's title, the
    // highway and the HUD: SongScreen), not run here; Transition_PlayAnim on
    // a camera rig is loadCameraRigs', on any other object (the Jack, the
    // van) it runs here. The intro tables (only Transition_PlayAnim, and
    // z_HOF's logo) are not run [I: kept as they were].
    // GD06_TRANSITION_SCRIPTS=0 (development aid): none run, as before #214.
    const std::string& pre = cameras_.introPrefix_;
    const std::string tname = !transitionName_.empty() ? transitionName_ : pre.rfind("cameras_", 0) == 0 ? pre.substr(8) : std::string();
    if (tname.empty() || SDL_strcasecmp(tname.c_str(), "intro") == 0 || SDL_strcasecmp(tname.c_str(), "fastintro") == 0) return;
    if (const char* e = SDL_getenv("GD06_TRANSITION_SCRIPTS"); e && e[0] == '0') return;
    auto zoneScript = [&](const std::string& n) -> uint32_t {
        const uint32_t k = qbkey::key(n);
        const qb::Value* v = venue_->find(k);
        if (!v) v = g.find(k);
        return v && v->type == qb::Type::Script ? k : 0u;
    };
    const qb::Value* zt = venue_->find(qbkey::key(venue_->zone + "_" + tname + "_Transition"));
    if (!zt) zt = g.find(qbkey::key(venue_->zone + "_" + tname + "_Transition"));
    double length = 0;
    if (zt && zt->type == qb::Type::Struct && zt->st)
        if (const qb::Value* tm = zt->st->find(qbkey::key("time"))) length = tm->number();
    int n = 0;
    if (const uint32_t setup = zoneScript(venue_->zone + "_" + tname + "_TransitionSetup")) particles_->schedule(setup, qb::Struct{}, from), ++n;
    const qb::Value* tab = zt && zt->type == qb::Type::Struct && zt->st ? zt->st->find(qbkey::key("ScriptTable")) : nullptr;
    if (tab && tab->type == qb::Type::Array && tab->arr)
        for (const qb::Value& e : tab->arr->values) {
            const qb::Value* scr = e.st ? e.st->find(qbkey::key("scr")) : nullptr;
            const qb::Value* tm = e.st ? e.st->find(qbkey::key("time")) : nullptr;
            const qb::Value* pr = e.st ? e.st->find(qbkey::key("params")) : nullptr;
            // SpecialCamera_PlayAnim: the camera rig's clip, scheduled by loadCameraRigs;
            // CameraCuts_SetArrayPrefix at the start: the director's (introTransition) [C data].
            if (!scr || !tm || scr->key == qbkey::key("play_intro") || scr->key == qbkey::key("SpecialCamera_PlayAnim")) continue;
            if (scr->key == qbkey::key("CameraCuts_SetArrayPrefix") && tm->number() <= 1) continue;
            const qb::Struct params = pr && pr->type == qb::Type::Struct && pr->st ? *pr->st : qb::Struct{};
            if (scr->key == qbkey::key("Transition_PlayAnim")) {
                const qb::Value* obj = params.find(qbkey::key("obj"));
                if (obj && camRigPlays_.count(obj->key)) continue;  // a camera rig: loadCameraRigs'
            }
            particles_->schedule(scr->key, params, from + tm->number());
            ++n;
        }
    if (const uint32_t end = zoneScript(venue_->zone + "_" + tname + "_TransitionEnd"); end && length > 0)
        particles_->schedule(end, qb::Struct{}, from + length), ++n;
    SDL_Log("transition: %s_%s_Transition, %d script entries from %.0f ms", venue_->zone.c_str(), tname.c_str(), n, from);
}

bool VenueStage::memberCall(uint32_t member, uint32_t method, const qb::Struct& p, double t) {
    bandanim::Animator* a = band_ ? band_->animatorOf(member) : nullptr;
    if (!a) return false;
    // obj_setposition (blendduration 0), obj_setorientation ...: the waypoint stays [I].
    if (method != qbkey::key("Obj_SwitchScript")) return true;
    const qb::Value* scr = nullptr;
    for (const qb::Item& it : p.items)
        if (!it.name && (it.value.type == qb::Type::Key || it.value.type == qb::Type::KeyPtr) && !scr) scr = &it.value;
    const qb::Value* pv = qs::Vm::param(p, qbkey::key("params"));
    const qb::Struct* params = pv && pv->type == qb::Type::Struct && pv->st ? pv->st.get() : nullptr;
    if (!scr || !params) return true;
    auto num = [&](const char* k, float d) {
        const qb::Value* v = params->find(qbkey::key(k));
        return v ? v->number() : d;
    };
    auto key = [&](const char* k) {
        const qb::Value* v = params->find(qbkey::key(k));
        return v && (v->type == qb::Type::Key || v->type == qb::Type::KeyPtr) ? v->key : 0u;
    };
    bool cycle = false;
    for (const qb::Item& it : params->items) {
        if (!it.name && it.value.key == qbkey::key("Cycle")) cycle = true;
        if (it.name == qbkey::key("Cycle")) cycle = it.value.number() != 0;
    }
    static const bool log = SDL_getenv("GD06_BANDCLIPLOG") != nullptr;
    if (scr->key == qbkey::key("play_simple_anim")) {
        // play_simple_anim {Anim [Cycle] blendduration (0.0)} [C script].
        const bool ok = a->playSimple(key("Anim"), cycle, num("blendduration", 0.0f), t);
        if (log || !ok)
            SDL_Log("band: %.0f ms %s play_simple_anim %s%s", t, qbkey::names().get(member).c_str(), qbkey::names().get(key("Anim")).c_str(),
                    ok ? "" : " (no such clip)");
    } else if (scr->key == qbkey::key("Transition_PlayAnim_Spawned")) {
        // A zone table's Transition_PlayAnim on a band member (Nine Lives' DMCIntro:
        // vocalist GH3_Singer_DMC_Singi_intro_thrust, with the camera rig's
        // GH3_CAMERA_DMC_Singi_intro_thrust): GameObj_PlayAnim, wait, Cycle 0:
        // once, the last frame held [C scripts guitar_transitions.qb].
        a->playClip(key("Anim"), key("stance"), cycle, t);
        if (log) SDL_Log("band: %.0f ms %s Transition_PlayAnim %s", t, qbkey::names().get(member).c_str(), qbkey::names().get(key("Anim")).c_str());
    } else if (scr->key == qbkey::key("play_special_anim")) {
        // play_special_anim {stance (Stance_A) Anim blendduration (0.2) disable_arms (2)} [C script].
        const uint32_t st = key("stance");
        a->playSpecial(st ? st : qbkey::key("Stance_A"), key("Anim"), t, num("blendduration", 0.2f), int(num("disable_arms", 2)));
    }
    return true;
}

void VenueStage::resetTransitionLighting() {
    // start_gem_scroller runs Reset_Transition_FXandLighting once the song's
    // transition starts: for z_hof, z_Fenway, z_MaxsKC, z_JPPlay, z_soundcheck,
    // z_nine_lives and z_Nipmuc it disables the `defaultgroup` light group
    // (popworldlights; disablelightgroup {name = defaultgroup}) [C scripts:
    // guitar_gems.qb start_gem_scroller, misclightutils.qb]. That group holds the zones'
    // transition and encore FX lights (z_MaxsKC: FX_BandTrans_NegLight_01 at
    // intensity -5 and the Encore_Lightning lights, Flash_01 at 3); only the
    // zones' own FX scripts switch it on again for a moment (the band
    // entrance, the encore lightning). Left on, the negative light darkened
    // every front and floor and the lightning was every band member's key
    // light (#199).
    // GD06_LIGHTGROUP_LEGACY=1 (development aid): the group stays on, as before #199.
    static const bool groupLegacy = SDL_getenv("GD06_LIGHTGROUP_LEGACY") != nullptr;
    for (const char* z : {"z_hof", "z_Fenway", "z_MaxsKC", "z_JPPlay", "z_soundcheck", "z_nine_lives", "z_Nipmuc"})
        if (!groupLegacy && SDL_strcasecmp(venue_->zone.c_str(), z) == 0) lights_.disableGroup(qbkey::key("defaultgroup"));
}

void VenueStage::starPowerAnim(int p, double) {
    if (p >= 0 && p < 2 && band_) spAnimCuts_[size_t(p)] = cameras_.cuts();
}

void VenueStage::advance(double ms) {
    if (!venue_) return;
    if (band_) {
        perf::Scope ps(perf::AdvBand);
        band_->advance(ms);
    }
    if (crowd_) {
        perf::Scope ps(perf::AdvCrowd);
        crowd_->advance(ms);
    }
    if (particles_) {
        perf::Scope ps(perf::AdvParticles);
        particles_->advance(ms);
    }
    perf::Scope perfShow(perf::AdvShow);
    cameras_.update(ms, perf_);
    // handle_star_power: at the next camera cut (CameraCuts_StartCallback),
    // the Starpower anim once, cut in, the arms on; then Stance_A's idle
    // [C scripts handle_star_power, play_special_anim; I: player 1's band
    // member the guitarist, player 2's the bassist]. [I: UNKNOWN in the spec]
    // it starts at the cut's own time, not this frame's, so it is the same at
    // any frame rate (--stagetest); the original may use the callback's game frame.
    for (int p = 0; p < 2; ++p)
        if (spAnimCuts_[size_t(p)] >= 0 && cameras_.cuts() != spAnimCuts_[size_t(p)] && band_) {
            spAnimCuts_[size_t(p)] = -1;
            const double at = std::min(ms, cameras_.shot().start);
            band_->playSpecial(p == 0 ? band::Role::Guitarist : band::Role::Bassist, qbkey::key("Stance_A"), qbkey::key("Starpower"), at,
                               0.0f, 0);
        }
}

namespace {

// GH3's shadow map parameters, ResetShadowMapParams (822B2DA0) and the
// statics around 8291D708..8291D770, as guitar_startup leaves them
// (SetShadowMapParams far = 16) [C: default.xex; the scripts]:
// - each cascade ends at a camera depth that moves between `near` / `far`
//   (8291D764: 13, 16) and 8291D748 (6.5, 19) by |the view direction . the
//   shadow direction| (5850: a cascade's far depth = d764 + (max(d748, d764)
//   - d764) x |cos|, in GH3's view space looking down -z): 13 .. 6.5 m and 16 m;
//   cascade 0 starts at the camera's near plane, cascade 1 where 0 ends;
// - the shadow fades out (c141.zw) from far - farblend (3) to far: 13 .. 16 m;
// - each cascade's light projection (822B4870) is a light-space perspective
//   shadow map (LiSPSM): the slice's corners in a light basis (y towards
//   the light, z the view direction's part across the light), the
//   projection's centre n = (8291D754: 4 / 16 + the slice's near depth) /
//   sin(view, light) behind the slice along z, its near plane bottom / top
//   lightdist - lightfar / lightdist - lightnear (400 - 1000, 400 - 5) along
//   the light, then remapped so the map's v is the warped z and its depth
//   the light axis (2.0 / -1 / 0.5 / -0.5) [C: 82236568 is
//   D3DXMatrixPerspectiveOffCenterRH, 822366D8 its orthographic one, used
//   when sin < 0.01];
// - the casters' depth bias (GetShadowMapBias, 8291E644): single_sided 64 /
//   1280, double_sided 1200 / 1600, x 2^-24 (8291F168) as the depth-bias
//   render state (823DCC48), slopes 0.
constexpr float kCascadeFar[2] = {13.0f, 16.0f};   // 8291D764 (near, far)
constexpr float kCascadeFarAlong[2] = {6.5f, 19.0f};  // 8291D748
constexpr float kFarBlend = 3.0f;                   // 8291D710
constexpr float kNearBlend[2] = {0.5f, 1.0f};       // 8291D708 -> c141.xy
constexpr float kLispsmN[2] = {4.0f, 16.0f};        // 8291D754
constexpr float kLightDist = 400, kLightNear = 5, kLightFar = 1000;  // 8291D718..20
constexpr float kBias[2] = {64.0f / 16777216.0f, 1280.0f / 16777216.0f};        // single_sided x 2^-24
constexpr float kBiasDouble[2] = {1200.0f / 16777216.0f, 1600.0f / 16777216.0f};  // double_sided x 2^-24
constexpr int kCascadeSize[2] = {1024, 512};        // tod_profiles' shadow_map_size

gfx::Vec3 toG(const venue::Vec3& v) { return {v[0], v[1], v[2]}; }

// One cascade's world -> Direct3D clip matrix (the map's u = x, v = -y,
// depth = z, after the divide) for the camera slice [zNear, zFar] [C: the
// steps of 822B4870; I: GH3's own camera near plane, the basis' signs].
gfx::Mat4 cascadeMatrix(const venue::CamPose& cam, float aspect, float zNear, float zFar, const gfx::Vec3& lightDir, float lispsmN) {
    const gfx::Vec3 fwd = toG(venue::rotate(cam.rot, {0, 0, 1}));
    const gfx::Vec3 up = toG(venue::rotate(cam.rot, {0, 1, 0}));
    const gfx::Vec3 right = toG(venue::rotate(cam.rot, {-1, 0, 0}));
    const gfx::Vec3 eye = toG(cam.pos);
    const gfx::Vec3 Y = lightDir * -1.0f;  // towards the light
    const gfx::Vec3 back = fwd * -1.0f;    // GH3's camera z
    gfx::Vec3 Z = back - Y * gfx::dot(back, Y);
    if (gfx::dot(Z, Z) > 1e-4f) Z = gfx::normalize(Z);
    else Z = up * -1.0f;  // looking along the light: the camera's -y [C]
    const gfx::Vec3 X = gfx::cross(Y, Z);
    const float sinG = std::fabs(gfx::dot(back, Z));
    gfx::Mat4 basis;
    const gfx::Vec3 rows[3] = {X, Y, Z};
    for (int r = 0; r < 3; ++r) basis.at(r, 0) = rows[r].x, basis.at(r, 1) = rows[r].y, basis.at(r, 2) = rows[r].z;
    // The slice's corners in light space and their box.
    const float tx = std::tan(cam.fov * 3.14159265f / 360.0f), ty = tx / aspect;
    gfx::Vec3 c[8];
    for (int i = 0; i < 8; ++i) {
        const float d = (i & 4) ? zFar : zNear;
        // (a lens shift moves the slice's x range: the Enhanced backdrop's)
        const float sx = (i & 1) ? 1.0f - VenueView::lensShiftX : -1.0f - VenueView::lensShiftX;
        const gfx::Vec3 w = eye + fwd * d + right * (sx * d * tx) + up * (((i & 2) ? 1.0f : -1.0f) * d * ty);
        c[i] = basis.transformPoint(w);
    }
    gfx::Vec3 lo = c[0], hi = c[0];
    for (const gfx::Vec3& p : c) {
        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
        hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
    }
    const float cx = (lo.x + hi.x) * 0.5f, cy = (lo.y + hi.y) * 0.5f;
    const float b = kLightDist - kLightFar, t = kLightDist - kLightNear;
    gfx::Mat4 proj, view;
    if (sinG > 0.01f) {
        const float n = std::max((lispsmN + zNear) / sinG, 0.0f), f = n + (hi.z - lo.z);
        view = gfx::Mat4::translation(-cx, -cy, -(hi.z + n)) * basis;
        float l = 1e30f, r = -1e30f;
        for (const gfx::Vec3& p : c) {
            const float x = (p.x - cx) * n / (hi.z + n - p.z);
            l = std::min(l, x), r = std::max(r, x);
        }
        proj.at(0, 0) = 2 * n / (r - l), proj.at(0, 2) = (l + r) / (r - l);
        proj.at(1, 1) = 2 * n / (t - b), proj.at(1, 2) = (t + b) / (t - b);
        proj.at(2, 2) = f / (n - f), proj.at(2, 3) = n * f / (n - f);
        proj.at(3, 2) = -1, proj.at(3, 3) = 0;
    } else {
        const float l = lo.x - cx, r = hi.x - cx, f = hi.z - lo.z;
        view = gfx::Mat4::translation(-cx, -cy, -hi.z) * basis;
        proj.at(0, 0) = 2 / (r - l), proj.at(0, 3) = (l + r) / (l - r);
        proj.at(1, 1) = 2 / (t - b), proj.at(1, 3) = (t + b) / (b - t);
        proj.at(2, 2) = 1 / (0 - f), proj.at(2, 3) = 0;
    }
    // The map's v from the warped z (0..1 -> -1..1), its depth from the
    // light axis (y -1..1 -> 1..0: nearer the light, smaller).
    gfx::Mat4 remap;
    remap.at(1, 1) = 0, remap.at(1, 2) = 2, remap.at(1, 3) = -1;
    remap.at(2, 1) = -0.5f, remap.at(2, 2) = 0, remap.at(2, 3) = 0.5f;
    return remap * proj * view;
}

}  // namespace

void VenueStage::shadowPass(double ms, const venue::CamPose& cam) {
    view_->setShadow(gh3shader::DynamicShadow{});
    if (band_ && band_->view()) band_->view()->setShadow(gh3shader::DynamicShadow{});
    shadowDraws_ = {};
    if (!shadow_[0] || !shadow_[1] || !band_ || !device_) return;
    // The shadow light: the strongest of the band group's directional lights
    // pointing down, by their own colour and intensity, chosen once and kept
    // [C: the shadow pass (82384BB8) reads one global direction (822B84B0),
    // set only by SetShadowDir / SetShadowDirFromLight (822B9788), never per
    // frame; I: SetShadowDirFromLight is not called by the zones' scripts and
    // the default direction is not known]. It was chosen each frame from the
    // light show's state: in z_prison it switched between three lights every
    // half second and the band's shadows jumped direction (GD06-103).
    const venue::Venue& v = *venue_;
    if (shadowLight_ < 0) {
        float bestPower = 0;
        for (size_t i = 0; i < v.lights.size() && i < lightState_.size(); ++i) {
            const venue::Light& l = v.lights[i];
            if (l.type != venue::LightType::Directional || l.group != qbkey::key("band") || l.dir[1] > -0.2f) continue;
            if (!lights_.lightOn(l)) continue;
            const float p = l.intensity * (l.color[0] + l.color[1] + l.color[2]);
            if (p > bestPower) bestPower = p, shadowLight_ = int(i);
        }
    }
    int best = shadowLight_;
    static const bool log = SDL_getenv("GD06_SHADOW_LOG") != nullptr;
    // SetShadowDirFromLight (a zone's node script) names it outright [C scripts].
    if (particles_ && particles_->shadowLight)
        for (size_t i = 0; i < v.lights.size(); ++i)
            if (v.lights[i].name == particles_->shadowLight) {
                best = int(i);
                gh3shader::setShadowDirFromLight({v.lights[i].dir[0], v.lights[i].dir[1], v.lights[i].dir[2]});
            }
    if (log) SDL_Log("shadow: light %s", best >= 0 ? qbkey::names().get(v.lights[size_t(best)].name).c_str() : "none");
    // The maps are drawn along the engine's global shadow direction S, the
    // one the receivers' c140 = -S reads (startup (-1, -1, 1) / sqrt 3, kept
    // at Max's KC; SetShadowDir / SetShadowDirFromLight change it) [M:
    // research floor_r5 Q1: "the shadow-map setup uploads c140 = -S"; I:
    // the maps' direction is that S]. It was the strongest band light's, so
    // the maps and the receivers' c140 disagreed (#216: the band's shadows
    // and the stageonly pools they cut). GD06_SHADOW_DIR_LEGACY=1
    // (development aid): the band light's, as before.
    static const bool dirLegacy = SDL_getenv("GD06_SHADOW_DIR_LEGACY") != nullptr;
    venue::Vec3 d{};
    if (!dirLegacy) {
        const gfx::Vec3 sv = gh3shader::shadowDir();
        d = {sv.x, sv.y, sv.z};
        if (log) SDL_Log("shadow: direction S (%.4f %.4f %.4f)", d[0], d[1], d[2]);
    } else {
        if (best < 0) return;
        d = v.lights[size_t(best)].dir;
    }
    const float dl = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (dl < 1e-6f) return;
    const gfx::Vec3 dir{d[0] / dl, d[1] / dl, d[2] / dl};
    // GH3's two cascades along the camera's view (the constants above). The
    // camera's near plane is the port's (0.05, VenueView::cameraGlobals) [I].
    const gfx::Vec3 fwd = toG(venue::rotate(cam.rot, {0, 0, 1}));
    const float cosVL = std::fabs(gfx::dot(fwd, dir));
    float slice[3] = {0.05f, 0, 0};
    for (int i = 0; i < 2; ++i)
        slice[i + 1] = kCascadeFar[i] + (std::min(kCascadeFarAlong[i], kCascadeFar[i]) - kCascadeFar[i]) * cosVL;
    static const float biasScale = SDL_getenv("GD06_SHADOW_BIAS") ? float(std::atof(SDL_getenv("GD06_SHADOW_BIAS"))) : 1.0f;  // development aid
    static const float intensity = SDL_getenv("GD06_SHADOW_INTENSITY") ? float(std::atof(SDL_getenv("GD06_SHADOW_INTENSITY"))) : 0.35f;
    gfx::RenderDevice& dev = *device_;
    const gfx::TargetId oldTarget = dev.currentTarget();
    int vx, vy, vw, vh;
    dev.currentViewport(vx, vy, vw, vh);
    gh3shader::DynamicShadow s;
    s.blend[0] = kNearBlend[0], s.blend[1] = kNearBlend[1];
    s.fadeStart = kCascadeFar[1] - kFarBlend, s.fadeEnd = kCascadeFar[1];
    s.intensity = intensity;
    for (int i = 0; i < 2; ++i) {
        const gfx::Mat4 vp = cascadeMatrix(cam, 16.0f / 9.0f, slice[i], slice[i + 1], dir, kLispsmN[i]);
        // The casters draw upside down: the receivers' v = 0.5 - 0.5 y reads
        // OpenGL target rows bottom up (their shaders convert the depth).
        gfx::Mat4 flip;
        flip.at(1, 1) = -1;
        // GH3 biases the casters' depth (the depth-bias render state,
        // 823DCC48) by GetShadowMapBias's value for the material's sides:
        // single_sided 64 / 1280, double_sided 1200 / 1600 x 2^-24 [C]. The
        // band's casters draw cull none (both faces into the map: BandView),
        // so they take the double_sided values [I: GH3's choice by the
        // caster's cull state]. With the single-sided 64 on cascade 0 for
        // them, ~60-85 % of the band's lit surface changed depth by more
        // than the bias within a texel and shadowed itself in grey stripes
        // (GD06-119; BandView::AcneProbe, --venuetest). The bias is added to
        // the casters' depth here (z + b w: + b after the divide), as GH3
        // does; the receivers compare unbiased.
        auto casterGlobals = [&](float b) {
            gfx::Mat4 bias;
            bias.at(2, 3) = b * biasScale;
            const gfx::Mat4 m = bias * flip * vp;
            gh3shader::Globals g;
            g.setMatrix(gh3shader::kRegView, gfx::Mat4::identity(), 4);
            g.setMatrix(gh3shader::kRegProjection, m, 4);
            g.setMatrix(gh3shader::kRegViewProj, m, 4);
            g.setMatrix(gh3shader::kRegInvView, gfx::Mat4::identity(), 4);
            g.set(gh3shader::kRegDistanceLodScaler, 1, 0, 0, 0);
            return g;
        };
        const gh3shader::Globals g = casterGlobals(kBias[i]), g2 = casterGlobals(kBiasDouble[i]);
        dev.setTarget(shadow_[size_t(i)]);
        dev.setViewport(0, 0, kCascadeSize[i], kCascadeSize[i]);
        const float white[4] = {1, 1, 1, 1};
        dev.clear(white, true);
        // The acne probe (cascade 0, where the skinning happens): GD06_SHADOW_LOG, --venuetest.
        BandView::AcneProbe probe;
        const bool probing = i == 0 && band_->view() && (log || acneProbe);
        if (probing) {
            probe.vp = vp, probe.size = float(kCascadeSize[i]);
            probe.bias[0] = kBias[i] * biasScale, probe.bias[1] = kBiasDouble[i] * biasScale, probe.oldBias = kBias[i];
            band_->view()->setAcneProbe(&probe);
        }
        band_->drawShadow(ms, g, v, lightState_, lights_, &g2);
        if (probing) {
            band_->view()->setAcneProbe(nullptr);
            acne.area += probe.area, acne.prone += probe.prone, acne.proneOld += probe.proneOld;
            if (log && probe.area > 0)
                SDL_Log("shadow: acne-prone %.1f %% of the band's lit texels (%.1f %% with the old bias)", 100.0 * probe.prone / probe.area,
                        100.0 * probe.proneOld / probe.area);
        }
        if (band_->view()) shadowDraws_[size_t(i)] = band_->view()->stats().drawsLastFrame;
        s.tex[i] = dev.targetDepth(shadow_[size_t(i)]);
        s.vp[i] = vp;
        s.size[i] = float(kCascadeSize[i]);
    }
    dev.setTarget(oldTarget);
    dev.setViewport(vx, vy, vw, vh);
    if (log)
        for (const Band::Entry& e : band_->members()) {
            if (!e.placed) continue;
            std::string where;
            for (int i = 0; i < 2; ++i) {
                const gfx::Mat4& m = s.vp[i];
                const float p[4] = {e.root.m[3], e.root.m[7], e.root.m[11], 1};
                float q[4];
                for (int r = 0; r < 4; ++r) q[r] = m.at(r, 0) * p[0] + m.at(r, 1) * p[1] + m.at(r, 2) * p[2] + m.at(r, 3) * p[3];
                char buf[96];
                std::snprintf(buf, sizeof buf, " c%d u %.3f v %.3f z %.5f", i, 0.5f + 0.5f * q[0] / q[3], 0.5f - 0.5f * q[1] / q[3], q[2] / q[3]);
                where += buf;
            }
            SDL_Log("shadow: slices %.2f %.2f %.2f, member at%s", slice[0], slice[1], slice[2], where.c_str());
        }
    view_->setShadow(s);
    if (band_->view()) band_->view()->setShadow(s);
}

void VenueStage::draw(double ms) {
    if (!view_) return;
    // Transition_StopRendering .. StartRendering: nothing drawn (the intro's first 100 ms).
    if (ms >= noRenderFrom_ && ms < noRenderTo_) return;
    perf::Scope perfAll(perf::Venue);
    // This stage's lens shift for every pass of the frame, none after it.
    struct ShiftScope {
        explicit ShiftScope(float x) { VenueView::lensShiftX = x; }
        ~ShiftScope() { VenueView::lensShiftX = 0; }
    } shiftScope(lensShift_);
    // Enhanced's chain: on when any of its effects is (and it has not failed).
    const bool chain = post.any() && device_ && !(enh_ && enh_->failed());
    float internalScale = 1.0f;
    if (internalHeight > 0 && device_) {
        int vx, vy, vw, vh;
        device_->currentViewport(vx, vy, vw, vh);
        if (vh > 0) internalScale = float(internalHeight) / float(vh);
    }
    const bool fx = fxReady_ && fx_.begin(std::clamp(internalScale * (chain ? post.renderScale() : 1.0f), 0.25f, 4.0f));
    if (fx && chain) {
        if (!enh_) enh_ = std::make_unique<gfx::EnhancedFx>(*device_);
        const std::array<float, 2> j = enh_->jitter(post, fx_.sceneW(), fx_.sceneH());
        VenueView::jitterX = j[0], VenueView::jitterY = j[1];
    } else {
        VenueView::jitterX = VenueView::jitterY = 0;
    }
    lights_.evaluate(ms, lightState_);
    const venue::CamPose cam = hasFixedCam_ ? fixedCam_ : cameras_.pose(ms);
    {
        perf::Scope ps(perf::Shadow);
        shadowPass(ms, cam);
    }
    if (crowd_) {
        perf::Scope ps(perf::Crowd);
        crowd_->render(ms, cam, *venue_, lightState_, lights_);
        for (uint32_t card : hide_) view_->setOverride(card, crowd_->texture(card));
    }
    view_->setTime(ms / 1000.0);
    {
        const bool on = !lighterNodes_.empty() && lightersOn(ms);
        const std::vector<uint32_t>* ln = &lighterNodes_;
        const Particles* pt = particles_.get();
        view_->setNodeVisibility([ln, on, pt](uint32_t node) {
            if (std::find(ln->begin(), ln->end(), node) != ln->end()) return on ? 1 : 0;
            return pt ? pt->visibility(node) : -1;
        });
    }
    if (particles_) {
        Particles* pt = particles_.get();
        view_->setNodeMotion([pt, ms](uint32_t node, gfx::Mat4& d) { return pt->nodeMotion(node, ms, d); });
    }
    {
        perf::Scope ps(perf::VenueMeshes);
        view_->draw(cam, lightState_, lights_);
    }
    if (band_) {
        perf::Scope ps(perf::Band);
        band_->draw(ms, cam, *venue_, lightState_, lights_);
        // The followtarget housings (the hotspots over Guitarist, Bassist,
        // vocalist): the member's bone_pelvis world position, as this frame
        // poses it; the housings chase it in x / z (research r9 Q2).
        static const uint32_t kPelvis = qbkey::key("Bone_Pelvis");
        for (const Band::Entry& e : band_->members()) {
            if (!e.placed || !e.model) continue;
            venue::Vec3 p{e.root.m[3], e.root.m[7], e.root.m[11]};
            band_->bonePos(e.model->member.object, kPelvis, p);
            lights_.setFollowPos(e.model->member.object, p);
        }
    }
    if (peds_) {
        perf::Scope ps(perf::Peds);
        peds_->draw(ms, cam, *venue_, lightState_, lights_, particles_.get());
    }
    {
        perf::Scope ps(perf::Lights);
        static const bool noProjectors = SDL_getenv("GD06_NO_PROJECTORS") != nullptr;  // development aid: compare without them
        if (!noProjectors) view_->drawProjectors(cam, lights_);
        view_->drawVolumes(cam, lights_);
        static const bool noRays = SDL_getenv("GD06_NO_RAYTRACE") != nullptr;  // development aid: compare without the `volume` beams
        if (fx && !noRays && view_->hasRaytraced()) view_->drawRaytraced(cam, lights_, fx_.depthSnapshot());
    }
    perf::Scope perfParticles(perf::Particles);
    if (particles_) particles_->draw(cam, ms);
    // gd02's extras (EnhancedLights) work in GH2's space (z up, ~44 units a
    // metre): the band's feet and the camera mapped there, and back by the matrix [I].
    constexpr float kU = 44.0f;
    auto to02 = [](const venue::Vec3& p, float k) { return gfx::Vec3{p[0] * k, p[2] * k, p[1] * k}; };
    auto lightsView = [&] {
        gh3shader::Globals g;
        gfx::Mat4 vp;
        VenueView::cameraGlobals(cam, device_->info().clipDepthZeroToOne, ms / 1000.0, g, &vp);
        // cameraGlobals projects to Direct3D's depth (0..w), which GH3's
        // shaders convert; the extras' own shader does not: on OpenGL their
        // depth fell from -1..1 to 0..1 (behind everything nearer than the
        // far half), so the floor discs (All Band Mates Cast Shadows, the
        // pools) failed the depth test and the dust nearly all did (GD06-118).
        if (!device_->info().clipDepthZeroToOne)
            for (int c = 0; c < 4; ++c) vp.at(2, c) = 2 * vp.at(2, c) - vp.at(3, c);
        gfx::Mat4 back;  // GH2 space -> GH3 world
        back.at(0, 0) = 1 / kU, back.at(1, 1) = 0, back.at(2, 2) = 0, back.at(1, 2) = 1 / kU, back.at(2, 1) = 1 / kU;
        gfx::LightsView lv;
        lv.viewProj = vp * back;
        lv.pos = to02(cam.pos, kU);
        lv.right = to02(venue::rotate(cam.rot, {-1, 0, 0}), 1);
        lv.up = to02(venue::rotate(cam.rot, {0, 1, 0}), 1);
        return lv;
    };
    // The Tesla Star Power's bolts (Create / SetTeslaEffectObject: width =
    // 0.15 x the length, the zigzag) [C script Create_StarPower_TeslaFX; I: the look].
    if (device_ && particles_ && !particles_->teslas.empty()) {
        std::vector<gfx::EnhancedLights::Bolt> bolts;
        for (const auto& [name, t] : particles_->teslas)
            bolts.push_back({to02(t.start, kU), to02(t.end, kU), std::min(t.width, 1.5f) * kU * 0.2f, name, {t.color[0], t.color[1], t.color[2]}});
        if (!extras_) extras_ = std::make_unique<gfx::EnhancedLights>(*device_);
        // About 1 cm thick in a 2.5 cm glow (the original's thin lines) [I: Xenia frames].
        extras_->drawBolts(bolts, lightsView(), float(ms / 1000.0), 0.0045f * kU, 0.013f * kU);
        teslaFrames += 1;
    }
    if (extras.any() && band_ && device_) {
        std::vector<gfx::Vec3> feet;
        for (const Band::Entry& e : band_->members()) {
            if (!e.placed) continue;
            // The floor under the member: its toes. The waypoint (the model's
            // origin) sits below the stage's floor in the venues, so the
            // extras' floor discs (All Band Mates Cast Shadows, the pools)
            // drew under it, hidden (GD06-118) [I].
            venue::Vec3 p{e.root.m[3], e.root.m[7], e.root.m[11]}, toe;
            float floorY = 1e9f;
            for (const char* bone : {"Bone_Toe_L", "Bone_Toe_R"})
                if (e.model && band_->bonePos(e.model->member.object, qbkey::key(bone), toe)) floorY = std::min(floorY, toe[1]);
            if (floorY < 1e8f) p[1] = floorY;
            feet.push_back(to02(p, kU));
        }
        const gfx::LightsView lv = lightsView();
        if (!extras_) extras_ = std::make_unique<gfx::EnhancedLights>(*device_);
        extras_->draw(extras, feet, lv, false, float(ms / 1000.0));
    }
    perfParticles.stop();
    perf::Scope perfFx(perf::ScreenFx);  // GH3's screen effects and Enhanced's chain, to the end
    if (fx) {
        // venue_DOF: the shot's dof (a DOF_*_tod_manager's screen_FX[0]), else
        // DOF_Off_TOD_Manager's, set when the cut starts [C CameraCuts_StartCallback].
        screenfx::Params p = fxParams_;
        if (globals_) screenfx::readDof(*globals_, cameras_.shot().dof, p);
        // ScreenFlash (z_prison's flares): FlashBS on the venue viewport, a
        // bright_sat of its own after the TOD's [C scripts misclightutils.qb].
        if (float b = 1, c = 1; particles_ && particles_->flash(ms, b, c)) {
            screenfx::BrightSat& bs = p.brightSat[1];
            bs = screenfx::BrightSat{};
            bs.on = true, bs.brightness = b, bs.contrast = c;
            ++flashFrames;
        }
        // A zone script's own bright_sat instance (z_MaxsKC's encore blue
        // filter, z_MaxsKC_Encore_ScreenFX), after the TOD's [C scripts; I: the order].
        if (particles_)
            for (const auto& [name, fxp] : particles_->screenFxInstances()) {
                const qb::Value* type = fxp.find(qbkey::key("Type"));
                if (!type || type->key != qbkey::key("bright_sat")) continue;
                screenfx::Params one;
                int slot = 0;
                screenfx::readEntry(fxp, one, slot);
                p.brightSat[2] = one.brightSat[0];
            }
        p.nearZ = 0.05f, p.farZ = 4000.0f;  // VenueView::globals' projection
        // Enhanced > Bokeh Effect: GH3's depth of field off, as is, or twice as strong [I].
        // None / Light / Medium (as is) / Strong / Stronger [I: the scale].
        static constexpr float kBokeh[5] = {0, 0.6f, 1, 1.5f, 2};
        if (post.bokeh <= 0) p.dof.on = false;
        else p.dof.blurRadius *= kBokeh[std::min(post.bokeh, 4)];
        if (!post.original) p.bloom.on = false, p.brightSat[0].on = p.brightSat[1].on = p.brightSat[2].on = false;  // Remove All Effects
        if (!post.gameBloom) p.bloom.on = false;  // Enhanced > Bloom: None
        // GD06_BLOOM=0 (development aid): GH3's simple_bloom off, to measure its halo.
        if (static const bool noBloom = SDL_getenv("GD06_BLOOM") && SDL_getenv("GD06_BLOOM")[0] == '0'; noBloom) p.bloom.on = false;
        VenueView::jitterX = VenueView::jitterY = 0;
        bool chained = false;
        if (chain && enh_) {
            const int sw = fx_.sceneW(), sh = fx_.sceneH();
            if (!ldr_ || ldrW_ != sw || ldrH_ != sh) {
                if (ldr_) device_->destroyTarget(ldr_);
                std::string err;
                gfx::TargetDesc d;
                d.width = sw, d.height = sh;
                ldr_ = device_->createTarget(d, err);
                ldrW_ = sw, ldrH_ = sh;
            }
            if (ldr_) {
                fx_.end(p, ldr_);
                gfx::PostFrame f;
                gh3shader::Globals g;
                gfx::Mat4 vp;
                VenueView::cameraGlobals(cam, false, ms / 1000.0, g, &vp);
                f.viewProj = vp, f.hasCamera = true;
                f.timeSec = float(double(SDL_GetTicksNS()) / 1e9);
                // Blur on Star Power: in over 0.4 s, out over 0.6 s (gd02's) [I].
                const double now = double(SDL_GetTicksNS()) / 1e9;
                const float dt = starBlurAt_ > 0 ? float(std::clamp(now - starBlurAt_, 0.0, 0.1)) : 0.0f;
                starBlurAt_ = now;
                starBlur_ = std::clamp(starBlur_ + (starPowerOn_ ? dt / 0.4f : -dt / 0.6f), 0.0f, 1.0f);
                f.starBlur = starBlur_;
                int ox, oy, ow, oh;
                fx_.outerViewport(ox, oy, ow, oh);
                chained = enh_->process(device_->targetTexture(ldr_), fx_.sceneDepth(), sw, sh, ox, oy, ow, oh, post, f, fx_.outer());
                if (!chained) SDL_Log("enhanced fx: the chain failed; the venue is drawn without it");
            }
        }
        if (!chained) fx_.end(p);
    }
}
