// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/venue_stage.h"

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>

#include "data/pak.h"
#include "data/qbkey.h"
#include "render/gh3_shader.h"
#include "render/hitch.h"
#include "game/chart.h"
#include "script/globals.h"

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
    if (const char* env = SDL_getenv("GD07_VENUE")) return env;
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
    cameras_ = {};
    lights_ = {};
    cameras_.init(*venue_, g, chart, songKey ^ venue_->zoneKey, leadInMs, songStartMs);
    lights_.init(*venue_, g, chart);
    // The band (create_band, at the song's start: the gem scroller's lead-in) [C script].
    band_.reset();
    if (!SDL_getenv("GD07_NO_BAND")) {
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
    if (band_) {
        Band* b = band_.get();
        cameras_.setBoneLookup([b](uint32_t member, uint32_t bone, double ms, venue::Vec3& out) {
            b->evaluate(ms);
            return b->bonePos(member, bone, out);
        });
        // The camera lock targets' anims (the song's Band_PlayClip cameras, the drummer's loop cameras).
        std::vector<const qb::Struct*> perfEvents;
        for (const qb::File& f : b->songFiles())
            if (const qb::Value* pv = f.find(qbkey::key(chart.song + "_performance")); pv && pv->type == qb::Type::Array && pv->arr)
                for (const qb::Value& e : pv->arr->values)
                    if (e.type == qb::Type::Struct && e.st) perfEvents.push_back(e.st.get());
        mocap_ = {};
        mocap_.init(*venue_, g, &b->songFiles(), perfEvents, b->library().skeleton(qbkey::key("GH4_Camera")),
                    [b](uint32_t key) -> const anim::Clip* {
                        for (const Band::Entry& e : b->members())
                            if (const anim::Clip* c = e.model ? e.model->clip(key) : nullptr) return c;
                        return nullptr;
                    },
                    from);
        // The zone transition's camera anim (z_forum_Intro_Transition: SpecialCamera_PlayAnim
        // TRG_Geo_Camera_Performance_DRUM01 ven_forum_camera_intro), from the zone pak's clips.
        {
            const std::string& ic = cameras_.introCameras();
            const std::string tr = ic == "cameras_intro" ? "Intro" : ic == "cameras_fastintro" ? "FastIntro" : ic == "cameras_encore" ? "Encore"
                                   : ic == "cameras_boss" ? "Boss" : "";
            if (!tr.empty()) {
                try {
                    auto zc = std::make_shared<band::ClipMap>(band::readPakClips(*Pak::shared(disc, "DATA/COMPRESSED/ZONES/" + zone + ".pak.xen")));
                    zoneCamClips_ = zc;
                    mocap_.addTransition(*venue_, g, tr, from, [zc](uint32_t k) -> const anim::Clip* {
                        auto it = zc->find(k);
                        return it == zc->end() ? nullptr : it->second.get();
                    });
                } catch (const std::exception& ex) {
                    SDL_Log("camera: %s: %s", zone.c_str(), ex.what());
                }
            }
        }
        // <member>_mocap_lock_target_01 / 02: the member's loop's camera anims
        // (<loop>_c01 / _c02, e.g. guit_kirk_..._c01) in step with his body
        // clip, at his start waypoint [C data: the loops' _cNN companions,
        // the cameras' lock targets; I: the C code pairing them].
        {
            const venue::Venue* vv = venue_.get();
            mocap_.setFollow([b, vv](uint32_t tgt, double ms, const anim::Clip*& clip, float& sec, venue::Vec3& pos, venue::Quat& rot) {
                static const struct {
                    uint32_t target, member;
                    const char *suffix, *node;
                } kTargets[] = {
                    {qbkey::key("guitarist_mocap_lock_target_01"), qbkey::key("guitarist"), "_c01", "_TRG_Waypoint_Guitarist_Start"},
                    {qbkey::key("guitarist_mocap_lock_target_02"), qbkey::key("guitarist"), "_c02", "_TRG_Waypoint_Guitarist_Start"},
                    {qbkey::key("bassist_mocap_lock_target_01"), qbkey::key("bassist"), "_c01", "_TRG_Waypoint_Bassist_Start"},
                    {qbkey::key("bassist_mocap_lock_target_02"), qbkey::key("bassist"), "_c02", "_TRG_Waypoint_Bassist_Start"},
                    {qbkey::key("vocalist_mocap_lock_target_01"), qbkey::key("vocalist"), "_c01", "_TRG_Waypoint_Vocalist_Start"},
                    {qbkey::key("vocalist_mocap_lock_target_02"), qbkey::key("vocalist"), "_c02", "_TRG_Waypoint_Vocalist_Start"},
                };
                for (const auto& k : kTargets) {
                    if (k.target != tgt) continue;
                    b->evaluate(ms);
                    for (const Band::Entry& e : b->members()) {
                        if (!e.model || e.model->member.object != k.member) continue;
                        uint32_t key = 0;
                        double start = 0;
                        float offset = 0;
                        if (!e.anim.bodyAt(ms, key, start, offset)) return false;
                        uint32_t c = key;  // ExtendCRC <loop> '_cNN'
                        for (const char* p = k.suffix; *p; ++p) c = qbkey::detail::kTable[(c ^ uint8_t(qbkey::detail::lower(*p))) & 0xFF] ^ (c >> 8);
                        clip = e.model->clip(c);
                        const venue::Node* n = vv->node(vv->key(k.node));
                        if (!clip || !n) return false;
                        sec = offset + float((ms - start) / 1000.0);
                        pos = n->pos, rot = n->rot;
                        return true;
                    }
                    return false;
                }
                return false;
            });
        }
        venue::MocapCameras* mc = &mocap_;
        cameras_.setLockLookup([mc](uint32_t t, uint32_t bone, double ms, venue::Vec3& p, venue::Quat& q) { return mc->frame(t, bone, ms, p, q); },
                               [mc](uint32_t t, double ms) { return mc->animated(t, ms); });
    }
    // The crowd (create_crowd_models) and its cards: textures the crowd
    // cameras' renders replace (<zone>_crowd_models[].textureasset,
    // CreateViewportTextureOverride) [C script]; hidden without a crowd.
    crowd_.reset();
    if (!SDL_getenv("GD07_NO_CROWD")) {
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
    if (!SDL_getenv("GD07_NO_PARTICLES") && particlesOn) {
        particles_ = std::make_unique<Particles>();
        std::string perr;
        particles_->setLightShow(&lights_);
        particles_->bonePos = [this](uint32_t member, uint32_t bone, venue::Vec3& out) { return band_ && band_->bonePos(member, bone, out); };
        // The camera's script shots run on the zone VM (CameraCuts_NewIntro, the encores, the boss cameras).
        particles_->camMorph = [this](const qb::Struct& p, double ms) { cameras_.scriptMorph(p, ms); };
        particles_->camMorphDone = [this](double ms) { return cameras_.scriptMorphDone(ms); };
        cameras_.startScript = [this](uint32_t script, double) { return particles_ ? particles_->spawnCameraScript(script) : 0u; };
        cameras_.stopScript = [this](uint32_t run) {
            if (particles_) particles_->killRun(run);
        };
        if (!particles_->start(disc, g, *venue_, chart, &perf_, from, perr)) {
            if (!perr.empty()) SDL_Log("particles: %s", perr.c_str());
            particles_.reset();
        }
        cameras_.retryScript();  // the intro's, started before the VM was there
        if (particles_) particles_->prepare(disc);  // its textures decoded here, uploaded in attachStep
    }
    // The stage peds: their trigger scripts run on the zone VM (Particles).
    peds_.reset();
    if (particles_ && !SDL_getenv("GD07_NO_STAGEPEDS")) {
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
        if (peds_) {
            StagePeds* sp = peds_.get();
            particles_->setAnimHook([sp](uint32_t obj, uint32_t anim, float blend, double t) { return sp->play(obj, anim, blend, t); });
        }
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
    // The view's reads and decodes here (a worker's, under the loading
    // screen); its uploads and compiles a slice a frame (attachStep).
    pendingView_ = std::make_unique<VenueView>();
    pendingView_->prepare(disc, *venue_);
    if (device && !attach(*device, disc, error)) return false;
    return true;
}

bool VenueStage::attach(gfx::RenderDevice& device, const Disc& disc, std::string& error) {
    if (!venue_) return bool(view_);
    hitch::AllAtOnce all;  // at once: the slices would refuse every piece after this frame's first
    while (!attachStep(device, disc, error))
        if (!view_ && !pendingView_) return false;
    return bool(view_);
}

bool VenueStage::attachStep(gfx::RenderDevice& device, const Disc& disc, std::string& error) {
    if (!venue_) return true;
    if (attachStep_ >= kAttachSteps) return true;
    static const char* const kStepName[] = {"attach view", "attach band", "attach fx", "attach particles", "attach peds", "attach crowd", "attach fx programs"};
    hitch::Scope hs(attachStep_ < kAttachSteps ? kStepName[attachStep_] : "attach");
    switch (attachStep_) {
    case 0: {
        if (!pendingView_) pendingView_ = std::make_unique<VenueView>();
        const VenueView::InitStep r = pendingView_->initStep(device, disc, *venue_, hide_, error);
        if (r == VenueView::InitStep::More) return false;  // more of it next frame
        if (r == VenueView::InitStep::Failed) {
            pendingView_.reset();
            attachStep_ = kAttachSteps;  // failed: nothing more to upload
            return true;
        }
        view_ = std::move(pendingView_);
        break;
    }
    case 1:
        if (band_) {
            std::string berr;
            const int r = band_->attachStep(device, berr);
            if (r == 0) return false;  // the next member next frame
            if (r < 0) SDL_Log("band: %s", berr.c_str());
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
        if (!SDL_getenv("GD07_NO_SHADOWS"))
            for (int i = 0; i < 2; ++i) {
                std::string serr;
                gfx::TargetDesc td;
                td.width = td.height = i ? 512 : 1024;
                td.depth = true;
                shadow_[size_t(i)] = device.createTarget(td, serr);
                if (!shadow_[size_t(i)]) SDL_Log("venue: no shadow map: %s", serr.c_str());
            }
        fxReady_ = !SDL_getenv("GD07_NO_SCREENFX") && fx_.init(device, gh3shader::library(disc));
        break;
    }
    case 3:
        if (particles_) {
            std::string perr;
            const int r = particles_->attachStep(device, disc, perr);
            if (r == 0) return false;  // more of its textures next frame
            if (r < 0) {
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
                if (particles_) particles_->setAnimHook(nullptr);
            }
        }
        break;
    case 5:
        if (crowd_) {
            std::string cerr;
            const int r = crowd_->attachStep(device, gh3shader::library(disc), cerr);
            if (r == 0) return false;  // the next ped next frame
            if (r < 0) {
                SDL_Log("crowd: %s", cerr.c_str());
                crowd_.reset();
            }
        }
        break;
    case 6:
        // The screen effects' programs (asked for in step 2) ready.
        if (fxReady_ && !fx_.settle()) return false;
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
    advance(ms);
    if (starPower != starPower_) {
        starPower_ = starPower;
        cameras_.starPower(ms, starPower);
    }
}

void VenueStage::starPowerAnim(int p, double) {
    if (p >= 0 && p < 2 && band_) spAnimCuts_[size_t(p)] = cameras_.cuts();
}

void VenueStage::advance(double ms) {
    if (!venue_) return;
    if (band_) band_->advance(ms);
    if (crowd_) crowd_->advance(ms);
    if (particles_) particles_->advance(ms);
    cameras_.update(ms, perf_);
    // handle_star_power: at the next camera cut (CameraCuts_StartCallback),
    // the Starpower anim once, cut in, the arms on; then Stance_A's idle
    // [C scripts handle_star_power, play_special_anim; I: player 1's band
    // member the guitarist, player 2's the bassist].
    for (int p = 0; p < 2; ++p)
        if (spAnimCuts_[size_t(p)] >= 0 && cameras_.cuts() != spAnimCuts_[size_t(p)] && band_) {
            spAnimCuts_[size_t(p)] = -1;
            band_->playSpecial(p == 0 ? band::Role::Guitarist : band::Role::Bassist, qbkey::key("Stance_A"), qbkey::key("Starpower"), ms,
                               0.0f, 0);
        }
    lights_.update(ms, perf_);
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
constexpr float kBias[2] = {64.0f / 16777216.0f, 1280.0f / 16777216.0f};  // single_sided x 2^-24
constexpr float kBiasDouble[2] = {1200.0f / 16777216.0f, 1600.0f / 16777216.0f};  // double_sided x 2^-24 (GetShadowMapBias, 8291E644)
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
    // WT never draws the cascade shadow (shadow algorithm None at boot; spec card 52). GD07_CASCADE_SHADOW_LEGACY=1: on.
    if (!gh3shader::cascadeShadowEnabled()) return;
    if (!shadow_[0] || !shadow_[1] || !band_ || !device_) return;
    // The shadow light: the strongest of the band group's directional lights
    // pointing down, by their own colour and intensity, chosen once and kept
    // [C: the shadow pass (82384BB8) reads one global direction (822B84B0),
    // set only by SetShadowDir / SetShadowDirFromLight (822B9788), never per
    // frame; I: SetShadowDirFromLight is not called by the zones' scripts and
    // the default direction is not known]. It was chosen each frame from the
    // light show's state: in z_prison it switched between three lights every
    // half second and the band's shadows jumped direction (GD10-103).
    const venue::Venue& v = *venue_;
    if (shadowLight_ < 0) {
        float bestPower = 0;
        for (size_t i = 0; i < v.lights.size() && i < lightState_.size(); ++i) {
            const venue::Light& l = v.lights[i];
            if (l.type != venue::LightType::Directional || l.group != qbkey::key("band") || l.dir[1] > -0.2f) continue;
            if (!l.createdAtStart && !(l.createdOn && lights_.flag(l.createdOn))) continue;
            const float p = l.intensity * (l.color[0] + l.color[1] + l.color[2]);
            if (p > bestPower) bestPower = p, shadowLight_ = int(i);
        }
    }
    int best = shadowLight_;
    static const bool log = SDL_getenv("GD07_SHADOW_LOG") != nullptr;
    // SetShadowDirFromLight (a zone's node script) names it outright [C scripts].
    if (particles_ && particles_->shadowLight)
        for (size_t i = 0; i < v.lights.size(); ++i)
            if (v.lights[i].name == particles_->shadowLight) best = int(i);
    if (log) SDL_Log("shadow: light %s", best >= 0 ? qbkey::names().get(v.lights[size_t(best)].name).c_str() : "none (default dir)");
    gfx::Vec3 dir;
    if (best >= 0) {
        const venue::Vec3 d = v.lights[size_t(best)].dir;
        const float dl = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (dl < 1e-6f) return;
        dir = {d[0] / dl, d[1] / dl, d[2] / dl};
    } else {
        // Most performance venues (z_metalfest, z_scifi, ...) carry only the
        // light show's LFX lights: their band key lights live in the Alt_Band
        // or per-member groups, or point nearly sideways, so none matches the
        // band-group overhead caster that the greybox venues' GFX_L_Band_Top_
        // Direct01 (group band, dir 0 -0.92 -0.40) supplies. The original still
        // casts the band's dynamic shadow in those venues: a zone's scripts
        // never call SetShadowDir / SetShadowDirFromLight (nor any shadow
        // native), so the shadow pass reads the single global shadow direction
        // guitar_startup leaves set at startup [C: 822B84B0; the default is not
        // dumped, so this mirrors it with the game's own canonical band-top
        // direction]. Without this the band casts no shadow at all in the real
        // venues and looks pasted onto the stage. [GD07: owner 11-24.]
        dir = gfx::normalize(gfx::Vec3{0.0f, -0.92f, -0.40f});
    }
    // Development aid (card 24f): GD07_SHADOW_DIR="x,y,z" overrides the shadow direction
    // (the original's default direction, 822B84B0, is UNKNOWN; see docs/spec/gd07_self_shadows.md).
    if (const char* sd = SDL_getenv("GD07_SHADOW_DIR")) {
        float x = 0, y = -1, z = 0;
        if (std::sscanf(sd, "%f,%f,%f", &x, &y, &z) == 3 && x * x + y * y + z * z > 1e-6f) dir = gfx::normalize(gfx::Vec3{x, y, z});
    }
    // GH3's two cascades along the camera's view (the constants above). The
    // camera's near plane is the port's (0.05, VenueView::cameraGlobals) [I].
    const gfx::Vec3 fwd = toG(venue::rotate(cam.rot, {0, 0, 1}));
    const float cosVL = std::fabs(gfx::dot(fwd, dir));
    float slice[3] = {0.05f, 0, 0};
    for (int i = 0; i < 2; ++i)
        slice[i + 1] = kCascadeFar[i] + (std::min(kCascadeFarAlong[i], kCascadeFar[i]) - kCascadeFar[i]) * cosVL;
    static const float biasScale = SDL_getenv("GD07_SHADOW_BIAS") ? float(std::atof(SDL_getenv("GD07_SHADOW_BIAS"))) : 1.0f;  // development aid
    static const float intensity = SDL_getenv("GD07_SHADOW_INTENSITY") ? float(std::atof(SDL_getenv("GD07_SHADOW_INTENSITY"))) : 0.35f;
    gfx::RenderDevice& dev = *device_;
    const gfx::TargetId oldTarget = dev.currentTarget();
    int vx, vy, vw, vh;
    dev.currentViewport(vx, vy, vw, vh);
    gh3shader::DynamicShadow s;
    s.blend[0] = kNearBlend[0], s.blend[1] = kNearBlend[1];
    s.fadeStart = kCascadeFar[1] - kFarBlend, s.fadeEnd = kCascadeFar[1];
    s.intensity = intensity;
    s.dirToLight[0] = -dir.x, s.dirToLight[1] = -dir.y, s.dirToLight[2] = -dir.z;
    // The band self-shadows (the character casters on their own bodies) use a
    // SEPARATE, larger depth bias. GH3 biases each caster by its own single_/
    // double_sided depth-bias state [C GetShadowMapBias 8291E644]; our bias is
    // applied on the receiver side (one value for all receivers of a cascade),
    // so the single value here can't be both small enough to keep the band's
    // contact shadow attached to the stage floor (venue receiver) AND large
    // enough to stop the double-sided character meshes (hair, cloth, the arms'
    // back faces) shadow-acne'ing themselves. The character casters are
    // predominantly double_sided, so the band self-receiver samples with the
    // double_sided bias (1200/1600) and the venue/floor receiver keeps the
    // single_sided one (64/1280) — the acne that covered the band in a blocky
    // moire is gone and the floor shadow stays put [owner 2026-11-27: "the self
    // shadows in the characters look wrong, whenever they are rendered"].
    gfx::Mat4 vpCascade[2];
    for (int i = 0; i < 2; ++i) {
        const gfx::Mat4 vp = cascadeMatrix(cam, 16.0f / 9.0f, slice[i], slice[i + 1], dir, kLispsmN[i]);
        vpCascade[i] = vp;
        // The casters draw upside down: the receivers' v = 0.5 - 0.5 y reads
        // OpenGL target rows bottom up (their shaders convert the depth).
        gfx::Mat4 flip;
        flip.at(1, 1) = -1;
        const gfx::Mat4 casterVp = flip * vp;
        gh3shader::Globals g;
        g.setMatrix(gh3shader::kRegView, gfx::Mat4::identity(), 4);
        g.setMatrix(gh3shader::kRegProjection, casterVp, 4);
        g.setMatrix(gh3shader::kRegViewProj, casterVp, 4);
        g.setMatrix(gh3shader::kRegInvView, gfx::Mat4::identity(), 4);
        g.set(gh3shader::kRegDistanceLodScaler, 1, 0, 0, 0);
        dev.setTarget(shadow_[size_t(i)]);
        dev.setViewport(0, 0, kCascadeSize[i], kCascadeSize[i]);
        const float white[4] = {1, 1, 1, 1};
        dev.clear(white, true);
        if (!SDL_getenv("GD07_SHADOW_NOCASTERS")) band_->drawShadow(ms, g, v, lightState_, lights_);  // development aid
        if (band_->view()) shadowDraws_[size_t(i)] = band_->view()->stats().drawsLastFrame;
        // GH3 biases the casters' depth (the depth-bias state); the same,
        // subtracted from the receivers' depth [C: the values; I: the
        // double_sided ones (1200 / 1600) for double-sided casters are not
        // applied].
        gfx::Mat4 bias;
        bias.at(2, 3) = -kBias[i] * biasScale;
        s.tex[i] = dev.targetDepth(shadow_[size_t(i)]);
        s.vp[i] = bias * vp;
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
            // Texel density on the member's chest in cascade 0 (the only map the
            // character receivers read): texels per metre along world x / y / z.
            venue::Vec3 chest;
            if (band_->bonePos(e.model->member.object, qbkey::key("bone_chest"), chest)) {
                auto uv = [&](float x, float y, float z, float& u, float& vv) {
                    const gfx::Mat4& m = vpCascade[0];
                    const float p[4] = {x, y, z, 1};
                    float q[4];
                    for (int r = 0; r < 4; ++r) q[r] = m.at(r, 0) * p[0] + m.at(r, 1) * p[1] + m.at(r, 2) * p[2] + m.at(r, 3) * p[3];
                    u = 0.5f + 0.5f * q[0] / q[3], vv = 0.5f - 0.5f * q[1] / q[3];
                };
                float u0, v0, tpm[3];
                uv(chest[0], chest[1], chest[2], u0, v0);
                for (int a = 0; a < 3; ++a) {
                    float d[3] = {chest[0], chest[1], chest[2]}, u1, v1;
                    d[a] += 0.1f;
                    uv(d[0], d[1], d[2], u1, v1);
                    tpm[a] = std::sqrt((u1 - u0) * (u1 - u0) + (v1 - v0) * (v1 - v0)) * float(kCascadeSize[0]) / 0.1f;
                }
                const float camDist = std::sqrt((chest[0] - cam.pos[0]) * (chest[0] - cam.pos[0]) + (chest[1] - cam.pos[1]) * (chest[1] - cam.pos[1]) +
                                                (chest[2] - cam.pos[2]) * (chest[2] - cam.pos[2]));
                char buf[192];
                std::snprintf(buf, sizeof buf, " | chest c0 uv %.3f %.3f texels/m x %.1f y %.1f z %.1f cam %.2f m fov %.1f", u0, v0, tpm[0], tpm[1], tpm[2],
                              camDist, cam.fov);
                where += buf;
            }
            SDL_Log("shadow: slices %.2f %.2f %.2f, member at%s", slice[0], slice[1], slice[2], where.c_str());
        }
    view_->setShadow(s);
    // The band receives its own shadows with the double-sided caster bias.
    // GD07_SHADOW_SINGLE_BIAS=1 keeps the old (single) bias everywhere to compare.
    if (band_->view()) {
        if (SDL_getenv("GD07_SHADOW_SINGLE_BIAS")) {
            band_->view()->setShadow(s);
        } else {
            gh3shader::DynamicShadow sBand = s;
            // The band self-shadow is softened independently of the world/highway shadow: the global
            // g_shadowLevel.xy is shared (the note highway reads it too, so raising it there washes
            // the highway white), but the band draws with its OWN shadow globals (band_->view()), so
            // a softer intensity here lifts the characters' shadowed side out of black without
            // touching anything else. 0.35 (= world) crushed them; 0.65 reads naturally [owner
            // 2026-12-01]. GD07_CHAR_SHADOW_INTENSITY tunes; set it = s.intensity for the old look.
            static const float charShadow = SDL_getenv("GD07_CHAR_SHADOW_INTENSITY") ? float(std::atof(SDL_getenv("GD07_CHAR_SHADOW_INTENSITY"))) : 0.65f;
            sBand.intensity = charShadow;
            for (int i = 0; i < 2; ++i) {
                gfx::Mat4 biasBand;
                biasBand.at(2, 3) = -kBiasDouble[i] * biasScale;
                sBand.vp[i] = biasBand * vpCascade[i];
            }
            band_->view()->setShadow(sBand);
        }
    }
}

void VenueStage::draw(double ms) {
    if (!view_) return;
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
    // GD07_GPUPROF: each part's GPU time, named by the venue (render/device.h gpuMark).
    static const bool gpuProf = SDL_getenv("GD07_GPUPROF") != nullptr;
    auto mark = [&](const char* part) {
        if (gpuProf && device_) device_->gpuMark((venue_ ? venue_->zone + ": " : std::string("venue: ")).append(part).c_str());
    };
    mark("fx begin");
    const bool fx = fxReady_ && fx_.begin(std::clamp(internalScale * (chain ? post.renderScale() : 1.0f), 0.25f, 4.0f));
    if (fx && chain) {
        if (!enh_) enh_ = std::make_unique<gfx::EnhancedFx>(*device_);
        const std::array<float, 2> j = enh_->jitter(post, fx_.sceneW(), fx_.sceneH());
        VenueView::jitterX = j[0], VenueView::jitterY = j[1];
    } else {
        VenueView::jitterX = VenueView::jitterY = 0;
    }
    lights_.evaluate(ms, lightState_);
    venue::CamPose cam = hasFixedCam_ ? fixedCam_ : cameras_.pose(ms);
    // Development aid: GD07_CAM_MEMBER=<member index>,<metres>[,<bone>[,<yaw degrees>[,<degrees down>]]]:
    // the camera in front of that band member (close-ups of the live band),
    // turned `yaw` around it (180: from behind) and tilted `down` (the member
    // higher in the frame, clear of the highway).
    if (static const char* cm = SDL_getenv("GD07_CAM_MEMBER"); cm && band_) {
        int idx = 0;
        float dist = 1.5f;
        char bone[64] = "bone_chest";
        float yawOff = 0, down = 0;
        std::sscanf(cm, "%d,%f,%63[^,],%f,%f", &idx, &dist, bone, &yawOff, &down);
        if (idx >= 0 && size_t(idx) < band_->members().size()) {
            const Band::Entry& e = band_->members()[size_t(idx)];
            venue::Vec3 chest;
            if (band_->bonePos(e.model->member.object, qbkey::key(bone), chest)) {
                bandanim::Vec f = bandanim::xformDir(e.root, {0, 0, 1});
                const float fl = std::sqrt(f.x * f.x + f.z * f.z);
                if (fl > 1e-6f) {
                    f = {f.x / fl, 0, f.z / fl};
                    const float ya = yawOff * 0.01745329f;
                    f = {f.x * std::cos(ya) + f.z * std::sin(ya), 0, f.z * std::cos(ya) - f.x * std::sin(ya)};
                    cam.pos = {chest[0] + f.x * dist, chest[1] + 0.1f, chest[2] + f.z * dist};
                    const float yaw = std::atan2(-f.x, -f.z), pitch = std::atan2(0.1f, dist) + down * 0.01745329f;
                    const float cy = std::cos(yaw * 0.5f), sy = std::sin(yaw * 0.5f), cp = std::cos(pitch * 0.5f), sp = std::sin(pitch * 0.5f);
                    cam.rot = {cy * sp, sy * cp, -sy * sp, cy * cp};
                    cam.fov = 50;
                }
            }
        }
    }
    // Development aid (card 53): GD07_CAM_FIXED=<x>,<y>,<z>,<yaw deg>,<pitch deg down>[,<fov>]: a fixed
    // camera (yaw 180 looks along -z), for before/after captures of the same frame.
    if (static const char* cf = SDL_getenv("GD07_CAM_FIXED"); cf) {
        float x = 0, y = 0, z = 0, yaw = 0, pitch = 0, fov = 0;
        if (std::sscanf(cf, "%f,%f,%f,%f,%f,%f", &x, &y, &z, &yaw, &pitch, &fov) >= 5) {
            const float ya = yaw * 0.01745329f, pa = pitch * 0.01745329f;
            const float cy = std::cos(ya * 0.5f), sy = std::sin(ya * 0.5f), cp = std::cos(pa * 0.5f), sp = std::sin(pa * 0.5f);
            cam.pos = {x, y, z};
            cam.rot = {cy * sp, sy * cp, -sy * sp, cy * cp};
            if (fov > 0) cam.fov = fov;
        }
    }
    mark("shadow maps");
    shadowPass(ms, cam);
    // Card 53: the stageonly projectors' shadow masks (the band from each shadowed projector),
    // read by their pools on the stage floor (VenueView::drawProjectors).
    mark("projector masks");
    if (band_ && view_) {
        Band* band = band_.get();
        view_->renderProjectorMasks(cam, ms, lights_, [&, band](const gh3shader::Globals& g) {
            if (!SDL_getenv("GD07_SHADOW_NOCASTERS")) band->drawShadow(ms, g, *venue_, lightState_, lights_);  // development aid
        });
    }
    mark("crowd cards");
    if (crowd_) {
        crowd_->render(ms, cam, *venue_, lightState_, lights_);
        // A CrowdOff shot: the crowd models off (their cards not drawn) [C script CameraCuts_StartCallback].
        const bool off = !hasFixedCam_ && cameras_.shot().crowdOff;
        for (uint32_t card : hide_) view_->setOverride(card, off ? gfx::TextureId{} : crowd_->texture(card));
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
    mark("scene");
    view_->draw(cam, lightState_, lights_);
    mark("band");
    if (band_) band_->draw(ms, cam, *venue_, lightState_, lights_);
    mark("peds");
    if (peds_) peds_->draw(ms, cam, *venue_, lightState_, lights_, particles_.get());
    static const bool noProjectors = SDL_getenv("GD07_NO_PROJECTORS") != nullptr;  // development aid: compare without them
    mark("projectors");
    if (!noProjectors) view_->drawProjectors(cam, lights_);
    mark("volumes 3D");
    view_->drawVolumes(cam, lights_);
    mark("depth snapshot");
    // The scene's depth once (the volumes and particles write none).
    const gfx::TextureId sceneDepth = fx ? fx_.depthSnapshot() : gfx::TextureId{};
    mark("volumes 2D");
    view_->drawVolumes2D(cam, lights_, sceneDepth);
    mark("raytraced beams");
    static const bool noRays = SDL_getenv("GD07_NO_RAYTRACE") != nullptr;  // development aid: compare without the `volume` beams
    if (fx && !noRays && view_->hasRaytraced()) view_->drawRaytraced(cam, lights_, sceneDepth);
    mark("spotlight/godray/pushback");
    view_->drawSpotlight(cam, lightState_, lights_);   // spotlightreceiver: pass 14, over the beams [C 8242AB78]
    view_->drawGodrayExtra(cam, lightState_, lights_); // godray: pass 15, with the beams [C 8242AB78]
    view_->drawGodray(cam, lightState_, lights_);      // the godrayonly meshes: pass 16, with the beams [C 8242AB78]
    view_->drawPushback(cam, lightState_, lights_);    // the pushback pass: after the volumes [C 82431B38]
    mark("particles");
    if (particles_) {
        VenueView* vv = view_.get();
        const auto* ls = &lightState_;
        const auto* show = &lights_;
        particles_->lightAt = [vv, ls, show](const venue::Vec3& at, float rgb[3]) { vv->lightAt(*ls, *show, at, rgb); };
        particles_->sceneDepth = sceneDepth;
        particles_->depthW = fx_.sceneW(), particles_->depthH = fx_.sceneH();
        particles_->draw(cam, ms);
    }
    // gd02's extras (EnhancedLights) work in GH2's space (z up, ~44 units a
    // metre): the band's feet and the camera mapped there, and back by the matrix [I].
    mark("bolts/extras");
    constexpr float kU = 44.0f;
    auto to02 = [](const venue::Vec3& p, float k) { return gfx::Vec3{p[0] * k, p[2] * k, p[1] * k}; };
    auto lightsView = [&] {
        gh3shader::Globals g;
        gfx::Mat4 vp;
        VenueView::cameraGlobals(cam, device_->info().clipDepthZeroToOne, ms / 1000.0, g, &vp);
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
            bolts.push_back({to02(t.start, kU), to02(t.end, kU), std::min(t.width, 1.5f) * kU * 0.35f, name});
        if (!extras_) extras_ = std::make_unique<gfx::EnhancedLights>(*device_);
        extras_->drawBolts(bolts, lightsView(), float(ms / 1000.0), 0.012f * kU, 0.06f * kU);
        teslaFrames += 1;
    }
    if (extras.any() && band_ && device_) {
        std::vector<gfx::Vec3> feet;
        for (const Band::Entry& e : band_->members())
            if (e.placed) feet.push_back(to02({e.root.m[3], e.root.m[7], e.root.m[11]}, kU));
        const gfx::LightsView lv = lightsView();
        if (!extras_) extras_ = std::make_unique<gfx::EnhancedLights>(*device_);
        extras_->draw(extras, feet, lv, false, float(ms / 1000.0));
    }
    mark("screen fx (fx end)");
    if (fx) {
        // venue_DOF: the shot's dof (a DOF_*_tod_manager's screen_FX[0]), else
        // DOF_Off_TOD_Manager's, set when the cut starts [C CameraCuts_StartCallback].
        screenfx::Params p = fxParams_;
        // ApplyScreenFx effect = next_screenfx (the camera notes' TOD manager) then the shot's dof [C].
        if (globals_) screenfx::readShot(*globals_, cameras_.shot().screenFx, cameras_.shot().dof, p);
        {
            // The camera notes 101..108 (blur zooms / focus, black fades, the cut's white flash) [C scripts].
            const auto& sh = cameras_.shot();
            screenfx::cameraNoteFx(sh.fxScript, sh.fxScript ? ms - sh.fxStart : -1.0, sh.fxLength, sh.flashStart >= 0 && ms >= sh.flashStart ? ms - sh.flashStart : -1.0, p);
        }
        // ScreenFlash (z_prison's flares): FlashBS on the venue viewport, a
        // bright_sat of its own after the TOD's [C scripts misclightutils.qb].
        if (float b = 1, c = 1; particles_ && particles_->flash(ms, b, c)) {
            screenfx::BrightSat& bs = p.brightSat[1];
            bs = screenfx::BrightSat{};
            bs.on = true, bs.brightness = b, bs.contrast = c;
            ++flashFrames;
        }
        p.nearZ = 0.05f, p.farZ = 4000.0f;  // VenueView::globals' projection
        // Enhanced > Bokeh Effect: GH3's depth of field off, as is, or twice as strong [I].
        // None / Light / Medium (as is) / Strong / Stronger [I: the scale].
        static constexpr float kBokeh[5] = {0, 0.6f, 1, 1.5f, 2};
        if (post.bokeh <= 0) p.dof.on = false;
        else p.dof.blurRadius *= kBokeh[std::min(post.bokeh, 4)];
        if (!post.original) p.bloom.on = false, p.brightSat[0].on = p.brightSat[1].on = false;  // Remove All Effects
        if (!post.original) p.noise.on = p.vignette.on = p.ink.on = false;
        if (!post.gameBloom) p.bloom.on = false;  // Enhanced > Bloom: None
        // bloom2's material filter: the scene's pass 19 [C 8250F158, 8242AB78],
        // with the projection (the jitter) the scene was drawn with.
        const float glowJx = VenueView::jitterX, glowJy = VenueView::jitterY;
        const std::function<void()> glow = [&] {
            VenueView::jitterX = glowJx, VenueView::jitterY = glowJy;
            view_->drawGlow(cam, lightState_, lights_);
            VenueView::jitterX = VenueView::jitterY = 0;
        };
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
                fx_.end(p, ldr_, glow);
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
        if (!chained) fx_.end(p, {}, glow);
    }
    mark("after the venue (highway, HUD, UI)");
}
