// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "ui/song_screen.h"

#include "audio/sound_buss.h"

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_timer.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>

#include "audio/mixer.h"
#include "audio/song_stream.h"
#include "data/band.h"
#include "data/disc.h"
#include "data/pak.h"
#include "data/qb.h"
#include "data/qbkey.h"
#include "devaids/perf.h"
#include "render/band.h"
#include "render/canvas.h"
#include "render/texture_cache.h"
#include "render/venue_stage.h"
#include "script/globals.h"

namespace {

constexpr double kStepMs = 1000.0 / 60.0;  // GH3 runs its judge once per game frame [I: 60 Hz]

// The light show's "next snapshot" counter for the power-on session (stage.md
// 3.2: 0 at boot, carried from song to song).
size_t sessionLightCounter = 0;
}  // namespace

IntroTransition introTransition(const Globals& g, uint32_t key, const Disc* disc, const std::string& zone) {
    IntroTransition t;
    // debugintro plays as intro [C script Transition_SelectTransition].
    // Every Default_<name>_Transition a song starts with (gameplay-guitar.md 1's lead-in table).
    static const char* const kNames[] = {"FastIntro", "Intro",      "Encore",       "Boss",     "Practice",           "Immediate",
                                         "RestartEncore", "RestartBoss", "PreEncore", "PreBoss", "PreAerosmith", "Aerosmith_Entrance", "DMCIntro"};
    std::string name = "FastIntro";
    for (const char* n : kNames)
        if (key == qbkey::key(n)) name = n;
    if (key == qbkey::key("debugintro")) name = "Intro";
    t.fast = name == "FastIntro";
    t.name = name;
    t.introProps = name == "FastIntro" || name == "RestartEncore" || name == "RestartBoss" ? "fastintro_sequence_props"
                   : name == "Practice"                                                  ? "practice_sequence_props"
                   : name == "Immediate"                                                 ? ""
                                                                                         : "intro_sequence_props";
    if (const qb::Value* d = g.find(qbkey::key("Default_" + name + "_Transition")); d && d->st)
        if (const qb::Value* tm = d->st->find(qbkey::key("time"))) t.ms = tm->number();
    // The zone's own table's time (its QBs, not in the globals) [C: stage research r3 2.2].
    // GD06_DEFAULT_TRANSITION_TIME=1 (development aid): Default_'s, as before.
    if (disc && !zone.empty() && !SDL_getenv("GD06_DEFAULT_TRANSITION_TIME")) try {
            const std::string path = "DATA/COMPRESSED/ZONES/" + zone + ".pak.xen";
            if (disc->exists(path)) {
                const auto pak = Pak::shared(*disc, path);
                const uint32_t want = qbkey::key(zone + "_" + name + "_Transition");
                for (const PakEntry& e : pak->entries()) {
                    if (e.type != qbkey::key(".qb")) continue;
                    auto [p, size] = pak->data(e);
                    const qb::File f = qb::decode(p, size);
                    if (const qb::Value* zt = f.find(want); zt && zt->type == qb::Type::Struct && zt->st)
                        if (const qb::Value* tm = zt->st->find(qbkey::key("time"))) {
                            t.ms = tm->number();
                            // A camera prefix the zone's table sets at its start
                            // (CameraCuts_SetArrayPrefix changenow at 1 ms: Nine Lives'
                            // DMCIntro, 'cameras_dmcintro', its MOCAP01 shot on the
                            // TRG_Geo_Camera rig) replaces the common table's
                            // Transition_CameraCut of 0 ms [C data].
                            if (const qb::Value* tab = zt->st->find(qbkey::key("ScriptTable")); tab && tab->type == qb::Type::Array && tab->arr)
                                for (const qb::Value& e : tab->arr->values) {
                                    const qb::Value* scr = e.st ? e.st->find(qbkey::key("scr")) : nullptr;
                                    const qb::Value* at = e.st ? e.st->find(qbkey::key("time")) : nullptr;
                                    const qb::Value* ps = e.st ? e.st->find(qbkey::key("params")) : nullptr;
                                    if (!scr || scr->key != qbkey::key("CameraCuts_SetArrayPrefix") || !at || at->number() > 1 || !ps || !ps->st) continue;
                                    if (const qb::Value* pre = ps->st->find(qbkey::key("prefix")); pre && pre->type == qb::Type::String && !pre->str.empty())
                                        t.zoneCameras = pre->str;
                                }
                            break;
                        }
                }
            }
        } catch (const std::exception& ex) {
            SDL_Log("transition: %s: %s", zone.c_str(), ex.what());
        }
    if (const qb::Value* c = g.find(qbkey::key("Common_" + name + "_Transition")); c && c->st)
        if (const qb::Value* tab = c->st->find(qbkey::key("ScriptTable")); tab && tab->arr)
            for (const qb::Value& e : tab->arr->values)
                if (e.st)
                    if (const qb::Value* scr = e.st->find(qbkey::key("scr")); scr && scr->key == qbkey::key("Transition_CameraCut"))
                        if (const qb::Value* ps = e.st->find(qbkey::key("params")); ps && ps->st)
                            if (const qb::Value* pre = ps->st->find(qbkey::key("prefix")); pre && !pre->str.empty()) t.cameras = pre->str;
    if (!t.zoneCameras.empty()) t.cameras = t.zoneCameras;
    return t;
}

namespace {
const SDL_Color kFretColors[5] = {{40, 200, 60, 255}, {220, 40, 40, 255}, {230, 210, 40, 255}, {40, 100, 230, 255}, {240, 130, 30, 255}};

}  // namespace

VenuePreload::~VenuePreload() {
    if (work.valid()) work.wait();
}

std::shared_ptr<VenuePreload> VenuePreload::launch(const Disc& disc, const Globals& live, const std::string& songName, uint32_t transition,
                                                   double endMs, double startMs) {
    auto p = std::make_shared<VenuePreload>();
    p->song = songName;
    p->endMs = endMs;
    p->startMs = startMs;
    auto snap = std::make_shared<Globals>(live);  // copied here, on the VM's thread
    p->globals = snap;
    p->zone = VenueStage::chooseZone(*snap);
    const IntroTransition intro = introTransition(*snap, transition, &disc, p->zone);
    p->leadInMs = intro.ms;
    p->cameras = intro.cameras;
    p->transitionName = intro.name;
    VenuePreload* raw = p.get();
    const Disc* d = &disc;
    p->work = std::async(std::launch::async, [raw, d] {
        const uint64_t t0 = SDL_GetTicksNS();
        try {
            raw->chart = std::make_unique<Chart>(loadChart(*d, raw->song));
            if (raw->endMs > 0)
                for (PartChart& pc : raw->chart->parts)
                    for (auto& notes : pc.notes)
                        notes.erase(std::remove_if(notes.begin(), notes.end(), [&](const ChartNote& n) { return double(n.time) > raw->endMs; }),
                                    notes.end());
            auto st = std::make_unique<VenueStage>();
            st->setIntroCameras(raw->cameras);
            st->setTransitionName(raw->transitionName);
            std::string err;
            if (st->start(*d, *raw->globals, raw->zone, *raw->chart, qbkey::key(raw->song), raw->leadInMs, nullptr, err, raw->startMs))
                raw->stage = std::move(st);
            else SDL_Log("venue: %s", err.c_str());
        } catch (const std::exception& ex) {
            SDL_Log("venue preload %s: %s", raw->song.c_str(), ex.what());
            raw->stage.reset();
        }
        SDL_Log("venue preload: %s in %s, %.0f ms (a worker thread)", raw->song.c_str(), raw->zone.c_str(), (SDL_GetTicksNS() - t0) / 1e6);
        raw->finished = true;
    });
    return p;
}

SongScreen::SongScreen() = default;
SongScreen::~SongScreen() = default;

bool SongScreen::start(const Disc& disc, const Globals& g, const SongInfo& song, int difficulty, bool autoplay, bool noFail,
                       Mixer& mixer, std::string& error, TextureCache* textures) {
    SongSetup one;
    one.difficulty = {difficulty, difficulty};
    return start(disc, g, song, one, autoplay, noFail, mixer, error, textures);
}

