// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/band.h"

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_stdinc.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <exception>

#include "data/disc.h"
#include "data/havok.h"
#include "data/pak.h"
#include "data/qbkey.h"
#include "data/venue.h"
#include "devaids/perf.h"
#include "game/chart.h"
#include "script/globals.h"

namespace {

constexpr uint32_t K(const char* s) { return qbkey::key(s); }
uint32_t keyOf(const qb::Value* v) { return v && (v->type == qb::Type::Key || v->type == qb::Type::KeyPtr) ? v->key : 0; }

// get_start_node_id: <zone>_TRG_Waypoint_<member>_start (one player:
// guitarist, bassist, drummer, vocalist) [C script].
const char* waypointName(band::Role r) {
    switch (r) {
    case band::Role::Guitarist: return "_TRG_Waypoint_guitarist_start";
    case band::Role::Bassist: return "_TRG_Waypoint_bassist_start";
    case band::Role::Drummer: return "_TRG_Waypoint_drummer_start";
    case band::Role::Vocalist: return "_TRG_Waypoint_vocalist_start";
    }
    return "";
}

}  // namespace

bool Band::start(const Disc& disc, const Globals& g, const venue::Venue& v, const Chart& chart, uint32_t songKey,
                 const venue::PerfTimeline* perf, double startMs, std::string& error) {
    return startWith(disc, g, &v, chart, band::chooseBand(g, v.zone, songKey), perf, startMs, error);
}

