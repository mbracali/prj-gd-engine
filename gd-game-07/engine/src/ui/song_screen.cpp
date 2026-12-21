// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "ui/song_screen.h"

#include "data/pak.h"
#include "render/hitch.h"

#include "audio/sound_buss.h"

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_timer.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <exception>

#include "audio/mixer.h"
#include "audio/song_stream.h"
#include "data/qs.h"
#include "data/band.h"
#include "data/disc.h"
#include "data/qbkey.h"
#include "render/band.h"
#include "render/canvas.h"
#include "render/texture_cache.h"
#include "render/venue_stage.h"
#include "script/globals.h"

namespace {

constexpr double kStepMs = 1000.0 / 60.0;  // GH3 runs its judge once per game frame [I: 60 Hz]
// The intro before the music: the transition's time (fastintro 3000 ms,
// intro / boss 8000, encore 5000), its cameras the Transition_CameraCut
// prefix in its Common_ table [C script start_gem_scroller: starttime -=
// Transition_GetTime; data Default_ / Common_<t>_Transition].
struct IntroTransition {
    double ms = 3000;
    std::string cameras = "cameras_fastintro";
    bool fast = true;
    // The transition's play_intro: {fast} fastintro_sequence_props, {practice}
    // practice_sequence_props, {} intro_sequence_props; none for Immediate [C
    // data Common_*_Transition, script play_intro].
    std::string introProps = "fastintro_sequence_props";
};

// A zone's own transition (<zone>_<type>_Transition: z_harbor_Intro_Transition
// 9900 ms) from the zone's QB files, as Transition_GetProps looks it up before
// default_<type>_Transition [C script guitar_transitions.qb]; null: none.
std::shared_ptr<const qb::Struct> zoneTransition(const Disc* disc, const std::string& zone, const std::string& name) {
    if (!disc || zone.empty() || SDL_getenv("GD07_ZONE_TRANSITION_LEGACY")) return nullptr;
    const std::string path = "DATA/COMPRESSED/ZONES/" + zone + ".pak.xen";
    try {
        if (!disc->exists(path)) return nullptr;
        const auto pak = Pak::shared(*disc, path);
        const uint32_t want = qbkey::key(zone + "_" + name + "_Transition");
        for (const PakEntry& e : pak->entries()) {
            if (e.type != qbkey::key(".qb")) continue;
            auto [p, n] = pak->data(e);
            const qb::File f = qb::decode(p, n);
            if (const qb::Value* v = f.find(want); v && v->st) return v->st;
        }
    } catch (const std::exception&) {
    }
    return nullptr;
}

IntroTransition introTransition(const Globals& g, uint32_t key, const Disc* disc = nullptr, const std::string& zone = std::string()) {
    IntroTransition t;
    // debugintro plays as intro [C script Transition_SelectTransition].
    static const char* const kNames[] = {"FastIntro", "Intro", "Encore", "Boss", "Practice", "Immediate", "RestartEncore", "RestartBoss"};
    std::string name = "FastIntro";
    for (const char* n : kNames)
        if (key == qbkey::key(n)) name = n;
    if (key == qbkey::key("debugintro")) name = "Intro";
    t.fast = name == "FastIntro";
    t.introProps = name == "FastIntro" || name == "RestartEncore" || name == "RestartBoss" ? "fastintro_sequence_props"
                   : name == "Practice"                                                  ? "practice_sequence_props"
                   : name == "Immediate"                                                 ? ""
                                                                                         : "intro_sequence_props";
    if (const qb::Value* d = g.find(qbkey::key("Default_" + name + "_Transition")); d && d->st)
        if (const qb::Value* tm = d->st->find(qbkey::key("time"))) t.ms = tm->number();
    // The zone's own time first (the owner's "awkward wait": World Tour's
    // venues play a 9.9 s intro, the default is 20 s).
    if (const auto zt = zoneTransition(disc, zone, name))
        if (const qb::Value* tm = zt->find(qbkey::key("time"))) t.ms = tm->number();
    if (const qb::Value* c = g.find(qbkey::key("Common_" + name + "_Transition")); c && c->st)
        if (const qb::Value* tab = c->st->find(qbkey::key("ScriptTable")); tab && tab->arr)
            for (const qb::Value& e : tab->arr->values)
                if (e.st)
                    if (const qb::Value* scr = e.st->find(qbkey::key("scr")); scr && scr->key == qbkey::key("Transition_CameraCut"))
                        if (const qb::Value* ps = e.st->find(qbkey::key("params")); ps && ps->st)
                            if (const qb::Value* pre = ps->st->find(qbkey::key("prefix")); pre && !pre->str.empty()) t.cameras = pre->str;
    return t;
}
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
    p->transition = transition;
    const IntroTransition intro = introTransition(*snap, transition);  // the zone's own time: on the worker (below)
    p->leadInMs = intro.ms;
    p->cameras = intro.cameras;
    VenuePreload* raw = p.get();
    const Disc* d = &disc;
    p->work = std::async(std::launch::async, [raw, d] {
        const uint64_t t0 = SDL_GetTicksNS();
        try {
            // The zone's own intro time (its QB files read here, off the
            // frame: on the main thread it held a frame 273 ms).
            raw->leadInMs = introTransition(*raw->globals, raw->transition, d, raw->zone).ms;
            raw->chart = std::make_unique<Chart>(loadChart(*d, raw->song));
            if (raw->endMs > 0)
                for (PartChart& pc : raw->chart->parts)
                    for (auto& notes : pc.notes)
                        notes.erase(std::remove_if(notes.begin(), notes.end(), [&](const ChartNote& n) { return double(n.time) > raw->endMs; }),
                                    notes.end());
            auto st = std::make_unique<VenueStage>();
            st->setIntroCameras(raw->cameras);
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
    IntroTransition intro = introTransition(g, setup.transition);
    // The zone's own time: the preload's (read on its worker) when it is
    // this song's and zone's, else read now.
    if (!SDL_getenv("GD07_NO_VENUE")) {
        const std::string zone = VenueStage::chooseZone(g);
        if (preload_ && preload_->song == song.name && preload_->zone == zone && preload_->transition == setup.transition) {
            if (preload_->work.valid()) preload_->work.wait();
            intro.ms = preload_->leadInMs;
        } else {
            intro = introTransition(g, setup.transition, &disc, zone);
        }
    }
    leadInMs_ = intro.ms;
    introCameras_ = intro.cameras;
    introFast_ = intro.fast;
    introProps_ = intro.introProps;
    if (setup.transition) SDL_Log("song: transition %s, %.0f ms (%s)", introCameras_.c_str(), leadInMs_, intro.fast ? "fast" : "full");
    difficulty_ = std::clamp(setup.difficulty[0], 0, 3);
    band_ = setup.mode == GameMode::Band && setup.bandPlayers > 1;
    bandNoFail_ = noFail;
    twoPlayers_ = setup.mode != GameMode::Solo && !band_;
    try {
        hitch::Scope hs("chart");  // GD10-070: the song start's parts in a hitch's log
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
    for (const char* t : {"Default_SongWon_Transition"})
        if (const qb::Value* tr = g.find(qbkey::key(t)); tr && tr->st)
            if (const qb::Value* tm = tr->st->find(qbkey::key("time"))) transitionMs_ = tm->number();
    if (!tuning_.load(g)) {
        error = "the gameplay tuning is incomplete";
        return false;
    }
    const float scale = song.hammerOnMeasureScale > 0 ? song.hammerOnMeasureScale : tuning_.defaultHammerOnMeasureScale;
    int players = twoPlayers_ ? 2 : 1;
    // GHWT's band (wave 12): the members who play a highway are the Match's
    // sides in player order; the first singer is the vocalist [C scripts
    // get_highway_pos_and_scale, get_num_non_vocals_players_onscreen].
    std::array<int, kMaxPlayers> sidePlayer{0, 1, 2, 3};
    if (band_) {
        players = 0, singer_ = -1;
        for (int pl = 0; pl < setup.bandPlayers && pl < kMaxPlayers; ++pl) {
            if (setup.vocals[size_t(pl)] && singer_ < 0) {
                singer_ = pl, sideOf_[size_t(pl)] = -1;
                continue;
            }
            if (players >= 3) {  // GHWT shows three highways at most
                sideOf_[size_t(pl)] = -1;
                continue;
            }
            sideOf_[size_t(pl)] = players, sidePlayer[size_t(players)] = pl, ++players;
        }
        if (players == 0) band_ = false, players = 1;  // a singer alone: the solo vocals below
    }
    if (band_) {
        // Places: one centre; two left / right; three: the drums centre, the
        // lowest-numbered guitar / bass left, the other right [C script get_highway_pos_and_scale].
        std::array<int, 3> place{0, 0, 0};
        if (players == 2) place = {-1, 1, 0};
        if (players == 3) {
            int drum = -1;
            for (int k = 0; k < 3; ++k)
                if (setup.drums[size_t(sidePlayer[size_t(k)])] && drum < 0) drum = k;
            int next = -1;
            for (int k = 0; k < 3; ++k) {
                if (k == drum) continue;
                place[size_t(k)] = drum < 0 ? k - 1 : next, next = 1;
            }
            if (drum >= 0) place[size_t(drum)] = 0;
        }
        highwayOk_ = true;
        bandPlace_ = place, bandPlayers_ = setup.bandPlayers;
        for (int k = 0; k < players; ++k) bassSide_[size_t(k)] = setup.rhythm[size_t(sidePlayer[size_t(k)])];
        for (int k = 0; k < players; ++k)
            highwayOk_ = hwOf(k).initLayout(g, std::clamp(setup.difficulty[size_t(sidePlayer[size_t(k)])], 0, 3), players, place[size_t(k)],
                                            setup.hyperspeedOf(sidePlayer[size_t(k)])) && highwayOk_;
    } else {
        highwayOk_ = highway_.init(g, difficulty_, players, 0, setup.hyperspeedOf(0));
        if (twoPlayers_) highwayOk_ = highway2_.init(g, std::clamp(setup.difficulty[1], 0, 3), 2, 1, setup.hyperspeedOf(1)) && highwayOk_;
    }
    // The players and the rules between them (game/match.h).
    MatchSetup ms;
    ms.mode = setup.mode;
    ms.players = players;
    for (int i = 0; i < kMaxPlayers; ++i) {
        const size_t pl = size_t(band_ ? sidePlayer[size_t(i)] : i);
        ms.difficulty[size_t(i)] = setup.difficulty[pl];
        ms.part[size_t(i)] = setup.rhythm[pl] ? Part::Rhythm : Part::Guitar;
        ms.drums[size_t(i)] = setup.drums[pl];
    }
    // GHWT vocals (wave 12): player 1 sings; the guitar part is a hidden bot.
    const bool soloSinger = setup.vocals[0] && !twoPlayers_ && !band_;
    if (soloSinger || (band_ && singer_ >= 0)) {
        auto vp = std::make_unique<VocalPlayer>();
        if (vp->load(chart_, g, band_ ? std::clamp(setup.difficulty[size_t(singer_)], 0, 3) : difficulty_)) {
            vocals_ = std::move(vp);
            vocalBot_ = autoplay, vocalNoFail_ = noFail;
            vocals_->startAt(startMs_);
            if (soloSinger) ms.autoplay[0] = true, ms.drums[0] = false;
            vocalHw_.init(g);
            if (!autoplay || SDL_getenv("GD07_VOCALS_FILE")) {
                mic_ = std::make_unique<VocalInput>();
                std::string err;
                if (mic_->open("sdl3", err, setup.micDevice)) SDL_Log("vocals: the voice from %s", mic_->name().c_str());
                else SDL_Log("vocals: no microphone (%s): the judge hears silence", err.c_str()), mic_.reset();
            }
            size_t resolved = 0;
            for (const LyricLine& l : chart_.lyrics) resolved += !qstr::text(l.text).empty();
            SDL_Log("vocals: %zu phrases, %zu notes, %zu / %zu lyrics with text (first: \"%s\")", vocals_->phrases().size(), vocals_->notes().size(),
                    resolved, chart_.lyrics.size(), chart_.lyrics.empty() ? "" : qstr::text(chart_.lyrics[0].text).c_str());
        } else {
            SDL_Log("vocals: %s has no vocal part; playing the guitar", song.name.c_str());
        }
    }
    {
        const bool soloVocalBot = ms.autoplay[0];
        ms.autoplay = {autoplay, autoplay, autoplay, autoplay};
        if (soloVocalBot) ms.autoplay[0] = true;
    }
    ms.travelMs = {double(highway_.travelMs()), double(twoPlayers_ ? highway2_.travelMs() : highway_.travelMs())};
    if (band_)
        for (int k = 0; k < players; ++k) ms.travelMs[size_t(k)] = double(hwOf(k).travelMs());
    ms.hopoScale = scale;
    ms.noFail = noFail;
    ms.bandSinger = band_ && vocals_ != nullptr;  // the singer is a band member (the band meter's n)
    ms.useCoopTracks = song.useCoopNotetracks;
    ms.endCredits = setup.endCredits;
    ms.suddenDeath = setup.suddenDeath;
    ms.startHealth = setup.startHealth;
    ms.autoplayFires = setup.autoplayFires;
    ms.startMs = startMs_;
    // input_offset = time_input_offset (the song's input_offset; the 360's
    // default -66 ms is left out, D7) - lag_calibration [C script gem_scroller].
    ms.inputOffsetMs = float(song.inputOffset - setup.lagMs);
    drawOffsetMs_ = setup.drawOffsetMs();
    match_ = std::make_unique<Match>();
    {
        hitch::Scope hs("match");
        if (!match_->start(chart_, tuning_, &g, ms, setup.bossProps, error)) return false;
    }
    // The band's singer: the band multiplier on its gains, its meter's floor (game/match.h).
    if (band_ && vocals_) vocals_->setBand(match_->bandTweaks().multiplier, true);
    if (band_ && vocals_) vocals_->setBandStarPower(&match_->bandStarPowerPool());  // the band's Star Power pool (game/player.h)
    player_ = &match_->player(0);
    // GHWT drums (wave 12): the kit's lanes and the kick bar.
    for (int k = 0; k < match_->players(); ++k) hwOf(k).setDrums(ms.drums[size_t(k)]);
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
    songEndMs_ = 2.0;
    for (Part p : {Part::Guitar, Part::Rhythm, Part::GuitarCoop, Part::RhythmCoop}) {
        if ((p == Part::GuitarCoop || p == Part::RhythmCoop) && !song.useCoopNotetracks) continue;
        const std::vector<ChartNote>& n = chart_.notes(p, 3);
        if (!n.empty()) songEndMs_ = std::max(songEndMs_, double(n.back().time) + double(n.back().length));
    }
    // A chart without expert arrays: the port's own notes' end [I: GH3's are all there].
    songEndMs_ = std::max(songEndMs_, match_->lastNoteEndMs());
    {
        const qb::Value* d = g.find(qbkey::key("Song_Win_Delay"));
        winDelayMs_ = (d && (d->type == qb::Type::Int || d->type == qb::Type::Float) ? double(d->number()) : 2.0) * 1000.0;
    }
    if (twoPlayers_) hud2pOk_ = hud2p_.init(g, *match_);
    // Each player's highway: its character's sys_<name>_1_highway material
    // (player_status.highway_material, set by create_guitarist), else the
    // global fallback [C scripts create_guitarist, setup_highway].
    if (textures) {
        if (uint32_t t = highwayTexture(disc, g, *textures, 0, setup.bossProps)) highway_.setSurfaceTexture(t);
        for (int k = 1; k < match_->players(); ++k)
            if (uint32_t t = highwayTexture(disc, g, *textures, band_ ? 0 : k, setup.bossProps)) hwOf(k).setSurfaceTexture(t);
    }
    // The intro counts from current_starttime; the scroller's first frame is
    // the transition's time (fastintro 3000 ms) before it [C start_gem_scroller].
    const double first = startMs_ - leadInMs_;
    hud_.setStart(startMs_);
    hud2p_.setStart(startMs_);
    for (int p = 0; p < players; ++p) {
        Highway2D& hw = hwOf(p);
        hw.setStart(startMs_, first);
        hw.setLefty(setup.lefty[size_t(p)] && !(setup.mode == GameMode::Boss && p == 1));
        hud2p_.setLefty(p, setup.lefty[size_t(p)]);
        hw.setGemOffset(song.gemOffset);  // gem_offset = default (0 on PC, D7) + the song's [C script gem_scroller]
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
        intro_.setup(song.title, by, song.artist, startMs_, first, introFast_ ? -6700.0 : -6500.0);
    }
    if (!highwayOk_) SDL_Log("highway: the 2D highway's tables are missing; the debug highway is drawn");
    hitch::Scope streamScope("stream");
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
    if (!SDL_getenv("GD07_NO_VENUE")) {
        disc_ = &disc;
        const std::string zone = VenueStage::chooseZone(g);
        if (preload_) {
            // The preload (VenuePreload) when it is this song's, zone and intro.
            hitch::Scope hs("venue wait");
            if (preload_->work.valid()) preload_->work.wait();
            if (preload_->stage && preload_->song == song.name && preload_->zone == zone && preload_->leadInMs == leadInMs_ &&
                preload_->cameras == introCameras_ && preload_->endMs == setup.endMs && preload_->startMs == startMs_)
                venue_ = std::move(preload_->stage);
            else
                preload_.reset();
        }
        if (!venue_) {
            venue_ = std::make_unique<VenueStage>();
            std::string verr;
            venue_->setIntroCameras(introCameras_);
            if (!venue_->start(disc, g, zone, chart_, qbkey::key(song.name), leadInMs_, nullptr, verr, startMs_)) {
                SDL_Log("venue: %s", verr.c_str());
                venue_.reset();
            }
        }
    }
    stepMs_ = startMs_ - leadInMs_;
    if (twoPlayers_)
        SDL_Log("song %s (%s): %s, %s / %s%s", song.name.c_str(), song.title.c_str(), gameModeName(setup.mode), difficultyName(difficulty_),
                difficultyName(setup.difficulty[1]), setup.suddenDeath ? ", sudden death" : "");
    else
        SDL_Log("song %s (%s, %s): %llu notes", song.name.c_str(), song.title.c_str(), difficultyName(difficulty_),
                static_cast<unsigned long long>(match_->track(0).notes.size()));
    return true;
}

void SongScreen::handle(const InputEvent& e) {
    if ((isFret(e.action) || isPad(e.action) || e.action == Action::Strum) && e.timestampNs != 0) inputs_.push(e);
    else apply(e);
}

void SongScreen::apply(const InputEvent& e) {
    size_t p = (twoPlayers_ && e.player == 1) ? 1 : 0;
    if (band_) {  // GHWT's band: the slot's side; the singer has only Star Power here
        const int slot = std::clamp(e.player, 0, kMaxPlayers - 1), side = sideOf_[size_t(slot)];
        if (side < 0) {
            if (slot == singer_ && e.action == Action::StarPower) singerStar_ = e.down;
            return;
        }
        p = size_t(side);
    } else if (e.player >= 2) {
        return;  // players 3 and 4 play only in a band
    }
    if (isPad(e.action)) {  // GHWT drums: a strike (pads are momentary: only the press)
        if (e.down) pads_[p] = uint8_t(pads_[p] | (1u << padLane(e.action)));
    } else if (isFret(e.action)) {
        const uint8_t bit = uint8_t(1u << fretOf(e.action));
        held_[p] = e.down ? uint8_t(held_[p] | bit) : uint8_t(held_[p] & ~bit);
        // A joypad's fret press also strums (gd-game-02's input layer) [I for
        // GH3], and so does a keyboard's or pad's with Require Strum off
        // (the keyboard is never a joypad, so e.joypad alone missed it: #70,
        // GD10-115).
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
        // position comes from setWhammy() every frame (GD10-115).
        if (e.analog) whammyBar_[p] = e.down ? 1.0f : 0.0f;
        else whammyKey_[p] = e.down;
    }
}

void SongScreen::tick(double nowMs, Mixer& mixer) {
    // The judge runs on its own fixed 60 Hz steps up to the song clock, so
    // any frame rate plays the same (guidelines: frame-rate independence).
    // The steps' wall clock, for the frets and strums each one takes (W12F-16).
    const uint64_t tickNs = SDL_GetTicksNS();
    while (stepMs_ + kStepMs <= nowMs) {
        stepMs_ += kStepMs;
        inputs_.drain(InputSteps::stepWallNs(tickNs, nowMs, stepMs_, speed_), [&](const InputEvent& e) { apply(e); });
        // Decided (a fail, a KO, a boss beaten): the gem scroller stops [C
        // kill_gem_scroller]. Won: nothing is left to judge (a walk's forced
        // end stops the judge too); play_outro kills the song's iterators [C].
        if (match_->outcome() != Match::Outcome::None || won_) continue;
        FrameInputs in{};
        for (size_t p = 0; p < size_t(kMaxPlayers); ++p) {
            in[p].frets = held_[p];
            in[p].strum = strum_[p];
            in[p].fretStrum = strum_[p] && !barStrum_[p];
            barStrum_[p] = false;
            in[p].starPower = star_[p];
            in[p].tilt = tilt_[p];
            in[p].whammy = whammy(int(p));
            in[p].pads = pads_[p];
            pads_[p] = 0;
            strum_[p] = false;
        }
        match_->frame(stepMs_, kStepMs, in);
        if (vocals_) {  // GHWT vocals: the voice this step
            float loud = 0, pitch = -1;
            if (mic_) pitch = mic_->poll(float(stepMs_), loud);
            else if (vocalBot_) {
                const double at = stepMs_ - vocals_->lagMs();
                pitch = vocals_->targetPitch(at), loud = pitch >= 0 || vocals_->talkieAt(at) ? 0.3f : 0;
                if (pitch < 0 && vocals_->talkieAt(at)) pitch = 60;
            }
            vocals_->sing(stepMs_, pitch, loud);
            if ((band_ ? singerStar_ : star_[0]) || (vocalBot_ && vocals_->starPowerReady())) vocals_->deploy(stepMs_);
            for (const VocalPlayer::Event& ev : vocals_->takeEvents())
                if (ev.kind == VocalPlayer::Event::Kind::PhraseRated) SDL_Log("vocals: phrase %d rated %d (%.0f%% sung)", ev.phrase, ev.quality, double(ev.share) * 100);
            PlayerStats& s = vocalStats_;
            s.score = vocals_->score(), s.scoreExact = double(s.score);
            s.health = vocals_->health(), s.starPower = vocals_->starPower(), s.starPowerActive = vocals_->starPowerActive();
            s.multiplierRun = (std::min(4, vocals_->multiplier() / (vocals_->starPowerActive() ? 2 : 1)) - 1) * 10;
            s.phrasesCaptured = vocals_->phrasesRated();
            if (!band_ && vocals_->failed() && !vocalNoFail_ && finishedAt_ < 0) forcedFail_ = true, s.failed = true, finishedAt_ = stepMs_;
        }
        if (band_) {
            // GHWT's band (game/match.h): the singer's Star Power lifts the
            // highway members [C script star_power_boost_other_band_members].
            const bool singerSp = vocals_ && vocals_->starPowerActive();
            if (singerSp && !singerSpWas_) match_->bandStarPower(-1);
            singerSpWas_ = singerSp;
            // A highway member's Star Power lifts the singer too (the Match lifts the other sides).
            for (int k = 0; k < match_->players() && k < 3; ++k) {
                const bool on = match_->player(k).stats().starPowerActive;
                if (on && !sideSpWas_[size_t(k)] && vocals_) vocals_->setHealth(match_->bandBoosted(vocals_->health()));
                sideSpWas_[size_t(k)] = on;
            }
            // The band meter; the song fails at 0 [C 0x821533F8, 0x8211E2F0].
            // GHWT checks after each miss; the meter only falls on a miss, so
            // a check every step fails on the same step [I: equivalent].
            bandMeter_ = match_->bandMeter(vocals_ ? vocals_->health() : 0.0f);
            if (!bandNoFail_ && finishedAt_ < 0 && bandMeter_ <= 0) forcedFail_ = true, finishedAt_ = stepMs_;
        }
        for (int p = 0; p < match_->players(); ++p) shownHeld_[size_t(p)] = match_->shownInput(p).frets;
        if (venue_) venue_->update(stepMs_, player_->stats().health, match_->players() == 1 && player_->stats().starPowerActive);
        // star_power_on<p>: the player's band member's guitarist_idle handler
        // (handle_star_power) [C scripts guitarist_idle, handle_star_power].
        for (int p = 0; p < match_->players() && p < 2; ++p) {
            const bool on = match_->player(p).stats().starPowerActive;
            if (venue_ && on && !spSeen_[size_t(p)]) venue_->starPowerAnim(p, stepMs_);
            if (on != spSeen_[size_t(p)]) SDL_Log("star power: player %d %s at %.0f ms", p + 1, on ? "on" : "off", stepMs_);
            spSeen_[size_t(p)] = on;
        }
        if (twoPlayers_) hud2p_.update(*match_, stepMs_);
        else hud_.update(stats(), stepMs_);
        const GameMode mode = match_->mode();
        const bool twoModes = mode == GameMode::Coop || mode == GameMode::FaceOff || mode == GameMode::ProFaceOff;
        for (int p = 0; p < match_->players(); ++p) {
            Player& pl = match_->player(p);
            Highway2D& hw = hwOf(p);
            hw.step(pl.stats(), stepMs_, kStepMs, match_->battleMode(), twoModes);
            hw.stepTails(pl, match_->track(p), stepMs_, whammy(p), !match_->battleMode());
            const bool other = match_->mode() == GameMode::Coop || match_->mode() == GameMode::Boss;
            for (const PlayerEvent& ev : pl.events()) {
                if (p == 0 && venue_ && ev.note >= 0 && (ev.kind == PlayerEvent::Kind::Hit || ev.kind == PlayerEvent::Kind::Miss))
                    venue_->playerNote(stepMs_, ev.kind == PlayerEvent::Kind::Hit,
                                       size_t(ev.note) < match_->track(0).notes.size() ? uint8_t(match_->track(0).notes[size_t(ev.note)].frets) : 0);
                const bool hit = ev.kind == PlayerEvent::Kind::Hit;
                if (hit || ev.kind == PlayerEvent::Kind::Miss || ev.kind == PlayerEvent::Kind::Overstrum) {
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
    if (holdClock_) {
        holdClock_ = false;
        std::string verr;
        if (venue_ && !venue_->view() && !venue_->attach(canvas.renderer().device(), *disc_, verr)) {
            SDL_Log("venue: %s", verr.c_str());
            venue_.reset();
        }
        mixer.setPaused(false);
        // The intro, encore and boss transitions' play_intro_anims (not the
        // fast intro's or practice's) [C data Common_*_Transition].
        if (venue_ && (introCameras_ == "cameras_intro" || introCameras_ == "cameras_encore" || introCameras_ == "cameras_boss"))
            venue_->introAnims(startMs_ - leadInMs_, twoPlayers_ && match_->mode() == GameMode::Coop);
    }
    // The mixer's clock already runs from -leadIn (Mixer::songTimeMs: the
    // lead-in's silent frames before the song's first sample): the song's
    // time is it plus the start. It subtracted the lead-in a second time,
    // so the music played 3 s (then, with the 8 s intro, 8 s) ahead of the gems.
    const double now = mixer.frameTimeMs() + startMs_;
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
    // GD07_CLOCKLOG=1: the song clock against the wall clock, each second (development aid).
    static const bool clockLog = SDL_getenv("GD07_CLOCKLOG") != nullptr;
    if (clockLog && std::floor(now / 1000.0) != std::floor(lastMs_ / 1000.0))
        SDL_Log("clock: wall %llu ms, song %.0f ms", (unsigned long long)SDL_GetTicks(), now);
    lastMs_ = now;
    tick(now, mixer);
    draw(canvas, now, textures);
    // GD07_END_AT=<song ms> / GD07_FAIL_AT=<song ms>: end (win) or fail the song then (walk tests).
    static const double endAt = SDL_getenv("GD07_END_AT") ? std::atof(SDL_getenv("GD07_END_AT")) : walkEndMs_;
    static const double failAt = SDL_getenv("GD07_FAIL_AT") ? std::atof(SDL_getenv("GD07_FAIL_AT")) : walkFailMs_;
    if (failAt >= 0 && now >= failAt && finishedAt_ < 0) forcedFail_ = true, finishedAt_ = now;
    // A walk's forced end: the song's end marker and its delay at once.
    if (endAt >= 0 && now >= endAt && finishedAt_ < 0) forcedEnd_ = true;
    if (match_->outcome() != Match::Outcome::None && finishedAt_ < 0) finishedAt_ = now;
    // Played to the end: song_won at the end marker + Song_Win_Delay [C script
    // win_song]; practice: the section's end, then the screen's end 2 s later.
    bool justWon = false;
    if (finishedAt_ < 0 && practiceEnd_ && now >= songEndMs_) finishedAt_ = now;
    if (finishedAt_ < 0 && (forcedEnd_ || now >= songEndMs_ + winDelayMs_)) won_ = justWon = true, finishedAt_ = now;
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
    // Amp Overload's shake and the hits' / bites' hammer_highway: Highway2D::stepBattle / hammer.
    return fx;
}

bool SongScreen::drawOutro(Canvas& /*c*/, double ms) {
    if (!venue_ || !venue_->view()) return false;
    venue_->advance(ms);
    venue_->draw(ms);
    return true;
}

void SongScreen::prewarm(Canvas& c, const TextureCache* textures) {
    prewarming_ = true;
    draw(c, firstFrameMs(), textures);
    prewarming_ = false;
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
            if (!prewarming_) venue_->advance(now);
            venue_->draw(now);
        }
    }
    const PlayerStats& st = player_->stats();
    char text[160];
    // play_outro: destroy_hud, the gems killed [C script]; a won song's
    // highway and HUD follow the scripts (hideHud / hideHighway).
    if (outro_ && !won_ && !holdAfterWin_) return;
    if (band_ && highwayOk_ && textures) {  // GHWT's band (wave 12): every highway, the singer's on top, the gh4 HUD
        for (int p = 0; p < match_->players(); ++p) {
            if (highwayHidden_) break;
            Highway2D& hw = hwOf(p);
            hw.setEffects(effects(p, now));
            hw.draw(c, *textures, match_->track(p), match_->player(p), now + drawOffsetMs_, shownHeld_[size_t(p)]);
        }
        if (vocals_ && !highwayHidden_) {
            vocalHw_.setText(introText_, hudWidth_);
            vocalHw_.draw(c, chart_, *vocals_, now + drawOffsetMs_);
        }
        intro_.draw(c, introText_, now);
        return;
    }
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
    if (highwayOk_ && textures && !std::getenv("GD07_DEBUG_HIGHWAY")) {
        if (vocals_) {
            vocalHw_.setText(introText_, hudWidth_);
            if (!highwayHidden_) vocalHw_.draw(c, chart_, *vocals_, now + drawOffsetMs_);
        } else if (!highwayHidden_) highway_.draw(c, *textures, track_, *player_, now + drawOffsetMs_, shownHeld_[0]);
        if (!hudHidden_) hud_.draw(c, *textures, now);
        intro_.draw(c, introText_, now);
        if (std::getenv("GD07_HUD_NUMBERS")) {  // development aid: the numbers behind the HUD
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

uint32_t SongScreen::highwayTexture(const Disc& disc, const Globals& g, TextureCache& tex, int p, uint32_t bossProps) const {
    // player_status.character_id -> the musician profile (find_profile_by_id:
    // the profile whose name's key is the id), outfit / style -> the body
    // Guitarist_<name>_Outfit<o>_Style<s>, whose pak holds the material
    // sys_<name>_1_highway; a boss's player 2 is its character_profile, outfit
    // 1 style 1 [C scripts create_guitarist, start_gem_scroller].
    auto structOf = [&g](uint32_t k) -> const qb::Struct* {
        const qb::Value* v = g.find(k);
        return v && v->st ? v->st.get() : nullptr;
    };
    auto keyOf = [](const qb::Value* v) -> uint32_t {
        if (!v) return 0;
        if (v->type == qb::Type::String || v->type == qb::Type::WString) return qbkey::key(v->str);
        return v->key;
    };
    auto numOf = [](const qb::Value* v) { return v && (v->type == qb::Type::Int || v->type == qb::Type::Float) ? v->number() : 1.0f; };
    const qb::Struct* ps = structOf(qbkey::key(p ? "player2_status" : "player1_status"));
    uint32_t charId = ps ? keyOf(g.field(*ps, qbkey::key("character_id"))) : 0;
    int outfit = ps ? std::max(1, int(numOf(g.field(*ps, qbkey::key("outfit"))))) : 1;
    int style = ps ? std::max(1, int(numOf(g.field(*ps, qbkey::key("style"))))) : 1;
    if (p == 1 && bossProps)
        if (const qb::Struct* b = structOf(bossProps))
            if (const qb::Value* cp = g.field(*b, qbkey::key("character_profile"))) charId = keyOf(cp), outfit = style = 1;
    // gh4: the profile's appearance CAS_Guitar_Highway desc_id -> its
    // CAS_Highways_List row: highway_pak (PAK/<name>.pak.xen) and
    // highway_texture [C data car_rocker_highway.qb, guitar_band_preset_profiles.qb];
    // without a character the first preset profile (James) [I].
    if (const qb::Value* list = g.find(qbkey::key("CAS_Highways_List")); list && list->arr) {
        const qb::Struct* gp = nullptr;
        // World Tour: the player's band member as the band builder made it
        // (band_builder_current_setup's entry for the player's part; a random
        // character's appearance in band_builder_random_appearances) [C scripts
        // guitar_band_builder*.qb]; then the preset lists.
        const uint32_t part = ps ? keyOf(g.field(*ps, qbkey::key("part"))) : 0;
        if (const qb::Value* setup = g.find(qbkey::key("band_builder_current_setup")); setup && setup->arr)
            for (const qb::Value& e : setup->arr->values)
                if (e.st && keyOf(e.st->find(qbkey::key("part"))) == (part ? part : qbkey::key("guitar"))) {
                    charId = keyOf(e.st->find(qbkey::key("character_id")));
                    break;
                }
        if (const qb::Value* r = g.find(qbkey::key("band_builder_random_appearances")); r && r->arr)
            for (const qb::Value& e : r->arr->values)
                if (e.st && keyOf(e.st->find(qbkey::key("character_id"))) == charId) gp = e.st.get();
        for (const char* list2 : {"Preset_Musician_Profiles_Modifiable", "Preset_Musician_Profiles_Locked"})
            if (const qb::Value* a = g.find(qbkey::key(list2)); !gp && a && a->arr)
                for (const qb::Value& e : a->arr->values)
                    if (e.st && keyOf(e.st->find(qbkey::key("name"))) == charId) gp = e.st.get();
        if (const qb::Value* a = g.find(qbkey::key("Preset_Musician_Profiles_Modifiable")); !gp && a && a->arr && !a->arr->values.empty() && a->arr->values[0].st)
            gp = a->arr->values[0].st.get();
        const qb::Value* ap = gp ? g.field(*gp, qbkey::key("appearance")) : nullptr;
        // Some presets (Rina) name the part CAS_Highway, without the instrument:
        // without it no row matched and the highway drew untextured (white, #255).
        const qb::Value* hw = ap && ap->st ? g.field(*ap->st, qbkey::key("CAS_Guitar_Highway")) : nullptr;
        if (!hw && ap && ap->st) hw = g.field(*ap->st, qbkey::key("CAS_Highway"));
        const uint32_t desc = hw && hw->st ? keyOf(hw->st->find(qbkey::key("desc_id"))) : 0;
        for (const qb::Value& e : list->arr->values) {
            if (!e.st || keyOf(e.st->find(qbkey::key("desc_id"))) != desc) continue;
            const uint32_t texKey = keyOf(e.st->find(qbkey::key("highway_texture")));
            std::string pak = qbkey::name(keyOf(e.st->find(qbkey::key("highway_pak"))));
            for (char& ch : pak) ch = char(ch >= 'A' && ch <= 'Z' ? ch - 'A' + 'a' : ch);
            const std::string path = "DATA/COMPRESSED/PAK/" + pak + ".pak.xen";
            if (!tex.find(texKey).id && disc.exists(path)) tex.loadPak(disc, path);
            if (tex.find(texKey).id) return texKey;
            SDL_Log("highway: %s has no %08x (player %d)", path.c_str(), texKey, p + 1);
        }
        return 0;
    }
    const qb::Struct* prof = nullptr;
    if (const qb::Value* a = g.find(qbkey::key("musician_profiles")); a && a->arr)
        for (const qb::Value& e : a->arr->values)
            if (e.st)
                if (const qb::Value* n = e.st->find(qbkey::key("name")); n && keyOf(n) == charId) prof = e.st.get();
    if (!prof) prof = band::findProfile(g, "axel");
    if (!prof) return 0;
    const qb::Value* nv = prof->find(qbkey::key("name"));
    const std::string name = nv && (nv->type == qb::Type::String || nv->type == qb::Type::WString) ? nv->str : "axel";
    const uint32_t material = qbkey::key("sys_" + name + "_1_highway_sys_" + name + "_1_highway");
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