bool SongScreen::start(const Disc& disc, const Globals& g, const SongInfo& song, const SongSetup& setup, bool autoplay, bool noFail,
                       Mixer& mixer, std::string& error, TextureCache* textures) {
    textures_ = textures;
    song_ = song;
    startMs_ = setup.startMs;
    devilFinish_ = setup.devilFinish;
    const IntroTransition intro = introTransition(g, setup.transition, &disc, SDL_getenv("GD06_NO_VENUE") ? std::string() : VenueStage::chooseZone(g));
    leadInMs_ = intro.ms;
    introCameras_ = intro.cameras;
    transitionName_ = intro.name;
    introFast_ = intro.fast;
    introProps_ = intro.introProps;
    if (setup.transition) SDL_Log("song: transition %s, %.0f ms (%s)", introCameras_.c_str(), leadInMs_, intro.fast ? "fast" : "full");
    difficulty_ = std::clamp(setup.difficulty[0], 0, 3);
    twoPlayers_ = setup.mode != GameMode::Solo;
    try {
        chart_ = loadChart(disc, song.name);
        // endtime: no gems after it (practice's section) [C script start_gem_scroller's endtime].
        if (setup.endMs > 0)
            for (PartChart& pc : chart_.parts)
                for (auto& notes : pc.notes)
                    notes.erase(std::remove_if(notes.begin(), notes.end(), [&](const ChartNote& n) { return double(n.time) > setup.endMs; }), notes.end());
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
    transitionMs_ = SongEnd::wonTransitionMs(g);
    lostMs_ = SongEnd::lostTransitionMs(g);
    if (!tuning_.load(g)) {
        error = "the gameplay tuning is incomplete";
        return false;
    }
    const float scale = song.hammerOnMeasureScale > 0 ? song.hammerOnMeasureScale : tuning_.defaultHammerOnMeasureScale;
    const int players = twoPlayers_ ? 2 : 1;
    highwayOk_ = highway_.init(g, difficulty_, players, 0);
    if (twoPlayers_) highwayOk_ = highway2_.init(g, std::clamp(setup.difficulty[1], 0, 3), 2, 1) && highwayOk_;
    // The players and the rules between them (game/match.h).
    MatchSetup ms;
    ms.mode = setup.mode;
    ms.coopNetworkDeploy = setup.coopNetworkDeploy;
    ms.coopCareer = setup.coopCareer;
    ms.training = setup.training;
    ms.players = players;
    ms.difficulty = setup.difficulty;
    for (int i = 0; i < 2; ++i) ms.part[size_t(i)] = setup.rhythm[size_t(i)] ? Part::Rhythm : Part::Guitar;
    ms.autoplay = {autoplay, autoplay};
    ms.travelMs = {double(highway_.travelMs()), double(twoPlayers_ ? highway2_.travelMs() : highway_.travelMs())};
    ms.hopoScale = scale;
    ms.noFail = noFail;
    ms.useCoopTracks = song.useCoopNotetracks;
    ms.endCredits = setup.endCredits;
    ms.suddenDeath = setup.suddenDeath;
    if (setup.suddenDeath) {
        // The saved hands (save_current_powerups_pN, save_num_powerups of
        // playerN_status), given back at the intro's HUD move: current_starttime
        // + current_intro.hud_move_time (restore_saved_powerups, notes Round 16).
        for (int p = 0; p < 2; ++p) {
            const qb::Value* arr = g.find(qbkey::key(p ? "save_current_powerups_p2" : "save_current_powerups_p1"));
            const qb::Value* ps = g.find(qbkey::key(p ? "player2_status" : "player1_status"));
            const qb::Value* num = ps && ps->st ? g.field(*ps->st, qbkey::key("save_num_powerups")) : nullptr;
            const int count = num ? int(num->number()) : 0;
            for (int i = 0; arr && arr->arr && i < count && size_t(i) < arr->arr->values.size(); ++i)
                ms.savedCards[size_t(p)].push_back(int(arr->arr->values[size_t(i)].number()));
        }
        const qb::Value* ci = g.find(qbkey::key("current_intro"));
        const qb::Value* hud = ci && ci->st ? g.field(*ci->st, qbkey::key("hud_move_time")) : nullptr;
        ms.savedCardsAtMs = setup.startMs + (hud ? double(hud->number()) : 0.0);
    }
    ms.startHealth = setup.startHealth;
    ms.autoplayFires = setup.autoplayFires;
    ms.startMs = startMs_;
    // input_offset = time_input_offset (default_input_offset, Enhanced >
    // Timing Offset: 0 by default, the 360's -66 there, D18; + the song's
    // input_offset) - lag_calibration; gem_offset = default_gem_offset (the
    // same setting) + the song's gem_offset [C scripts call_startup_scripts,
    // gem_scroller; notes Round 23].
    double timing = setup.timingOffsetMs;
    if (timing != 0 && setup.slowedTraining) {
        const qb::Value* v = g.find(qbkey::key("xenon_practice_mode_geminput_offset"));
        timing += v && (v->type == qb::Type::Float || v->type == qb::Type::Int) ? double(v->number()) : 53.0;
    }
    SDL_Log("song: timing offset %.1f ms (Enhanced %.1f%s)", timing, setup.timingOffsetMs,
            setup.slowedTraining ? (setup.timingOffsetMs != 0 ? ", slowed training + practice offset" : ", slowed training, none at 0") : "");
    ms.inputOffsetMs = float(timing + song.inputOffset - setup.lagMs);
    ms.gemOffsetMs = timing + song.gemOffset;
    ms.lagCalibration = setup.lagMs - setup.audioOffsetMs;  // the stored lag_calibration (the app adds the audio delay)
    whammyRest_ = setup.whammyRest;
    ms.speed = std::clamp(setup.speed, 0.1f, 1.0f);
    ms.random = setup.random;
    drawOffsetMs_ = setup.drawOffsetMs();
    match_ = std::make_unique<Match>();
    if (!match_->start(chart_, tuning_, &g, ms, setup.bossProps, error)) return false;
    // gem_scroller's gem_offset, as the Match leads its gems with it (notes
    // Round 23): the gem lead's offset part, so the highway's gems and fret
    // bars and the band's iterators use the very same value.
    for (size_t p = 0; p < 2; ++p) {
        const int d = std::clamp(ms.difficulty[p], 0, 3);
        gemOffsetMs_[p] = gemLeadMs(&g, d, twoPlayers_, ms.lagCalibration, ms.gemOffsetMs) - gemLeadMs(&g, d, twoPlayers_, 0, 0.0);
    }
    SDL_Log("song: gem_offset %.1f / %.1f ms (gems, fret bars, band iterators)", gemOffsetMs_[0], gemOffsetMs_[1]);
    // p2_faceoff only (faceoff_volumes_init): the guitar volume walk over
    // each player's sections at check_time_early x 1000 + the input offset.
    faceOffVolumeOn_ = ms.mode == GameMode::FaceOff;
    faceOffVolume_ = faceOffVolumeOn_ ? FaceOffVolume(chart_.faceOffP1, chart_.faceOffP2, double(tuning_.checkTimeEarly) * 1000.0 + ms.inputOffsetMs)
                                      : FaceOffVolume();
    player_ = &match_->player(0);
    if (match_->lastNoteEndMs() <= 0) {
        error = song.name + " has no " + difficultyName(difficulty_) + " chart for this mode";
        return false;
    }
    // win_song: get_song_end_time = the latest end (time + length of the last
    // entry) of the expert guitar and rhythm arrays (and the co-op ones when
    // use_coop_notetracks), 2 ms with none; it waits there (the gem
    // scroller's starttime is the transition's start), then Song_Win_Delay
    // seconds, then song_won [C scripts win_song, get_song_end_time,
    // get_song_end_time_for_array, start_gem_scroller; data Song_Win_Delay = 2].
    // The end time E (gameplay-guitar.md 8; SongEnd, shared with --replay).
    songEndMs_ = SongEnd::endTimeMs(chart_, song.useCoopNotetracks);
    // A chart without expert arrays (E 2 ms): the port's own notes' end [I: GH3's are all there].
    if (songEndMs_ <= 2.0) songEndMs_ = std::max(songEndMs_, match_->lastNoteEndMs());
    winDelayMs_ = SongEnd::winDelayMs(g);
    if (twoPlayers_) hud2pOk_ = hud2p_.init(g, *match_);
    // Each player's highway: its character's sys_<name>_1_highway material
    // (player_status.highway_material, set by create_guitarist), else the
    // global fallback [C scripts create_guitarist, setup_highway].
    if (textures) {
        if (uint32_t t = highwayTexture(disc, g, *textures, 0, setup.bossProps, qbkey::key(song.name))) highway_.setSurfaceTexture(t);
        if (twoPlayers_)
            if (uint32_t t = highwayTexture(disc, g, *textures, 1, setup.bossProps, qbkey::key(song.name))) highway2_.setSurfaceTexture(t);
    }
    // The intro counts from current_starttime; the scroller's first frame is
    // the transition's time (fastintro 3000 ms) before it [C start_gem_scroller].
    const double first = startMs_ - leadInMs_;
    hud_.setStart(startMs_);
    hud2p_.setStart(startMs_);
    {
        // current_intro's times (screens.md 4: intro / fastintro / practice / immediate sequence props).
        IntroTimes it;
        if (const qb::Value* ip = g.find(qbkey::key(introProps_.c_str())); ip && ip->st) {
            auto num = [&](const char* k, double d) {
                const qb::Value* v = ip->st->find(qbkey::key(k));
                return v && (v->type == qb::Type::Int || v->type == qb::Type::Float) ? double(v->number()) : d;
            };
            it.highwayStart = num("highway_start_time", it.highwayStart), it.rippleStart = num("button_ripple_start_time", it.rippleStart);
            it.ripplePer = num("button_ripple_per_button_time", it.ripplePer), it.hudStart = num("hud_start_time", it.hudStart);
            it.hudMove = num("hud_move_time", it.hudMove);
        }
        hud_.setIntro(it), hud2p_.setIntro(it), highway_.setIntro(it), highway2_.setIntro(it);
    }
    for (int p = 0; p < players; ++p) {
        Highway2D& hw = p == 0 ? highway_ : highway2_;
        hw.setStart(startMs_, first);
        hw.setLefty(setup.lefty[size_t(p)] && !(setup.mode == GameMode::Boss && p == 1));
        hud2p_.setLefty(p, setup.lefty[size_t(p)]);
        hw.setGemOffset(gemOffsetMs_[size_t(p)]);  // the Match's gem_offset (notes Round 23) [C script gem_scroller]
    }
    // devil_finish: player 2's gem container at x 1000 (off screen) [C script setup_highway].
    if (devilFinish_ && twoPlayers_) highway2_.setContainerX(1000);
    hud2p_.setDevilFinish(devilFinish_);
    hud2p_.setSong(qbkey::key(song.name));
    {
        // get_song_artist_text: the songlist's artist_text ($artist_text_by ...) [C scripts].
        std::string by = "by";
        if (const qb::Value* props = g.find(qbkey::key("gh3_songlist_props")); props && props->st)
            if (const qb::Value* ss = g.field(*props->st, qbkey::key(song.name)); ss && ss->st)
                if (const qb::Value* at = g.field(*ss->st, qbkey::key("artist_text"))) {
                    if (at->type == qb::Type::String || at->type == qb::Type::WString) by = at->str;
                    else if (const qb::Value* gs = g.find(at->key); gs && (gs->type == qb::Type::String || gs->type == qb::Type::WString))
                        by = gs->str;
                }
        // get_song_artist (with_year defaults to 1): artist + the songlist's
        // year string (', 1979') [C script get_song_artist, intro_song_info].
        std::string artist = song.artist;
        if (const qb::Value* props = g.find(qbkey::key("gh3_songlist_props")); props && props->st)
            if (const qb::Value* ss = g.field(*props->st, qbkey::key(song.name)); ss && ss->st)
                if (const qb::Value* y = g.field(*ss->st, qbkey::key("year"));
                    y && (y->type == qb::Type::String || y->type == qb::Type::WString))
                    artist += y->str;
        intro_.setup(song.title, by, artist, startMs_, first, introFast_ ? -6700.0 : -6500.0);
    }
    if (!highwayOk_) SDL_Log("highway: the 2D highway's tables are missing; the debug highway is drawn");
    auto stream = SongStream::open(disc, song.name, error);
    if (!stream) return false;
    if (startMs_ > 0 && !stream->seek(startMs_)) {
        error = song.name + ": cannot start the audio at " + std::to_string(int(startMs_)) + " ms";
        return false;
    }
    // Practice: the song finishes at the section's end (practice_update ends the screen Song_Win_Delay later) [C scripts].
    if (setup.endMs > 0) songEndMs_ = setup.endMs, practiceEnd_ = true;
    // Six channels: guitar L R (muted on a miss), rhythm L R, song L R.
    std::vector<Mixer::Track> tracks(6);
    for (int i = 0; i < 6; ++i) tracks[size_t(i)].pan = (i % 2) ? 1.0f : -1.0f;
    // Player 1's part's stem mutes on its misses; player 2's (on the other
    // part: co-op, the boss's rhythm) on player 2's (Track::guitar2).
    const bool p1Rhythm = setup.mode == GameMode::Coop && setup.rhythm[0];
    const bool p2Other = setup.mode == GameMode::Coop || setup.mode == GameMode::Boss;
    const int p1Stem = p1Rhythm ? 2 : 0;
    tracks[size_t(p1Stem)].guitar = tracks[size_t(p1Stem + 1)].guitar = true;
    if (p2Other) tracks[size_t(2 - p1Stem)].guitar2 = tracks[size_t(3 - p1Stem)].guitar2 = true;
    // The stems' busses: player 1's part First_Player_Lead_Playback; the
    // other part player 2's (Second_Player_Rhythm_Playback, two players on
    // different parts) or the extra stream (Single_Player_Rhythm_Playback);
    // the song Band_Playback [C script startpreloadpaused_song].
    const SoundBusses& sb = soundBusses();
    const int p1Buss = sb.index(qbkey::key("First_Player_Lead_Playback"));
    const int otherBuss = sb.index(qbkey::key(p2Other ? "Second_Player_Rhythm_Playback" : "Single_Player_Rhythm_Playback"));
    const int bandBuss = sb.index(qbkey::key("Band_Playback"));
    for (int c = 0; c < 2; ++c) {
        tracks[size_t(p1Stem + c)].buss = p1Buss;
        tracks[size_t(2 - p1Stem + c)].buss = otherBuss;
        tracks[size_t(4 + c)].buss = bandBuss;
    }
    mixer.play(std::move(stream), std::move(tracks), leadInMs_);
    // Face-off: one guitar instance per player (notes Round 15), both at
    // volume 100 to start (faceoff_volumes_init).
    if (faceOffVolumeOn_) {
        mixer.setGuitarDuet(true);
        faceOffVolume_.init();
        applyFaceOffVolume(mixer);
    }
    // Practice's speed: the streams and the song clock (so the gems, the
    // venue and the intro) run at it [C script start_gem_scroller: setslomo].
    speed_ = std::clamp(setup.speed, 0.1f, 1.0f);
    if (speed_ != 1.0f || setup.slowPitch != 1.0f) {
        mixer.setSlomo(speed_, setup.slowPitch);
        SDL_Log("song: speed %.3f, guitar pitch %.2f", double(speed_), double(setup.slowPitch));
    }
    // The clock waits for the venue: loading the band and the scene here and
    // uploading it on the first frame take a second or more, which ran the
    // intro's clock (its first cameras and poses never showed). GH3 starts
    // the song once the zone is loaded [I].
    mixer.setPaused(true);
    holdClock_ = true;
    // The venue: its scene, cameras and light show (uploaded on the first frame).
    if (!SDL_getenv("GD06_NO_VENUE")) {
        disc_ = &disc;
        const std::string zone = VenueStage::chooseZone(g);
        if (preload_) {
            // The preload (VenuePreload) when it is this song's, zone and intro.
            if (preload_->work.valid()) preload_->work.wait();
            if (preload_->stage && preload_->song == song.name && preload_->zone == zone && preload_->leadInMs == leadInMs_ &&
                preload_->cameras == introCameras_ && preload_->transitionName == transitionName_ && preload_->endMs == setup.endMs && preload_->startMs == startMs_)
                venue_ = std::move(preload_->stage);
            else
                preload_.reset();
        }
        if (!venue_) {
            venue_ = std::make_unique<VenueStage>();
            std::string verr;
            venue_->setIntroCameras(introCameras_);
            venue_->setTransitionName(transitionName_);
            if (!venue_->start(disc, g, zone, chart_, qbkey::key(song.name), leadInMs_, nullptr, verr, startMs_)) {
                SDL_Log("venue: %s", verr.c_str());
                venue_.reset();
            }
        }
        // The light show's snapshot counter carries over from the previous song (stage.md 3.2).
        if (venue_ && sessionLightCounter != 0) venue_->restartLights(g, chart_, sessionLightCounter);
        if (venue_) venue_->setGemOffset(gemOffsetMs_[0]);  // the band's and the drum kicks' iterators (notes Round 23)
        // Diagnostic: GD06_FIXCAM="px,py,pz,lx,ly,lz,fov" holds the camera at p
        // looking at l (frames one band member for side-by-side checks).
        if (const char* fc = std::getenv("GD06_FIXCAM"); fc && venue_) {
            float v[7] = {0, 0, 0, 0, 0, 1, 40};
            if (std::sscanf(fc, "%f,%f,%f,%f,%f,%f,%f", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6]) >= 6) {
                venue::CamPose cam;
                cam.pos = {v[0], v[1], v[2]};
                cam.fov = v[6];
                float f[3] = {v[3] - v[0], v[4] - v[1], v[5] - v[2]};
                const float l = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
                for (float& c : f) c /= l;
                float r[3] = {f[2], 0, -f[0]};  // the camera's +z forward, +y up, -x right (as app.cpp's backdrop)
                const float rl = std::sqrt(r[0] * r[0] + r[2] * r[2]);
                r[0] /= rl, r[2] /= rl;
                const float u[3] = {f[1] * r[2] - f[2] * r[1], f[2] * r[0] - f[0] * r[2], f[0] * r[1] - f[1] * r[0]};
                const float m00 = r[0], m11 = u[1], m22 = f[2];
                float q[4];
                const float tr = m00 + m11 + m22;
                if (tr > 0) {
                    const float sq = std::sqrt(tr + 1.0f) * 2;
                    q[3] = 0.25f * sq, q[0] = (u[2] - f[1]) / sq, q[1] = (f[0] - r[2]) / sq, q[2] = (r[1] - u[0]) / sq;
                } else if (m00 > m11 && m00 > m22) {
                    const float sq = std::sqrt(1.0f + m00 - m11 - m22) * 2;
                    q[3] = (u[2] - f[1]) / sq, q[0] = 0.25f * sq, q[1] = (u[0] + r[1]) / sq, q[2] = (f[0] + r[2]) / sq;
                } else if (m11 > m22) {
                    const float sq = std::sqrt(1.0f + m11 - m00 - m22) * 2;
                    q[3] = (f[0] - r[2]) / sq, q[0] = (u[0] + r[1]) / sq, q[1] = 0.25f * sq, q[2] = (f[1] + u[2]) / sq;
                } else {
                    const float sq = std::sqrt(1.0f + m22 - m00 - m11) * 2;
                    q[3] = (r[1] - u[0]) / sq, q[0] = (f[0] + r[2]) / sq, q[1] = (f[1] + u[2]) / sq, q[2] = 0.25f * sq;
                }
                cam.rot = {q[0], q[1], q[2], q[3]};
                venue_->setFixedCamera(&cam);
            }
        }
    }
    // The song timer: (start time - transition time) / 1000 s, held there
    // through the setup (gameplay-guitar.md 1).
    timerS_ = (startMs_ - leadInMs_) / 1000.0;
    stepMs_ = timerS_ * 1000.0;
    // The song's end chain (SongEnd, shared with --replay), from the timer's start.
    songEnd_.start(songEndMs_, startMs_ - leadInMs_, winDelayMs_, transitionMs_);
    songEnd_.setBattle(match_ && match_->mode() == GameMode::Battle);  // the sudden-death song end (notes Round 17)
    if (twoPlayers_)
        SDL_Log("song %s (%s): %s, %s / %s%s", song.name.c_str(), song.title.c_str(), gameModeName(setup.mode), difficultyName(difficulty_),
                difficultyName(setup.difficulty[1]), setup.suddenDeath ? ", sudden death" : "");
    else
        SDL_Log("song %s (%s, %s): %llu notes", song.name.c_str(), song.title.c_str(), difficultyName(difficulty_),
                static_cast<unsigned long long>(match_->track(0).notes.size()));
    return true;
}