bool Band::startWith(const Disc& disc, const Globals& g, const venue::Venue* v, const Chart& chart, const std::vector<band::Member>& chosen,
                     const venue::PerfTimeline* perf, double startMs, std::string& error) {
    members_.clear();
    view_.reset();
    songFiles_.clear();
    try {
        lib_ = band::Library::shared(disc);
        shaderLib_ = gh3shader::library(disc);
    } catch (const std::exception& e) {
        error = std::string("band: ") + e.what();
        return false;
    }
    // The song's performance events (<song>_performance in songs\<song>.mid.qb).
    std::vector<const qb::Struct*> perfEvents;
    const std::string songPak = "DATA/COMPRESSED/SONGS/" + chart.song + "_song.pak.xen";
    if (!chart.song.empty() && disc.exists(songPak)) {
        try {
            const auto pakShared = Pak::shared(disc, songPak);
            const Pak& pak = *pakShared;
            for (const PakEntry& e : pak.entries()) {
                if (e.type != K(".qb")) continue;
                auto [p, size] = pak.data(e);
                songFiles_.push_back(qb::decode(p, size));
            }
        } catch (const std::exception& e) {
            SDL_Log("band: %s: %s", songPak.c_str(), e.what());
        }
        for (const qb::File& f : songFiles_)
            if (const qb::Value* pv = f.find(qbkey::key(chart.song + "_performance")); pv && pv->type == qb::Type::Array && pv->arr)
                for (const qb::Value& e : pv->arr->values)
                    if (e.type == qb::Type::Struct && e.st) perfEvents.push_back(e.st.get());
    }
    // The bassist plays the guitar part when the song's bassist is Morello or Slash [C script].
    bool bassGuitar = false;
    for (const band::Member& m : chosen)
        if (m.role == band::Role::Bassist && (m.profileName == "Morello" || m.profileName == "Slash")) bassGuitar = true;

    // The parts the bass-type members read (stage.md 3.3): the Rhythm member
    // the aux_ expert notes and the rhythm fret notes (84-93); with the song's
    // rhythm_track = 1 the bassist reads aux_ and the Rhythm member rhythm_
    // [C scripts Strum_iterator, FretPos_iterator; data <song>_song_aux_Expert].
    std::vector<ChartNote> auxNotes;
    for (const qb::File& f : songFiles_)
        if (const qb::Value* a = f.find(qbkey::key(chart.song + "_song_aux_Expert")); a && a->type == qb::Type::Array && a->arr) {
            const auto& vals = a->arr->values;
            for (size_t i = 0; i + 2 < vals.size(); i += 3) {
                ChartNote n;
                n.time = int32_t(vals[i].number()), n.length = int32_t(vals[i + 1].number());
                n.frets = uint8_t(int32_t(vals[i + 2].number()) & 0x1f);
                auxNotes.push_back(n);
            }
            break;
        }
    bool rhythmTrack = false;
    if (const qb::Value* props = g.find(K("gh3_songlist_props")); props && props->type == qb::Type::Struct && props->st)
        if (const qb::Value* ss = g.field(*props->st, qbkey::key(chart.song)); ss && ss->type == qb::Type::Struct && ss->st)
            if (const qb::Value* rt = ss->st->find(K("rhythm_track"))) rhythmTrack = rt->number() == 1;

    members_.reserve(chosen.size());
    for (const band::Member& m : chosen) {
        Entry e;
        e.model = band::loadModel(disc, g, *lib_, m, chart.song, error);
        if (!e.model) {
            // A single member that fails to load must not blank the whole band
            // (one missing per-venue Aerosmith rig left the stage empty). Skip
            // it and keep the rest; GD06_BAND_STRICT_LEGACY restores GH3's
            // create_band, which aborts the band on any member failure.
            if (SDL_getenv("GD06_BAND_STRICT_LEGACY")) return false;
            SDL_Log("band: skipping %s: %s", m.profileName.empty() ? "a member" : m.profileName.c_str(), error.c_str());
            error.clear();
            continue;
        }
        bandanim::Animator::Setup s;
        s.model = e.model.get();
        s.g = &g;
        s.chart = &chart;
        s.perf = perf;
        s.performance = perfEvents;
        s.seed = m.object ^ qbkey::key(chart.song) ^ m.body;
        s.startMs = startMs;
        s.guitarPart = bassGuitar;
        if (m.object == K("rhythm")) {
            s.fretLo = 84;
            if (!rhythmTrack) s.partNotes = &auxNotes;  // else the rhythm_ part (the default for a bass-type member)
        } else if (m.object == K("bassist") && m.waypoint.empty() && rhythmTrack && !bassGuitar) {
            s.partNotes = &auxNotes;
        }
        if (!e.anim.init(s, error)) return false;
        // The waypoint: position and facing (obj_setorientation dir =
        // GetWaypointDir) [C script create_band_member; I: the model faces its +z].
        bandanim::Xf root;
        if (v)
            if (const venue::Node* n = v->node(v->key(m.waypoint.empty() ? waypointName(m.role) : "_TRG_Waypoint_" + m.waypoint + "_start"))) {
                root.t = {n->pos[0], n->pos[1], n->pos[2]};
                root.q = {n->rot[0], n->rot[1], n->rot[2], n->rot[3]};
                e.placed = true;
            }
        e.root = bandanim::matOf(root);
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) e.root.m[i * 4 + j] *= m.scale;
        // Band_MoveToNode {name node} (`<zone>_TRG_Waypoint_<node>`) and
        // Band_MoveToStartNode {name}: obj_setposition the waypoint's position
        // and obj_setorientation its direction, at once [C scripts
        // guitar_midi_anim_funcs.qb]. Joe Perry goes to the singer's spot in
        // Draw the Line, Let the Music Do the Talking, Love in an Elevator,
        // Toys in the Attic and Train Kept A-Rollin'; DMC to Vocalist_Thrust in
        // King of Rock. They stood at their start node, facing its way (#209).
        // [I: the 2-player and training exits (allow_in_2player) not
        // reproduced; the band here is one player's.] GD06_MOVETONODE_LEGACY=1: none.
        if (v && !SDL_getenv("GD06_MOVETONODE_LEGACY"))
            for (const qb::Struct* ev : perfEvents) {
                const uint32_t scr = keyOf(ev->find(K("scr")));
                if (scr != K("band_movetonode") && scr != K("band_movetostartnode")) continue;
                const qb::Value* pv = ev->find(K("params"));
                const qb::Struct* p = pv && pv->type == qb::Type::Struct && pv->st ? pv->st.get() : nullptr;
                const qb::Value* tv = ev->find(K("time"));
                if (!p || !tv || keyOf(p->find(K("name"))) != m.object) continue;
                std::string node;
                if (scr == K("band_movetostartnode")) {
                    node = m.waypoint.empty() ? std::string(waypointName(m.role)) : "_TRG_Waypoint_" + m.waypoint + "_start";
                } else {
                    const qb::Value* nv = p->find(K("node"));
                    if (!nv || (nv->type != qb::Type::String && nv->type != qb::Type::WString)) continue;
                    node = "_TRG_Waypoint_" + nv->str;
                }
                const venue::Node* n = v->node(v->key(node));
                if (!n) {
                    SDL_Log("band: %s: no waypoint %s", m.profileName.c_str(), node.c_str());
                    continue;
                }
                bandanim::Xf to;
                to.t = {n->pos[0], n->pos[1], n->pos[2]};
                to.q = {n->rot[0], n->rot[1], n->rot[2], n->rot[3]};
                bandanim::Mat34 r = bandanim::matOf(to);
                for (int i = 0; i < 3; ++i)
                    for (int j = 0; j < 3; ++j) r.m[i * 4 + j] *= m.scale;
                e.moves.push_back({double(tv->number()), r});
            }
        if (!e.moves.empty()) {
            std::stable_sort(e.moves.begin(), e.moves.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            e.moves.insert(e.moves.begin(), {-1e18, e.root});  // the start node before the first move
        }
        // The physics world's gravity (0, -9.8, 0) [C 82253B10: 8200E4E4] in
        // model space: R^T (0, -9.8, 0). GH3 places the ragdoll with the
        // object's rotation and position at scale 1 [C 823FF100], so only the
        // rotation counts.
        {
            const float s = std::max(1e-6f, m.scale);
            e.gravity = {e.root.m[4] * -9.8f / s, e.root.m[5] * -9.8f / s, e.root.m[6] * -9.8f / s};
        }
        e.acc = accessorySim(disc, g, m, e.anim.rig(), globalPak_);
        // create_band_member: lightgroup band; the guitarist alt_band [C script; I: alt_band lights add to band's].
        e.lightGroups = {K("band")};
        if (m.role == band::Role::Guitarist) e.lightGroups.push_back(K("alt_band"));
        members_.push_back(std::move(e));
    }
    return true;
}