void SongScreen::handle(const InputEvent& e) {
    if ((isFret(e.action) || e.action == Action::Strum) && e.timestampNs != 0) inputs_.push(e);
    else apply(e);
}

void SongScreen::apply(const InputEvent& e) {
    const size_t p = (twoPlayers_ && e.player == 1) ? 1 : 0;
    if (isFret(e.action)) {
        const uint8_t bit = uint8_t(1u << fretOf(e.action));
        held_[p] = e.down ? uint8_t(held_[p] | bit) : uint8_t(held_[p] & ~bit);
        // A joypad's fret press also strums (gd-game-02's input layer) [I for
        // GH3], and so does a keyboard's or pad's with Require Strum off
        // (the keyboard is never a joypad, so e.joypad alone missed it: #70,
        // GD06-115).
        if (e.down && (e.joypad || e.fretsStrum)) strum_[p] = true;
    } else if (e.action == Action::Strum && e.down) {
        strum_[p] = true;
        barStrum_[p] = true;
    } else if (e.action == Action::StarPower) {
        // Select at once, the tilt after its frames (Player) [C 0x82112F28].
        (e.tilt ? tilt_ : star_)[p] = e.down;
        if (!e.down) star_[p] = tilt_[p] = false;
    } else if (e.action == Action::Whammy) {
        // A key or button is fully pressed while held; an analog bar's
        // position comes from setWhammy() every frame (GD06-115).
        if (e.analog) whammyBar_[p] = e.down ? 1.0f : 0.0f;
        else whammyKey_[p] = e.down;
    }
}

void SongScreen::tick(double nowMs, Mixer& mixer) {
    // One input-logic and judge pass per frame, at this frame's song time
    // (gameplay-guitar.md 1, MATCH G-34): the controller as read this frame
    // (every fret / strum event up to now), the step the timer just took.
    lastTickSteps_ = 0;
    const double stepDt = nowMs - stepMs_;
    if (stepDt <= 0) return;  // paused: the timer did not move
    {
        stepMs_ = nowMs;
        ++lastTickSteps_;
        inputs_.drain(SDL_GetTicksNS(), [&](const InputEvent& e) { apply(e); });
        // Decided (a fail, a KO, a boss beaten): the gem scroller stops [C
        // kill_gem_scroller]. Won: nothing is left to judge (a walk's forced
        // end stops the judge too); play_outro kills the song's iterators [C].
        if (match_->outcome() != Match::Outcome::None || won_) return;
        std::array<FrameInput, 2> in{};
        for (size_t p = 0; p < 2; ++p) {
            in[p].frets = held_[p];
            in[p].strum = strum_[p];
            in[p].fretStrum = strum_[p] && !barStrum_[p];
            barStrum_[p] = false;
            in[p].starPower = star_[p];
            in[p].tilt = tilt_[p];
            // A device with a tilt sensor (the guitar's tilt, a gamepad's right
            // stick Y) feeds its raw axis; the judge's rule then decides
            // (gameplay-guitar.md 11: 3 frames at -1.0), not the input layer's.
            in[p].tiltDevice = tiltHas_[p];
            in[p].tiltValue = tiltHas_[p] ? tiltReading(tiltRy_[p]) : 0.0f;
            // The judge takes the 360's raw axis, pressed = negative (the
            // lab's bar rests at 0 and goes to -32768): the live bar (0 rest
            // .. 1 pressed; key, gamepad or guitar) is fed negated, so the
            // dead zone leaves the rest "pushed" for the battle Whammy repair
            // and a press moves rightx down (Round 28 1).
            in[p].whammy = liveWhammyAxis(whammy(int(p)));
            in[p].whammyRest = whammyRest_[p];
            strum_[p] = false;
        }
        match_->frame(stepMs_, stepDt, in);
        // The face-off volume walk runs in the per-frame update, before this
        // frame's hit / miss writes (notes Round 15).
        if (faceOffVolumeOn_) faceOffVolume_.step(stepMs_);
        for (int p = 0; p < match_->players(); ++p) shownHeld_[size_t(p)] = match_->shownInput(p).frets;
        // The venue's update (the band's animation and physics) waits for
        // the frame's physics step, after the scripts (boot.md 4.5 steps 3, 4: physics()).
        if (venue_) venueSteps_.push_back({stepMs_, player_->stats().health, match_->players() == 1 && player_->stats().starPowerActive});
        // star_power_on<p>: the player's band member's guitarist_idle handler
        // (handle_star_power) [C scripts guitarist_idle, handle_star_power].
        for (int p = 0; p < match_->players() && p < 2; ++p) {
            const bool on = match_->player(p).stats().starPowerActive;
            if (venue_ && on && !spSeen_[size_t(p)]) venue_->starPowerAnim(p, stepMs_);
            if (on != spSeen_[size_t(p)]) SDL_Log("star power: player %d %s at %.0f ms", p + 1, on ? "on" : "off", stepMs_);
            spSeen_[size_t(p)] = on;
        }
        if (twoPlayers_) hud2p_.update(*match_, stepMs_);
        else hud_.update(player_->stats(), stepMs_);
        const GameMode mode = match_->mode();
        const bool twoModes = mode == GameMode::Coop || mode == GameMode::FaceOff || mode == GameMode::ProFaceOff;
        for (int p = 0; p < match_->players(); ++p) {
            Player& pl = match_->player(p);
            Highway2D& hw = p == 0 ? highway_ : highway2_;
            hw.step(pl.stats(), stepMs_, stepDt, match_->battleMode(), twoModes);
            hw.stepTails(pl, match_->track(p), stepMs_, whammy(p), !match_->battleMode());
            const bool other = match_->mode() == GameMode::Coop || match_->mode() == GameMode::Boss;
            for (const PlayerEvent& ev : pl.events()) {
                if (p == 0 && venue_ && ev.note >= 0 && (ev.kind == PlayerEvent::Kind::Hit || ev.kind == PlayerEvent::Kind::Miss))
                    venue_->playerNote(stepMs_, ev.kind == PlayerEvent::Kind::Hit,
                                       size_t(ev.note) < match_->track(0).notes.size() ? uint8_t(match_->track(0).notes[size_t(ev.note)].frets) : 0);
                const bool hit = ev.kind == PlayerEvent::Kind::Hit;
                if (faceOffVolumeOn_) {
                    // The same per-player guitar_volume as the section walk; last write wins.
                    if (hit) faceOffVolume_.hit(p);
                    else if (ev.kind == PlayerEvent::Kind::Miss) faceOffVolume_.miss(p);
                    else if (ev.kind == PlayerEvent::Kind::Overstrum) faceOffVolume_.overstrum(p);
                } else if (hit || ev.kind == PlayerEvent::Kind::Miss || ev.kind == PlayerEvent::Kind::Overstrum) {
                    if (p == 1 && other) mixer.setGuitar2Audible(hit);
                    else mixer.setGuitarAudible(hit);
                }
                // GuitarEvent_MissedNote: a passing note missed with the guitar already
                // muted pulses the highway black; else the guitar mutes [C script].
                if (ev.kind == PlayerEvent::Kind::Miss && muted_[size_t(p)]) hw.missPulse(stepMs_);
                if (ev.kind == PlayerEvent::Kind::Miss) hw.noteMissed(ev.note);
                if (hit || ev.kind == PlayerEvent::Kind::Miss || ev.kind == PlayerEvent::Kind::Overstrum) muted_[size_t(p)] = !hit;
                if (hit && ev.note >= 0)
                    hw.noteHit(match_->track(p).notes[size_t(ev.note)].frets, shownHeld_[size_t(p)], stepMs_, pl.stats().starPowerActive);
            }
        }
        if (faceOffVolumeOn_) applyFaceOffVolume(mixer);
        // Battle / boss: the scripts that move gem_container<p>: shake_highway
        // (Amp Overload), then hammer_highway for an attack's hit on that
        // player (-/+70, 50; 0.1 s) and Death Drain's bites (0, 30; 0.01 s)
        // [C scripts battle_trigger_on, bossbattle_trigger_on, bite_particle].
        if (match_->battleMode() && twoPlayers_)
            for (int p = 0; p < match_->players(); ++p) {
                Highway2D& hw = p == 0 ? highway_ : highway2_;
                const Match::BattleSide& b = match_->battle(p);
                hw.stepBattle(stepMs_, b.shakeUntil >= 0 && b.shakeUntil > stepMs_);
                if (b.highwayPushAt != lastHammer_[size_t(p)]) {
                    lastHammer_[size_t(p)] = b.highwayPushAt;
                    hw.hammer(stepMs_, p == 0 ? -70.0f : 70.0f, 50, 0.1f);
                }
                for (const Hud2P::Bite& bt : hud2p_.bites())
                    if (bt.player == p) hw.hammer(stepMs_, 0, 30, 0.01f);
            }
        if (onStep) onStep(*this, stepMs_);
        match_->clearEvents();
    }
}