// The ragdoll: the profile's ragdoll (ragdoll2 for outfit 2) from
// global.pak, its accessory bodies simulated (ragdoll_setaccessorybones
// with the profile's accessory bones) [C scripts].
std::unique_ptr<AccessorySim> Band::accessorySim(const Disc& disc, const Globals& g, const band::Member& m, const bandanim::Rig& rig,
                                                 std::shared_ptr<const Pak>& globalPak) {
    if (!m.profile || SDL_getenv("GD06_NO_RAGDOLL")) return nullptr;
    uint32_t ragKey = 0;
    if (m.outfit == 2)
        if (const qb::Value* r2 = m.profile->find(K("ragdoll2")); r2 && (r2->type == qb::Type::Key || r2->type == qb::Type::KeyPtr)) ragKey = r2->key;
    if (!ragKey)
        if (const qb::Value* r = m.profile->find(K("ragdoll")); r && (r->type == qb::Type::Key || r->type == qb::Type::KeyPtr)) ragKey = r->key;
    // The profile's accessory_bones, else Guitarist_accessory_bones (Steven
    // Tyler ACC_01..13, Joey Kramer ACC_01..10, DMC ACC_01..05) [research r13 d].
    auto global = [&](const qb::Value* v) -> const qb::Value* {
        return v && (v->type == qb::Type::KeyPtr || v->type == qb::Type::Key) ? g.find(v->key) : v;
    };
    std::vector<uint32_t> accBones;
    const qb::Value* ab = global(m.profile->find(K("accessory_bones")));
    if (!ab || ab->type != qb::Type::Array || !ab->arr) ab = g.find(K("Guitarist_accessory_bones"));
    if (ab && ab->type == qb::Type::Array && ab->arr)
        for (const qb::Value& b : ab->arr->values) accBones.push_back(b.key);
    // ragdollcollisiongroup: the profile's ragdoll_collision_group
    // (ragdoll_collision_group2 for outfit 2), 8 bone lists [research r13 a].
    std::vector<std::vector<uint32_t>> groups;
    const qb::Value* cg = m.outfit == 2 ? global(m.profile->find(K("ragdoll_collision_group2"))) : nullptr;
    if (!cg) cg = global(m.profile->find(K("ragdoll_collision_group")));
    if (cg && cg->type == qb::Type::Array && cg->arr)
        for (const qb::Value& list : cg->arr->values) {
            groups.emplace_back();
            if (list.type == qb::Type::Array && list.arr)
                for (const qb::Value& b : list.arr->values) groups.back().push_back(b.key);
        }
    if (ragKey && !accBones.empty()) {
        try {
            if (!globalPak) globalPak = Pak::shared(disc, "DATA/COMPRESSED/ZONES/global.pak.xen");
            if (const PakEntry* re = globalPak->findType(ragKey, K(".rag"))) {
                auto [rp, rs] = globalPak->data(*re);
                const havok::Physics phys = havok::parse(rp, rs);
                auto acc = std::make_unique<AccessorySim>();
                if (acc->init(rig, phys, accBones, groups)) return acc;
            }
        } catch (const std::exception& ex) {
            SDL_Log("band: ragdoll %s: %s", qbkey::names().get(ragKey).c_str(), ex.what());
        }
    }
    return nullptr;
}