bool SongScreen::frame(Canvas& canvas, Mixer& mixer, const TextureCache* textures) {
    advance(canvas, mixer, float(kStepMs / 1000.0));
    physics();
    return finish(canvas, mixer, textures);
}

void SongScreen::physics() {
    lastPhysicsSteps_ = int(venueSteps_.size());
    if (!venue_) return venueSteps_.clear();
    perf::Scope ps(perf::VenueUpdate);
    for (const VenueStep& v : venueSteps_) venue_->update(v.ms, v.health, v.starPower);
    venueSteps_.clear();
    sessionLightCounter = venue_->lights().counter();
}

void SongScreen::advance(Canvas& canvas, Mixer& mixer, float deltaS) {
    if (holdClock_) {
        holdClock_ = false;
        std::string verr;
        if (venue_ && !venue_->view() && !venue_->attach(canvas.renderer().device(), *disc_, verr)) {
            SDL_Log("venue: %s", verr.c_str());
            venue_.reset();
        }
        mixer.setPaused(false);
        // The intro, encore, boss, Aerosmith entrance and dmcintro transitions'
        // play_intro_anims (not the fast intro's or practice's) [C data Common_*_Transition].
        if (venue_ && (introCameras_ == "cameras_intro" || introCameras_ == "cameras_encore" || introCameras_ == "cameras_boss" ||
                       transitionName_ == "Aerosmith_Entrance" || transitionName_ == "DMCIntro"))
            venue_->introAnims(startMs_ - leadInMs_, twoPlayers_ && match_->mode() == GameMode::Coop);
    }
    // The mixer's clock already runs from -leadIn (Mixer::songTimeMs: the
    // lead-in's silent frames before the song's first sample): the song's
    // time is it plus the start. It subtracted the lead-in a second time,
    // so the music played 3 s (then, with the 8 s intro, 8 s) ahead of the gems.
    // The song timer: + the frame's delta, once per frame, nothing else
    // (no audio clock). [Assumed (UNKNOWN in gameplay-guitar.md 1): the step
    // is the delta times the slow motion (practice's speed), and the first
    // step is taken on the song's first frame after the loading screen's removal.]
    // (The song-won transition over, the original's scripts pause the game
    // and the timer stops, gameplay-guitar.md 8: here the app's pause gives
    // the 0 delta; SongEnd::timerRuns models it for --replay, which has no
    // scripts. Stopping it here stalls our won flow's scripts, which run on
    // this timer.)
    timerS_ += double(deltaS);
    const double now = timerS_ * 1000.0;
    // The audio follows the timer: ahead by more than 20 ms (a long frame,
    // its delta capped), it waits until the timer reaches it.
    // (Not while the song is paused: deltaS 0, the pause menu owns the mixer.)
    if (deltaS > 0) {
        const double audio = mixer.songTimeMs() + startMs_;
        if (audio - now > 20.0) {
            if (!audioHeld_) ++audioHolds_;
            mixer.setPaused(true), audioHeld_ = true;
        } else if (audioHeld_ && audio <= now) {
            mixer.setPaused(false), audioHeld_ = false;
        } else if (audioHeld_) {
            mixer.setPaused(true);  // a resume from the pause menu let it go on
        }
    }
    // The first gem's arrival against the clocks (walk practice's sync check):
    // the frame clock where it reaches its time, the wall clock since the
    // first frame scaled by the speed, and the audio's own clock.
    {
        const uint64_t ns = SDL_GetTicksNS();
        if (!sync_.wall0) sync_.wall0 = ns, sync_.song0 = now, sync_.speed = speed_;
        const NoteTrack& t0 = match_->track(0);
        double first = -1;
        for (const TrackNote& n : t0.notes)
            if (n.time >= startMs_) {
                first = n.time;
                break;
            }
        if (!sync_.measured && first >= 0 && now >= first) {
            sync_.measured = true;
            sync_.noteMs = first;
            sync_.lateMs = now - first;
            sync_.clockErrMs = now - (sync_.song0 + double(ns - sync_.wall0) / 1e6 * speed_);
            sync_.audioErrMs = now - (mixer.songTimeMs(ns) + startMs_);
            SDL_Log("song: first gem (%.0f ms) at %.1f ms, speed %.3f: %.1f ms past it, wall clock x speed %+.1f ms, audio clock %+.1f ms",
                    first, now, double(speed_), sync_.lateMs, sync_.clockErrMs, sync_.audioErrMs);
        }
    }
    // GD06_CLOCKLOG=1: the song clock against the wall clock, each second (development aid).
    static const bool clockLog = SDL_getenv("GD06_CLOCKLOG") != nullptr;
    if (clockLog && std::floor(now / 1000.0) != std::floor(lastMs_ / 1000.0))
        SDL_Log("clock: wall %llu ms, song %.0f ms", (unsigned long long)SDL_GetTicks(), now);
    lastMs_ = now;
    {
        perf::Scope ps(perf::SongTick);
        tick(now, mixer);
    }
    // The song end's script waits: one step a game frame, after the judge
    // (gameplay-guitar.md 8). Not in practice (its section end ends it) nor
    // once the song is decided (failed, a KO).
    // A failed song: the song-lost transition from the next frame, as --replay
    // runs it (SongEnd::failed, MATCH G-28). Here the timer stop stays with the
    // scripts (GuitarEvent_SongFailed_Spawned's pausegame after Transition_Wait,
    // which waits on the song time itself), so SongEnd only keeps the count.
    if (!practiceEnd_) {
        // A boss KO: pause, the 0.2 s wait, then the song-lost transition (notes Round 30 5).
        if (match_->outcome() == Match::Outcome::Failed && !lostStarted_ && match_->mode() == GameMode::Boss) lostStarted_ = true, songEnd_.bossKo(lostMs_, deltaS);
        else if (match_->outcome() == Match::Outcome::Failed && !lostStarted_) lostStarted_ = true, songEnd_.failed(lostMs_, now / 1000.0);
        // A battle KO: the song-won transition from this frame (notes Round 19).
        else if (match_->mode() == GameMode::Battle && match_->outcome() != Match::Outcome::None && match_->outcome() != Match::Outcome::Failed && !lostStarted_) lostStarted_ = true, songEnd_.battleKo(now / 1000.0);
        else if (match_->outcome() == Match::Outcome::None || lostStarted_) songEnd_.frame(deltaS, *match_, now / 1000.0);
    }
}