bool Band::attach(gfx::RenderDevice& device, std::string& error) {
    if (view_) return true;
    view_ = std::make_unique<BandView>();
    view_->setLibrary(shaderLib_);
    for (Entry& e : members_) {
        e.view = view_->add(device, *e.model, error);
        if (e.view < 0) {
            view_.reset();
            return false;
        }
    }
    return true;
}

void Band::advance(double ms) {
    for (Entry& e : members_) {
        e.anim.advance(ms);
        if (e.moves.size() > 1) {  // Band_MoveToNode (startWith); monotonic, as advance
            size_t i = e.moveAt;
            while (i + 1 < e.moves.size() && e.moves[i + 1].first <= ms) ++i;
            if (i != e.moveAt) {
                e.moveAt = i;
                e.root = e.moves[i].second;
                e.evaluatedAt = -1e18;
                if (SDL_getenv("GD06_BANDCLIPLOG"))
                    SDL_Log("bandclip: %.0f ms %s moves to (%.2f %.2f %.2f)", ms, e.model->member.profileName.c_str(), double(e.root.m[3]),
                            double(e.root.m[7]), double(e.root.m[11]));
            }
        }
    }
    // GD06_BANDCLIPLOG=1 (development aid): each member's body clip and
    // stance when they change (0: no clip, the bind pose: a T-pose).
    static const bool clipLog = SDL_getenv("GD06_BANDCLIPLOG") != nullptr;
    if (clipLog)
        for (Entry& e : members_) {
            const uint32_t c = e.anim.bodyClip(), st = e.anim.stance();
            if (c == e.loggedClip && st == e.loggedStance) continue;
            e.loggedClip = c, e.loggedStance = st;
            SDL_Log("bandclip: %.0f ms %s (%s): stance %s clip %s", ms, qbkey::names().get(e.model->member.object).c_str(),
                    e.model->member.profileName.c_str(), qbkey::names().get(st).c_str(), c ? qbkey::names().get(c).c_str() : "NONE (bind pose)");
        }
}

bool Band::setAtomicHidden(uint32_t member, band::Atomic part, bool hidden) {
    bool found = false;
    for (Entry& e : members_)
        if (e.model && e.model->member.object == member) {
            const uint8_t bit = uint8_t(1u << unsigned(part));
            e.hiddenAtomics = hidden ? uint8_t(e.hiddenAtomics | bit) : uint8_t(e.hiddenAtomics & ~bit);
            if (SDL_getenv("GD06_BANDCLIPLOG")) SDL_Log("bandclip: %s part %d %s", e.model->member.profileName.c_str(), int(part), hidden ? "off" : "on");
            found = true;
        }
    return found;
}

void Band::playerNote(double ms, bool hit) {
    // player1_status.band_member: the guitarist in one-player games [C script create_guitarist].
    for (Entry& e : members_)
        if (e.model->member.role == band::Role::Guitarist) e.anim.playerNote(ms, hit);
}

void Band::evaluate(double ms) {
    perf::Scope ps(perf::BandEval);
    for (Entry& e : members_) evaluateEntry(e, ms);
}

void Band::evaluateEntry(Entry& e, double ms) {
    // GD06_BAND_FREEZE=<ms> (development aid, #211): each member's pose held
    // that long after its first evaluation (a still pose, frame after frame).
    static const double freeze = SDL_getenv("GD06_BAND_FREEZE") ? std::atof(SDL_getenv("GD06_BAND_FREEZE")) : -1.0;
    if (freeze >= 0) {
        if (e.firstEvalMs < -1e17) e.firstEvalMs = ms;
        ms = std::min(ms, e.firstEvalMs + freeze);
    }
    if (e.evaluatedAt == ms) return;
    e.anim.evaluate(ms, e.world, e.skin);
    if (e.acc) {
        const bandanim::Animator& an = e.anim;
        e.acc->apply(ms, e.world, [&an](double t, std::vector<bandanim::Mat34>& w) {
            std::vector<bandanim::Mat34> sk;
            an.evaluate(t, w, sk);
        }, e.gravity, &an.ragdollResets(), &e.root);
        const bandanim::Rig& rig = e.anim.rig();
        for (size_t b = 0; b < e.world.size() && b < rig.invBind.size(); ++b) e.skin[b] = bandanim::mmul(e.world[b], rig.invBind[b]);
    }
    e.evaluatedAt = ms;
    // GD06_HEADINGLOG=<period ms> (development aid, #209): the guitarist's
    // facing in the world, every period: the yaw (degrees about +y, 0 = the
    // waypoint's facing) of the pelvis's and of the skeleton root's +z, with
    // the body clip playing.
    static const double headingPeriod = SDL_getenv("GD06_HEADINGLOG") ? std::atof(SDL_getenv("GD06_HEADINGLOG")) : 0.0;
    if (headingPeriod > 0 && e.model->member.role == band::Role::Guitarist && ms >= e.headingLogAt + headingPeriod) {
        e.headingLogAt = ms;
        const bandanim::Rig& rig = e.anim.rig();
        auto yaw = [&](int b) -> double {
            if (b < 0 || size_t(b) >= e.world.size()) return 0.0;
            const bandanim::Vec z = bandanim::xformDir(e.world[size_t(b)], {0, 0, 1});
            return std::atan2(double(z.x), double(z.z)) * 57.29578;
        };
        double tS = 0;
        float bl = 0;
        e.anim.bodyState(ms, tS, bl);
        const int pel = rig.find(K("bone_pelvis"));
        SDL_Log("heading: %.0f ms %s pelvis %.1f root %.1f clip %s t %.2f pelvis_y %.3f", ms, e.model->member.profileName.c_str(), yaw(pel), yaw(0),
                qbkey::names().get(e.anim.bodyClip()).c_str(), tS, pel >= 0 && size_t(pel) < e.world.size() ? double(e.world[size_t(pel)].m[7]) : 0.0);
    }
}

bool Band::bonePosAt(uint32_t member, uint32_t bone, double ms, venue::Vec3& out) const {
    for (const Entry& e : members_) {
        if (e.model->member.object != member) continue;
        if (e.evaluatedAt == ms && !e.world.empty()) return bonePos(member, bone, out);
        const int b = e.anim.rig().find(bone);
        if (b < 0) return false;
        std::vector<bandanim::Mat34> world, skin;
        e.anim.evaluate(ms, world, skin);
        if (size_t(b) >= world.size()) return false;
        const bandanim::Vec p = bandanim::xform(e.root, bandanim::xform(world[size_t(b)], {0, 0, 0}));
        out = {p.x, p.y, p.z};
        return true;
    }
    return false;
}

bool Band::bonePos(uint32_t member, uint32_t bone, venue::Vec3& out) const {
    for (const Entry& e : members_) {
        if (e.model->member.object != member || e.world.empty()) continue;
        const int b = e.anim.rig().find(bone);
        if (b < 0) return false;
        const bandanim::Vec p = bandanim::xform(e.root, bandanim::xform(e.world[size_t(b)], {0, 0, 0}));
        out = {p.x, p.y, p.z};
        return true;
    }
    return false;
}

void Band::drawShadow(double ms, const gh3shader::Globals& light, const venue::Venue& v, const std::vector<venue::LightState>& lights,
                      const venue::LightShow& show, const gh3shader::Globals* doubleSided) {
    if (!view_) return;
    evaluate(ms);
    std::vector<BandView::Instance> inst;
    for (const Entry& e : members_) {
        if (!e.placed || e.hidden) continue;
        BandView::Instance i;
        i.member = e.view;
        i.skin = &e.skin;
        i.root = e.root;
        i.lightGroups = e.lightGroups;
        i.hiddenAtomics = e.hiddenAtomics;
        inst.push_back(std::move(i));
    }
    view_->setShadowPass(&light, doubleSided);
    view_->setReuseSkinning(skinnedAt_ == ms);  // the second cascade: the first's vertices
    view_->draw(venue::CamPose{}, inst, v, lights, show);
    view_->setReuseSkinning(false);
    view_->setShadowPass(nullptr);
    skinnedAt_ = ms;
}

void Band::draw(double ms, const venue::CamPose& cam, const venue::Venue& v, const std::vector<venue::LightState>& lights,
                const venue::LightShow& show) {
    if (!view_) return;
    evaluate(ms);
    view_->setReuseSkinning(skinnedAt_ == ms);
    std::vector<BandView::Instance> inst;
    for (const Entry& e : members_) {
        if (!e.placed || e.hidden) continue;
        BandView::Instance i;
        i.member = e.view;
        i.skin = &e.skin;
        i.root = e.root;
        i.lightGroups = e.lightGroups;
        i.hiddenAtomics = e.hiddenAtomics;
        inst.push_back(std::move(i));
    }
    view_->setTime(ms / 1000.0);
    view_->draw(cam, inst, v, lights, show);
    view_->setReuseSkinning(false);
}