bool SongScreen::finish(Canvas& canvas, Mixer& mixer, const TextureCache* textures) {
    (void)mixer;
    const double now = lastMs_;
    draw(canvas, now, textures);
    // GD06_END_AT=<song ms> / GD06_FAIL_AT=<song ms>: end (win) or fail the song then (walk tests).
    // Per song: a walk's end / fail times change between songs (battle_sd's
    // sudden-death retry runs with none); the env overrides stay fixed.
    const double endAt = SDL_getenv("GD06_END_AT") ? std::atof(SDL_getenv("GD06_END_AT")) : walkEndMs_;
    const double failAt = SDL_getenv("GD06_FAIL_AT") ? std::atof(SDL_getenv("GD06_FAIL_AT")) : walkFailMs_;
    if (failAt >= 0 && now >= failAt && finishedAt_ < 0) forcedFail_ = true, finishedAt_ = now;
    // A walk's forced end: the song's end marker and its delay at once.
    if (endAt >= 0 && now >= endAt && finishedAt_ < 0) forcedEnd_ = true;
    if (match_->outcome() != Match::Outcome::None && finishedAt_ < 0) finishedAt_ = now;
    // Played to the end: song_won at the end marker + Song_Win_Delay [C script
    // win_song]; practice: the section's end, then the screen's end 2 s later.
    bool justWon = false;
    if (finishedAt_ < 0 && practiceEnd_ && now >= songEndMs_) finishedAt_ = now;
    // (SongEnd: song_won, and the song-won transition's star power reset.)
    if (finishedAt_ < 0 && !practiceEnd_) {
        if (forcedEnd_) songEnd_.forceWon();
        if (songEnd_.won()) won_ = justWon = true, finishedAt_ = now;
    }
    // The song's end: GH3 plays the SongWon / SongLost transition over the
    // venue (play_outro: the HUD and the gems gone; the band's win / lose
    // stance, cameras_win / cameras_lose) for its time, then the results [C
    // data Common_SongWon_Transition]. A won song (song_won) starts it with
    // GuitarEvent_SongWon_Spawned's Transition_Play songwon; the others as
    // they are decided.
    if (finishedAt_ >= 0 && venue_ && !outro_) {
        outro_ = true;
        const bool lost = failed();
        const GameMode m = match_->mode();
        const bool versus = m == GameMode::FaceOff || m == GameMode::ProFaceOff || m == GameMode::Battle;
        const Match::Outcome o = match_->outcome();
        const bool p1Won = o == Match::Outcome::P1Wins || (o == Match::Outcome::None && match_->winnerAtEnd() == 0);
        venue_->outro(now, !lost, versus, p1Won, m == GameMode::Boss);
    }
    // Won or decided with GH3's scripts on (ui/song_hooks): the song goes on
    // under them (the venue, the highway until disable_highway) until
    // kill_gem_scroller; alone (--song) and practice: over 2 s later, App
    // drawing the venue meanwhile (drawOutro).
    const bool more = (holdAfterWin_ && (won_ || decided())) || finishedAt_ < 0 || now < finishedAt_ + 2000.0;
    // The numbers: at the end, at song_won, or as a held song is decided.
    const bool report = (!more || justWon || (holdAfterWin_ && decided())) && !reported_;
    if (report) reported_ = true;
    if (report && twoPlayers_) {
        // The two players' numbers and the mode's (walks and the self-test read them).
        const Match::Counters& k = match_->counters();
        const Hud2P::Counters& h = hud2p_.counters();
        for (int p = 0; p < 2; ++p) {
            const PlayerStats& s = match_->player(p).stats();
            SDL_Log("player %d: score %lld, %d / %d notes, best streak %d, health %.3f, star power %.1f (%d used), attacks fired %d, received %d, "
                    "cards %d, stolen %d, repaired %d",
                    p + 1, static_cast<long long>(s.score), s.notesHit, s.totalNotes, s.bestRun, double(s.health), double(s.starPower),
                    s.starPowerUses, k.fired[size_t(p)], k.received[size_t(p)], k.cards[size_t(p)], k.stolen[size_t(p)], k.repaired[size_t(p)]);
        }
        SDL_Log("match: %s, outcome %d, winner %d, raise-axe %d, co-op star power %d, boss forced misses %d; hud2p: score %llu, needle %llu, "
                "lead %llu, cards %llu, attack texts %llu, missing textures %llu",
                gameModeName(match_->mode()), int(match_->outcome()), match_->winnerAtEnd() + 1, k.raiseAxe, k.coopActivations, k.forcedMisses[1],
                (unsigned long long)h.scoreChanges, (unsigned long long)h.needleChanges, (unsigned long long)h.leadChanges,
                (unsigned long long)h.cardsShown, (unsigned long long)h.attackTexts, (unsigned long long)h.missingTextures);
    } else if (report) {
        const Hud2D::Counters& h = hud_.counters();
        SDL_Log("hud: score %llu, needle %llu, tubes %llu, multiplier %llu, streak bar in %llu / out %llu, dial flips %llu, combos %llu, "
                "danger %llu, star ready %llu / on %llu / off %llu, flames %llu, missing textures %llu",
                (unsigned long long)h.scoreChanges, (unsigned long long)h.needleChanges, (unsigned long long)h.tubeChanges,
                (unsigned long long)h.multiplierChanges, (unsigned long long)h.streakBarIns, (unsigned long long)h.streakBarOuts,
                (unsigned long long)h.dialFlips, (unsigned long long)h.combos, (unsigned long long)h.dangerStarts,
                (unsigned long long)h.starReady, (unsigned long long)h.starActivations, (unsigned long long)h.starOffs,
                (unsigned long long)highway_.flamesStarted, (unsigned long long)h.missingTextures);
        SDL_Log("tails: holds %llu, dead %llu, star whammys %llu", (unsigned long long)highway_.holdFxStarted,
                (unsigned long long)highway_.deadTails, (unsigned long long)highway_.starWhammys);
    }
    return more;
}

Highway2D::Effects SongScreen::effects(int p, double) const {
    Highway2D::Effects fx;
    if (!match_->battleMode()) return fx;
    const Match::BattleSide& b = match_->battle(p);
    fx.leftyGems = b.leftyGems, fx.leftyButtons = b.leftyButtons;
    const Match* m = match_.get();
    fx.hidden = [m, p](size_t n) { return m->gemHidden(p, n); };
    // Star gems: sys_BattleGEM_*, with the phrase's card icon (rolled when its first gem was made) [C 0x82120C90, 0x821217A0].
    fx.battle = true;
    fx.card = [m, p](size_t n) -> uint32_t {
        const NoteTrack& t = m->track(p);
        if (n >= t.notes.size() || t.notes[n].phrase < 0) return 0;
        const std::vector<int>& pc = m->battle(p).phraseCard;
        const size_t ph = size_t(t.notes[n].phrase);
        const int card = ph < pc.size() ? pc[ph] : -1;
        return card >= 0 && card < int(m->battleData().powerups.size()) ? m->battleData().powerups[size_t(card)].cardTexture : 0;
    };
    fx.whammyLeft = std::max(0, b.whammyLeft);
    fx.broken = b.broken;
    // Amp Overload's shake and the hits' / bites' hammer_highway: Highway2D::stepBattle / hammer.
    return fx;
}

bool SongScreen::drawOutro(Canvas& /*c*/, double ms) {
    if (!venue_ || !venue_->view()) return false;
    venue_->advance(ms);
    venue_->draw(ms);
    return true;
}

void SongScreen::draw(Canvas& c, double now, const TextureCache* textures) {
    if (venue_) {
        // The venue first, under the 2D highway and HUD.
        std::string verr;
        if (!venue_->view() && !venue_->attach(c.renderer().device(), *disc_, verr)) {
            SDL_Log("venue: %s", verr.c_str());
            venue_.reset();
        } else {
            c.flush();
            bool sp = false;  // Enhanced > Blur on Star Power
            for (int pl = 0; pl < (twoPlayers_ ? 2 : 1); ++pl) sp = sp || match_->player(pl).stats().starPowerActive;
            venue_->setStarPower(sp);
            venue_->advance(now);
            venue_->draw(now);
        }
    }
    perf::Scope perfHighway(perf::Highway);
    const PlayerStats& st = player_->stats();
    char text[160];
    // play_outro: destroy_hud, the gems killed [C script]; a won song's
    // highway and HUD follow the scripts (hideHud / hideHighway).
    if (outro_ && !won_ && !holdAfterWin_) return;
    if (twoPlayers_ && highwayOk_ && textures) {
        // GH3's two highways (x_offset_p2 left / right) and the mode's HUD.
        for (int p = 0; p < 2 && !highwayHidden_; ++p) {
            Highway2D& hw = p == 0 ? highway_ : highway2_;
            hw.setEffects(effects(p, now));
            hw.draw(c, *textures, match_->track(p), match_->player(p), now + drawOffsetMs_, shownHeld_[size_t(p)]);
        }
        if (hud2pOk_ && !hudHidden_) hud2p_.draw(c, *textures, *match_, now);
        intro_.draw(c, introText_, now);
        return;
    }
    const NoteTrack& track_ = match_->track(0);
    if (highwayOk_ && textures && !std::getenv("GD06_DEBUG_HIGHWAY")) {
        if (!highwayHidden_) highway_.draw(c, *textures, track_, *player_, now + drawOffsetMs_, shownHeld_[0]);
        if (!hudHidden_) hud_.draw(c, *textures, now);
        intro_.draw(c, introText_, now);
        if (std::getenv("GD06_HUD_NUMBERS")) {  // development aid: the numbers behind the HUD
            std::snprintf(text, sizeof text, "%lld   x%d   streak %d", static_cast<long long>(st.score), st.multiplier(), st.currentRun);
            c.text(40, 680, 2, SDL_Color{255, 255, 255, 255}, text);
            std::snprintf(text, sizeof text, "rock %.2f  star %.0f%s", double(st.health), double(st.starPower), st.starPowerActive ? " ON" : "");
            c.text(1000, 680, 2, SDL_Color{255, 255, 255, 255}, text);
        }
        return;
    }
    // The debug highway (development aid until M4): five lanes, gems
    // scrolling down to the strike line over 1.5 s.
    const float x0 = 440, laneW = 80, top = 60, strike = 620;
    const double ahead = 1500.0;
    for (int l = 0; l < 5; ++l) c.fillRect(x0 + l * laneW + 38, top, 4, strike - top, SDL_Color{60, 60, 70, 255});
    c.fillRect(x0, strike - 2, laneW * 5, 4, SDL_Color{200, 200, 200, 255});
    for (size_t i = player_->current() > 3 ? player_->current() - 3 : 0; i < track_.notes.size(); ++i) {
        const TrackNote& n = track_.notes[i];
        if (n.time > now + ahead) break;
        const float y = strike - float((n.time - now) / ahead) * (strike - top);
        const float tail = n.sustain ? float(n.holdMs / ahead) * (strike - top) : 0;
        for (int l = 0; l < 5; ++l) {
            if (!(n.frets & (1 << l))) continue;
            const SDL_Color col = kFretColors[l];
            if (tail > 0) c.fillRect(x0 + l * laneW + 34, std::max(top, y - tail), 12, std::min(tail, y - top), col);
            if (y > strike + 30 || i < player_->current()) continue;
            const float s = n.hopo ? 22 : 30;
            c.fillRect(x0 + l * laneW + 40 - s / 2, y - s / 3, s, s * 2 / 3, n.phrase >= 0 ? SDL_Color{200, 230, 255, 255} : col);
        }
    }
    for (int l = 0; l < 5; ++l)
        if (held_[0] & (1 << l)) c.fillRect(x0 + l * laneW + 20, strike + 10, 40, 8, kFretColors[l]);
    const PlayerStats& s = player_->stats();
    char line[160];
    std::snprintf(line, sizeof line, "%lld  x%d  streak %d  health %.2f  star %.0f%s", static_cast<long long>(s.score), s.multiplier(),
                  s.currentRun, double(s.health), double(s.starPower), s.starPowerActive ? " ACTIVE" : "");
    c.text(40, 680, 2, SDL_Color{255, 255, 255, 255}, line);
    c.text(40, 20, 2, SDL_Color{200, 200, 200, 255}, song_.title + " - " + song_.artist);
    c.text(40, 44, 1, SDL_Color{150, 150, 150, 255}, "debug highway (development aid; GH3's own highway comes with M4)");
    if (finishedAt_ >= 0) {
        std::snprintf(line, sizeof line, "%s  %d / %d notes", s.failed ? "SONG FAILED" : "SONG COMPLETE", s.notesHit, int(track_.notes.size()));
        c.textCentered(640, 340, 3, SDL_Color{255, 255, 255, 255}, line);
    }
}

void SongScreen::setGuitaristAssetContext(Globals& g, uint32_t songKey) {
    // create_band_member: `if (name = Guitarist) change guitarist_asset_context
    // = <assetcontext>`, the body's musician_body entry's asset_context (0 when
    // it has none) [C scripts create_band_member, load_musician_pak_file].
    uint32_t ctx = 0;
    std::string who = "-";
    for (const band::Member& m : band::chooseBand(g, VenueStage::chooseZone(g), songKey))
        if (m.role == band::Role::Guitarist) {
            if (const qb::Struct* b = band::bodyDesc(g, m.body))
                if (const qb::Value* ac = b->find(qbkey::key("asset_context")))
                    ctx = ac->type == qb::Type::String || ac->type == qb::Type::WString ? qbkey::key(ac->str) : ac->key;
            who = qbkey::name(m.body);
            break;
        }
    qb::Value* v = g.ensure(qbkey::key("guitarist_asset_context"));
    *v = qb::Value{};
    v->type = qb::Type::Key;
    v->key = ctx;
    SDL_Log("song: guitarist_asset_context %s (%s)", ctx ? qbkey::name(ctx).c_str() : "0", who.c_str());
}

uint32_t SongScreen::highwayTexture(const Disc& disc, const Globals& g, TextureCache& tex, int p, uint32_t bossProps,
                                    uint32_t songKey) const {
    // The player's guitarist as create_guitarist_profile leaves it in
    // player_status (character_id, outfit, style): a song whose band forces
    // its guitarist (aerosmith_band: JoeP, his per-venue style) overrides the
    // player's pick; a boss's player 2 is its character_profile, outfit 1
    // style 1. create_guitarist then takes the profile's `highway` (when not
    // 'standard'), else its name, as <h>: the body
    // Guitarist_<h>_Outfit<o>_Style<s>, whose pak holds the material
    // sys_<h>_1_highway [C scripts create_guitarist_profile, create_guitarist,
    // start_gem_scroller] (issue #200: the player's pick was read, not JoeP).
    auto structOf = [&g](uint32_t k) -> const qb::Struct* {
        const qb::Value* v = g.find(k);
        return v && v->st ? v->st.get() : nullptr;
    };
    auto keyOf = [](const qb::Value* v) -> uint32_t {
        if (!v) return 0;
        if (v->type == qb::Type::String || v->type == qb::Type::WString) return qbkey::key(v->str);
        return v->key;
    };
    auto strOf = [](const qb::Value* v) {
        return v && (v->type == qb::Type::String || v->type == qb::Type::WString) ? v->str : std::string();
    };
    const qb::Struct* prof = nullptr;
    int outfit = 1, style = 1;
    if (p == 1 && bossProps) {
        if (const qb::Struct* b = structOf(bossProps))
            if (const qb::Value* cp = g.field(*b, qbkey::key("character_profile"))) {
                const uint32_t charId = keyOf(cp);
                if (const qb::Value* a = g.find(qbkey::key("musician_profiles")); a && a->arr)
                    for (const qb::Value& e : a->arr->values)
                        if (e.st && keyOf(e.st->find(qbkey::key("name"))) == charId) prof = e.st.get();
            }
    } else {
        // chooseBand resolves the band override; its guitarist(s): one player
        // the Guitarist; two players the one at guitarist_player<p+1>.
        const bool two = twoPlayers_;
        const std::string want = two ? (p == 0 ? "guitarist_player1" : "guitarist_player2") : "";
        for (const band::Member& m : band::chooseBand(g, VenueStage::chooseZone(g), songKey)) {
            const bool hit = two ? m.waypoint == want : m.role == band::Role::Guitarist;
            if (hit && m.profile) {
                prof = m.profile, outfit = m.outfit, style = m.style;
                break;
            }
        }
    }
    if (!prof) prof = band::findProfile(g, "axel");
    if (!prof) return 0;
    std::string name = strOf(prof->find(qbkey::key("name")));
    if (const std::string h = strOf(prof->find(qbkey::key("highway"))); !h.empty() && h != "standard") name = h;
    if (name.empty()) name = "axel";
    const uint32_t material = qbkey::key("sys_" + name + "_1_highway_sys_" + name + "_1_highway");
    SDL_Log("highway: player %d uses sys_%s_1_highway (outfit %d style %d)", p + 1, name.c_str(), outfit, style);
    if (uint32_t t = tex.materialTexture(material)) return t;
    char body[160];
    std::snprintf(body, sizeof body, "Guitarist_%s_Outfit%d_Style%d", name.c_str(), outfit, style);
    if (const qb::Struct* bd = band::bodyDesc(g, qbkey::key(body)))
        if (const qb::Value* pk = bd->find(qbkey::key("pak")); pk && (pk->type == qb::Type::String || pk->type == qb::Type::WString)) {
            const std::string path = band::pakPath(pk->str);
            if (disc.exists(path)) tex.loadPak(disc, path);
        }
    const uint32_t t = tex.materialTexture(material);
    if (!t) SDL_Log("highway: no %s highway material for player %d (the global highway)", name.c_str(), p + 1);
    return t;
}

void SongScreen::outroCameras(double ms, const std::string& prefix) {
    if (!venue_ || outroPrefix_ == prefix) return;
    outroPrefix_ = prefix;
    venue_->outroCameras(ms, prefix);
    SDL_Log("song: end transition %s", prefix.c_str());
}

bool SongScreen::hasMember(uint32_t object) const {
    if (!venue_ || !venue_->band()) return false;
    for (const Band::Entry& e : venue_->band()->members())
        if (e.model && e.model->member.object == object) return true;
    return false;
}

bool SongScreen::memberPlayAnim(uint32_t object, const qb::Struct& params, double ms) {
    if (!venue_ || !venue_->band()) return false;
    for (Band::Entry& e : venue_->band()->members())
        if (e.model && e.model->member.object == object) {
            // handle_play_anim reads `anim`; play_battle_anim's data names it `Anim`
            // (keys are case-insensitive) [C scripts].
            e.anim.playAnim(params, ms);
            return true;
        }
    return false;
}

void SongScreen::playClip(int role, uint32_t clip, uint32_t stance, bool cycle, double ms) {
    if (venue_) venue_->playClip(role, clip, stance, cycle, ms);
}

void SongScreen::applyFaceOffVolume(Mixer& mixer) {
    // The frame's instance writes (UpdateGuitarVolume) to the mixer.
    for (int p = 0; p < 2; ++p)
        if (faceOffVolume_.written(p)) {
            const FaceOffVolume::Level& l = faceOffVolume_.level(p);
            mixer.setGuitarLevel(p, l.left, l.right, l.ramp);
        }
    faceOffVolume_.clearWritten();
}
